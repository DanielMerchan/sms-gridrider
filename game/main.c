// GRIDRIDER - isometric trail game for the Sega Master System.
//
// Cycles race over a walled grid, each leaving a trail behind. Touch a wall,
// a pit, a trail or another cycle and you crash.
//   CAMPAIGN   1 player, 8 levels; each level sets the arena and the CPU
//              cycles (1 to 3 of them, of different types). 3 lives.
//   2P VERSUS  both players pick a cycle and an arena; first to 5 rounds.
//
//
// Campaign arenas are 32x32 cells, larger than the screen: the camera follows
// player 1 and the tilemap is refilled a column / row at a time as it moves,
// from a picture of the whole arena kept in RAM (World[], see "scrolling"). Versus arenas are 16x16 and fit the screen.
//
// Build with game/build.sh. All art and the arena tables come from tools/
// (see gfx_ids.h, generated).
#include <string.h>
#include "../lib/SMSlib.h"
#include "build/banks.h"
#include "../gfx_ids.h"
#include "../music_data.h"

#define WIN_SCORE      5        // versus: rounds to win the match
#define START_LIVES    3        // campaign
#define MSG_ROW        23
#define TAIL_MAX       32
#define MAX_CYC        ARENA_MAX_CYCLES

#define ST_TITLE  0
#define ST_MENU   1
#define ST_READY  2
#define ST_PLAY   3
#define ST_CRASH  4
#define ST_OVER   5

#define TRAIL_SOLID  0      // stays for the whole round
#define TRAIL_FADE   1      // only the last `len` cells remain
#define TRAIL_DASH   2      // every third cell is left open

typedef struct {
    const char *name;
    const char *hint;
    unsigned char steps;    // frames to cross one cell (lower = faster)
    unsigned char trail;
    unsigned char len;
    unsigned char jump;     // can side-jump: one cell forward and one sideways
} CycleType;

#define TYPE_STRIKER   0
#define TYPE_SPRINTER  1
#define TYPE_PHANTOM   2
#define TYPE_PULSER    3
#define TYPE_SHIFTER   4

static const CycleType CycleTypes[GFX_CYCLE_TYPES] = {
    { "STRIKER",  "BALANCED - SOLID TRAIL",  10, TRAIL_SOLID, 0,  0 },
    { "SPRINTER", "FAST - SOLID TRAIL",      7,  TRAIL_SOLID, 0,  0 },
    { "PHANTOM",  "TRAIL FADES BEHIND IT",   9,  TRAIL_FADE,  20, 0 },
    { "PULSER",   "TRAIL HAS GAPS",          9,  TRAIL_DASH,  0,  0 },
    { "SHIFTER",  "BUTTON 2 + ARROW: SIDE-JUMP",  10, TRAIL_SOLID, 0,  1 },
};

// Campaign: arena, number of CPU cycles, and the type of each.
typedef struct {
    unsigned char arena;
    unsigned char count;
    unsigned char type[MAX_CYC - 1];
} Level;

static const Level Levels[] = {
    { ARENA_BIG_OPEN,     1, { TYPE_STRIKER,  0, 0 } },
    { ARENA_BIG_PILLARS,  1, { TYPE_PULSER,   0, 0 } },
    { ARENA_BIG_PITS,     2, { TYPE_STRIKER,  TYPE_SHIFTER, 0 } },
    { ARENA_BIG_CROSS,    2, { TYPE_PHANTOM,  TYPE_STRIKER, 0 } },
    { ARENA_BIG_GATES,    2, { TYPE_SPRINTER, TYPE_PULSER, 0 } },
    { ARENA_BIG_BRIDGES,  2, { TYPE_SHIFTER,  TYPE_PHANTOM, 0 } },
    { ARENA_BIG_FORTRESS, 3, { TYPE_STRIKER,  TYPE_PULSER, TYPE_SHIFTER } },
    { ARENA_BIG_OPEN,     3, { TYPE_SPRINTER, TYPE_PHANTOM, TYPE_SHIFTER } },
};
#define LEVEL_COUNT (sizeof(Levels) / sizeof(Levels[0]))

static const char FontChars[] = GFX_FONT_CHARS;
// Heading -> cell delta. 0=SE(+cx) 1=SW(+cy) 2=NW(-cx) 3=NE(-cy)
static const signed char DirCX[4] = {1, 0, -1, 0};
static const signed char DirCY[4] = {0, 1, 0, -1};

__sfr __at 0x7F PSGPort;

// ---- options chosen in the menu
static unsigned char OptVersus;
static unsigned char OptArena;                      // versus only
static unsigned char OptType[2];                    // player 1, player 2
static unsigned char MenuRow;

// ---- match
static unsigned char Arena;
static unsigned char Level_;                        // campaign level, 0-based
static unsigned char Lives;
static unsigned char Score[2];                      // versus

// ---- arena. A cell is addressed as (cy << 5) + cx (rows of ARENA_STRIDE).
static unsigned char Grid[ARENA_STRIDE * ARENA_MAX_N];
static const ArenaDef *Ar;
static const unsigned char *ClassMap;               // Ar->map, banked
static unsigned char ArN, ArU0, ArVh;               // cells per side, u0, v0 / 2
static unsigned char WorldW, WorldH;                // world size in tiles
static unsigned char Scrolling;
static unsigned int RowOff[ARENA_MAX_H];            // ty * WorldW
static unsigned int World[ARENA_MAX_TILES];         // ClassTiles index of every world tile
static const unsigned int *ClassTiles;              // ArenaClassTiles[] for this arena's size
static unsigned char TilesLoaded;                   // arena tile set in VRAM, 0xFF = none

// ---- scrolling. The tilemap (32x28, wraps) holds world tile columns
// WinL..WinL+31 and rows WinT..WinT+27; world tile (tx, ty) lives in tilemap
// slot (tx & 31, ty % 28).
static int CamX, CamY;                              // world pixel at the screen's top left
static int CamMaxX, CamMaxY;
static unsigned char WinL, WinT;
static unsigned int ColBuf[28], RowBuf[32];         // tilemap words waiting for VBlank
static unsigned char PendCol, PendRow;              // their world column / row, 0xFF = none
static signed char PaintDelta;
static int ScrX, ScrY;                              // result of to_screen()

// ---- cycles: slot 0 is player 1; the rest are player 2 or CPU cycles
static unsigned char NumCyc;
static unsigned char CycType[MAX_CYC];
static unsigned char CycHuman[MAX_CYC];
static unsigned char CycAlive[MAX_CYC];
static unsigned char CycBoom[MAX_CYC];              // explosion frames left
static unsigned char CycX[MAX_CYC], CycY[MAX_CYC];  // current cell
static unsigned char CycNX[MAX_CYC], CycNY[MAX_CYC];// cell being entered
static unsigned char CycDir[MAX_CYC];
static unsigned char CycWant[MAX_CYC];              // buffered steering
static unsigned char CycJump[MAX_CYC];              // pending side-jump: 1 left, 2 right
static unsigned char CycStep[MAX_CYC];
static unsigned char CycBoost[MAX_CYC];             // button 1 held: two steps a frame
static unsigned char CycSteps[MAX_CYC];             // frames per cell
static unsigned char CycCount[MAX_CYC];             // cells travelled
static int CycBX[MAX_CYC], CycBY[MAX_CYC];          // world pixel position of the current cell
static signed char CycDU[MAX_CYC], CycDV[MAX_CYC];  // direction of the move, in half tiles
static int CycPX[MAX_CYC], CycPY[MAX_CYC];          // world pixel position (see cycle_pos)
static unsigned char Order[MAX_CYC];                // drawing order, front first
static unsigned char StepOX[MAX_CYC][16];           // pixels travelled at each step of a cell
static unsigned char StepOY[MAX_CYC][16];
static unsigned int Tail[MAX_CYC][TAIL_MAX];        // ring buffer of cells
static unsigned char TailHead[MAX_CYC], TailLen[MAX_CYC];

static unsigned char State;
static unsigned char StateTimer;
static unsigned char Frame;
static unsigned int Keys;                           // pressed this frame
static unsigned int Held;                           // down right now
static unsigned int TextAttr;                       // OR-ed into the tiles print_at() writes
static unsigned int Seed;

static unsigned char SfxTone, SfxNoise;             // remaining frames

// ---- music player state (see music_frame)
static const Song *Mus;
static unsigned char MusSong;                       // 0xFF = nothing playing
static const unsigned char *MusPtr[4];
static unsigned char MusLen[4];                     // ticks left in the current note
static unsigned char MusNote[3], MusAge[3];
static unsigned char MusTick, DrumAtt;

// ---- title / menu riders
static int RiderX[2];
static unsigned char RiderWait[2];
static unsigned char AnimNeon, AnimGrid;            // palette animation steps

#ifdef AUTOTEST
// Test builds count frames that took longer than one VBlank period, and note
// the scanline reached at a few checkpoints of the frame.
static volatile unsigned char Ticks;
static unsigned char LastTick;
static unsigned int Overruns, PlayFrames;
static unsigned char EndLine, EndLineMax;
static unsigned char Chk[6];
__sfr __at 0x7E VCount;
static void tick(void) { Ticks++; }
#define CHK(n) Chk[n] = VCount
#else
#define CHK(n)
#endif

// ----------------------------------------------------------------- misc ---
static unsigned char rnd(void) {
    Seed ^= Seed << 7;
    Seed ^= Seed >> 9;
    Seed ^= Seed << 8;
    return (unsigned char)Seed;
}

// ------------------------------------------------------- sound + music ---
// SN76489: three tone channels and one noise channel, written directly.
// Music uses tone 0 (lead), tone 1 (bass), tone 2 (third voice) and noise
// (drums). Sound effects borrow tone 2 and the noise channel for a moment.
static void psg_freq(unsigned char ch, unsigned int period) {
    PSGPort = 0x80 | (ch << 5) | (period & 0x0F);
    PSGPort = (period >> 4) & 0x3F;
}

static void psg_vol(unsigned char ch, unsigned char att) {      // 0 loud .. 15 off
    PSGPort = 0x90 | (ch << 5) | att;
}

static void sfx_init(void) {
    psg_vol(0, 15); psg_vol(1, 15); psg_vol(2, 15); psg_vol(3, 15);
    MusSong = 0xFF;
}

static void sfx_blip(unsigned char period) {        // short tone
    psg_freq(2, period);
    psg_vol(2, 2);
    SfxTone = 6;
}

static void sfx_crash(void) {                       // white noise burst
    PSGPort = 0xE5;
    psg_vol(3, 0);
    SfxNoise = 45;
}

static void sfx_frame(void) {
    if (SfxTone && --SfxTone == 0) {
        psg_vol(2, 15);
        if (Mus && MusNote[2]) psg_freq(2, MusicPeriods[MusNote[2]]);   // hand back
    }
    if (SfxNoise) {
        --SfxNoise;
        psg_vol(3, 15 - (SfxNoise / 3));            // fade out
    }
}

static void music_stop(void) {
    Mus = 0;
    MusSong = 0xFF;
    psg_vol(0, 15);
    psg_vol(1, 15);
    if (!SfxTone) psg_vol(2, 15);
    if (!SfxNoise) psg_vol(3, 15);
}

static void music_play(unsigned char song) {
    unsigned char c;
    if (song == MusSong) return;                    // already playing: keep going
    music_stop();
    Mus = &Songs[song];
    MusSong = song;
    MusTick = 0;
    DrumAtt = 15;
    for (c = 0; c < 4; c++) {
        MusPtr[c] = Mus->track[c];
        MusLen[c] = 0;
        if (c < 3) MusNote[c] = 0;
    }
}

// Call once per frame.
static void music_frame(void) {
    static const unsigned char baseAtt[3] = { 4, 3, 6 };
    static const unsigned char decay[3] = { 2, 3, 3 };          // higher = slower
    unsigned char c, code, att, alive = 0;
    if (!Mus) return;

    if (MusTick == 0) {
        for (c = 0; c < 4; c++) {
            if (!MusPtr[c]) continue;
            if (MusLen[c] == 0) {                               // next note
                code = *MusPtr[c];
                if (code == 0xFF) {
                    if (!Mus->loop) { MusPtr[c] = 0; if (c < 3) MusNote[c] = 0; continue; }
                    MusPtr[c] = Mus->track[c];
                    code = *MusPtr[c];
                }
                MusLen[c] = MusPtr[c][1];
                MusPtr[c] += 2;
                if (c < 3) {
                    MusNote[c] = code;
                    MusAge[c] = 0;
                    if (code && !(c == 2 && SfxTone)) psg_freq(c, MusicPeriods[code]);
                } else if (code && !SfxNoise) {
                    PSGPort = code == 1 ? 0xE4 : 0xE5;          // hat / snare
                    DrumAtt = code == 1 ? 8 : 4;
                }
            }
            MusLen[c]--;
            alive = 1;
        }
        if (!alive) { music_stop(); return; }
    }
    if (++MusTick == Mus->tempo) MusTick = 0;

    for (c = 0; c < 3; c++) {                                   // plucked envelopes
        if (c == 2 && SfxTone) continue;
        att = 15;
        if (MusNote[c]) {
            att = baseAtt[c] + (MusAge[c] >> decay[c]);
            if (att > 15) att = 15;
            if (MusAge[c] < 250) MusAge[c]++;
        }
        psg_vol(c, att);
    }
    if (!SfxNoise) {
        psg_vol(3, DrumAtt);
        if (DrumAtt < 13) DrumAtt += 3; else DrumAtt = 15;
    }
}

// Colour effects for free: rewrite a few palette entries during VBlank.
// Neon strips and pylon bands cycle, the floor grid breathes, and the cycles'
// lights flicker. Call right after SMS_waitForVBlank().
static void animate_palette(void) {
    if ((Frame & 7) == 0) {
        if (++AnimNeon == GFX_NEON_STEPS) AnimNeon = 0;
        SMS_setBGPaletteColor(GFX_NEON_INDEX, GfxNeonCycle[AnimNeon]);
        SMS_setSpritePaletteColor(GFX_GLOW_INDEX, GfxGlowCycle[AnimNeon % GFX_GLOW_STEPS]);
    }
    if ((Frame & 15) == 8) {
        if (++AnimGrid == GFX_GRID_STEPS) AnimGrid = 0;
        SMS_setBGPaletteColor(GFX_GRID_INDEX, GfxGridCycle[AnimGrid]);
    }
}

// Text is placed in screen tile coordinates: go to the tilemap slot that the
// camera currently shows at (x, y). With the camera at rest (menus, versus)
// that is simply (x, y).
static void goto_xy(unsigned char x, unsigned char y) {
    x = (x + (unsigned char)(CamX >> 3)) & 31;
    y += (unsigned char)(CamY >> 3);
    if (y >= 28) y -= 28;
    SMS_setNextTileatXY(x, y);
}

static void print_at(unsigned char x, unsigned char y, const char *s) {
    // The tile is built in a volatile int on purpose: with a plain
    // "TILE_FONT + i" SDCC 4.5.0 emits "inc h" without clearing h first,
    // which sets stray flip bits on the glyphs.
    volatile unsigned int tile;
    unsigned char i;
    while (*s) {
        for (i = 0; FontChars[i] && FontChars[i] != *s; i++) {}
        if (!FontChars[i]) i = 0;
        tile = TILE_FONT;
        tile += i;
        tile |= TextAttr;
        goto_xy(x++, y);
        SMS_setTile(tile);
        s++;
    }
}

static void print_centred(unsigned char y, const char *s) {
    unsigned char len = 0;
    while (s[len]) len++;
    print_at((32 - len) >> 1, y, s);
}

static void print_digit(unsigned char x, unsigned char y, unsigned char n) {
    volatile unsigned int tile;
    tile = TILE_DIGIT_0;
    tile += n;
    goto_xy(x, y);
    SMS_setTile(tile);
}

static void fill_screen_row(unsigned char y, unsigned int tile) {
    unsigned char x;
    for (x = 0; x < 32; x++) {
        goto_xy(x, y);
        SMS_setTile(tile);
    }
}

static void clear_row(unsigned char y) {
    fill_screen_row(y, TILE_BLANK);
}

static void clear_screen(void) {
    SMS_VRAMmemsetW(XYtoADDR(0, 0), TILE_BLANK, 32 * 28 * 2);
}

static void hide_sprites(void) {
    SMS_initSprites();
    SMS_copySpritestoSAT();
}

// ---------------------------------------------------------------- arena ---
// World[] holds, for every tile of the arena, its index into ClassTiles
// (see gfx_ids.h). Changing a cell's state moves that index by a fixed
// amount in each tile that shows the cell.
static void paint_tile(unsigned char tx, unsigned char ty, const unsigned char *mul) {
    unsigned int at = RowOff[ty] + tx;
    unsigned char m = mul[ClassMap[at]];
    unsigned int e;
    if (!m) return;                                 // the cell does not show in this tile
    e = World[at];
    switch (PaintDelta) {
    case 1:  e += m; break;
    case 2:  e += m; e += m; break;
    case -1: e -= m; break;
    default: e -= m; e -= m; break;
    }
    World[at] = e;
    // Show it if the tilemap currently holds this tile.
    if ((unsigned char)(tx - WinL) > 31 || (unsigned char)(ty - WinT) > 27) return;
    if (ty >= 28) ty -= 28;
    SMS_setTileatXY(tx & 31, ty, ClassTiles[e]);
}

// Cell (cx, cy) changed state by delta (new state - old state): update the
// 2 or 4 tiles that show it.
static void paint_cell(unsigned char cx, unsigned char cy, signed char delta) {
    unsigned char u = cx - cy + ArU0;
    unsigned char v = cx + cy + (ArVh << 1);
    PaintDelta = delta;
    if (u & 1) {
        v >>= 1;                                    // upper tile row: the cell is slot C
        paint_tile(u - 1, v, ArenaClassMc);
        paint_tile(u, v, ArenaClassMc);
        v++;                                        // lower tile row: slot B
        paint_tile(u - 1, v, ArenaClassMb);
        paint_tile(u, v, ArenaClassMb);
    } else {
        v >>= 1;                                    // one tile row, slot A in both tiles
        paint_tile(u - 1, v, ArenaClassMa);
        paint_tile(u, v, ArenaClassMa);
    }
}

// ------------------------------------------------------ cycle positions ---
// World pixel position of cycle i's ground centre, into CycPX / CycPY.
// The cycle slides from its cell (CycBX / CycBY, see cell_base) towards the
// one it is entering (direction CycDU / CycDV, see aim). In half-tile units a
// straight move is (+-1, +-1) and a side-jump (+-2, 0) or (0, +-2).
// No multiply or divide here: this runs for every cycle on every frame.
static void cell_base(unsigned char i) {
    CycBX[i] = ((int)CycX[i] - CycY[i] + ArU0) << 3;
    CycBY[i] = (((int)CycX[i] + CycY[i] + (ArVh << 1)) << 2) + 4;
}

static void aim(unsigned char i) {
    CycDU[i] = (signed char)(CycNX[i] - CycNY[i]) - (signed char)(CycX[i] - CycY[i]);
    CycDV[i] = (signed char)(CycNX[i] + CycNY[i]) - (signed char)(CycX[i] + CycY[i]);
}

static void cycle_pos(unsigned char i) {
    // Statics, not stack variables: SDCC's code for them is about twice as fast.
    static unsigned char st, o;
    static signed char d;
    static int x;
    st = CycStep[i];
    x = CycBX[i];
    if (st) {
        o = StepOX[i][st];
        d = CycDU[i];
        if (d == 2 || d == -2) o <<= 1;
        if (d > 0) x += o; else if (d < 0) x -= o;
    }
    CycPX[i] = x;
    x = CycBY[i];
    if (st) {
        o = StepOY[i][st];
        d = CycDV[i];
        if (d == 2 || d == -2) o <<= 1;
        if (d > 0) x += o; else if (d < 0) x -= o;
    }
    CycPY[i] = x;
}

static void update_positions(void) {
    unsigned char i;
    for (i = 0; i < NumCyc; i++) cycle_pos(i);
}

// ------------------------------------------------------------ scrolling ---
// When the camera crosses a tile boundary, one world column and / or row is
// turned into tilemap words (fill_*), then copied to the tilemap during
// VBlank (put_*) together with the new scroll position. The left screen
// column is blanked while scrolling, which hides the tilemap column that is
// being replaced.
static void fill_col(unsigned char tx) {            // rows WinT..WinT+27
    const unsigned int *p = World + RowOff[WinT] + tx;
    unsigned int *out = ColBuf;
    unsigned char i;
    for (i = 28; i; i--) {
        *out++ = ClassTiles[*p];
        p += WorldW;
    }
}

static void put_col(unsigned char tx) {
    unsigned char y = WinT >= 28 ? WinT - 28 : WinT;
    unsigned char n = 28 - y;
    tx &= 31;
    SMS_loadTileMapColumn(tx, y, ColBuf, n);
    if (y) SMS_loadTileMapColumn(tx, 0, ColBuf + n, y);
}

static void fill_row(unsigned char ty) {            // columns WinL..WinL+31
    const unsigned int *p = World + RowOff[ty] + WinL;
    unsigned int *out = RowBuf;
    unsigned char i;
    for (i = 32; i; i--) *out++ = ClassTiles[*p++];
}

static void put_row(unsigned char ty) {
    unsigned char x = WinL & 31, n = 32 - x;
    if (ty >= 28) ty -= 28;
    SMS_VRAMmemcpy(XYtoADDR(x, ty), RowBuf, (unsigned int)n << 1);
    if (x) SMS_VRAMmemcpy(XYtoADDR(0, ty), RowBuf + n, (unsigned int)x << 1);
}

static void flush_pending(void) {
    if (PendCol != 0xFF) { put_col(PendCol); PendCol = 0xFF; }
    if (PendRow != 0xFF) { put_row(PendRow); PendRow = 0xFF; }
}

static void apply_scroll(void) {
    SMS_setBGScrollX((unsigned char)(0 - CamX));
    SMS_setBGScrollY((unsigned char)CamY);          // CamMaxY is far below 224
}

// Camera at rest at the top left: menus and arenas that fit the screen.
static void camera_reset(void) {
    CamX = CamY = 0;
    WinL = WinT = 0;
    PendCol = PendRow = 0xFF;
    Scrolling = 0;
    apply_scroll();
    SMS_VDPturnOffFeature(VDPFEATURE_LEFTCOLBLANK);
}

// Follow player 1. With snap the camera jumps there (round start); otherwise
// it moves at most 4 pixels a frame, so the tilemap window never has to
// shift by more than one column and one row.
static void camera_update(unsigned char snap) {
    int tx, ty;
    unsigned char k, want;
    if (!Scrolling) return;
    tx = CycPX[0] - 132;                            // centre of the 248 visible pixels
    ty = CycPY[0] - 96;
    if (tx < 8) tx = 8;
    if (tx > CamMaxX) tx = CamMaxX;
    if (ty < 0) ty = 0;
    if (ty > CamMaxY) ty = CamMaxY;
    if (snap) {
        CamX = tx;
        CamY = ty;
        k = (unsigned char)(CamX >> 3);
        WinL = (CamX & 7) ? k + 1 : k;
        k = (unsigned char)(CamY >> 3);
        WinT = k ? k - 1 : 0;
        if (WinT > WorldH - 28) WinT = WorldH - 28;
        return;
    }
    if (tx > CamX + 4) tx = CamX + 4;
    if (tx < CamX - 4) tx = CamX - 4;
    if (ty > CamY + 4) ty = CamY + 4;
    if (ty < CamY - 4) ty = CamY - 4;
    CamX = tx;
    CamY = ty;

    // Columns: with the camera at 8k + r the screen needs k+1..k+32, or only
    // k+1..k+31 when r is 0 (column k is then under the blanked strip).
    k = (unsigned char)(CamX >> 3);
    if (CamX & 7) want = k + 1;
    else want = (WinL == k || WinL == k + 1) ? WinL : k;
    if (want > WinL)      { WinL++; PendCol = WinL + 31; }
    else if (want < WinL) { WinL--; PendCol = WinL; }
    // Rows: the screen needs k..k+24; keep one spare row above.
    k = (unsigned char)(CamY >> 3);
    want = k ? k - 1 : 0;
    if (want > WorldH - 28) want = WorldH - 28;
    if (want > WinT)      { WinT++; PendRow = WinT + 27; }
    else if (want < WinT) { WinT--; PendRow = WinT; }
    if (PendCol != 0xFF) fill_col(PendCol);
    if (PendRow != 0xFF) fill_row(PendRow);
}

// Fill the whole tilemap window from the world.
static void draw_arena(void) {
    unsigned char ty, rows = Scrolling ? 28 : 24;
    for (ty = WinT; ty != (unsigned char)(WinT + rows); ty++) {
        fill_row(ty);
        put_row(ty);
    }
}

// Put the world back on a screen row that text was printed over.
static void restore_row(unsigned char y) {
    y += (unsigned char)(CamY >> 3);
    fill_row(y);
    put_row(y);
}

static void message(const char *s) {
    clear_row(MSG_ROW);
    print_centred(MSG_ROW, s);
}

// Versus arenas leave rows free for the HUD, so it stays up. Over a scrolling
// arena it covers the picture: it is shown while the camera is at rest
// (READY, game over) and removed with hide_hud() when the round starts.
static void draw_hud(void) {
    if (Scrolling) {
        flush_pending();
        clear_row(0);
        clear_row(1);
    }
    if (OptVersus) {
        print_at(2, 1, "P1");
        print_digit(5, 1, Score[0]);
        print_at(25, 1, "P2");
        print_digit(28, 1, Score[1]);
    } else {
        print_at(2, 1, "LEVEL");
        print_digit(8, 1, Level_ + 1);
        print_at(23, 1, "LIVES");
        print_digit(29, 1, Lives);
    }
    print_centred(1, Ar->name);
    fill_screen_row(2, TILE_HUD_EDGE_H | TILE_FLIPPED_Y);
    fill_screen_row(22, TILE_HUD_EDGE_H);
}

static void hide_hud(void) {
    static const unsigned char rows[5] = { 0, 1, 2, 22, MSG_ROW };
    unsigned char i;
    if (!Scrolling) { clear_row(MSG_ROW); return; }
    for (i = 0; i < 5; i++) restore_row(rows[i]);
}

// --------------------------------------------------------------- cycles ---
#define TRAIL_STATE(i) ((i) ? CELL_TRAIL_P2 : CELL_TRAIL_P1)

#define CELL(cx, cy) (((unsigned int)(cy) << 5) + (cx))

static unsigned char cell_free(unsigned char cx, unsigned char cy) {
    if (cx >= ArN || cy >= ArN) return 0;           // also catches wrap below 0
    return Grid[CELL(cx, cy)] == CELL_FLOOR;
}

// Free cells ahead of (cx, cy) in direction dir, capped. The wall ring
// stops the walk, so there is no need to check the grid's bounds.
static const signed char DirStep[4] = {1, ARENA_STRIDE, -1, -ARENA_STRIDE};
static unsigned char free_run(unsigned char cx, unsigned char cy, unsigned char dir) {
    const unsigned char *p = Grid + CELL(cx, cy);
    signed char step = DirStep[dir];
    unsigned char n = 0;
    while (n < 8) {
        p += step;
        if (*p != CELL_FLOOR) break;
        n++;
    }
    return n;
}

// The CPU plans its next move while it is still riding into a cell (see
// think), so it looks around from the cell being entered, CycNX / CycNY.
static unsigned char ai_pick(unsigned char i) {
    unsigned char d = CycDir[i];
    unsigned char dl = (d + 3) & 3, dr = (d + 1) & 3;
    unsigned char f = free_run(CycNX[i], CycNY[i], d);
    unsigned char l = free_run(CycNX[i], CycNY[i], dl);
    unsigned char r = free_run(CycNX[i], CycNY[i], dr);
    unsigned char side, sideRun;
    if (l > r || (l == r && (rnd() & 1))) { side = dl; sideRun = l; }
    else                                  { side = dr; sideRun = r; }
    if (f == 0) return side;
    if (f < 3 && sideRun > f) return side;
    if (sideRun >= 3 && (rnd() & 15) == 0) return side;
    return d;
}

static void tail_push(unsigned char i, unsigned int cell) {
    Tail[i][TailHead[i]] = cell;
    TailHead[i] = (TailHead[i] + 1) & (TAIL_MAX - 1);
    TailLen[i]++;
}

// With two cycles each gets a full animated set; with more, VRAM only has
// room for one animation frame each.
static void load_cycle_sprites(void) {
    unsigned char i;
    unsigned int set, bytes = NumCyc <= 2 ? GFX_CYCLE_SET_BYTES : GFX_CYCLE_HALF_BYTES;
    SMS_mapROMBank(gfx_sprite_tiles_bin_bank);
    for (i = 0; i < NumCyc; i++) {
        set = (i ? GFX_CYCLE_TYPES : 0) + CycType[i];
        SMS_loadTiles(gfx_sprite_tiles_bin + set * GFX_CYCLE_SET_BYTES,
                      NumCyc <= 2 ? i * 32 : i * 16, bytes);
    }
    SMS_loadTiles(gfx_sprite_tiles_bin + GFX_CRASH_OFFSET, 64, GFX_CRASH_BYTES);
    SMS_loadTiles(gfx_sprite_tiles_bin + GFX_MARKER_OFFSET, GFX_MARKER_TILE, GFX_MARKER_BYTES);
}

static void start_round(void) {
    unsigned int n;
    unsigned char i, k;
    const unsigned char *start;
    SMS_displayOff();
    hide_sprites();

    if (OptVersus) {
        Arena = OptArena;
        NumCyc = 2;
        CycType[0] = OptType[0];
        CycType[1] = OptType[1];
        CycHuman[0] = CycHuman[1] = 1;
    } else {
        const Level *lv = &Levels[Level_];
        Arena = lv->arena;
        NumCyc = lv->count + 1;
        CycType[0] = OptType[0];
        CycHuman[0] = 1;
        for (i = 1; i < NumCyc; i++) {
            CycType[i] = lv->type[i - 1];
            CycHuman[i] = 0;
        }
    }
#ifdef AUTOTEST
    CycHuman[0] = CycHuman[1] = 0;
#endif

    load_cycle_sprites();

    camera_reset();
    Ar = &Arenas[Arena];
    ArN = Ar->n;
    ArU0 = Ar->u0;
    ArVh = Ar->v0 >> 1;
    WorldW = Ar->w;
    WorldH = Ar->h;
    Scrolling = Ar->scroll;
    CamMaxX = ((int)WorldW << 3) - 256;
    CamMaxY = ((int)WorldH << 3) - 192;
    for (i = 0, n = 0; i < WorldH; i++, n += WorldW) RowOff[i] = n;
    ClassTiles = ArenaClassTiles[Ar->size];
    if (TilesLoaded != Ar->size) {                  // small and big arenas have their own tiles
        const ArenaTileSet *ts = &ArenaTileSets[Ar->size];
        SMS_mapROMBank(ts->a_bank);
        SMS_loadTiles(ts->a, GFX_SET_A_TILE, ts->a_size);
        if (ts->b_size) {
            SMS_mapROMBank(ts->b_bank);
            SMS_loadTiles(ts->b, GFX_SET_B_TILE, ts->b_size);
        }
        TilesLoaded = Ar->size;
    }

    SMS_mapROMBank(Ar->cells_bank);
    for (n = 0; n < (unsigned int)ArN * ARENA_STRIDE; n++) Grid[n] = Ar->cells[n];
    for (i = 0; i < NumCyc; i++) {
        start = ArenaStarts[Ar->size][i];
        CycX[i] = CycNX[i] = start[0];
        CycY[i] = CycNY[i] = start[1];
        CycDir[i] = CycWant[i] = start[2];
        CycSteps[i] = CycleTypes[CycType[i]].steps;
        for (k = 0; k < CycSteps[i]; k++) {
            StepOX[i][k] = (unsigned char)(k << 3) / CycSteps[i];
            StepOY[i][k] = (unsigned char)(k << 2) / CycSteps[i];
        }
        CycStep[i] = 0;
        CycAlive[i] = 1;
        CycBoom[i] = 0;
        CycCount[i] = 0;
        CycJump[i] = 0;
        CycBoost[i] = 0;
        CycDU[i] = CycDV[i] = 0;
        cell_base(i);
        Order[i] = i;
        TailHead[i] = TailLen[i] = 0;
        Grid[CELL(CycX[i], CycY[i])] = TRAIL_STATE(i);
        tail_push(i, CELL(CycX[i], CycY[i]));
    }

    SMS_mapROMBank(Ar->tiles_bank);
    memcpy(World, Ar->tiles, ((unsigned int)WorldW * WorldH) << 1);
    // The class map's bank stays mapped for the whole round: paint_tile reads
    // it whenever a cell changes.
    ClassMap = Ar->map;
    SMS_mapROMBank(Ar->map_bank);
    clear_screen();
    for (i = 0; i < NumCyc; i++) paint_cell(CycX[i], CycY[i], TRAIL_STATE(i));
    update_positions();
    camera_update(1);
    if (Scrolling) SMS_VDPturnOnFeature(VDPFEATURE_LEFTCOLBLANK);
    apply_scroll();
    draw_arena();
    draw_hud();
    message("READY!");
    music_play(SONG_GAME);
    SMS_displayOn();
    State = ST_READY;
    StateTimer = 70;
}

static void start_match(void) {
    SMS_displayOff();
    Score[0] = Score[1] = 0;
    Level_ = 0;
    Lives = START_LIVES;
#if defined(AUTOTEST) && !defined(AUTOTEST_VERSUS)
    Level_ = AUTOTEST_LEVEL;
#endif
    start_round();
}

// Steering for a human. Every arrow is one fixed direction on the screen:
// the grid is drawn at 45 degrees, so the pad is read turned an eighth
// anticlockwise. A cycle riding away from the viewer to the left is going
// "up", one coming towards the viewer to the right is going "down".
//      UP = up-left (NW)         RIGHT = up-right (NE)
//      LEFT = down-left (SW)     DOWN = down-right (SE)
// The arrow for the current heading changes nothing and the opposite one is
// refused (no U-turns). Holding button 1 speeds the cycle up. On a cycle that
// can side-jump, an arrow pressed while button 2 is held jumps to that side.
// Cycle 0 reads controller 1, cycle 1 reads controller 2.
static void read_input(unsigned char i) {
    unsigned char d = CycDir[i];
    unsigned char want = CycWant[i];
    unsigned char nx, ny;
    unsigned char k = (unsigned char)(i ? (Keys >> 6) : Keys) & 0x3F;
    unsigned char h = (unsigned char)(i ? (Held >> 6) : Held) & 0x3F;
    CycBoost[i] = h & PORT_A_KEY_1;                 // held: speed up
    if (!(k & 0x0F)) return;
    if (k & PORT_A_KEY_DOWN)       want = 0;
    else if (k & PORT_A_KEY_LEFT)  want = 1;
    else if (k & PORT_A_KEY_UP)    want = 2;
    else                           want = 3;
    if (!((want ^ d) & 1)) return;                  // same way, or a U-turn
    if ((h & PORT_A_KEY_2) && CycleTypes[CycType[i]].jump) {
        // Shifter with button 2 held: the arrow side-jumps instead of turning.
        CycJump[i] = (want == ((d + 3) & 3)) ? 1 : 2;
        return;
    }
    CycWant[i] = want;

    // Early in a step the cycle has barely left the cell centre: turn right
    // away instead of waiting a whole cell. Give back the cell it had claimed.
    if (State == ST_PLAY && CycAlive[i] && want != d &&
        CycStep[i] != 0 && CycStep[i] < (CycSteps[i] >> 1)) {
        nx = CycX[i] + DirCX[want];
        ny = CycY[i] + DirCY[want];
        if (cell_free(nx, ny)) {
            Grid[CELL(CycNX[i], CycNY[i])] = CELL_FLOOR;
            Grid[CELL(nx, ny)] = TRAIL_STATE(i);
            CycNX[i] = nx;
            CycNY[i] = ny;
            CycDir[i] = want;
            aim(i);
            sfx_blip(0x60 + (i << 4));
        }
    }
}

static void read_inputs(void) {
    unsigned char i;
    for (i = 0; i < 2; i++)
        if (CycHuman[i]) read_input(i);
}

// Take cycle i's trail off a cell.
static void erase_cell(unsigned int cell, unsigned char i) {
    Grid[cell] = CELL_FLOOR;
    paint_cell(cell & (ARENA_STRIDE - 1), cell >> 5, -(signed char)TRAIL_STATE(i));
}

// Called when cycle i reaches the centre of a new cell.
static void arrive(unsigned char i) {
    const CycleType *t = &CycleTypes[CycType[i]];
    unsigned int prev = CELL(CycX[i], CycY[i]);
    unsigned int old;
    CycX[i] = CycNX[i];
    CycY[i] = CycNY[i];
    cell_base(i);
    paint_cell(CycX[i], CycY[i], TRAIL_STATE(i));
    CycCount[i]++;

    if (t->trail == TRAIL_FADE) {
        tail_push(i, CELL(CycX[i], CycY[i]));
        if (TailLen[i] > t->len) {
            old = Tail[i][(TailHead[i] - TailLen[i]) & (TAIL_MAX - 1)];
            TailLen[i]--;
            erase_cell(old, i);
        }
    } else if (t->trail == TRAIL_DASH) {
        if (CycCount[i] % 3 == 0) erase_cell(prev, i);
    }
}

// CPU side-jump: used to slip past something dead ahead, and now and then
// just to be unpredictable. Returns 0 (no jump), 1 (left) or 2 (right).
static unsigned char ai_jump(unsigned char i) {
    unsigned char d = CycDir[i];
    unsigned char fx = CycNX[i] + DirCX[d], fy = CycNY[i] + DirCY[d];
    unsigned char dl = (d + 3) & 3, dr = (d + 1) & 3;
    unsigned char l = cell_free(fx + DirCX[dl], fy + DirCY[dl]);
    unsigned char r = cell_free(fx + DirCX[dr], fy + DirCY[dr]);
    if (!l && !r) return 0;
    if (cell_free(fx, fy)) {
        if (rnd() & 15) return 0;
    } else if ((rnd() & 3) == 0) {
        return 0;                                   // sometimes turn instead
    }
    if (l && r) return 1 + (rnd() & 1);
    return l ? 1 : 2;
}

// A CPU cycle plans its next move a few frames before it reaches the cell
// centre, and leaves it in CycWant / CycJump like a player's buttons would.
// Each cycle thinks on a different frame: several of them looking around on
// the same frame would not fit in one frame.
static void think(unsigned char i) {
    unsigned char jump = 0;
    if (CycleTypes[CycType[i]].jump) jump = ai_jump(i);
    CycJump[i] = jump;
    if (!jump) CycWant[i] = ai_pick(i);
}

// Every cycle that is at a cell centre sets off for its next cell.
static void decide(void) {
    unsigned char i, j, jump, side;
    unsigned char deciding[MAX_CYC], hit[MAX_CYC];

    for (i = 0; i < NumCyc; i++) {
        deciding[i] = hit[i] = 0;
        if (!CycAlive[i] || CycStep[i] != 0) continue;
        deciding[i] = 1;
        jump = 0;
        if (CycHuman[i] && CycWant[i] != CycDir[i]) sfx_blip(0x60 + (i << 4));
        CycDir[i] = CycWant[i];
        jump = CycJump[i];
        CycJump[i] = 0;
        CycNX[i] = CycX[i] + DirCX[CycDir[i]];
        CycNY[i] = CycY[i] + DirCY[CycDir[i]];
        if (jump) {
            // One cell forward and one sideways in a single move, keeping
            // the heading. A blocked jump is ignored: the cycle goes straight.
            side = (CycDir[i] + (jump == 1 ? 3 : 1)) & 3;
            if (cell_free(CycNX[i] + DirCX[side], CycNY[i] + DirCY[side])) {
                CycNX[i] += DirCX[side];
                CycNY[i] += DirCY[side];
                sfx_blip(0x38);
            }
        }
        aim(i);
    }
    // Head-on into the same cell on the same frame: both lose.
    for (i = 0; i < NumCyc; i++)
        for (j = i + 1; j < NumCyc; j++)
            if (deciding[i] && deciding[j] && CycNX[i] == CycNX[j] && CycNY[i] == CycNY[j])
                hit[i] = hit[j] = 1;
    for (i = 0; i < NumCyc; i++) {
        if (!deciding[i]) continue;
        if (!hit[i] && cell_free(CycNX[i], CycNY[i])) {
            Grid[CELL(CycNX[i], CycNY[i])] = TRAIL_STATE(i);       // claim it
        } else {
            CycAlive[i] = 0;
            CycBoom[i] = 32;
            sfx_crash();
        }
    }
}

static void update_cycles(void) {
    unsigned char i, any = 0;
    for (i = 0; i < NumCyc; i++)
        if (CycAlive[i] && CycStep[i] == 0) any = 1;
    if (any) decide();
    CHK(5);
    for (i = 0; i < NumCyc; i++) {
        if (!CycAlive[i]) continue;
        if (!CycHuman[i] && CycStep[i] == (unsigned char)(CycSteps[i] - 1 - i)) think(i);
        if (++CycStep[i] == CycSteps[i]) {
            CycStep[i] = 0;
            arrive(i);
        } else if (CycBoost[i] && ++CycStep[i] == CycSteps[i]) {
            // Boost: a second step this frame. Never past a cell centre in
            // one frame, so decide() still sees every arrival.
            CycStep[i] = 0;
            arrive(i);
        }
    }
}

// Has the round been decided? Versus: someone crashed. Campaign: the player
// crashed, or every CPU cycle did.
static unsigned char round_decided(void) {
    unsigned char i;
    if (!CycAlive[0]) return 1;
    if (OptVersus) return !CycAlive[1];
    for (i = 1; i < NumCyc; i++)
        if (CycAlive[i]) return 0;
    return 1;
}

// Screen position of cycle i, into ScrX / ScrY.
// Keep this as separate steps on globals: an expression such as
// "x - CamX - 8" passed straight to a function makes SDCC 4.5.0 overwrite
// the pointer it is reading CamX through (wrong high byte).
static void to_screen(unsigned char i) {
    ScrX = CycPX[i];
    ScrX -= CamX;
    ScrY = CycPY[i];
    ScrY -= CamY;
}

// Scrolling arenas: a rival that is off the screen gets a small marker on the
// screen edge, in its direction. Returns 1 if cycle i (at ScrX / ScrY) is
// off the screen.
static unsigned char draw_marker(void) {
    static int x, y;
    x = ScrX;
    y = ScrY - 4;
    if (x >= 8 && x < 256 && y >= 0 && y < 192) return 0;          // in view
    if (x < 12) x = 12;
    if (x > 250) x = 250;
    if (y < 4) y = 4;
    if (y > 186) y = 186;
    SMS_addSprite((unsigned char)(x - 3), (unsigned char)(y - 3), GFX_MARKER_TILE);
    return 1;
}

static void draw_cycle(unsigned char i) {
    static unsigned char frame;
    static int x, y;
    to_screen(i);
    if (!CycAlive[i]) {
        if (!CycBoom[i]) return;                     // explosion finished
        frame = SPRFRAME_CRASH + ((32 - CycBoom[i]) >> 3);
        CycBoom[i]--;
    } else {
        if (i && Scrolling && draw_marker()) return;
        if (NumCyc <= 2) frame = (i << 3) + (((Frame >> 2) & 1) << 2) + CycDir[i];
        else             frame = (i << 2) + CycDir[i];
    }
    // A 16x16 frame is two 8x16 sprites; each is dropped if it is off the screen.
    x = ScrX - GFX_SPRITE_AX;
    y = ScrY - GFX_SPRITE_AY;
    if (y < -15 || y > 191) return;
    frame <<= 2;
    if (x >= 0 && x < 256) SMS_addSprite((unsigned char)x, (unsigned char)y, frame);
    x += 8;
    if (x >= 0 && x < 256) SMS_addSprite((unsigned char)x, (unsigned char)y, frame + 2);
}

static void draw_cycles(void) {
    // Cycles lower on screen go first so they are drawn in front. The order
    // changes slowly, so one pass of a bubble sort per frame keeps it right.
    unsigned char n, a, b;
    for (n = 0; n + 1 < NumCyc; n++) {
        a = Order[n];
        b = Order[n + 1];
        if (CycPY[a] < CycPY[b]) { Order[n] = b; Order[n + 1] = a; }
    }
    for (n = 0; n < NumCyc; n++) draw_cycle(Order[n]);
}

// ---------------------------------------------------------------- menus ---
#define RIDER_TOP_Y     0
#define RIDER_BOTTOM_Y  176

static void load_rider_sprites(void) {
    SMS_mapROMBank(gfx_title_sprites_bin_bank);
    SMS_loadTiles(gfx_title_sprites_bin, 0, gfx_title_sprites_bin_size);
    RiderX[0] = -24;
    RiderX[1] = 300;
    RiderWait[0] = 20;
    RiderWait[1] = 70;
}

static void rider_sprite(int x, unsigned char y, unsigned char tile) {
    if (x >= 0 && x <= 248) SMS_addSprite((unsigned char)x, y, tile);
}

// Two light cycles streak across the top and bottom of the title and menu,
// each dragging a beam of light. 7 sprites per row, under the limit of 8.
static void draw_riders(void) {
    unsigned char k, f = ((Frame >> 2) & 1) << 2;
    int x;
    if (RiderWait[0]) RiderWait[0]--;
    else {
        RiderX[0] += 3;
        if (RiderX[0] > 256 + 48) { RiderX[0] = -24; RiderWait[0] = 30 + (rnd() & 63); }
    }
    x = RiderX[0];
    rider_sprite(x, RIDER_TOP_Y, RIDER_BLUE_TILE + f);
    rider_sprite(x + 8, RIDER_TOP_Y, RIDER_BLUE_TILE + f + 2);
    for (k = 1; k <= 5; k++)
        rider_sprite(x - (k << 3), RIDER_TOP_Y, k < 5 ? BEAM_BLUE_TILE : BEAM_BLUE_TILE + 2);

    if (RiderWait[1]) RiderWait[1]--;
    else {
        RiderX[1] -= 2;
        if (RiderX[1] < -64) { RiderX[1] = 264; RiderWait[1] = 30 + (rnd() & 63); }
    }
    x = RiderX[1];
    rider_sprite(x, RIDER_BOTTOM_Y, RIDER_ORANGE_TILE + f);
    rider_sprite(x + 8, RIDER_BOTTOM_Y, RIDER_ORANGE_TILE + f + 2);
    for (k = 1; k <= 5; k++)
        rider_sprite(x + 8 + (k << 3), RIDER_BOTTOM_Y, k < 5 ? BEAM_ORANGE_TILE : BEAM_ORANGE_TILE + 2);
}

static void show_title(void) {
    SMS_displayOff();
    hide_sprites();
    camera_reset();
    TilesLoaded = 0xFF;                             // the title's tiles replace the arena's
    load_rider_sprites();
    music_play(SONG_TITLE);
    SMS_mapROMBank(gfx_title_tiles_a_bin_bank);
    SMS_loadTiles(gfx_title_tiles_a_bin, GFX_SET_A_TILE, gfx_title_tiles_a_bin_size);
#if GFX_TITLE_HAS_B
    SMS_mapROMBank(gfx_title_tiles_b_bin_bank);
    SMS_loadTiles(gfx_title_tiles_b_bin, GFX_SET_B_TILE, gfx_title_tiles_b_bin_size);
#endif
    SMS_mapROMBank(gfx_title_map_bin_bank);
    SMS_loadTileMap(0, 0, gfx_title_map_bin, gfx_title_map_bin_size);
    SMS_displayOn();
    State = ST_TITLE;
}

// ---- menu
// Campaign shows two rows (game, your cycle); versus adds player 2's cycle
// and the arena. The chosen row is yellow with arrows either side of its
// value, and one line under the list explains it.
#define MENU_Y(r)       (5 + ((r) << 1))
#define MENU_HINT_Y     14
#define MENU_ROWS       (OptVersus ? 4 : 2)

static void menu_line(unsigned char y) {
    unsigned char x;
    for (x = 3; x < 29; x++) {
        goto_xy(x, y);
        SMS_setTile(TILE_HUD_EDGE_H);
    }
}

static void draw_menu_row(unsigned char r) {
    unsigned char y = MENU_Y(r);
    const char *label, *value;
    clear_row(y);
    if (r >= MENU_ROWS) return;
    switch (r) {
    case 0:
        label = "GAME";
        value = OptVersus ? "2P VERSUS" : "CAMPAIGN";
        break;
    case 1:
        label = OptVersus ? "PLAYER 1" : "YOUR CYCLE";
        value = CycleTypes[OptType[0]].name;
        break;
    case 2:
        label = "PLAYER 2";
        value = CycleTypes[OptType[1]].name;
        break;
    default:
        label = "ARENA";
        value = Arenas[OptArena].name;
        break;
    }
    if (r == MenuRow) {
        TextAttr = TILE_USE_SPRITE_PALETTE;
        print_at(15, y, "<");
        print_at(27, y, ">");
    }
    print_at(4, y, label);
    print_at(17, y, value);
    TextAttr = 0;
}

static void draw_menu_hint(void) {
    const char *hint;
    switch (MenuRow) {
    case 0:  hint = OptVersus ? "2 PLAYERS - FIRST TO 5 WINS" : "1 PLAYER - 8 LEVELS - 3 LIVES"; break;
    case 1:  hint = CycleTypes[OptType[0]].hint; break;
    case 2:  hint = CycleTypes[OptType[1]].hint; break;
    default: hint = "WHERE THE TWO OF YOU MEET"; break;
    }
    clear_row(MENU_HINT_Y);
    print_centred(MENU_HINT_Y, hint);
}

static void show_menu(void) {
    unsigned char r;
    SMS_displayOff();
    hide_sprites();
    camera_reset();
    clear_screen();
    load_rider_sprites();
    music_play(SONG_TITLE);
    SMS_setSpritePaletteColor(GFX_TEXT_INDEX, GFX_TEXT_HILITE);
    if (MenuRow >= MENU_ROWS) MenuRow = 0;
    print_centred(2, "G R I D R I D E R");
    menu_line(3);
    for (r = 0; r < 4; r++) draw_menu_row(r);
    menu_line(13);
    draw_menu_hint();
    // How the pad steers: each arrow sits at the end of the diagonal it rides
    // along. The font has no backslash; it is the slash, mirrored.
    print_at(3, 16, "STEER");
    print_at(13, 16, "UP");
    print_at(18, 16, "/ RIGHT");
    print_at(17, 17, "X");
    print_at(11, 18, "LEFT /");
    print_at(20, 18, "DOWN");
    TextAttr = TILE_FLIPPED_X;
    print_at(16, 16, "/");
    print_at(18, 18, "/");
    TextAttr = 0;
    print_centred(20, "BUTTON 1: START / BOOST IN GAME");
    SMS_displayOn();
    State = ST_MENU;
}

static void update_menu(void) {
    unsigned char old = MenuRow, r;
    unsigned char rows = MENU_ROWS;
    signed char step = 0;
    if (Keys & PORT_A_KEY_UP)   MenuRow = MenuRow ? MenuRow - 1 : rows - 1;
    if (Keys & PORT_A_KEY_DOWN) MenuRow = (MenuRow + 1 == rows) ? 0 : MenuRow + 1;
    if (MenuRow != old) {
        draw_menu_row(old);
        draw_menu_row(MenuRow);
        draw_menu_hint();
        sfx_blip(0x50);
    }
    if (Keys & PORT_A_KEY_RIGHT) step = 1;
    if (Keys & PORT_A_KEY_LEFT)  step = -1;
    if (step) {
        switch (MenuRow) {
        case 0:
            OptVersus ^= 1;
            for (r = 1; r < 4; r++) draw_menu_row(r);
            break;
        case 1:
            OptType[0] = (OptType[0] + GFX_CYCLE_TYPES + step) % GFX_CYCLE_TYPES;
            break;
        case 2:
            OptType[1] = (OptType[1] + GFX_CYCLE_TYPES + step) % GFX_CYCLE_TYPES;
            break;
        default:
            OptArena = (OptArena + ARENA_SMALL_COUNT + step) % ARENA_SMALL_COUNT;
            break;
        }
        draw_menu_row(MenuRow);
        draw_menu_hint();
        sfx_blip(0x40);
    }
    if (Keys & (PORT_A_KEY_1 | PORT_A_KEY_2)) {
        sfx_blip(0x30);
        // Give the cycles their own sprite colour back.
        SMS_mapROMBank(gfx_spr_pal_bin_bank);
        SMS_loadSpritePalette(gfx_spr_pal_bin);
        start_match();
    }
}

static void match_over(const char *msg, unsigned char won) {
    hide_sprites();
    draw_hud();
    message(msg);
    music_stop();
    music_play(won ? SONG_WIN : SONG_OVER);
    State = ST_OVER;
    StateTimer = 150;
}

static void end_round(void) {
    if (OptVersus) {
        // The survivor scores; a double crash is a draw.
        if (CycAlive[0]) Score[0]++;
        if (CycAlive[1]) Score[1]++;
        if (Score[0] >= WIN_SCORE)      match_over("P1 WINS! - PRESS 1", 1);
        else if (Score[1] >= WIN_SCORE) match_over("P2 WINS! - PRESS 1", 1);
        else start_round();
        return;
    }
    if (CycAlive[0]) {
        if (++Level_ == LEVEL_COUNT) {
            Level_--;
            match_over("ALL LEVELS CLEAR! - PRESS 1", 1);
        } else {
            start_round();
        }
    } else {
#ifndef AUTOTEST
        Lives--;
#endif
        if (Lives == 0) match_over("GAME OVER - PRESS 1", 0);
        else start_round();
    }
}

void main(void) {
    SMS_displayOff();
    sfx_init();
    TilesLoaded = 0xFF;
    SMS_setSpriteMode(SPRITEMODE_TALL);
    SMS_useFirstHalfTilesforSprites(1);
    SMS_mapROMBank(gfx_bg_pal_bin_bank);
    SMS_loadBGPalette(gfx_bg_pal_bin);
    SMS_mapROMBank(gfx_spr_pal_bin_bank);
    SMS_loadSpritePalette(gfx_spr_pal_bin);
    SMS_mapROMBank(gfx_common_tiles_bin_bank);
    SMS_loadTiles(gfx_common_tiles_bin, GFX_BG_TILE_BASE, gfx_common_tiles_bin_size);
    Seed = 0xACE1;
    OptType[1] = TYPE_SPRINTER;
#if defined(AUTOTEST)
    SMS_setFrameInterruptHandler(tick);
#ifdef AUTOTEST_VERSUS
    OptVersus = 1;
    OptArena = AUTOTEST_LEVEL;
#endif
    start_match();
#elif defined(AUTOMENU)
    MenuRow = AUTOMENU;                             // AUTOTEST=menu<row>; rows 2, 3 need versus
    OptVersus = AUTOMENU > 1;
    show_menu();
#else
    show_title();
#endif

    for (;;) {
#ifdef AUTOTEST
        EndLine = VCount;
        if (State == ST_PLAY && EndLine < 0xC0 && EndLine > EndLineMax) EndLineMax = EndLine;
#endif
        SMS_waitForVBlank();
#ifdef AUTOTEST
        if (State == ST_PLAY) {
            PlayFrames++;
            if ((unsigned char)(Ticks - LastTick) > 1) Overruns++;
        }
        LastTick = Ticks;
#endif
        apply_scroll();
        UNSAFE_SMS_copySpritestoSAT();
        flush_pending();
        SMS_initSprites();
        animate_palette();
        sfx_frame();
        music_frame();
        Keys = SMS_getKeysPressed();
        Held = SMS_getKeysStatus();
        Frame++;
        CHK(0);

        switch (State) {
        case ST_TITLE:
            Seed += Frame | 1;                       // time-to-press seeds the RNG
            if ((Frame & 31) == 0) {                 // blink "PRESS BUTTON 1"
                if (Frame & 32) clear_row(GFX_TITLE_PROMPT_ROW);
                else {
                    SMS_mapROMBank(gfx_title_map_bin_bank);
                    SMS_loadTileMap(0, GFX_TITLE_PROMPT_ROW, gfx_title_map_bin + GFX_TITLE_PROMPT_ROW * 64, 64);
                }
            }
            draw_riders();
            if (Keys & (PORT_A_KEY_1 | PORT_A_KEY_2)) show_menu();
            break;

        case ST_MENU:
            Seed += Frame | 1;
            draw_riders();
            update_menu();
            break;

        case ST_READY:
            read_inputs();
            draw_cycles();
            if (--StateTimer == 0) {
                hide_hud();
                State = ST_PLAY;
            }
            break;

        case ST_PLAY:
            read_inputs();
            update_cycles();
            CHK(1);
            if (round_decided()) {
                music_stop();
                music_play((OptVersus || CycAlive[0]) ? SONG_CLEAR : SONG_FAIL);
                State = ST_CRASH;
                StateTimer = 64;                     // explosion + short pause
            }
            update_positions();
            CHK(2);
            camera_update(0);
            CHK(3);
            draw_cycles();
            CHK(4);
            break;

        case ST_CRASH:
            camera_update(0);
            draw_cycles();
            if (--StateTimer == 0) end_round();
            break;

        case ST_OVER:
#ifdef AUTOTEST
            if (--StateTimer == 0) start_match();
#else
            if (Keys & (PORT_A_KEY_1 | PORT_A_KEY_2)) show_menu();
#endif
            break;
        }
    }
}

SMS_EMBED_SEGA_ROM_HEADER(9999, 0);
SMS_EMBED_SDSC_HEADER_AUTO_DATE(1, 0, "Daniel Merchan", "Gridrider",
                                "Isometric trail game: 8-level campaign and 2P versus");

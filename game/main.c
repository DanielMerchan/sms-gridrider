// GRIDRIDER - isometric trail game for the Sega Master System.
//
// Cycles race over a walled grid, each leaving a trail behind. Touch a wall,
// a pit, a trail or another cycle and you crash.
//   CAMPAIGN   1 player, 8 levels; each level sets the arena and the CPU
//              cycles (1 to 3 of them, of different types). 3 lives.
//   2P VERSUS  both players pick a cycle and an arena; first to 5 rounds.
//
// Build with game/build.sh. All art and the arena tables come from tools/
// (see gfx_ids.h, generated).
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
    { "SHIFTER",  "BUTTONS 1/2: SIDE-JUMP",  10, TRAIL_SOLID, 0,  1 },
};

// Campaign: arena, number of CPU cycles, and the type of each.
typedef struct {
    unsigned char arena;
    unsigned char count;
    unsigned char type[MAX_CYC - 1];
} Level;

static const Level Levels[] = {
    { ARENA_OPEN,     1, { TYPE_STRIKER,  0, 0 } },
    { ARENA_PILLARS,  1, { TYPE_PULSER,   0, 0 } },
    { ARENA_PITS,     2, { TYPE_STRIKER,  TYPE_SHIFTER, 0 } },
    { ARENA_CROSS,    2, { TYPE_PHANTOM,  TYPE_STRIKER, 0 } },
    { ARENA_GATES,    2, { TYPE_SPRINTER, TYPE_PULSER, 0 } },
    { ARENA_BRIDGES,  2, { TYPE_SHIFTER,  TYPE_PHANTOM, 0 } },
    { ARENA_FORTRESS, 3, { TYPE_STRIKER,  TYPE_PULSER, TYPE_SHIFTER } },
    { ARENA_OPEN,     3, { TYPE_SPRINTER, TYPE_PHANTOM, TYPE_SHIFTER } },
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
static unsigned char OptTurnSteer;                  // 0: pad = diagonals, 1: left/right turn
static unsigned char MenuRow;

// ---- match
static unsigned char Arena;
static unsigned char Level_;                        // campaign level, 0-based
static unsigned char Lives;
static unsigned char Score[2];                      // versus

// ---- arena
static unsigned char Grid[ARENA_N * ARENA_N];       // index = (cy << 4) + cx
static const unsigned char *ClassMap;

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
static unsigned char CycSteps[MAX_CYC];             // frames per cell
static unsigned char CycCount[MAX_CYC];             // cells travelled
static unsigned char Tail[MAX_CYC][TAIL_MAX];       // ring buffer of cells
static unsigned char TailHead[MAX_CYC], TailLen[MAX_CYC];

static unsigned char State;
static unsigned char StateTimer;
static unsigned char Frame;
static unsigned int Keys;
static unsigned int Held;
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

static void print_at(unsigned char x, unsigned char y, const char *s) {
    // The tile is built in a volatile int on purpose: with a plain
    // "TILE_FONT + i" SDCC 4.5.0 emits "inc h" without clearing h first,
    // which sets stray flip bits on the glyphs.
    volatile unsigned int tile;
    unsigned char i;
    SMS_setNextTileatXY(x, y);
    while (*s) {
        for (i = 0; FontChars[i] && FontChars[i] != *s; i++) {}
        if (!FontChars[i]) i = 0;
        tile = TILE_FONT;
        tile += i;
        SMS_setTile(tile);
        s++;
    }
}

static void print_digit(unsigned char x, unsigned char y, unsigned char n) {
    volatile unsigned int tile;
    tile = TILE_DIGIT_0;
    tile += n;
    SMS_setTileatXY(x, y, tile);
}

static void clear_row(unsigned char y) {
    SMS_VRAMmemsetW(XYtoADDR(0, y), TILE_BLANK, 64);
}

static void clear_screen(void) {
    SMS_VRAMmemsetW(XYtoADDR(0, 0), TILE_BLANK, 32 * 24 * 2);
}

static void hide_sprites(void) {
    SMS_initSprites();
    SMS_copySpritestoSAT();
}

// ---------------------------------------------------------------- arena ---
// State (0..2) of the live cell at screen cell coordinates (u, v).
static unsigned char dyn_state(int u, int v) {
    int s = (u - ARENA_U0) + (v - ARENA_V0);
    int d = (v - ARENA_V0) - (u - ARENA_U0);
    unsigned char st;
    if (s < 0 || d < 0) return 0;
    s >>= 1;
    d >>= 1;
    if (s >= ARENA_N || d >= ARENA_N) return 0;
    st = Grid[(d << 4) + s];
    return st < CELL_WALL ? st : 0;
}

static void draw_tile(unsigned char tx, unsigned char ty) {
    const ArenaClass *info =
        &ArenaClassInfo[ClassMap[((unsigned int)(ty - ARENA_ROW_TOP) << 5) + tx]];
    unsigned int idx = info->offset;
    int ua, ub;
    if (tx & 1) { ua = tx + 1; ub = tx; }
    else        { ua = tx;     ub = tx + 1; }
    if (info->ma) idx += dyn_state(ua, ty << 1) * info->ma;
    if (info->mb) idx += dyn_state(ub, (ty << 1) - 1) * info->mb;
    if (info->mc) idx += dyn_state(ub, (ty << 1) + 1) * info->mc;
    SMS_setTileatXY(tx, ty, ArenaClassTiles[idx]);
}

// Redraw the 2 or 4 screen tiles that show cell (cx, cy).
static void draw_cell(unsigned char cx, unsigned char cy) {
    unsigned char u = cx - cy + ARENA_U0;
    unsigned char v = cx + cy + ARENA_V0;
    unsigned char tx;
    for (tx = u - 1; tx != (unsigned char)(u + 1); tx++) {
        if (tx > 31) continue;
        if (v & 1) {
            draw_tile(tx, (v - 1) >> 1);
            draw_tile(tx, (v + 1) >> 1);
        } else {
            draw_tile(tx, v >> 1);
        }
    }
}

static void set_cell(unsigned char cell, unsigned char state) {
    Grid[cell] = state;
    draw_cell(cell & 15, cell >> 4);
}

static void draw_arena(void) {
    unsigned char tx, ty;
    for (ty = ARENA_ROW_TOP; ty < ARENA_ROW_TOP + ARENA_ROWS; ty++)
        for (tx = 0; tx < 32; tx++)
            draw_tile(tx, ty);
}

static void draw_hud(void) {
    unsigned char x;
    const char *name = ArenaNames[Arena];
    unsigned char len = 0;
    while (name[len]) len++;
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
    print_at((32 - len) >> 1, 1, name);
    SMS_setNextTileatXY(0, 2);
    for (x = 0; x < 32; x++) SMS_setTile(TILE_HUD_EDGE_H | TILE_FLIPPED_Y);
    SMS_setNextTileatXY(0, 22);
    for (x = 0; x < 32; x++) SMS_setTile(TILE_HUD_EDGE_H);
}

// --------------------------------------------------------------- cycles ---
#define TRAIL_STATE(i) ((i) ? CELL_TRAIL_P2 : CELL_TRAIL_P1)

static unsigned char cell_free(unsigned char cx, unsigned char cy) {
    if (cx >= ARENA_N || cy >= ARENA_N) return 0;   // also catches wrap below 0
    return Grid[(cy << 4) + cx] == CELL_FLOOR;
}

// Free cells ahead of (cx, cy) in direction dir, capped.
static unsigned char free_run(unsigned char cx, unsigned char cy, unsigned char dir) {
    unsigned char n = 0;
    while (n < 8) {
        cx += DirCX[dir];
        cy += DirCY[dir];
        if (!cell_free(cx, cy)) break;
        n++;
    }
    return n;
}

static unsigned char ai_pick(unsigned char i) {
    unsigned char d = CycDir[i];
    unsigned char dl = (d + 3) & 3, dr = (d + 1) & 3;
    unsigned char f = free_run(CycX[i], CycY[i], d);
    unsigned char l = free_run(CycX[i], CycY[i], dl);
    unsigned char r = free_run(CycX[i], CycY[i], dr);
    unsigned char side, sideRun;
    if (l > r || (l == r && (rnd() & 1))) { side = dl; sideRun = l; }
    else                                  { side = dr; sideRun = r; }
    if (f == 0) return side;
    if (f < 3 && sideRun > f) return side;
    if (sideRun >= 3 && (rnd() & 15) == 0) return side;
    return d;
}

static void tail_push(unsigned char i, unsigned char cell) {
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
}

static void start_round(void) {
    unsigned int n;
    unsigned char i;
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

    ClassMap = ArenaClassMap[Arena];
    for (n = 0; n < ARENA_N * ARENA_N; n++) Grid[n] = ArenaCells[Arena][n];
    for (i = 0; i < NumCyc; i++) {
        CycX[i] = CycNX[i] = ArenaStarts[i][0];
        CycY[i] = CycNY[i] = ArenaStarts[i][1];
        CycDir[i] = CycWant[i] = ArenaStarts[i][2];
        CycSteps[i] = CycleTypes[CycType[i]].steps;
        CycStep[i] = 0;
        CycAlive[i] = 1;
        CycBoom[i] = 0;
        CycCount[i] = 0;
        CycJump[i] = 0;
        TailHead[i] = TailLen[i] = 0;
        Grid[(CycY[i] << 4) + CycX[i]] = TRAIL_STATE(i);
        tail_push(i, (CycY[i] << 4) + CycX[i]);
    }

    load_cycle_sprites();
    clear_screen();
    draw_arena();
    draw_hud();
    print_at(13, MSG_ROW, "READY!");
    music_play(SONG_GAME);
    SMS_displayOn();
    State = ST_READY;
    StateTimer = 70;
}

static void start_match(void) {
    SMS_displayOff();
    SMS_mapROMBank(gfx_game_tiles_a_bin_bank);
    SMS_loadTiles(gfx_game_tiles_a_bin, GFX_SET_A_TILE, gfx_game_tiles_a_bin_size);
#if GFX_GAME_HAS_B
    SMS_mapROMBank(gfx_game_tiles_b_bin_bank);
    SMS_loadTiles(gfx_game_tiles_b_bin, GFX_SET_B_TILE, gfx_game_tiles_b_bin_size);
#endif
    Score[0] = Score[1] = 0;
    Level_ = 0;
    Lives = START_LIVES;
#ifdef AUTOTEST
    Level_ = AUTOTEST_LEVEL;
#endif
    start_round();
}

// Steering for a human: pad directions are absolute, buttons turn left/right
// (or side-jump left/right on a cycle that can).
// Cycle 0 reads controller 1, cycle 1 reads controller 2.
static void read_input(unsigned char i) {
    unsigned char d = CycDir[i];
    unsigned char want = CycWant[i];
    unsigned char nx, ny;
    unsigned char k = (unsigned char)(i ? (Keys >> 6) : Keys) & 0x3F;
    unsigned char h = (unsigned char)(i ? (Held >> 6) : Held) & 0x3F;
    // A fresh press wins; otherwise a held direction keeps being requested,
    // so pressing slightly early or holding through a corner still turns.
    if (OptTurnSteer) {
        // Turn mode: left/right turn relative to the cycle, like a steering
        // wheel. Held keys are ignored here or the cycle would spin.
        h = 0;
        if (k & PORT_A_KEY_LEFT)       { want = (d + 3) & 3; k = 0; }
        else if (k & PORT_A_KEY_RIGHT) { want = (d + 1) & 3; k = 0; }
        k &= PORT_A_KEY_1 | PORT_A_KEY_2;
    }
    if (k & PORT_A_KEY_RIGHT)      want = 0;
    else if (k & PORT_A_KEY_DOWN)  want = 1;
    else if (k & PORT_A_KEY_LEFT)  want = 2;
    else if (k & PORT_A_KEY_UP)    want = 3;
    else if (k & (PORT_A_KEY_1 | PORT_A_KEY_2)) {
        if (CycleTypes[CycType[i]].jump) {          // shifter: buttons side-jump
            CycJump[i] = (k & PORT_A_KEY_1) ? 1 : 2;
            return;
        }
        want = (k & PORT_A_KEY_1) ? ((d + 3) & 3) : ((d + 1) & 3);
    }
    else if (h & PORT_A_KEY_RIGHT) want = 0;
    else if (h & PORT_A_KEY_DOWN)  want = 1;
    else if (h & PORT_A_KEY_LEFT)  want = 2;
    else if (h & PORT_A_KEY_UP)    want = 3;
    if (want == ((d + 2) & 3)) return;              // no U-turns
    CycWant[i] = want;

    // Early in a step the cycle has barely left the cell centre: turn right
    // away instead of waiting a whole cell. Give back the cell it had claimed.
    if (State == ST_PLAY && CycAlive[i] && want != d &&
        CycStep[i] != 0 && CycStep[i] < (CycSteps[i] >> 1)) {
        nx = CycX[i] + DirCX[want];
        ny = CycY[i] + DirCY[want];
        if (cell_free(nx, ny)) {
            Grid[(CycNY[i] << 4) + CycNX[i]] = CELL_FLOOR;
            Grid[(ny << 4) + nx] = TRAIL_STATE(i);
            CycNX[i] = nx;
            CycNY[i] = ny;
            CycDir[i] = want;
            sfx_blip(0x60 + (i << 4));
        }
    }
}

static void read_inputs(void) {
    unsigned char i;
    for (i = 0; i < 2; i++)
        if (CycHuman[i]) read_input(i);
}

// Called when cycle i reaches the centre of a new cell.
static void arrive(unsigned char i) {
    const CycleType *t = &CycleTypes[CycType[i]];
    unsigned char prev = (CycY[i] << 4) + CycX[i];
    unsigned char old;
    CycX[i] = CycNX[i];
    CycY[i] = CycNY[i];
    draw_cell(CycX[i], CycY[i]);
    CycCount[i]++;

    if (t->trail == TRAIL_FADE) {
        tail_push(i, (CycY[i] << 4) + CycX[i]);
        if (TailLen[i] > t->len) {
            old = Tail[i][(TailHead[i] - TailLen[i]) & (TAIL_MAX - 1)];
            TailLen[i]--;
            set_cell(old, CELL_FLOOR);
        }
    } else if (t->trail == TRAIL_DASH) {
        if (CycCount[i] % 3 == 0) set_cell(prev, CELL_FLOOR);
    }
}

// CPU side-jump: used to slip past something dead ahead, and now and then
// just to be unpredictable. Returns 0 (no jump), 1 (left) or 2 (right).
static unsigned char ai_jump(unsigned char i) {
    unsigned char d = CycDir[i];
    unsigned char fx = CycX[i] + DirCX[d], fy = CycY[i] + DirCY[d];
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

static void update_cycles(void) {
    unsigned char i, j, jump, side;
    unsigned char deciding[MAX_CYC], hit[MAX_CYC];

    for (i = 0; i < NumCyc; i++) {
        deciding[i] = hit[i] = 0;
        if (!CycAlive[i] || CycStep[i] != 0) continue;
        deciding[i] = 1;
        jump = 0;
        if (CycHuman[i]) {
            if (CycWant[i] != CycDir[i]) sfx_blip(0x60 + (i << 4));
            CycDir[i] = CycWant[i];
            jump = CycJump[i];
        } else {
            if (CycleTypes[CycType[i]].jump) jump = ai_jump(i);
            if (!jump) CycDir[i] = CycWant[i] = ai_pick(i);
        }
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
    }
    // Head-on into the same cell on the same frame: both lose.
    for (i = 0; i < NumCyc; i++)
        for (j = i + 1; j < NumCyc; j++)
            if (deciding[i] && deciding[j] && CycNX[i] == CycNX[j] && CycNY[i] == CycNY[j])
                hit[i] = hit[j] = 1;
    for (i = 0; i < NumCyc; i++) {
        if (!deciding[i]) continue;
        if (!hit[i] && cell_free(CycNX[i], CycNY[i])) {
            Grid[(CycNY[i] << 4) + CycNX[i]] = TRAIL_STATE(i);     // claim it
        } else {
            CycAlive[i] = 0;
            CycBoom[i] = 32;
            sfx_crash();
        }
    }
    for (i = 0; i < NumCyc; i++) {
        if (CycAlive[i] && ++CycStep[i] == CycSteps[i]) {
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

static void draw_cycle(unsigned char i) {
    unsigned char d = CycDir[i];
    unsigned char x = (unsigned char)((CycX[i] - CycY[i] + ARENA_U0) << 3);
    unsigned char y = (unsigned char)(((CycX[i] + CycY[i] + ARENA_V0) << 2) + 4);
    // Slide from the current cell towards the one being entered. In screen
    // cell units a straight move is (+-1, +-1) and a side-jump (+-2, 0) or (0, +-2).
    signed char du = (signed char)(CycNX[i] - CycNY[i]) - (signed char)(CycX[i] - CycY[i]);
    signed char dv = (signed char)(CycNX[i] + CycNY[i]) - (signed char)(CycX[i] + CycY[i]);
    signed char ox = (signed char)((unsigned char)(CycStep[i] << 3) / CycSteps[i]);
    signed char oy = (signed char)((unsigned char)(CycStep[i] << 2) / CycSteps[i]);
    unsigned char frame;
    x += (unsigned char)(du * ox);
    y += (unsigned char)(dv * oy);

    if (!CycAlive[i]) {
        if (!CycBoom[i]) return;                     // explosion finished
        frame = SPRFRAME_CRASH + ((32 - CycBoom[i]) >> 3);
        CycBoom[i]--;
    } else if (NumCyc <= 2) {
        frame = (i << 3) + (((Frame >> 2) & 1) << 2) + d;
    } else {
        frame = (i << 2) + d;
    }
    SMS_addMetaSprite(x, y, GfxMetaSprites[frame]);
}

static void draw_cycles(void) {
    // Cycles lower on screen go first so they are drawn in front.
    unsigned char done = 0, n, i, best, bestv, v;
    for (n = 0; n < NumCyc; n++) {
        best = 0xFF;
        bestv = 0;
        for (i = 0; i < NumCyc; i++) {
            if (done & (1 << i)) continue;
            v = CycX[i] + CycY[i];
            if (best == 0xFF || v > bestv) { best = i; bestv = v; }
        }
        done |= 1 << best;
        draw_cycle(best);
    }
}

// ---------------------------------------------------------------- menus ---
#define RIDER_TOP_Y     4
#define RIDER_BOTTOM_Y  172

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

#define MENU_ROWS   5
#define MENU_Y(r)   (5 + (r) * 3)

static void draw_menu_row(unsigned char r) {
    unsigned char y = MENU_Y(r);
    const char *label, *value, *hint = "";
    switch (r) {
    case 0:
        label = "MODE";
        value = OptVersus ? "2P VERSUS" : "CAMPAIGN";
        hint = OptVersus ? "FIRST TO 5 ROUNDS" : "8 LEVELS - 3 LIVES";
        break;
    case 1:
        label = "P1";
        value = CycleTypes[OptType[0]].name;
        hint = CycleTypes[OptType[0]].hint;
        break;
    case 2:
        label = "P2";
        value = OptVersus ? CycleTypes[OptType[1]].name : "-";
        hint = OptVersus ? CycleTypes[OptType[1]].hint : "CPU CYCLES SET BY LEVEL";
        break;
    case 3:
        label = "ARENA";
        value = OptVersus ? ArenaNames[OptArena] : "-";
        hint = OptVersus ? "" : "ARENA SET BY LEVEL";
        break;
    default:
        label = "STEER";
        value = OptTurnSteer ? "TURN" : "DIAGONAL";
        hint = OptTurnSteer ? "LEFT/RIGHT TURN THE CYCLE" : "PAD POINTS WHERE TO GO";
        break;
    }
    clear_row(y);
    clear_row(y + 1);
    print_at(3, y, r == MenuRow ? ">" : " ");
    print_at(5, y, label);
    print_at(12, y, "<");
    print_at(14, y, value);
    print_at(24, y, ">");
    print_at(6, y + 1, hint);
}

static void show_menu(void) {
    unsigned char r;
    SMS_displayOff();
    hide_sprites();
    clear_screen();
    load_rider_sprites();
    music_play(SONG_TITLE);
    print_at(11, 3, "GRIDRIDER");
    for (r = 0; r < MENU_ROWS; r++) draw_menu_row(r);
    print_at(1, 20, "PAD: CHOOSE    BUTTON 1: START");
    SMS_displayOn();
    State = ST_MENU;
}

static void update_menu(void) {
    unsigned char old = MenuRow;
    signed char step = 0;
    if (Keys & PORT_A_KEY_UP)   MenuRow = (MenuRow + MENU_ROWS - 1) % MENU_ROWS;
    if (Keys & PORT_A_KEY_DOWN) MenuRow = (MenuRow + 1) % MENU_ROWS;
    if (MenuRow != old) {
        draw_menu_row(old);
        draw_menu_row(MenuRow);
        sfx_blip(0x50);
    }
    if (Keys & PORT_A_KEY_RIGHT) step = 1;
    if (Keys & PORT_A_KEY_LEFT)  step = -1;
    if (step) {
        switch (MenuRow) {
        case 0:
            OptVersus ^= 1;
            draw_menu_row(2);
            draw_menu_row(3);
            break;
        case 1:
            OptType[0] = (OptType[0] + GFX_CYCLE_TYPES + step) % GFX_CYCLE_TYPES;
            break;
        case 2:
            if (OptVersus) OptType[1] = (OptType[1] + GFX_CYCLE_TYPES + step) % GFX_CYCLE_TYPES;
            break;
        case 3:
            if (OptVersus) OptArena = (OptArena + ARENA_COUNT + step) % ARENA_COUNT;
            break;
        default:
            OptTurnSteer ^= 1;
            break;
        }
        draw_menu_row(MenuRow);
        sfx_blip(0x40);
    }
    if (Keys & (PORT_A_KEY_1 | PORT_A_KEY_2)) {
        sfx_blip(0x30);
        start_match();
    }
}

static void match_over(const char *msg, unsigned char won) {
    unsigned char len = 0;
    while (msg[len]) len++;
    hide_sprites();
    draw_hud();
    print_at((32 - len) >> 1, MSG_ROW, msg);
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
    start_match();
#elif defined(AUTOMENU)
    show_menu();
#else
    show_title();
#endif

    for (;;) {
        SMS_waitForVBlank();
        UNSAFE_SMS_copySpritestoSAT();
        SMS_initSprites();
        animate_palette();
        sfx_frame();
        music_frame();
        Keys = SMS_getKeysPressed();
        Held = SMS_getKeysHeld();
        Frame++;

        switch (State) {
        case ST_TITLE:
            Seed += Frame | 1;                       // time-to-press seeds the RNG
            if ((Frame & 31) == 0) {                 // blink "PRESS BUTTON 1"
                if (Frame & 32) clear_row(19);
                else {
                    SMS_mapROMBank(gfx_title_map_bin_bank);
                    SMS_loadTileMap(0, 19, gfx_title_map_bin + 19 * 64, 64);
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
                clear_row(MSG_ROW);
                State = ST_PLAY;
            }
            break;

        case ST_PLAY:
            read_inputs();
            update_cycles();
            if (round_decided()) {
                music_stop();
                music_play((OptVersus || CycAlive[0]) ? SONG_CLEAR : SONG_FAIL);
                State = ST_CRASH;
                StateTimer = 64;                     // explosion + short pause
            }
            draw_cycles();
            break;

        case ST_CRASH:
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

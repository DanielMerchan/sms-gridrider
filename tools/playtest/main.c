// Playable prototype: one-screen isometric trail duel, player vs. one CPU
// rival, using the generated art. Stand-alone on purpose: it does not touch
// the game engine in the project root. Build with tools/playtest/build.sh.
//
// Controls: D-pad steers (UP = up-right, RIGHT = down-right, DOWN = down-left,
// LEFT = up-left). Button 1 / 2 turn left / right relative to the cycle.
#include "../../lib/SMSlib.h"
#include "build/bank2.h"
#include "../../gfx_ids.h"

#define ARENA_N        16          // cells per side, including the wall ring
#define ARENA_U0       16          // u of cell (0,0): centres the diamond
#define ARENA_V0       10          // v of cell (0,0): must be even
#define ARENA_ROW_TOP  4
#define ARENA_ROW_BOT  21
#define STEP_FRAMES    10          // frames to cross one cell
#define EARLY_TURN     5           // a turn this early in a step applies at once
#define WIN_SCORE      5

#define PLAYER 0
#define RIVAL  1

#define ST_TITLE  0
#define ST_READY  1
#define ST_PLAY   2
#define ST_CRASH  3
#define ST_OVER   4

static const char FontChars[] = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ.:-!?/'";
// Pixel offset along the path for each frame of a step (x: 8px, y: 4px).
static const unsigned char StepX[STEP_FRAMES] = {0, 1, 2, 2, 3, 4, 5, 6, 6, 7};
static const unsigned char StepY[STEP_FRAMES] = {0, 0, 1, 1, 2, 2, 2, 3, 3, 4};
// Heading -> cell delta. 0=SE(+cx) 1=SW(+cy) 2=NW(-cx) 3=NE(-cy)
static const signed char DirCX[4] = {1, 0, -1, 0};
static const signed char DirCY[4] = {0, 1, 0, -1};
// Heading -> screen direction signs
static const signed char DirSX[4] = {1, -1, -1, 1};
static const signed char DirSY[4] = {1, 1, -1, -1};

static unsigned char Grid[ARENA_N * ARENA_N];

static unsigned char CycX[2], CycY[2];      // current cell
static unsigned char CycNX[2], CycNY[2];    // cell being entered
static unsigned char CycDir[2];
static unsigned char CycStep[2];
static unsigned char CycCrashed[2];
static unsigned char WantDir;               // buffered player input

static unsigned char State;
static unsigned char StateTimer;
static unsigned char Frame;
static unsigned char Score[2];
static unsigned int Keys;
static unsigned int Held;
static unsigned int Seed;

static unsigned char rnd(void) {
    Seed ^= Seed << 7;
    Seed ^= Seed >> 9;
    Seed ^= Seed << 8;
    return (unsigned char)Seed;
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

static void clear_screen(void) {
    SMS_VRAMmemsetW(XYtoADDR(0, 0), TILE_BLANK, 32 * 24 * 2);
}

// ---------------------------------------------------------------- floor ---
static unsigned char cell_state(int u, int v) {
    int s = (u - ARENA_U0) + (v - ARENA_V0);
    int d = (v - ARENA_V0) - (u - ARENA_U0);
    if (s < 0 || d < 0 || (s & 1)) return CELL_VOID;
    s >>= 1;
    d >>= 1;
    if (s >= ARENA_N || d >= ARENA_N) return CELL_VOID;
    return Grid[(d << 4) + s];
}

// Void-only tiles are skipped so the screen frame around the arena survives.
static void draw_tile(unsigned char tx, unsigned char ty) {
    unsigned char a, b, c;
    int bu;
    unsigned int tile;
    if (tx & 1) {
        a = cell_state(tx + 1, ty << 1);
        bu = tx;
    } else {
        a = cell_state(tx, ty << 1);
        bu = tx + 1;
    }
    b = cell_state(bu, (ty << 1) - 1);
    c = cell_state(bu, (ty << 1) + 1);
    if (!(a | b | c)) return;
    tile = FLOOR_TILE(a, b, c);
    if (tx & 1) tile |= TILE_FLIPPED_X;
    SMS_setTileatXY(tx, ty, tile);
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

static void draw_arena(void) {
    unsigned char tx, ty;
    for (ty = ARENA_ROW_TOP; ty <= ARENA_ROW_BOT; ty++)
        for (tx = 0; tx < 32; tx++)
            draw_tile(tx, ty);
}

// Thin frame: a line under the score row and one along the bottom.
static void draw_frame(void) {
    unsigned char x;
    SMS_setNextTileatXY(0, 2);
    for (x = 0; x < 32; x++) SMS_setTile(TILE_HUD_EDGE_H | TILE_FLIPPED_Y);
    SMS_setNextTileatXY(0, 22);
    for (x = 0; x < 32; x++) SMS_setTile(TILE_HUD_EDGE_H);
}

static void draw_scores(void) {
    print_at(2, 1, "YOU");
    SMS_setTileatXY(6, 1, TILE_DIGIT_0 + Score[PLAYER]);
    print_at(25, 1, "CPU");
    SMS_setTileatXY(29, 1, TILE_DIGIT_0 + Score[RIVAL]);
}

// --------------------------------------------------------------- cycles ---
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

static void start_round(void) {
    unsigned int i;
    SMS_displayOff();
    for (i = 0; i < ARENA_N * ARENA_N; i++) {
        unsigned char cx = i & 15, cy = i >> 4;
        Grid[i] = (cx == 0 || cy == 0 || cx == ARENA_N - 1 || cy == ARENA_N - 1)
                      ? CELL_WALL : CELL_FLOOR;
    }

    CycX[PLAYER] = 5;  CycY[PLAYER] = 11; CycDir[PLAYER] = 3;
    CycX[RIVAL]  = 10; CycY[RIVAL]  = 4;  CycDir[RIVAL]  = 1;
    for (i = 0; i < 2; i++) {
        CycStep[i] = 0;
        CycCrashed[i] = 0;
        CycNX[i] = CycX[i];
        CycNY[i] = CycY[i];
    }
    Grid[(CycY[PLAYER] << 4) + CycX[PLAYER]] = CELL_PLAYER_TRAIL;
    Grid[(CycY[RIVAL] << 4) + CycX[RIVAL]] = CELL_RIVAL_TRAIL;
    WantDir = CycDir[PLAYER];

    clear_screen();
    draw_frame();
    draw_arena();
    draw_scores();
    print_at(13, 3, "READY!");
    SMS_displayOn();
    State = ST_READY;
    StateTimer = 60;
}

static void read_player_input(void) {
    unsigned char d = CycDir[PLAYER];
    unsigned char want = WantDir;
    unsigned char nx, ny;
    // A fresh press wins; otherwise a held direction keeps being requested,
    // so pressing slightly early or holding through a corner still turns.
    if (Keys & PORT_A_KEY_RIGHT)      want = 0;
    else if (Keys & PORT_A_KEY_DOWN)  want = 1;
    else if (Keys & PORT_A_KEY_LEFT)  want = 2;
    else if (Keys & PORT_A_KEY_UP)    want = 3;
    else if (Keys & PORT_A_KEY_1)     want = (d + 3) & 3;
    else if (Keys & PORT_A_KEY_2)     want = (d + 1) & 3;
    else if (Held & PORT_A_KEY_RIGHT) want = 0;
    else if (Held & PORT_A_KEY_DOWN)  want = 1;
    else if (Held & PORT_A_KEY_LEFT)  want = 2;
    else if (Held & PORT_A_KEY_UP)    want = 3;
    if (want == ((d + 2) & 3)) return;              // no U-turns
    WantDir = want;

    // Early in a step the cycle has barely left the cell centre: turn right
    // away instead of waiting a whole cell. Give back the cell it had claimed.
    if (State == ST_PLAY && want != d &&
        CycStep[PLAYER] != 0 && CycStep[PLAYER] < EARLY_TURN) {
        nx = CycX[PLAYER] + DirCX[want];
        ny = CycY[PLAYER] + DirCY[want];
        if (cell_free(nx, ny)) {
            Grid[(CycNY[PLAYER] << 4) + CycNX[PLAYER]] = CELL_FLOOR;
            Grid[(ny << 4) + nx] = CELL_PLAYER_TRAIL;
            CycNX[PLAYER] = nx;
            CycNY[PLAYER] = ny;
            CycDir[PLAYER] = want;
        }
    }
}

// Returns non-zero when somebody crashed this frame.
static unsigned char update_cycles(void) {
    unsigned char i, crashed = 0;

    // Both cycles step in lock-step, so decisions happen on the same frame.
    if (CycStep[PLAYER] == 0) {
#ifdef AUTOTEST
        CycDir[PLAYER] = ai_pick(PLAYER);
#else
        CycDir[PLAYER] = WantDir;
#endif
        CycDir[RIVAL] = ai_pick(RIVAL);
        for (i = 0; i < 2; i++) {
            CycNX[i] = CycX[i] + DirCX[CycDir[i]];
            CycNY[i] = CycY[i] + DirCY[CycDir[i]];
            if (!cell_free(CycNX[i], CycNY[i])) CycCrashed[i] = 1;
        }
        // Head-on into the same cell: both lose.
        if (CycNX[0] == CycNX[1] && CycNY[0] == CycNY[1])
            CycCrashed[0] = CycCrashed[1] = 1;
        for (i = 0; i < 2; i++) {
            if (CycCrashed[i]) crashed = 1;
            else Grid[(CycNY[i] << 4) + CycNX[i]] = CELL_PLAYER_TRAIL + i;
        }
        if (crashed) return 1;
    }

    for (i = 0; i < 2; i++) {
        if (++CycStep[i] == STEP_FRAMES) {
            CycStep[i] = 0;
            CycX[i] = CycNX[i];
            CycY[i] = CycNY[i];
            draw_cell(CycX[i], CycY[i]);
        }
    }
    return 0;
}

static void draw_cycle(unsigned char i) {
    unsigned char d = CycDir[i];
    unsigned char x = (unsigned char)((CycX[i] - CycY[i] + ARENA_U0) << 3);
    unsigned char y = (unsigned char)(((CycX[i] + CycY[i] + ARENA_V0) << 2) + 4);
    unsigned char frame;
    if (DirSX[d] > 0) x += StepX[CycStep[i]]; else x -= StepX[CycStep[i]];
    if (DirSY[d] > 0) y += StepY[CycStep[i]]; else y -= StepY[CycStep[i]];

    if (State == ST_CRASH && CycCrashed[i]) {
        if (StateTimer < 32) return;                 // explosion finished
        frame = SPRFRAME_CRASH + ((63 - StateTimer) >> 3);
    } else {
        frame = (i ? SPRFRAME_RIVAL : SPRFRAME_PLAYER) + (((Frame >> 2) & 1) << 2) + d;
    }
    SMS_addMetaSprite(x, y, GfxMetaSprites[frame]);
}

static void draw_cycles(void) {
    // The cycle lower on screen goes first so it is drawn in front.
    unsigned char first =
        (CycX[RIVAL] + CycY[RIVAL] > CycX[PLAYER] + CycY[PLAYER]) ? RIVAL : PLAYER;
    draw_cycle(first);
    draw_cycle(first ^ 1);
}

static void show_title(void) {
    SMS_displayOff();
    SMS_initSprites();
    SMS_copySpritestoSAT();
    SMS_loadTileMap(0, 0, gfx_title_map_bin, gfx_title_map_bin_size);
    SMS_displayOn();
    State = ST_TITLE;
}

void main(void) {
    SMS_displayOff();
    SMS_setSpriteMode(SPRITEMODE_TALL);
    SMS_useFirstHalfTilesforSprites(1);
    SMS_mapROMBank(gfx_main_pal_bin_bank);
    SMS_loadBGPalette(gfx_main_pal_bin);
    SMS_loadSpritePalette(gfx_main_pal_bin);
    SMS_loadTiles(gfx_sprite_tiles_bin, 0, gfx_sprite_tiles_bin_size);
    SMS_loadTiles(gfx_bg_tiles_bin, GFX_BG_TILE_BASE, gfx_bg_tiles_bin_size);
    Seed = 0xACE1;
    show_title();

    for (;;) {
        SMS_waitForVBlank();
        UNSAFE_SMS_copySpritestoSAT();
        SMS_initSprites();
        Keys = SMS_getKeysPressed();
        Held = SMS_getKeysHeld();
        Frame++;

        switch (State) {
        case ST_TITLE:
            Seed += Frame | 1;                       // time-to-press seeds the RNG
#ifdef AUTOTEST
            if (Frame == 30) {
#else
            if (Keys & (PORT_A_KEY_1 | PORT_A_KEY_2)) {
#endif
                Score[PLAYER] = Score[RIVAL] = 0;
                start_round();
            }
            break;

        case ST_READY:
            read_player_input();
            draw_cycles();
            if (--StateTimer == 0) {
                print_at(13, 3, "      ");
                State = ST_PLAY;
            }
            break;

        case ST_PLAY:
            read_player_input();
            if (update_cycles()) {
                State = ST_CRASH;
                StateTimer = 64;                     // 32 explosion + 32 pause
            }
            draw_cycles();
            break;

        case ST_CRASH:
            draw_cycles();
            if (--StateTimer == 0) {
                // The survivor scores; a double crash is a draw.
                if (!CycCrashed[PLAYER]) Score[PLAYER]++;
                if (!CycCrashed[RIVAL]) Score[RIVAL]++;
                if (Score[PLAYER] >= WIN_SCORE || Score[RIVAL] >= WIN_SCORE) {
                    draw_scores();
                    print_at(7, 3, Score[PLAYER] >= WIN_SCORE ? "YOU WIN! - PRESS 1" : "CPU WINS - PRESS 1");
                    State = ST_OVER;
#ifdef AUTOTEST
                    StateTimer = 120;
#endif
                } else {
                    start_round();
                }
            }
            break;

        case ST_OVER:
#ifdef AUTOTEST
            if (--StateTimer == 0) { Frame = 0; show_title(); }
#else
            if (Keys & (PORT_A_KEY_1 | PORT_A_KEY_2)) show_title();
#endif
            break;
        }
    }
}

SMS_EMBED_SEGA_ROM_HEADER(9999, 0);
SMS_EMBED_SDSC_HEADER_AUTO_DATE(0, 1, "playtest", "trail duel prototype", "Player vs CPU on one screen");

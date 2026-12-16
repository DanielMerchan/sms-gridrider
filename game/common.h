// GRIDRIDER - Constants, types, tables, all game state and the random number helper.
// Part of main.c: included there, not compiled on its own (see main.c).

#define WIN_SCORE      5        // versus: rounds to win the match
#define START_LIVES    3        // campaign
#define MSG_ROW        23
#define TAIL_MAX       32
#define MAX_CYC        ARENA_MAX_CYCLES
#define PAUSE_ROW      11

// Boost energy, 0..255. Boosting burns it; every cell ridden gives a little
// back, and a lot more with a wall or a trail right beside the cycle.
#define BOOST_BURN     3        // per boosted frame: a full meter lasts 1.4 s
#define BOOST_CELL     3
#define BOOST_GRIND    20
#define THINK_EARLY    6        // frames before the end of a cell when a CPU cycle may plan
#define BOOST_MIN      32       // once empty, wait for this much (and a new press)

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

// Campaign: arena (its _2 or _3 version when there are that many CPU cycles),
// how keen they are to go for the player (0..8, chances in 8 at every cell;
// see think), their number, and their types. No type twice in a level: the
// type is also the colour.
typedef struct {
    unsigned char arena;
    unsigned char hunt;
    unsigned char count;
    unsigned char type[MAX_CYC - 1];
} Level;

static const Level Levels[] = {
    { ARENA_BIG_OPEN,       3, 1, { TYPE_STRIKER,  0, 0 } },
    { ARENA_BIG_PILLARS,    2, 1, { TYPE_PULSER,   0, 0 } },
    { ARENA_BIG_PITS_2,     4, 2, { TYPE_STRIKER,  TYPE_SHIFTER, 0 } },
    { ARENA_BIG_CROSS_2,    5, 2, { TYPE_PHANTOM,  TYPE_STRIKER, 0 } },
    { ARENA_BIG_GATES_2,    6, 2, { TYPE_SPRINTER, TYPE_PULSER, 0 } },
    { ARENA_BIG_FORTRESS_2, 6, 2, { TYPE_SHIFTER,  TYPE_PULSER, 0 } },
    { ARENA_BIG_BRIDGES_3,  7, 3, { TYPE_STRIKER,  TYPE_PULSER, TYPE_SHIFTER } },
    { ARENA_BIG_OPEN_3,     8, 3, { TYPE_SPRINTER, TYPE_PHANTOM, TYPE_STRIKER } },
};
#define VERSUS_HUNT  6          // the CPU rival in a one-player versus match
#define LEVEL_COUNT (sizeof(Levels) / sizeof(Levels[0]))

static const char FontChars[] = GFX_FONT_CHARS;
// Heading -> cell delta. 0=SE(+cx) 1=SW(+cy) 2=NW(-cx) 3=NE(-cy)
static const signed char DirCX[4] = {1, 0, -1, 0};
static const signed char DirCY[4] = {0, 1, 0, -1};

__sfr __at 0x7F PSGPort;
__sfr __at 0x7E VCount;                             // scanline being drawn

// ---- options chosen in the menu
static unsigned char OptVersus;                     // versus: one-screen arena, first to WIN_SCORE
static unsigned char OptCpu;                        // versus against the CPU instead of player 2
static unsigned char OptLevel;                      // campaign: level to start from
static unsigned char Reached;                       // highest level got to since switch-on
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
// The arena's tables, all in the bank Ar->info_bank (see ArenaDef)
static const unsigned char *ClassMap;
static const unsigned char *ClassMa, *ClassMb, *ClassMc;
static const unsigned int *ClassTiles;
static unsigned char ArN, ArU0, ArVh;               // cells per side, u0, v0 / 2
static unsigned char WorldW, WorldH;                // world size in tiles
static unsigned char Scrolling;
static unsigned int RowOff[ARENA_MAX_H];            // ty * WorldW
static unsigned int World[ARENA_MAX_TILES];         // ClassTiles index of every world tile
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
static unsigned char CycEnergy[MAX_CYC];            // boost energy left
static unsigned char CycTired[MAX_CYC];             // ran out: no boost for now (see BOOST_MIN)
static unsigned char CycThought[MAX_CYC];           // CPU: next move already planned
static unsigned char Hunt;                          // Level.hunt of this round
static unsigned char CycSteps[MAX_CYC];             // frames per cell
static unsigned char CycCount[MAX_CYC];             // cells travelled
static int CycBX[MAX_CYC], CycBY[MAX_CYC];          // world pixel position of the current cell
static signed char CycDU[MAX_CYC], CycDV[MAX_CYC];  // direction of the move, in half tiles
static int CycPX[MAX_CYC], CycPY[MAX_CYC];          // world pixel position (see cycle_pos)
static const unsigned char *CycArt[MAX_CYC];        // banked: the 8 frames of its type and colour
static unsigned char CycArtBank[MAX_CYC];
static unsigned char CycFrame[MAX_CYC];             // frame wanted: anim * 4 + heading
static unsigned char CycShown[MAX_CYC];             // frame in VRAM, 0xFF = none
static unsigned char Order[MAX_CYC];                // drawing order, front first
static unsigned char StepOX[MAX_CYC][16];           // pixels travelled at each step of a cell
static unsigned char StepOY[MAX_CYC][16];
static unsigned int Tail[MAX_CYC][TAIL_MAX];        // ring buffer of cells
static unsigned char TailHead[MAX_CYC], TailLen[MAX_CYC];

static unsigned char State;
static unsigned char StateTimer;
static unsigned char Frame;
static unsigned char Pal, PalTick, ExtraStep;       // 50 Hz consoles: see main()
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
// Test builds measure themselves and print the figures on the READY screen
// (draw_hud): frames that took longer than
// one VBlank period, the scanlines a frame's work takes, how deep the stack went.
static volatile unsigned char Ticks;
static unsigned char LastTick;
static unsigned int Overruns, PlayFrames;
static unsigned char Won, Lost;                     // rounds, by the self-driven player 1
static unsigned char EndLine, EndLineMax;           // scanline at which the work of a frame ended
static unsigned long LineSum;                       // of EndLine, over the frames that were in time
static const unsigned char *StackLow;               // lowest byte the stack has touched
static unsigned char Chk[6];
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

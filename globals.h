// -------------------------------------------------
// Core counters
// -------------------------------------------------
static unsigned char FrameCounter;
static unsigned short Timer;

// -------------------------------------------------
// Game state
// -------------------------------------------------
static signed char Paused;
static unsigned char GameState;
static unsigned char PrevGameState;
static unsigned char SubState;
static unsigned char GameRunning;
static unsigned char GameOver;
static unsigned char Zone;

// -------------------------------------------------
// Input
// -------------------------------------------------
static unsigned short KeysPressed;
static unsigned short KeysHeld;

// -------------------------------------------------
// Camera / scrolling
// -------------------------------------------------
static signed short CameraX;
static signed short CameraY;
static unsigned char ScrollX;
static unsigned char ScrollY;
static unsigned char CameraTarget;

// -------------------------------------------------
// World map
// -------------------------------------------------
// Hardcoded size, change only if needed
static unsigned char WorldMap[WORLD_MAP_HEIGHT * WORLD_MAP_WIDTH];

// -------------------------------------------------
// Entity's (player + enemy)
// -------------------------------------------------
static unsigned char EntityType[MAX_ENTITIES]; // Determines the type of the cycle
static unsigned short EntityTile[MAX_ENTITIES]; // The tile index based on position where the cycle is
static unsigned short EntityPrevTile[MAX_ENTITIES]; // The previous tile index based on position
static unsigned short EntityX[MAX_ENTITIES]; // Current horizontal position in pixels
static unsigned short EntityY[MAX_ENTITIES]; // Current vertical positon in pixels
static signed char EntityPixelX[MAX_ENTITIES]; // Horizontal tile pixel amount
static signed char EntityPixelY[MAX_ENTITIES]; // Vertical tile pixel amount
static signed char EntityDistX[MAX_ENTITIES]; // TODO, verify: Horizontal distance to mid tile in pixels
static signed char EntityDistY[MAX_ENTITIES];
static const unsigned char TileMidDistLut[8] = {4, 3, 2, 1, 0, 1, 2, 3};

static unsigned char EntityDir[MAX_ENTITIES]; // Direction of the cycle, check defines
static unsigned char EntityState[MAX_ENTITIES]; // Entity state, check defines 
static unsigned char EntitySubState[MAX_ENTITIES]; // TODO: Check if needed, like dying Entity substate, check defines
static unsigned char EntitySpeed[MAX_ENTITIES]; // Entity speed in pixels
static unsigned char EntityFrame[MAX_ENTITIES]; // Current animation frame index
static signed char EntityFrameTime[MAX_ENTITIES]; // The amount of time to show the current frame of animation
static unsigned short EntityTimer[MAX_ENTITIES];
static unsigned char EntityTarget[MAX_ENTITIES];
static unsigned short EntityTargetTile[MAX_ENTITIES];
static unsigned char EntityVisibility[MAX_ENTITIES];

// -------------------------------------------------
// Trail behavior
// -------------------------------------------------
static unsigned char EntityTrailMode[MAX_ENTITIES];
static unsigned char EntityTrailType[MAX_ENTITIES];
static unsigned short EntityTrailTimer[MAX_ENTITIES];
static unsigned short EntityTrailDelay[MAX_ENTITIES];

// -------------------------------------------------
// Audio
// -------------------------------------------------
static unsigned char AudioBank;
static unsigned char Track;
static unsigned char PrevTrack;
static unsigned char SfxBank;
static unsigned char Sfx;

// -------------------------------------------------
// Score / progression
// -------------------------------------------------
static unsigned long Score;
static unsigned long HighScore;
static unsigned char Difficulty;

// -------------------------------------------------
// Score system
// -------------------------------------------------
static signed short ScoreDelta;    // Score change per tick
static unsigned short ScoreTimer;  // Timer for score updates

// -------------------------------------------------
// Player status (HUD-related)
// -------------------------------------------------
static signed char Lives;          // Remaining lives (helmets)
static unsigned char SpeedLevel;   // Current speed level (0..n)

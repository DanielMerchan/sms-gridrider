// -------------------------------------------------
// Cycles
// -------------------------------------------------
#define MAX_ENTITIES           6
#define PLAYER_INDEX           0
#define ENEMY_START_INDEX      1

// -------------------------------------------------
// Isometric grid
// -------------------------------------------------
#define ISO_TILE_W             16
#define ISO_TILE_H             8
#define ISO_ORIGIN_X           0
#define ISO_ORIGIN_Y           0

// World map dimensions (must match WorldMap size)
#define WORLD_MAP_WIDTH        64
#define WORLD_MAP_HEIGHT       64

// -------------------------------------------------
// Directions
// -------------------------------------------------
#define DIRECTION_RIGHT        0
#define DIRECTION_DOWN         1
#define DIRECTION_LEFT         2
#define DIRECTION_UP           3
#define DIRECTION_NONE         255

// -------------------------------------------------
// Game states
// -------------------------------------------------
#define GAME_STATE_NONE        0
#define GAME_STATE_BOOT        1
#define GAME_STATE_INTRO       2
#define GAME_STATE_MENU        3
#define GAME_STATE_PLAY        4
#define GAME_STATE_OVER        5

// -------------------------------------------------
// Entity types
// -------------------------------------------------
#define ENTITY_EMPTY           0
#define ENTITY_PLAYER          1
#define ENTITY_ENEMY           2
#define ENTITY_TRAIL           3

// -------------------------------------------------
// Cycle types (logic only)
// -------------------------------------------------
#define CYCLE_TYPE_NONE        0
#define CYCLE_TYPE_PLAYER      1
#define CYCLE_TYPE_BIKE        2

// -------------------------------------------------
// Cycle sprite sets (visual only)
// -------------------------------------------------
#define SPRITESET_NONE         0
#define SPRITESET_PLAYER       1
#define SPRITESET_BIKE_A       2
#define SPRITESET_BIKE_B       3
#define SPRITESET_BIKE_C       4

// -------------------------------------------------
// Zones
// -------------------------------------------------
#define TOTAL_ZONES            14

// -------------------------------------------------
// Trail emission modes
// -------------------------------------------------
#define TRAIL_MODE_CONTINUOUS  0
#define TRAIL_MODE_PERIODIC    1
#define TRAIL_MODE_NONE        2

// -------------------------------------------------
// Trail types
// -------------------------------------------------
#define TRAIL_TYPE_SOLID       0
#define TRAIL_TYPE_DUAL        1
#define TRAIL_TYPE_CHUNKED     2

// -------------------------------------------------
// Entity states
// -------------------------------------------------
#define ENTITY_STATE_NONE      0
#define ENTITY_STATE_IDLE      1
#define ENTITY_STATE_MOVING    2
#define ENTITY_STATE_CRASHING  3
#define ENTITY_STATE_DEAD      4

// -------------------------------------------------
// Audio
// -------------------------------------------------
#define AUDIO_NONE             0
#define AUDIO_BGM              1

#define SFX_NONE               0
#define SFX_CONFIRM            1
#define SFX_CRASH              2
#define SFX_BANK_CONFIRM       0
#define SFX_BANK_CRASH         0

// -------------------------------------------------
// Timing (NTSC)
// -------------------------------------------------
#define TIME_NTSC

#ifdef TIME_NTSC
#define TIME_00                0
#define TIME_01                1
#define TIME_02                2
#define TIME_04                4
#define TIME_08                8
#define TIME_16                16
#define TIME_30                30
#define TIME_60                60
#define TIME_120               120
#define TIME_240               240
#define TIME_480               480
#endif

// GRIDRIDER - isometric trail game for the Sega Master System.
//
// Cycles race over a walled grid, each leaving a trail behind. Touch a wall,
// a pit, a trail or another cycle and you crash.
//   CAMPAIGN   1 player, 12 levels; each level sets the arena and the CPU
//              cycles (1 to 3 of them, of different types). 3 lives.
//              Boost energy comes back fastest beside walls and trails.
//   VS CPU     the versus game below, against a CPU cycle.
//   2P VERSUS  both players pick a cycle and an arena; first to 5 rounds.
//
//
// Campaign arenas are 32x32 cells, larger than the screen: the camera follows
// player 1 and the tilemap is refilled a column / row at a time as it moves,
// from a picture of the whole arena kept in RAM (World[], see "scrolling"). Versus arenas are 16x16 and fit the screen.
//
// Build with game/build.sh. All art and the arena tables come from tools/
// (see gfx_ids.h, generated).
//
// The game is one compilation unit: this file includes the parts below, in
// order, and holds the main loop. Functions and state stay static (private to
// the game) and the build stays a single sdcc call.
// A part may only use what the parts above it define.
#include <string.h>
#include "../lib/SMSlib.h"
#include "build/banks.h"
#include "../gfx_ids.h"
#include "../music_data.h"

#include "common.h"      // constants, types, tables, all game state and the random number helper
#include "sound.c"       // PSG sound effects and the music player
#include "screen.c"      // palette animation and camera-relative text
#include "arena.c"       // trail painting into the arena picture, and cycle pixel positions
#include "scroll.c"      // tilemap streaming, the camera, arena drawing and the HUD
#include "cycles.c"      // rounds, steering, CPU cycles, movement and cycle sprites
#include "intro.c"       // the opening: RetroCodeCats present, and four riders
#include "menus.c"       // title screen, menu, and what happens when a round or match ends

// The console's Pause button: everything stops until it is pressed again.
static void pause_game(void) {
    unsigned char c;
    for (c = 0; c < 4; c++) psg_vol(c, 15);
    clear_row(PAUSE_ROW);
    print_centred(PAUSE_ROW, "PAUSED");
    SMS_resetPauseRequest();
    while (!SMS_queryPauseRequested()) SMS_waitForVBlank();
    SMS_resetPauseRequest();
    SMS_waitForVBlank();
    restore_row(PAUSE_ROW);
#ifdef AUTOTEST
    LastTick = Ticks;
#endif
}

// 50 Hz console? The line counter is 8 bits for 262 or 313 lines, so it jumps
// back once below the picture: to 0xD5 at 60 Hz, to 0xBA at 50 Hz. (SMSlib.lib
// is built without its own detection.)
static unsigned char is_pal(void) {
    unsigned char now, before;
    SMS_waitForVBlank();
    now = VCount;
    do {
        before = now;
        now = VCount;
    } while (now >= before);
    return now < 0xD0;
}

void main(void) {
#ifdef AUTOTEST
    // Fill the free RAM between the variables and the stack with a pattern;
    // what is missing from it later is how deep the stack has been. (The top
    // 64 bytes are left alone: this function is using them.)
    unsigned char *free = (unsigned char *)STACK_FLOOR;
    do *free++ = 0xA5; while (free != (unsigned char *)0xDFB0);
#endif
    SMS_displayOff();
    sfx_init();
    TilesLoaded = 0xFF;
    TextFont = TILE_FONT;
    SMS_setSpriteMode(SPRITEMODE_TALL);
    SMS_useFirstHalfTilesforSprites(1);
    SMS_mapROMBank(gfx_bg_pal_bin_bank);
    SMS_loadBGPalette(gfx_bg_pal_bin);
    SMS_mapROMBank(gfx_spr_pal_bin_bank);
    SMS_loadSpritePalette(gfx_spr_pal_bin);
#ifdef FORCE_PAL
    Pal = 1;
#else
    Pal = is_pal();
#endif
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
#elif defined(AUTOEND)
    show_ending(AUTOEND);
#elif defined(AUTOMENU)
    MenuRow = AUTOMENU;                             // AUTOTEST=menu<row>: 0-2 campaign, 3 versus, 4 against the CPU
    OptVersus = AUTOMENU > 2;
    OptCpu = AUTOMENU > 3;
    if (OptVersus) MenuRow = 2;
    show_menu();
#else
    show_intro();
    show_title();
#endif

    for (;;) {
#ifdef AUTOTEST
        EndLine = VCount;
#endif
        SMS_waitForVBlank();
#ifdef AUTOTEST
        if (State == ST_PLAY) {
            PlayFrames++;
            if ((unsigned char)(Ticks - LastTick) > 1) Overruns++;
            else if (EndLine < 0xC0) {
                LineSum += EndLine;
                if (EndLine > EndLineMax) EndLineMax = EndLine;
            }
        }
        LastTick = Ticks;
#endif
        apply_scroll();
        UNSAFE_SMS_copySpritestoSAT();
        if (State >= ST_READY && State != ST_END) {
            upload_frames(NumCyc, 0);
            SMS_mapROMBank(Ar->info_bank);           // its place during a round
        } else if (State == ST_MENU) {
            upload_frames(NumCyc, 0);
        }
        flush_pending();
        SMS_initSprites();
        animate_palette();
        // On a 50 Hz console every fifth frame does the work of two, so the
        // game and the music keep their 60 Hz speed.
        ExtraStep = 0;
        if (Pal && ++PalTick == 5) { PalTick = 0; ExtraStep = 1; }
        sfx_frame();
        music_frame();
        if (ExtraStep) { sfx_frame(); music_frame(); }
        if (SMS_queryPauseRequested()) {
            if (State == ST_PLAY) pause_game();
            else SMS_resetPauseRequest();
        }
        Keys = SMS_getKeysPressed();
        Held = SMS_getKeysStatus();
        Frame++;
        CHK(0);
        if (Demo) {
            if (Keys & (PORT_A_KEY_1 | PORT_A_KEY_2)) { end_demo(); show_menu(); continue; }
            if (--IdleTime == 0) { end_demo(); show_title(); continue; }
        }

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
            if (Keys & (PORT_A_KEY_1 | PORT_A_KEY_2)) show_menu();
            else if (--IdleTime == 0) start_demo();
            break;

        case ST_MENU:
            Seed += Frame | 1;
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
            if (ExtraStep && !round_decided()) update_cycles();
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

        case ST_END:
            if (StateTimer) {
                if (--StateTimer == 0) music_play(SONG_TITLE);
            } else if (Keys & (PORT_A_KEY_1 | PORT_A_KEY_2)) show_menu();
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
SMS_EMBED_SDSC_HEADER_AUTO_DATE(1, 0, "RetroCodeCats", "Gridrider",
                                "Isometric trail game: 12-level campaign and versus");

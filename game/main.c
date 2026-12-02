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
#include "menus.c"       // title screen, menu, and what happens when a round or match ends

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

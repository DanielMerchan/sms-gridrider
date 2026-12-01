// Stand-alone graphics gallery ROM: shows the generated art in Emulicious
// without touching the game engine. Build with tools/gfxtest/build.sh.
#include "../../lib/SMSlib.h"
#include "build/bank2.h"
#include "../../gfx_ids.h"

static unsigned char frame;
static unsigned char anim;
static unsigned char heading;

void main(void) {
    SMS_displayOff();
    SMS_setSpriteMode(SPRITEMODE_TALL);
    SMS_useFirstHalfTilesforSprites(1);

    SMS_mapROMBank(gfx_main_pal_bin_bank);
    SMS_loadBGPalette(gfx_main_pal_bin);
    SMS_loadSpritePalette(gfx_main_pal_bin);
    SMS_loadTiles(gfx_sprite_tiles_bin, 0, gfx_sprite_tiles_bin_size);
    SMS_loadTiles(gfx_bg_tiles_bin, GFX_BG_TILE_BASE, gfx_bg_tiles_bin_size);
    SMS_loadTileMap(0, 0, gfx_title_map_bin, gfx_title_map_bin_size);

    SMS_initSprites();
    SMS_copySpritestoSAT();
    SMS_displayOn();

    for (;;) {
        SMS_waitForVBlank();
        UNSAFE_SMS_copySpritestoSAT();
        SMS_initSprites();

        frame++;
        anim = (frame >> 3) & 1;

        // One player and one rival cycle per heading, on the floor strip.
        for (heading = 0; heading < 4; heading++) {
            SMS_addMetaSprite(40 + heading * 56, 100,
                              GfxMetaSprites[SPRFRAME_PLAYER + anim * 4 + heading]);
            SMS_addMetaSprite(40 + heading * 56, 124,
                              GfxMetaSprites[SPRFRAME_RIVAL + anim * 4 + heading]);
        }
        // Crash animation, looping.
        SMS_addMetaSprite(128, 176, GfxMetaSprites[SPRFRAME_CRASH + ((frame >> 3) & 3)]);
    }
}

SMS_EMBED_SEGA_ROM_HEADER(9999, 0);
SMS_EMBED_SDSC_HEADER_AUTO_DATE(0, 1, "gfxtest", "gfx gallery", "Shows the generated art");

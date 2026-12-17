// GRIDRIDER - The opening: who made the game, and four riders crossing the dark.
// Part of main.c: included there, not compiled on its own (see main.c).
//
// It runs outside the main loop, with a small loop of its own (opening_frame),
// because nothing else happens meanwhile. Any button skips it.

#define RIDERS      4
#define RIDE_SPEED  4           // pixels across, a frame
#define RIDE_TIME   (64 + RIDERS * 16 + 8)

static unsigned char FadePal[16];

// The background palette on its way from black (level 0) to itself (level 3).
// Its bank must be mapped.
static void fade_palette(const unsigned char *pal, unsigned char level) {
    static unsigned char i, less;
    static unsigned char c;
    less = 3 - level;
    for (i = 0; i < 16; i++) {
        c = pal[i];
        FadePal[i] = ((c & 0x03) > less ? (c & 0x03) - less : 0)
                   | ((c & 0x0C) > (less << 2) ? (c & 0x0C) - (less << 2) : 0)
                   | ((c & 0x30) > (less << 4) ? (c & 0x30) - (less << 4) : 0);
    }
    SMS_loadBGPalette(FadePal);
}

// Let one frame go by, with sound. Returns whether a button was pressed.
static unsigned char opening_frame(void) {
    SMS_waitForVBlank();
    UNSAFE_SMS_copySpritestoSAT();
    sfx_frame();
    music_frame();
    if (Pal && ++PalTick == 5) { PalTick = 0; sfx_frame(); music_frame(); }
    SMS_resetPauseRequest();
    Frame++;
    Seed += Frame | 1;
    return (SMS_getKeysPressed() & (PORT_A_KEY_1 | PORT_A_KEY_2)) != 0;
}

static unsigned char hold(unsigned char frames) {
    while (frames--) if (opening_frame()) return 1;
    return 0;
}

// Fade the screen in, or out again.
static unsigned char fade(const unsigned char *pal, unsigned char bank, unsigned char in) {
    unsigned char k;
    for (k = 0; k < 4; k++) {
        SMS_mapROMBank(bank);
        fade_palette(pal, in ? k : 3 - k);
        if (hold(5)) return 1;
    }
    return 0;
}

// The picture of the two cats, with the display off: it opens and closes the game.
static void load_cats(void) {
    SMS_displayOff();
    hide_sprites();
    camera_reset();
    TilesLoaded = 0xFF;
    SMS_mapROMBank(gfx_ending_tiles_a_bin_bank);
    SMS_loadTiles(gfx_ending_tiles_a_bin, GFX_SET_A_TILE, gfx_ending_tiles_a_bin_size);
#if GFX_ENDING_HAS_B
    SMS_mapROMBank(gfx_ending_tiles_b_bin_bank);
    SMS_loadTiles(gfx_ending_tiles_b_bin, GFX_SET_B_TILE, gfx_ending_tiles_b_bin_size);
#endif
    SMS_mapROMBank(gfx_ending_map_bin_bank);
    SMS_loadTileMap(0, 0, gfx_ending_map_bin, gfx_ending_map_bin_size);
}

static unsigned char cats_present(void) {
    static unsigned char y;
    load_cats();
    for (y = 0; y < 3; y++) clear_row(y);
    for (y = 18; y < 24; y++) clear_row(y);
    print_centred(19, "RETROCODECATS");
    print_centred(21, "PRESENT");
    SMS_mapROMBank(gfx_ending_pal_bin_bank);
    fade_palette(gfx_ending_pal_bin, 0);
    music_stop();
    music_play(SONG_INTRO);
    SMS_displayOn();
    return fade(gfx_ending_pal_bin, gfx_ending_pal_bin_bank, 1)
        || hold(112)
        || fade(gfx_ending_pal_bin, gfx_ending_pal_bin_bank, 0);
}

// Four riders cross the dark screen along the diagonals of the arenas, two each
// way, and their trails stay. A trail is the same four tiles, two columns
// across and one row down each time.
static unsigned char riders_cross(void) {
    static const unsigned char type[RIDERS] = { TYPE_STRIKER, TYPE_SPRINTER, TYPE_PHANTOM, TYPE_PULSER };
    static const signed char top[RIDERS] = { 7, 2, -3, 12 };    // tile row at the left edge
    static unsigned char i, t, x, n, k, col;
    static signed char row;
    static int y;
    static unsigned int tile;
    SMS_displayOff();
    hide_sprites();
    clear_screen();
    SMS_mapROMBank(gfx_bg_pal_bin_bank);
    SMS_loadBGPalette(gfx_bg_pal_bin);
    SMS_mapROMBank(gfx_spr_pal_bin_bank);
    SMS_loadSpritePalette(gfx_spr_pal_bin);
    SMS_mapROMBank(gfx_intro_trails_bin_bank);
    SMS_loadTiles(gfx_intro_trails_bin, GFX_SET_A_TILE, gfx_intro_trails_bin_size);
    NumCyc = RIDERS;
    for (i = 0; i < RIDERS; i++) {
        set_art(i, i ? i + 1 : 5, type[i]);
        if (i) set_slot_colour(i, type[i]);
    }
    SMS_displayOn();
    for (t = 0; t < RIDE_TIME; t++) {
        if (opening_frame()) return 1;
        upload_frames(RIDERS, 0);
        SMS_initSprites();
        for (i = 0; i < RIDERS; i++) {
            n = t - (i << 4);                       // each sets off a little after the last
            if (t < (i << 4) || n >= 68) continue;
            if (n == 0) sfx_blip(0x60 - (i << 4));
            x = n << 2;
            if (i & 1) x = 255 - x;
            CycFrame[i] = ((i & 1) ? 2 : 0) | (t & 4);
            // The trail: the piece the rider has just left behind.
            if (n < 4) goto rider;
            col = (n - 4) >> 2;
            if (i & 1) col = 15 - col;
            row = top[i] + col;
            col <<= 1;
            tile = GFX_SET_A_TILE;
            tile += i << 2;
            for (k = 0; k < 4; k++) {
                if (k == 2) row++;
                if (row >= 0 && row < 24) {
                    SMS_setNextTileatXY(col + (k & 1), row);
                    SMS_setTile(tile);
                }
                tile++;
            }
        rider:
            if (n >= 64) continue;
            y = top[i];
            y = (y << 3) + (x >> 1) + 4;
            if (x >= 12 && x < 244 && y >= 12 && y < 180)
                SMS_addTwoAdjoiningSprites(x - GFX_SPRITE_AX, (unsigned char)y - GFX_SPRITE_AY, i << 2);
        }
    }
    return 0;
}

// Leaves a white screen; the title follows.
static void show_intro(void) {
    unsigned char i;
    if (cats_present() || riders_cross()) return;
    hide_sprites();
    for (i = 0; i < 16; i++) FadePal[i] = 0x3F;
    SMS_loadBGPalette(FadePal);
    sfx_crash();
    hold(4);
}

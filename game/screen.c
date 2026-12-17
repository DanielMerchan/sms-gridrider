// GRIDRIDER - Palette animation and camera-relative text.
// Part of main.c: included there, not compiled on its own (see main.c).

// Colour effects for free: rewrite a few palette entries during VBlank.
// Neon strips and pylon bands cycle, the floor grid breathes, and the cycles'
// lights flicker. Call right after SMS_waitForVBlank().
static void animate_palette(void) {
    if ((Frame & 7) == 0) {
        if (++AnimNeon == GFX_NEON_STEPS) AnimNeon = 0;
        SMS_setBGPaletteColor(GFX_NEON_INDEX, GfxNeonCycle[AnimNeon]);
        if (State != ST_MENU)                       // (there that entry is a grey)
            SMS_setSpritePaletteColor(GFX_GLOW_INDEX, GfxGlowCycle[AnimNeon % GFX_GLOW_STEPS]);
    }
    if (State == ST_TITLE) {                        // the giant cat blinks, twice at times
        if (Frame == 0 || (Frame == 14 && (Seed & 1))) SMS_setBGPaletteColor(GFX_EYES_INDEX, GFX_EYES_SHUT);
        else if (Frame == 7 || Frame == 21) SMS_setBGPaletteColor(GFX_EYES_INDEX, GFX_EYES_OPEN);
    }
    if ((Frame & 15) == 8 && State != ST_MENU && State != ST_END) {     // (these use that entry otherwise)
        if (++AnimGrid == GFX_GRID_STEPS) AnimGrid = 0;
        SMS_setBGPaletteColor(GFX_GRID_INDEX, GfxGridCycle[AnimGrid]);
    }
}

// Colour of a lone rival and its trail: four and three tones.
static void set_rival_colour(unsigned char type) {
    const unsigned char *tone = TypeColours[type];
    unsigned char k;
    for (k = 0; k < 4; k++) SMS_setSpritePaletteColor(GFX_RIVAL_INDEX + k, tone[k]);
    for (k = 0; k < 3; k++) SMS_setBGPaletteColor(GFX_TRAIL2_INDEX + k, tone[k]);
}

// Colour of rival slot 1..3 and its trail when there are several.
static void set_slot_colour(unsigned char slot, unsigned char type) {
    const unsigned char *tone = TypeColours[type];
    slot--;
    SMS_setSpritePaletteColor(RivalInks[slot][0], tone[1]);
    SMS_setSpritePaletteColor(RivalInks[slot][1], tone[2]);
    SMS_setBGPaletteColor(GFX_TRAIL2_INDEX + slot, tone[1]);
}

// What cycle i looks like: art is one of the gfx_cycles<n> files.
static void set_art(unsigned char i, unsigned char art, unsigned char type) {
    CycArt[i] = CycleArt[art] + (unsigned int)type * GFX_CYCLE_SET_BYTES;
    CycArtBank[i] = CycleArtBank[art];
    CycShown[i] = 0xFF;
}

// VBlank only: VRAM keeps just the frame each cycle is showing, 4 tiles at
// base + i * 4. Copy the ones that changed, two a frame at most (about 20
// scanlines); a third waits for the next frame.
static void upload_frames(unsigned char count, unsigned char base) {
    static unsigned char i, n;
    static unsigned int to;
    n = 2;
    for (i = 0; i < count; i++) {
        if (CycFrame[i] == CycShown[i]) continue;
        CycShown[i] = CycFrame[i];
        SMS_mapROMBank(CycArtBank[i]);
        to = base;
        to += i << 2;
        UNSAFE_SMS_load4Tiles(CycArt[i] + ((unsigned int)CycFrame[i] << 7), to);
        if (--n == 0) return;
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
    // "TextFont + i" SDCC 4.5.0 emits "inc h" without clearing h first,
    // which sets stray flip bits on the glyphs.
    volatile unsigned int tile;
    unsigned char i;
    while (*s) {
        for (i = 0; FontChars[i] && FontChars[i] != *s; i++) {}
        if (!FontChars[i]) i = 0;
        tile = TextFont;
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
    tile = TextFont + (TILE_DIGIT_0 - TILE_FONT);
    tile += n;
    tile |= TextAttr;
    goto_xy(x, y);
    SMS_setTile(tile);
}

// 1 to 19, from the left.
static void print_number(unsigned char x, unsigned char y, unsigned char n) {
    if (n > 9) {
        print_digit(x++, y, 1);
        n -= 10;
    }
    print_digit(x, y, n);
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

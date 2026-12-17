// GRIDRIDER - Title screen, menu, and what happens when a round or match ends.
// Part of main.c: included there, not compiled on its own (see main.c).

// ---------------------------------------------------------------- menus ---
static void show_title(void) {
    SMS_displayOff();
    hide_sprites();
    camera_reset();
    TilesLoaded = 0xFF;                             // the title's tiles replace the arena's
    SMS_mapROMBank(gfx_title_pal_bin_bank);         // it has its own sixteen colours
    fade_palette(gfx_title_pal_bin, 0);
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
    fade(gfx_title_pal_bin, gfx_title_pal_bin_bank, 1);
    SMS_mapROMBank(gfx_title_pal_bin_bank);         // (a button may have cut it short)
    SMS_loadBGPalette(gfx_title_pal_bin);
    State = ST_TITLE;
    IdleTime = TITLE_IDLE;
}

// Nobody presses anything at the title: the game plays a level by itself, the
// next one each time.
static void start_demo(void) {
    Demo = 1;
    DemoType = OptType[0];                          // it tries the machines too
    OptType[0] = (DemoType + DemoLevel) % GFX_CYCLE_TYPES;
    OptVersus = OptCpu = 0;
    Level_ = DemoLevel;
    if (++DemoLevel == LEVEL_COUNT) DemoLevel = 0;
    Lives = 1;
    IdleTime = DEMO_TIME;
    start_round();
}

static void end_demo(void) {
    Demo = 0;
    music_stop();
    OptType[0] = DemoType;
}

// The campaign is won: the two cats, and their thanks. whole: it was played
// from the first level.
static void show_ending(unsigned char whole) {
    load_cats();
    SMS_mapROMBank(gfx_ending_pal_bin_bank);
    SMS_loadBGPalette(gfx_ending_pal_bin);
    print_centred(18, whole ? "YOU RULE THE GRID" : "NOW PLAY IT FROM LEVEL 1!");
    music_stop();
    music_play(SONG_WIN);
    SMS_displayOn();
    State = ST_END;
    StateTimer = 90;                                // the buttons wait for a moment
}

// ---- menu
// Along the top, the three games. Under them, in the campaign, a picture of
// your machine with its speed and trail, then the level with its map and the
// rivals waiting there; in versus, both riders face to face over the arena.
// What the pad changes is on a blue bar, between arrows; labels are cyan.
#define ROW_GAME   0
#define ROW_P1     1
#define ROW_P2     2
#define ROW_LEVEL  3
#define ROW_ARENA  4
static const unsigned char MenuRows[2][4] = {       // in the order the pad visits them
    { ROW_GAME, ROW_P1, ROW_LEVEL, 0xFF },          // campaign
    { ROW_GAME, ROW_P1, ROW_P2, ROW_ARENA },        // versus
};
#define MENU_ROWS       (OptVersus ? 4 : 3)
#define CURSOR          (MenuRows[OptVersus][MenuRow])

// Tiles while the menu is up
#define MENU_PIC1_TILE  GFX_SET_A_TILE
#define MENU_MAP_TILE   (MENU_PIC1_TILE + GFX_PIC_W * GFX_PIC_H)
#define MENU_BITS_TILE  (MENU_MAP_TILE + GFX_MAP_W * GFX_MAP_H)
#define MENU_ARROW_TILE (MENU_BITS_TILE + 2 + 3 * GFX_SAMPLE_W)
#define MENU_PIC2_TILE  GFX_SET_B_TILE
#define FONT_BAR        (MENU_PIC2_TILE + GFX_PIC_W * GFX_PIC_H)
#define FONT_LABEL      (FONT_BAR + GFX_FONT_TILES)

static void label(unsigned char x, unsigned char y, const char *s) {
    TextFont = FONT_LABEL;
    print_at(x, y, s);
    TextFont = TILE_FONT;
}

static void menu_line(unsigned char y) {
    fill_screen_row(y, TILE_HUD_EDGE_H);
}

// Put w x h consecutive tiles on the screen, mirrored if attr says so.
static void put_picture(unsigned char x, unsigned char y, unsigned char w, unsigned char h,
                        unsigned int first, unsigned int attr) {
    static unsigned char row, col, width;
    static unsigned int tile, flags;
    tile = first;
    flags = attr;
    width = w;
    for (row = 0; row < h; row++)
        for (col = 0; col < width; col++) {
            SMS_setNextTileatXY(x + ((flags & TILE_FLIPPED_X) ? width - 1 - col : col), y + row);
            SMS_setTile(tile | flags);
            tile++;
        }
}

// A value, on a bar between arrows while the pad is on it. Leaves TextFont as
// it is, for callers that add to it.
static void menu_value(unsigned char x, unsigned char y, unsigned char width, const char *s, unsigned char on) {
    unsigned char i;
    TextFont = on ? FONT_BAR : TILE_FONT;
    for (i = 0; i < width + 4; i++) print_at(x + i, y, " ");
    if (on) {
        print_at(x, y, "<");
        print_at(x + width + 3, y, ">");
    }
    print_at(x + 2, y, s);
}

static void draw_games(void) {
    static const unsigned char at[3] = { 2, 13, 21 }, width[3] = { 8, 6, 9 };
    static const char * const name[3] = { "CAMPAIGN", "VS CPU", "2P VERSUS" };
    unsigned char g, i, chosen = OptVersus ? (OptCpu ? 1 : 2) : 0;
    clear_row(2);
    for (g = 0; g < 3; g++) {
        if (g == chosen && CURSOR == ROW_GAME) TextFont = FONT_BAR;
        print_at(at[g] - 1, 1, g == chosen && CURSOR == ROW_GAME ? "<" : " ");
        print_at(at[g], 1, name[g]);
        print_at(at[g] + width[g], 1, g == chosen && CURSOR == ROW_GAME ? ">" : " ");
        TextFont = TILE_FONT;
        if (g == chosen)
            for (i = 0; i < width[g]; i++) {        // the chosen one is underlined
                SMS_setNextTileatXY(at[g] + i, 2);
                SMS_setTile(TILE_HUD_EDGE_H);
            }
    }
}

// Speed and trail of a cycle type: five pips, and a sample two rows below.
static void draw_figures(unsigned char x, unsigned char y, unsigned char type, unsigned int attr) {
    static const unsigned char pips[GFX_CYCLE_TYPES] = { 3, 5, 4, 4, 3 };
    unsigned char i;
    for (i = 0; i < 5; i++) {
        SMS_setNextTileatXY(x + i, y);
        SMS_setTile((i < pips[type] ? MENU_BITS_TILE : MENU_BITS_TILE + 1) | attr);
    }
    i = CycleTypes[type].trail;
    put_picture(x, y + 2, GFX_SAMPLE_W, 1, MENU_BITS_TILE + 2 + (i == TRAIL_FADE ? GFX_SAMPLE_W : i == TRAIL_DASH ? 2 * GFX_SAMPLE_W : 0), attr);
}

static void load_picture(unsigned char pic, unsigned int tile) {
    SMS_mapROMBank(MenuPicBank[pic]);
    SMS_loadTiles(MenuPic[pic], tile, GFX_PIC_W * GFX_PIC_H * 32);
}

static void draw_p1(void) {
    load_picture(OptType[0], MENU_PIC1_TILE);
    if (OptVersus) {
        menu_value(1, 11, 8, CycleTypes[OptType[0]].name, CURSOR == ROW_P1);
        TextFont = TILE_FONT;
        draw_figures(3, 12, OptType[0], 0);
    } else {
        menu_value(14, 5, 8, CycleTypes[OptType[0]].name, CURSOR == ROW_P1);
        TextFont = TILE_FONT;
        draw_figures(22, 7, OptType[0], 0);
        clear_row(11);
        print_centred(11, CycleTypes[OptType[0]].hint);
    }
}

// The other rider of a versus match, in its colour: the sprite palette becomes
// the background's with another hue.
static void draw_p2(void) {
    const unsigned char *tone = TypeColours[OptType[1]];
    load_picture(OptType[1], MENU_PIC2_TILE);
    SMS_setSpritePaletteColor(6, tone[0]);
    SMS_setSpritePaletteColor(7, tone[1]);
    SMS_setSpritePaletteColor(8, tone[2]);
    menu_value(19, 11, 8, CycleTypes[OptType[1]].name, CURSOR == ROW_P2);
    TextFont = TILE_FONT;
    draw_figures(21, 12, OptType[1], TILE_USE_SPRITE_PALETTE);
}

static void load_map(unsigned char arena) {
    SMS_mapROMBank(MenuMapBank[arena]);
    SMS_loadTiles(MenuMap[arena], MENU_MAP_TILE, GFX_MAP_W * GFX_MAP_H * 32);
}

static void draw_level(void) {
    const Level *lv = &Levels[OptLevel];
    unsigned char i;
    load_map(lv->arena);
    menu_value(14, 15, 10, "", CURSOR == ROW_LEVEL);
    print_number(16, 15, OptLevel + 1);
    print_at(19, 15, Arenas[lv->arena].name);
    TextFont = TILE_FONT;
    NumCyc = lv->count;                             // the rivals: sprites 0..2
    for (i = 0; i < NumCyc; i++) {
        set_art(i, i + 2, lv->type[i]);
        set_slot_colour(i + 1, lv->type[i]);
    }
}

static void draw_arena_choice(void) {
    load_map(OptArena);
    menu_value(20, 17, 8, Arenas[OptArena].name, CURSOR == ROW_ARENA);
    TextFont = TILE_FONT;
}

// One of the rows, by its ROW_ number.
static void draw_row(unsigned char row) {
    switch (row) {
    case ROW_GAME:  draw_games(); break;
    case ROW_P1:    draw_p1(); break;
    case ROW_P2:    draw_p2(); break;
    case ROW_LEVEL: draw_level(); break;
    case ROW_ARENA: draw_arena_choice(); break;
    }
}

static void show_menu(void) {
    unsigned char i;
    SMS_displayOff();
    hide_sprites();
    camera_reset();
    clear_screen();
    TilesLoaded = 0xFF;
    NumCyc = 0;
    if (MenuRow >= MENU_ROWS) MenuRow = 0;
    SMS_mapROMBank(gfx_bg_pal_bin_bank);            // the title has its own
    SMS_loadBGPalette(gfx_bg_pal_bin);
    SMS_setBGPaletteColor(2, 0x3F);
    if (OptVersus) {
        SMS_loadSpritePalette(gfx_bg_pal_bin);
        SMS_setSpritePaletteColor(2, 0x3F);
    } else {
        SMS_mapROMBank(gfx_spr_pal_bin_bank);
        SMS_loadSpritePalette(gfx_spr_pal_bin);
    }
    SMS_mapROMBank(gfx_menu_bits_bin_bank);
    SMS_loadTiles(gfx_menu_bits_bin, MENU_BITS_TILE, gfx_menu_bits_bin_size);
    SMS_mapROMBank(gfx_menu_fonts_bin_bank);
    SMS_loadTiles(gfx_menu_fonts_bin, FONT_BAR, gfx_menu_fonts_bin_size);
    music_play(SONG_TITLE);

    put_picture(1, 4, GFX_PIC_W, GFX_PIC_H, MENU_PIC1_TILE, 0);
    if (OptVersus) {
        put_picture(22, 4, GFX_PIC_W, GFX_PIC_H, MENU_PIC2_TILE, TILE_USE_SPRITE_PALETTE | TILE_FLIPPED_X);
        label(3, 3, "PLAYER 1");
        label(OptCpu ? 24 : 21, 3, OptCpu ? "RIVAL" : "PLAYER 2");
        print_at(15, 7, "VS");
        label(13, 12, "SPEED");
        label(13, 14, "TRAIL");
        put_picture(12, 15, GFX_MAP_W, GFX_MAP_H, MENU_MAP_TILE, 0);
        label(6, 17, "ARENA");
    } else {
        label(14, 3, "YOUR MACHINE");
        label(16, 7, "SPEED");
        label(16, 9, "TRAIL");
        menu_line(12);
        put_picture(2, 14, GFX_MAP_W, GFX_MAP_H, MENU_MAP_TILE, 0);
        label(14, 13, "LEVEL");
        label(14, 17, "RIVALS");
    }
    // How the pad steers: each direction beside the diagonal it rides along.
    menu_line(19);
    print_at(5, 20, "UP");
    print_at(12, 20, "RIGHT");
    print_at(3, 22, "LEFT");
    print_at(12, 22, "DOWN");
    put_picture(8, 20, 1, 1, MENU_ARROW_TILE, TILE_FLIPPED_X);
    put_picture(10, 20, 1, 1, MENU_ARROW_TILE, 0);
    put_picture(8, 22, 1, 1, MENU_ARROW_TILE, TILE_FLIPPED_X | TILE_FLIPPED_Y);
    put_picture(10, 22, 1, 1, MENU_ARROW_TILE, TILE_FLIPPED_Y);
    label(19, 20, "BUTTON 1");
    print_at(19, 22, "GO / BOOST");
    for (i = 0; i < MENU_ROWS; i++) draw_row(MenuRows[OptVersus][i]);
    SMS_displayOn();
    State = ST_MENU;
}

static void update_menu(void) {
    unsigned char old = CURSOR, r;
    unsigned char rows = MENU_ROWS;
    signed char step = 0;
    if (Keys & PORT_A_KEY_UP)   MenuRow = MenuRow ? MenuRow - 1 : rows - 1;
    if (Keys & PORT_A_KEY_DOWN) MenuRow = (MenuRow + 1 == rows) ? 0 : MenuRow + 1;
    if (CURSOR != old) {
        draw_row(old);
        draw_row(CURSOR);
        sfx_blip(0x50);
    }
    if (Keys & PORT_A_KEY_RIGHT) step = 1;
    if (Keys & PORT_A_KEY_LEFT)  step = -1;
    if (step) {
        sfx_blip(0x40);
        switch (CURSOR) {
        case ROW_GAME:                              // campaign, vs CPU, 2P versus
            r = (OptVersus ? (OptCpu ? 1 : 2) : 0) + 3 + step;
            while (r >= 3) r -= 3;
            OptVersus = r != 0;
            OptCpu = r == 1;
            show_menu();                            // another layout
            return;
        case ROW_LEVEL:
            if (step > 0) OptLevel = OptLevel == LEVEL_COUNT - 1 ? 0 : OptLevel + 1;
            else          OptLevel = OptLevel ? OptLevel - 1 : LEVEL_COUNT - 1;
            break;
        case ROW_P1:
            OptType[0] = (OptType[0] + GFX_CYCLE_TYPES + step) % GFX_CYCLE_TYPES;
            break;
        case ROW_P2:
            OptType[1] = (OptType[1] + GFX_CYCLE_TYPES + step) % GFX_CYCLE_TYPES;
            break;
        default:
            OptArena = (OptArena + ARENA_SMALL_COUNT + step) % ARENA_SMALL_COUNT;
            break;
        }
        draw_row(CURSOR);
    }
    if (Keys & (PORT_A_KEY_1 | PORT_A_KEY_2)) {
        sfx_blip(0x30);
        start_match();
        return;
    }
    for (r = 0; r < NumCyc; r++) {                  // the level's rivals turn round
        CycFrame[r] = ((Frame >> 5) & 3) | (Frame & 4);
        SMS_addTwoAdjoiningSprites(172 + r * 24, 132, r << 2);
    }
}

static void match_over(const char *msg, unsigned char won) {
    hide_sprites();
    draw_hud();
    message(msg);
    music_stop();
    music_play(won ? SONG_WIN : SONG_OVER);
    State = ST_OVER;
    StateTimer = 150;
}

static void end_round(void) {
#ifdef AUTOTEST
    if (CycAlive[0]) Won++; else Lost++;
#endif
    if (Demo) {
        end_demo();
        show_title();
        return;
    }
    if (OptVersus) {
        // The survivor scores; a double crash is a draw.
        if (CycAlive[0]) Score[0]++;
        if (CycAlive[1]) Score[1]++;
        if (Score[0] >= WIN_SCORE)      match_over("P1 WINS! - PRESS 1", 1);
        else if (Score[1] >= WIN_SCORE) match_over(OptCpu ? "CPU WINS! - PRESS 1" : "P2 WINS! - PRESS 1", !OptCpu);
        else start_round();
        return;
    }
    if (CycAlive[0]) {
        if (++Level_ == LEVEL_COUNT) {
            Level_--;
#ifdef AUTOTEST
            match_over("ALL LEVELS CLEAR!", 1);
#else
            show_ending(OptLevel == 0);
            OptLevel = 0;
#endif
        } else {
            start_round();
        }
    } else {
#ifndef AUTOTEST
        Lives--;
#endif
        if (Lives == 0) {
            OptLevel = Level_;                      // the menu offers to carry on from here
            match_over("GAME OVER - PRESS 1", 0);
        }
        else start_round();
    }
}

// GRIDRIDER - Title screen, menu, and what happens when a round or match ends.
// Part of main.c: included there, not compiled on its own (see main.c).

// ---------------------------------------------------------------- menus ---
#define RIDER_TOP_Y     0
#define RIDER_BOTTOM_Y  176

static void load_rider_sprites(void) {
    SMS_mapROMBank(gfx_title_sprites_bin_bank);
    SMS_loadTiles(gfx_title_sprites_bin, 0, gfx_title_sprites_bin_size);
    RiderX[0] = -24;
    RiderX[1] = 300;
    RiderWait[0] = 20;
    RiderWait[1] = 70;
}

static void rider_sprite(int x, unsigned char y, unsigned char tile) {
    if (x >= 0 && x <= 248) SMS_addSprite((unsigned char)x, y, tile);
}

// Two light cycles streak across the top and bottom of the title and menu,
// each dragging a beam of light. 7 sprites per row, under the limit of 8.
static void draw_riders(void) {
    unsigned char k, f = ((Frame >> 2) & 1) << 2;
    int x;
    if (RiderWait[0]) RiderWait[0]--;
    else {
        RiderX[0] += 3;
        if (RiderX[0] > 256 + 48) { RiderX[0] = -24; RiderWait[0] = 30 + (rnd() & 63); }
    }
    x = RiderX[0];
    rider_sprite(x, RIDER_TOP_Y, RIDER_BLUE_TILE + f);
    rider_sprite(x + 8, RIDER_TOP_Y, RIDER_BLUE_TILE + f + 2);
    for (k = 1; k <= 5; k++)
        rider_sprite(x - (k << 3), RIDER_TOP_Y, k < 5 ? BEAM_BLUE_TILE : BEAM_BLUE_TILE + 2);

    if (RiderWait[1]) RiderWait[1]--;
    else {
        RiderX[1] -= 2;
        if (RiderX[1] < -64) { RiderX[1] = 264; RiderWait[1] = 30 + (rnd() & 63); }
    }
    x = RiderX[1];
    rider_sprite(x, RIDER_BOTTOM_Y, RIDER_ORANGE_TILE + f);
    rider_sprite(x + 8, RIDER_BOTTOM_Y, RIDER_ORANGE_TILE + f + 2);
    for (k = 1; k <= 5; k++)
        rider_sprite(x + 8 + (k << 3), RIDER_BOTTOM_Y, k < 5 ? BEAM_ORANGE_TILE : BEAM_ORANGE_TILE + 2);
}

static void show_title(void) {
    SMS_displayOff();
    hide_sprites();
    camera_reset();
    TilesLoaded = 0xFF;                             // the title's tiles replace the arena's
    load_rider_sprites();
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
    State = ST_TITLE;
}

// ---- menu
// Campaign shows two rows (game, your cycle); versus adds player 2's cycle
// and the arena. The chosen row is yellow with arrows either side of its
// value, and one line under the list explains it.
#define MENU_Y(r)       (5 + ((r) << 1))
#define MENU_HINT_Y     14
#define MENU_ROWS       (OptVersus ? 4 : 2)

static void menu_line(unsigned char y) {
    unsigned char x;
    for (x = 3; x < 29; x++) {
        goto_xy(x, y);
        SMS_setTile(TILE_HUD_EDGE_H);
    }
}

static void draw_menu_row(unsigned char r) {
    unsigned char y = MENU_Y(r);
    const char *label, *value;
    clear_row(y);
    if (r >= MENU_ROWS) return;
    switch (r) {
    case 0:
        label = "GAME";
        value = OptVersus ? "2P VERSUS" : "CAMPAIGN";
        break;
    case 1:
        label = OptVersus ? "PLAYER 1" : "YOUR CYCLE";
        value = CycleTypes[OptType[0]].name;
        break;
    case 2:
        label = "PLAYER 2";
        value = CycleTypes[OptType[1]].name;
        break;
    default:
        label = "ARENA";
        value = Arenas[OptArena].name;
        break;
    }
    if (r == MenuRow) {
        TextAttr = TILE_USE_SPRITE_PALETTE;
        print_at(15, y, "<");
        print_at(27, y, ">");
    }
    print_at(4, y, label);
    print_at(17, y, value);
    TextAttr = 0;
}

static void draw_menu_hint(void) {
    const char *hint;
    switch (MenuRow) {
    case 0:  hint = OptVersus ? "2 PLAYERS - FIRST TO 5 WINS" : "1 PLAYER - 8 LEVELS - 3 LIVES"; break;
    case 1:  hint = CycleTypes[OptType[0]].hint; break;
    case 2:  hint = CycleTypes[OptType[1]].hint; break;
    default: hint = "WHERE THE TWO OF YOU MEET"; break;
    }
    clear_row(MENU_HINT_Y);
    print_centred(MENU_HINT_Y, hint);
}

static void show_menu(void) {
    unsigned char r;
    SMS_displayOff();
    hide_sprites();
    camera_reset();
    clear_screen();
    load_rider_sprites();
    music_play(SONG_TITLE);
    SMS_setSpritePaletteColor(GFX_TEXT_INDEX, GFX_TEXT_HILITE);
    if (MenuRow >= MENU_ROWS) MenuRow = 0;
    print_centred(2, "G R I D R I D E R");
    menu_line(3);
    for (r = 0; r < 4; r++) draw_menu_row(r);
    menu_line(13);
    draw_menu_hint();
    // How the pad steers: each arrow sits at the end of the diagonal it rides
    // along. The font has no backslash; it is the slash, mirrored.
    print_at(3, 16, "STEER");
    print_at(13, 16, "UP");
    print_at(18, 16, "/ RIGHT");
    print_at(17, 17, "X");
    print_at(11, 18, "LEFT /");
    print_at(20, 18, "DOWN");
    TextAttr = TILE_FLIPPED_X;
    print_at(16, 16, "/");
    print_at(18, 18, "/");
    TextAttr = 0;
    print_centred(20, "BUTTON 1: START / BOOST IN GAME");
    SMS_displayOn();
    State = ST_MENU;
}

static void update_menu(void) {
    unsigned char old = MenuRow, r;
    unsigned char rows = MENU_ROWS;
    signed char step = 0;
    if (Keys & PORT_A_KEY_UP)   MenuRow = MenuRow ? MenuRow - 1 : rows - 1;
    if (Keys & PORT_A_KEY_DOWN) MenuRow = (MenuRow + 1 == rows) ? 0 : MenuRow + 1;
    if (MenuRow != old) {
        draw_menu_row(old);
        draw_menu_row(MenuRow);
        draw_menu_hint();
        sfx_blip(0x50);
    }
    if (Keys & PORT_A_KEY_RIGHT) step = 1;
    if (Keys & PORT_A_KEY_LEFT)  step = -1;
    if (step) {
        switch (MenuRow) {
        case 0:
            OptVersus ^= 1;
            for (r = 1; r < 4; r++) draw_menu_row(r);
            break;
        case 1:
            OptType[0] = (OptType[0] + GFX_CYCLE_TYPES + step) % GFX_CYCLE_TYPES;
            break;
        case 2:
            OptType[1] = (OptType[1] + GFX_CYCLE_TYPES + step) % GFX_CYCLE_TYPES;
            break;
        default:
            OptArena = (OptArena + ARENA_SMALL_COUNT + step) % ARENA_SMALL_COUNT;
            break;
        }
        draw_menu_row(MenuRow);
        draw_menu_hint();
        sfx_blip(0x40);
    }
    if (Keys & (PORT_A_KEY_1 | PORT_A_KEY_2)) {
        sfx_blip(0x30);
        // Give the cycles their own sprite colour back.
        SMS_mapROMBank(gfx_spr_pal_bin_bank);
        SMS_loadSpritePalette(gfx_spr_pal_bin);
        start_match();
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
    if (OptVersus) {
        // The survivor scores; a double crash is a draw.
        if (CycAlive[0]) Score[0]++;
        if (CycAlive[1]) Score[1]++;
        if (Score[0] >= WIN_SCORE)      match_over("P1 WINS! - PRESS 1", 1);
        else if (Score[1] >= WIN_SCORE) match_over("P2 WINS! - PRESS 1", 1);
        else start_round();
        return;
    }
    if (CycAlive[0]) {
        if (++Level_ == LEVEL_COUNT) {
            Level_--;
            match_over("ALL LEVELS CLEAR! - PRESS 1", 1);
        } else {
            start_round();
        }
    } else {
#ifndef AUTOTEST
        Lives--;
#endif
        if (Lives == 0) match_over("GAME OVER - PRESS 1", 0);
        else start_round();
    }
}

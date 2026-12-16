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

// Two light cycles streak across the top and bottom of the menu,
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
    SMS_mapROMBank(gfx_title_pal_bin_bank);         // it has its own sixteen colours
    SMS_loadBGPalette(gfx_title_pal_bin);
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
// The rows that apply to the chosen game, see MenuRows. The chosen row is
// yellow with arrows either side of its value, and one line under the list
// explains it. The chosen cycles turn round beside their names.
#define MENU_Y(r)       (5 + ((r) << 1))
#define MENU_HINT_Y     14
#define MENU_CYCLE_TILE 24              // after the riders' tiles

#define ROW_GAME   0
#define ROW_LEVEL  1
#define ROW_P1     2
#define ROW_P2     3
#define ROW_ARENA  4
static const unsigned char MenuRows[2][4] = {
    { ROW_GAME, ROW_LEVEL, ROW_P1, 0xFF },          // campaign
    { ROW_GAME, ROW_P1, ROW_P2, ROW_ARENA },        // versus
};
#define MENU_ROWS       (OptVersus ? 4 : 3)

static void menu_line(unsigned char y) {
    unsigned char x;
    for (x = 3; x < 29; x++) {
        goto_xy(x, y);
        SMS_setTile(TILE_HUD_EDGE_H);
    }
}

static void draw_menu_row(unsigned char r) {
    unsigned char y = MENU_Y(r), x = 17;
    const char *label, *value;
    clear_row(y);
    if (r >= MENU_ROWS) return;
    if (r == MenuRow) TextAttr = TILE_USE_SPRITE_PALETTE;
    switch (MenuRows[OptVersus][r]) {
    case ROW_GAME:
        label = "GAME";
        value = !OptVersus ? "CAMPAIGN" : OptCpu ? "VS CPU" : "2P VERSUS";
        break;
    case ROW_LEVEL:
        label = "LEVEL";
        value = Arenas[Levels[OptLevel].arena].name;
        print_digit(17, y, OptLevel + 1);
        x = 19;
        break;
    case ROW_P1:
        label = OptVersus ? "PLAYER 1" : "CYCLE";
        value = CycleTypes[OptType[0]].name;
        break;
    case ROW_P2:
        label = OptCpu ? "RIVAL" : "PLAYER 2";
        value = CycleTypes[OptType[1]].name;
        break;
    default:
        label = "ARENA";
        value = Arenas[OptArena].name;
        break;
    }
    if (r == MenuRow) {
        print_at(15, y, "<");
        print_at(28, y, ">");
    }
    print_at(3, y, label);
    print_at(x, y, value);
    TextAttr = 0;
}

static void draw_menu_hint(void) {
    const char *hint;
    switch (MenuRows[OptVersus][MenuRow]) {
    case ROW_GAME:
        hint = !OptVersus ? "1 PLAYER - 8 LEVELS" :
               OptCpu ? "1 PLAYER - FIRST TO 5 WINS" : "2 PLAYERS - FIRST TO 5 WINS";
        break;
    case ROW_LEVEL: hint = "START FROM ANY LEVEL REACHED"; break;
    case ROW_P1:    hint = CycleTypes[OptType[0]].hint; break;
    case ROW_P2:    hint = CycleTypes[OptType[1]].hint; break;
    default:        hint = "WHERE THE TWO OF YOU MEET"; break;
    }
    clear_row(MENU_HINT_Y);
    print_centred(MENU_HINT_Y, hint);
}

// Art and colours of the cycles shown in the menu: player 1's in blue, the
// other one in the colour of its type.
static void menu_cycles(void) {
    set_art(0, 0, OptType[0]);
    set_art(1, OptCpu ? 2 : 1, OptType[1]);
    set_rival_colour(OptVersus ? OptType[1] : TYPE_STRIKER);
}

static void draw_menu_cycle(unsigned char i, unsigned char row) {
    unsigned char y = (MENU_Y(row) << 3) - 4, tile = MENU_CYCLE_TILE + (i << 2);
    static const unsigned char turn[4] = { 0, 1, 2, 3 };
    CycFrame[i] = turn[(Frame >> 5) & 3] | (Frame & 4);
    SMS_addSprite(100, y, tile);
    SMS_addSprite(108, y, tile + 2);
}

static void show_menu(void) {
    unsigned char r;
    SMS_displayOff();
    hide_sprites();
    camera_reset();
    clear_screen();
    SMS_mapROMBank(gfx_bg_pal_bin_bank);            // the title has changed it
    SMS_loadBGPalette(gfx_bg_pal_bin);
    load_rider_sprites();
    menu_cycles();
    CycFrame[0] = CycFrame[1] = 0;
    upload_frames(2, MENU_CYCLE_TILE);
    music_play(SONG_TITLE);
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
    print_centred(20, "BUTTON 1 STARTS AND BOOSTS");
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
        switch (MenuRows[OptVersus][MenuRow]) {
        case ROW_GAME:                              // campaign, vs CPU, 2P versus
            r = (OptVersus ? (OptCpu ? 1 : 2) : 0) + 3 + step;
            while (r >= 3) r -= 3;
            OptVersus = r != 0;
            OptCpu = r == 1;
            menu_cycles();
            for (r = 1; r < 4; r++) draw_menu_row(r);
            break;
        case ROW_LEVEL:
            if (step > 0) OptLevel = OptLevel == Reached ? 0 : OptLevel + 1;
            else          OptLevel = OptLevel ? OptLevel - 1 : Reached;
            break;
        case ROW_P1:
            OptType[0] = (OptType[0] + GFX_CYCLE_TYPES + step) % GFX_CYCLE_TYPES;
            menu_cycles();
            break;
        case ROW_P2:
            OptType[1] = (OptType[1] + GFX_CYCLE_TYPES + step) % GFX_CYCLE_TYPES;
            menu_cycles();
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
        start_match();
        return;
    }
    draw_menu_cycle(0, OptVersus ? 1 : 2);
    if (OptVersus) draw_menu_cycle(1, 2);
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
            OptLevel = 0;
            match_over("ALL LEVELS CLEAR! - PRESS 1", 1);
        } else {
            if (Level_ > Reached) Reached = Level_;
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

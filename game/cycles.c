// GRIDRIDER - Rounds, steering, CPU cycles, movement and cycle sprites.
// Part of main.c: included there, not compiled on its own (see main.c).

// --------------------------------------------------------------- cycles ---
#define TRAIL_STATE(i) ((i) ? CELL_TRAIL_P2 : CELL_TRAIL_P1)

#define CELL(cx, cy) (((unsigned int)(cy) << 5) + (cx))

static unsigned char cell_free(unsigned char cx, unsigned char cy) {
    if (cx >= ArN || cy >= ArN) return 0;           // also catches wrap below 0
    return Grid[CELL(cx, cy)] == CELL_FLOOR;
}

// Free cells ahead of (cx, cy) in direction dir, capped. The wall ring
// stops the walk, so there is no need to check the grid's bounds.
static const signed char DirStep[4] = {1, ARENA_STRIDE, -1, -ARENA_STRIDE};
static unsigned char free_run(unsigned char cx, unsigned char cy, unsigned char dir) {
    const unsigned char *p = Grid + CELL(cx, cy);
    signed char step = DirStep[dir];
    unsigned char n = 0;
    while (n < 8) {
        p += step;
        if (*p != CELL_FLOOR) break;
        n++;
    }
    return n;
}

// The CPU plans its next move while it is still riding into a cell (see
// think), so it looks around from the cell being entered, CycNX / CycNY.
static unsigned char ai_pick(unsigned char i) {
    unsigned char d = CycDir[i];
    unsigned char dl = (d + 3) & 3, dr = (d + 1) & 3;
    unsigned char f = free_run(CycNX[i], CycNY[i], d);
    unsigned char l = free_run(CycNX[i], CycNY[i], dl);
    unsigned char r = free_run(CycNX[i], CycNY[i], dr);
    unsigned char side, sideRun;
    if (l > r || (l == r && (rnd() & 1))) { side = dl; sideRun = l; }
    else                                  { side = dr; sideRun = r; }
    if (f == 0) return side;
    if (f < 3 && sideRun > f) return side;
    if (sideRun >= 3 && (rnd() & 15) == 0) return side;
    return d;
}

static void tail_push(unsigned char i, unsigned int cell) {
    Tail[i][TailHead[i]] = cell;
    TailHead[i] = (TailHead[i] + 1) & (TAIL_MAX - 1);
    TailLen[i]++;
}

// With two cycles each gets a full animated set; with more, VRAM only has
// room for one animation frame each.
static void load_cycle_sprites(void) {
    unsigned char i;
    unsigned int set, bytes = NumCyc <= 2 ? GFX_CYCLE_SET_BYTES : GFX_CYCLE_HALF_BYTES;
    SMS_mapROMBank(gfx_sprite_tiles_bin_bank);
    for (i = 0; i < NumCyc; i++) {
        set = (i ? GFX_CYCLE_TYPES : 0) + CycType[i];
        SMS_loadTiles(gfx_sprite_tiles_bin + set * GFX_CYCLE_SET_BYTES,
                      NumCyc <= 2 ? i * 32 : i * 16, bytes);
    }
    SMS_loadTiles(gfx_sprite_tiles_bin + GFX_CRASH_OFFSET, 64, GFX_CRASH_BYTES);
    SMS_loadTiles(gfx_sprite_tiles_bin + GFX_MARKER_OFFSET, GFX_MARKER_TILE, GFX_MARKER_BYTES);
}

static void start_round(void) {
    unsigned int n;
    unsigned char i, k;
    const unsigned char *start;
    SMS_displayOff();
    hide_sprites();

    if (OptVersus) {
        Arena = OptArena;
        NumCyc = 2;
        CycType[0] = OptType[0];
        CycType[1] = OptType[1];
        CycHuman[0] = CycHuman[1] = 1;
    } else {
        const Level *lv = &Levels[Level_];
        Arena = lv->arena;
        NumCyc = lv->count + 1;
        CycType[0] = OptType[0];
        CycHuman[0] = 1;
        for (i = 1; i < NumCyc; i++) {
            CycType[i] = lv->type[i - 1];
            CycHuman[i] = 0;
        }
    }
#ifdef AUTOTEST
    CycHuman[0] = CycHuman[1] = 0;
#endif

    load_cycle_sprites();

    camera_reset();
    Ar = &Arenas[Arena];
    ArN = Ar->n;
    ArU0 = Ar->u0;
    ArVh = Ar->v0 >> 1;
    WorldW = Ar->w;
    WorldH = Ar->h;
    Scrolling = Ar->scroll;
    CamMaxX = ((int)WorldW << 3) - 256;
    CamMaxY = ((int)WorldH << 3) - 192;
    for (i = 0, n = 0; i < WorldH; i++, n += WorldW) RowOff[i] = n;
    ClassTiles = ArenaClassTiles[Ar->size];
    if (TilesLoaded != Ar->size) {                  // small and big arenas have their own tiles
        const ArenaTileSet *ts = &ArenaTileSets[Ar->size];
        SMS_mapROMBank(ts->a_bank);
        SMS_loadTiles(ts->a, GFX_SET_A_TILE, ts->a_size);
        if (ts->b_size) {
            SMS_mapROMBank(ts->b_bank);
            SMS_loadTiles(ts->b, GFX_SET_B_TILE, ts->b_size);
        }
        TilesLoaded = Ar->size;
    }

    SMS_mapROMBank(Ar->cells_bank);
    for (n = 0; n < (unsigned int)ArN * ARENA_STRIDE; n++) Grid[n] = Ar->cells[n];
    for (i = 0; i < NumCyc; i++) {
        start = ArenaStarts[Ar->size][i];
        CycX[i] = CycNX[i] = start[0];
        CycY[i] = CycNY[i] = start[1];
        CycDir[i] = CycWant[i] = start[2];
        CycSteps[i] = CycleTypes[CycType[i]].steps;
        for (k = 0; k < CycSteps[i]; k++) {
            StepOX[i][k] = (unsigned char)(k << 3) / CycSteps[i];
            StepOY[i][k] = (unsigned char)(k << 2) / CycSteps[i];
        }
        CycStep[i] = 0;
        CycAlive[i] = 1;
        CycBoom[i] = 0;
        CycCount[i] = 0;
        CycJump[i] = 0;
        CycBoost[i] = 0;
        CycDU[i] = CycDV[i] = 0;
        cell_base(i);
        Order[i] = i;
        TailHead[i] = TailLen[i] = 0;
        Grid[CELL(CycX[i], CycY[i])] = TRAIL_STATE(i);
        tail_push(i, CELL(CycX[i], CycY[i]));
    }

    SMS_mapROMBank(Ar->tiles_bank);
    memcpy(World, Ar->tiles, ((unsigned int)WorldW * WorldH) << 1);
    // The class map's bank stays mapped for the whole round: paint_tile reads
    // it whenever a cell changes.
    ClassMap = Ar->map;
    SMS_mapROMBank(Ar->map_bank);
    clear_screen();
    for (i = 0; i < NumCyc; i++) paint_cell(CycX[i], CycY[i], TRAIL_STATE(i));
    update_positions();
    camera_update(1);
    if (Scrolling) SMS_VDPturnOnFeature(VDPFEATURE_LEFTCOLBLANK);
    apply_scroll();
    draw_arena();
    draw_hud();
    message("READY!");
    music_play(SONG_GAME);
    SMS_displayOn();
    State = ST_READY;
    StateTimer = 70;
}

static void start_match(void) {
    SMS_displayOff();
    Score[0] = Score[1] = 0;
    Level_ = 0;
    Lives = START_LIVES;
#if defined(AUTOTEST) && !defined(AUTOTEST_VERSUS)
    Level_ = AUTOTEST_LEVEL;
#endif
    start_round();
}

// Steering for a human. Every arrow is one fixed direction on the screen:
// the grid is drawn at 45 degrees, so the pad is read turned an eighth
// anticlockwise. A cycle riding away from the viewer to the left is going
// "up", one coming towards the viewer to the right is going "down".
//      UP = up-left (NW)         RIGHT = up-right (NE)
//      LEFT = down-left (SW)     DOWN = down-right (SE)
// The arrow for the current heading changes nothing and the opposite one is
// refused (no U-turns). Holding button 1 speeds the cycle up. On a cycle that
// can side-jump, an arrow pressed while button 2 is held jumps to that side.
// Cycle 0 reads controller 1, cycle 1 reads controller 2.
static void read_input(unsigned char i) {
    unsigned char d = CycDir[i];
    unsigned char want = CycWant[i];
    unsigned char nx, ny;
    unsigned char k = (unsigned char)(i ? (Keys >> 6) : Keys) & 0x3F;
    unsigned char h = (unsigned char)(i ? (Held >> 6) : Held) & 0x3F;
    CycBoost[i] = h & PORT_A_KEY_1;                 // held: speed up
    if (!(k & 0x0F)) return;
    if (k & PORT_A_KEY_DOWN)       want = 0;
    else if (k & PORT_A_KEY_LEFT)  want = 1;
    else if (k & PORT_A_KEY_UP)    want = 2;
    else                           want = 3;
    if (!((want ^ d) & 1)) return;                  // same way, or a U-turn
    if ((h & PORT_A_KEY_2) && CycleTypes[CycType[i]].jump) {
        // Shifter with button 2 held: the arrow side-jumps instead of turning.
        CycJump[i] = (want == ((d + 3) & 3)) ? 1 : 2;
        return;
    }
    CycWant[i] = want;

    // Early in a step the cycle has barely left the cell centre: turn right
    // away instead of waiting a whole cell. Give back the cell it had claimed.
    if (State == ST_PLAY && CycAlive[i] && want != d &&
        CycStep[i] != 0 && CycStep[i] < (CycSteps[i] >> 1)) {
        nx = CycX[i] + DirCX[want];
        ny = CycY[i] + DirCY[want];
        if (cell_free(nx, ny)) {
            Grid[CELL(CycNX[i], CycNY[i])] = CELL_FLOOR;
            Grid[CELL(nx, ny)] = TRAIL_STATE(i);
            CycNX[i] = nx;
            CycNY[i] = ny;
            CycDir[i] = want;
            aim(i);
            sfx_blip(0x60 + (i << 4));
        }
    }
}

static void read_inputs(void) {
    unsigned char i;
    for (i = 0; i < 2; i++)
        if (CycHuman[i]) read_input(i);
}

// Take cycle i's trail off a cell.
static void erase_cell(unsigned int cell, unsigned char i) {
    Grid[cell] = CELL_FLOOR;
    paint_cell(cell & (ARENA_STRIDE - 1), cell >> 5, -(signed char)TRAIL_STATE(i));
}

// Called when cycle i reaches the centre of a new cell.
static void arrive(unsigned char i) {
    const CycleType *t = &CycleTypes[CycType[i]];
    unsigned int prev = CELL(CycX[i], CycY[i]);
    unsigned int old;
    CycX[i] = CycNX[i];
    CycY[i] = CycNY[i];
    cell_base(i);
    paint_cell(CycX[i], CycY[i], TRAIL_STATE(i));
    CycCount[i]++;

    if (t->trail == TRAIL_FADE) {
        tail_push(i, CELL(CycX[i], CycY[i]));
        if (TailLen[i] > t->len) {
            old = Tail[i][(TailHead[i] - TailLen[i]) & (TAIL_MAX - 1)];
            TailLen[i]--;
            erase_cell(old, i);
        }
    } else if (t->trail == TRAIL_DASH) {
        if (CycCount[i] % 3 == 0) erase_cell(prev, i);
    }
}

// CPU side-jump: used to slip past something dead ahead, and now and then
// just to be unpredictable. Returns 0 (no jump), 1 (left) or 2 (right).
static unsigned char ai_jump(unsigned char i) {
    unsigned char d = CycDir[i];
    unsigned char fx = CycNX[i] + DirCX[d], fy = CycNY[i] + DirCY[d];
    unsigned char dl = (d + 3) & 3, dr = (d + 1) & 3;
    unsigned char l = cell_free(fx + DirCX[dl], fy + DirCY[dl]);
    unsigned char r = cell_free(fx + DirCX[dr], fy + DirCY[dr]);
    if (!l && !r) return 0;
    if (cell_free(fx, fy)) {
        if (rnd() & 15) return 0;
    } else if ((rnd() & 3) == 0) {
        return 0;                                   // sometimes turn instead
    }
    if (l && r) return 1 + (rnd() & 1);
    return l ? 1 : 2;
}

// A CPU cycle plans its next move a few frames before it reaches the cell
// centre, and leaves it in CycWant / CycJump like a player's buttons would.
// Each cycle thinks on a different frame: several of them looking around on
// the same frame would not fit in one frame.
static void think(unsigned char i) {
    unsigned char jump = 0;
    if (CycleTypes[CycType[i]].jump) jump = ai_jump(i);
    CycJump[i] = jump;
    if (!jump) CycWant[i] = ai_pick(i);
}

// Every cycle that is at a cell centre sets off for its next cell.
static void decide(void) {
    unsigned char i, j, jump, side;
    unsigned char deciding[MAX_CYC], hit[MAX_CYC];

    for (i = 0; i < NumCyc; i++) {
        deciding[i] = hit[i] = 0;
        if (!CycAlive[i] || CycStep[i] != 0) continue;
        deciding[i] = 1;
        jump = 0;
        if (CycHuman[i] && CycWant[i] != CycDir[i]) sfx_blip(0x60 + (i << 4));
        CycDir[i] = CycWant[i];
        jump = CycJump[i];
        CycJump[i] = 0;
        CycNX[i] = CycX[i] + DirCX[CycDir[i]];
        CycNY[i] = CycY[i] + DirCY[CycDir[i]];
        if (jump) {
            // One cell forward and one sideways in a single move, keeping
            // the heading. A blocked jump is ignored: the cycle goes straight.
            side = (CycDir[i] + (jump == 1 ? 3 : 1)) & 3;
            if (cell_free(CycNX[i] + DirCX[side], CycNY[i] + DirCY[side])) {
                CycNX[i] += DirCX[side];
                CycNY[i] += DirCY[side];
                sfx_blip(0x38);
            }
        }
        aim(i);
    }
    // Head-on into the same cell on the same frame: both lose.
    for (i = 0; i < NumCyc; i++)
        for (j = i + 1; j < NumCyc; j++)
            if (deciding[i] && deciding[j] && CycNX[i] == CycNX[j] && CycNY[i] == CycNY[j])
                hit[i] = hit[j] = 1;
    for (i = 0; i < NumCyc; i++) {
        if (!deciding[i]) continue;
        if (!hit[i] && cell_free(CycNX[i], CycNY[i])) {
            Grid[CELL(CycNX[i], CycNY[i])] = TRAIL_STATE(i);       // claim it
        } else {
            CycAlive[i] = 0;
            CycBoom[i] = 32;
            sfx_crash();
        }
    }
}

static void update_cycles(void) {
    unsigned char i, any = 0;
    for (i = 0; i < NumCyc; i++)
        if (CycAlive[i] && CycStep[i] == 0) any = 1;
    if (any) decide();
    CHK(5);
    for (i = 0; i < NumCyc; i++) {
        if (!CycAlive[i]) continue;
        if (!CycHuman[i] && CycStep[i] == (unsigned char)(CycSteps[i] - 1 - i)) think(i);
        if (++CycStep[i] == CycSteps[i]) {
            CycStep[i] = 0;
            arrive(i);
        } else if (CycBoost[i] && ++CycStep[i] == CycSteps[i]) {
            // Boost: a second step this frame. Never past a cell centre in
            // one frame, so decide() still sees every arrival.
            CycStep[i] = 0;
            arrive(i);
        }
    }
}

// Has the round been decided? Versus: someone crashed. Campaign: the player
// crashed, or every CPU cycle did.
static unsigned char round_decided(void) {
    unsigned char i;
    if (!CycAlive[0]) return 1;
    if (OptVersus) return !CycAlive[1];
    for (i = 1; i < NumCyc; i++)
        if (CycAlive[i]) return 0;
    return 1;
}

// Screen position of cycle i, into ScrX / ScrY.
// Keep this as separate steps on globals: an expression such as
// "x - CamX - 8" passed straight to a function makes SDCC 4.5.0 overwrite
// the pointer it is reading CamX through (wrong high byte).
static void to_screen(unsigned char i) {
    ScrX = CycPX[i];
    ScrX -= CamX;
    ScrY = CycPY[i];
    ScrY -= CamY;
}

// Scrolling arenas: a rival that is off the screen gets a small marker on the
// screen edge, in its direction. Returns 1 if cycle i (at ScrX / ScrY) is
// off the screen.
static unsigned char draw_marker(void) {
    static int x, y;
    x = ScrX;
    y = ScrY - 4;
    if (x >= 8 && x < 256 && y >= 0 && y < 192) return 0;          // in view
    if (x < 12) x = 12;
    if (x > 250) x = 250;
    if (y < 4) y = 4;
    if (y > 186) y = 186;
    SMS_addSprite((unsigned char)(x - 3), (unsigned char)(y - 3), GFX_MARKER_TILE);
    return 1;
}

static void draw_cycle(unsigned char i) {
    static unsigned char frame;
    static int x, y;
    to_screen(i);
    if (!CycAlive[i]) {
        if (!CycBoom[i]) return;                     // explosion finished
        frame = SPRFRAME_CRASH + ((32 - CycBoom[i]) >> 3);
        CycBoom[i]--;
    } else {
        if (i && Scrolling && draw_marker()) return;
        if (NumCyc <= 2) frame = (i << 3) + (((Frame >> 2) & 1) << 2) + CycDir[i];
        else             frame = (i << 2) + CycDir[i];
    }
    // A 16x16 frame is two 8x16 sprites; each is dropped if it is off the screen.
    x = ScrX - GFX_SPRITE_AX;
    y = ScrY - GFX_SPRITE_AY;
    if (y < -15 || y > 191) return;
    frame <<= 2;
    if (x >= 0 && x < 256) SMS_addSprite((unsigned char)x, (unsigned char)y, frame);
    x += 8;
    if (x >= 0 && x < 256) SMS_addSprite((unsigned char)x, (unsigned char)y, frame + 2);
}

static void draw_cycles(void) {
    // Cycles lower on screen go first so they are drawn in front. The order
    // changes slowly, so one pass of a bubble sort per frame keeps it right.
    unsigned char n, a, b;
    for (n = 0; n + 1 < NumCyc; n++) {
        a = Order[n];
        b = Order[n + 1];
        if (CycPY[a] < CycPY[b]) { Order[n] = b; Order[n + 1] = a; }
    }
    for (n = 0; n < NumCyc; n++) draw_cycle(Order[n]);
}

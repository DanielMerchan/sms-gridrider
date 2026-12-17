// GRIDRIDER - Rounds, steering, CPU cycles, movement and cycle sprites.
// Part of main.c: included there, not compiled on its own (see main.c).

// --------------------------------------------------------------- cycles ---
#define TRAIL_STATE(i) ((unsigned char)((i) + 1))     // also the colour, see gfx_ids.h

#define CELL(cx, cy) (((unsigned int)(cy) << 5) + (cx))

static unsigned char cell_free(unsigned char cx, unsigned char cy) {
    if (cx >= ArN || cy >= ArN) return 0;           // also catches wrap below 0
    return Grid[CELL(cx, cy)] == CELL_FLOOR;
}

// Free cells from p in direction dir, capped at 8. The wall ring stops the
// walk, so there is no need to check the grid's bounds.
static const signed char DirStep[4] = {1, ARENA_STRIDE, -1, -ARENA_STRIDE};
static const unsigned char *RunFrom;                // file scope so the assembly can name them
static int RunStep;
static unsigned char RunLen;
static unsigned char free_run(const unsigned char *p, unsigned char dir) {
    RunFrom = p;
    RunStep = DirStep[dir];
    // The hottest loop of the CPU cycles: 42 clocks a cell. CELL_FLOOR is 0.
    __asm
        ld   hl, (_RunFrom)
        ld   de, (_RunStep)
        ld   bc, #0x0800
    00001$:
        add  hl, de
        ld   a, (hl)
        or   a, a
        jr   NZ, 00002$
        inc  c
        djnz 00001$
    00002$:
        ld   a, c
        ld   (_RunLen), a
    __endasm;
    return RunLen;
}

// How good it looks to ride from p towards dir: the free run, plus the best
// side run from a little further on, so that a dead end scores low.
static unsigned char outlook(const unsigned char *p, unsigned char dir) {
    static unsigned char run, a, b;
    static signed char step;
    run = free_run(p, dir);
    if (!run) return 0;
    step = DirStep[dir];
    p += step;
    if (run > 1) p += step;
    if (run > 2) p += step;
    a = free_run(p, (dir + 1) & 3);
    b = free_run(p, (dir + 3) & 3);
    return 1 + run + (a > b ? a : b);
}

// CPU cycle i goes after the nearest cycle still racing, whoever rides it: the
// rivals are rivals of each other too. At equal distance, another rival first.
static void choose_prey(unsigned char i) {
    static unsigned char k, d, best;
    static signed char v;
    best = 255;
    for (k = NumCyc; k--; ) {
        if (k == i || !CycAlive[k]) continue;
        v = CycNX[k] - CycNX[i];
        d = v < 0 ? -v : v;
        v = CycNY[k] - CycNY[i];
        d += v < 0 ? -v : v;
        if (d < best) { best = d; Prey[i] = k; }
    }
}

// ---- Temperaments. Where a CPU cycle of each type would like to be:
//   STRIKER   comes straight for you
//   SPRINTER  heads for a point well in front of you and boosts to get there
//   PHANTOM   minds its own business until you are near, then cuts in
//   PULSER    never hunts: hugs walls and trails and waits for your mistake
//   SHIFTER   comes for you, jumping over what is in the way
// Returns the heading that leads there, or 4 for no wish. A cycle already
// closing in keeps its heading: turning at every cell would box it in.
static unsigned char wish(unsigned char i) {
    static const signed char AheadX[4] = {6, 0, -6, 0}, AheadY[4] = {0, 6, 0, -6};
    static signed char dx, dy, along, across;
    static unsigned char prey, d, t, far;
    prey = Prey[i];
    if (!(CycCount[i] & 7) || !CycAlive[prey]) {
        choose_prey(i);
        prey = Prey[i];
    }
    d = CycDir[i];
    t = CycType[i];
    if (t == TYPE_PULSER || !CycAlive[prey]) return 4;
    dx = CycNX[prey] - CycNX[i];
    dy = CycNY[prey] - CycNY[i];
    if (t == TYPE_PHANTOM) {
        far = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
        if (far > 14) return 4;
        dx += DirCX[CycDir[prey]] << 1;
        dy += DirCY[CycDir[prey]] << 1;
    } else if (t == TYPE_SPRINTER) {
        dx += AheadX[CycDir[prey]];
        dy += AheadY[CycDir[prey]];
    }
    if (d & 1) { along = dy; across = dx; }
    else       { along = dx; across = dy; }
    if (d & 2) along = -along;
    if (along > 1 || across == 0) return d;
    if (d & 1) return across > 0 ? 0 : 2;
    return across > 0 ? 1 : 3;
}

// The CPU plans its next move while it is still riding into a cell (see
// think), so it looks around from the cell being entered, CycNX / CycNY.
#define HAIRPIN 8               // cells
#define ROOM    12              // cells a CPU cycle counts before it trusts a turn

// How many free cells can be reached from this one, up to ROOM. They are marked
// in Grid while counting and cleaned up after.
static unsigned char *RoomAt[ROOM];

static unsigned char room(unsigned char *p) {
    static unsigned char **from, **to;
    static unsigned char count;
    if (*p != CELL_FLOOR) return 0;
    *p = CELL_WALL;
    RoomAt[0] = p;
    from = RoomAt;
    to = RoomAt + 1;
    count = 1;
    while (from != to) {
        p = *from++;
        ++p;                   if (*p == CELL_FLOOR) { *p = CELL_WALL; *to++ = p; if (++count == ROOM) break; }
        p += ARENA_STRIDE - 1; if (*p == CELL_FLOOR) { *p = CELL_WALL; *to++ = p; if (++count == ROOM) break; }
        p -= ARENA_STRIDE + 1; if (*p == CELL_FLOOR) { *p = CELL_WALL; *to++ = p; if (++count == ROOM) break; }
        p -= ARENA_STRIDE - 1; if (*p == CELL_FLOOR) { *p = CELL_WALL; *to++ = p; if (++count == ROOM) break; }
    }
    while (to != RoomAt) *(*--to) = CELL_FLOOR;
    return count;
}

static unsigned char ai_pick(unsigned char i) {
    static const unsigned char *p;
    static unsigned char d, dl, dr, f, l, r, w, tight, best, k;
    static unsigned char *here;
    d = CycDir[i];
    dl = (d + 3) & 3;
    dr = (d + 1) & 3;
    p = Grid + CELL(CycNX[i], CycNY[i]);
    f = outlook(p, d);
    CycBoost[i] = CycType[i] == TYPE_SPRINTER && f > 11 && CycEnergy[i] > 60;
    if ((CycCount[i] & 1) && f > 10) return d;      // open road: look to the sides every other cell
    // Two turns the same way close together make a hairpin, and a cycle that
    // goes into one ends up shut in by its own trail: never for the hunt's sake.
    tight = 4;
    if ((unsigned char)(CycCount[i] - TurnAt[i]) < HAIRPIN)
        tight = (d + d - TurnSide[i]) & 3;
    l = outlook(p, dl);
    r = outlook(p, dr);
    if (CycType[i] == TYPE_PULSER && f > 3 && (!l || !r)) f += 6;   // stay along the wall
    if (f) f += 2;                                  // no needless turns
    if ((i || OptCpu) && (rnd() & 7) < Hunt) {
        w = wish(i);
        if (w == tight) w = 4;
        if (w == d)                  { if (f > 5) f += 8; }
        else if (w == dl && l > 5)   l += 8;
        else if (w == dr && r > 5)   r += 8;
    } else if ((rnd() & 15) == 0) {                 // now and then, just because
        if (rnd() & 1) { if (l > 8) l += 8; }
        else           { if (r > 8) r += 8; }
    }
    w = d;
    if (l > f && (l > r || (l == r && (rnd() & 1)))) w = dl;
    else if (r > f) w = dr;
    if (w == d) return d;
    // About to turn: not into a dead end if another way has more room.
    here = Grid + CELL(CycNX[i], CycNY[i]);
    best = room(here + DirStep[w]);
    if (best == ROOM) return w;
    k = w;
    for (f = 0; f < 4; f++) {
        if (f == k || f == ((d + 2) & 3)) continue;
        l = room(here + DirStep[f]);
        if (l > best) { best = l; w = f; }
    }
    return w;
}

static void tail_push(unsigned char i, unsigned int cell) {
    Tail[i][TailHead[i]] = cell;
    TailHead[i] = (TailHead[i] + 1) & (TAIL_MAX - 1);
    TailLen[i]++;
}

// Sprite tiles and colours of everybody in the round. Player 1 is blue; every
// rival has the colour of its type, the same on its machine and its trail.
static void load_cycle_sprites(void) {
    unsigned char i, several = NumCyc > 2;
    SMS_mapROMBank(gfx_bg_pal_bin_bank);            // the menu and the last round borrow entries
    SMS_loadBGPalette(gfx_bg_pal_bin);
    SMS_mapROMBank(gfx_spr_pal_bin_bank);
    SMS_loadSpritePalette(gfx_spr_pal_bin);
    SMS_mapROMBank(gfx_sprite_tiles_bin_bank);
    SMS_loadTiles(gfx_sprite_tiles_bin, GFX_CRASH_TILE, gfx_sprite_tiles_bin_size);
    SMS_mapROMBank(gfx_markers_bin_bank);
    SMS_loadTiles(gfx_markers_bin + (several ? GFX_MARKER_BYTES : 0), GFX_MARKER_TILE, GFX_MARKER_BYTES);
    if (several) {
        set_art(0, NumCyc > 3 ? 5 : 0, CycType[0]);
        for (i = 1; i < NumCyc; i++) {
            set_art(i, i + 1, CycType[i]);
            set_slot_colour(i, CycType[i]);
        }
    } else {
        set_art(0, 0, CycType[0]);
        set_art(1, 1, CycType[1]);
        set_rival_colour(CycType[1]);
    }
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
        CycHuman[0] = 1;
        CycHuman[1] = !OptCpu;
        Hunt = VERSUS_HUNT;
    } else {
        const Level *lv = &Levels[Level_];
        Arena = lv->arena;
        Hunt = lv->hunt;
        NumCyc = lv->count + 1;
        CycType[0] = OptType[0];
        CycHuman[0] = !Demo;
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
    if (TilesLoaded != Ar->set) {
        const ArenaTileSet *ts = &ArenaTileSets[Ar->set];
        SMS_mapROMBank(ts->a_bank);
        SMS_loadTiles(ts->a, GFX_SET_A_TILE, ts->a_size);
        if (ts->b_size) {
            SMS_mapROMBank(ts->b_bank);
            SMS_loadTiles(ts->b, GFX_SET_B_TILE, ts->b_size);
        }
        TilesLoaded = Ar->set;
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
        Prey[i] = i ? 0 : 1;
        TurnSide[i] = CycDir[i];
        TurnAt[i] = 0;
        CycBoom[i] = 0;
        CycCount[i] = 0;
        CycJump[i] = 0;
        CycBoost[i] = CycTired[i] = CycThought[i] = 0;
        CycEnergy[i] = 255;
        CycFrame[i] = CycDir[i];
        CycDU[i] = CycDV[i] = 0;
        cell_base(i);
        Order[i] = i;
        TailHead[i] = TailLen[i] = 0;
        Grid[CELL(CycX[i], CycY[i])] = TRAIL_STATE(i);
        tail_push(i, CELL(CycX[i], CycY[i]));
    }

    upload_frames(NumCyc, 0);
    upload_frames(NumCyc, 0);                       // two at a time
    // The bank of the arena's tables stays mapped for the whole round: every
    // trail cell and scrolled row needs it. Whoever maps another puts it back.
    SMS_mapROMBank(Ar->info_bank);
    ClassMap = Ar->info;
    n = (unsigned int)WorldW * WorldH;
    ClassMa = ClassMap + n;
    ClassMb = ClassMa + Ar->classes;
    ClassMc = ClassMb + Ar->classes;
    {
        const unsigned int *offset = (const unsigned int *)(ClassMc + Ar->classes);
        const unsigned char *from = ClassMap;
        unsigned int *to = World;
        ClassTiles = offset + Ar->classes;
        do *to++ = offset[*from++]; while (--n);    // every cell empty
    }
    clear_screen();
    for (i = 0; i < NumCyc; i++) paint_cell(CycX[i], CycY[i], TRAIL_STATE(i));
    update_positions();
    camera_update(1);
    if (Scrolling) SMS_VDPturnOnFeature(VDPFEATURE_LEFTCOLBLANK);
    apply_scroll();
    draw_arena();
    draw_hud();
    message(Demo ? "PRESS BUTTON 1" : "READY!");
    music_play(SONG_GAME);
    SMS_displayOn();
    State = ST_READY;
    StateTimer = 70;
}

static void start_match(void) {
    SMS_displayOff();
    Score[0] = Score[1] = 0;
    Level_ = OptLevel;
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
static void read_input(unsigned char slot) {
    static unsigned char i, d, want, nx, ny, k, h;
    i = slot;
    d = CycDir[i];
    want = CycWant[i];
    k = (unsigned char)(i ? (Keys >> 6) : Keys) & 0x3F;
    h = (unsigned char)(i ? (Held >> 6) : Held) & 0x3F;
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

// Is there a wall or a trail right beside cycle i?
static unsigned char grinding(unsigned char i) {
    const unsigned char *p = Grid + CELL(CycX[i], CycY[i]);
    signed char step = DirStep[(CycDir[i] + 1) & 3];
    return p[step] != CELL_FLOOR || p[-step] != CELL_FLOOR;
}

// Take cycle i's trail off a cell.
static void erase_cell(unsigned int cell, unsigned char i) {
    Grid[cell] = CELL_FLOOR;
    paint_cell(cell & (ARENA_STRIDE - 1), cell >> 5, -(signed char)TRAIL_STATE(i));
}

// Called when cycle i reaches the centre of a new cell.
static void arrive(unsigned char slot) {
    static unsigned char i, n;
    static const CycleType *t;
    static unsigned int prev, old;
    i = slot;
    t = &CycleTypes[CycType[i]];
    prev = CELL(CycX[i], CycY[i]);
    CycX[i] = CycNX[i];
    CycY[i] = CycNY[i];
    cell_base(i);
    paint_cell(CycX[i], CycY[i], TRAIL_STATE(i));
    CycCount[i]++;
    CycThought[i] = 0;
    n = grinding(i) ? BOOST_GRIND : BOOST_CELL;
    if (CycEnergy[i] > (unsigned char)(255 - n)) CycEnergy[i] = 255;
    else CycEnergy[i] += n;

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
    // Look at where it would land: the side with the longer way ahead.
    if (l) l = 1 + free_run(Grid + CELL(fx + DirCX[dl], fy + DirCY[dl]), d);
    if (r) r = 1 + free_run(Grid + CELL(fx + DirCX[dr], fy + DirCY[dr]), d);
    if (cell_free(fx, fy) && l < 6 && r < 6) return 0;
    if (l < 3 && r < 3) return 0;
    if (l == r) return 1 + (rnd() & 1);
    return l > r ? 1 : 2;
}

// While CPU cycle i thinks, the cell each other cycle is about to enter (the one
// it has planned, or the one ahead) counts as taken: it swerves instead of meeting them head-on.
static unsigned int Marked[MAX_CYC];
static unsigned char MarkedCount;

static void mark_heads(unsigned char i) {
    static unsigned char k;
    static unsigned int cell;
    MarkedCount = 0;
    for (k = 0; k < NumCyc; k++) {
        if (k == i || !CycAlive[k]) continue;
        cell = CELL(CycNX[k], CycNY[k]) + DirStep[CycThought[k] ? CycWant[k] : CycDir[k]];
        if (Grid[cell] != CELL_FLOOR) continue;
        Grid[cell] = CELL_WALL;
        Marked[MarkedCount++] = cell;
    }
}

static void unmark_heads(void) {
    while (MarkedCount) Grid[Marked[--MarkedCount]] = CELL_FLOOR;
}

// A CPU cycle plans its next move a few frames before it reaches the cell
// centre, and leaves it in CycWant / CycJump like a player's buttons would
// (see update_cycles for when).
static void think(unsigned char i) {
    unsigned char jump = 0;
    if (CycleTypes[CycType[i]].jump) jump = ai_jump(i);
    CycJump[i] = jump;
    if (!jump) {
        mark_heads(i);
        CycWant[i] = ai_pick(i);
        unmark_heads();
        if (CycWant[i] != CycDir[i]) {
            TurnSide[i] = CycDir[i];                // the heading it had before
            TurnAt[i] = CycCount[i];
        }
    }
}

// Every cycle that is at a cell centre sets off for its next cell.
static void decide(void) {
    static unsigned char i, j, jump, side;
    static unsigned char deciding[MAX_CYC], hit[MAX_CYC];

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
        if (!CycHuman[i] && !jump && !cell_free(CycNX[i], CycNY[i])) {
            // Somebody took the cell since the CPU made its plan: swerve.
            side = (CycDir[i] + 1) & 3;
            if (!cell_free(CycX[i] + DirCX[side], CycY[i] + DirCY[side])) side ^= 2;
            if (cell_free(CycX[i] + DirCX[side], CycY[i] + DirCY[side])) {
                CycDir[i] = CycWant[i] = side;
                CycNX[i] = CycX[i] + DirCX[side];
                CycNY[i] = CycY[i] + DirCY[side];
            }
        }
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

// May cycle i take its extra boost step this frame? Pays for it.
static unsigned char boosting(unsigned char i) {
    if (!CycBoost[i]) {
        if (CycEnergy[i] >= BOOST_MIN) CycTired[i] = 0;
        return 0;
    }
    if (CycTired[i]) return 0;
    if (CycEnergy[i] < BOOST_BURN) { CycTired[i] = 1; return 0; }
    CycEnergy[i] -= BOOST_BURN;
    return 1;
}

static void update_cycles(void) {
    static unsigned char i, any, left, setoff;
    any = setoff = 0;
    for (i = 0; i < NumCyc; i++) {
        if (!CycAlive[i]) continue;
        if (CycStep[i] == 0) any = setoff = 1;
        else if (CycStep[i] == (unsigned char)(CycSteps[i] - 1)) any = 1;
    }
    // Frames on which a cycle sets off or arrives are the busy ones. A CPU
    // cycle has the last THINK_EARLY frames of a cell to plan its next move:
    // it takes the first quiet one, one cycle a frame, or else the last.
    for (i = 0; i < NumCyc; i++) {
        if (CycHuman[i] || CycThought[i] || !CycAlive[i] || !CycStep[i]) continue;
        left = CycSteps[i] - CycStep[i];
        if (left > THINK_EARLY || (any && left > 2)) continue;
        any = 1;
        CycThought[i] = 1;
        think(i);
    }
    if (setoff) decide();
    CHK(5);
    for (i = 0; i < NumCyc; i++) {
        if (!CycAlive[i]) continue;
        if (++CycStep[i] == CycSteps[i]) {
            CycStep[i] = 0;
            arrive(i);
        } else if (boosting(i) && ++CycStep[i] == CycSteps[i]) {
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
// screen edge, in its direction (its position is in ScrX / ScrY).
static void draw_marker(unsigned char tile) {
    static int x, y;
    x = ScrX;
    y = ScrY - 4;
    if (x < 12) x = 12;
    if (x > 250) x = 250;
    if (y < 4) y = 4;
    if (y > 186) y = 186;
    SMS_addSprite((unsigned char)(x - 3), (unsigned char)(y - 3), tile);
}

static void draw_cycle(unsigned char slot) {
    // Statics and unsigned range checks: about half the time of the obvious code.
    static unsigned char i, tile;
    static unsigned int x, y;
    i = slot;
    to_screen(i);
    x = ScrX;
    y = ScrY;
    if (!CycAlive[i]) {
        if (!CycBoom[i]) return;                     // explosion finished
        tile = GFX_CRASH_TILE + (((32 - CycBoom[i]) >> 3) << 2);
        CycBoom[i]--;
    } else {
        // The wheels turn; each cycle changes frame at a different moment.
        // With three or four, half as often: each change is an upload.
        tile = Frame + (i << 1);
        if (NumCyc > 2) tile >>= 1;
        CycFrame[i] = (tile & 4) | CycDir[i];
        tile = i << 2;
        if (i && Scrolling && (x - 8 >= 248 || y - 4 >= 192)) {
            draw_marker(GFX_MARKER_TILE - 2 + (i << 1));
            return;
        }
    }
    // A 16x16 frame is two 8x16 sprites; each is dropped if it is off the screen.
    x -= GFX_SPRITE_AX;
    y -= GFX_SPRITE_AY;
    if (y + 15 > 206) return;                        // y < -15 or y > 191
    if (x < 248) {                                   // both halves in view: the usual case
        SMS_addTwoAdjoiningSprites((unsigned char)x, (unsigned char)y, tile);
        return;
    }
    if (x < 256) SMS_addSprite((unsigned char)x, (unsigned char)y, tile);
    x += 8;
    if (x < 256) SMS_addSprite((unsigned char)x, (unsigned char)y, tile + 2);
}

// Boost meter of a human player: four pieces of four bars. Drawn after the
// cycles, so when a scanline is crowded the meter is what drops out.
static void draw_meter(unsigned char i) {
    // The pieces are worked out again only when the number of bars changes.
    static unsigned char shown[2], piece[2][4];
    static unsigned char bars, k, n, x, y;
    static const unsigned char *t;
    bars = (CycEnergy[i] >> 4) + 1;                 // 1..16
    if (CycEnergy[i] < 8 || (CycTired[i] && (Frame & 8))) bars = 0;    // blinks while it cannot be used
    if (bars != shown[i] || !piece[i][0]) {
        shown[i] = bars;
        for (k = 0; k < 4; k++) {
            n = bars > 4 ? 4 : bars;
            bars -= n;
            piece[i][k] = (i ? GFX_METER2_TILE : GFX_METER_TILE) + (n << 1);
        }
    }
    x = i ? 212 : 12;
    y = OptVersus ? 166 : 178;
    t = piece[i];
    SMS_addSprite(x, y, t[0]);
    SMS_addSprite(x + 8, y, t[1]);
    SMS_addSprite(x + 16, y, t[2]);
    SMS_addSprite(x + 24, y, t[3]);
}

static void draw_cycles(void) {
    // Cycles lower on screen go first so they are drawn in front. The order
    // changes slowly: comparing one pair of neighbours a frame keeps it right.
    static unsigned char n, a, b, pair;
    if (++pair + 1 >= NumCyc) pair = 0;
    a = Order[pair];
    b = Order[pair + 1];
    if (CycPY[a] < CycPY[b]) { Order[pair] = b; Order[pair + 1] = a; }
    for (n = 0; n < NumCyc; n++) draw_cycle(Order[n]);
    draw_meter(0);
    if (OptVersus && CycHuman[1]) draw_meter(1);
}

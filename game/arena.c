// GRIDRIDER - Trail painting into the arena picture, and cycle pixel positions.
// Part of main.c: included there, not compiled on its own (see main.c).

// ---------------------------------------------------------------- arena ---
// World[] holds, for every tile of the arena, its index into ClassTiles
// (see gfx_ids.h). Changing a cell's state moves that index by a fixed
// amount in each tile that shows the cell.
static void paint_tile(unsigned char x, unsigned char y, const unsigned char *mul) {
    // Statics on purpose: with this many variables SDCC would use the stack,
    // several times slower, and this runs up to 24 times on a busy frame.
    static unsigned char tx, ty, m;
    static signed char n;
    static unsigned int e;
    static unsigned int *at;
    static const unsigned char *of;
    tx = x;
    ty = y;
    of = mul;
    e = RowOff[ty] + tx;
    m = of[ClassMap[e]];
    if (!m) return;                                 // the cell does not show in this tile
    at = World + e;
    e = *at;
    n = PaintDelta;
    if (n > 0) do e += m; while (--n);
    else       do e -= m; while (++n);
    *at = e;
    // Show it if the tilemap currently holds this tile.
    if ((unsigned char)(tx - WinL) > 31 || (unsigned char)(ty - WinT) > 27) return;
    if (ty >= 28) ty -= 28;
    SMS_setTileatXY(tx & 31, ty, ClassTiles[e]);
}

// Cell (cx, cy) changed state by delta (new state - old state): update the
// 2 or 4 tiles that show it.
static void paint_cell(unsigned char cx, unsigned char cy, signed char delta) {
    unsigned char u = cx - cy + ArU0;
    unsigned char v = cx + cy + (ArVh << 1);
    PaintDelta = delta;
    if (u & 1) {
        v >>= 1;                                    // upper tile row: the cell is slot C
        paint_tile(u - 1, v, ClassMc);
        paint_tile(u, v, ClassMc);
        v++;                                        // lower tile row: slot B
        paint_tile(u - 1, v, ClassMb);
        paint_tile(u, v, ClassMb);
    } else {
        v >>= 1;                                    // one tile row, slot A in both tiles
        paint_tile(u - 1, v, ClassMa);
        paint_tile(u, v, ClassMa);
    }
}

// ------------------------------------------------------ cycle positions ---
// World pixel position of cycle i's ground centre, into CycPX / CycPY.
// The cycle slides from its cell (CycBX / CycBY, see cell_base) towards the
// one it is entering (direction CycDU / CycDV, see aim). In half-tile units a
// straight move is (+-1, +-1) and a side-jump (+-2, 0) or (0, +-2).
// No multiply or divide here: this runs for every cycle on every frame.
static void cell_base(unsigned char slot) {
    static unsigned char i, x, y;
    i = slot;
    x = CycX[i];
    y = CycY[i];
    CycBX[i] = (int)(unsigned char)(x - y + ArU0) << 3;
    CycBY[i] = ((int)(unsigned char)(x + y + (ArVh << 1)) << 2) + 4;
}

static void aim(unsigned char slot) {
    static unsigned char i, dx, dy;
    i = slot;
    dx = CycNX[i] - CycX[i];
    dy = CycNY[i] - CycY[i];
    CycDU[i] = dx - dy;
    CycDV[i] = dx + dy;
}

static void cycle_pos(unsigned char slot) {
    // Statics, not stack variables: SDCC's code for them is about twice as fast.
    static unsigned char i, st, o, at;
    static signed char d;
    static int x, y;
    i = slot;
    x = CycBX[i];
    y = CycBY[i];
    st = CycStep[i];
    if (st) {
        at = (i << 4) + st;
        o = (&StepOX[0][0])[at];
        d = CycDU[i];
        if (d & 1) { if (d > 0) x += o; else x -= o; }      // a straight move
        else if (d) { o <<= 1; if (d > 0) x += o; else x -= o; }
        o = (&StepOY[0][0])[at];
        d = CycDV[i];
        if (d & 1) { if (d > 0) y += o; else y -= o; }
        else if (d) { o <<= 1; if (d > 0) y += o; else y -= o; }
    }
    CycPX[i] = x;
    CycPY[i] = y;
}

static void update_positions(void) {
    unsigned char i;
    for (i = 0; i < NumCyc; i++) cycle_pos(i);
}

// GRIDRIDER - Trail painting into the arena picture, and cycle pixel positions.
// Part of main.c: included there, not compiled on its own (see main.c).

// ---------------------------------------------------------------- arena ---
// World[] holds, for every tile of the arena, its index into ClassTiles
// (see gfx_ids.h). Changing a cell's state moves that index by a fixed
// amount in each tile that shows the cell.
static void paint_tile(unsigned char tx, unsigned char ty, const unsigned char *mul) {
    unsigned int at = RowOff[ty] + tx;
    unsigned char m = mul[ClassMap[at]];
    unsigned int e;
    if (!m) return;                                 // the cell does not show in this tile
    e = World[at];
    switch (PaintDelta) {
    case 1:  e += m; break;
    case 2:  e += m; e += m; break;
    case -1: e -= m; break;
    default: e -= m; e -= m; break;
    }
    World[at] = e;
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
        paint_tile(u - 1, v, ArenaClassMc);
        paint_tile(u, v, ArenaClassMc);
        v++;                                        // lower tile row: slot B
        paint_tile(u - 1, v, ArenaClassMb);
        paint_tile(u, v, ArenaClassMb);
    } else {
        v >>= 1;                                    // one tile row, slot A in both tiles
        paint_tile(u - 1, v, ArenaClassMa);
        paint_tile(u, v, ArenaClassMa);
    }
}

// ------------------------------------------------------ cycle positions ---
// World pixel position of cycle i's ground centre, into CycPX / CycPY.
// The cycle slides from its cell (CycBX / CycBY, see cell_base) towards the
// one it is entering (direction CycDU / CycDV, see aim). In half-tile units a
// straight move is (+-1, +-1) and a side-jump (+-2, 0) or (0, +-2).
// No multiply or divide here: this runs for every cycle on every frame.
static void cell_base(unsigned char i) {
    CycBX[i] = ((int)CycX[i] - CycY[i] + ArU0) << 3;
    CycBY[i] = (((int)CycX[i] + CycY[i] + (ArVh << 1)) << 2) + 4;
}

static void aim(unsigned char i) {
    CycDU[i] = (signed char)(CycNX[i] - CycNY[i]) - (signed char)(CycX[i] - CycY[i]);
    CycDV[i] = (signed char)(CycNX[i] + CycNY[i]) - (signed char)(CycX[i] + CycY[i]);
}

static void cycle_pos(unsigned char i) {
    // Statics, not stack variables: SDCC's code for them is about twice as fast.
    static unsigned char st, o;
    static signed char d;
    static int x;
    st = CycStep[i];
    x = CycBX[i];
    if (st) {
        o = StepOX[i][st];
        d = CycDU[i];
        if (d == 2 || d == -2) o <<= 1;
        if (d > 0) x += o; else if (d < 0) x -= o;
    }
    CycPX[i] = x;
    x = CycBY[i];
    if (st) {
        o = StepOY[i][st];
        d = CycDV[i];
        if (d == 2 || d == -2) o <<= 1;
        if (d > 0) x += o; else if (d < 0) x -= o;
    }
    CycPY[i] = x;
}

static void update_positions(void) {
    unsigned char i;
    for (i = 0; i < NumCyc; i++) cycle_pos(i);
}

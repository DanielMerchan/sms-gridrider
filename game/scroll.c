// GRIDRIDER - Tilemap streaming, the camera, arena drawing and the HUD.
// Part of main.c: included there, not compiled on its own (see main.c).

// ------------------------------------------------------------ scrolling ---
// When the camera crosses a tile boundary, one world column and / or row is
// turned into tilemap words (fill_*), then copied to the tilemap during
// VBlank (put_*) together with the new scroll position. The left screen
// column is blanked while scrolling, which hides the tilemap column that is
// being replaced.
static void fill_col(unsigned char tx) {            // rows WinT..WinT+27
    const unsigned int *p = World + RowOff[WinT] + tx;
    unsigned int *out = ColBuf;
    unsigned char i;
    for (i = 28; i; i--) {
        *out++ = ClassTiles[*p];
        p += WorldW;
    }
}

static void put_col(unsigned char tx) {
    unsigned char y = WinT >= 28 ? WinT - 28 : WinT;
    unsigned char n = 28 - y;
    tx &= 31;
    SMS_loadTileMapColumn(tx, y, ColBuf, n);
    if (y) SMS_loadTileMapColumn(tx, 0, ColBuf + n, y);
}

static void fill_row(unsigned char ty) {            // columns WinL..WinL+31
    const unsigned int *p = World + RowOff[ty] + WinL;
    unsigned int *out = RowBuf;
    unsigned char i;
    for (i = 32; i; i--) *out++ = ClassTiles[*p++];
}

static void put_row(unsigned char ty) {
    unsigned char x = WinL & 31, n = 32 - x;
    if (ty >= 28) ty -= 28;
    SMS_VRAMmemcpy(XYtoADDR(x, ty), RowBuf, (unsigned int)n << 1);
    if (x) SMS_VRAMmemcpy(XYtoADDR(0, ty), RowBuf + n, (unsigned int)x << 1);
}

static void flush_pending(void) {
    if (PendCol != 0xFF) { put_col(PendCol); PendCol = 0xFF; }
    if (PendRow != 0xFF) { put_row(PendRow); PendRow = 0xFF; }
}

static void apply_scroll(void) {
    SMS_setBGScrollX((unsigned char)(0 - CamX));
    SMS_setBGScrollY((unsigned char)CamY);          // CamMaxY is far below 224
}

// Camera at rest at the top left: menus and arenas that fit the screen.
static void camera_reset(void) {
    CamX = CamY = 0;
    WinL = WinT = 0;
    PendCol = PendRow = 0xFF;
    Scrolling = 0;
    apply_scroll();
    SMS_VDPturnOffFeature(VDPFEATURE_LEFTCOLBLANK);
}

// Follow player 1. With snap the camera jumps there (round start); otherwise
// it moves at most 4 pixels a frame, so the tilemap window never has to
// shift by more than one column and one row.
static void camera_update(unsigned char snap) {
    int tx, ty;
    unsigned char k, want;
    if (!Scrolling) return;
    tx = CycPX[0] - 132;                            // centre of the 248 visible pixels
    ty = CycPY[0] - 96;
    if (tx < 8) tx = 8;
    if (tx > CamMaxX) tx = CamMaxX;
    if (ty < 0) ty = 0;
    if (ty > CamMaxY) ty = CamMaxY;
    if (snap) {
        CamX = tx;
        CamY = ty;
        k = (unsigned char)(CamX >> 3);
        WinL = (CamX & 7) ? k + 1 : k;
        k = (unsigned char)(CamY >> 3);
        WinT = k ? k - 1 : 0;
        if (WinT > WorldH - 28) WinT = WorldH - 28;
        return;
    }
    if (tx > CamX + 4) tx = CamX + 4;
    if (tx < CamX - 4) tx = CamX - 4;
    if (ty > CamY + 4) ty = CamY + 4;
    if (ty < CamY - 4) ty = CamY - 4;
    CamX = tx;
    CamY = ty;

    // Columns: with the camera at 8k + r the screen needs k+1..k+32, or only
    // k+1..k+31 when r is 0 (column k is then under the blanked strip).
    k = (unsigned char)(CamX >> 3);
    if (CamX & 7) want = k + 1;
    else want = (WinL == k || WinL == k + 1) ? WinL : k;
    if (want > WinL)      { WinL++; PendCol = WinL + 31; }
    else if (want < WinL) { WinL--; PendCol = WinL; }
    // Rows: the screen needs k..k+24; keep one spare row above.
    k = (unsigned char)(CamY >> 3);
    want = k ? k - 1 : 0;
    if (want > WorldH - 28) want = WorldH - 28;
    if (want > WinT)      { WinT++; PendRow = WinT + 27; }
    else if (want < WinT) { WinT--; PendRow = WinT; }
    if (PendCol != 0xFF) fill_col(PendCol);
    if (PendRow != 0xFF) fill_row(PendRow);
}

// Fill the whole tilemap window from the world.
static void draw_arena(void) {
    unsigned char ty, rows = Scrolling ? 28 : 24;
    for (ty = WinT; ty != (unsigned char)(WinT + rows); ty++) {
        fill_row(ty);
        put_row(ty);
    }
}

// Put the world back on a screen row that text was printed over.
static void restore_row(unsigned char y) {
    y += (unsigned char)(CamY >> 3);
    fill_row(y);
    put_row(y);
}

static void message(const char *s) {
    clear_row(MSG_ROW);
    print_centred(MSG_ROW, s);
}

// Versus arenas leave rows free for the HUD, so it stays up. Over a scrolling
// arena it covers the picture: it is shown while the camera is at rest
// (READY, game over) and removed with hide_hud() when the round starts.
#ifdef AUTOTEST
static void print_hex(unsigned char x, unsigned int v) {    // test figures
    static const char hex[] = "0123456789ABCDEF";
    static char t[5];
    t[0] = hex[v >> 12]; t[1] = hex[(v >> 8) & 15]; t[2] = hex[(v >> 4) & 15]; t[3] = hex[v & 15];
    print_at(x, 22, t);
}
#endif

static void draw_hud(void) {
    if (Scrolling) {
        flush_pending();
        clear_row(0);
        clear_row(1);
    }
    if (OptVersus) {
        print_at(2, 1, "P1");
        print_digit(5, 1, Score[0]);
        print_at(25, 1, "P2");
        print_digit(28, 1, Score[1]);
    } else {
        print_at(2, 1, "LEVEL");
        print_number(8, 1, Level_ + 1);
        print_at(23, 1, "LIVES");
        print_digit(29, 1, Lives);
    }
    print_centred(1, Ar->name);
    fill_screen_row(2, TILE_HUD_EDGE_H | TILE_FLIPPED_Y);
    fill_screen_row(22, TILE_HUD_EDGE_H);
#ifdef AUTOTEST
    // In hexadecimal: slow frames, frames played, rounds won and lost,
    // average and latest end of a frame's work (scanline), lowest stack address.
    StackLow = (const unsigned char *)STACK_FLOOR;
    while (*StackLow == 0xA5) StackLow++;
    print_hex(1, ((unsigned int)Won << 8) | Lost);  // the energy bar may cover this one
    print_hex(6, PlayFrames);
    print_hex(11, Overruns);
    print_hex(16, PlayFrames > Overruns ? (unsigned int)((LineSum << 4) / (PlayFrames - Overruns)) : 0);
    print_hex(21, EndLineMax);
    print_hex(26, (unsigned int)StackLow);
#endif
}

static void hide_hud(void) {
    static const unsigned char rows[5] = { 0, 1, 2, 22, MSG_ROW };
    unsigned char i;
    if (!Scrolling) { clear_row(MSG_ROW); return; }
    for (i = 0; i < 5; i++) restore_row(rows[i]);
}

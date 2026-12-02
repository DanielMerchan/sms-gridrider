#!/usr/bin/env python3
"""Convert the art into Master System binaries for assets2banks.

Reads   resources/manual/<name>.png if present, else resources/gen/<name>.png
        (sprites, font, hud, title) and the arena scenery from arenas.py
Writes  assets/gfx_sprite_tiles.bin   cycle sets (1024 bytes each), crash, marker
        assets/gfx_title_sprites.bin  side-view riders for the title and menu
        assets/gfx_common_tiles.bin   font + hud, always loaded at tile 256
        assets/gfx_title_tiles_a.bin  title screen tiles   (+ _b if it overflows)
        assets/gfx_title_map.bin      32x24 tilemap, 16-bit LE
        assets/gfx_game<n>_tiles_a.bin  arena tiles, one set per arena size (+ _b)
        assets/gfx_bg_pal.bin, assets/gfx_spr_pal.bin
        gfx_ids.h                     tile ids, metasprites, arena tables
        resources/gen/contact_sheet.png

VRAM layout (sprites use tiles 0..255, SMS_useFirstHalfTilesforSprites(1)):
    0   .. 81    sprites: cycles, crash, off-screen marker
    82  .. 255   overflow part (_b) of the current screen's tile set
    256 .. 306   font + hud
    307 .. 447   first part (_a) of the current screen's tile set
Title and game tile sets share the same slots; load the one you show.
"""
import os
import sys

import arenas
from sms import TITLE_PROMPT_ROW
from sms import (BG_GRID, BG_NEON, CYCLE_SETS, CYCLE_TYPE_NAMES, CYCLE_TYPES,
                 FONT_CHARS, FONT_TILES, FRAME_CRASH, FRAME_PLAYER, FRAME_RIVAL,
                 GLOW_CYCLE, GRID_CYCLE, HEADINGS, HUD_TILES, NEON_CYCLE,
                 PALETTE_BG, PALETTE_BG_RGB, PALETTE_SPR, PALETTE_SPR_RGB,
                 SPR_GLOW, SHEET_COLS,
                 SHEET_ROWS, SPRITE_ANCHOR, SPRITE_FRAME, SPRITE_FRAMES, blank,
                 blit, crop, read_png_indexed, sms_colour_byte, write_rgb_png)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GEN = os.path.join(ROOT, "resources", "gen")
MANUAL = os.path.join(ROOT, "resources", "manual")
ASSETS = os.path.join(ROOT, "assets")

BG_BASE = 256
MARKER_TILE = SPRITE_FRAMES * 4           # off-screen rival marker, one 8x16 sprite
SPRITE_SLOTS = MARKER_TILE + 2            # sprite tiles kept in VRAM
# The marker: a small orange diamond (sprite palette indices, 0 = transparent).
MARKER = ["...1....",
          "..181...",
          ".18781..",
          "1877781.",
          ".18781..",
          "..181...",
          "...1....",
          "........"]
SET_A_BASE, SET_A_MAX = BG_BASE + FONT_TILES + HUD_TILES, 448 - (BG_BASE + FONT_TILES + HUD_TILES)
SET_B_BASE, SET_B_MAX = SPRITE_SLOTS, 256 - SPRITE_SLOTS
FLIP_X, FLIP_Y = 0x0200, 0x0400


def load(name, w=None, h=None, palette_rgb=None):
    manual = os.path.join(MANUAL, name + ".png")
    path = manual if os.path.exists(manual) else os.path.join(GEN, name + ".png")
    img, exact = read_png_indexed(path, palette_rgb)
    rel = os.path.relpath(path, ROOT)
    if not exact:
        print(f"warning: {rel} has colours outside the palette; snapped to nearest")
    ih, iw = len(img), len(img[0])
    if iw % 8 or ih % 8:
        sys.exit(f"error: {rel} is {iw}x{ih}; both sides must be multiples of 8")
    if (w and iw != w) or (h and ih != h):
        sys.exit(f"error: {rel} is {iw}x{ih}, expected {w}x{h}")
    print(f"using {rel}")
    return img


def encode_tile(tile):
    """8x8 indices -> 32 bytes, 4 bitplanes per row, leftmost pixel in bit 7."""
    out = bytearray()
    for row in tile:
        for plane in range(4):
            byte = 0
            for x, c in enumerate(row):
                byte |= ((c >> plane) & 1) << (7 - x)
            out.append(byte)
    return bytes(out)


def tiles_of(img):
    return [crop(img, x, y, 8, 8)
            for y in range(0, len(img), 8) for x in range(0, len(img[0]), 8)]


def flips(tile):
    fx = [row[::-1] for row in tile]
    return ((tile, 0), (fx, FLIP_X), (tile[::-1], FLIP_Y), (fx[::-1], FLIP_X | FLIP_Y))


def key(tile):
    return bytes(c for row in tile for c in row)


class TileSet:
    """Deduplicating tile set for one screen. Common tiles (font, hud) are
    found first; new tiles go to the shared screen slots."""

    def __init__(self, name, common_lookup):
        self.name, self.tiles, self.lookup = name, [], dict(common_lookup)

    def vram(self, i):
        return SET_A_BASE + i if i < SET_A_MAX else SET_B_BASE + (i - SET_A_MAX)

    def entry(self, tile):
        """Tilemap word (VRAM index | flip flags) that shows this tile."""
        k = key(tile)
        if k not in self.lookup:
            idx = self.vram(len(self.tiles))
            self.tiles.append(tile)
            for variant, flag in flips(tile):
                self.lookup.setdefault(key(variant), (idx, flag))
        idx, flag = self.lookup[k]
        return idx | flag

    def bins(self):
        if len(self.tiles) > SET_A_MAX + SET_B_MAX:
            sys.exit(f"error: {self.name} needs {len(self.tiles)} tiles, "
                     f"max {SET_A_MAX + SET_B_MAX}")
        a = b"".join(encode_tile(t) for t in self.tiles[:SET_A_MAX])
        b = b"".join(encode_tile(t) for t in self.tiles[SET_A_MAX:])
        return a, b


def main():
    os.makedirs(ASSETS, exist_ok=True)
    for old in os.listdir(ASSETS):                 # drop outputs of older layouts
        if old.startswith(("gfx_", "arena_")) and old.endswith(".bin"):
            os.remove(os.path.join(ASSETS, old))

    # ---- sprites: each 16x16 frame -> 4 tiles in 8x16 order (TL, BL, TR, BR)
    sheet = load("sprites", SHEET_COLS * SPRITE_FRAME, SHEET_ROWS * SPRITE_FRAME,
                 PALETTE_SPR_RGB)
    sprite_tiles = []
    frames = [(c, r) for r in range(CYCLE_SETS) for c in range(8)]
    frames += [(c, CYCLE_SETS) for c in range(4)]
    for c, r in frames:
        for dx, dy in ((0, 0), (0, 8), (8, 0), (8, 8)):
            sprite_tiles.append(crop(sheet, c * SPRITE_FRAME + dx, r * SPRITE_FRAME + dy, 8, 8))

    sprite_tiles.append([[0 if ch == "." else int(ch) for ch in row] for row in MARKER])
    sprite_tiles.append([[0] * 8 for _ in range(8)])

    # ---- title / menu riders: four 16x16 frames, then four 8x16 beam pieces
    rsheet = load("title_sprites", 4 * SPRITE_FRAME + 4 * 8, SPRITE_FRAME, PALETTE_SPR_RGB)
    # Sprite colour 5 is left free here: the menu repaints it and draws its
    # highlighted text with it (font pixels are index 5 in either palette).
    rsheet = [[12 if p == 5 else p for p in row] for row in rsheet]
    rider_tiles = []
    for f in range(4):
        for dx, dy in ((0, 0), (0, 8), (8, 0), (8, 8)):
            rider_tiles.append(crop(rsheet, f * SPRITE_FRAME + dx, dy, 8, 8))
    for b in range(4):
        for dy in (0, 8):
            rider_tiles.append(crop(rsheet, 4 * SPRITE_FRAME + b * 8, dy, 8, 8))

    # ---- common background tiles
    font = tiles_of(load("font", 128, FONT_TILES // 16 * 8))
    hud = tiles_of(load("hud", HUD_TILES * 8, 8))
    common = font + hud
    common_lookup = {}
    for idx, tile in enumerate(common):
        for variant, flag in flips(tile):
            common_lookup.setdefault(key(variant), (BG_BASE + idx, flag))

    # ---- title screen
    title_img = load("title", 256, 192)
    title_set = TileSet("title screen", common_lookup)
    title_map = bytearray()
    for tile in tiles_of(title_img):
        e = title_set.entry(tile)
        title_map += bytes((e & 0xFF, e >> 8))

    # ---- arenas
    data = arenas.build()
    # One tile set per arena size: all the arenas together need more tiles
    # than fit in VRAM, and only one size is on screen at a time.
    game_sets, class_tiles = [], []
    for g in arenas.SIZES:
        used = set()
        for a in data["arenas"]:
            if a["geo"] is g:
                used |= a["entries"]
        ts = TileSet(f"arena tile set {len(game_sets)}", common_lookup)
        class_tiles.append([ts.entry(t) if i in used else 0
                            for i, t in enumerate(data["tiles"])])
        game_sets.append(ts)

    outputs = {
        "gfx_sprite_tiles.bin": b"".join(encode_tile(t) for t in sprite_tiles),
        "gfx_title_sprites.bin": b"".join(encode_tile(t) for t in rider_tiles),
        "gfx_common_tiles.bin": b"".join(encode_tile(t) for t in common),
        "gfx_title_map.bin": bytes(title_map),
        "gfx_bg_pal.bin": bytes(sms_colour_byte(c) for c in PALETTE_BG),
        "gfx_spr_pal.bin": bytes(sms_colour_byte(c) for c in PALETTE_SPR),
    }
    assert len(data["classes"]) <= 256, "class numbers no longer fit in a byte"
    for a in data["arenas"]:
        stem = arenas.file_stem(a)
        outputs[stem + "_map.bin"] = bytes(a["classmap"])
        cells = bytearray()
        for row in a["grid"]:          # rows padded to the game's grid stride
            cells += bytes(min(c, arenas.WALL) for c in row)
            cells += bytes([arenas.WALL] * (arenas.STRIDE - len(row)))
        outputs[stem + "_cells.bin"] = bytes(cells)
        words = bytearray()            # ArenaClassTiles index of every tile, all cells empty
        for c in a["classmap"]:
            e = data["classes"][c][2]
            words += bytes((e & 0xFF, e >> 8))
        outputs[stem + "_tiles.bin"] = bytes(words)
    sizes = {}
    for label, ts in [("title", title_set)] + [(f"game{i}", ts) for i, ts in enumerate(game_sets)]:
        a, b = ts.bins()
        outputs[f"gfx_{label}_tiles_a.bin"] = a
        if b:
            outputs[f"gfx_{label}_tiles_b.bin"] = b
        sizes[label] = (len(ts.tiles), bool(b))
    for name, blob in outputs.items():
        with open(os.path.join(ASSETS, name), "wb") as f:
            f.write(blob)
        print(f"wrote assets/{name}  {len(blob)} bytes")

    write_header(sizes, data, class_tiles)
    preview(sheet, common, title_img, data, game_sets)
    print(f"title tiles {sizes['title'][0]}, arena tiles "
          f"{' / '.join(str(sizes[f'game{i}'][0]) for i in range(len(game_sets)))} "
          f"(max {SET_A_MAX + SET_B_MAX}), tile classes {len(data['classes'])}")


def c_rows(values, per_row, fmt="{}"):
    return ["    " + ", ".join(fmt.format(v) for v in values[i:i + per_row]) + ","
            for i in range(0, len(values), per_row)]


def write_header(sizes, data, class_tiles):
    ax, ay = SPRITE_ANCHOR
    n_arena = len(data["arenas"])
    L = []
    L.append("// Generated by tools/png2sms.py - do not edit by hand.")
    L.append("#ifndef GFX_IDS_H")
    L.append("#define GFX_IDS_H")
    L.append("")
    L.append("// ---- VRAM layout (SPRITEMODE_TALL, SMS_useFirstHalfTilesforSprites(1))")
    L.append(f"// 0..{SPRITE_SLOTS - 1} sprites, {SPRITE_SLOTS}..255 screen set part B, 256.. font + hud, then screen set part A")
    L.append(f"#define GFX_SPRITE_TILE_COUNT   {SPRITE_SLOTS}")
    L.append(f"#define GFX_BG_TILE_BASE        {BG_BASE}")
    L.append(f"#define GFX_SET_A_TILE          {SET_A_BASE}     // load gfx_<screen>_tiles_a here")
    L.append(f"#define GFX_SET_B_TILE          {SET_B_BASE}      // load gfx_<screen>_tiles_b here")
    L.append(f"#define GFX_TITLE_HAS_B         {int(sizes['title'][1])}")
    L.append("// The arena tiles come in one set per arena size (ArenaDef.size): load both")
    L.append("// parts of ArenaTileSets[size] (part b may be empty).")
    L.append("typedef struct {")
    L.append("    const unsigned char *a, *b;")
    L.append("    unsigned int a_size, b_size;")
    L.append("    unsigned char a_bank, b_bank;")
    L.append("} ArenaTileSet;")
    L.append(f"static const ArenaTileSet ArenaTileSets[{len(arenas.SIZES)}] = {{")
    for i in range(len(arenas.SIZES)):
        a = f"gfx_game{i}_tiles_a_bin"
        b = f"gfx_game{i}_tiles_b_bin"
        if sizes[f"game{i}"][1]:
            L.append(f"    {{ {a}, {b}, {a}_size, {b}_size, {a}_bank, {b}_bank }},")
        else:
            L.append(f"    {{ {a}, 0, {a}_size, 0, {a}_bank, 0 }},")
    L.append("};")
    L.append("")
    L.append("// ---- Palette animation: write GfxXxxCycle[step] to the palette entry")
    for name, idx, cyc, which in (("NEON", BG_NEON, NEON_CYCLE, "background"),
                                  ("GRID", BG_GRID, GRID_CYCLE, "background"),
                                  ("GLOW", SPR_GLOW, GLOW_CYCLE, "sprite")):
        L.append(f"#define GFX_{name}_INDEX         {idx}      // {which} palette")
        L.append(f"#define GFX_{name}_STEPS         {len(cyc)}")
        vals = ", ".join(f"0x{sms_colour_byte(c):02X}" for c in cyc)
        L.append(f"static const unsigned char Gfx{name.capitalize()}Cycle[{len(cyc)}] = {{ {vals} }};")
    L.append("")
    L.append("// ---- Common background tiles (absolute VRAM indices)")
    L.append(f"#define TILE_FONT               {BG_BASE}")
    L.append(f'#define GFX_FONT_CHARS          "{FONT_CHARS}"')
    L.append("// The font is colour 5. Drawn with TILE_USE_SPRITE_PALETTE it takes sprite")
    L.append("// colour 5 instead, which the menu sets to GFX_TEXT_HILITE for the chosen row.")
    L.append(f"#define GFX_TEXT_INDEX          5")
    L.append(f"#define GFX_TEXT_HILITE         0x{sms_colour_byte((3, 3, 0)):02X}")
    L.append(f"#define TILE_BLANK              {BG_BASE + FONT_CHARS.index(' ')}")
    L.append(f"#define TILE_DIGIT_0            {BG_BASE + FONT_CHARS.index('0')}")
    L.append(f"#define TILE_LETTER_A           {BG_BASE + FONT_CHARS.index('A')}")
    L.append(f"#define TILE_HUD_CORNER         {BG_BASE + FONT_TILES}      // top-left; flip for the others")
    L.append(f"#define TILE_HUD_EDGE_H         {BG_BASE + FONT_TILES + 1}      // top; TILE_FLIPPED_Y for bottom")
    L.append(f"#define TILE_HUD_EDGE_V         {BG_BASE + FONT_TILES + 2}      // left; TILE_FLIPPED_X for right")
    L.append("")
    L.append("// ---- Sprites: 16x16 frames, two 8x16 sprites each (4 tiles per frame)")
    L.append("// gfx_sprite_tiles_bin holds every cycle set; copy the ones in use into VRAM:")
    L.append("//   set = colour * GFX_CYCLE_TYPES + type   (colour 0 = player 1, 1 = player 2 / CPU)")
    L.append("// A set is 8 frames (anim * 4 + heading), GFX_CYCLE_SET_BYTES long. With two")
    L.append("// cycles load whole sets at tiles 0 and 32; with up to four, load only the")
    L.append("// first half of each (GFX_CYCLE_HALF_BYTES, one anim frame) at tiles 0, 16, 32, 48.")
    L.append("// Crash frames always go to tile 64.")
    L.append(f"#define GFX_CYCLE_TYPES         {CYCLE_TYPES}")
    L.append(f"#define GFX_CYCLE_SET_BYTES     {8 * 4 * 32}")
    L.append(f"#define GFX_CYCLE_HALF_BYTES    {4 * 4 * 32}")
    L.append(f"#define GFX_CRASH_OFFSET        {CYCLE_SETS * 8 * 4 * 32}")
    L.append(f"#define GFX_CRASH_BYTES         {4 * 4 * 32}")
    L.append("// Marker for a rival that is off the screen: one 8x16 sprite, the diamond is")
    L.append("// 7x7 pixels at its top left. Load GFX_MARKER_BYTES at tile GFX_MARKER_TILE.")
    L.append(f"#define GFX_MARKER_OFFSET       {(CYCLE_SETS * 8 + 4) * 4 * 32}")
    L.append(f"#define GFX_MARKER_BYTES        {2 * 32}")
    L.append(f"#define GFX_MARKER_TILE         {MARKER_TILE}")
    L.append(f"// Cycle types: {', '.join(f'{i}={n}' for i, n in enumerate(CYCLE_TYPE_NAMES))}")
    L.append(f"// Headings: {', '.join(f'{i}={h}' for i, h in enumerate(HEADINGS))}")
    L.append(f"#define SPRFRAME_PLAYER         {FRAME_PLAYER}       // + anim (0..1) * 4 + heading")
    L.append(f"#define SPRFRAME_RIVAL          {FRAME_RIVAL}")
    L.append(f"#define SPRFRAME_CRASH          {FRAME_CRASH}      // + step (0..3)")
    L.append("// A frame is two 8x16 sprites: tile frame * 4 at (x - AX, y - AY) and tile")
    L.append("// frame * 4 + 2 at (x - AX + 8, y - AY), where (x, y) is the cell centre.")
    L.append(f"#define GFX_SPRITE_AX           {ax}")
    L.append(f"#define GFX_SPRITE_AY           {ay}")
    L.append("")
    L.append(f"#define GFX_TITLE_PROMPT_ROW    {TITLE_PROMPT_ROW}      // PRESS BUTTON 1")
    L.append("// ---- Title / menu riders: load gfx_title_sprites_bin at sprite tile 0.")
    L.append("// A rider is two 8x16 sprites (tile, tile + 2); a beam piece is one.")
    L.append("#define RIDER_BLUE_TILE         0       // rides right; + 4 for the second frame")
    L.append("#define RIDER_ORANGE_TILE       8       // rides left;  + 4 for the second frame")
    L.append("#define BEAM_BLUE_TILE          16      // solid; + 2 for the fading end piece")
    L.append("#define BEAM_ORANGE_TILE        20")
    L.append("")
    L.append("// ---- Arenas (see tools/arenas.py)")
    L.append("// An arena is a world of w x h tiles. Small arenas (the first")
    L.append("// ARENA_SMALL_COUNT, used by 2P versus) are exactly one screen; big ones scroll.")
    L.append("// Cell (cx, cy) is a 16x8 diamond at world pixel (8u - 8, 4v) with")
    L.append("// u = cx - cy + u0, v = cx + cy + v0. Its centre is (8u, 4v + 4).")
    L.append("// World tile (tx, ty) shows parts of up to three cells:")
    L.append("//   tx even: A = (u=tx,   v=2ty), B = (u=tx+1, v=2ty-1), C = (u=tx+1, v=2ty+1)")
    L.append("//   tx odd:  A = (u=tx+1, v=2ty), B = (u=tx,   v=2ty-1), C = (u=tx,   v=2ty+1)")
    L.append("// Its picture is ArenaClassTiles[offset + a * ma + b * mb + c * mc], where")
    L.append("// class = map[ty * w + tx] gives offset and the multipliers, and a, b, c are")
    L.append("// the states (0..2) of the cells. A multiplier of 0 means that cell does not")
    L.append("// show in the tile. Classes below ARENA_STATIC_CLASSES show no cell at all.")
    L.append("// The game keeps that index for every world tile in RAM (starting from the")
    L.append("// arena's 'tiles' data, all cells empty), and when a cell changes state it")
    L.append("// adds (new - old) * multiplier to the 2 or 4 tiles that show the cell.")
    L.append(f"#define ARENA_COUNT             {n_arena}")
    L.append(f"#define ARENA_SMALL_COUNT       {arenas.SMALL_COUNT}")
    L.append(f"#define ARENA_STRIDE            {arenas.STRIDE}")
    L.append(f"#define ARENA_MAX_N             {max(g.n for g in arenas.SIZES)}")
    L.append(f"#define ARENA_MAX_H             {max(g.h for g in arenas.SIZES)}")
    L.append(f"#define ARENA_MAX_TILES         {max(g.w * g.h for g in arenas.SIZES)}")
    L.append(f"#define ARENA_ROW_TOP           {arenas.SMALL.row_top}       // small arenas: first row below the HUD")
    L.append(f"#define ARENA_ROWS              {arenas.SMALL.rows}")
    L.append(f"#define CELL_FLOOR              {arenas.FLOOR}")
    L.append(f"#define CELL_TRAIL_P1           {arenas.TRAIL1}")
    L.append(f"#define CELL_TRAIL_P2           {arenas.TRAIL2}")
    L.append(f"#define CELL_WALL               {arenas.WALL}")
    n_cls = len(data["classes"])
    L.append(f"#define ARENA_STATIC_CLASSES    {data['n_static']}")
    for slot, label in enumerate(("Ma", "Mb", "Mc")):
        L.append(f"static const unsigned char ArenaClass{label}[{n_cls}] = {{")
        L += c_rows([m[slot] for _, m, _ in data["classes"]], 32)
        L.append("};")
    L.append("// One table per arena size; pictures that size never shows are 0.")
    L.append(f"static const unsigned int ArenaClassTiles[{len(class_tiles)}][{len(class_tiles[0])}] = {{")
    for table in class_tiles:
        L.append("  {")
        L += c_rows(table, 12, "0x{:04X}")
        L.append("  },")
    L.append("};")
    L.append("// tiles: w * h ArenaClassTiles indices (16 bit) for the empty arena (banked).")
    L.append("// map: w * h class numbers (banked). cells: n rows of ARENA_STRIDE bytes,")
    L.append(f"// {arenas.WALL} = blocked (walls, blocks, pits), {arenas.FLOOR} = floor (banked).")
    L.append("// size: index into ArenaStarts. scroll: the world is larger than the screen.")
    L.append("typedef struct {")
    L.append("    const char *name;")
    L.append("    unsigned char n, u0, v0, w, h, size, scroll;")
    L.append("    const unsigned char *map, *cells, *tiles;")
    L.append("    unsigned char map_bank, cells_bank, tiles_bank;")
    L.append("} ArenaDef;")
    L.append(f"static const ArenaDef Arenas[{n_arena}] = {{")
    for a in data["arenas"]:
        g, stem = a["geo"], arenas.file_stem(a)
        L.append(f'    {{ "{a["name"]}", {g.n}, {g.u0}, {g.v0}, {g.w}, {g.h}, '
                 f'{arenas.SIZES.index(g)}, {int(g.w > 32 or g.h > 24)}, '
                 f'{stem}_map_bin, {stem}_cells_bin, {stem}_tiles_bin, '
                 f'{stem}_map_bin_bank, {stem}_cells_bin_bank, {stem}_tiles_bin_bank }},')
    L.append("};")
    L.append("// Start cell and heading (cx, cy, heading) for cycle slots 0..3, per arena size")
    L.append("#define ARENA_MAX_CYCLES        4")
    L.append(f"static const unsigned char ArenaStarts[{len(arenas.SIZES)}][4][3] = {{")
    for g in arenas.SIZES:
        assert len(g.starts) == 4
        L.append("    { " + ", ".join(f"{{ {s[0]}, {s[1]}, {s[2]} }}" for s in g.starts) + " },")
    L.append("};")
    for i, a in enumerate(data["arenas"]):
        prefix = "ARENA_" if a["geo"] is arenas.SMALL else "ARENA_BIG_"
        L.append(f"#define {prefix + a['name']:<22}  {i}")
    L.append("")
    L.append("#endif")
    with open(os.path.join(ROOT, "gfx_ids.h"), "w") as f:
        f.write("\n".join(L) + "\n")
    print("wrote gfx_ids.h")


def preview(sheet, common, title_img, data, game_sets):
    game_tiles = [t for ts in game_sets for t in ts.tiles + [[[13] * 8] * 8] * (-len(ts.tiles) % 32)]
    """Contact sheet: sprites, common tiles, arena tile set, title, arenas."""
    pad = 8
    game_rows = (len(game_tiles) + 31) // 32
    com_rows = (len(common) + 31) // 32
    w = 256 + 2 * pad
    h = pad + len(sheet) + pad + com_rows * 8 + pad + game_rows * 8 + pad + 192 + pad
    canvas = blank(w, h, 13)
    y = pad
    blit(canvas, blank(128, len(sheet), 1), pad, y)
    blit(canvas, sheet, pad, y, transparent=0)
    blit(canvas, blank(128, len(sheet), 0), pad + 128, y)
    blit(canvas, sheet, pad + 128, y, transparent=0)
    y += len(sheet) + pad
    for i, tile in enumerate(common):
        blit(canvas, tile, pad + (i % 32) * 8, y + (i // 32) * 8)
    y += com_rows * 8 + pad
    for i, tile in enumerate(game_tiles):
        blit(canvas, tile, pad + (i % 32) * 8, y + (i // 32) * 8)
    y += game_rows * 8 + pad
    blit(canvas, title_img, pad, y)
    scale = 2
    # Sprites use red at index 15, the background slate; show each correctly.
    split = pad + len(sheet)
    rgb = []
    for yy, row in enumerate(canvas):
        pal = PALETTE_SPR_RGB if yy < split else PALETTE_BG_RGB
        line = [pal[c] for c in row for _ in range(scale)]
        rgb += [line] * scale
    write_rgb_png(os.path.join(GEN, "contact_sheet.png"), rgb)
    print("wrote resources/gen/contact_sheet.png")
    arenas.main()


if __name__ == "__main__":
    main()

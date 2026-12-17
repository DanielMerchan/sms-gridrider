#!/usr/bin/env python3
"""Convert the art into Master System binaries for assets2banks.

Reads   resources/manual/<name>.png if present, else resources/gen/<name>.png
        (sprites, font, hud, title) and the arena scenery from arenas.py
Writes  assets/gfx_sprite_tiles.bin   crash frames, off-screen marker, boost meters
        assets/gfx_cycles<n>.bin      every cycle type, in the variants of CYCLE_ART
        assets/gfx_menu_pic<n>.bin    the menu's pictures of the riders
        assets/gfx_menu_map<n>.bin    small maps of the arenas for the menu
        assets/gfx_menu_bits.bin      speed pips and trail samples for the menu
        assets/gfx_common_tiles.bin   font + hud, always loaded at tile 256
        assets/gfx_title_tiles_a.bin  title screen tiles   (+ _b if it overflows)
        assets/gfx_title_map.bin      32x24 tilemap, 16-bit LE
        assets/set_<name>_a.bin       arena tiles, one file per tile set (+ _b)
        assets/stage_<n>_info.bin     per stage: class map and class tables, see gfx_ids.h
        assets/arena_<name>_cells.bin cell grid of an arena
        assets/gfx_bg_pal.bin, assets/gfx_spr_pal.bin
        gfx_ids.h                     tile ids, metasprites, arena tables
        resources/gen/contact_sheet.png

VRAM layout (sprites use tiles 0..255, SMS_useFirstHalfTilesforSprites(1)):
    0   .. 57    sprites: cycles, crash, off-screen markers, boost meters
    58  .. 255   overflow part (_b) of the current screen's tile set
    256 .. 306   font + hud
    307 .. 447   first part (_a) of the current screen's tile set
Title and game tile sets share the same slots; load the one you show.
"""
import os
import sys

import arenas
from sms import TITLE_PROMPT_ROW
from sms import (BG_GRID, BG_NEON, CYCLE_SETS, CYCLE_TYPE_NAMES, CYCLE_TYPES,
                 FONT_CHARS, FONT_TILES,
                 GLOW_CYCLE, GRID_CYCLE, HEADINGS, HUD_TILES, NEON_CYCLE,
                 PALETTE_BG, PALETTE_BG_RGB, PALETTE_SPR, PALETTE_SPR_RGB,
                 PALETTE_ENDING, PALETTE_TITLE, RIVAL_INKS, SPR_GLOW, TYPE_COLOURS, SHEET_COLS,
                 SHEET_ROWS, SPRITE_ANCHOR, SPRITE_FRAME, blank,
                 blit, crop, read_png_indexed, sms_colour_byte, write_rgb_png)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GEN = os.path.join(ROOT, "resources", "gen")
MANUAL = os.path.join(ROOT, "resources", "manual")
ASSETS = os.path.join(ROOT, "assets")

BG_BASE = 256
# Sprite tiles in VRAM. A cycle keeps only the frame being shown (4 tiles) and
# the game uploads the next one when it changes, so nothing is wasted on
# headings nobody is riding in.
CRASH_TILE = 4 * 4                        # after four cycles of four tiles
MARKER_TILE = CRASH_TILE + 4 * 4          # off-screen markers, one 8x16 sprite per rival
METER_TILE = MARKER_TILE + 3 * 2
METER_STEPS = 5                           # a meter piece holds 0..4 bars
SPRITE_SLOTS = METER_TILE + 2 * METER_STEPS * 2     # two meters: player 1, player 2
# The marker: a small diamond in the rivals' colour (sprite palette indices, 0 = transparent).
MARKER = ["...1....",
          "..181...",
          ".18781..",
          "1877781.",
          ".18781..",
          "..181...",
          "...1....",
          "........"]


# Recolourings of the sheet: one rival keeps the four tones of entries 6..9;
# several have two entries each, and their shaded side is the tyre grey.
def inks(slot):
    mid, light = RIVAL_INKS[slot - 1]
    return {6: 10, 7: mid, 8: light, 9: light, 11: 10}


# gfx_cycles<n>.bin: (group of rows in the sprite sheet, recolouring)
CYCLE_ART = [
    (0, {}),                  # 0: player 1
    (1, {}),                  # 1: the other rider, when there is only one
    (1, inks(1)),             # 2: one of several rivals: slot + 1
    (1, inks(2)),
    (1, inks(3)),
    (0, {14: 12, 11: 10}),    # 5: player 1 against three
]


def recolour(tile, ink):
    return [[ink.get(c, c) for c in row] for row in tile]


def meter(bars, colour):
    """One 8x8 piece of a boost meter: four slots, `bars` of them lit."""
    tile = [[1] * 8 for _ in range(7)] + [[0] * 8]
    for y in range(1, 6):
        for x in range(0, 8, 2):
            tile[y][x] = colour if x // 2 < bars else 10
    return tile


SET_A_BASE, SET_A_MAX = BG_BASE + FONT_TILES + HUD_TILES, 448 - (BG_BASE + FONT_TILES + HUD_TILES)
SET_B_BASE, SET_B_MAX = SPRITE_SLOTS, 256 - SPRITE_SLOTS
FLIP_X, FLIP_Y = 0x0200, 0x0400
CELL_WALL = 255        # run-time value of a blocked cell (arenas.WALL and PIT in the tools)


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


def intro_trails():
    """The trails of the opening: a piece of 16x16 pixels that repeats 16 to the
    right and 8 down, for player 1 and for each rival slot."""
    tiles = []
    for colour in (7, 9, 10, 11):
        img = [[0] * 16 for _ in range(16)]
        for x in range(16):
            for d in range(8):
                light = d in (3, 4) and 4 <= x < 12
                img[x // 2 + d][x] = 13 if d in (0, 7) else 5 if light else colour
        tiles += tiles_of(img)
    return tiles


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


MENU_PICTURES, MENU_PIC_W, MENU_PIC_H = 5, 9, 7      # resources/manual/menu_riders.png, in tiles
MENU_SAMPLE_W = 8


def menu_bits():
    """Speed pips and a sample of each kind of trail: solid, fading, with gaps."""
    out = []
    for ink in (4, 13):
        out.append([[ink if 1 <= y <= 5 and 1 <= x + (y - 3) // 3 <= 5 else 0 for x in range(8)] for y in range(8)])
    for kind in range(3):
        strip = blank(MENU_SAMPLE_W * 8, 8)
        for x in range(MENU_SAMPLE_W * 8):
            if kind == 1 and (x * 7 + 3) % 16 > x * 16 // (MENU_SAMPLE_W * 8) + 2:
                continue
            if kind == 2 and x % 24 >= 16:
                continue
            for y, ink in enumerate((0, 8, 8, 7, 7, 7, 6, 0)):
                strip[y][x] = 2 if y == 3 and x % 8 in (3, 4, 5) else ink
        out += tiles_of(strip)
    # an arrow pointing up and to the right, for the controls
    arrow = ["...#####", "....####", "...#####", "..###.##", ".###...#", "###.....", "##......", "........"]
    out.append([[4 if c == "#" else 0 for c in row] for row in arrow])
    return out


def menu_fonts(font):
    """The font again, twice: white on a blue bar, for the chosen row, and in
    cyan, for the labels."""
    return ([[[6 if c == 0 else c for c in row] for row in t] for t in font]
            + [recolour(t, {5: 4}) for t in font])


def arena_map(arena):
    """A 64x32 picture of an arena seen as in the game: one pixel or two a cell."""
    img, n = blank(64, 32), arena["geo"].n
    k = 32 // n                                    # cells of small arenas are twice the size
    ink = {arenas.FLOOR: 7, arenas.WALL: 4, arenas.PIT: 0}
    for cy in range(n):
        for cx in range(n):
            c = arena["grid"][cy][cx]
            edge = cx in (0, n - 1) or cy in (0, n - 1)
            colour = 14 if edge else ink[c]
            for sy in range(k):
                for sx in range(k):
                    u, v = cx * k + sx - cy * k - sy + 31, cx * k + sx + cy * k + sy
                    for x in (u, u + 1):
                        if 0 <= x < 64 and v // 2 < 32:
                            img[v // 2][x] = colour
    return img


def mismatch(want, got):
    """How wrong one picture looks in place of another. Worst is a trail
    colour (entries 6..11) that does not belong there at all."""
    strangers = set(got) - set(want)
    return (sum(1 for p in got if p in strangers and 6 <= p <= 11),
            sum(a != b for a, b in zip(want, got)))


def fill_set(name, stages, common_lookup):
    """Tile set for some stages; adds "words" (tilemap word per entry) to each.

    Pictures that must be exact go in first. Those where two trails share one
    tile take what room is left; when there is none, such a tile shows its
    nearest picture instead (a corner of a cell in the colour of the trail
    next to it). The cells themselves are always right: only the look."""
    ts = TileSet(name, common_lookup)
    exact = near = 0
    for s in stages:
        s["words"] = [ts.entry(t) if cost is None else None for t, cost in s["entries"]]
    for tier in (2, 1, 0):
        for s in stages:
            for i, (t, cost) in enumerate(s["entries"]):
                if cost == tier and (key(t) in ts.lookup or len(ts.tiles) < SET_A_MAX + SET_B_MAX):
                    s["words"][i] = ts.entry(t)
    for s in stages:
        ends = [off for _, off in s["classes"]][1:] + [len(s["entries"])]
        for (_, off), end in zip(s["classes"], ends):
            have = [i for i in range(off, end) if s["words"][i] is not None]
            for i in range(off, end):
                if s["words"][i] is None:
                    k = key(s["entries"][i][0])
                    best = min(have, key=lambda j: mismatch(k, key(s["entries"][j][0])))
                    s["words"][i] = s["words"][best]
                    near += 1
                else:
                    exact += 1
    print(f"tile set {name}: {len(ts.tiles)} of {SET_A_MAX + SET_B_MAX} tiles, "
          f"{near} of {exact + near} pictures approximated")
    return ts


def main():
    os.makedirs(ASSETS, exist_ok=True)
    for old in os.listdir(ASSETS):                 # drop outputs of older layouts
        if old.startswith(("gfx_", "arena_", "set_", "stage_")) and old.endswith(".bin"):
            os.remove(os.path.join(ASSETS, old))

    # ---- sprites: each 16x16 frame -> 4 tiles in 8x16 order (TL, BL, TR, BR)
    sheet = load("sprites", SHEET_COLS * SPRITE_FRAME, SHEET_ROWS * SPRITE_FRAME,
                 PALETTE_SPR_RGB)
    def frame_tiles(c, r):
        return [crop(sheet, c * SPRITE_FRAME + dx, r * SPRITE_FRAME + dy, 8, 8)
                for dx, dy in ((0, 0), (0, 8), (8, 0), (8, 8))]

    empty = [[0] * 8 for _ in range(8)]
    cycle_tiles = [[recolour(t, ink) for r in range(CYCLE_TYPES) for c in range(8)
                    for t in frame_tiles(c, group * CYCLE_TYPES + r)] for group, ink in CYCLE_ART]
    sprite_tiles = [t for c in range(4) for t in frame_tiles(c, CYCLE_SETS)]
    mark = [[0 if ch == "." else int(ch) for ch in row] for row in MARKER]
    marker_tiles = []                              # for one rival, then for several
    for ink in ({}, {}, {}, inks(1), inks(2), inks(3)):
        marker_tiles += [recolour(mark, ink), empty]
    sprite_tiles += marker_tiles[:6]
    for colour in (4, 8):
        for bars in range(METER_STEPS):
            sprite_tiles += [meter(bars, colour), empty]
    assert len(sprite_tiles) == SPRITE_SLOTS - CRASH_TILE

    # ---- menu: pictures of the riders, small maps of the arenas, bars and trails
    riders = load("menu_riders", MENU_PICTURES * MENU_PIC_W * 8, MENU_PIC_H * 8)
    # White is entry 2 in the menu: entry 5 turns yellow in its second palette.
    riders = [[2 if c == 5 else c for c in row] for row in riders]
    pictures = [tiles_of(crop(riders, n * MENU_PIC_W * 8, 0, MENU_PIC_W * 8, MENU_PIC_H * 8))
                for n in range(MENU_PICTURES)]

    # ---- common background tiles
    font = tiles_of(load("font", 128, FONT_TILES // 16 * 8))
    hud = tiles_of(load("hud", HUD_TILES * 8, 8))
    common = font + hud
    common_lookup = {}
    for idx, tile in enumerate(common):
        for variant, flag in flips(tile):
            common_lookup.setdefault(key(variant), (BG_BASE + idx, flag))

    # ---- title screen
    title_rgb = [tuple(v * 85 for v in c) for c in PALETTE_TITLE]
    title_img = load("title", 256, 192, title_rgb)
    title_set = TileSet("title screen", common_lookup)
    title_map = bytearray()
    for tile in tiles_of(title_img):
        e = title_set.entry(tile)
        title_map += bytes((e & 0xFF, e >> 8))

    # ---- the last screen of the campaign
    ending_img = load("ending", 256, 192, [tuple(v * 85 for v in c) for c in PALETTE_ENDING])
    ending_set = TileSet("ending screen", common_lookup)
    ending_map = b"".join(bytes((e & 0xFF, e >> 8)) for e in map(ending_set.entry, tiles_of(ending_img)))

    # ---- arenas
    data = arenas.build()
    # The arenas together need far more tiles than fit in VRAM, so they are
    # split into sets: see arenas.STAGES.
    stages = []
    for geo, name, rivals, set_name in arenas.STAGES:
        arena = next(a for a in data["arenas"] if a["geo"] is geo and a["name"] == name)
        stages.append(dict(arenas.stage_tiles(data, arena, rivals), arena=arena,
                           rivals=rivals, set=set_name))
    set_names = list(dict.fromkeys(s["set"] for s in stages))
    sets = {n: fill_set(n, [s for s in stages if s["set"] == n], common_lookup) for n in set_names}

    outputs = {
        "gfx_sprite_tiles.bin": b"".join(encode_tile(t) for t in sprite_tiles),
        "gfx_menu_bits.bin": b"".join(encode_tile(t) for t in menu_bits()),
        "gfx_intro_trails.bin": b"".join(encode_tile(t) for t in intro_trails()),
        "gfx_menu_fonts.bin": b"".join(encode_tile(t) for t in menu_fonts(font)),
        "gfx_common_tiles.bin": b"".join(encode_tile(t) for t in common),
        "gfx_title_map.bin": bytes(title_map),
        "gfx_ending_map.bin": ending_map,
        "gfx_ending_pal.bin": bytes(sms_colour_byte(c) for c in PALETTE_ENDING),
        "gfx_title_pal.bin": bytes(sms_colour_byte(c) for c in PALETTE_TITLE),
        "gfx_bg_pal.bin": bytes(sms_colour_byte(c) for c in PALETTE_BG),
        "gfx_spr_pal.bin": bytes(sms_colour_byte(c) for c in PALETTE_SPR),
    }
    for n, tiles in enumerate(cycle_tiles):
        outputs[f"gfx_cycles{n}.bin"] = b"".join(encode_tile(t) for t in tiles)
    for n, tiles in enumerate(pictures):
        outputs[f"gfx_menu_pic{n}.bin"] = b"".join(encode_tile(t) for t in tiles)
    layouts = [(a["geo"], a["name"]) for a in data["arenas"]]
    for n, a in enumerate(data["arenas"]):
        outputs[f"gfx_menu_map{n}.bin"] = b"".join(encode_tile(t) for t in tiles_of(arena_map(a)))
    menu_maps = [layouts.index((s["arena"]["geo"], s["arena"]["name"])) for s in stages]
    outputs["gfx_markers.bin"] = b"".join(encode_tile(t) for t in marker_tiles)
    words = lambda values: b"".join(bytes((v & 0xFF, v >> 8)) for v in values)
    for n, s in enumerate(stages):
        a = s["arena"]
        cells = bytearray()
        for row in a["grid"]:          # rows padded to the game's grid stride
            cells += bytes(CELL_WALL if c else 0 for c in row)
            cells += bytes([CELL_WALL] * (arenas.STRIDE - len(row)))
        outputs[arenas.file_stem(a) + "_cells.bin"] = bytes(cells)
        info = bytes(s["classmap"])
        for slot in range(3):
            info += bytes(m[slot] for m, _ in s["classes"])
        info += words(off for _, off in s["classes"]) + words(s["words"])
        outputs[f"stage_{n}_info.bin"] = info
    sizes = {}
    for label, ts in [("title", title_set), ("ending", ending_set)] + [(n, sets[n]) for n in set_names]:
        a, b = ts.bins()
        stem = f"gfx_{label}_tiles" if label in ("title", "ending") else "set_" + label
        outputs[stem + "_a.bin"] = a
        if b:
            outputs[stem + "_b.bin"] = b
        sizes[label] = (len(ts.tiles), bool(b))
    for name, blob in outputs.items():
        with open(os.path.join(ASSETS, name), "wb") as f:
            f.write(blob)
        print(f"wrote assets/{name}  {len(blob)} bytes")

    write_header(sizes, stages, set_names, menu_maps)
    preview(sheet, common, title_img, title_rgb, [sets[n] for n in set_names])
    print(f"title tiles {sizes['title'][0]}, ending tiles {sizes['ending'][0]}")


def c_rows(values, per_row, fmt="{}"):
    return ["    " + ", ".join(fmt.format(v) for v in values[i:i + per_row]) + ","
            for i in range(0, len(values), per_row)]


def write_header(sizes, stages, set_names, menu_maps):
    ax, ay = SPRITE_ANCHOR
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
    L.append("// Arena tile sets (ArenaDef.set): load both parts (part b may be empty).")
    L.append(f"#define GFX_ENDING_HAS_B        {int(sizes['ending'][1])}")
    L.append("typedef struct {")
    L.append("    const unsigned char *a, *b;")
    L.append("    unsigned int a_size, b_size;")
    L.append("    unsigned char a_bank, b_bank;")
    L.append("} ArenaTileSet;")
    L.append(f"static const ArenaTileSet ArenaTileSets[{len(set_names)}] = {{")
    for n in set_names:
        a, b = f"set_{n}_a_bin", f"set_{n}_b_bin"
        if sizes[n][1]:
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
    L.append("// ---- Colour of a rival (palette bytes), by cycle type: dark, middle, light,")
    L.append("// highlight. One rival: the bike is sprite entries GFX_RIVAL_INDEX..+3, the")
    L.append("// trail (first three) background entries GFX_TRAIL2_INDEX..+2. Several: the")
    L.append("// bike of slot s has middle and light at RivalInks[s - 1], its trail is middle")
    L.append("// at background entry GFX_TRAIL2_INDEX + s - 1.")
    L.append("#define GFX_RIVAL_INDEX         6")
    L.append("#define GFX_TRAIL2_INDEX        9")
    L.append(f"static const unsigned char RivalInks[3][2] = {{ {', '.join(f'{{ {a}, {b} }}' for a, b in RIVAL_INKS)} }};")
    L.append(f"static const unsigned char TypeColours[{len(TYPE_COLOURS)}][4] = {{")
    for tones in TYPE_COLOURS:
        L.append("    { " + ", ".join(f"0x{sms_colour_byte(c):02X}" for c in tones) + " },")
    L.append("};")
    L.append("")
    L.append("// ---- Common background tiles (absolute VRAM indices)")
    L.append(f"#define TILE_FONT               {BG_BASE}")
    L.append(f'#define GFX_FONT_CHARS          "{FONT_CHARS}"')
    L.append("// The menu loads gfx_menu_fonts_bin too: the same characters on a bar, for the")
    L.append("// chosen row, and then in cyan, for the labels.")
    L.append(f"#define GFX_FONT_TILES          {FONT_TILES}")
    L.append(f"#define TILE_BLANK              {BG_BASE + FONT_CHARS.index(' ')}")
    L.append(f"#define TILE_DIGIT_0            {BG_BASE + FONT_CHARS.index('0')}")
    L.append(f"#define TILE_LETTER_A           {BG_BASE + FONT_CHARS.index('A')}")
    L.append(f"#define TILE_HUD_CORNER         {BG_BASE + FONT_TILES}      // top-left; flip for the others")
    L.append(f"#define TILE_HUD_EDGE_H         {BG_BASE + FONT_TILES + 1}      // top; TILE_FLIPPED_Y for bottom")
    L.append(f"#define TILE_HUD_EDGE_V         {BG_BASE + FONT_TILES + 2}      // left; TILE_FLIPPED_X for right")
    L.append("")
    L.append("// ---- Sprites: 16x16 frames, two 8x16 sprites each (4 tiles per frame)")
    L.append("// gfx_cycles<n>_bin hold every cycle type: type * GFX_CYCLE_SET_BYTES +")
    L.append("// (anim * 4 + heading) * 128 bytes. n: 0 player 1, 1 the other rider when there")
    L.append("// is only one, 2..4 rival slot 1..3 of several, 5 player 1 against three.")
    L.append(f"#define GFX_CYCLE_ARTS          {len(CYCLE_ART)}")
    row = lambda suffix: ", ".join(f"gfx_cycles{n}_bin{suffix}" for n in range(len(CYCLE_ART)))
    L.append(f"static const unsigned char * const CycleArt[{len(CYCLE_ART)}] = {{ {row('')} }};")
    L.append(f"static const unsigned char CycleArtBank[{len(CYCLE_ART)}] = {{ {row('_bank')} }};")
    L.append("// VRAM holds one frame per cycle, at tile slot * 4.")
    L.append("// gfx_sprite_tiles_bin (crash, marker, meters) goes to GFX_CRASH_TILE.")
    L.append(f"#define GFX_CYCLE_TYPES         {CYCLE_TYPES}")
    L.append(f"#define GFX_CYCLE_SET_BYTES     {8 * 4 * 32}")
    L.append(f"#define GFX_CRASH_TILE          {CRASH_TILE}      // 4 frames")
    L.append("// Markers for rivals that are off the screen: one 8x16 sprite per rival slot,")
    L.append("// the diamond is 7x7 pixels at its top left. gfx_markers_bin has three for a")
    L.append("// lone rival's colours, then three for several.")
    L.append("#define GFX_MARKER_BYTES        192")
    L.append(f"#define GFX_MARKER_TILE         {MARKER_TILE}")
    L.append(f"// Boost meter piece: 8x16 sprite, tile + bars * 2 (bars 0..{METER_STEPS - 1}).")
    L.append(f"#define GFX_METER_TILE          {METER_TILE}")
    L.append(f"#define GFX_METER2_TILE         {METER_TILE + METER_STEPS * 2}      // player 2's")
    L.append(f"// Cycle types: {', '.join(f'{i}={n}' for i, n in enumerate(CYCLE_TYPE_NAMES))}")
    L.append(f"// Headings: {', '.join(f'{i}={h}' for i, h in enumerate(HEADINGS))}")
    L.append("// A frame is two 8x16 sprites: tile n at (x - AX, y - AY) and tile")
    L.append("// n + 2 at (x - AX + 8, y - AY), where (x, y) is the cell centre.")
    L.append(f"#define GFX_SPRITE_AX           {ax}")
    L.append(f"#define GFX_SPRITE_AY           {ay}")
    L.append("")
    L.append(f"#define GFX_TITLE_PROMPT_ROW    {TITLE_PROMPT_ROW}      // PRESS BUTTON 1")
    L.append("#define GFX_EYES_INDEX          14      // title palette: only the giant cat's eyes use it")
    L.append(f"#define GFX_EYES_OPEN           0x{sms_colour_byte(PALETTE_TITLE[14]):02X}")
    L.append(f"#define GFX_EYES_SHUT           0x{sms_colour_byte(PALETTE_TITLE[3]):02X}")
    L.append("// ---- Menu: all background tiles, drawn in blue. Entries 6..8 are the hue, 2 is")
    L.append("// white; with the sprite palette set to a copy of the background's but for the")
    L.append("// hue, the same picture shows a rival's colour.")
    L.append("// Pictures (gfx_menu_pic<n>_bin): one a type. Maps: one per entry of Arenas[].")
    L.append(f"#define GFX_PIC_W               {MENU_PIC_W}")
    L.append(f"#define GFX_PIC_H               {MENU_PIC_H}")
    L.append("#define GFX_MAP_W               8")
    L.append("#define GFX_MAP_H               4")
    row = lambda stem, suffix, ids: ", ".join(f"gfx_menu_{stem}{n}_bin{suffix}" for n in ids)
    L.append(f"static const unsigned char * const MenuPic[{MENU_PICTURES}] = {{ {row('pic', '', range(MENU_PICTURES))} }};")
    L.append(f"static const unsigned char MenuPicBank[{MENU_PICTURES}] = {{ {row('pic', '_bank', range(MENU_PICTURES))} }};")
    L.append(f"static const unsigned char * const MenuMap[{len(menu_maps)}] = {{ {row('map', '', menu_maps)} }};")
    L.append(f"static const unsigned char MenuMapBank[{len(menu_maps)}] = {{ {row('map', '_bank', menu_maps)} }};")
    L.append("// gfx_menu_bits_bin: a pip that is lit, one that is not, then a sample of each")
    L.append("// kind of trail, GFX_SAMPLE_W tiles long, and an arrow up and to the right.")
    L.append(f"#define GFX_SAMPLE_W            {MENU_SAMPLE_W}")
    L.append("")
    L.append("// ---- Arenas (see tools/arenas.py)")
    L.append("// An arena is a world of w x h tiles. Small arenas (the first")
    L.append("// ARENA_SMALL_COUNT, used by 2P versus) are exactly one screen; big ones scroll.")
    L.append("// Cell (cx, cy) is a 16x8 diamond at world pixel (8u - 8, 4v) with")
    L.append("// u = cx - cy + u0, v = cx + cy + v0. Its centre is (8u, 4v + 4).")
    L.append("// World tile (tx, ty) shows parts of up to three cells:")
    L.append("//   tx even: A = (u=tx,   v=2ty), B = (u=tx+1, v=2ty-1), C = (u=tx+1, v=2ty+1)")
    L.append("//   tx odd:  A = (u=tx+1, v=2ty), B = (u=tx,   v=2ty-1), C = (u=tx,   v=2ty+1)")
    L.append("// Its picture is tiles[offset + a * ma + b * mb + c * mc], where")
    L.append("// class = map[ty * w + tx] gives offset and the multipliers, and a, b, c are the")
    L.append("// states of the cells: 0 floor, 1 player 1's trail, 1 + s that of rival s.")
    L.append("// A multiplier of 0 means that cell does not show in the tile.")
    L.append("// The game keeps that index for every world tile in RAM, and when a cell")
    L.append("// changes state it adds (new - old) * multiplier to the 2 or 4 tiles that")
    L.append("// show the cell.")
    L.append(f"#define ARENA_COUNT             {len(stages)}")
    L.append(f"#define ARENA_SMALL_COUNT       {arenas.SMALL_COUNT}")
    L.append(f"#define ARENA_STRIDE            {arenas.STRIDE}")
    L.append(f"#define ARENA_MAX_N             {max(g.n for g in arenas.SIZES)}")
    L.append(f"#define ARENA_MAX_H             {max(g.h for g in arenas.SIZES)}")
    L.append(f"#define ARENA_MAX_TILES         {max(g.w * g.h for g in arenas.SIZES)}")
    L.append(f"#define ARENA_ROW_TOP           {arenas.SMALL.row_top}       // small arenas: first row below the HUD")
    L.append(f"#define ARENA_ROWS              {arenas.SMALL.rows}")
    L.append("#define CELL_FLOOR              0")
    L.append(f"#define CELL_WALL               {CELL_WALL}     // walls, blocks and pits")
    L.append("// info (banked): map (w * h class numbers), then ma, mb and mc (one byte per")
    L.append("// class each), offset (one word per class), tiles (one word per picture).")
    L.append("// cells (banked): n rows of ARENA_STRIDE bytes, CELL_FLOOR or CELL_WALL.")
    L.append("// rivals: how many trail colours the tiles have; an arena that appears with")
    L.append("// different numbers of rivals has an entry for each.")
    L.append("// size: index into ArenaStarts. scroll: the world is larger than the screen.")
    L.append("typedef struct {")
    L.append("    const char *name;")
    L.append("    unsigned char n, u0, v0, w, h, size, scroll, rivals, set, classes;")
    L.append("    const unsigned char *info, *cells;")
    L.append("    unsigned char info_bank, cells_bank;")
    L.append("} ArenaDef;")
    L.append(f"static const ArenaDef Arenas[{len(stages)}] = {{")
    for i, s in enumerate(stages):
        a = s["arena"]
        g, stem = a["geo"], arenas.file_stem(a)
        L.append(f'    {{ "{a["name"]}", {g.n}, {g.u0}, {g.v0}, {g.w}, {g.h}, '
                 f'{arenas.SIZES.index(g)}, {int(g.w > 32 or g.h > 24)}, {s["rivals"]}, '
                 f'{set_names.index(s["set"])}, {len(s["classes"])}, '
                 f'stage_{i}_info_bin, {stem}_cells_bin, stage_{i}_info_bin_bank, {stem}_cells_bin_bank }},')
    L.append("};")
    L.append("// Start cell and heading (cx, cy, heading) for cycle slots 0..3, per arena size")
    L.append("#define ARENA_MAX_CYCLES        4")
    L.append(f"static const unsigned char ArenaStarts[{len(arenas.SIZES)}][4][3] = {{")
    for g in arenas.SIZES:
        assert len(g.starts) == 4
        L.append("    { " + ", ".join(f"{{ {s[0]}, {s[1]}, {s[2]} }}" for s in g.starts) + " },")
    L.append("};")
    for i, s in enumerate(stages):
        a = s["arena"]
        label = "ARENA_" if a["geo"] is arenas.SMALL else "ARENA_BIG_"
        label += a["name"] + (f"_{s['rivals']}" if s["rivals"] > 1 else "")
        L.append(f"#define {label:<22}  {i}")
    L.append("")
    L.append("#endif")
    with open(os.path.join(ROOT, "gfx_ids.h"), "w") as f:
        f.write("\n".join(L) + "\n")
    print("wrote gfx_ids.h")


def preview(sheet, common, title_img, title_rgb, game_sets):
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
    title_rows = range(y, y + 192)
    scale = 2
    # Sprites use red at index 15, the background slate; show each correctly.
    split = pad + len(sheet)
    rgb = []
    for yy, row in enumerate(canvas):
        pal = PALETTE_SPR_RGB if yy < split else title_rgb if yy in title_rows else PALETTE_BG_RGB
        line = [pal[c] for c in row for _ in range(scale)]
        rgb += [line] * scale
    write_rgb_png(os.path.join(GEN, "contact_sheet.png"), rgb)
    print("wrote resources/gen/contact_sheet.png")
    arenas.main()


if __name__ == "__main__":
    main()

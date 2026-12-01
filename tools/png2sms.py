#!/usr/bin/env python3
"""Convert the art into Master System binaries for assets2banks.

Reads   resources/manual/<name>.png if present, else resources/gen/<name>.png
        (sprites, font, hud, title) and the arena scenery from arenas.py
Writes  assets/gfx_sprite_tiles.bin   8 cycle sets (1024 bytes each) + crash
        assets/gfx_title_sprites.bin  side-view riders for the title and menu
        assets/gfx_common_tiles.bin   font + hud, always loaded at tile 256
        assets/gfx_title_tiles_a.bin  title screen tiles   (+ _b if it overflows)
        assets/gfx_title_map.bin      32x24 tilemap, 16-bit LE
        assets/gfx_game_tiles_a.bin   arena tiles          (+ _b if it overflows)
        assets/gfx_bg_pal.bin, assets/gfx_spr_pal.bin
        gfx_ids.h                     tile ids, metasprites, arena tables
        resources/gen/contact_sheet.png

VRAM layout (sprites use tiles 0..255, SMS_useFirstHalfTilesforSprites(1)):
    0   .. 79    sprites: player-1 cycle, player-2 cycle, crash
    80  .. 255   overflow part (_b) of the current screen's tile set
    256 .. 306   font + hud
    307 .. 447   first part (_a) of the current screen's tile set
Title and game tile sets share the same slots; load the one you show.
"""
import os
import sys

import arenas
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
SPRITE_SLOTS = SPRITE_FRAMES * 4          # sprite tiles kept in VRAM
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
        if old.startswith("gfx_") and old.endswith(".bin"):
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

    # ---- title / menu riders: four 16x16 frames, then four 8x16 beam pieces
    rsheet = load("title_sprites", 4 * SPRITE_FRAME + 4 * 8, SPRITE_FRAME, PALETTE_SPR_RGB)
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
    game_set = TileSet("arena tile set", common_lookup)
    class_tiles = [game_set.entry(t) for t in data["tiles"]]

    outputs = {
        "gfx_sprite_tiles.bin": b"".join(encode_tile(t) for t in sprite_tiles),
        "gfx_title_sprites.bin": b"".join(encode_tile(t) for t in rider_tiles),
        "gfx_common_tiles.bin": b"".join(encode_tile(t) for t in common),
        "gfx_title_map.bin": bytes(title_map),
        "gfx_bg_pal.bin": bytes(sms_colour_byte(c) for c in PALETTE_BG),
        "gfx_spr_pal.bin": bytes(sms_colour_byte(c) for c in PALETTE_SPR),
    }
    sizes = {}
    for label, ts in (("title", title_set), ("game", game_set)):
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
    preview(sheet, common, title_img, data, game_set)
    print(f"title tiles {sizes['title'][0]}, arena tiles {sizes['game'][0]} "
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
    L.append("// 0..79 sprites, 80..255 screen set part B, 256.. font + hud, then screen set part A")
    L.append(f"#define GFX_SPRITE_TILE_COUNT   {SPRITE_SLOTS}")
    L.append(f"#define GFX_BG_TILE_BASE        {BG_BASE}")
    L.append(f"#define GFX_SET_A_TILE          {SET_A_BASE}     // load gfx_<screen>_tiles_a here")
    L.append(f"#define GFX_SET_B_TILE          {SET_B_BASE}      // load gfx_<screen>_tiles_b here")
    L.append(f"#define GFX_TITLE_HAS_B         {int(sizes['title'][1])}")
    L.append(f"#define GFX_GAME_HAS_B          {int(sizes['game'][1])}")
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
    L.append(f"// Cycle types: {', '.join(f'{i}={n}' for i, n in enumerate(CYCLE_TYPE_NAMES))}")
    L.append(f"// Headings: {', '.join(f'{i}={h}' for i, h in enumerate(HEADINGS))}")
    L.append(f"#define SPRFRAME_PLAYER         {FRAME_PLAYER}       // + anim (0..1) * 4 + heading")
    L.append(f"#define SPRFRAME_RIVAL          {FRAME_RIVAL}")
    L.append(f"#define SPRFRAME_CRASH          {FRAME_CRASH}      // + step (0..3)")
    L.append("// Pass the screen position of the cell centre to")
    L.append("// SMS_addMetaSprite(x, y, GfxMetaSprites[frame]).")
    L.append(f"static const signed char GfxMetaSprites[{SPRITE_FRAMES}][7] = {{")
    for i in range(SPRITE_FRAMES):
        t = i * 4
        L.append(f"    {{ {-ax}, {-ay}, {t}, {8 - ax}, {-ay}, {t + 2}, (signed char)METASPRITE_END }},")
    L.append("};")
    L.append("")
    L.append("// ---- Title / menu riders: load gfx_title_sprites_bin at sprite tile 0.")
    L.append("// A rider is two 8x16 sprites (tile, tile + 2); a beam piece is one.")
    L.append("#define RIDER_BLUE_TILE         0       // rides right; + 4 for the second frame")
    L.append("#define RIDER_ORANGE_TILE       8       // rides left;  + 4 for the second frame")
    L.append("#define BEAM_BLUE_TILE          16      // solid; + 2 for the fading end piece")
    L.append("#define BEAM_ORANGE_TILE        20")
    L.append("")
    L.append("// ---- Arenas (see tools/arenas.py)")
    L.append("// Cell (cx, cy) is a 16x8 diamond at pixel (8u - 8, 4v) with")
    L.append("// u = cx - cy + ARENA_U0, v = cx + cy + ARENA_V0. Its centre is (8u, 4v + 4).")
    L.append("// Screen tile (tx, ty) shows parts of three cells A, B, C:")
    L.append("//   tx even: A = (u=tx,   v=2ty), B = (u=tx+1, v=2ty-1), C = (u=tx+1, v=2ty+1)")
    L.append("//   tx odd:  A = (u=tx+1, v=2ty), B = (u=tx,   v=2ty-1), C = (u=tx,   v=2ty+1)")
    L.append("// To draw it: class = ArenaClassMap[arena][(ty - ARENA_ROW_TOP) * 32 + tx],")
    L.append("//   info = ArenaClassInfo[class],")
    L.append("//   word = ArenaClassTiles[info.offset + a * info.ma + b * info.mb + c * info.mc]")
    L.append("// where a, b, c are the states (0..2) of the cells; a multiplier of 0 means")
    L.append("// that cell does not show in the tile (skip the lookup).")
    L.append(f"#define ARENA_COUNT             {n_arena}")
    L.append(f"#define ARENA_N                 {arenas.N}")
    L.append(f"#define ARENA_U0                {arenas.U0}")
    L.append(f"#define ARENA_V0                {arenas.V0}")
    L.append(f"#define ARENA_ROW_TOP           {arenas.ROW_TOP}")
    L.append(f"#define ARENA_ROWS              {arenas.ROWS}")
    L.append(f"#define CELL_FLOOR              {arenas.FLOOR}")
    L.append(f"#define CELL_TRAIL_P1           {arenas.TRAIL1}")
    L.append(f"#define CELL_TRAIL_P2           {arenas.TRAIL2}")
    L.append(f"#define CELL_WALL               {arenas.WALL}")
    L.append("typedef struct { unsigned int offset; unsigned char ma, mb, mc; } ArenaClass;")
    L.append(f"static const ArenaClass ArenaClassInfo[{len(data['classes'])}] = {{")
    for _, (ma, mb, mc), off in data["classes"]:
        L.append(f"    {{ {off}, {ma}, {mb}, {mc} }},")
    L.append("};")
    L.append(f"static const unsigned int ArenaClassTiles[{len(class_tiles)}] = {{")
    L += c_rows(class_tiles, 12, "0x{:04X}")
    L.append("};")
    ctype = "unsigned char" if len(data["classes"]) <= 256 else "unsigned int"
    L.append(f"static const {ctype} ArenaClassMap[{n_arena}][{arenas.ROWS * 32}] = {{")
    for a in data["arenas"]:
        L.append(f"  {{ // {a['name']}")
        L += c_rows(a["classmap"], 32)
        L.append("  },")
    L.append("};")
    L.append(f"// Blocked cells ({arenas.WALL}: walls, blocks, pits) and floor ({arenas.FLOOR}), row = cy, column = cx")
    L.append(f"static const unsigned char ArenaCells[{n_arena}][{arenas.N * arenas.N}] = {{")
    for a in data["arenas"]:
        L.append(f"  {{ // {a['name']}")
        for row in a["grid"]:
            L.append("    " + ", ".join(str(min(c, arenas.WALL)) for c in row) + ",")
        L.append("  },")
    L.append("};")
    L.append("// Start cell and heading (cx, cy, heading) for cycle slots 0..3")
    L.append(f"#define ARENA_MAX_CYCLES        {len(arenas.STARTS)}")
    L.append(f"static const unsigned char ArenaStarts[{len(arenas.STARTS)}][3] = {{")
    for s in arenas.STARTS:
        L.append(f"    {{ {s[0]}, {s[1]}, {s[2]} }},")
    L.append("};")
    for i, a in enumerate(data["arenas"]):
        L.append(f"#define ARENA_{a['name']:<10}        {i}")
    L.append(f"static const char * const ArenaNames[{n_arena}] = {{")
    L.append("    " + ", ".join(f'"{a["name"]}"' for a in data["arenas"]))
    L.append("};")
    L.append("")
    L.append("#endif")
    with open(os.path.join(ROOT, "gfx_ids.h"), "w") as f:
        f.write("\n".join(L) + "\n")
    print("wrote gfx_ids.h")


def preview(sheet, common, title_img, data, game_set):
    """Contact sheet: sprites, common tiles, arena tile set, title, arenas."""
    pad = 8
    game_rows = (len(game_set.tiles) + 31) // 32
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
    for i, tile in enumerate(game_set.tiles):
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

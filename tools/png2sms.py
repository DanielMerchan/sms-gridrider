#!/usr/bin/env python3
"""Convert the art PNGs into Master System binaries for assets2banks.

Reads   resources/manual/<name>.png if present, else resources/gen/<name>.png
Writes  assets/gfx_sprite_tiles.bin raw 4bpp planar, 8x16 sprite order
        assets/gfx_bg_tiles.bin     raw 4bpp planar: font, floor, hud, title
        assets/gfx_title_map.bin    32x24 tilemap, 16-bit LE, +256 offset baked in
        assets/gfx_main_pal.bin     16 bytes, used for BG and sprite palette
        gfx_ids.h                 tile indices and metasprites
        resources/gen/contact_sheet.png   3x preview of everything
"""
import os
import sys

from sms import (FLOOR_STATES, FLOOR_TILES, floor_combo_valid, FONT_CHARS, FONT_TILES, FRAME_CRASH,
                 FRAME_PLAYER, FRAME_RIVAL, GAME_TITLE, HEADINGS, HUD_TILES,
                 PALETTE, PALETTE_RGB, SHEET_COLS, SPRITE_ANCHOR, SPRITE_FRAME,
                 SPRITE_FRAMES, blank, blit, crop, read_png_indexed,
                 sms_colour_byte, write_rgb_png)

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GEN = os.path.join(ROOT, "resources", "gen")
MANUAL = os.path.join(ROOT, "resources", "manual")
ASSETS = os.path.join(ROOT, "assets")

BG_BASE = 256          # first background tile in VRAM
MAX_SPRITE_TILES = 256
MAX_BG_TILES = 192     # 448 usable tiles minus the sprite half
FLIP_X, FLIP_Y = 0x0200, 0x0400


def load(name, w=None, h=None):
    manual = os.path.join(MANUAL, name + ".png")
    path = manual if os.path.exists(manual) else os.path.join(GEN, name + ".png")
    img, exact = read_png_indexed(path)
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


def decode_tile(data):
    tile = blank(8, 8)
    for y in range(8):
        for plane in range(4):
            byte = data[y * 4 + plane]
            for x in range(8):
                tile[y][x] |= ((byte >> (7 - x)) & 1) << plane
    return tile


def tiles_of(img):
    """Row-major 8x8 tiles of an image."""
    return [crop(img, x, y, 8, 8)
            for y in range(0, len(img), 8) for x in range(0, len(img[0]), 8)]


def flips(tile):
    fx = [row[::-1] for row in tile]
    return ((tile, 0), (fx, FLIP_X), (tile[::-1], FLIP_Y), (fx[::-1], FLIP_X | FLIP_Y))


def key(tile):
    return bytes(c for row in tile for c in row)


def main():
    os.makedirs(ASSETS, exist_ok=True)

    # ---- sprites: each 16x16 frame -> 4 tiles in 8x16 order (TL, BL, TR, BR)
    sheet = load("sprites", SHEET_COLS * SPRITE_FRAME)
    sprite_tiles = []
    for i in range(SPRITE_FRAMES):
        fx, fy = (i % SHEET_COLS) * SPRITE_FRAME, (i // SHEET_COLS) * SPRITE_FRAME
        for dx, dy in ((0, 0), (0, 8), (8, 0), (8, 8)):
            sprite_tiles.append(crop(sheet, fx + dx, fy + dy, 8, 8))
    if len(sprite_tiles) > MAX_SPRITE_TILES:
        sys.exit(f"error: {len(sprite_tiles)} sprite tiles, max {MAX_SPRITE_TILES}")

    # ---- background: fixed-order sections, then deduplicated title tiles
    font = tiles_of(load("font", 128, FONT_TILES // 16 * 8))
    floor_all = tiles_of(load("floor", 128, FLOOR_TILES // 16 * 8))
    # Only the cell combinations that can appear are stored; floor_lut maps
    # A*25 + B*5 + C to the stored tile (0 = all void, also used for unused).
    floor, floor_lut = [], []
    for i in range(FLOOR_STATES ** 3):
        if floor_combo_valid(i // 25, i // 5 % 5, i % 5):
            floor_lut.append(len(floor))
            floor.append(floor_all[i])
        else:
            floor_lut.append(0)
    hud = tiles_of(load("hud", HUD_TILES * 8, 8))
    bg_tiles = font + floor + hud
    tile_font, tile_floor, tile_hud = 0, len(font), len(font) + len(floor)
    tile_title = len(bg_tiles)

    lookup = {}
    for idx, tile in enumerate(bg_tiles):
        for variant, flag in flips(tile):
            lookup.setdefault(key(variant), (idx, flag))
    # lookup maps "what is on screen" -> (stored tile, flag that produces it).
    title = load("title", 256, 192)
    title_map = bytearray()
    for tile in tiles_of(title):
        k = key(tile)
        if k not in lookup:
            idx = len(bg_tiles)
            bg_tiles.append(tile)
            for variant, flag in flips(tile):
                lookup.setdefault(key(variant), (idx, flag))
        idx, flag = lookup[k]
        entry = (BG_BASE + idx) | flag
        title_map += bytes((entry & 0xFF, entry >> 8))
    if len(bg_tiles) > MAX_BG_TILES:
        sys.exit(f"error: {len(bg_tiles)} background tiles, max {MAX_BG_TILES} "
                 f"(title uses {len(bg_tiles) - tile_title}); simplify title.png")

    outputs = {
        "gfx_sprite_tiles.bin": b"".join(encode_tile(t) for t in sprite_tiles),
        "gfx_bg_tiles.bin": b"".join(encode_tile(t) for t in bg_tiles),
        "gfx_title_map.bin": bytes(title_map),
        "gfx_main_pal.bin": bytes(sms_colour_byte(c) for c in PALETTE),
    }
    for name, data in outputs.items():
        with open(os.path.join(ASSETS, name), "wb") as f:
            f.write(data)
        print(f"wrote assets/{name}  {len(data)} bytes")

    write_header(len(sprite_tiles), len(bg_tiles), tile_font, tile_floor, tile_hud, tile_title, floor_lut)
    roundtrip_and_preview(outputs, sheet, title)
    print(f"sprite tiles {len(sprite_tiles)}/{MAX_SPRITE_TILES}, "
          f"background tiles {len(bg_tiles)}/{MAX_BG_TILES} "
          f"(title {len(bg_tiles) - tile_title})")


def write_header(n_sprite, n_bg, tile_font, tile_floor, tile_hud, tile_title, floor_lut):
    ax, ay = SPRITE_ANCHOR
    L = []
    L.append("// Generated by tools/png2sms.py - do not edit by hand.")
    L.append("#ifndef GFX_IDS_H")
    L.append("#define GFX_IDS_H")
    L.append("")
    L.append("// ---- VRAM layout (SPRITEMODE_TALL, SMS_useFirstHalfTilesforSprites(1))")
    L.append(f"#define GFX_SPRITE_TILE_COUNT   {n_sprite}")
    L.append(f"#define GFX_BG_TILE_BASE        {BG_BASE}")
    L.append(f"#define GFX_BG_TILE_COUNT       {n_bg}")
    L.append("")
    L.append("// ---- Background tiles (absolute VRAM indices)")
    L.append(f"#define TILE_FONT               {BG_BASE + tile_font}")
    L.append(f'// Font order: "{FONT_CHARS}"')
    L.append(f"#define TILE_BLANK              {BG_BASE + tile_font + FONT_CHARS.index(' ')}")
    L.append(f"#define TILE_DIGIT_0            {BG_BASE + tile_font + FONT_CHARS.index('0')}")
    L.append(f"#define TILE_LETTER_A           {BG_BASE + tile_font + FONT_CHARS.index('A')}")
    L.append(f"#define TILE_FLOOR              {BG_BASE + tile_floor}")
    L.append(f"#define TILE_HUD_CORNER         {BG_BASE + tile_hud}      // top-left; flip for the others")
    L.append(f"#define TILE_HUD_EDGE_H         {BG_BASE + tile_hud + 1}      // top; TILE_FLIPPED_Y for bottom")
    L.append(f"#define TILE_HUD_EDGE_V         {BG_BASE + tile_hud + 2}      // left; TILE_FLIPPED_X for right")
    L.append(f"#define TILE_TITLE              {BG_BASE + tile_title}")
    L.append("")
    L.append("// ---- Arena floor")
    L.append("// Cell states:")
    L.append("#define CELL_VOID               0")
    L.append("#define CELL_FLOOR              1")
    L.append("#define CELL_PLAYER_TRAIL       2")
    L.append("#define CELL_RIVAL_TRAIL        3")
    L.append("#define CELL_WALL               4       // ring every arena with these")
    L.append("// A cell (cx, cy) is a 16x8 diamond. With u = cx - cy and v = cx + cy its")
    L.append("// bounding box starts at pixel (8u - 8, 4v), which matches")
    L.append("// iso_tile_to_screen() shifted 8 pixels left. Every 8x8 screen tile shows")
    L.append("// parts of three cells, A, B and C:")
    L.append("//   screen column tx even: A = (u=tx,   v=2ty), B = (u=tx+1, v=2ty-1), C = (u=tx+1, v=2ty+1)")
    L.append("//   screen column tx odd:  A = (u=tx+1, v=2ty), B = (u=tx,   v=2ty-1), C = (u=tx,   v=2ty+1)")
    L.append("//                          and the tile is drawn with TILE_FLIPPED_X")
    L.append("// where cx = (u + v) / 2 and cy = (v - u) / 2.")
    L.append("// Void must never touch floor or trail (also diagonally): those tiles are")
    L.append("// not stored, so keep a wall ring around the playable cells.")
    L.append("#define FLOOR_TILE(a, b, c)     (TILE_FLOOR + GfxFloorTile[(a) * 25 + (b) * 5 + (c)])")
    L.append(f"static const unsigned char GfxFloorTile[{len(floor_lut)}] = {{")
    for i in range(0, len(floor_lut), 25):
        L.append("    " + ", ".join(str(v) for v in floor_lut[i:i + 25]) + ",")
    L.append("};")
    L.append("")
    L.append("// ---- Sprites: 16x16 frames, two 8x16 sprites each (4 tiles per frame)")
    L.append(f"// Headings follow DIRECTION_*: {', '.join(f'{i}={h}' for i, h in enumerate(HEADINGS))}")
    L.append(f"#define SPRFRAME_PLAYER         {FRAME_PLAYER}       // + anim (0..1) * 4 + heading")
    L.append(f"#define SPRFRAME_RIVAL          {FRAME_RIVAL}")
    L.append(f"#define SPRFRAME_CRASH          {FRAME_CRASH}      // + step (0..3)")
    L.append(f"#define SPRFRAME_COUNT          {SPRITE_FRAMES}")
    L.append("// Pass the screen position of the cell centre (bounding box + 8, + 4) to")
    L.append("// SMS_addMetaSprite(x, y, GfxMetaSprites[frame]).")
    L.append(f"static const signed char GfxMetaSprites[{SPRITE_FRAMES}][7] = {{")
    for i in range(SPRITE_FRAMES):
        t = i * 4
        L.append(f"    {{ {-ax}, {-ay}, {t}, {8 - ax}, {-ay}, {t + 2}, (signed char)METASPRITE_END }},")
    L.append("};")
    L.append("")
    L.append("#endif")
    with open(os.path.join(ROOT, "gfx_ids.h"), "w") as f:
        f.write("\n".join(L) + "\n")
    print("wrote gfx_ids.h")


def roundtrip_and_preview(outputs, sheet, title):
    """Decode the binaries we just wrote, compare with the sources, and build
    the contact sheet from the decoded data (so it shows what the ROM gets)."""
    spr = [decode_tile(outputs["gfx_sprite_tiles.bin"][i:i + 32])
           for i in range(0, len(outputs["gfx_sprite_tiles.bin"]), 32)]
    bg = [decode_tile(outputs["gfx_bg_tiles.bin"][i:i + 32])
          for i in range(0, len(outputs["gfx_bg_tiles.bin"]), 32)]

    sheet2 = blank(len(sheet[0]), len(sheet))
    for i in range(SPRITE_FRAMES):
        fx, fy = (i % SHEET_COLS) * SPRITE_FRAME, (i // SHEET_COLS) * SPRITE_FRAME
        for n, (dx, dy) in enumerate(((0, 0), (0, 8), (8, 0), (8, 8))):
            blit(sheet2, spr[i * 4 + n], fx + dx, fy + dy)
    used = [row[:len(sheet2[0])] for row in sheet[:len(sheet2)]]
    # rows of the sheet beyond SPRITE_FRAMES are ignored by design
    rows_used = ((SPRITE_FRAMES + SHEET_COLS - 1) // SHEET_COLS) * SPRITE_FRAME
    if [r for r in used[:rows_used]] != sheet2[:rows_used] and SPRITE_FRAMES % SHEET_COLS == 0:
        sys.exit("error: sprite round-trip mismatch")

    title2 = blank(256, 192)
    m = outputs["gfx_title_map.bin"]
    for n in range(32 * 24):
        entry = m[2 * n] | (m[2 * n + 1] << 8)
        tile = bg[(entry & 0x1FF) - BG_BASE]
        if entry & FLIP_X:
            tile = [row[::-1] for row in tile]
        if entry & FLIP_Y:
            tile = tile[::-1]
        blit(title2, tile, (n % 32) * 8, (n // 32) * 8)
    if title2 != title:
        sys.exit("error: title round-trip mismatch")
    print("round-trip check passed")

    # ---- contact sheet: sprites over floor colour, all BG tiles, title
    pad = 8
    bg_rows = (len(bg) + 31) // 32
    w = 256 + 2 * pad
    h = pad + len(sheet2) + pad + bg_rows * 8 + pad + 192 + pad
    canvas = blank(w, h, 13)
    y = pad
    blit(canvas, blank(len(sheet2[0]), len(sheet2), 1), pad, y)       # on floor navy
    blit(canvas, sheet2, pad, y, transparent=0)
    blit(canvas, blank(len(sheet2[0]), len(sheet2), 0), pad + 128, y)  # on black
    blit(canvas, sheet2, pad + 128, y, transparent=0)
    y += len(sheet2) + pad
    for i, tile in enumerate(bg):
        blit(canvas, tile, pad + (i % 32) * 8, y + (i // 32) * 8)
    y += bg_rows * 8 + pad
    blit(canvas, title2, pad, y)
    scale = 3
    rgb = [[PALETTE_RGB[c] for c in row for _ in range(scale)]
           for row in canvas for _ in range(scale)]
    write_rgb_png(os.path.join(GEN, "contact_sheet.png"), rgb)
    print("wrote resources/gen/contact_sheet.png")


if __name__ == "__main__":
    main()

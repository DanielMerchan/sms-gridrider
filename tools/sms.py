"""Shared definitions for the art pipeline: palette, layout constants, PNG I/O.

Pure standard library (no Pillow needed).
"""
import struct
import zlib

# --------------------------------------------------------------------------
# Palettes: 16 colours each, channels 0..3 (SMS has 2 bits per channel).
# Background and sprites have separate palettes.
# --------------------------------------------------------------------------
PALETTE = [      # background: font, hud, title, arenas
    (0, 0, 0),  # 0  black
    (0, 0, 1),  # 1  floor navy
    (0, 1, 2),  # 2  grid line            (pulses at run time)
    (0, 2, 2),  # 3  cyan dim
    (0, 3, 3),  # 4  cyan bright
    (3, 3, 3),  # 5  white
    (0, 0, 2),  # 6  player-1 trail dark
    (0, 1, 3),  # 7  player-1 trail mid
    (1, 2, 3),  # 8  player-1 trail light
    (2, 1, 0),  # 9  player-2 / CPU trail dark
    (3, 2, 0),  # 10 player-2 / CPU trail mid
    (3, 3, 1),  # 11 player-2 / CPU trail light
    (3, 0, 2),  # 12 neon accent          (cycles at run time)
    (1, 1, 1),  # 13 grey dark
    (2, 2, 2),  # 14 grey light
    (1, 1, 2),  # 15 slate: shaded wall faces
]
PALETTE_RGB = [(r * 85, g * 85, b * 85) for r, g, b in PALETTE]
PALETTE_BG, PALETTE_BG_RGB = PALETTE, PALETTE_RGB
BG_GRID, BG_NEON, BG_WALL_SHADE = 2, 12, 15
# Run-time colour animation (see game/screen.c): one entry per step.
NEON_CYCLE = [(3, 0, 2), (3, 1, 3), (3, 2, 3), (2, 3, 3), (0, 3, 3), (2, 3, 3), (3, 2, 3), (3, 1, 3)]
GRID_CYCLE = [(0, 1, 2), (0, 1, 2), (0, 1, 3), (0, 2, 3), (0, 1, 3), (0, 1, 2)]

# The title screen's own background palette. White (5) is the font's colour and
# entries 2 and 12 are the ones that move at run time, as in PALETTE.
PALETTE_TITLE = [
    (0, 0, 0),  # 0  black
    (0, 0, 1),  # 1  navy
    (0, 1, 2),  # 2  grid line            (pulses at run time)
    (1, 0, 1),  # 3  dusk purple
    (0, 3, 3),  # 4  cyan
    (3, 3, 3),  # 5  white
    (0, 0, 3),  # 6  blue
    (0, 1, 3),  # 7  blue, lighter
    (1, 2, 3),  # 8  sky blue
    (2, 0, 1),  # 9  crimson
    (3, 1, 0),  # 10 orange
    (3, 2, 0),  # 11 amber
    (3, 0, 2),  # 12 neon                 (cycles at run time)
    (1, 1, 2),  # 13 slate
    (1, 3, 0),  # 14 green
    (2, 1, 2),  # 15 mauve
]

# The last screen of the campaign: the two cats' colours. 5 is the font's white and
# 12 moves at run time.
PALETTE_ENDING = [
    (0, 0, 0),
    (2, 1, 2),
    (2, 2, 2),
    (1, 0, 2),
    (1, 1, 1),
    (3, 3, 3),
    (0, 2, 3),
    (3, 2, 2),
    (2, 0, 1),
    (2, 2, 0),
    (0, 0, 1),
    (2, 0, 3),
    (3, 0, 2),
    (3, 1, 1),
    (2, 3, 0),
    (1, 0, 1),
]

PALETTE_SPR = [  # sprites: index 0 is transparent
    (0, 0, 0),  # 0  transparent
    (0, 0, 0),  # 1  outline black
    (0, 0, 2),  # 2  blue dark
    (0, 1, 3),  # 3  blue
    (1, 2, 3),  # 4  blue light
    (3, 3, 0),  # 5  yellow               (also the menu's chosen row: the font is colour 5)
    (2, 1, 0),  # 6  orange dark          (6..9: the rivals' colour, see TYPE_COLOURS)
    (3, 2, 0),  # 7  orange
    (3, 3, 1),  # 8  orange light
    (3, 3, 2),  # 9  orange highlight
    (1, 1, 1),  # 10 tyre
    (2, 2, 2),  # 11 metal
    (3, 3, 3),  # 12 white
    (0, 3, 3),  # 13 glow                 (flickers at run time)
    (2, 3, 3),  # 14 blue highlight
    (3, 0, 0),  # 15 red
]
PALETTE_SPR_RGB = [(r * 85, g * 85, b * 85) for r, g, b in PALETTE_SPR]
SPR_GLOW = 13

# Colour of a rival, by cycle type: dark, middle, light, highlight. Against one
# rival the bike uses all four (sprite entries 6..9) and its trail the first
# three (background entries 9..11). With two or three rivals each has its own
# colour for bike and trail, from fewer entries: middle and light for the bike
# (RIVAL_INKS), middle for the trail (background entry 9, 10 or 11).
TYPE_COLOURS = [
    ((2, 1, 0), (3, 2, 0), (3, 3, 1), (3, 3, 2)),   # STRIKER  orange
    ((1, 0, 0), (3, 0, 0), (3, 1, 1), (3, 2, 2)),   # SPRINTER red
    ((1, 0, 2), (2, 0, 3), (2, 1, 3), (3, 2, 3)),   # PHANTOM  violet
    ((0, 1, 0), (0, 2, 0), (1, 3, 1), (2, 3, 2)),   # PULSER   green
    ((2, 0, 1), (3, 0, 2), (3, 1, 3), (3, 2, 3)),   # SHIFTER  pink
]
GLOW_CYCLE = [(0, 3, 3), (2, 3, 3), (3, 3, 3), (2, 3, 3)]


def sms_colour_byte(rgb):
    """SMS CRAM byte: --BBGGRR."""
    r, g, b = rgb
    return r | (g << 2) | (b << 4)


# --------------------------------------------------------------------------
# Layout shared by generator and converter
# --------------------------------------------------------------------------
TITLE_PROMPT_ROW = 19     # in resources/manual/title.png: "PRESS BUTTON 1"; blinks at run time

FONT_CHARS = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ.:-!?/'><"
FONT_TILES = 48  # padded

# Sprite sheet: 16x16 frames, 8 per row.
# The first CYCLE_SETS rows are sets: row = group * CYCLE_TYPES + type. Group 0 is
# the machines in player 1's blue, group 1 the same in orange, recoloured by palette
# for everybody else. The 8 frames in a row are anim_frame * 4 + heading. The last
# row holds the crash frames.
# VRAM holds only the frame each cycle is showing.
# (middle, light) sprite entries of rivals 1..3 when there are several. Rival 3
# borrows the blue highlight and the metal: player 1 then does without them.
RIVAL_INKS = [(6, 7), (8, 9), (14, 11)]
SPRITE_FRAME = 16
SHEET_COLS = 8
CYCLE_TYPES = 5
CYCLE_SETS = 2 * CYCLE_TYPES
CYCLE_TYPE_NAMES = ["STRIKER", "SPRINTER", "PHANTOM", "PULSER", "SHIFTER"]
SHEET_ROWS = CYCLE_SETS + 1
HEADINGS = ["SE", "SW", "NW", "NE"]  # +cx, +cy, -cx, -cy
# Where the ground centre of a cycle sits inside its 16x16 frame.
SPRITE_ANCHOR = (8, 10)

HUD_TILES = 3  # corner, horizontal edge, vertical edge (others by flipping)

# Half-width of each row of a 16x8 iso diamond that tessellates on an 8x8 grid.
DIAMOND_HW = [1, 3, 5, 7, 7, 5, 3, 1]


# --------------------------------------------------------------------------
# Minimal PNG I/O
# --------------------------------------------------------------------------
def _chunk(tag, data):
    return (struct.pack(">I", len(data)) + tag + data +
            struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))


def write_indexed_png(path, pixels, palette_rgb=None, transparent0=False):
    """pixels: list of rows of palette indices (0..15). With transparent0,
    index 0 is written as fully transparent (used for the sprite sheet)."""
    h, w = len(pixels), len(pixels[0])
    raw = b"".join(b"\x00" + bytes(row) for row in pixels)
    plte = b"".join(bytes(c) for c in (palette_rgb or PALETTE_RGB))
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(_chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 3, 0, 0, 0)))
        f.write(_chunk(b"PLTE", plte))
        if transparent0:
            f.write(_chunk(b"tRNS", b"\x00"))
        f.write(_chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(_chunk(b"IEND", b""))


def write_rgb_png(path, pixels):
    """pixels: list of rows of (r, g, b)."""
    h, w = len(pixels), len(pixels[0])
    raw = b"".join(b"\x00" + bytes(v for px in row for v in px) for row in pixels)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n")
        f.write(_chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)))
        f.write(_chunk(b"IDAT", zlib.compress(raw, 9)))
        f.write(_chunk(b"IEND", b""))


def _paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    return a if pa <= pb and pa <= pc else (b if pb <= pc else c)


def read_png_rgba(path):
    """Decode a non-interlaced PNG (indexed, grey, RGB or RGBA; 1-8 bit).

    Returns rows of (r, g, b, a).
    """
    with open(path, "rb") as f:
        data = f.read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(f"{path}: not a PNG")
    pos, idat, plte, trns = 8, b"", None, None
    while pos < len(data):
        (length,), tag = struct.unpack(">I", data[pos:pos + 4]), data[pos + 4:pos + 8]
        body = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if tag == b"IHDR":
            w, h, depth, ctype, _, _, interlace = struct.unpack(">IIBBBBB", body)
        elif tag == b"PLTE":
            plte = [tuple(body[i:i + 3]) for i in range(0, len(body), 3)]
        elif tag == b"tRNS":
            trns = body
        elif tag == b"IDAT":
            idat += body
    if interlace:
        raise ValueError(f"{path}: interlaced PNG not supported")
    if depth == 16:
        raise ValueError(f"{path}: 16-bit PNG not supported")
    channels = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[ctype]
    bpp = max(1, channels * depth // 8)
    stride = (w * channels * depth + 7) // 8
    raw = zlib.decompress(idat)
    rows, prev, p = [], bytearray(stride), 0
    for _ in range(h):
        ftype = raw[p]
        line = bytearray(raw[p + 1:p + 1 + stride])
        p += 1 + stride
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if ftype == 1:
                line[i] = (line[i] + a) & 255
            elif ftype == 2:
                line[i] = (line[i] + b) & 255
            elif ftype == 3:
                line[i] = (line[i] + ((a + b) >> 1)) & 255
            elif ftype == 4:
                line[i] = (line[i] + _paeth(a, b, c)) & 255
        prev = line
        if depth < 8:  # unpack sub-byte samples (indexed or grey)
            samples = []
            for x in range(w):
                bit = x * depth
                samples.append((line[bit >> 3] >> (8 - depth - (bit & 7))) & ((1 << depth) - 1))
        else:
            samples = line
        out = []
        for x in range(w):
            if ctype == 3:
                i = samples[x]
                alpha = trns[i] if trns and i < len(trns) else 255
                out.append(plte[i] + (alpha,))
            elif ctype == 0:
                g = samples[x] * 255 // ((1 << depth) - 1)
                out.append((g, g, g, 255))
            elif ctype == 4:
                out.append((samples[2 * x],) * 3 + (samples[2 * x + 1],))
            elif ctype == 2:
                out.append(tuple(samples[3 * x:3 * x + 3]) + (255,))
            else:
                out.append(tuple(samples[4 * x:4 * x + 4]))
        rows.append(out)
    return rows


def read_png_indexed(path, palette_rgb=None):
    """Read any PNG and map each pixel to the nearest PALETTE index.

    Transparent pixels become index 0. Returns (rows, exact) where exact is
    False if any pixel was not an exact palette colour.
    """
    cache, exact = {}, True
    rows = []
    for row in read_png_rgba(path):
        out = []
        for px in row:
            if px not in cache:
                r, g, b, a = px
                if a < 128:
                    cache[px] = (0, True)
                else:
                    dists = [(r - pr) ** 2 + (g - pg) ** 2 + (b - pb) ** 2
                             for pr, pg, pb in (palette_rgb or PALETTE_RGB)]
                    # Opaque pixels never map to index 0 when another entry
                    # has the same colour (the sprite palette has two blacks).
                    best = min(range(16), key=lambda i: (dists[i], i == 0))
                    cache[px] = (best, dists[best] == 0)
            idx, ok = cache[px]
            exact = exact and ok
            out.append(idx)
        rows.append(out)
    return rows, exact


def blank(w, h, colour=0):
    return [[colour] * w for _ in range(h)]


def blit(dst, src, x0, y0, transparent=None):
    for y, row in enumerate(src):
        for x, c in enumerate(row):
            if c != transparent:
                dst[y0 + y][x0 + x] = c


def crop(img, x0, y0, w, h):
    return [row[x0:x0 + w] for row in img[y0:y0 + h]]

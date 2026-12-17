#!/usr/bin/env python3
"""Arena layouts and the 3D scenery renderer.

An arena is a square cell grid: a wall ring plus optional blocks and pits
inside. There are two sizes: SMALL (16x16, fits the screen, used by 2P
versus) and BIG (32x32, a 528x280 pixel world the campaign scrolls over).
Walls are drawn as raised prisms (real height, painted back to front), so
they cannot be expressed per cell. Instead the whole static scenery is
rendered here, and every 8x8 screen tile is described as a *class*:

    fixed scenery pixels + the pixels of up to three floor cells (A, B, C)

A floor cell can be floor or the trail of player 1 or of a rival. Against one
rival (versus, the first levels) that is 3 states, so a class with k live
cells needs 3^k tiles; with two or three rivals, each with its own colour, 4^k
or 5^k. STAGES lists the combinations of arena and number of rivals the game
uses; stage_tiles() works out the pictures of each. At run time the game looks
up  class -> picture -> tile  for the current cell states (see gfx_ids.h).

Run directly to write preview images to resources/gen/arena_<name>.png.
"""
import os

from sms import BG_NEON, BG_WALL_SHADE, DIAMOND_HW, PALETTE_BG_RGB, write_rgb_png

from collections import namedtuple

FLOOR, TRAIL1, TRAIL2, WALL = 0, 1, 2, 3   # run-time cell states
STRIDE = 32            # the game stores the grid as rows of 32 cells

# n:        cells per side, ring included
# u0, v0:   position of cell (0, 0) in half-tile units; both must be even
# w, h:     size of the world in 8x8 tiles
# row_top, rows: tile rows the scenery may touch (the rest stays blank)
# starts:   start cell and heading for up to four cycles: player 1 first,
#           then the player 2 / first CPU corner, then the extra CPU corners.
#           Heading: 0=SE (+cx) 1=SW (+cy) 2=NW (-cx) 3=NE (-cy)
#           Every start is next to a wall, heading away from it; on the two far
#           walls the cell behind it is drawn as a door (doors_of). (The near
#           walls are flat and their inner faces are hidden, so a door there
#           could not be seen.) The big arenas start one cycle on each side, a
#           quarter turn apart, so that all have the same room; the first rival
#           starts opposite player 1. Doors on a wall are an even number
#           of cells apart so that they reuse the same tiles.
Geo = namedtuple("Geo", "n u0 v0 w h row_top rows starts")

# Fits the 32x24 screen; rows 0..2 and 22..23 are left for the HUD.
SMALL = Geo(16, 16, 10, 32, 24, 3, 19,
            ((1, 13, 0), (13, 1, 1), (1, 3, 0), (9, 1, 1)))
# Scrolls. Tile column 1 is empty on purpose: the left screen column is
# blanked while scrolling, so the camera never goes left of x = 8.
BIG = Geo(32, 34, 4, 66, 35, 0, 35,
          ((1, 21, 0), (30, 10, 2), (10, 1, 1), (21, 30, 3)))
SIZES = (SMALL, BIG)

FORT = [(x, y, x, y) for x in range(5, 11) for y in range(5, 11)
        if (x in (5, 10) or y in (5, 10))
        and (x, y) not in ((7, 5), (8, 5), (7, 10), (8, 10),
                           (5, 7), (5, 8), (10, 7), (10, 8))]


def sym4(rects, n=32):
    """Mirror rectangles into all four quadrants of an n x n grid."""
    out = set()
    m = n - 1
    for x0, y0, x1, y1 in rects:
        out |= {(x0, y0, x1, y1), (m - x1, y0, m - x0, y1),
                (x0, m - y1, x1, m - y0), (m - x1, m - y1, m - x0, m - y0)}
    return sorted(out)


BIG_FORT = [(x, y, x, y) for x in range(10, 22) for y in range(10, 22)
            if (x in (10, 21) or y in (10, 21))
            and not (14 <= x <= 17 or 14 <= y <= 17)]

# geometry, name, raised blocks, pits; both are lists of (cx0, cy0, cx1, cy1)
# inclusive. The small arenas come first: 2P versus picks from them.
def turn4(rects, n=32):
    """Rectangles repeated at each quarter turn: every rider sees the same arena."""
    out = []
    for x0, y0, x1, y1 in rects:
        for _ in range(4):
            out.append((x0, y0, x1, y1))
            x0, y0, x1, y1 = n - 1 - y1, x0, n - 1 - y0, x1
    return out


ARENAS = [
    (SMALL, "OPEN", [], []),
    (SMALL, "PILLARS", [(4, 4, 5, 5), (10, 4, 11, 5), (4, 10, 5, 11), (10, 10, 11, 11)], []),
    (SMALL, "PITS", [], [(7, 7, 8, 8), (4, 4, 4, 4), (11, 4, 11, 4), (4, 11, 4, 11), (11, 11, 11, 11)]),
    (SMALL, "CROSS", [(7, 3, 8, 5), (7, 10, 8, 12), (3, 7, 5, 8), (10, 7, 12, 8)], []),
    (SMALL, "GATES", [(1, 5, 9, 5), (6, 10, 14, 10)], []),
    (SMALL, "BRIDGES", [], [(1, 7, 2, 8), (5, 7, 10, 8), (13, 7, 14, 8)]),
    (SMALL, "FORTRESS", FORT, []),

    (BIG, "OPEN", [], []),
    (BIG, "PILLARS", sym4([(8, 8, 9, 9), (14, 8, 15, 9), (8, 14, 9, 15), (14, 14, 15, 15)]), []),
    (BIG, "PITS", [], [(14, 14, 17, 17)] + sym4([(8, 8, 9, 9), (15, 5, 15, 5), (5, 15, 5, 15),
                                                 (12, 12, 12, 12)])),
    (BIG, "CROSS", [(15, 4, 16, 11), (15, 20, 16, 27), (4, 15, 11, 16), (20, 15, 27, 16)], []),
    (BIG, "GATES", [(1, 8, 20, 8), (11, 23, 30, 23), (10, 15, 21, 16)], []),
    (BIG, "BRIDGES", [], [(1, 15, 5, 16), (9, 15, 14, 16), (17, 15, 22, 16), (26, 15, 30, 16)]),
    (BIG, "FORTRESS", BIG_FORT + sym4([(7, 7, 8, 8)]), []),
    (BIG, "WINDMILL", turn4([(9, 9, 9, 16)]), []),
    (BIG, "ISLANDS", [], turn4([(7, 7, 8, 8), (15, 5, 16, 5), (12, 12, 13, 13)])),
    (BIG, "CANALS", [], turn4([(6, 11, 13, 11)])),
    (BIG, "ARROWS", turn4([(6, 15, 12, 16), (11, 13, 12, 14)]), []),
]
SMALL_COUNT = sum(1 for a in ARENAS if a[0] is SMALL)

# What the game can load: (geometry, arena, rivals, tile set). Stages with the
# same tile set share it. The small ones (2P versus) come first, in order.
STAGES = [(SMALL, a[1], 1, "small") for a in ARENAS if a[0] is SMALL] + [
    (BIG, "OPEN", 1, "big"),
    (BIG, "PILLARS", 1, "big"),
    (BIG, "PITS", 2, "pits2"),
    (BIG, "CROSS", 2, "cross2"),
    (BIG, "GATES", 2, "gates2"),
    (BIG, "FORTRESS", 2, "fortress2"),
    (BIG, "BRIDGES", 3, "bridges3"),
    (BIG, "OPEN", 3, "open3"),
    (BIG, "WINDMILL", 2, "windmill2"),
    (BIG, "ISLANDS", 3, "islands3"),
    (BIG, "CANALS", 3, "canals3"),
    (BIG, "ARROWS", 2, "arrows2"),
]

# ---- scenery colours (background palette indices)
C_TOP, C_TOP_EDGE = 14, 5
C_TRAIL_SHADE = 13                      # under the trails when there are several rivals
C_BLOCK_TOP, C_BLOCK_EDGE = 3, 4
C_PYLON_TOP, C_PYLON_CORE = 4, 5
C_LEFT, C_RIGHT = 13, BG_WALL_SHADE     # lit face / shaded face
C_BASE = 1
C_PIT_FACE = BG_WALL_SHADE              # same on both sides so tiles mirror

# Near walls are flat and blocks are 4 high: taller ones overlap more floor
# cells, which multiplies tiles past what fits in VRAM (see png2sms.py).
H_FAR, H_NEAR, H_PYLON, H_BLOCK = 9, 0, 14, 4
SLAB = 5               # visible thickness of the arena slab under near edges


def cell_image(state):
    """16x8 diamond for a live cell (same look as gen_art.cell_image)."""
    img = [[None] * 16 for _ in range(8)]
    fill, edge, low = {FLOOR: (1, 2, 1), TRAIL1: (7, 8, 6), TRAIL2: (10, 11, 9)}[state]
    for r in range(8):
        hw = DIAMOND_HW[r]
        for x in range(8 - hw, 8 + hw):
            col = fill
            if r < 4 and (x < 8 - hw + 2 or x >= 8 + hw - 2):
                col = edge
            elif r >= 5 and state != FLOOR:
                col = low
            img[r][x] = col
    if state != FLOOR:
        for x in range(6, 10):
            img[3][x] = 5
    else:
        img[0][7] = img[0][8] = 3       # glowing node where grid lines cross
    return img


CELLS = [cell_image(s) for s in range(3)]


def cells_for(rivals):
    """Cell pictures by state: floor, player 1, rival 1, 2, 3. One rival has
    three tones of its colour; several have one each (entries 9, 10, 11)."""
    if rivals == 1:
        return CELLS
    out = CELLS[:2]
    for r in range(rivals):
        ink = {9: C_TRAIL_SHADE, 10: 9 + r, 11: 9 + r}
        out.append([[ink.get(c, c) for c in row] for row in CELLS[2]])
    return out

# Rows of the diamond covered by each column: COL[x] = (ylo, yhi)
COL = []
for _x in range(16):
    _rows = [r for r in range(8) if 8 - DIAMOND_HW[r] <= _x < 8 + DIAMOND_HW[r]]
    COL.append((_rows[0], _rows[-1]) if _rows else None)  # columns 0 and 15 are empty


PIT = 4   # tool-side only: the game sees pits as CELL_WALL (blocked)


def grid_of(geo, blocks, pits):
    N = geo.n
    g = [[FLOOR] * N for _ in range(N)]
    for i in range(N):
        g[0][i] = g[N - 1][i] = g[i][0] = g[i][N - 1] = WALL
    for rects, kind in ((blocks, WALL), (pits, PIT)):
        for x0, y0, x1, y1 in rects:
            for y in range(y0, y1 + 1):
                for x in range(x0, x1 + 1):
                    g[y][x] = kind
    dirs = ((1, 0), (0, 1), (-1, 0), (0, -1))
    for cx, cy, d in geo.starts:
        for step in range(4):   # every cycle needs a clear runway
            assert g[cy + dirs[d][1] * step][cx + dirs[d][0] * step] == FLOOR, "start is blocked"
    return g


DIRS = ((1, 0), (0, 1), (-1, 0), (0, -1))


def doors_of(geo):
    """The far wall cells with a start in front of them."""
    doors = []
    for cx, cy, d in geo.starts:
        door = (cx - DIRS[d][0], cy - DIRS[d][1])
        assert (door[0] in (0, geo.n - 1)) != (door[1] in (0, geo.n - 1)), "start is not next to a wall"
        if 0 in door:
            doors.append(door)
    return doors


def prism_style(N, cx, cy):
    """(height, drop below the footprint, top, top edge) for a wall cell."""
    far = cx == 0 or cy == 0
    near = cx == N - 1 or cy == N - 1
    if (cx, cy) in ((0, 0), (0, N - 1), (N - 1, 0)):
        return H_PYLON, SLAB if near else 0, C_PYLON_TOP, C_PYLON_CORE
    if (cx, cy) == (N - 1, N - 1):
        return H_NEAR + 3, SLAB, C_PYLON_TOP, C_PYLON_CORE
    if near:
        return H_NEAR, SLAB, C_TOP, C_TOP_EDGE
    if far:
        return H_FAR, 0, C_TOP, C_TOP_EDGE
    return H_BLOCK, 0, C_BLOCK_TOP, C_BLOCK_EDGE


def render_static(geo, grid):
    """World-sized canvas: palette index for scenery pixels, None elsewhere."""
    N, U0, V0 = geo.n, geo.u0, geo.v0
    PW, PH = geo.w * 8, geo.h * 8
    img = [[None] * PW for _ in range(PH)]
    # Pits: the slab's cut faces show along the two far edges of the hole.
    for cy in range(N):
        for cx in range(N):
            if grid[cy][cx] != PIT:
                continue
            bx, by = 8 * (cx - cy + U0) - 8, 4 * (cx + cy + V0)
            for x in range(16):
                if COL[x] is None:
                    continue
                ylo, yhi = COL[x]
                solid = grid[cy][cx - 1] if x < 8 else grid[cy - 1][cx]
                for y in range(ylo, yhi + 1):
                    cut = solid != PIT and y < ylo + SLAB
                    img[by + y][bx + x] = C_PIT_FACE if cut else 0
    walls = [(cx + cy, cx, cy) for cy in range(N) for cx in range(N) if grid[cy][cx] == WALL]
    doors = doors_of(geo)
    for _, cx, cy in sorted(walls):                 # back to front
        h, drop, top, edge = prism_style(N, cx, cy)
        door = (cx, cy) in doors
        if door:                                    # lit pad on top of the wall
            top, edge = C_BLOCK_TOP, C_BLOCK_EDGE
            assert h == H_FAR
        bx, by = 8 * (cx - cy + U0) - 8, 4 * (cx + cy + V0)
        ring = cx in (0, N - 1) or cy in (0, N - 1)
        for x in range(16):
            px = bx + x
            if COL[x] is None or not 0 <= px < PW:
                continue
            ylo, yhi = COL[x]
            total = h + drop
            for y in range(yhi - h + 1, yhi + drop + 1):          # side faces
                rel = y - (yhi - h + 1)
                lit = x < 8
                col = C_LEFT if lit else C_RIGHT
                if total >= 6:
                    if x in (1, 14):
                        col = C_RIGHT if lit else C_BASE          # panel seam
                    elif rel >= total - 2 and (px + y) % 2:
                        col = C_RIGHT if lit else C_BASE          # darker foot
                    if top == C_PYLON_TOP and rel in (2, 6, 10) and rel < total - 2:
                        col = BG_NEON                             # pylon bands
                    elif h == H_FAR and rel == 2:
                        col = BG_NEON                             # neon strip
                if door and lit == (cy == 0):
                    # Doorway in the face that looks into the arena.
                    xx = 7 - x if lit else x - 8                  # 0 at the prism's middle
                    if 2 <= xx <= 5 and rel >= 3:
                        col = 0                                   # opening
                    elif 1 <= xx <= 6 and rel >= 2:
                        col = C_BLOCK_EDGE                        # frame
                if y == yhi + drop and not ring:
                    col = C_BASE                                  # contact line
                if 0 <= by + y < PH:
                    img[by + y][px] = col
            for y in range(ylo - h, yhi - h + 1):                 # top face
                col = edge if y == ylo - h else top
                yd = y + h
                if top == C_TOP and 7 <= x <= 8 and yd in (3, 4):
                    col = C_LEFT                                  # rivet
                elif top == C_BLOCK_TOP and 5 <= x <= 10 and yd in (3, 4):
                    col = C_BLOCK_EDGE                            # light panel
                if 0 <= by + y < PH:
                    img[by + y][px] = col
        if top == C_PYLON_TOP:                                    # glowing core
            for x in range(6, 10):
                y = by + 3 - h
                if 0 <= y < PH and 0 <= bx + x < PW:
                    img[y][bx + x] = C_PYLON_CORE
    return img


def cell_of(geo, u, v):
    U0, V0 = geo.u0, geo.v0
    cx, cy = (u - U0 + v - V0) // 2, (v - V0 - (u - U0)) // 2
    return cx, cy


def tile_cells(tx, ty):
    """The three cells (A, B, C) as (u, v) that share screen tile (tx, ty)."""
    if tx % 2 == 0:
        return (tx, 2 * ty), (tx + 1, 2 * ty - 1), (tx + 1, 2 * ty + 1)
    return (tx + 1, 2 * ty), (tx, 2 * ty - 1), (tx, 2 * ty + 1)


def pixel_source(tx, px, py):
    """Which cell slot (0=A 1=B 2=C) owns pixel (px, py) of a tile in column
    tx, and the pixel's position inside that cell's 16x8 diamond."""
    if tx % 2 == 0:
        if px < DIAMOND_HW[py]:
            return 0, 8 + px, py
        return (1, px, py + 4) if py < 4 else (2, px, py - 4)
    if 7 - px < DIAMOND_HW[py]:
        return 0, px, py
    return (1, 8 + px, py + 4) if py < 4 else (2, 8 + px, py - 4)


# Sparse star tiles for the empty space around the arena: (x, y, colour)
STARS = [
    [(2, 5, 14)],
    [(5, 2, 13), (1, 6, 13)],
    [(4, 4, 5), (3, 4, 13), (5, 4, 13), (4, 3, 13), (4, 5, 13)],
    [(6, 1, BG_NEON)],
]


def star_template(geo, tx, ty, seed):
    """A star tile for some of the tiles that are entirely outside the grid."""
    N = geo.n
    if not geo.row_top <= ty < geo.row_top + geo.rows:
        return None
    for u, v in tile_cells(tx, ty):
        cx, cy = cell_of(geo, u, v)
        if -1 <= cx <= N and -1 <= cy <= N:
            return None
    h = (tx * 73 + ty * 151 + seed * 37) % 23
    if h >= len(STARS):
        return None
    flat = [0] * 64
    for x, y, c in STARS[h]:
        flat[y * 8 + x] = c
    return tuple(flat)


def tile_template(geo, grid, static, tx, ty):
    """64 entries: a palette index, or (slot, dx, dy) for a live-cell pixel."""
    N = geo.n
    cells = tile_cells(tx, ty)
    out = []
    for py in range(8):
        for px in range(8):
            s = static[ty * 8 + py][tx * 8 + px]
            if s is not None:
                out.append(s)
                continue
            slot, dx, dy = pixel_source(tx, px, py)
            cx, cy = cell_of(geo, *cells[slot])
            if 0 <= cx < N and 0 <= cy < N and grid[cy][cx] == FLOOR:
                out.append((slot, dx, dy))
            else:
                out.append(0)
    return tuple(out)


def template_tile(tpl, states, cells=CELLS):
    """Resolve a template to 8x8 palette indices for the given cell states."""
    flat = [e if isinstance(e, int) else cells[states[e[0]]][e[2]][e[1]] for e in tpl]
    return [flat[i:i + 8] for i in range(0, 64, 8)]


def live_of(tpl):
    return sorted({e[0] for e in tpl if not isinstance(e, int)})


def build():
    """Returns dict with:
       classes: list of templates
       arenas:  list of dict(name, geo, grid, classmap[h*w], static)
    """
    templates, ids, arenas = [], {}, []
    for geo, name, blocks, pits in ARENAS:
        assert geo.u0 % 2 == 0 and geo.v0 % 2 == 0
        grid = grid_of(geo, blocks, pits)
        static = render_static(geo, grid)
        for y in range(geo.h * 8):
            if not geo.row_top * 8 <= y < (geo.row_top + geo.rows) * 8:
                assert all(p is None for p in static[y]), f"{name}: scenery leaves the arena rows"
        if geo is BIG:
            for row in static:
                assert all(p is None for p in row[:16]), f"{name}: scenery in the two left columns"
        cmap = []
        for ty in range(geo.h):
            for tx in range(geo.w):
                tpl = tile_template(geo, grid, static, tx, ty)
                if not any(tpl):
                    tpl = star_template(geo, tx, ty, len(arenas)) or tpl
                if tpl not in ids:
                    ids[tpl] = len(templates)
                    templates.append(tpl)
                cmap.append(ids[tpl])
        arenas.append(dict(name=name, geo=geo, grid=grid, classmap=cmap, static=static))
    return dict(classes=templates, arenas=arenas)


def stage_tiles(data, arena, rivals):
    """Pictures of one stage, with classes renumbered for it. Returns dict with
       classmap: h * w local class numbers
       classes:  list of ((ma, mb, mc), offset) into entries
       entries:  list of (8x8 tile, cost); picture = offset + a*ma + b*mb + c*mc.
                 cost is None for a picture that must be exact. Where two trails
                 share the tile png2sms.py may settle for a near match: 2 player
                 1 and a rival beside scenery, 1 two rivals on open floor, 0
                 two rivals beside scenery (the first to be given up).
    """
    cells, n = cells_for(rivals), rivals + 2
    used = sorted(set(arena["classmap"]))
    local = {c: i for i, c in enumerate(used)}
    assert len(used) <= 256, "class numbers no longer fit in a byte"
    classes, entries = [], []
    for c in used:
        tpl = data["classes"][c]
        live = live_of(tpl)
        mult, m = [0, 0, 0], 1
        for slot in reversed(live):
            mult[slot] = m
            m *= n
        classes.append((tuple(mult), len(entries)))
        for i in range(m):
            states, rest = [0, 0, 0], i
            for slot in live:
                states[slot] = rest // mult[slot]
                rest %= mult[slot]
            riders = {s for s in states if s}
            scenery = any(isinstance(e, int) for e in tpl)
            cost = None
            if rivals > 1 and len(riders) > 1:
                if len(riders - {TRAIL1}) > 1:
                    cost = 0 if scenery else 1
                elif scenery:
                    cost = 2
            entries.append((template_tile(tpl, states, cells), cost))
    return dict(classmap=[local[c] for c in arena["classmap"]], classes=classes, entries=entries)


def render_arena(data, arena, state_at=lambda cx, cy: FLOOR, rivals=1):
    """Full picture of an arena's world (palette indices), for previews."""
    geo, cells = arena["geo"], cells_for(rivals)
    img = [[0] * (geo.w * 8) for _ in range(geo.h * 8)]
    for n, cid in enumerate(arena["classmap"]):
        tx, ty = n % geo.w, n // geo.w
        states = []
        for u, v in tile_cells(tx, ty):
            cx, cy = cell_of(geo, u, v)
            ok = 0 <= cx < geo.n and 0 <= cy < geo.n and arena["grid"][cy][cx] == FLOOR
            states.append(state_at(cx, cy) if ok else 0)
        tile = template_tile(data["classes"][cid], states, cells)
        for y in range(8):
            img[ty * 8 + y][tx * 8:tx * 8 + 8] = tile[y]
    return img


def file_stem(arena):
    """arena_s_open / arena_b_open: used for asset and preview file names."""
    return f"arena_{'s' if arena['geo'] is SMALL else 'b'}_{arena['name'].lower()}"


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    data = build()
    print(f"{len(data['classes'])} tile classes")
    for arena in data["arenas"]:
        n = arena["geo"].n

        def demo(cx, cy):
            if cy == n - 4 and 2 <= cx <= n // 2 + 1:
                return TRAIL1
            if cx == n - 4 and 3 <= cy <= n - 3:
                return TRAIL2
            return FLOOR
        img = render_arena(data, arena, demo)
        scale = 3 if arena["geo"] is SMALL else 2
        rgb = [[PALETTE_BG_RGB[c] for c in row for _ in range(scale)]
               for row in img for _ in range(scale)]
        path = os.path.join(root, "resources", "gen", file_stem(arena) + ".png")
        write_rgb_png(path, rgb)
        print("wrote", os.path.relpath(path, root))


if __name__ == "__main__":
    main()

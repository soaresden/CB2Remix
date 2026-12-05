# PlayStation buttons (mod `touches`): the game's small button signs (Triangle, Cross, Square, Circle) redrawn as real
# PlayStation buttons -- a dark round button (dark outline, lighter top, small gloss) with the symbol in the official
# colours: blue Cross, pink Square, green Triangle, red Circle -- drawn here by the code (anti-aliased geometric shapes),
# at the original size.
#
# Where the signs are (16 x 16 cells of 4-bit images, each with its own 16-colour palette; found by the shape of the
# signs in every image of the disc, palettes taken from the code that draws them):
#   TITLE/MODE_SEL.FBD (menu VRAM 512..1023 x 0..511): Triangle, Cross, Square, Circle at x 764 (texture page 704,256,
#     u 240), y 256 / 272 / 288 / 304; palettes 848 / 864 / 880 / 896, 459 (MODE_SEL func 0x80067B44: button mask ->
#     palette and v; the memory card questions use Cross and Circle). The Triangle's palette there is a game slip (fire
#     colours, the sign is never drawn in this menu): it gets a palette of its own like the others.
#     + the Cross drawn inside the three hints of the TV (HARD L1+X, MIRROR R1+X, GHOST L1+R1+X; page 704,256, buttons
#     at u 139 / 137 / 135, v 98 / 125 / 151; palette 800, 459 shared with the hint's letters): redrawn with the hint's
#     own greys and the palette's entries 9..11 (the old cyan Cross, used by nothing else) and 13..15 (unused): blue.
#     The button's first column (outline only) is kept so that only whole bytes are written. Applied BEFORE
#     `hardmirror`, whose H+M label (in the GHOST line's place) copies the HARD hint's Cross.
#   TITLE/MAIN_SEL.FBD (VRAM 320..1023): x 564 (page 512,256, u 208), y 448 / 464 / 480 / 496; palettes 896 / 912 /
#     928 / 944, 466 (MAIN_SEL func 0x8007475C).
#   ENDING/ENDING.FBD (VRAM 320..1023): x 484 / 488 / 492 / 496 (page 448,256, u 144..207), y 352; palettes 864 / 880 /
#     896 / 912, 462 (ENDING 0x80060000: table of the L1 L2 R1 R2 + buttons).
#   DATA/EFFECT/EFCT_BP, _FR, _HP, _SBC, _TM.FBD (race effects, VRAM 320..511; palettes in the header, 768..1023 x
#     460..472): Circle x 444, y 384 (palette 992, 469), Cross x 444, y 400 (976, 469) (page 384,256, u 240; SBC2's
#     sprite records 0x8008E71C: memory card questions). EFCT_BP also: Square x 328 / Cross x 332, y 112 (page 320,0,
#     u 32 / 48, v 112; palettes 928 / 944, 467: the same palettes as the menu's Square / Cross).
#   EDIT/EDIT.FBD (board editor): Circle x 332, Cross x 336, y 160 (page 320,0, u 48 / 64, v 160); palettes 848 / 864,
#     460.
#   + the title screen's "Press X Button or Start Button" (v90): blue Cross button and START button, see title_ops.
#   + v91: every other "press a button" prompt of the game: the pink PRESS START sprite (Competition's stage screen and
#     results) becomes a START button, and the demo's "Press X Button or Start Button" shows a Cross and a START button
#     (see start_ops, demo_ops).
# Each original cell and palette is checked (crc32) before it is replaced; the palettes are only used by these signs
# (checked in the code that draws them). No pixel or colour of the game is stored: the operations hold the new pixels
# and colours only.
import struct, zlib
import numpy as np

# official-looking colours of the symbols (bright enough on the dark button)
SYMBOL_RGB = {'tri': (64, 216, 136), 'cross': (96, 156, 255), 'sq': (250, 110, 214), 'circ': (255, 76, 76)}
RIM = (20, 20, 24)                         # dark outline: readable on light and dark backgrounds
DISC = [(38, 38, 44), (48, 48, 55), (58, 58, 66), (70, 70, 79), (84, 84, 94)]   # bottom (dark) .. top (light)
HILITE = (128, 128, 140)                   # small gloss at the top left
MID = 2                                    # disc level the symbol's edges are blended with
N_AA = 7                                   # symbol: 7 levels (1/7 .. 7/7 of the colour on the disc)
SS = 8                                     # supersampling per pixel side


def _segdist(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay; t = np.clip(((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy), 0, 1)
    return np.hypot(px - (ax + t * dx), py - (ay + t * dy))


def _cover(fn, n=15):
    """coverage (0..1) of each pixel of an n x n cell by the shape fn(x, y) -> bool (pixel centres at + 0.5)"""
    s = (np.arange(n * SS) + 0.5) / SS
    X, Y = np.meshgrid(s, s)
    return fn(X, Y).reshape(n, SS, n, SS).mean((1, 3))


def symbol_cover(kind, c=7.5):
    if kind == 'cross':
        a = 3.35; w = 0.98
        return _cover(lambda X, Y: np.minimum(_segdist(X, Y, c - a, c - a, c + a, c + a), _segdist(X, Y, c - a, c + a, c + a, c - a)) <= w)
    if kind == 'circ':
        r = 3.75; w = 0.95
        return _cover(lambda X, Y: np.abs(np.hypot(X - c, Y - c) - r) <= w)
    if kind == 'sq':
        h = 3.35; w = 0.9
        return _cover(lambda X, Y: np.abs(np.maximum(np.abs(X - c), np.abs(Y - c)) - h) <= w)
    if kind == 'tri':
        P = [(c, c - 4.2), (c - 4.15, c + 2.75), (c + 4.15, c + 2.75)]; w = 0.92
        return _cover(lambda X, Y: np.minimum(np.minimum(_segdist(X, Y, *P[0], *P[1]), _segdist(X, Y, *P[1], *P[2])), _segdist(X, Y, *P[2], *P[0])) <= w)
    raise ValueError(kind)


def classes(kind):
    """15 x 15 button: -1 outside, 'rim' 0, disc levels 1..5, gloss 6, symbol 7..13 (anti-aliasing levels)"""
    c = 7.5
    disc = _cover(lambda X, Y: np.hypot(X - c, Y - c) <= 7.5) >= 0.5
    inner = _cover(lambda X, Y: np.hypot(X - c, Y - c) <= 6.45) >= 0.5
    yy, xx = np.mgrid[0:15, 0:15] + 0.5
    # the dome: lighter at the top, a little darker towards the edge
    shade = 0.72 - 0.5 * (yy - c) / 7 - 0.18 * np.hypot(xx - c, yy - c) / 7
    lev = np.clip(np.round(shade * 4), 0, 4).astype(int) + 1
    gloss = (np.hypot(xx - 5.2, yy - 4.6) < 1.6) & inner
    cov = symbol_cover(kind)
    out = np.full((15, 15), -1, int)
    out[disc] = 0
    out[inner] = lev[inner]
    out[gloss] = 6
    a = np.round(cov * N_AA).astype(int)
    s = inner & (a > 0)
    out[s] = 6 + a[s]
    return out


def rgb15(c): return ((c[0] >> 3) | (c[1] >> 3) << 5 | (c[2] >> 3) << 10) or 0x0421   # (never 0: transparent)


def palette(kind):
    """the 16 colours of a sign's own palette (index 15 transparent)"""
    sym = np.array(SYMBOL_RGB[kind]); mid = np.array(DISC[MID])
    cols = [RIM] + DISC + [HILITE] + [tuple(np.round(mid + (sym - mid) * k / N_AA).astype(int)) for k in range(1, N_AA + 1)]
    cols += [tuple(np.minimum(sym + (255 - sym) * 0.35, 255).astype(int))]   # 14: spare (lighter symbol colour)
    return [rgb15(tuple(int(v) for v in c)) for c in cols] + [0]


def cell(kind):
    """16 x 16 indices of a sign with its own palette (15 = transparent: the last row and column, as in the game)"""
    k = classes(kind); g = np.full((16, 16), 15, np.uint8)
    g[:15, :15] = np.where(k < 0, 15, k)
    return g


# ---- the Cross inside the TV hints of the mode select screen (palette 800, 459 shared with the hint's letters)
HINT_CLUT = (800, 459)
HINT_BG = 12                                    # the hints' transparent index
HINT_MAP = {0: 1, 1: 2, 2: 3, 3: 3, 4: 4, 5: 4, 6: 5}   # rim / disc / gloss -> the hint's greys (101010 .. 707070)
HINT_SYM = [9, 10, 11, 13, 14, 15]              # free entries for the blue ramp (1/6 .. 6/6)
HINTS = [(139, 98), (137, 125), (135, 151)]     # top left of the button (page 704,256 pixels): HARD, MIRROR, GHOST
# (the GHOST line is replaced by the H+M label of `hardmirror`, which copies the HARD button)


def hint_cell():
    k = classes('cross'); g = np.full((15, 15), HINT_BG, np.uint8)
    for y in range(15):
        for x in range(15):
            v = k[y, x]
            if v < 0: continue
            if v <= 6: g[y, x] = HINT_MAP[v]
            else: g[y, x] = HINT_SYM[min(5, max(0, int(round((v - 6) * 6 / N_AA)) - 1))]
    return g


def hint_palette():
    """new colours of the entries HINT_SYM of the hint palette"""
    sym = np.array(SYMBOL_RGB['cross']); mid = np.array((64, 64, 64))       # 404040, the middle of the hint button's disc
    return [rgb15(tuple(int(v) for v in np.round(mid + (sym - mid) * k / 6))) for k in range(1, 7)]


# ---- where: (file, [(kind, x (VRAM halfwords), y, palette x, palette y)])
SIGNS = {
    '/TITLE/MODE_SEL.FBD': [('tri', 764, 256, 848, 459), ('cross', 764, 272, 864, 459), ('sq', 764, 288, 880, 459),
                            ('circ', 764, 304, 896, 459)],
    '/TITLE/MAIN_SEL.FBD': [('tri', 564, 448, 896, 466), ('cross', 564, 464, 912, 466), ('sq', 564, 480, 928, 466),
                            ('circ', 564, 496, 944, 466)],
    '/ENDING/ENDING.FBD': [('tri', 484, 352, 864, 462), ('cross', 488, 352, 880, 462), ('sq', 492, 352, 896, 462),
                           ('circ', 496, 352, 912, 462)],
    '/EDIT/EDIT.FBD': [('circ', 332, 160, 848, 460), ('cross', 336, 160, 864, 460)],
}
for _k in ('BP', 'FR', 'HP', 'SBC', 'TM'):
    SIGNS['/DATA/EFFECT/EFCT_%s.FBD' % _k] = [('circ', 444, 384, 992, 469), ('cross', 444, 400, 976, 469)]
SIGNS['/DATA/EFFECT/EFCT_BP.FBD'] += [('sq', 328, 112, 928, 467), ('cross', 332, 112, 944, 467)]
# crc32 of the original cells (16 rows of 8 bytes; two drawings: menus, and ending / editor / races) and palettes
CELL_CRC = {'tri': (0xB75A98DA, 0x736E2ABF), 'cross': (0x0B98A762, 0xDAA8F32F), 'sq': (0xE825A8BE, 0xF5F0A941),
            'circ': (0x83DFFAFB, 0x41C8CA21)}
PAL_CRC = {'tri': (0x18D5F450, 0x2C51BF27), 'cross': (0xCEDDB564, 0xCD9876A7), 'sq': (0x59C02F13,),
           'circ': (0x02F1AD51, 0xCDF852F1)}


class Fbd:
    """FB image: 20-byte header (FB, 1, palette block x, y, w, h, image x, y, w, h), palette block, 16-bit image"""
    def __init__(s, d):
        _, _, s.cx, s.cy, s.cw, s.ch, s.x0, s.y0, s.w, s.h = struct.unpack_from('<10H', d, 0)
        assert d[:2] == b'FB'
        s.img = 20 + s.cw * s.ch * 2

    def off(s, x, y):
        """file offset of VRAM halfword (x, y): image, or palette block"""
        if s.cx <= x < s.cx + s.cw and s.cy <= y < s.cy + s.ch: return 20 + ((y - s.cy) * s.cw + x - s.cx) * 2
        assert s.x0 <= x < s.x0 + s.w and s.y0 <= y < s.y0 + s.h, (x, y)
        return s.img + ((y - s.y0) * s.w + x - s.x0) * 2


def pack4(row):
    return bytes(int(row[i]) | int(row[i + 1]) << 4 for i in range(0, len(row), 2))


def unpack4(b): return [v for x in b for v in (x & 15, x >> 4)]


def ops(disc):
    out = []
    for f, signs in SIGNS.items():
        d = disc.read_file(f); F = Fbd(d)
        for kind, x, y, px, py in signs:
            orig = b''.join(d[F.off(x, y + r):F.off(x, y + r) + 8] for r in range(16))
            pal = d[F.off(px, py):F.off(px, py) + 32]
            if zlib.crc32(orig) not in CELL_CRC[kind] or zlib.crc32(pal) not in PAL_CRC[kind]:
                raise ValueError('signe inattendu %s %s (%d, %d) : %08X %08X' % (f, kind, x, y, zlib.crc32(orig), zlib.crc32(pal)))
            g = cell(kind)
            for r in range(16): out.append(['bs', f, F.off(x, y + r), [[1, pack4(g[r]).hex()]]])
            out.append(['bs', f, F.off(px, py), [[1, struct.pack('<16H', *palette(kind)).hex()]]])
        if f == '/TITLE/MODE_SEL.FBD':
            # the Cross of the three TV hints: whole bytes from an even pixel (the button's first column, outline only,
            # is kept); pixels of the page 704,256 -> VRAM halfword 704 + u / 4
            pal = d[F.off(*HINT_CLUT):F.off(*HINT_CLUT) + 32]
            assert struct.unpack('<16H', pal)[12:] == (0, 0, 0, 0), 'palette des bulles inattendue'
            h = hint_cell()
            def pix(u, v): o = F.off(704 + u // 4, 256 + v); return (d[o + (u % 4) // 2] >> (4 * (u & 1))) & 15
            for u0, v0 in HINTS:
                cyan = [(u, v) for v in range(v0 - 1, v0 + 16) for u in range(u0 - 2, u0 + 17) if pix(u, v) in (9, 10, 11)]
                assert len(cyan) > 20 and all(u0 + 1 <= u <= u0 + 14 and v0 <= v <= v0 + 14 for u, v in cyan), ('bulle', u0, v0)
                ue = u0 + (u0 & 1)                      # first even column
                cols = h[:, ue - u0:]                   # 14 columns
                for r in range(15):
                    o = F.off(704 + ue // 4, 256 + v0 + r) + (ue % 4) // 2
                    old = unpack4(d[o:o + 7])
                    # only the old button is replaced: its greys 1..5, its cyan 9..11, or the hint's background 12
                    assert all(a in (1, 2, 3, 4, 5, 9, 10, 11, HINT_BG) for a in old), (u0, v0, r, old)
                    out.append(['bs', f, o, [[1, pack4(cols[r]).hex()]]])
            hp = hint_palette()
            out.append(['bs', f, F.off(HINT_CLUT[0] + 9, HINT_CLUT[1]), [[1, struct.pack('<3H', *hp[:3]).hex()]]])
            out.append(['bs', f, F.off(HINT_CLUT[0] + 13, HINT_CLUT[1]), [[1, struct.pack('<3H', *hp[3:]).hex()]]])
    return out + title_ops(disc) + start_ops(disc) + demo_ops(disc)


# ---- title screen (v90): "Press X Button or Start Button" -> "Press [blue X button] Button or [START button] Button"
# The line is drawn by MODE_SEL's title function (func_80068740, called every frame at 0x8005B1C4: blink counter
# 0x80072238, 20 frames on / 21 off) with the menu's text routine (func_80067880: 8 x 12 font of MODE_SEL.FBD, page
# 512,0, v 0x30 + 12 row, 16 characters per row from ' '; one palette for all characters, 992,460, a grey ramp).
#   - X: the string's 'X' becomes a space, and the function, rewritten in its own 28 words (same blink), also calls the
#     menu's button routine (func_80067B44, the memory card questions' one: mask 0x40 = the Cross cell redrawn above,
#     764,272 / palette 864,459, loaded with MODE_SEL.FBD at the title) on the Cross's place, blinking with the text.
#   - Start: the five characters '{', '|', '}', '~' and 0x7F of the font (used by no string of MODE_SEL nor of the mods;
#     0x7F is an empty cell) are redrawn as one 40 x 12 START button (a dark pill with the word START, in the font's
#     own greys), and "Start" in the string points to them.
OVL = 0x8005AEA8
TITLE_FN = 0x80068740                    # 28 words, up to 0x800687B0
TITLE_STR = 0x80070604                   # "Press X Button or Start Button" (only reference in the original: TITLE_FN + 0x54)
TEXT_FN, GLYPH_FN, BLINK = 0x80067880, 0x80067B44, 0x80072238
TITLE_CRC = 0xE2317D96                   # crc32 of the original 28 words (checked)
CALLER, CTX_SP = 0x8005B1C4, 0x18        # the only call: jal TITLE_FN / addiu a0, sp, 0x18 (checked)
STR_OLD = b'Press X Button or Start Button'
PILL = bytes(range(0x7B, 0x80))          # '{' '|' '}' '~' 0x7F: row 5, columns 11..15 of the font
STR_NEW = STR_OLD[:6] + b' ' + STR_OLD[7:18] + PILL + STR_OLD[23:]
TX, TY = 0x28, 0xB0                      # the text's place (as the game: x - 0xA0, y - 0x70)
BX, BY = TX + 6 * 8 + 4 - 8, TY - 2      # the Cross button: centred on the 'X' character, 2 pixels higher (16 vs 12)
FONT_CLUT = (992, 460)
PILL_X, PILL_Y = 512 + (11 * 8) // 4, 0x30 + 5 * 12      # VRAM halfwords: 40 pixels = 10 halfwords, 12 rows
PILL_CRC = 0x452D7BAC                    # crc32 of the five original cells (checked)
GLYPHS5x7 = {'S': ['.####', '#....', '#....', '.###.', '....#', '....#', '####.'],
             'T': ['#####', '..#..', '..#..', '..#..', '..#..', '..#..', '..#..'],
             'A': ['.###.', '#...#', '#...#', '#####', '#...#', '#...#', '#...#'],
             'R': ['####.', '#...#', '#...#', '####.', '#.#..', '#..#.', '#...#']}


def title_code():
    from asm import asm
    return [w for _, w in asm(['lui at, 0x8007',                # (registers as the game's function: v0, v1, at)
                'lhu v0, 0x2238(at)',            # blink counter (BLINK)
                'addiu sp, sp, -0x20',
                'sw ra, 0x18(sp)',
                'addiu v0, v0, 1',
                'sltiu v1, v0, 0x29',
                'bnez v1, keep',
                'sh v0, 0x2238(at)',
                'sh zero, 0x2238(at)',           # 0x29 -> 0 (and nothing drawn, as the game)
                'keep:',
                'sltiu v1, v0, 0x15',            # drawn for 1..0x14
                'beqz v1, out',
                'move v0, a1',                   # (nothing drawn: the primitive pointer back)
                'addiu v1, zero, %d' % TY,
                'sw v1, 0x10(sp)',
                'addiu a2, at, 0x%x' % (TITLE_STR & 0xFFFF),
                'jal 0x%x' % TEXT_FN,
                'addiu a3, zero, %d' % TX,
                'addiu a0, sp, %d' % (0x20 + CTX_SP),  # the context again (the caller's sp + 0x18, see CALLER)
                'move a1, v0',
                'addiu a2, zero, %d' % BX,
                'addiu a3, zero, %d' % BY,
                'addiu v1, zero, 0x40',          # Cross
                'jal 0x%x' % GLYPH_FN,
                'sw v1, 0x10(sp)',
                'out:',
                'lw ra, 0x18(sp)',
                'addiu sp, sp, 0x20',            # (load delay: jr must not follow lw ra)
                'jr ra',
                'nop'], TITLE_FN)[0]]


def pill_rgb():
    """40 x 12 START button: (rgb, coverage) arrays; drawn on the title's black"""
    w, h = 40, 12
    s = (np.arange(w * SS) + 0.5) / SS; t = (np.arange(h * SS) + 0.5) / SS
    X, Y = np.meshgrid(s, t)
    def capsule(x0, x1, cy, r):      # inside a horizontal capsule
        cx = np.clip(X, x0, x1); return np.hypot(X - cx, Y - cy) <= r
    outer = capsule(7, 33, 6, 5.9).reshape(h, SS, w, SS).mean((1, 3))
    inner = capsule(7, 33, 6, 4.9).reshape(h, SS, w, SS).mean((1, 3))
    yy = np.arange(h)[:, None] + 0.5
    body = np.clip(92 - (yy - 1) * 5.5, 40, 92) * np.ones((1, w))        # lighter at the top
    g = RIM[0] * (outer - inner) + body * inner
    lum = np.where(outer > 0, g / np.maximum(outer, 1e-6), 0)
    letters = np.zeros((h, w), bool); x = 6
    for ch in 'START':
        for r, row in enumerate(GLYPHS5x7[ch]):
            for c, v in enumerate(row):
                if v == '#': letters[2 + r, x + c] = True
        x += 6
    lum = np.where(letters, 240, lum)
    return lum, outer


def pill_cells(font_pal):
    """indices of the 40 x 12 START button in the font's palette (15 = transparent); font_pal: its 16 colours"""
    lum, cov = pill_rgb()
    greys = [(i, (c & 31) << 3) for i, c in enumerate(font_pal) if c != 0]
    out = np.full(lum.shape, 15, np.uint8)
    for y in range(lum.shape[0]):
        for x in range(lum.shape[1]):
            if cov[y, x] < 0.3: continue
            v = lum[y, x] * min(1, cov[y, x] * 1.25)                         # edge: blended on black
            out[y, x] = min(greys, key=lambda g: abs(g[1] - v))[0]
    return out


def title_ops(disc):
    out = []
    f = '/MODE_SEL.BIN'; d = disc.read_file(f)
    old = d[TITLE_FN - OVL:TITLE_FN - OVL + 28 * 4]
    if zlib.crc32(old) != TITLE_CRC: raise ValueError('fonction du titre inattendue : %08X' % zlib.crc32(old))
    if d[CALLER - OVL:CALLER - OVL + 8] != struct.pack('<2I', 0x0C000000 | (TITLE_FN >> 2 & 0x3FFFFFF), 0x27A40000 | CTX_SP):
        raise ValueError('appel de la fonction du titre inattendu')
    new = title_code(); assert len(new) == 28
    for k, w in enumerate(new):
        a = TITLE_FN + 4 * k; o = struct.unpack_from('<I', old, 4 * k)[0]
        if o != w: out.append(['w', f, a - OVL, o, w])
    so = TITLE_STR - OVL
    assert d[so:so + len(STR_OLD) + 1] == STR_OLD + b'\0'
    for k in range(0, len(STR_OLD), 4):
        o = struct.unpack_from('<I', d, so + k)[0]
        n = struct.unpack('<I', (STR_NEW + d[so + len(STR_OLD):so + len(STR_OLD) + 4])[k:k + 4])[0]
        if o != n: out.append(['w', f, so + k, o, n])
    f = '/TITLE/MODE_SEL.FBD'; d = disc.read_file(f); F = Fbd(d)
    blk = b''.join(d[F.off(PILL_X, PILL_Y + r):F.off(PILL_X, PILL_Y + r) + 20] for r in range(12))
    if zlib.crc32(blk) != PILL_CRC: raise ValueError('police du titre inattendue : %08X' % zlib.crc32(blk))
    pal = struct.unpack('<16H', d[F.off(*FONT_CLUT):F.off(*FONT_CLUT) + 32])
    assert pal[15] == 0 and all(((c & 31) == ((c >> 5) & 31) == ((c >> 10) & 31)) for c in pal[:15]), 'palette de la police'
    g = pill_cells(pal)
    for r in range(12): out.append(['bs', f, F.off(PILL_X, PILL_Y + r), [[1, pack4(g[r]).hex()]]])
    return out

# ---- v91: the game's other "press a button" prompts (found in every string of the executable and overlays, every
# image of the menus and races, and by playing: the title's line is v90, "Hit any Button." / "Push Any Button" ask for
# no particular button and stay)
#   - the pink PRESS START sprite (80 x 16, 4-bit, palette 864,465): Competition's stage screen ("TOUR COMPETITION /
#     ROUND n / 1st STAGE ...", the loading screen func_80014450 of the exe: record 0x800101B0, page 320,0, u 0x80 v
#     0x98, drawn at 0xE0, 0x40, its brightness pulsing 0x40..0x81; cell in EFCT_S1.FBD at 352,152) and the stage
#     results (records of SBC1 0x8008C072, SBC2 0x8008E684, OMT 0x80093A4A, COMB 0x80099CA2: page 384,256, u 0x58 v
#     0xA0; cell in the race effects EFCT_BP/FR/HP/SBC/TM.FBD at 406,416). The palette is in the effects' palette
#     block (EFCT_SBC is loaded with EFCT_S1 for the stage screen) and only these records use it (searched in every
#     file: MAIN_SEL's 0x7476 records use MAIN_SEL.FBD's own palette): it becomes a grey ramp, and both cells a big
#     START button (64 x 16, the title's pill at the height of the replaced text, bold 8 x 10 letters; big_pill_rgb)
#     in the middle of the 80 x 16 cell (same place, same pulse).
#   - the demo's "Press X Button or Start Button" (all nine race overlays, drawn by their text routine func_80094378
#     with the font slot of 0x800A3FC4 = 1: 8 x 12, 16 characters per row from ' ', VRAM 320,256 of the effects,
#     palette 992,460, a grey ramp: the very font of MODE_SEL, tinted blue by the demo): '{' '|' '}' '~' 0x7F become
#     the title's 40 x 12 START button (same cells, same crc as v90), and " X " becomes '@' '^' '`' (the arrows and
#     the circumflex, used by no text of the races), redrawn as one 12 x 12 Cross button centred on the X; the string
#     keeps its length (same centring, same blinking).
EFCT = ['/DATA/EFFECT/EFCT_%s.FBD' % k for k in ('BP', 'FR', 'HP', 'SBC', 'TM')]
PS_CELLS = [('/DATA/EFFECT/EFCT_S1.FBD', 352, 152)] + [(f, 406, 416) for f in EFCT]
PS_W, PS_H, PS_CRC = 80, 16, 0xAC82B100          # the PRESS START cell (crc32 of its 16 rows of 40 bytes, checked)
PS_CLUT, PS_PAL_CRC = (864, 465), 0x5FE2B1EF
PS_LEVELS = (20, 28, 36, 44, 52, 60, 68, 76, 84, 92, 120, 150, 180, 210, 240)   # greys of the new palette (15: transparent)
RACE_OVL = ['/BP.BIN', '/COMB.BIN', '/FREE.BIN', '/HP.BIN', '/OMT.BIN', '/SBC1.BIN', '/SBC2.BIN', '/TM.BIN', '/VS.BIN']
F1_PILL = (342, 316)                             # '{' .. 0x7F of race font 1: row 5, columns 11..15 (PILL_CRC)
F1_CROSS = [((320, 280), 0x5C39BECC), ((348, 292), 0xADEFEAF2), ((320, 304), 0xDB0A9FE3)]   # '@' '^' '`' (8 x 12 each)
F1_CLUT, F1_PAL_CRC = (992, 460), 0xAD7C6FF8
DEMO_STR = STR_OLD[:5] + b'@^`' + STR_OLD[8:18] + PILL + STR_OLD[23:]   # "Press@^`Button or {|}~\x7f Button"


GLYPHS8x10 = {'S': ['.######.', '########', '##......', '##......', '#######.', '.#######', '......##', '......##', '########', '.######.'],
              'T': ['########', '########'] + ['...##...'] * 8,
              'A': ['.######.', '########', '##....##', '##....##', '########', '########'] + ['##....##'] * 4,
              'R': ['#######.', '########', '##....##', '##....##', '########', '#######.', '##..##..', '##...##.', '##....##', '##....##']}


def big_pill_rgb(w=64, h=16):
    """w x h START button for the big prompts (bold 8 x 10 letters, 2-pixel strokes): (grey, coverage), as pill_rgb"""
    s = (np.arange(w * SS) + 0.5) / SS; t = (np.arange(h * SS) + 0.5) / SS
    X, Y = np.meshgrid(s, t)
    r = h / 2
    def capsule(rr): return np.hypot(X - np.clip(X, r, w - r), Y - r) <= rr
    outer = capsule(r - 0.1).reshape(h, SS, w, SS).mean((1, 3))
    inner = capsule(r - 1.1).reshape(h, SS, w, SS).mean((1, 3))
    yy = np.arange(h)[:, None] + 0.5
    body = np.clip(96 - (yy - 1) * 4.2, 40, 96) * np.ones((1, w))        # lighter at the top
    g = RIM[0] * (outer - inner) + body * inner
    lum = np.where(outer > 0, g / np.maximum(outer, 1e-6), 0)
    letters = np.zeros((h, w), bool); x = (w - (5 * 8 + 4 * 2)) // 2; y0 = (h - 10) // 2
    for ch in 'START':
        for rr, row in enumerate(GLYPHS8x10[ch]):
            for c, v in enumerate(row):
                if v == '#': letters[y0 + rr, x + c] = True
        x += 10
    return np.where(letters, 240, lum), outer


def start_sprite():
    """80 x 16 indices of the big START button (64 x 16, centred) in the grey palette start_palette()"""
    lum, cov = big_pill_rgb(); g = np.full((PS_H, PS_W), 15, np.uint8)
    oy, ox = (PS_H - lum.shape[0]) // 2, (PS_W - lum.shape[1]) // 2
    lev = np.array(PS_LEVELS)
    for y in range(lum.shape[0]):
        for x in range(lum.shape[1]):
            if cov[y, x] < 0.3: continue
            g[oy + y, ox + x] = int(np.argmin(np.abs(lev - lum[y, x] * min(1, cov[y, x] * 1.25))))
    return g


def start_palette(): return [rgb15((v, v, v)) for v in PS_LEVELS] + [0]


def demo_cross(font_pal):
    """24 x 12 indices (three font cells) of a 12 x 12 Cross button centred in them, in the font's greys"""
    w, h, cx, cy = 24, 12, 12, 6
    disc = _cover(lambda X, Y: np.hypot(X - cx, Y - cy) <= 6, 24)[:12]
    inner = _cover(lambda X, Y: np.hypot(X - cx, Y - cy) <= 5, 24)[:12]
    a = 2.6
    sym = _cover(lambda X, Y: np.minimum(_segdist(X, Y, cx - a, cy - a, cx + a, cy + a), _segdist(X, Y, cx - a, cy + a, cx + a, cy - a)) <= 0.8, 24)[:12]
    yy = np.arange(h)[:, None] + 0.5
    body = np.clip(100 - yy * 5, 48, 100) * np.ones((1, w))
    lum = RIM[0] * (disc - inner) + body * (inner - sym) + 248 * sym
    lum = lum / np.maximum(disc, 1e-6)
    greys = [(i, (c & 31) << 3) for i, c in enumerate(font_pal) if c != 0]
    out = np.full((h, w), 15, np.uint8)
    for y in range(h):
        for x in range(w):
            if disc[y, x] >= 0.5: out[y, x] = min(greys, key=lambda g: abs(g[1] - lum[y, x]))[0]
    return out


def cells_ops(f, F, x, y, g):
    """one 'bs' per row: the 4-bit indices g (rows of even width) at VRAM halfword x, y of the FB image F"""
    return [['bs', f, F.off(x, y + r), [[1, pack4(g[r]).hex()]]] for r in range(g.shape[0])]


def block_crc(d, F, x, y, w, h): return zlib.crc32(b''.join(d[F.off(x, y + r):F.off(x, y + r) + 2 * w] for r in range(h)))


def str_ops(f, d, old, new):
    """'w' ops turning the only copy of the string old (zero-terminated) into new (same length)"""
    k = d.find(old + b'\0'); assert k >= 0 and d.find(old + b'\0', k + 1) < 0 and len(new) == len(old), f
    nb = bytearray(d); nb[k:k + len(new)] = new; out = []
    for o in range(k & ~3, k + len(old), 4):
        a, b = struct.unpack_from('<I', d, o)[0], struct.unpack_from('<I', nb, o)[0]
        if a != b: out.append(['w', f, o, a, b])
    return out


def start_ops(disc):
    out = []; g = start_sprite(); pal = struct.pack('<16H', *start_palette())
    for f, x, y in PS_CELLS:
        d = disc.read_file(f); F = Fbd(d)
        if block_crc(d, F, x, y, PS_W // 4, PS_H) != PS_CRC:
            raise ValueError('PRESS START inattendu %s : %08X' % (f, block_crc(d, F, x, y, PS_W // 4, PS_H)))
        out += cells_ops(f, F, x, y, g)
        if f in EFCT:
            if block_crc(d, F, *PS_CLUT, 16, 1) != PS_PAL_CRC: raise ValueError('palette de PRESS START inattendue ' + f)
            out.append(['bs', f, F.off(*PS_CLUT), [[1, pal.hex()]]])
    return out


def demo_ops(disc):
    out = []
    for f in EFCT:
        d = disc.read_file(f); F = Fbd(d)
        if block_crc(d, F, *F1_PILL, 10, 12) != PILL_CRC or block_crc(d, F, *F1_CLUT, 16, 1) != F1_PAL_CRC or                 any(block_crc(d, F, x, y, 2, 12) != c for (x, y), c in F1_CROSS):
            raise ValueError('police de course inattendue ' + f)
        pal = struct.unpack('<16H', d[F.off(*F1_CLUT):F.off(*F1_CLUT) + 32])
        out += cells_ops(f, F, *F1_PILL, pill_cells(pal))
        g = demo_cross(pal)
        for k, ((x, y), _) in enumerate(F1_CROSS): out += cells_ops(f, F, x, y, g[:, 8 * k:8 * k + 8])
    for f in RACE_OVL: out += str_ops(f, disc.read_file(f), STR_OLD, DEMO_STR)
    return out


def preview(scale=8):
    """the four buttons and the hint's Cross, enlarged (PIL image), for checking by eye"""
    from PIL import Image
    ims = []
    for kind in ('tri', 'cross', 'sq', 'circ'):
        p = np.array(palette(kind)); g = cell(kind); c = p[g]
        rgb = np.stack([(c & 31) << 3, ((c >> 5) & 31) << 3, ((c >> 10) & 31) << 3], -1).astype(np.uint8)
        rgb[c == 0] = (120, 0, 120); ims.append(Image.fromarray(rgb).resize((16 * scale, 16 * scale), Image.NEAREST))
    hp = [0x7FFF, 0x0842, 0x14A5, 0x2108, 0x2D6B, 0x39CE, 0x4A52, 0x5EF7, 0x739C, 0, 0, 0, 0, 0, 0, 0]
    for i, v in zip(HINT_SYM, hint_palette()): hp[i] = v
    c = np.array(hp)[hint_cell()]
    rgb = np.stack([(c & 31) << 3, ((c >> 5) & 31) << 3, ((c >> 10) & 31) << 3], -1).astype(np.uint8)
    rgb[hint_cell() == HINT_BG] = (120, 0, 120); ims.append(Image.fromarray(rgb).resize((15 * scale, 15 * scale), Image.NEAREST))
    W = sum(i.width + 8 for i in ims); out = Image.new('RGB', (W, 16 * scale), (0, 0, 0)); x = 0
    for i in ims: out.paste(i, (x, 0)); x += i.width + 8
    return out


if __name__ == '__main__':
    import sys
    preview().save(sys.argv[1] if len(sys.argv) > 1 else 'touches_preview.png')

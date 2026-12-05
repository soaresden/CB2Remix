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

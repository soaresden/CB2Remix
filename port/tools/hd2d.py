# Textes redessinés (exe natif) : recettes des éléments 2D du jeu refaits en vectoriel.
#
# Chaque élément (titre de l'écran des modes, bandeau…) est reconnu par l'exe à son empreinte (couleurs décodées de
# ses texels, calculées sur le disque du joueur) et redessiné à la résolution de l'écran : contours d'une police libre
# (port/polices/, OFL), couleur de remplissage ligne par ligne (les bandes et dégradés du jeu), ombre / contour.
# Ce script mesure tout cela sur les éléments d'origine et écrit port/src/hd2d_recettes.c (contours des lettres déjà
# placés, en 1/32 de texel ; couleurs ; empreintes) : aucune image du jeu, seulement des nombres.
#
# Entrée : des vidages de l'exe (éléments 2D + mémoire vidéo), faits depuis le disque du joueur, par exemple :
#   cb2native.exe --headless 2800 --press ... --dump-2d 2700:modes.bin disque.chd
# Usage : python hd2d.py DOSSIER_DES_VIDAGES [--apercu dossier]
import sys, os, struct, math
import numpy as np
from ttf import Font

ICI = os.path.dirname(os.path.abspath(__file__))
POL = os.path.join(ICI, '..', 'polices')
FONTS = {'changa': 'ChangaOne-Italic.ttf'}

# (texte, police, vidage, page x, page y, profondeur, palette x, palette y, u0, v0, largeur, hauteur)
CATALOGUE = [
    ('FREE STYLE', 'changa', 'modes', 512, 256, 0, 768, 451, 0, 0, 128, 24),
    ('HALFPIPE', 'changa', 'modes', 512, 0, 0, 768, 452, 0, 176, 112, 24),
    ('BIG AIR', 'changa', 'modes', 576, 256, 0, 768, 450, 0, 96, 88, 24),
    ('2P', 'changa', 'modes', 640, 256, 0, 912, 456, 0, 112, 24, 18),
    ('1P', 'changa', 'modes', 576, 256, 0, 896, 456, 208, 48, 24, 18),
    ('MASTER', 'changa', 'modes', 512, 256, 0, 848, 456, 168, 208, 72, 24),
    ('CONTEST', 'changa', 'modes', 640, 0, 0, 832, 456, 184, 144, 72, 24),
    ('LOAD', 'changa', 'modes', 640, 256, 0, 800, 456, 48, 112, 56, 32),
    ('NEW', 'changa', 'modes', 512, 256, 0, 784, 456, 112, 208, 56, 32),
]

F = ['x', 'y', 'w', 'h', 'px', 'py', 'dp', 'cx', 'cy', 'u0', 'v0', 'u1', 'v1', 'kind', 'semi', 'raw', 'r', 'g', 'b']


def load_dump(fn):
    d = open(fn, 'rb').read(); n = struct.unpack_from('<i', d)[0]; sz = 19 * 4
    els = [dict(zip(F, struct.unpack_from('<19i', d, 4 + i * sz))) for i in range(n)]
    vr = np.frombuffer(d, dtype='<u2', count=1024 * 512, offset=4 + n * sz).reshape(512, 1024)
    return els, vr


def texel(vr, px, py, dp, cx, cy, u, v):
    u &= 255; v &= 255
    if dp == 0: w = int(vr[(py + v) & 511, (px + (u >> 2)) & 1023]); return int(vr[cy, cx + ((w >> ((u & 3) * 4)) & 15)])
    if dp == 1: w = int(vr[(py + v) & 511, (px + (u >> 1)) & 1023]); return int(vr[cy, cx + ((w >> ((u & 1) * 8)) & 255)])
    return int(vr[(py + v) & 511, (px + u) & 1023])


def decode(vr, r):
    px, py, dp, cx, cy, u0, v0, w, h = r
    return np.array([[texel(vr, px, py, dp, cx, cy, u0 + i, v0 + j) for i in range(w)] for j in range(h)], dtype=np.uint16)


def fnv(t):
    h = 2166136261
    for c in t.flatten(): h = ((h ^ int(c)) * 16777619) & 0xffffffff
    return h


def rgb(t): return np.stack([t & 31, (t >> 5) & 31, (t >> 10) & 31], -1).astype(float)


# ---------------------------------------------------------------- contours : mise en page, aplatissement, tracé
def layout(font, text, track):
    """contours (en unités de la police, y vers le bas) du texte"""
    out = []; x = 0
    for ch in text:
        g = font.cmap.get(ord(ch), 0)
        for c in font.contours(g): out.append([(x + px, -py, on) for px, py, on in c])
        x += font.advance(g) + track * font.upem
    return out


def flatten(c, steps=6):
    """contour quadratique (points sur / hors courbe) -> polygone"""
    n = len(c); pts = []
    # point de départ sur la courbe
    k0 = next((i for i in range(n) if c[i][2]), None)
    if k0 is None: c = [((c[0][0] + c[1][0]) / 2, (c[0][1] + c[1][1]) / 2, 1)] + c; n += 1; k0 = 0
    seq = c[k0:] + c[:k0] + [c[k0]]
    cur = seq[0]; pts.append(cur[:2]); ctrl = None
    for p in seq[1:]:
        if p[2]:
            if ctrl is None: pts.append(p[:2])
            else:
                for s in range(1, steps + 1):
                    t = s / steps; a = (1 - t) ** 2; b = 2 * (1 - t) * t; d = t * t
                    pts.append((a * cur[0] + b * ctrl[0] + d * p[0], a * cur[1] + b * ctrl[1] + d * p[1]))
                ctrl = None
            cur = p
        else:
            if ctrl is not None:
                mid = ((ctrl[0] + p[0]) / 2, (ctrl[1] + p[1]) / 2, 1)
                for s in range(1, steps + 1):
                    t = s / steps; a = (1 - t) ** 2; b = 2 * (1 - t) * t; d = t * t
                    pts.append((a * cur[0] + b * ctrl[0] + d * mid[0], a * cur[1] + b * ctrl[1] + d * mid[1]))
                cur = mid
            ctrl = p
    return pts


def raster(polys, W, H, ss=4):
    """couverture (0..1) des polygones (règle non nulle), W x H points, ss x ss échantillons par point"""
    acc = np.zeros((H * ss, W * ss))
    edges = []
    for P in polys:
        for i in range(len(P) - 1):
            (x0, y0), (x1, y1) = P[i], P[i + 1]
            if y0 != y1: edges.append((x0 * ss, y0 * ss, x1 * ss, y1 * ss))
    E = np.array(edges) if edges else np.zeros((0, 4))
    ys = np.arange(H * ss) + 0.5
    for j, y in enumerate(ys):
        a = (E[:, 1] <= y) & (E[:, 3] > y); b = (E[:, 3] <= y) & (E[:, 1] > y)
        m = a | b
        if not m.any(): continue
        e = E[m]; t = (y - e[:, 1]) / (e[:, 3] - e[:, 1]); xs = e[:, 0] + t * (e[:, 2] - e[:, 0])
        wd = np.where(a[m], 1, -1); o = np.argsort(xs); xs = xs[o]; wd = wd[o]
        wn = 0
        for k in range(len(xs) - 1):
            wn += wd[k]
            if wn:
                l = max(0, int(math.ceil(xs[k] - 0.5))); r = min(W * ss, int(math.ceil(xs[k + 1] - 0.5)))
                if r > l: acc[j, l:r] = 1
    return acc.reshape(H, ss, W, ss).mean((1, 3))


def place(font, text, skew, track, box):
    """polygones du texte, penchés de skew, mis dans la boîte box = (x0, y0, x1, y1) en texels"""
    cs = layout(font, text, track)
    cs = [[(x - skew * y, y, on) for x, y, on in c] for c in cs]
    polys = [flatten(c) for c in cs]
    allp = np.array([p for P in polys for p in P])
    mx, my = allp.min(0); Mx, My = allp.max(0)
    x0, y0, x1, y1 = box; sx = (x1 - x0) / (Mx - mx); sy = (y1 - y0) / (My - my)
    T = lambda x, y: (x0 + (x - mx) * sx, y0 + (y - my) * sy)
    return [[T(x, y) for x, y in P] for P in polys], [[T(x, y) + (on,) for x, y, on in c] for c in cs]


def iou(a, b): return (a & b).sum() / max(1, (a | b).sum())


def shift(m, dx, dy):
    o = np.zeros_like(m); H, W = m.shape
    o[max(0, dy):H + min(0, dy), max(0, dx):W + min(0, dx)] = m[max(0, -dy):H - max(0, dy), max(0, -dx):W - max(0, dx)]
    return o


def fit(font, text, t):
    """mesure la recette d'un élément (texels décodés t)"""
    H, W = t.shape; c = rgb(t); alpha = t != 0
    fill = alpha & (c.max(-1) > 8.5)                         # intérieur coloré (pas l'ombre sombre)
    ys, xs = np.nonzero(fill); box0 = (xs.min(), ys.min(), xs.max() + 1, ys.max() + 1)
    best = None
    for skew in (0, -0.06, -0.12, 0.06):
        for track in (-0.04, -0.02, 0, 0.02, 0.05):
            for dx0 in (-0.5, 0, 0.5):
                for dx1 in (-0.5, 0, 0.5):
                    box = (box0[0] + dx0, box0[1], box0[2] + dx1, box0[3])
                    P, _ = place(font, text, skew, track, box)
                    s = iou(raster(P, W, H) >= 0.5, fill)
                    if not best or s > best[0]: best = (s, skew, track, box)
    s, skew, track, box = best
    P, C = place(font, text, skew, track, box)
    R = raster(P, W, H) >= 0.5
    # ombre : décalage qui explique le mieux les texels sombres
    bs = None
    for dx in range(0, 3):
        for dy in range(0, 3):
            pred = R | shift(R, dx, dy)
            v = iou(pred, alpha)
            if not bs or v > bs[0]: bs = (v, dx, dy)
    dark = alpha & ~fill
    shadow = tuple(int(round(v)) for v in np.median(c[dark], 0)) if dark.any() else (0, 0, 0)
    stp = (t & 0x8000) != 0                                # bit de semi-transparence des texels
    stp_f = bool(stp[fill].mean() >= 0.5); stp_s = bool(stp[dark].mean() >= 0.5) if dark.any() else stp_f
    # couleur de remplissage, ligne par ligne (médiane des texels colorés)
    rows = []
    for j in range(H):
        m = fill[j]
        rows.append(tuple(int(round(v)) for v in np.median(c[j][m], 0)) if m.any() else None)
    for j in range(H):
        if rows[j] is None:
            k = min((k for k in range(H) if rows[k] is not None), key=lambda k: abs(k - j)); rows[j] = rows[k]
    return dict(score=s, ombre_score=bs[0], skew=skew, track=track, box=box, contours=C, sdx=bs[1], sdy=bs[2], shadow=shadow, rows=rows, stp_f=stp_f, stp_s=stp_s)


def c15(c, stp=False):
    v = c[0] | c[1] << 5 | c[2] << 10
    return v | 0x8000 if stp or not v else v


def main():
    dump_dir = sys.argv[1]; apercu = sys.argv[sys.argv.index('--apercu') + 1] if '--apercu' in sys.argv else None
    fonts = {k: Font(os.path.join(POL, v)) for k, v in FONTS.items()}
    dumps = {}
    recs = []
    for e in CATALOGUE:
        text, fk, dn = e[:3]
        if dn not in dumps: dumps[dn] = load_dump(os.path.join(dump_dir, dn + '.bin'))
        els, vr = dumps[dn]
        if e[3] is None:                                    # élément cherché : celui dont le texte s'ajuste le mieux
            continue
        r = e[3:]
        t = decode(vr, r)
        R = fit(fonts[fk], text, t)
        R.update(text=text, font=fk, w=r[7], h=r[8], sum=fnv(t))
        print('%-12s recouvrement %.3f  avec ombre %.3f  penche %.2f  espace %.2f  ombre (%d,%d)' % (text, R['score'], R['ombre_score'], R['skew'], R['track'], R['sdx'], R['sdy']))
        recs.append(R)
    write_c(recs, os.path.join(ICI, '..', 'src', 'hd2d_recettes.c'))


def write_c(recs, path):
    L = ['/* Généré par port/tools/hd2d.py : textes du jeu redessinés en vectoriel (contours de polices libres, port/polices).',
         ' * Empreintes, couleurs et positions mesurées sur le disque du joueur ; aucune image du jeu. */',
         '#include "hd2d.h"', '']
    for i, R in enumerate(recs):
        pts = []; cnt = []
        for c in R['contours']:
            cnt.append(len(c))
            for x, y, on in c: pts += [int(round(x * 32)) * 2 + (1 if on else 0), int(round(y * 32))]
        L.append('static const short p%d[] = { %s };' % (i, ', '.join(map(str, pts))))
        L.append('static const unsigned short n%d[] = { %s };' % (i, ', '.join(map(str, cnt))))
        L.append('static const unsigned short r%d[] = { %s };' % (i, ', '.join('0x%04x' % c15(c, R['stp_f']) for c in R['rows'])))
    L.append('')
    L.append('const Hd2dRecette hd2d_recettes[] = {')
    for i, R in enumerate(recs):
        L.append('    { 0x%08xu, %d, %d, p%d, n%d, %d, r%d, 0x%04x, %d, %d },   /* %s */' % (
            R['sum'], R['w'], R['h'], i, i, len(R['contours']), i, c15(R['shadow'], R['stp_s']), R['sdx'], R['sdy'], R['text']))
    L.append('};')
    L.append('const int hd2d_nrecettes = %d;' % len(recs))
    open(path, 'w', encoding='utf-8', newline='\n').write('\n'.join(L) + '\n')
    print(path, len(recs), 'recettes')


if __name__ == '__main__':
    main()

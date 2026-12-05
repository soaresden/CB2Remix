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
# Usage : python hd2d.py DOSSIER_DES_VIDAGES (tous les .bin du dossier sont parcourus)
import sys, os, struct, math
import numpy as np
from ttf import Font

NL = chr(10)
ICI = os.path.dirname(os.path.abspath(__file__))
POL = os.path.join(ICI, '..', 'polices')
FONTS = {'changa': 'ChangaOne-Italic.ttf', 'marker': 'PermanentMarker-Regular.ttf', 'tinos': 'Tinos-Bold.ttf', 'anton': 'Anton-Regular.ttf', 'caveat': 'CaveatBrush-Regular.ttf', 'archivo': 'ArchivoBlack-Regular.ttf'}

# (texte, police, endroit dans la mémoire vidéo : page x, page y, profondeur, palette x, palette y, u0, v0, largeur,
#  hauteur ; empreinte attendue, ou None : toutes les variantes trouvées à cet endroit dont le texte s'ajuste)
CATALOGUE = [
    ('FREE STYLE', 'changa', (512, 256, 0, 768, 451, 0, 0, 128, 24), None),
    ('HALFPIPE', 'changa', (512, 0, 0, 768, 452, 0, 176, 112, 24), None),
    ('BIG AIR', 'changa', (576, 256, 0, 768, 450, 0, 96, 88, 24), None),
    ('2P', 'changa', (640, 256, 0, 912, 456, 0, 112, 24, 18), None),
    ('1P', 'changa', (576, 256, 0, 896, 456, 208, 48, 24, 18), None),
    ('MASTER', 'changa', (512, 256, 0, 848, 456, 168, 208, 72, 24), None),
    ('CONTEST', 'changa', (640, 0, 0, 832, 456, 184, 144, 72, 24), None),
    ('COMPETITION', 'changa', (640, 0, 0, 768, 449, 0, 0, 152, 24), None),
    ('LOAD', 'changa', (640, 256, 0, 800, 456, 48, 112, 56, 32), None),
    ('NEW', 'changa', (512, 256, 0, 784, 456, 112, 208, 56, 32), None),
    ('T', 'marker', (320, 0, 0, 768, 466, 0, 0, 24, 24), 0xf34f1f77),
    ('O', 'marker', (320, 0, 0, 768, 466, 24, 0, 24, 24), 0x7dbbaa6f),
    ('U', 'marker', (320, 0, 0, 768, 466, 48, 0, 24, 24), 0xd86a9f7a),
    ('R', 'marker', (320, 0, 0, 768, 466, 48, 0, 24, 24), 0x3815a75c),
    ('C', 'marker', (320, 0, 0, 768, 466, 96, 0, 24, 24), 0xedc3a33a),
    ('M', 'marker', (320, 0, 0, 768, 466, 120, 0, 24, 24), 0xe4d09a35),
    ('P', 'marker', (320, 0, 0, 768, 466, 144, 0, 24, 24), 0x44d0f7d6),
    ('E', 'marker', (320, 0, 0, 768, 466, 0, 24, 24, 24), 0x3411e776),
    ('I', 'marker', (320, 0, 0, 768, 466, 24, 24, 24, 24), 0x2582e8cc),
    ('N', 'marker', (320, 0, 0, 768, 466, 24, 24, 24, 24), 0x329a6e1c),
    ('R', 'marker', (320, 0, 0, 784, 466, 168, 0, 16, 24), 0x32c82793),
    ('O', 'marker', (320, 0, 0, 784, 466, 184, 0, 16, 24), 0xb521c42d),
    ('U', 'marker', (320, 0, 0, 784, 466, 200, 0, 16, 24), 0x952edd88),
    ('N', 'marker', (320, 0, 0, 784, 466, 216, 0, 16, 24), 0x00a71f07),
    ('D', 'marker', (320, 0, 0, 784, 466, 232, 0, 16, 24), 0xbd4ccb27),
    ('1st STAGE', 'marker', (320, 0, 0, 816, 466, 0, 72, 72, 16), 0xde321a10),
    ('BIG AIR', 'marker', (320, 0, 0, 832, 466, 0, 88, 100, 16), 0xed01aca0),
    ('2nd STAGE', 'marker', (320, 0, 0, 848, 466, 72, 72, 72, 16), 0x517127f3),
    ('PRESS START', 'marker', (320, 0, 0, 864, 465, 128, 152, 80, 16), 0x18b96f50),
    ('BOARDER CROSS', 'marker', (320, 0, 0, 864, 466, 0, 104, 100, 16), 0xa659dc57),
    ('FREE', 'marker', (320, 0, 0, 880, 463, 0, 112, 32, 16), 0xdf47ddde),
    ('ALL', 'marker', (320, 0, 0, 880, 463, 64, 112, 32, 16), 0x72d8543b),
    ('1stTRY', 'marker', (320, 0, 0, 880, 466, 168, 24, 64, 24), 0x93426fab),
    ('2ndTRY', 'marker', (320, 0, 0, 880, 466, 160, 48, 72, 24), 0x5ddd5e97),
    ('COMP CLEAR POINTS', 'marker', (320, 0, 0, 896, 466, 100, 88, 120, 16), 0xf51c30c8),
    ('YOUR POINTS', 'marker', (320, 0, 0, 912, 466, 144, 72, 80, 16), 0x30414bb8),
    ('START RANK', 'marker', (320, 0, 0, 928, 466, 100, 104, 80, 16), 0x1f52f663),
    ('JACKET', 'marker', (320, 0, 0, 944, 463, 0, 144, 49, 17), 0xac285a7a),
    ('PANTS', 'marker', (320, 0, 0, 944, 463, 48, 144, 49, 17), 0xeadd649a),
    ('SPEED', 'marker', (320, 0, 0, 944, 466, 180, 104, 40, 16), 0xf89927bf),
    ('SPIN', 'marker', (320, 0, 0, 944, 466, 0, 120, 40, 16), 0xc720705c),
    ('FAKIE', 'marker', (320, 0, 0, 944, 466, 40, 120, 40, 16), 0x98ae99e2),
    ('GRAB', 'marker', (320, 0, 0, 944, 466, 80, 120, 40, 16), 0x0764ab11),
    ('DISTANCE', 'marker', (320, 0, 0, 944, 466, 120, 120, 40, 16), 0x5c26312f),
    ('LANDING', 'marker', (320, 0, 0, 944, 466, 160, 120, 40, 16), 0xaf67ce28),
    ('2nd STAGE RESULT', 'marker', (320, 256, 0, 768, 465, 0, 176, 128, 16), 0x28b6219c),
    ('FAKIE', 'marker', (320, 256, 0, 832, 464, 128, 144, 40, 12), 0x8e504223),
    ('POINT', 'marker', (320, 256, 0, 848, 465, 128, 160, 32, 12), 0x2d96a7d7),
    ('BOARD', 'marker', (320, 256, 0, 848, 465, 80, 192, 40, 12), 0x1b5d8035),
    ('2ndTRY', 'marker', (320, 256, 0, 848, 465, 120, 192, 40, 12), 0x24e0950b),
    ('TIMELAG', 'marker', (320, 256, 0, 848, 465, 160, 192, 40, 12), 0x85e7dd8d),
    ('IRIN', 'marker', (320, 256, 0, 880, 465, 200, 192, 40, 12), 0xf2ec2a47),
    ('1st STAGE RESULT', 'marker', (320, 256, 0, 1008, 464, 0, 160, 128, 16), 0xe5cf55cf),
    ('ROUND', 'marker', (384, 256, 0, 784, 465, 192, 36, 48, 16), 0x4b9d2cce),
    ('CLEAR RANK', 'marker', (384, 256, 0, 816, 461, 0, 96, 80, 16), 0xc3f73b84),
    ('1stTRY', 'marker', (384, 256, 0, 816, 465, 192, 52, 48, 16), 0x791a8bf8),
    ('2ndTRY', 'marker', (384, 256, 0, 832, 465, 192, 68, 48, 16), 0x99e1ec85),
    ('TIME', 'marker', (384, 256, 0, 848, 460, 80, 48, 32, 12), 0xf1c3f211),
    ('RANK', 'marker', (384, 256, 0, 848, 465, 192, 0, 32, 12), 0x74ec8553),
    ('BOARDER', 'marker', (384, 256, 0, 848, 465, 224, 0, 32, 12), 0x44095682),
    ('1stTRY', 'marker', (384, 256, 0, 848, 465, 192, 12, 32, 12), 0x71baf7cb),
    ('TOTAL', 'marker', (384, 256, 0, 848, 465, 224, 12, 32, 12), 0x021fb257),
    ('TIME', 'marker', (384, 256, 0, 848, 465, 192, 112, 24, 12), 0x5d8e541d),
    ('JICCHI', 'marker', (384, 256, 0, 880, 465, 192, 24, 48, 12), 0x7d002468),
    ('JIN', 'marker', (384, 256, 0, 880, 465, 192, 100, 24, 12), 0xeba2b142),
    ('NICK', 'marker', (384, 256, 0, 880, 465, 168, 160, 40, 12), 0xcb77425e),
    ('YAGGI', 'marker', (384, 256, 0, 880, 465, 208, 160, 40, 12), 0xdba17c73),
    ('KELLY', 'marker', (384, 256, 0, 880, 465, 0, 176, 48, 12), 0xbb002839),
    ('CINDY', 'marker', (384, 256, 0, 880, 465, 48, 176, 40, 12), 0x91b43993),
    ('BOSS', 'marker', (384, 256, 0, 880, 465, 88, 176, 40, 12), 0x29352bd1),
    ('RECORD', 'marker', (384, 256, 0, 944, 460, 144, 0, 48, 12), 0x9d59b943),
    ('HALFPIPE', 'changa', (512, 0, 0, 768, 452, 0, 176, 112, 24), 0x6e6dc0ae),
    ('FREE STYLE', 'changa', (512, 256, 0, 768, 451, 0, 0, 128, 24), 0xed9a08a6),
    ('NEW', 'changa', (512, 256, 0, 784, 456, 112, 208, 56, 32), 0x0a6449e5),
    ('MASTER', 'changa', (512, 256, 0, 848, 456, 168, 208, 72, 24), 0xb469dbb4),
    ('BIG AIR', 'changa', (576, 256, 0, 768, 450, 0, 96, 88, 24), 0x9c7ece2a),
    ('1P', 'changa', (576, 256, 0, 896, 456, 208, 48, 24, 18), 0xae6df7a4),
    ('COMPETITION', 'changa', (640, 0, 0, 768, 449, 0, 0, 152, 24), 0x6697afca),
    ('CONTEST', 'changa', (640, 0, 0, 832, 456, 184, 144, 72, 24), 0xa60884f6),
    ('LOAD', 'changa', (640, 256, 0, 800, 456, 48, 112, 56, 32), 0xd02a8701),
    ('2P', 'changa', (640, 256, 0, 912, 456, 0, 112, 24, 18), 0x1ee1aeef),
    ('C', 'tinos', (704, 256, 0, 976, 457, 48, 0, 24, 24), 0x569bec92),
    ('E', 'tinos', (704, 256, 0, 976, 457, 96, 0, 24, 24), 0x24e65c6a),
    ('I', 'tinos', (704, 256, 0, 976, 457, 192, 0, 24, 24), 0xad4bdb88),
    ('M', 'tinos', (704, 256, 0, 976, 457, 48, 24, 24, 24), 0xe98e9be3),
    ('N', 'tinos', (704, 256, 0, 976, 457, 72, 24, 24, 24), 0xd11e0b10),
    ('O', 'tinos', (704, 256, 0, 976, 457, 96, 24, 24, 24), 0x92c00acb),
    ('P', 'tinos', (704, 256, 0, 976, 457, 120, 24, 24, 24), 0x45ff81d8),
    ('T', 'tinos', (704, 256, 0, 976, 457, 216, 24, 24, 24), 0x7b7536ea),
    ('0', 'changa', (320, 256, 0, 816, 460, 0, 208, 24, 24), 0xd292b7c3),
    ('1', 'changa', (320, 256, 0, 816, 460, 24, 208, 24, 24), 0x6b4f8b9c),
    ('2', 'changa', (320, 256, 0, 816, 460, 48, 208, 24, 24), 0x41007154),
    ('3', 'changa', (320, 256, 0, 816, 460, 72, 208, 24, 24), 0xb8f48b39),
    ('4', 'changa', (320, 256, 0, 816, 460, 96, 208, 24, 24), 0x407b0ed6),
    ('5', 'changa', (320, 256, 0, 816, 460, 120, 208, 24, 24), 0x8dde6a87),
    ('6', 'changa', (320, 256, 0, 816, 460, 144, 208, 24, 24), 0x92798194),
    ('7', 'changa', (320, 256, 0, 816, 460, 168, 208, 24, 24), 0x164bc85d),
    ('8', 'changa', (320, 256, 0, 816, 460, 192, 208, 24, 24), 0xab4ad9a1),
    ('9', 'changa', (320, 256, 0, 816, 460, 216, 208, 24, 24), 0x4d5893c3),
]

# HUD des épreuves (Big Air : tableau des points ; courses : chiffres et petite police). ATLAS : glyphe d'une planche de
# caractères ; il suffit que la planche (page + palette) soit utilisée dans un vidage, le glyphe lui-même peut n'y
# apparaître dans aucun élément.
ATLAS = -1
CATALOGUE += [
    ('SPEED', 'marker', (320, 0, 0, 944, 466, 180, 104, 40, 16), None),
    ('SPIN', 'marker', (320, 0, 0, 944, 466, 0, 120, 40, 16), None),
    ('FAKIE', 'marker', (320, 0, 0, 944, 466, 40, 120, 40, 16), None),
    ('GRAB', 'marker', (320, 0, 0, 944, 466, 80, 120, 40, 16), None),
    ('DISTANCE', 'marker', (320, 0, 0, 944, 466, 120, 120, 40, 16), None),
    ('LANDING', 'marker', (320, 0, 0, 944, 466, 160, 120, 40, 16), None),
    ('Pts', 'marker', (320, 256, 0, 976, 465, 240, 144, 16, 12), None),
    ('pts', 'marker', (320, 0, 0, 896, 465, 232, 24, 24, 12), None),
]
CATALOGUE += [(str(k), 'changa', (384, 256, 0, 800, 460, 128 + 12 * k, 176, 12, 16), ATLAS) for k in range(10)]
# HUD des courses : chrono et vitesse (chiffres penchés 8 x 16), km/h, TIME, place (1st .. 8TH)
CATALOGUE += [(str(k), 'changa', (384, 256, 0, 864, 461, 80 + 8 * k, 60, 8, 16), ATLAS) for k in range(10)]
CATALOGUE += [('km|/|h', ('changa', 'changa', 'changa'), (320, 256, 0, 784, 460, 168, 144, 24, 16), None),
              ('/|8', ('changa', 'caveat'), (320, 256, 0, 880, 460, 224, 144, 16, 16), None),
              ('TIME', 'changa', (384, 256, 0, 848, 460, 80, 48, 32, 12), None)]
# place : gros chiffre au pinceau (Caveat Brush, OFL : trait fin, boucles ouvertes ; Kalam croise le 8, Permanent Marker trop gras) + petit suffixe penché (Changa One),
# ajustés chacun dans sa partie de la case
CATALOGUE += [(t, ('caveat', 'changa'), (320, 256, 0, 864, 460, 24 * k, 232, 25, 24), ATLAS)
              for k, t in enumerate(['1|st', '2|nd', '3|rd', '4|TH', '5|TH', '6|TH', '7|TH', '8|TH'])]
# étiquettes du chrono (24 x 8 texels, lettres étroites et grasses : Anton)
CATALOGUE += [(t, 'anton', (384, 256, 0, 960, 460, u, v, 24, 8), None)
              for t, u, v in [('TOTAL', 168, 36), ('SECT1', 168, 44), ('SECT2', 168, 52), ('SECT3', 112, 52)]]
# petite police manuscrite (planche ASCII 16 x 8 x 12, à partir de l'espace) : chiffres, ponctuation utile, majuscules
CATALOGUE += [(ch, 'marker', (320, 256, 0, 992, 460, (ord(ch) % 16) * 8, (ord(ch) - 32) // 16 * 12, 8, 12), ATLAS)
              for ch in ':.-/!?' + 'ABCDEFGHIJKLMNOPQRSTUVWXYZ']
# police système du jeu (planche ASCII 16 x 6 de cases 8 x 8, blanc gras cerné de noir : temps des secteurs, menus) :
# Archivo Black (OFL), la plus proche au remplissage et à la silhouette parmi 9 polices grasses essayées
# (l'apostrophe du jeu, signe des minutes, a la forme d'une virgule : effilée vers le bas ; 92 : un ¥ à la place de
# la barre inverse)
CATALOGUE += [(',' if k == 39 else chr(k), 'archivo', (320, 256, 0, 768, 460, (k - 32) % 16 * 8, 80 + (k - 32) // 16 * 8, 8, 8), ATLAS)
              for k in range(33, 127) if k != 92]
# ses chiffres : penchés, ronds (Changa One ; le 0 de Permanent Marker fait une goutte)
CATALOGUE += [(ch, 'changa', (320, 256, 0, 992, 460, (ord(ch) % 16) * 8, (ord(ch) - 32) // 16 * 12, 8, 12), ATLAS) for ch in '0123456789']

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


def dilate(m, r):
    if r <= 0: return m.copy()
    o = m.copy(); R = int(math.ceil(r))
    for dy in range(-R, R + 1):
        for dx in range(-R, R + 1):
            if dx * dx + dy * dy <= r * r: o |= shift(m, dx, dy)
    return o


def effects(P, W, H, ro, dx, dy, wg=0):
    """silhouette (texels) : remplissage + contour de rayon ro + ombre décalée de (dx, dy), calculés 4 fois plus fin"""
    Q = [[(x * 4, y * 4) for x, y in p] for p in P]
    f = raster(Q, W * 4, H * 4, 2) >= 0.5
    if wg < 0: f = ~dilate(~f, -wg * 4)
    elif wg > 0: f = dilate(f, wg * 4)
    d = dilate(f, ro * 4); d = d | shift(d, dx * 4, dy * 4)
    return d.reshape(H, 4, W, 4).mean((1, 3)) >= 0.5


def row_color(cj, m):
    """couleur de remplissage d'une ligne de texels : médiane des pixels du remplissage ; sur un trait fin (1 ou 2
    texels : apostrophe, haut du 1) le plus clair, car le pinceau du jeu y a laissé des demi-teintes"""
    if not m.any(): return None
    v = cj[m]
    if len(v) <= 2: v = v[[int(np.argmax(v.sum(1)))]]
    return tuple(int(round(x)) for x in np.median(v, 0))


def split_fill(c, alpha):
    """remplissage = pixels clairs ; le contour / l'ombre (sombres, même rouges : luminance) n'en font pas partie.
    Seuil d'Otsu sur la luminance des pixels opaques ; s'il n'y a pas deux groupes nets : canal le plus fort > 8,5."""
    old = alpha & (c.max(-1) > 8.5)
    lum = c @ np.array([0.30, 0.59, 0.11])
    v = np.sort(lum[alpha])
    if len(v) < 8: return old
    best = None
    for k in range(1, len(v)):
        if v[k] == v[k - 1]: continue
        a, b = v[:k], v[k:]
        w = len(a) * len(b) * (a.mean() - b.mean()) ** 2
        if not best or w > best[0]: best = (w, (v[k - 1] + v[k]) / 2, a.mean(), b.mean())
    if not best or best[3] < 2 * max(best[2], 0.5): return old
    fill = alpha & (lum > best[1])
    return fill if fill.sum() >= 4 else old


def fit(font, text, t):
    """mesure la recette d'un élément (texels décodés t)"""
    H, W = t.shape; c = rgb(t); alpha = t != 0
    fill = split_fill(c, alpha)                              # intérieur (pas le contour ni l'ombre, clairs ou sombres)
    if fill.sum() < 4: return None
    ys, xs = np.nonzero(fill); box0 = (xs.min(), ys.min(), xs.max() + 1, ys.max() + 1)
    if '|' in text: return fit_multi(font, text, t, c, alpha, fill)
    best = None
    tracks = (0,) if len(text) == 1 else (-0.04, -0.02, 0, 0.02, 0.05)
    for skew in (0, -0.06, -0.12, 0.06):
        for track in tracks:
            for dx0 in (-0.5, 0, 0.5):
                for dx1 in (-0.5, 0, 0.5):
                    box = (box0[0] + dx0, box0[1], box0[2] + dx1, box0[3])
                    P, _ = place(font, text, skew, track, box)
                    s = iou(raster(P, W, H) >= 0.5, fill)
                    if not best or s > best[0]: best = (s, skew, track, box)
    s, skew, track, box = best
    P, C = place(font, text, skew, track, box)
    wg = 0
    Q = [[(x * 4, y * 4) for x, y in p] for p in P]
    f4 = raster(Q, W * 4, H * 4, 2) >= 0.5
    for g in ():                                            # graisse : essayée, déforme (BIG AIR) ; gardée à 0
        m = ~dilate(~f4, -g * 4) if g < 0 else dilate(f4, g * 4)
        v = iou(m.reshape(H, 4, W, 4).mean((1, 3)) >= 0.5, fill)
        if v > s + 0.01: s, wg = v, g
    dark = alpha & ~fill
    bs = (iou(fill, alpha), 0, 0, 0)
    if dark.sum() >= 3:
        for ro in (0, 0.5, 1.0, 1.5):
            for dx in range(0, 3):
                for dy in range(0, 3):
                    v = iou(effects(P, W, H, ro, dx, dy, wg), alpha)
                    if v > bs[0] + 1e-9: bs = (v, ro, dx, dy)
    # rien de coupé : si le remplissage touche le bord de la case (planches de caractères serrées), le glyphe est
    # replacé un peu en retrait pour que contour et ombre tiennent entiers dans la case
    ro, sdx, sdy = bs[1], bs[2], bs[3]
    m = max(ro, 0.5 if dark.sum() >= 3 else 0)
    x0, y0, x1, y1 = box
    nb = (max(x0, m), max(y0, m), min(x1, W - m - sdx), min(y1, H - m - sdy))
    if nb != tuple(box) and nb[2] - nb[0] > 1 and nb[3] - nb[1] > 1:
        box = nb; P, C = place(font, text, skew, track, box)
    C = contain(C, W, H, ro, sdx, sdy)
    shadow = tuple(int(round(v)) for v in np.median(c[dark], 0)) if dark.any() else (0, 0, 0)
    stp = (t & 0x8000) != 0
    stp_f = bool(stp[fill].mean() >= 0.5); stp_s = bool(stp[dark].mean() >= 0.5) if dark.any() else stp_f
    rows = [row_color(c[j], fill[j]) for j in range(H)]
    if fill.sum() <= 8:                                       # signe minuscule (apostrophe) : tout en sa couleur la plus
        rows = [tuple(int(v) for v in c[fill][int(np.argmax(c[fill].sum(1)))]) if r else None for r in rows]   # claire
    for j in range(H):
        if rows[j] is None:
            k = min((k for k in range(H) if rows[k] is not None), key=lambda k: abs(k - j)); rows[j] = rows[k]
    if H >= 3:                                                # dégradé : lignes lissées [1 2 1] (le jeu alterne des bandes)
        R0 = [np.array(r, float) for r in rows]
        rows = [tuple(int(round(v)) for v in (R0[max(0, j - 1)] + 2 * R0[j] + R0[min(H - 1, j + 1)]) / 4) for j in range(H)]
    return dict(score=s, ombre_score=bs[0], skew=skew, track=track, box=box, contours=C, orad=bs[1], sdx=bs[2], sdy=bs[3],
                shadow=shadow, rows=rows, stp_f=stp_f, stp_s=stp_s, wg=wg)


def components(m):
    """composantes connexes (4-voisins) d'un masque : liste de masques, la plus grande d'abord"""
    H, W = m.shape; lab = np.zeros((H, W), int); n = 0; out = []
    for y0 in range(H):
        for x0 in range(W):
            if not m[y0, x0] or lab[y0, x0]: continue
            n += 1; st = [(y0, x0)]; lab[y0, x0] = n
            while st:
                y, x = st.pop()
                for yy, xx in ((y + 1, x), (y - 1, x), (y, x + 1), (y, x - 1)):
                    if 0 <= yy < H and 0 <= xx < W and m[yy, xx] and not lab[yy, xx]: lab[yy, xx] = n; st.append((yy, xx))
            out.append(lab == n)
    return sorted(out, key=lambda k: -k.sum())


# découpe explicite des morceaux (texel x, y -> numéro du morceau) quand la règle « suffixe en bas à droite » ne va pas :
# km/h (« km » à gauche, « /h » le long de la grande barre), /8 (barre, puis le petit 8 en haut à droite)
def _kmh(x, y):
    d = x + 0.5 + 0.5 * y                                   # distance le long des traits penchés à 1/2
    return 0 if d < 19.25 else 1 if d < 22.25 else 2


SPLITS = {'km|/|h': _kmh, '/|8': lambda x, y: 1 if x + 0.5 >= 11.0 - 0.5 * y else 0}
# morceaux de couleurs différentes : un calque (une recette) par morceau, même empreinte ; le moteur les superpose
LAYERED = {'/|8'}


def contain(C, W, H, ro, sdx, sdy, m=0.15):
    """rien de coupé : contours ramenés (homothétie, même centre) pour que remplissage + contour + ombre tiennent dans la
    case W x H (le rendu ne dessine rien hors de l'élément)"""
    pts = np.array([p for c in C for p in flatten(c)])
    mx, my = pts.min(0); Mx, My = pts.max(0)
    lo_x, lo_y, hi_x, hi_y = ro + m, ro + m, W - ro - sdx - m, H - ro - sdy - m
    if mx >= lo_x and my >= lo_y and Mx <= hi_x and My <= hi_y: return C
    sx = min(1.0, (hi_x - lo_x) / max(1e-6, Mx - mx)); sy = min(1.0, (hi_y - lo_y) / max(1e-6, My - my))
    nx0 = min(max(mx, lo_x), hi_x - (Mx - mx) * sx); ny0 = min(max(my, lo_y), hi_y - (My - my) * sy)
    return [[(nx0 + (x - mx) * sx, ny0 + (y - my) * sy, on) for x, y, on in c] for c in C]


def fit_multi(font, text, t, c, alpha, fill):
    """texte en morceaux de tailles différentes (« 8|TH » : gros chiffre + petit suffixe) : le 1er morceau va dans la plus
    grande tache du remplissage, le reste dans les autres taches ; chacun est ajusté dans sa propre boîte"""
    H, W = t.shape; segs = text.split('|'); fl = font if isinstance(font, (list, tuple)) else [font] * len(segs)
    comp = components(fill)
    # une colonne au bord de la case (bout de la case voisine sur une planche serrée) n'est pas une lettre : écartée
    edge = [m for m in comp if np.nonzero(m)[1].max() - np.nonzero(m)[1].min() < 1 and np.nonzero(m)[1].min() in (0, W - 1)]
    for m in edge: fill = fill & ~m; alpha = alpha & ~m
    comp = [m for m in comp if not any(m is e for e in edge)]
    if len(comp) < 1: return None
    # coupe : à droite, les colonnes dont le haut du remplissage reste dans le bas de la case (zone du suffixe) ;
    # le gros morceau prend tout le reste
    if text in SPLITS:
        lab = np.array([[SPLITS[text](x, y) for x in range(W)] for y in range(H)])
        masks = [fill & (lab == k) for k in range(len(segs))]
        if any(m.sum() < 3 for m in masks): return None
    else:
        top = [np.nonzero(fill[:, x])[0].min() if fill[:, x].any() else H for x in range(W)]
        zone = H - int(round(H * 0.42)); xc = W
        while xc > 0 and top[xc - 1] >= zone: xc -= 1
        suf = fill.copy(); suf[:, :xc] = False
        if suf.sum() < 4 or (fill & ~suf).sum() < 4: return None
        masks = [fill & ~suf, suf]
    P = []; C = []; segs_pc = []
    for seg, f, m in zip(segs, fl, masks):
        ys, xs = np.nonzero(m); b0 = (xs.min(), ys.min(), xs.max() + 1, ys.max() + 1); best = None
        tracks = (0,) if len(seg) == 1 else (-0.04, 0, 0.05)
        for skew in (0, -0.06, -0.12, 0.06, -0.2, 0.2, 0.35, 0.5):
            for track in tracks:
                for dx0 in (-0.5, 0, 0.5):
                    for dx1 in (-0.5, 0, 0.5):
                        for dy0 in (-0.5, 0):
                            box = (b0[0] + dx0, b0[1] + dy0, b0[2] + dx1, b0[3])
                            Pp, _ = place(f, seg, skew, track, box)
                            v = iou(raster(Pp, W, H) >= 0.5, m)
                            if not best or v > best[0]: best = (v, skew, track, box)
        Pp, Cc = place(f, seg, best[1], best[2], best[3]); P += Pp; C += Cc; segs_pc.append((Pp, Cc))
    if text in LAYERED:
        lab = np.array([[SPLITS[text](x, y) for x in range(W)] for y in range(H)])
        out = []
        for k, (Pp, Cc) in enumerate(segs_pc):
            R = finish(Pp, Cc, t, c, alpha & (lab == k), masks[k], masks[k])
            if R: out.append(R)
        if len(out) != len(segs_pc): return None
        sc = iou(raster(P, W, H) >= 0.5, fill)
        return dict(out[0], score=sc, ombre_score=min(r['ombre_score'] for r in out), layers=out)
    return finish(P, C, t, c, alpha, fill, masks[0])


def finish(P, C, t, c, alpha, fill, big):
    """graisse, contour, ombre, couleurs d'un dessin déjà placé (contours C, polygones P)"""
    H, W = t.shape
    # graisse et contour choisis ensemble : remplissage + silhouette (trous compris : les boucles du 8 restent ouvertes)
    Q = [[(x * 4, y * 4) for x, y in p] for p in P]
    f4 = raster(Q, W * 4, H * 4, 2) >= 0.5
    dark = alpha & ~fill; best = None
    for g in (0, -0.25, -0.5, -0.75):                       # traits plus fins (police plus grasse que le pinceau du jeu)
        m = ~dilate(~f4, -g * 4) if g else f4
        sf = iou(m.reshape(H, 4, W, 4).mean((1, 3)) >= 0.5, fill)
        bs = (iou(fill, alpha), 0, 0, 0)
        if dark.sum() >= 3:
            for ro in (0, 0.5, 1.0, 1.5):
                for dx in range(0, 3):
                    for dy in range(0, 3):
                        v = iou(effects(P, W, H, ro, dx, dy, g), alpha)
                        if v > bs[0] + 1e-9: bs = (v, ro, dx, dy)
        if not best or sf + bs[0] > best[0] + 0.005: best = (sf + bs[0], sf, g, bs)
    _, s, wg, bs = best
    C = contain(C, W, H, bs[1] + max(0, wg), bs[2], bs[3])
    shadow = tuple(int(round(v)) for v in np.median(c[dark], 0)) if dark.any() else (0, 0, 0)
    stp = (t & 0x8000) != 0
    stp_f = bool(stp[fill].mean() >= 0.5); stp_s = bool(stp[dark].mean() >= 0.5) if dark.any() else stp_f
    rows = [row_color(c[j], fill[j] & big[j] if (fill[j] & big[j]).any() else fill[j]) for j in range(H)]   # couleur de la ligne : celle du gros morceau s'il y en a
    for j in range(H):
        if rows[j] is None:
            k = min((k for k in range(H) if rows[k] is not None), key=lambda k: abs(k - j)); rows[j] = rows[k]
    if H >= 3:
        R0 = [np.array(r, float) for r in rows]
        rows = [tuple(int(round(v)) for v in (R0[max(0, j - 1)] + 2 * R0[j] + R0[min(H - 1, j + 1)]) / 4) for j in range(H)]
    return dict(score=s, ombre_score=bs[0], skew=0, track=0, box=None, contours=C, orad=bs[1], sdx=bs[2], sdy=bs[3],
                shadow=shadow, rows=rows, stp_f=stp_f, stp_s=stp_s, wg=wg)


def c15(c, stp=False):
    v = c[0] | c[1] << 5 | c[2] << 10
    return v | 0x8000 if stp or not v else v


def main():
    import glob
    dump_dir = sys.argv[1]
    fonts = {k: Font(os.path.join(POL, v)) for k, v in FONTS.items()}
    dumps = [load_dump(f) for f in sorted(glob.glob(os.path.join(dump_dir, '*.bin')))]
    print(len(dumps), 'vidages')
    recs = []; seen = set()
    for text, fk, r, want in CATALOGUE:
        r = tuple(r); found = {}
        for els, vr in dumps:
            ok = want == ATLAS and any((e['px'], e['py'], e['dp'], e['cx'], e['cy']) == r[:5] for e in els) or any(min(e['u0'], e['u1']) == r[5] and min(e['v0'], e['v1']) == r[6] and abs(e['u1'] - e['u0']) + 1 == r[7]
                     and abs(e['v1'] - e['v0']) + 1 == r[8] and (e['px'], e['py'], e['dp'], e['cx'], e['cy']) == r[:5] for e in els)
            if not ok: continue
            t = decode(vr, r); h = fnv(t)
            if want is not None and want != ATLAS and h != want: continue
            if not (t != 0).any(): continue
            if h not in found: found[h] = t
        for h, t in found.items():
            if (h, r[7], r[8]) in seen: continue
            R = fit([fonts[k] for k in fk] if isinstance(fk, tuple) else fonts[fk], text, t)
            if not R or R['score'] < 0.45:
                print('  rejeté %-14s %08x %s' % (text, h, R and round(R['score'], 2))); continue
            seen.add((h, r[7], r[8]))
            for L in R.get('layers', [R]): L.update(text=text.replace('|', ''), font=str(fk), w=r[7], h=r[8], sum=h)
            print('%-18s %08x  recouvrement %.2f  silhouette %.2f  penche %.2f  espace %.2f  contour %.1f  ombre (%d,%d)  graisse %+.2f' % (
                text, h, R['score'], R['ombre_score'], R['skew'], R['track'], R['orad'], R['sdx'], R['sdy'], R['wg']))
            recs += R.get('layers', [R])
        if not found: print('  absent  %-14s' % text)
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
        L.append('    { 0x%08xu, %d, %d, p%d, n%d, %d, r%d, 0x%04x, %d, %d, %d, %d },   /* %s */' % (
            R['sum'], R['w'], R['h'], i, i, len(R['contours']), i, c15(R['shadow'], R['stp_s']), R['sdx'], R['sdy'],
            int(round(R['orad'] * 16)), int(round(R['wg'] * 16)), R['text']))
    L.append('};')
    L.append('const int hd2d_nrecettes = %d;' % len(recs))
    open(path, 'w', encoding='utf-8', newline=NL).write(NL.join(L) + NL)
    print(path, len(recs), 'recettes')


if __name__ == '__main__':
    main()

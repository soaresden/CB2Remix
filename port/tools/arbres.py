#!/usr/bin/env python3
"""Arbres redessinés : trouve les textures d'arbres dans des vidages `--dump-3d` de cb2native, ajuste les paramètres
entiers du générateur (src/arbres.c) sur chacune et écrit src/arbres_recettes.c. Rien du jeu n'en sort : seulement
l'empreinte FNV des texels décodés du rectangle, sa taille et des entiers.

  python3 tools/arbres.py vidages/*.bin            # liste les textures d'arbres reconnues, ajuste, écrit les recettes
  python3 tools/arbres.py --liste vidages/*.bin    # liste seulement (avec les candidats écartés)
  CC=clang python3 tools/arbres.py …               # compilateur de l'outil (build/arbres_tool.exe)

Repérage : quadrilatères du décor 3D (kind 3 des vidages) en 4 bits, au moins 32 x 32 texels, dont le rectangle de
texture arrondi à 16 texels a une bonne part de transparent, surtout des verts sombres et un peu de blanc (neige) ou pas.
Ajustement : pour chaque texture, le jeu de paramètres (longueur et densité des aiguilles, rayon de la neige, frange,
ombre) qui minimise l'écart de couleur moyen (dcol, en 1/100 de niveau sur 31) plus la perte de silhouette
((1000 - iou) / 10) ; la graine est le rang de la recette."""
import sys, os, struct, subprocess, itertools, collections
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__)); PORT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
from hd2d import load_dump, decode

TOOL = os.path.join(PORT, 'build', 'arbres_tool.exe' if os.name == 'nt' else 'arbres_tool')


def build_tool():
    srcs = [os.path.join(HERE, 'arbres_tool.c'), os.path.join(PORT, 'src', 'arbres.c'), os.path.join(PORT, 'src', 'arbres_recettes.c')]
    if os.path.exists(TOOL) and all(os.path.getmtime(TOOL) > os.path.getmtime(s) for s in srcs): return
    os.makedirs(os.path.dirname(TOOL), exist_ok=True)
    subprocess.check_call([os.environ.get('CC', 'clang'), '-O2', '-I' + os.path.join(PORT, 'src'), '-o', TOOL] + srcs)


def rgb(t): return t & 31, (t >> 5) & 31, (t >> 10) & 31


def arbre_like(t):
    """la texture ressemble-t-elle à un arbre ou une haie ? (part de transparent, verts sombres dominants)"""
    tr = (t == 0).mean()
    if not 0.15 <= tr <= 0.85: return False, f'transparent {tr:.2f}'
    op = t[t != 0]
    r, g, b = rgb(op.astype(int))
    vert = ((g >= r) & (g >= b) & ((g > r) | (g > b)) & (g <= 24)).mean()   # verts (pas les gris purs), pas trop clairs
    op4 = (t != 0); inter = op4[1:-1, 1:-1] & op4[:-2, 1:-1] & op4[2:, 1:-1] & op4[1:-1, :-2] & op4[1:-1, 2:]
    massif = inter.sum() / max(1, op4.sum())                  # texels opaques entourés d'opaques : masse (pas un filet)
    sombre = ((r * 3 + g * 6 + b) // 10 <= 8).mean()          # aiguilles dans l'ombre
    neige = ((np.minimum(np.minimum(r, g), b) >= 18) & (np.maximum(np.maximum(r, g), b) - np.minimum(np.minimum(r, g), b) <= 4)).mean()
    rouge = ((r > g + 4) & (r > b + 4)).mean()
    nuances = len(set(int(c) for c in op[(g >= r) & (g >= b)]))
    if vert < 0.35: return False, f'vert {vert:.2f}'
    if massif < 0.4: return False, f'massif {massif:.2f} (filet, grillage)'
    if rouge > 0.15: return False, f'rouge {rouge:.2f}'
    if sombre < 0.2: return False, f'sombre {sombre:.2f} (filet, pelouse)'
    if nuances < 6: return False, f'{nuances} nuances de vert'
    return True, f'transparent {tr:.2f} vert {vert:.2f} sombre {sombre:.2f} neige {neige:.2f}'


def fnv(t):
    h = 2166136261
    for c in t.flatten(): h = ((h ^ int(c)) * 16777619) & 0xffffffff
    return h


def candidats(files, verbose):
    seen = {}
    for fn in files:
        els, vr = load_dump(fn)
        for e in els:
            if e['kind'] != 3 or e['dp'] != 0: continue
            w, h = e['u1'] - e['u0'] + 1, e['v1'] - e['v0'] + 1
            if w < 30 or h < 30: continue
            u0, v0 = e['u0'] & ~15, e['v0'] & ~15
            W, H = ((e['u1'] + 16) & ~15) - u0, ((e['v1'] + 16) & ~15) - v0
            if u0 + W > 256 or v0 + H > 256: continue
            key = (e['px'], e['py'], e['cx'], e['cy'], u0, v0, W, H)
            if key in seen: seen[key]['n'] += 1; continue
            t = decode(vr, (e['px'], e['py'], 0, e['cx'], e['cy'], u0, v0, W, H))
            ok, why = arbre_like(t)
            seen[key] = dict(ok=ok, why=why, t=t, n=1, fn=fn, e=e)
            if verbose and not ok and (t == 0).mean() > 0.05: print(f'  écarté  page {e["px"]},{e["py"]} clut {e["cx"]},{e["cy"]} uv {u0},{v0} {W}x{H} : {why}')
    # un rectangle contenu dans un plus grand (même page, même palette) est un morceau de celui-ci (quarts, seizièmes)
    maxi = [k for k, c in seen.items() if c['ok']]
    def contenu(a, b): return a != b and a[:4] == b[:4] and a[4] >= b[4] and a[5] >= b[5] and a[4] + a[6] <= b[4] + b[6] and a[5] + a[7] <= b[5] + b[7]
    out = collections.OrderedDict()
    for key, c in seen.items():
        if not c['ok']: continue
        if any(contenu(key, b) for b in maxi): continue
        s = fnv(c['t'])
        if s in out: out[s]['n'] += c['n']; out[s]['ou'].add(key[:6]); continue
        kind = 1 if key[7] <= key[6] else 0                    # haie : pas plus haute que large ; sapin : plus haut
        out[s] = dict(sum=s, w=key[6], h=key[7], kind=kind, n=c['n'], fn=c['fn'], key=key, ou={key[:6]}, why=c['why'])
    return out


def score(c, params):
    px, py, cx, cy, u0, v0, W, H = c['key']
    o = subprocess.run([TOOL, c['fn'], str(px), str(py), '0', str(cx), str(cy), str(u0), str(v0), str(W), str(H), os.devnull] + [str(p) for p in params],
                       capture_output=True, text=True).stdout.split()
    iou, dcol = int(o[o.index('iou') + 1]), int(o[o.index('dcol') + 1])
    return dcol + (1000 - iou) / 10, iou, dcol


def ajuster(c, seed):
    best = None
    grille = itertools.product([4, 5, 6, 7], [2, 3, 4], [7, 9, 11, 13], [1, 2, 3], [1, 2])
    for aig, dens, neige, frange, ombre in grille:
        p = (c['kind'], seed, aig, dens, neige, frange, ombre)
        s, iou, dcol = score(c, p)
        if best is None or s < best[0]: best = (s, iou, dcol, p)
    return best


def main():
    args = [a for a in sys.argv[1:] if not a.startswith('--')]; liste = '--liste' in sys.argv
    build_tool()
    cands = candidats(args, liste)
    print(f'{len(cands)} textures d\'arbres distinctes')
    recs = []
    for i, c in enumerate(cands.values()):
        print(f'{i}: sum {c["sum"]:08x} {c["w"]}x{c["h"]} {"haie" if c["kind"] else "sapin"} n={c["n"]} ({c["why"]}) endroits {sorted(c["ou"])}')
        if liste: continue
        s, iou, dcol, p = ajuster(c, i + 1)
        print(f'   -> aig {p[2]} dens {p[3]} neige {p[4]} frange {p[5]} ombre {p[6]} : iou {iou / 1000:.3f} dcol {dcol / 100:.2f}')
        recs.append((c, p, iou, dcol))
    if liste: return
    path = os.path.join(PORT, 'src', 'arbres_recettes.c')
    with open(path, 'w', encoding='utf-8') as f:
        f.write('/* Généré par port/tools/arbres.py : recettes des arbres redessinés (empreintes et paramètres entiers, rien du jeu).\n'
                ' * sum, w, h, kind, seed, aig, dens, neige, frange, ombre ; en commentaire : scores de l\'ajustement (iou, dcol). */\n'
                '#include "arbres.h"\nconst ArbreRecette arbres_recettes[] = {\n')
        for c, p, iou, dcol in recs:
            f.write(f'    {{ 0x{c["sum"]:08x}u, {c["w"]}, {c["h"]}, {p[0]}, {p[1]}, {p[2]}, {p[3]}, {p[4]}, {p[5]}, {p[6]} }},   /* {"haie" if c["kind"] else "sapin"} {c["w"]}x{c["h"]} : iou {iou / 1000:.3f} dcol {dcol / 100:.2f} */\n')
        f.write('};\nconst int arbres_nrecettes = sizeof arbres_recettes / sizeof *arbres_recettes;\n')
    print('->', path)


if __name__ == '__main__':
    main()

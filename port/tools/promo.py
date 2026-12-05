"""Vidéo promo du portage et du Remix : enregistrement des séquences avec cb2native (--record), cartons, comparaison
avant / après en volet coulissant, logo final « REMIX by Soaresden », montage ffmpeg en 1080p 60 i/s, son = celui du jeu.

    python promo.py --exe ../build/cb2native.exe --out ../../site/promo/cb2remix_promo.mp4
        [--pal disque.chd] [--remix disque.chd] [--bios scph5502.bin] [--card carte.mcd] [--work dossier]
        [--ffmpeg chemin] [--noto NotoSans-BlackItalic.ttf] [--jobs 3] [--seulement titre,course1] [--garder]
        [--max-mo 40]

Le disque Remix sert aux séquences 16:9 et à l'écran titre REMIX ; le disque PAL d'origine à l'écran des modes (la
télé y montre un film). Les appuis sont scriptés (--press) et un --poke règle l'interrupteur WIDESCREEN du Remix
(mot 0x80057438, bit 5) : 4:3 pour les menus et la comparaison, 16:9 pour les courses. Rien du jeu n'est écrit dans
le dépôt par ce script : seulement le mp4 final (exception décidée par le propriétaire) et son image d'attente.
Fichiers de travail : --work (par défaut à côté de la sortie, dossier promo_travail/), effacés sauf --garder.
Les polices : port/polices (libres) ; REMIX du logo : Noto Sans Black Italic (remix/fonts sur la branche remix).
"""
import argparse, os, shutil, subprocess, sys, math, json, time
from concurrent.futures import ThreadPoolExecutor
from PIL import Image, ImageDraw, ImageFont, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
try: sys.stdout.reconfigure(encoding='utf-8', errors='replace')
except Exception: pass
PORT = os.path.dirname(HERE); REPO = os.path.dirname(PORT)
POLICES = os.path.join(PORT, 'polices')
W, H, FPS = 1920, 1080, 60
HZ = 50                                   # VBlank par seconde (disques PAL)

# ------------------------------------------------------------------ séquences
# Chaque séquence : disque ('remix' / 'pal'), format ('large' 16:9 / '43'), appuis (image, bouton), plage enregistrée
# (image de début, nombre d'images du jeu), rendu ('apres' : x4 + options, 'avant' : console x1), carton au début
# (titre, sous-titre) et bandeaux (instant en s, titre, sous-titre[, 'haut' : en haut de l'image]). Le temps : START à 2200 (passe le film d'ouverture,
# écran titre), START à 2400 (écran des modes), puis les menus comme au pad (Bas pour le mode, X pour choisir).
MENU = [(2200, 'START'), (2400, 'START')]
def free(course_right, go=(3600, 'DOWN'), *more):   # Free Style 1P ; course_right : Droite n fois sur l'écran COURSE
    p = MENU + [(2550, 'DOWN'), (2700, 'CROSS'), (2900, 'CROSS')]
    if course_right:
        p += [(3600, 'DOWN'), (3700, 'CROSS')] + [(3900 + 200 * i, 'RIGHT') for i in range(course_right)]
        p += [(3900 + 200 * course_right, 'CROSS'), (4200 + 200 * course_right, 'DOWN'), (4300 + 200 * course_right, 'CROSS')]
    else:
        p += [(3600, 'DOWN'), (3700, 'DOWN'), (3800, 'CROSS')]
    return p + list(more)
def mode(n_down, two_steps=True):                   # BIG AIR (2), HALFPIPE (3), BOARD PARK (4) : puis hub, Bas Bas X
    p = MENU + [(2550 + 50 * i, 'DOWN') for i in range(n_down)] + [(2750, 'CROSS')]
    if two_steps: p += [(2950, 'CROSS')]
    return p + [(3600, 'DOWN'), (3700, 'DOWN'), (3800, 'CROSS')]

SEQ = [
    dict(nom='titre', disque='remix', fmt='43', press=MENU, debut=2265, n=150),
    dict(nom='modes', disque='pal', fmt='43', press=MENU + [(2600, 'DOWN'), (2700, 'DOWN'), (2800, 'DOWN'), (2920, 'UP'), (3000, 'UP')],
         debut=2470, n=330, carton=('Décompilé, porté sur PC, remixé', 'Cool Boarders 2 · PlayStation 1997 · disques PAL et US'),
         bandeau=[(3.2, 'Le jeu d’origine', 'lu instruction par instruction')]),
    dict(nom='rider', disque='remix', fmt='43', press=MENU + [(2550, 'DOWN'), (2700, 'CROSS'), (2900, 'CROSS'), (3600, 'CROSS'),
                                                              (3820, 'RIGHT'), (3960, 'RIGHT'), (4100, 'RIGHT')],
         debut=3710, n=300, carton=('Le Remix', 'riders cachés, tenues, planches MAX, boost, radar…'),
         bandeau=[(2.0, 'Menus repensés', 'vraies touches PlayStation, écran REMIX dans le jeu')]),
    dict(nom='comparaison', disque='remix', fmt='43', press=free(1), debut=5330, n=400, comparaison=True,
         carton=('Avant / après', 'résolution x4, sommets au sous-pixel, textures en perspective')),
    dict(nom='course1', disque='remix', fmt='large', press=free(3), debut=5660, n=500,
         carton=('16:9 et 60 images par seconde', 'au lieu de 25 : images intermédiaires calculées'),
         bandeau=[(4.5, 'Textes et HUD redessinés', 'mêmes couleurs, polices libres, nets en x4')]),
    dict(nom='park', disque='remix', fmt='large', press=mode(4, False), debut=4380, n=500,
         carton=('Le Remix dans la course', 'lettres R.E.M.I.X, compteur, radar, vues de caméra'),
         bandeau=[(5.0, 'Neige poudreuse', 'soulevée par la planche, coupable dans le menu')]),
    dict(nom='bigair', disque='remix', fmt='large', press=mode(2), debut=4560, n=400,
         carton=('Fonds et montagnes', 'panoramas redessinés, brume des vallées'),
         bandeau=[(4.0, 'Éclairage', 'plus naturel, ombres et reliefs')]),
    dict(nom='halfpipe', disque='remix', fmt='large', press=mode(3), debut=4700, n=300,
         carton=('Deux disques, PAL et US', 'musiques échangeables dans les deux sens'),
         bandeau=[(2.5, 'Menu intégré (F1)', 'chaque option se coupe en direct · F2 : graphismes d’origine')]),
]
CARTON_S, BANDEAU_S = 1.6, 3.2            # durées : carton (fondu vers le jeu), bandeau

# ------------------------------------------------------------------ outils
def sh(cmd, log=None):
    r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, encoding='utf-8', errors='replace')
    if log: open(log, 'a', encoding='utf-8').write(' '.join(cmd) + '\n' + r.stdout + '\n')
    if r.returncode: raise RuntimeError(f'échec ({r.returncode}) : {" ".join(cmd[:3])}…\n{r.stdout[-3000:]}')
    return r.stdout

def font(name, size): return ImageFont.truetype(os.path.join(POLICES, name), size)

def fond(w=W, h=H):
    """fond des cartons : ciel nocturne du site, neige, montagnes"""
    im = Image.new('RGB', (w, h))
    px = im.load()
    for y in range(h):
        t = y / h; c = (int(7 + (24 - 7) * t), int(16 + (53 - 16) * t), int(30 + (92 - 30) * t))
        for x in range(w): px[x, y] = c
    d = ImageDraw.Draw(im)
    import random; rnd = random.Random(2)
    for _ in range(140):
        x, y, r = rnd.random() * w, rnd.random() * h, rnd.random() * 2.2 + .6
        d.ellipse((x - r, y - r, x + r, y + r), fill=(244, 251, 255))
    pts = [(0, h), (0, h * .80)] + [(w * x / 1440, h - (160 - y) * h / 540) for x, y in
          [(0, 96), (120, 48), (230, 106), (390, 20), (530, 112), (650, 58), (820, 128), (970, 36), (1130, 120), (1240, 80), (1340, 130), (1440, 100)]] + [(w, h)]
    d.polygon(pts, fill=(11, 23, 40))
    return im

def texte_ombre(d, xy, t, f, fill, stroke=(10, 16, 28), sw=0, anchor='la'):
    x, y = xy
    if sw: d.text((x, y), t, font=f, fill=stroke, stroke_width=sw, stroke_fill=stroke, anchor=anchor)
    d.text((x, y), t, font=f, fill=fill, anchor=anchor)

def carton_png(path, titre, sous):
    im = fond().convert('RGBA'); d = ImageDraw.Draw(im)
    f1, f2 = font('ArchivoBlack-Regular.ttf', 108), font('Tinos-Bold.ttf', 52)
    if d.textlength(titre, font=f1) > W - 200: f1 = font('ArchivoBlack-Regular.ttf', 84)
    d.rounded_rectangle((W / 2 - 46, H / 2 - 118, W / 2 + 46, H / 2 - 104), 7, fill=(255, 122, 26))
    texte_ombre(d, (W / 2, H / 2 - 20), titre, f1, (244, 251, 255), sw=6, anchor='mm')
    texte_ombre(d, (W / 2, H / 2 + 70), sous, f2, (201, 218, 236), sw=3, anchor='mm')
    im.save(path)

def bandeau_png(path, titre, sous, haut=False):
    im = Image.new('RGBA', (W, H), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    f1, f2 = font('ArchivoBlack-Regular.ttf', 60), font('Tinos-Bold.ttf', 38)
    pw = int(max(d.textlength(titre, font=f1), d.textlength(sous, font=f2))) + 110
    x0, y0 = 70, 70 if haut else H - 70 - 150
    d.rounded_rectangle((x0, y0, x0 + pw, y0 + 150), 18, fill=(10, 22, 38, 215))
    d.rounded_rectangle((x0 + 26, y0 + 28, x0 + 36, y0 + 122), 5, fill=(255, 122, 26))
    d.text((x0 + 60, y0 + 24), titre, font=f1, fill=(244, 251, 255))
    d.text((x0 + 62, y0 + 96), sous, font=f2, fill=(201, 218, 236))
    im.save(path)

def etiquette_png(path, texte, droite=False):
    """étiquette dans la bande noire du côté (la comparaison est en 4:3 au milieu de la toile 16:9) : jamais sur le HUD"""
    im = Image.new('RGBA', (W, H), (0, 0, 0, 0)); d = ImageDraw.Draw(im)
    l1, l2 = (t.strip() for t in texte.split('·'))
    bande = (W - H * 4 // 3) // 2                      # largeur d'une bande noire (240 en 1920x1080)
    f1, f2 = font('ArchivoBlack-Regular.ttf', 44), font('ArchivoBlack-Regular.ttf', 24)
    while max(d.textlength(l1, font=f1), d.textlength(l2, font=f2)) > bande - 36:
        f1, f2 = font('ArchivoBlack-Regular.ttf', f1.size - 2), font('ArchivoBlack-Regular.ttf', f2.size - 1)
    cx = W - bande // 2 if droite else bande // 2; y0 = H - 190
    d.rounded_rectangle((cx - bande // 2 + 10, y0, cx + bande // 2 - 10, y0 + 120), 14, fill=(10, 22, 38, 230))
    col = (255, 122, 26) if l1.startswith('APR') else (201, 218, 236)
    d.text((cx - d.textlength(l1, font=f1) / 2, y0 + 14), l1, font=f1, fill=col)
    d.text((cx - d.textlength(l2, font=f2) / 2, y0 + 74), l2, font=f2, fill=(201, 218, 236))
    im.save(path)

def mot_remix(noto, size=330, angle=8):
    """« REMIX » comme sur l'écran titre du Remix (remix/title.py) : Noto Sans Black Italic, dégradé or, contour sombre,
    ombre, penché ; redessiné ici en grand (aucun pixel du jeu)."""
    import numpy as np
    f = ImageFont.truetype(noto, size)
    mask = Image.new('L', (size * 5, int(size * 1.6)), 0); ImageDraw.Draw(mask).text((40, 0), 'REMIX', font=f, fill=255)
    bb = mask.getbbox(); pad = size // 4
    mask = mask.crop((bb[0] - pad, bb[1] - pad, bb[2] + pad, bb[3] + pad)); w, h = mask.size
    m = np.array(mask) > 127
    ys = np.linspace(0, 1, h)[:, None]
    top, mid, low, bot = (np.array(c, float) for c in ([255, 246, 170], [250, 196, 40], [214, 110, 20], [120, 60, 10]))
    g = np.where(ys < 0.45, top + (mid - top) * (ys / 0.45), np.where(ys < 0.8, mid + (low - mid) * ((ys - 0.45) / 0.35), low + (bot - low) * ((ys - 0.8) / 0.2)))
    fill = np.broadcast_to(g[:, None, :], (h, w, 3)).copy()
    hl = ((ys > 0.12) & (ys < 0.22))[:, :, None]; fill = np.where(hl, np.minimum(fill + 40, 255), fill)
    k = max(3, size // 22) | 1
    o1 = np.array(Image.fromarray((m * 255).astype(np.uint8)).filter(ImageFilter.MaxFilter(k))) > 0
    s = size // 24; sh_ = np.zeros_like(o1); sh_[s:, s:] = o1[:-s, :-s]
    out = np.zeros((h, w, 4), np.uint8)
    out[sh_] = [20, 10, 30, 200]; out[o1] = [70, 20, 10, 255]; out[m, :3] = fill[m].astype(np.uint8); out[m, 3] = 255
    return Image.fromarray(out, 'RGBA').rotate(angle, resample=Image.BICUBIC, expand=True)

def logo_png(path, noto):
    im = fond().convert('RGBA'); d = ImageDraw.Draw(im)
    f0 = font('ArchivoBlack-Regular.ttf', 72)
    texte_ombre(d, (W / 2, 250), 'COOL BOARDERS 2', f0, (244, 251, 255), sw=5, anchor='mm')
    mot = mot_remix(noto)
    im.alpha_composite(mot, (W // 2 - mot.width // 2, 330))
    f1 = font('CaveatBrush-Regular.ttf', 110)
    texte_ombre(d, (W / 2 + 40, 820), 'by Soaresden', f1, (244, 251, 255), sw=4, anchor='mm')
    f2 = font('Tinos-Bold.ttf', 40)
    texte_ombre(d, (W / 2, 960), 'soaresden.github.io/Cb2Remix  ·  décompilation, portage PC natif, mods', f2, (157, 179, 204), sw=2, anchor='mm')
    im.save(path)

# ------------------------------------------------------------------ enregistrement
def options_rendu(rendu):
    if rendu == 'avant': return ['--scale', '1', '--no-textes', '--no-ciel', '--no-hdtex', '--no-subpixel', '--no-perspective']
    return ['--scale', '4', '--interp', '--hdtex', '--neige', '--eclairage']

def enregistrer(a, s, rendu, dossier, log):
    os.makedirs(dossier, exist_ok=True)
    fin = s['debut'] + s['n']
    cmd = [a.exe, '--bios', a.bios, '--headless', str(fin + 2), '--record', f"{s['debut']}-{fin}:{dossier}"] + options_rendu(rendu)
    if a.card: cmd += ['--card', a.card]
    if s['disque'] == 'remix': cmd += ['--poke', '2100:80057438:' + ('0020' if s['fmt'] == 'large' else '0000')]
    for f, b in s['press']: cmd += ['--press', f'{f}-{f + 5}:{b}']
    cmd.append(a.remix if s['disque'] == 'remix' else a.pal)
    t0 = time.time(); sh(cmd, log)
    info = open(os.path.join(dossier, 'info.txt')).read().split()
    print(f"  {s['nom']} ({rendu}) : {info[3]} images en {time.time() - t0:.0f} s", flush=True)
    return dict(w=int(info[0]), h=int(info[1]), n=int(info[3]))

def raw_in(dossier, info): return ['-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', f"{info['w']}x{info['h']}", '-r', str(FPS), '-i', os.path.join(dossier, 'video.rgb')]

ENC = ['-c:v', 'libx264', '-preset', 'fast', '-crf', '15', '-pix_fmt', 'yuv420p', '-r', str(FPS), '-c:a', 'aac', '-b:a', '192k']

def segment(a, s, work, log):
    """enregistre la séquence et la monte en seg_<nom>.mp4 (carton, bandeaux, fondus du son)"""
    out = os.path.join(work, f"seg_{s['nom']}.mp4")
    if os.path.exists(out) and a.reprendre: return out
    d = os.path.join(work, s['nom']); dur = s['n'] / HZ
    if s.get('comparaison'):
        ia = enregistrer(a, s, 'avant', d + '_avant', log); ib = enregistrer(a, s, 'apres', d + '_apres', log)
        ga, gb = os.path.join(work, 'etq_avant.png'), os.path.join(work, 'etq_apres.png')
        etiquette_png(ga, 'AVANT  ·  PlayStation', True); etiquette_png(gb, 'APRÈS  ·  portage PC')   # le volet amène l'APRÈS par la gauche
        c = os.path.join(work, f"carton_{s['nom']}.png"); carton_png(c, *s['carton'])
        wipe = dur - 1.0
        fc = (f"[0:v]format=yuv420p,setsar=1[a];[1:v]format=yuv420p,setsar=1[b];[a][b]xfade=transition=wiperight:duration={wipe:.3f}:offset=0[x];"
              f"[4:v]format=rgba[l];[x][l]overlay=x='W*t/{wipe:.3f}':y=0:enable='lt(t,{wipe:.3f})'[x2];"
              f"[5:v]format=rgba,fade=t=out:st={wipe * .62:.2f}:d=0.4:alpha=1[ga];[x2][ga]overlay=0:0:eof_action=pass[x3];"
              f"[6:v]format=rgba,fade=t=in:st=0.3:d=0.4:alpha=1[gb];[x3][gb]overlay=0:0:eof_action=pass[x4];"
              f"[7:v]format=rgba,fade=t=out:st={CARTON_S - .4:.2f}:d=0.4:alpha=1[c];[x4][c]overlay=0:0:eof_action=pass[v];"
              f"[3:a]afade=t=in:d=0.3,afade=t=out:st={dur - .4:.2f}:d=0.4[au]")
        cmd = [a.ffmpeg, '-y', '-v', 'error'] + raw_in(d + '_avant', ia) + raw_in(d + '_apres', ib) + \
              ['-i', os.path.join(d + '_avant', 'audio.wav'), '-i', os.path.join(d + '_apres', 'audio.wav'),
               '-f', 'lavfi', '-i', f'color=c=white:s=5x{H}:r={FPS}', '-loop', '1', '-t', f'{dur:.3f}', '-i', ga, '-loop', '1', '-t', f'{dur:.3f}', '-i', gb,
               '-loop', '1', '-t', f'{CARTON_S:.3f}', '-i', c, '-filter_complex', fc, '-map', '[v]', '-map', '[au]', '-t', f'{dur:.3f}'] + ENC + [out]
        sh(cmd, log)
        if not a.garder: shutil.rmtree(d + '_avant', True); shutil.rmtree(d + '_apres', True)
        return out
    info = enregistrer(a, s, 'apres', d, log)
    ins = raw_in(d, info) + ['-i', os.path.join(d, 'audio.wav')]
    fc = f"[0:v]format=yuv420p,setsar=1[v0];"; cur = 'v0'; k = 2
    if s.get('carton'):
        c = os.path.join(work, f"carton_{s['nom']}.png"); carton_png(c, *s['carton'])
        ins += ['-loop', '1', '-t', f'{CARTON_S:.3f}', '-i', c]
        fc += f"[{k}:v]format=rgba,fade=t=out:st={CARTON_S - .45:.2f}:d=0.45:alpha=1[c{k}];[{cur}][c{k}]overlay=0:0:eof_action=pass[v{k}];"; cur = f'v{k}'; k += 1
    for i, (t, titre, sous, *haut) in enumerate(s.get('bandeau', [])):
        b = os.path.join(work, f"bandeau_{s['nom']}_{i}.png"); bandeau_png(b, titre, sous, bool(haut))
        fin = min(t + BANDEAU_S, dur - .2)
        ins += ['-loop', '1', '-t', f'{dur:.3f}', '-i', b]
        fc += (f"[{k}:v]format=rgba,fade=t=in:st={t:.2f}:d=0.35:alpha=1,fade=t=out:st={fin - .4:.2f}:d=0.4:alpha=1[b{k}];"
               f"[{cur}][b{k}]overlay=0:0:enable='between(t,{t:.2f},{fin:.2f})':eof_action=pass[v{k}];"); cur = f'v{k}'; k += 1
    if s['nom'] == SEQ[0]['nom']: fc += f"[{cur}]fade=t=in:d=0.8[vf];"; cur = 'vf'
    fc += f"[1:a]afade=t=in:d=0.3,afade=t=out:st={dur - .4:.2f}:d=0.4[au]"
    cmd = [a.ffmpeg, '-y', '-v', 'error'] + ins + ['-filter_complex', fc, '-map', f'[{cur}]', '-map', '[au]', '-t', f'{dur:.3f}'] + ENC + [out]
    sh(cmd, log)
    if not a.garder: shutil.rmtree(d, True)
    return out

def segment_logo(a, work, log, dur=5.0):
    out = os.path.join(work, 'seg_logo.mp4'); png = os.path.join(work, 'logo.png')
    logo_png(png, a.noto)
    n = int(dur * FPS)
    fc = (f"[0:v]scale={W * 1.06:.0f}:{H * 1.06:.0f},zoompan=z='1.06-0.06*on/{n}':x='(iw-iw/zoom)/2':y='(ih-ih/zoom)/2':d=1:s={W}x{H}:fps={FPS},"
          f"format=yuv420p,fade=t=in:d=0.7,fade=t=out:st={dur - .8:.2f}:d=0.8[v]")
    sh([a.ffmpeg, '-y', '-v', 'error', '-loop', '1', '-t', f'{dur}', '-r', str(FPS), '-i', png, '-f', 'lavfi', '-t', f'{dur}', '-i', 'anullsrc=r=44100:cl=stereo',
        '-filter_complex', fc, '-map', '[v]', '-map', '1:a', '-t', f'{dur}'] + ENC + [out], log)
    return out

def duree(a, f):
    o = subprocess.run([a.ffprobe, '-v', 'error', '-show_entries', 'format=duration', '-of', 'csv=p=0', f], stdout=subprocess.PIPE, text=True).stdout.strip()
    return float(o or 0)

def final(a, segs, work, log):
    lst = os.path.join(work, 'liste.txt')
    with open(lst, 'w', encoding='utf-8') as f:
        for s in segs: f.write("file '" + s.replace('\\', '/').replace("'", r"'\''") + "'\n")
    essais = [(FPS, H, 23), (FPS, H, 26), (30, H, 23), (FPS, 720, 23), (30, 720, 24)]
    for fps, h, crf in essais:
        vf = f'fps={fps}' + (f',scale=-2:{h}' if h != H else '')
        sh([a.ffmpeg, '-y', '-v', 'error', '-f', 'concat', '-safe', '0', '-i', lst, '-vf', vf, '-c:v', 'libx264', '-preset', 'slow', '-crf', str(crf),
            '-profile:v', 'high', '-pix_fmt', 'yuv420p', '-c:a', 'aac', '-b:a', '128k', '-af', 'loudnorm=I=-16:TP=-1.5:LRA=11',
            '-movflags', '+faststart', a.out], log)
        mo = os.path.getsize(a.out) / 1e6
        print(f'  {a.out} : {mo:.1f} Mo ({fps} i/s, {h}p, crf {crf})', flush=True)
        if mo <= a.max_mo: break
    affiche = os.path.splitext(a.out)[0] + '.jpg'
    sh([a.ffmpeg, '-y', '-v', 'error', '-ss', '2.4', '-i', a.out, '-frames:v', '1', '-q:v', '3', affiche], log)
    return affiche

def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('--exe', default=os.path.join(PORT, 'build', 'cb2native.exe'))
    p.add_argument('--out', required=True)
    p.add_argument('--bios', default=os.environ.get('CB2_BIOS', 'scph5502.bin'))
    p.add_argument('--pal', default=os.environ.get('CB2_CHD', ''), help='disque européen d’origine (.chd / .cue)')
    p.add_argument('--remix', default=os.environ.get('CB2_REMIX', ''), help='disque Remix (.chd) : écran titre REMIX, 16:9')
    p.add_argument('--card', default=os.environ.get('CB2_CARD', ''), help='carte mémoire (.mcd), tout débloqué de préférence')
    p.add_argument('--work', default='')
    p.add_argument('--ffmpeg', default=os.environ.get('FFMPEG', 'ffmpeg'))
    p.add_argument('--noto', default='', help='NotoSans-BlackItalic.ttf (remix/fonts, branche remix)')
    p.add_argument('--jobs', type=int, default=3)
    p.add_argument('--seulement', default='', help='noms de séquences, séparés par des virgules')
    p.add_argument('--garder', action='store_true', help='garde les fichiers bruts (video.rgb, audio.wav)')
    p.add_argument('--reprendre', action='store_true', help='réutilise les segments déjà montés')
    p.add_argument('--max-mo', type=float, default=40, help='taille visée du mp4 (GitHub Pages : < 100 Mo)')
    a = p.parse_args()
    if not a.remix: a.remix = a.pal
    if not a.pal: a.pal = a.remix
    if not a.pal: sys.exit('il faut --pal et/ou --remix (le disque du joueur)')
    a.ffprobe = os.path.join(os.path.dirname(a.ffmpeg), 'ffprobe' + ('.exe' if a.ffmpeg.endswith('.exe') else '')) if os.path.dirname(a.ffmpeg) else 'ffprobe'
    if not a.noto:
        for c in (os.path.join(REPO, 'remix', 'fonts', 'NotoSans-BlackItalic.ttf'), os.path.join(os.path.dirname(REPO), 'cb2-remix', 'remix', 'fonts', 'NotoSans-BlackItalic.ttf')):
            if os.path.exists(c): a.noto = c; break
        else: sys.exit('--noto : NotoSans-BlackItalic.ttf introuvable (branche remix, remix/fonts/)')
    a.out = os.path.abspath(a.out); os.makedirs(os.path.dirname(a.out), exist_ok=True)
    work = os.path.abspath(a.work or os.path.join(os.path.dirname(a.out), 'promo_travail')); os.makedirs(work, exist_ok=True)
    log = os.path.join(work, 'promo.log'); open(log, 'w').close()
    seqs = [s for s in SEQ if not a.seulement or s['nom'] in a.seulement.split(',')]
    print(f'{len(seqs)} séquences, {a.jobs} à la fois, travail dans {work}', flush=True)
    with ThreadPoolExecutor(a.jobs) as ex: segs = list(ex.map(lambda s: segment(a, s, work, log), seqs))
    segs.append(segment_logo(a, work, log))
    affiche = final(a, segs, work, log)
    t = 0; print('\nminutage :')
    for s, f in zip([s['nom'] for s in seqs] + ['logo'], segs):
        d = duree(a, f); print(f'  {int(t // 60)}:{t % 60:05.2f}  {s:12s} {d:5.2f} s'); t += d
    print(f'total {t:.1f} s ; mp4 {a.out} ({os.path.getsize(a.out) / 1e6:.1f} Mo) ; image d’attente {affiche}')
    if not a.garder:
        for f in os.listdir(work):
            if f.startswith(('carton_', 'bandeau_', 'etq_')): os.remove(os.path.join(work, f))

if __name__ == '__main__':
    main()

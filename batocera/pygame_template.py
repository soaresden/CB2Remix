#!/usr/bin/env python3
# Cool Boarders 2 Remix v__VER__ : patcheur pour Batocera (systeme "Pygame") et pour PC (Windows, Linux, Mac).
# Batocera : mets ce fichier dans /userdata/roms/pygame/ puis lance-le depuis le systeme Pygame. Il cherche le
# Cool Boarders 2 (PAL, SCES-00992) d'origine dans /userdata/roms/psx (.chd, .bin/.cue a un ou plusieurs .bin, .bin
# seul ou .iso).
# PC : avec Python 3 installe, double-clic sur CB2_Remix_Patcher.py (ou LANCER.bat sous Windows). Il cherche le jeu
# dans le dossier du patcheur ; sinon une fenetre demande de choisir le .chd (ou .cue, .bin, .iso). pygame est facultatif.
# Le Remix est ecrit a cote, dans le format du jeu : "Cool Boarders 2 Remix v__VER__ (Europe).chd" (ou .cue + .bin, un
# .bin par piste si la source en a plusieurs ; ou .iso, sans musique : un .iso n'a pas les pistes audio). Rien n'est
# telecharge. Le meme fichier marche ensuite dans DuckStation / RetroArch sur PC et sur Batocera.
# En ligne de commande : python3 CB2_Remix_Patcher.pygame source.chd destination.chd [usa.chd]
#   (source .cue / .bin / .iso : destination .cue / .cue / .iso)
# Si le CHD de Cool Boarders 2 (USA) est aussi dans roms/psx, il propose de mettre ses musiques dans le Remix.
# Les mods : ceux choisis sur le site. Le site ecrit son code de configuration (CB2-XXXX-XXXX) dans ce fichier
# (SITE_CODE, plus bas) quand on le telecharge depuis l'installateur ; sinon le code de cb2remix_code.txt a cote de ce
# fichier ; sinon tous les mods sauf « Tout debloque ».
# En ligne de commande : python3 CB2_Remix_Patcher.pygame source.chd destination.chd --code CB2-XXXX-XXXX [--us usa.chd]
import os, sys, gzip, base64, time, json

# journal (a cote de ce fichier) : demarrage, etapes, erreurs -- a envoyer si le patcheur se ferme tout seul
LOG_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'cb2remix_log.txt')
def _log(*a):
    try:
        with open(LOG_FILE, 'a', encoding='utf8') as f: f.write(time.strftime('%Y-%m-%d %H:%M:%S ') + ' '.join(str(x) for x in a) + '\n')
    except Exception: pass
def _hook(t, v, tb):
    import traceback; _log('CRASH', ''.join(traceback.format_exception(t, v, tb)))
    sys.__excepthook__(t, v, tb)
sys.excepthook = _hook
_log('start v__VER__', 'python', sys.version.split()[0], sys.platform, sys.argv)

VERSION = "__VER__"
SITE_CODE = ""                    # the site's configuration code (the installer writes it here when you download this file)
DELTA_B64 = "__DELTA__"
DELTA_US_B64 = "__DELTA_US__"     # Remix for the USA version (phase 1)
MODS_B64 = "__MODS__"             # modular Remix package (remix/modular.py)
OUT_BASE = "Cool Boarders 2 Remix (Europe)"
HERE = os.path.dirname(os.path.abspath(__file__))
BATOCERA = os.path.isdir('/userdata/roms')          # v86: else a PC (Windows, Linux, Mac)
SEARCH_DIRS = ["/userdata/roms/psx", HERE] if BATOCERA else list(dict.fromkeys([HERE, os.getcwd()]))

# ================================================================ disc access (tools/cb2disc.py of cb2-decomp)
__DISC__
# ================================================================ modular Remix (remix/modular.py of cb2-decomp)
MODULAR_SRC = r'''__MODULAR__'''
import types; M = {'cb2disc': types.SimpleNamespace(**globals()), '__name__': 'modular'}
exec(compile("import base64, gzip, json, os, struct, sys, zlib\n" + MODULAR_SRC, 'modular', 'exec'), M)
PKG = json.loads(gzip.decompress(base64.b64decode(MODS_B64)))
def _lang():
    try:
        for l in open('/userdata/system/batocera.conf', encoding='utf8', errors='ignore'):
            if l.startswith('system.language='): return l.split('=', 1)[1].strip()[:2].lower()
    except Exception: pass
    l = os.environ.get('LANG') or ''
    if not l:
        try:
            import locale; l = locale.getdefaultlocale()[0] or ''
        except Exception: l = ''
    return (l or 'en')[:2].lower()
FR = _lang() == 'fr'
def T(fr, en): return fr if FR else en
CODE_FILE = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'cb2remix_code.txt')
# ================================================================

def is_remix(disc):
    if M['read_config'](disc): return True
    if '/SCUS_943.58' in disc.files:   # USA: the Hard + Mirror code of the US Remix
        exe = disc.read_file('/SCUS_943.58'); o = 0x800 + 0x8004f538 - 0x80010000; return any(exe[o:o + 4])
    exe = disc.read_file('/SCES_009.92'); o = 0x800 + 0x8004f900 - 0x80010000
    return any(exe[o + 4:o + 7])

def find_sources(log):
    """-> [(path, Disc)] originals, [paths] already patched, [(path, Disc)] USA discs (CHD).
    Only .chd / .bin whose name looks like Cool Boarders 2 are opened first (opening a CHD reads and decompresses
    some of it: slow without the lzma module); the other files of roms/psx only if none of them is the game."""
    orig, done, usa = [], [], []
    def names(dirs, depth):
        seen = set()
        for d in dirs:
            if not os.path.isdir(d): continue
            for root_, sub, files in os.walk(d):
                if root_.count(os.sep) - d.count(os.sep) >= depth: sub[:] = []
                for fn in sorted(files):
                    p = os.path.join(root_, fn)
                    if fn.lower().endswith(('.chd', '.cue', '.bin', '.iso')) and p not in seen: seen.add(p); yield p
    looks = re.compile(r'cool.?boarders.?2|coolboarders2|\bcb2\b|sces.?009.?92|scus.?943.?58', re.I)
    cands = list(names(SEARCH_DIRS, 2))
    first = [p for p in cands if looks.search(os.path.basename(p))]
    rest = [p for p in names(["/userdata/roms/psx"] if BATOCERA else SEARCH_DIRS, 2) if p not in first]
    opened = set()                       # data track files already seen (a .cue and its "(Track 01).bin")
    for group in (first, rest):
        for p in group:
            try:
                if p.lower().endswith('.bin') and os.path.getsize(p) < 1 << 24: continue   # audio track, BIOS...
                disc = Disc(p)
                key = os.path.normcase(os.path.abspath(disc.img.path))
                if key in opened: continue
                opened.add(key)
                if '/SCUS_943.58' in disc.files: usa.append((p, disc)); continue
                if '/SCES_009.92' not in disc.files: continue
            except Exception:
                continue
            if is_remix(disc): done.append(p)
            else: orig.append((p, disc))
        if orig: break
        if group is first and rest: log(T("Pas de fichier au nom de Cool Boarders 2 : je regarde les autres jeux PSX (lent)...", "No file named like Cool Boarders 2: checking the other PSX games (slow)..."))
    _log('sources', [p for p, _ in orig], done, [p for p, _ in usa])
    return orig, done, usa

def patch(src, dst, log=print, progress=lambda f: None, us=None, cfg=None):
    """cfg: decode_config() result (European disc); None = the whole Remix"""
    disc = src if isinstance(src, Disc) else Disc(src)
    if is_remix(disc): raise ValueError(T("ce disque a deja le Remix", "this disc already has the Remix"))
    log(T("Calcul du patch...", "Building the patch..."))
    if '/SCUS_943.58' in disc.files: mods = apply_delta(disc, gzip.decompress(base64.b64decode(DELTA_US_B64)), log=log)
    else:
        cfg = cfg or {'mods': [f for f in M['SHOWN'] if f != 'unlock'], 'us_music': us is not None, 'skins': []}
        mods = M['apply'](disc, PKG, cfg['mods'])
        M['mark'](disc, mods, M['encode_config'](cfg['mods'], cfg['us_music'], cfg['skins']))
    if us is not None:
        if disc.kind != 'chd' or us.kind != 'chd': raise ValueError(T("les musiques de l'autre version demandent les deux jeux en .chd", "the other version's music needs both games as .chd"))
        log(T("Musiques de la version americaine...", "USA version music..."))
        tmp = dst + '.part'
        compose_soundtrack(disc, us, mods, tmp, log=lambda m: None, progress=progress)
        os.replace(tmp, dst)
    else:                    # same format as the source: .chd, .cue + .bin (one per track if the source has several), .iso
        dst = os.path.splitext(dst)[0] + output_ext(disc)
        write_output(disc, mods, dst, log=log, progress=progress)
        if disc.kind == 'iso': log(T("Image .iso : pas de musique (un .iso n'a pas les pistes audio du CD), films sans son", ".iso image: no music (an .iso has no CD audio tracks), silent movies"))
        elif not disc.has_audio(): log(T("Pas de pistes audio dans la source : pas de musique", "No audio tracks in the source: no music"))
    return len(mods)

NAMES = {f[0]: (f[1] if FR else f[2]).replace('\u2019', "'") for f in M['FEATURES']}

def start_config():
    """the mods chosen on the site: SITE_CODE (written into this file by the site), else cb2remix_code.txt next to it,
    else every mod but 'Tout débloqué'"""
    for src in ('site', CODE_FILE):
        try:
            code = SITE_CODE if src == 'site' else open(src).read()
            if code.strip(): c = M['decode_config'](code.strip()); _log('code', src, code.strip()); return c
        except Exception as e: _log('code', src, e)
    return {'mods': [f for f in M['SHOWN'] if f != 'unlock'], 'us_music': False, 'skins': []}

def menu(pygame, scr, fonts, cfg, has_us):
    """switch screen: up/down, A / B / X / Y (or Enter) = tick, START (or Space) = build. -> cfg"""
    big, small = fonts; W, H = scr.get_size()
    # every mod is delivered: what can be switched while playing is in the game's REMIX OPTIONS menu (R1 on the mode
    # select screen); only "everything unlocked" (it changes the save) and the USA music are chosen here
    rows = [('mod', 'unlock')] + ([('us', None)] if has_us else []) + [('go', None)]
    cur = len(rows) - 1; last_axis = 0; t_in = time.time(); pygame.event.clear()
    while True:
        scr.fill((16, 22, 30))
        scr.blit(big.render("Cool Boarders 2 Remix v" + VERSION, True, (240, 240, 250)), (W // 20, H // 30))
        code = M['encode_config'](cfg['mods'], cfg['us_music'], cfg['skins'])
        scr.blit(small.render(T("Tous les mods sont inclus : les reglages sont dans le jeu (R1 sur l'ecran des modes).", "All mods included: the settings are in the game (R1 on the mode screen)."), True, (143, 211, 255)), (W // 20, H // 30 + big.get_height()))
        y = H // 30 + big.get_height() + small.get_height() + H // 40; lh = min((H - y - H // 30) // len(rows), small.get_height() * 2)
        for i, (k, v) in enumerate(rows):
            if k == 'mod': txt = ('[x] ' if v in cfg['mods'] else '[ ] ') + NAMES[v]
            elif k == 'us': txt = ('[x] ' if cfg['us_music'] else '[ ] ') + T('Musiques de la version americaine', 'Music of the USA version')
            else: txt = T('>>> CONSTRUIRE LE JEU <<<', '>>> BUILD THE GAME <<<')
            col = (255, 160, 80) if i == cur else (200, 210, 225)
            scr.blit(small.render(txt, True, col), (W // 20 + (0 if k in ('mod', 'us') else W // 40), y + i * lh))
        pygame.display.flip()
        for ev in pygame.event.get():
            if time.time() - t_in < 0.8: continue
            if ev.type in (pygame.KEYDOWN, pygame.JOYBUTTONDOWN): _log('menu input', ev)
            mv = 0; act = None
            if ev.type == pygame.KEYDOWN:
                mv = {pygame.K_UP: -1, pygame.K_DOWN: 1}.get(ev.key, 0)
                act = 'ok' if ev.key in (pygame.K_RETURN, pygame.K_a) else 'go' if ev.key == pygame.K_SPACE else None
            elif ev.type == pygame.JOYHATMOTION: mv = -ev.value[1]
            elif ev.type == pygame.JOYAXISMOTION and ev.axis == 1:
                a = -1 if ev.value < -0.6 else 1 if ev.value > 0.6 else 0
                if a != last_axis: mv = a
                last_axis = a
            elif ev.type == pygame.JOYBUTTONDOWN:
                act = 'go' if ev.button in (7, 9, 11) else 'ok' if ev.button in (0, 1, 2, 3) else None   # any face button ticks (A is 0 or 1 depending on the pad)
            cur = (cur + mv) % len(rows)
            if act == 'go': return cfg
            if act == 'ok':
                k, v = rows[cur]
                if k == 'mod': cfg['mods'] = [f for f in M['SHOWN'] if (f in cfg['mods']) != (f == v)]
                elif k == 'us': cfg['us_music'] = not cfg['us_music']
                else: return cfg
        time.sleep(0.03)

def choose(pygame, timeout=30):
    """True = with the USA music. Gamepad: button 1 or 3 (B / circle side), keyboard: Space. Default after 30 s: Remix only."""
    if not pygame:
        try: return input("Musiques US ? (o/N) ").strip().lower().startswith('o')
        except EOFError: return False
    t0 = time.time()
    while time.time() - t0 < timeout:
        for ev in pygame.event.get():
            if ev.type == pygame.JOYBUTTONDOWN: return ev.button in (1, 3)
            if ev.type == pygame.KEYDOWN: return ev.key == pygame.K_SPACE
        time.sleep(0.05)
    return False

def pick_file():
    """PC: a file dialog (tkinter, part of Python) for the original .chd / .bin; else the path typed in the console"""
    try:
        import tkinter, tkinter.filedialog
        r = tkinter.Tk(); r.withdraw()
        p = tkinter.filedialog.askopenfilename(title=T("Choisis Cool Boarders 2 (Europe) d'origine (.chd, .cue, .bin ou .iso)", "Choose the original Cool Boarders 2 (Europe) (.chd, .cue, .bin or .iso)"),
                                               initialdir=HERE, filetypes=[("CHD / CUE / BIN / ISO", "*.chd *.cue *.bin *.iso"), ("*", "*")])
        r.destroy(); return p or None
    except Exception as e:
        _log('tk', e)
    try: return input(T("Chemin du .chd d'origine : ", "Path of the original .chd: ")).strip().strip('"') or None
    except EOFError: return None

def main():
    try:
        import pygame
    except ImportError:
        pygame = None
    lines = []; state = {'p': None}
    def say(t):
        lines.append(t); print(t); _log(t)
        if pygame: draw()
    if pygame:
        pygame.init(); pygame.joystick.init()
        for i in range(pygame.joystick.get_count()): pygame.joystick.Joystick(i).init()
        info = pygame.display.Info(); _log('pygame', pygame.version.ver, 'screen', info.current_w, info.current_h, 'pads', pygame.joystick.get_count())
        scr = None
        modes = (((info.current_w or 1280, info.current_h or 720), pygame.FULLSCREEN), ((0, 0), pygame.FULLSCREEN), ((640, 480), 0)) if BATOCERA else (((960, 600), 0), ((640, 480), 0))
        pygame.display.set_caption("Cool Boarders 2 Remix v" + VERSION)
        for size, flags in modes:
            try: scr = pygame.display.set_mode(size, flags); break
            except Exception as e: _log('set_mode', size, flags, e)
        pygame.mouse.set_visible(not BATOCERA)
        W, H = scr.get_size(); big = pygame.font.Font(None, max(36, H // 14)); small = pygame.font.Font(None, max(24, H // 26))
        def draw():
            scr.fill((16, 22, 30))
            scr.blit(big.render("Cool Boarders 2 Remix v" + VERSION, True, (240, 240, 250)), (W // 20, H // 14))
            y = H // 14 + big.get_height() + H // 30
            for t in lines[-12:]:
                col = (110, 210, 140) if t.startswith("OK") else (255, 140, 130) if t.startswith(("Erreur", "Error")) else (200, 210, 225)
                scr.blit(small.render(t, True, col), (W // 20, y)); y += small.get_height() + 6
            if state['p'] is not None:
                bw = W - W // 10; pygame.draw.rect(scr, (60, 70, 85), (W // 20, H - H // 6, bw, H // 24), border_radius=8)
                pygame.draw.rect(scr, (90, 170, 255), (W // 20, H - H // 6, int(bw * state['p']), H // 24), border_radius=8)
            pygame.display.flip(); pygame.event.pump()
    say(T("Recherche de Cool Boarders 2 (PAL) d'origine...", "Looking for the original Cool Boarders 2 (PAL)..."))
    orig, done, usa = find_sources(say)
    if not BATOCERA and not orig and not usa:          # PC: the player shows the file
        p = pick_file()
        if p:
            try:
                disc = Disc(p)
                if '/SCES_009.92' in disc.files:
                    if is_remix(disc): done.append(p)
                    else: orig.append((p, disc))
                elif '/SCUS_943.58' in disc.files: usa.append((p, disc))
                else: say(T("Erreur : ce fichier n'est pas Cool Boarders 2", "Error: this file is not Cool Boarders 2"))
            except Exception as e: say(T("Erreur : ", "Error: ") + str(e))
    usa_orig = [(p, d) for p, d in usa if not is_remix(d)]
    if not orig and usa_orig:      # only the USA version: the US Remix
        s, disc = usa_orig[0]; dst = os.path.join(os.path.dirname(s), "Cool Boarders 2 Remix v" + VERSION + " (USA)" + output_ext(disc))
        say(T("Source (USA) : ", "Source (USA): ") + s); say(T("Creation : ", "Writing: ") + dst)
        say(T("Remix US, 1re version : tout debloque + Hard/Mirror (L1+R1+X)", "US Remix, 1st version: everything unlocked + Hard/Mirror (L1+R1+X)"))
        try:
            n = patch(disc, dst, log=say, progress=lambda x: (state.__setitem__('p', x), pygame and draw()))
            say((T("OK : termine (%d secteurs modifies). Mets a jour la liste des jeux.", "OK: done (%d sectors changed). Update the game list.") if BATOCERA else T("OK : termine (%d secteurs modifies). Ouvre le nouveau fichier dans ton emulateur (DuckStation, RetroArch...).", "OK: done (%d sectors changed). Open the new file in your emulator (DuckStation, RetroArch...).")) % n)
        except Exception as e:
            say(T("Erreur : ", "Error: ") + str(e))
    elif not orig:
        if done: say(T("OK : le Remix est deja la : ", "OK: Remix is already there: ") + done[0])
        elif BATOCERA: say(T("Erreur : Cool Boarders 2 (PAL) d'origine introuvable dans /userdata/roms/psx (.chd, .cue/.bin ou .iso)", "Error: original Cool Boarders 2 (PAL) not found in /userdata/roms/psx (.chd, .cue/.bin or .iso)"))
        else: say(T("Erreur : Cool Boarders 2 (PAL) d'origine introuvable : mets le .chd (ou .cue/.bin, .iso) dans le dossier du patcheur", "Error: original Cool Boarders 2 (PAL) not found: put the .chd (or .cue/.bin, .iso) in the patcher's folder"))
    else:
        s, disc = orig[0]; ext = output_ext(disc)
        # one job: the original disc becomes the Remix, with the mods chosen on the site (start_config); what can be
        # switched while playing is in the game (REMIX OPTIONS, R1 on the mode select screen)
        cfg = start_config()
        us = None
        if cfg['us_music']:      # the USA version's music: its .chd in roms/psx, and the European game as .chd too
            us = next((d for p, d in usa if d.kind == 'chd' and not is_remix(d)), None)
            if us is None or disc.kind != 'chd':
                us = None; cfg['us_music'] = False
                say(T("(musiques US : il faut Cool Boarders 2 USA en .chd a cote, et le jeu europeen en .chd : musiques d'origine)", "(US music: Cool Boarders 2 USA as .chd is needed next to it, and the European game as .chd: original music)"))
        code = M['encode_config'](cfg['mods'], cfg['us_music'], cfg['skins'])
        if cfg['skins']: say(T("(les tenues du code se mettent avec le site : ignorees ici)", "(outfits in the code are added by the web site: ignored here)"))
        try: open(CODE_FILE, 'w').write(code + '\n')
        except Exception: pass
        dst = os.path.join(os.path.dirname(s), OUT_BASE.replace('Remix', 'Remix v' + VERSION) + ext)
        say(T("Code : ", "Code: ") + code + "  (" + (', '.join(NAMES[f] for f in cfg['mods']) or 'no mod') + ")")
        say(T("Source : ", "Source: ") + s); say(T("Creation : ", "Writing: ") + dst)
        last = [0]
        def prog(x):
            state['p'] = x
            if pygame and x - last[0] > 0.01: last[0] = x; draw()
        try:
            n = patch(disc, dst, log=say, progress=prog, us=us, cfg=cfg)
            say((T("OK : termine (%d secteurs modifies). Mets a jour la liste des jeux.", "OK: done (%d sectors changed). Update the game list.") if BATOCERA else T("OK : termine (%d secteurs modifies). Ouvre le nouveau fichier dans ton emulateur (DuckStation, RetroArch...).", "OK: done (%d sectors changed). Open the new file in your emulator (DuckStation, RetroArch...).")) % n)
        except Exception as e:
            say(T("Erreur : ", "Error: ") + str(e))
    say(T("Appuie sur un bouton pour quitter.", "Press a button to quit."))
    if pygame:
        t0 = time.time(); pygame.event.clear()
        while time.time() - t0 < 600:
            for ev in pygame.event.get():
                if time.time() - t0 < 1.5: continue
                if ev.type in (pygame.QUIT, pygame.KEYDOWN, pygame.JOYBUTTONDOWN): _log('quit by', ev); pygame.quit(); return
            time.sleep(0.05)
        pygame.quit()
    elif not BATOCERA:
        try: input()
        except EOFError: pass

if __name__ == '__main__':
    a = sys.argv[1:]
    if len(a) >= 2 and os.path.isfile(a[0]) and a[0].lower().endswith(('.chd', '.cue', '.bin', '.iso')) and a[1].lower().endswith(('.chd', '.cue', '.bin', '.iso')):      # source dest [--code CB2-...] [--us usa.chd]  (or the old form: source dest usa.chd)
        code = a[a.index('--code') + 1] if '--code' in a else None
        usp = a[a.index('--us') + 1] if '--us' in a else (a[2] if len(a) == 3 else None)
        cfg = M['decode_config'](code) if code else None
        if cfg and usp is None: cfg['us_music'] = False
        patch(a[0], a[1], us=Disc(usp) if usp else None, cfg=cfg)
    else:
        try: main()
        except Exception:
            import traceback; err = traceback.format_exc(); _log('CRASH', err)
            try:
                import pygame
                scr = pygame.display.get_surface() or pygame.display.set_mode((640, 480))
                f = pygame.font.Font(None, 26); scr.fill((40, 10, 10)); y = 10
                for l in (['Erreur / Error (cb2remix_log.txt) :'] + err.strip().split('\n'))[-22:]:
                    scr.blit(f.render(l[:110], True, (255, 200, 190)), (10, y)); y += 22
                pygame.display.flip(); time.sleep(60)
            except Exception: pass

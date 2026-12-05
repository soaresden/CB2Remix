#!/usr/bin/env python3
"""Build the Batocera patcher: one self-contained .pygame file (template + disc module + Remix delta).
usage: python3 batocera/mkpygame.py [delta.gz] [version] [output]
       defaults: remix/cb2remix.delta.gz, the version in remix/VERSION, build/CB2_Remix_Patcher.pygame
       (+ a copy in site/remix/ for the site's installer, which writes the chosen code into it)"""
import base64, os, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
delta = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, 'remix', 'cb2remix.delta.gz')
ver = sys.argv[2] if len(sys.argv) > 2 else open(os.path.join(ROOT, 'remix', 'VERSION')).read().strip()
out = sys.argv[3] if len(sys.argv) > 3 else os.path.join(ROOT, 'build', 'CB2_Remix_Patcher.pygame')
tpl = open(os.path.join(ROOT, 'batocera', 'pygame_template.py'), encoding='utf8').read()
disc = open(os.path.join(ROOT, 'tools', 'cb2disc.py'), encoding='utf8').read()
b64 = base64.b64encode(open(delta, 'rb').read()).decode()
us = os.path.join(ROOT, 'remix', 'cb2remix_usa.delta.gz')
b64us = base64.b64encode(open(us, 'rb').read()).decode() if os.path.exists(us) else ''
msrc = open(os.path.join(ROOT, 'remix', 'modular.py'), encoding='utf8').read()
msrc = msrc[msrc.index('# ==== embeddable part'):msrc.index("if __name__ == '__main__':")]
assert "'''" not in msrc
mods = os.path.join(ROOT, 'remix', 'cb2remix_mods.json.gz')
b64m = base64.b64encode(open(mods, 'rb').read()).decode()
page = tpl.replace('__MODULAR__', msrc).replace('__MODS__', b64m).replace('__DISC__', disc).replace('__DELTA_US__', b64us).replace('__DELTA__', b64).replace('__VER__', ver)
os.makedirs(os.path.dirname(out), exist_ok=True)
open(out, 'w', encoding='utf8', newline='\n').write(page)   # LF even on Windows (Batocera is Linux; shebang)
print(out, len(page), 'octets')
# the site's copy (site/remix/, served at /remix/): the installer fetches it and writes the chosen configuration code
# into SITE_CODE before the download (Batocera path of the installer, site/remix/wizard.js)
site = os.path.join(ROOT, 'site', 'remix', 'CB2_Remix_Patcher.pygame')
if os.path.isdir(os.path.dirname(site)):
    assert page.count('SITE_CODE = ""') == 1
    open(site, 'w', encoding='utf8', newline='\n').write(page); print(site, len(page), 'octets')
# v86: the same patcher for PC (Windows, Linux, Mac): CB2_Remix_Patcher.py + LANCER.bat (Windows) in a zip
import zipfile
pc = os.path.join(os.path.dirname(out), 'CB2_Remix_Patcher_PC.zip')
bat = ('@echo off\r\ncd /d "%~dp0"\r\nwhere py >nul 2>nul && (py -3 CB2_Remix_Patcher.py) || (python CB2_Remix_Patcher.py)\r\n'
       'if errorlevel 1 (echo.& echo Python 3 est necessaire : https://www.python.org/downloads/ & pause)\r\n')
with zipfile.ZipFile(pc, 'w', zipfile.ZIP_DEFLATED) as z:
    z.writestr('CB2_Remix_Patcher.py', page)
    z.writestr('LANCER.bat', bat)
    z.writestr('LISEZMOI.txt', ('Cool Boarders 2 Remix v%s - patcheur PC\r\n\r\n'
        '1. Installe Python 3 (python.org ; sous Windows coche "Add python.exe to PATH").\r\n'
        '2. Mets ton Cool Boarders 2 (Europe) d\'origine (.chd, .bin + .cue, un .bin par piste accepte, ou .iso) dans ce dossier.\r\n'
        '3. Double-clic sur LANCER.bat (Windows) ou lance : python3 CB2_Remix_Patcher.py\r\n'
        '   Si le jeu n\'est pas dans le dossier, une fenetre te demande de le choisir.\r\n'
        '4. Le Remix est ecrit a cote : "Cool Boarders 2 Remix v%s (Europe).chd" (meme format que ton jeu : .chd,\r\n'
        '   .cue + .bin, ou .iso ; un .iso n\'a pas de musique : pas de pistes audio).\r\n'
        '   Il marche dans DuckStation / RetroArch sur PC et sur Batocera (meme fichier).\r\n'
        '   Pygame est facultatif (pip install pygame) : sans lui, tout se passe dans la console.\r\n'
        '\r\nSans rien installer : le site https://soaresden.github.io/Cb2Remix/remix/ fait le meme patch dans le navigateur.\r\n') % (ver, ver))
print(pc, os.path.getsize(pc), 'octets')

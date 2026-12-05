"""Kit PC : fabrique build/CoolBoarders2_PC_<commit>.zip pour une version GitHub.

Contenu : cb2native.exe (build/, à compiler d'abord avec build.sh) + kit/RUNME.bat, kit/RUNME.ps1, kit/LISEZMOI.txt
+ VERSION.txt + les dossiers vides customcostumes/ et customboards/ (tenues et planches perso, src/custom.c), chacun
avec son LISEZMOI.txt. AUCUNE donnée du jeu : le script refuse tout disque, BIOS, carte mémoire, image ou son.
Les .bat/.ps1/.txt passent en fins de ligne Windows ; RUNME.ps1 reçoit un BOM UTF-8 (sinon Windows PowerShell 5.1
le lit en ANSI et casse les accents).

    python tools/kit.py            (depuis port/)
"""
import datetime, os, subprocess, sys, zipfile

ICI = os.path.dirname(os.path.abspath(__file__))
PORT = os.path.dirname(ICI)
EXE = os.path.join(PORT, 'build', 'cb2native.exe')
KIT = os.path.join(PORT, 'kit')
TEXTES = ['RUNME.bat', 'RUNME.ps1', 'LISEZMOI.txt']
DOSSIERS = ['customcostumes', 'customboards']     # lus à côté de l'exe (src/custom.c)
INTERDIT = ('.chd', '.cue', '.bin', '.iso', '.img', '.mcd', '.etat', '.png', '.jpg', '.wav', '.mp4', '.str', '.xa')


def git(*a):
    try:
        return subprocess.check_output(['git', '-C', PORT] + list(a), text=True).strip()
    except Exception:
        return ''


def texte_windows(nom):
    s = open(os.path.join(KIT, nom), encoding='utf-8').read().replace('\r\n', '\n').replace('\n', '\r\n')
    b = s.encode('utf-8')
    return (b'\xef\xbb\xbf' + b) if nom.endswith('.ps1') else b


def main():
    if not os.path.exists(EXE):
        sys.exit('build/cb2native.exe absent : compiler d\'abord (CC=.../clang ./build.sh)')
    for nom in os.listdir(KIT) + [os.path.join(d, n) for d in DOSSIERS for n in os.listdir(os.path.join(KIT, d))]:
        if nom.lower().endswith(INTERDIT):
            sys.exit(f'kit/{nom} : fichier interdit dans le kit (aucune donnée du jeu)')
    commit = git('rev-parse', '--short', 'HEAD') or 'local'
    sale = bool(git('status', '--porcelain', '--', 'src', 'kit'))
    date = datetime.date.today().isoformat()
    version = f'Cool Boarders 2 PC, portage natif\r\ncommit {commit}{" (modifié)" if sale else ""}, {date}\r\n' \
              f'https://github.com/soaresden/Cb2Remix\r\n'
    sortie = os.path.join(PORT, 'build', f'CoolBoarders2_PC_{commit}.zip')
    racine = 'CoolBoarders2_PC/'
    with zipfile.ZipFile(sortie, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        z.write(EXE, racine + 'cb2native.exe')
        for nom in TEXTES:
            z.writestr(racine + nom, texte_windows(nom))
        for d in DOSSIERS:
            z.writestr(racine + d + '/LISEZMOI.txt', texte_windows(os.path.join(d, 'LISEZMOI.txt')))
        z.writestr(racine + 'VERSION.txt', version.encode('utf-8'))
    print(f'{sortie}  {os.path.getsize(sortie) / 1e6:.1f} Mo  (commit {commit}{", arbre modifié" if sale else ""})')


if __name__ == '__main__':
    main()

# Textes redessinés (exe natif) : recettes des éléments 2D du jeu refaits en vectoriel.
#
# Chaque élément (titre de l'écran des modes, bandeau…) est reconnu par l'exe à son empreinte (couleurs décodées de
# ses texels, calculées sur le disque du joueur) et redessiné à la résolution de l'écran : contours d'une police libre
# (port/polices/, OFL), couleur de remplissage ligne par ligne (les bandes et dégradés du jeu), ombre / contour.
# Ce script mesure tout cela sur les éléments d'origine et écrit port/src/hd2d_recettes.c (contours des lettres déjà
# placés, en 1/32 de texel ; couleurs ; empreintes) : aucune image du jeu, seulement des nombres.
#
# Familles : les textes d'une même écriture du jeu (les chiffres d'un même compteur, les étiquettes d'un même menu, les
# places 1st..8TH…) partagent une famille ; après la mesure, les paramètres de la famille sont unifiés (police, graisse,
# rayon du contour, ombre : médiane ; couleurs de remplissage : médiane ligne par ligne des membres de même taille et de
# même teinte) et un rapport liste les écarts corrigés. Sans cela, chaque glyphe mesuré à part a sa propre épaisseur et
# son propre blanc, et un « 33 » ressort dans « 0'33"000 ».
#
# Entrée : des vidages de l'exe (éléments 2D + mémoire vidéo), faits depuis le disque du joueur, par exemple :
#   cb2native.exe --headless 2800 --press ... --dump-2d 2700:modes.bin disque.chd
# Usage : python hd2d.py DOSSIER_DES_VIDAGES (tous les .bin du dossier sont parcourus)
#   HD2D_CACHE=fichier.pkl : cache des mesures (hors dépôt), pour ne pas recommencer l'ajustement à chaque fois.
#   HD2D_SAUF=fam1,fam2 / HD2D_SEULEMENT=fam : familles exclues / seules gardées (pour avancer par étapes).
import sys, os, struct, math, pickle, tempfile
import numpy as np
from ttf import Font

NL = chr(10)
ICI = os.path.dirname(os.path.abspath(__file__))
POL = os.path.join(ICI, '..', 'polices')
FONTS = {'changa': 'ChangaOne-Italic.ttf', 'marker': 'PermanentMarker-Regular.ttf', 'tinos': 'Tinos-Bold.ttf', 'anton': 'Anton-Regular.ttf',
         'caveat': 'CaveatBrush-Regular.ttf', 'archivo': 'ArchivoBlack-Regular.ttf', 'noto': 'NotoSans-BlackItalic.ttf',
         'liberation': 'LiberationSans-Regular.ttf',
         'knewave': 'Knewave-Regular.ttf', 'bangers': 'Bangers-Regular.ttf', 'luckiest': 'LuckiestGuy-Regular.ttf',
         'comicrelief': 'ComicRelief.ttf', 'kalam': 'Kalam-Bold.ttf', 'passion': 'PassionOne-Bold.ttf',
         'londrina': 'LondrinaSolid-Black.ttf'}
SEUIL = 0.45                                    # recouvrement (IoU) minimal du remplissage : en dessous, rejeté
VERSION_MESURE = 3                              # à monter quand fit() change (invalide le cache)

# Familles d'écriture : nom -> polices permises (plusieurs quand le jeu mélange deux dessins dans une même planche :
# lettres au pinceau et chiffres penchés de la petite police). Une famille absente d'ici n'admet qu'une police.
FAMILLES = {}
# Police de chaque famille (choisie par essai : la meilleure en moyenne et la moins rejetée sur tous les membres) ; elle
# remplace celle écrite dans le catalogue, sauf pour les textes en morceaux de polices différentes (« 8|TH »).
POLICES = {'petite': 'passion', 'bandeau12': 'knewave', 'bandeau16': 'knewave', 'bandeau24': 'knewave', 'tour': 'caveat',
           'round': 'caveat', 'etiq': 'noto', 'rank': 'luckiest', 'rank/place': 'kalam', 'stats': 'londrina', 'bulle': 'luckiest',
           'cool': 'bangers', 'cool/24': 'bangers', 'cool/25': 'bangers', 'remix': 'noto', 'hub': 'knewave', 'ready': 'knewave',
           'titre/remix': 'noto', 'replay': 'archivo', 'juges': 'anton', 'juges/gros': 'anton', 'chargement': 'comicrelief',
           'splash': 'knewave', 'type': 'luckiest', 'pilule': 'knewave', 'pilule/suffixe': 'noto', 'chargement/touche': 'noto', 'chargement/fleche': 'liberation'}
# Familles dessinées « pleines » : la planche des juges est rayée une ligne sur deux (une ligne claire, une sombre) et
# READY est chromé en dégradé : tout l'opaque est du remplissage, le contour n'est pas mesuré.
PLEIN = {'juges', 'juges/gros', 'ready', 'cool/25'}

# (texte, police, endroit dans la mémoire vidéo : page x, page y, profondeur, palette x, palette y, u0, v0, largeur,
#  hauteur ; empreinte attendue, ou None : toutes les variantes trouvées à cet endroit dont le texte s'ajuste ;
#  famille). Texte sous forme de liste : variantes essayées (« ' » ou « , »), la mieux ajustée est gardée ; police sous
#  forme de liste : idem ; tuple de polices : une par morceau du texte (« 8|TH »).
ATLAS = -1      # glyphe d'une planche de caractères : il suffit que la planche (page + palette) serve dans un vidage
CATALOGUE = [
    ('FREE STYLE', 'changa', (512, 256, 0, 768, 451, 0, 0, 128, 24), None, 'titres'),
    ('HALFPIPE', 'changa', (512, 0, 0, 768, 452, 0, 176, 112, 24), None, 'titres'),
    ('BIG AIR', 'changa', (576, 256, 0, 768, 450, 0, 96, 88, 24), None, 'titres'),
    ('2P', 'changa', (640, 256, 0, 912, 456, 0, 112, 24, 18), None, 'titres'),
    ('1P', 'changa', (576, 256, 0, 896, 456, 208, 48, 24, 18), None, 'titres'),
    ('MASTER', 'changa', (512, 256, 0, 848, 456, 168, 208, 72, 24), None, 'titres'),
    ('CONTEST', 'changa', (640, 0, 0, 832, 456, 184, 144, 72, 24), None, 'titres'),
    ('COMPETITION', 'changa', (640, 0, 0, 768, 449, 0, 0, 152, 24), None, 'titres'),
    ('LOAD', 'changa', (640, 256, 0, 800, 456, 48, 112, 56, 32), None, 'titres'),
    ('NEW', 'changa', (512, 256, 0, 784, 456, 112, 208, 56, 32), None, 'titres'),
    ('T', 'marker', (320, 0, 0, 768, 466, 0, 0, 24, 24), 0xf34f1f77, 'tour'),
    ('O', 'marker', (320, 0, 0, 768, 466, 24, 0, 24, 24), 0x7dbbaa6f, 'tour'),
    ('U', 'marker', (320, 0, 0, 768, 466, 48, 0, 24, 24), 0xd86a9f7a, 'tour'),
    ('R', 'marker', (320, 0, 0, 768, 466, 48, 0, 24, 24), 0x3815a75c, 'tour'),
    ('C', 'marker', (320, 0, 0, 768, 466, 96, 0, 24, 24), 0xedc3a33a, 'tour'),
    ('M', 'marker', (320, 0, 0, 768, 466, 120, 0, 24, 24), 0xe4d09a35, 'tour'),
    ('P', 'marker', (320, 0, 0, 768, 466, 144, 0, 24, 24), 0x44d0f7d6, 'tour'),
    ('E', 'marker', (320, 0, 0, 768, 466, 0, 24, 24, 24), 0x3411e776, 'tour'),
    ('I', 'marker', (320, 0, 0, 768, 466, 24, 24, 24, 24), 0x2582e8cc, 'tour'),
    ('N', 'marker', (320, 0, 0, 768, 466, 24, 24, 24, 24), 0x329a6e1c, 'tour'),
    ('R', 'marker', (320, 0, 0, 784, 466, 168, 0, 16, 24), 0x32c82793, 'round'),
    ('O', 'marker', (320, 0, 0, 784, 466, 184, 0, 16, 24), 0xb521c42d, 'round'),
    ('U', 'marker', (320, 0, 0, 784, 466, 200, 0, 16, 24), 0x952edd88, 'round'),
    ('N', 'marker', (320, 0, 0, 784, 466, 216, 0, 16, 24), 0x00a71f07, 'round'),
    ('D', 'marker', (320, 0, 0, 784, 466, 232, 0, 16, 24), 0xbd4ccb27, 'round'),
    ('1st STAGE', 'marker', (320, 0, 0, 816, 466, 0, 72, 72, 16), 0xde321a10, 'bandeau16'),
    ('BIG AIR', 'marker', (320, 0, 0, 832, 466, 0, 88, 100, 16), 0xed01aca0, 'bandeau16'),
    ('2nd STAGE', 'marker', (320, 0, 0, 848, 466, 72, 72, 72, 16), 0x517127f3, 'bandeau16'),
    ('PRESS START', 'marker', (320, 0, 0, 864, 465, 128, 152, 80, 16), 0x18b96f50, 'bandeau16'),
    ('BOARDER CROSS', 'marker', (320, 0, 0, 864, 466, 0, 104, 100, 16), 0xa659dc57, 'bandeau16'),
    ('FREE', 'marker', (320, 0, 0, 880, 463, 0, 112, 32, 16), 0xdf47ddde, 'bandeau16'),
    ('ALL', 'marker', (320, 0, 0, 880, 463, 64, 112, 32, 16), 0x72d8543b, 'bandeau16'),
    ('1stTRY', 'marker', (320, 0, 0, 880, 466, 168, 24, 64, 24), 0x93426fab, 'bandeau24'),
    ('2ndTRY', 'marker', (320, 0, 0, 880, 466, 160, 48, 72, 24), 0x5ddd5e97, 'bandeau24'),
    ('COMP CLEAR POINTS', 'marker', (320, 0, 0, 896, 466, 100, 88, 120, 16), 0xf51c30c8, 'bandeau16'),
    ('YOUR POINTS', 'marker', (320, 0, 0, 912, 466, 144, 72, 80, 16), 0x30414bb8, 'bandeau16'),
    ('START RANK', 'marker', (320, 0, 0, 928, 466, 100, 104, 80, 16), 0x1f52f663, 'bandeau16'),
    ('JACKET', 'caveat', (320, 0, 0, 944, 463, 0, 144, 49, 17), 0xac285a7a, 'wear'),
    ('PANTS', 'caveat', (320, 0, 0, 944, 463, 48, 144, 49, 17), 0xeadd649a, 'wear'),
    ('SPEED', 'marker', (320, 0, 0, 944, 466, 180, 104, 40, 16), 0xf89927bf, 'bandeau16'),
    ('SPIN', 'marker', (320, 0, 0, 944, 466, 0, 120, 40, 16), 0xc720705c, 'bandeau16'),
    ('FAKIE', 'marker', (320, 0, 0, 944, 466, 40, 120, 40, 16), 0x98ae99e2, 'bandeau16'),
    ('GRAB', 'marker', (320, 0, 0, 944, 466, 80, 120, 40, 16), 0x0764ab11, 'bandeau16'),
    ('DISTANCE', 'marker', (320, 0, 0, 944, 466, 120, 120, 40, 16), 0x5c26312f, 'bandeau16'),
    ('LANDING', 'marker', (320, 0, 0, 944, 466, 160, 120, 40, 16), 0xaf67ce28, 'bandeau16'),
    ('2nd STAGE RESULT', 'marker', (320, 256, 0, 768, 465, 0, 176, 128, 16), 0x28b6219c, 'bandeau16'),
    ('FAKIE', 'marker', (320, 256, 0, 832, 464, 128, 144, 40, 12), 0x8e504223, 'bandeau12'),
    ('POINT', 'marker', (320, 256, 0, 848, 465, 128, 160, 32, 12), 0x2d96a7d7, 'bandeau12'),
    ('BOARD', 'marker', (320, 256, 0, 848, 465, 80, 192, 40, 12), 0x1b5d8035, 'bandeau12'),
    ('2ndTRY', 'marker', (320, 256, 0, 848, 465, 120, 192, 40, 12), 0x24e0950b, 'bandeau12'),
    ('TIMELAG', 'marker', (320, 256, 0, 848, 465, 160, 192, 40, 12), 0x85e7dd8d, 'bandeau12'),
    ('IRIN', 'marker', (320, 256, 0, 880, 465, 200, 192, 40, 12), 0xf2ec2a47, 'bandeau12'),
    ('1st STAGE RESULT', 'marker', (320, 256, 0, 1008, 464, 0, 160, 128, 16), 0xe5cf55cf, 'bandeau16'),
    ('ROUND', 'marker', (384, 256, 0, 784, 465, 192, 36, 48, 16), 0x4b9d2cce, 'bandeau16'),
    ('CLEAR RANK', 'marker', (384, 256, 0, 816, 461, 0, 96, 80, 16), 0xc3f73b84, 'bandeau16'),
    ('1stTRY', 'marker', (384, 256, 0, 816, 465, 192, 52, 48, 16), 0x791a8bf8, 'bandeau16'),
    ('2ndTRY', 'marker', (384, 256, 0, 832, 465, 192, 68, 48, 16), 0x99e1ec85, 'bandeau16'),
    ('TIME', 'marker', (384, 256, 0, 848, 460, 80, 48, 32, 12), 0xf1c3f211, 'etiq'),
    ('RANK', 'marker', (384, 256, 0, 848, 465, 192, 0, 32, 12), 0x74ec8553, 'bandeau12'),
    ('BOARDER', 'marker', (384, 256, 0, 848, 465, 224, 0, 32, 12), 0x44095682, 'bandeau12'),
    ('1stTRY', 'marker', (384, 256, 0, 848, 465, 192, 12, 32, 12), 0x71baf7cb, 'bandeau12'),
    ('TOTAL', 'marker', (384, 256, 0, 848, 465, 224, 12, 32, 12), 0x021fb257, 'bandeau12'),
    ('TIME', 'marker', (384, 256, 0, 848, 465, 192, 112, 24, 12), 0x5d8e541d, 'bandeau12'),
    ('JICCHI', 'marker', (384, 256, 0, 880, 465, 192, 24, 48, 12), 0x7d002468, 'bandeau12'),
    ('JIN', 'marker', (384, 256, 0, 880, 465, 192, 100, 24, 12), 0xeba2b142, 'bandeau12'),
    ('NICK', 'marker', (384, 256, 0, 880, 465, 168, 160, 40, 12), 0xcb77425e, 'bandeau12'),
    ('YAGGI', 'marker', (384, 256, 0, 880, 465, 208, 160, 40, 12), 0xdba17c73, 'bandeau12'),
    ('KELLY', 'marker', (384, 256, 0, 880, 465, 0, 176, 48, 12), 0xbb002839, 'bandeau12'),
    ('CINDY', 'marker', (384, 256, 0, 880, 465, 48, 176, 40, 12), 0x91b43993, 'bandeau12'),
    ('BOSS', 'marker', (384, 256, 0, 880, 465, 88, 176, 40, 12), 0x29352bd1, 'bandeau12'),
    ('RECORD', 'marker', (384, 256, 0, 944, 460, 144, 0, 48, 12), 0x9d59b943, 'etiq'),
    ('HALFPIPE', 'changa', (512, 0, 0, 768, 452, 0, 176, 112, 24), 0x6e6dc0ae, 'titres'),
    ('FREE STYLE', 'changa', (512, 256, 0, 768, 451, 0, 0, 128, 24), 0xed9a08a6, 'titres'),
    ('NEW', 'changa', (512, 256, 0, 784, 456, 112, 208, 56, 32), 0x0a6449e5, 'titres'),
    ('MASTER', 'changa', (512, 256, 0, 848, 456, 168, 208, 72, 24), 0xb469dbb4, 'titres'),
    ('BIG AIR', 'changa', (576, 256, 0, 768, 450, 0, 96, 88, 24), 0x9c7ece2a, 'titres'),
    ('1P', 'changa', (576, 256, 0, 896, 456, 208, 48, 24, 18), 0xae6df7a4, 'titres'),
    ('COMPETITION', 'changa', (640, 0, 0, 768, 449, 0, 0, 152, 24), 0x6697afca, 'titres'),
    ('CONTEST', 'changa', (640, 0, 0, 832, 456, 184, 144, 72, 24), 0xa60884f6, 'titres'),
    ('LOAD', 'changa', (640, 256, 0, 800, 456, 48, 112, 56, 32), 0xd02a8701, 'titres'),
    ('2P', 'changa', (640, 256, 0, 912, 456, 0, 112, 24, 18), 0x1ee1aeef, 'titres'),
]
# lettres du téléviseur de l'écran des modes (planche 10 x 3 de cases 24 x 24, A..Z)
CATALOGUE += [(ch, 'tinos', (704, 256, 0, 976, 457, (k % 10) * 24, (k // 10) * 24, 24, 24), ATLAS, 'tv') for k, ch in enumerate('ABCDEFGHIJKLMNOPQRSTUVWXYZ')]
CATALOGUE += [(str(k), 'changa', (320, 256, 0, 816, 460, 24 * k, 208, 24, 24), None, 'chiffres24') for k in range(10)]

# HUD des épreuves (Big Air : tableau des points ; courses : chiffres et petite police).
CATALOGUE += [
    ('SPEED', 'marker', (320, 0, 0, 944, 466, 180, 104, 40, 16), None, 'bandeau16'),
    ('SPIN', 'marker', (320, 0, 0, 944, 466, 0, 120, 40, 16), None, 'bandeau16'),
    ('FAKIE', 'marker', (320, 0, 0, 944, 466, 40, 120, 40, 16), None, 'bandeau16'),
    ('GRAB', 'marker', (320, 0, 0, 944, 466, 80, 120, 40, 16), None, 'bandeau16'),
    ('DISTANCE', 'marker', (320, 0, 0, 944, 466, 120, 120, 40, 16), None, 'bandeau16'),
    ('LANDING', 'marker', (320, 0, 0, 944, 466, 160, 120, 40, 16), None, 'bandeau16'),
    # « Pts » des points (TRICK 2500Pts) : même police et mêmes paramètres que les chiffres voisins (famille petite)
    ('Pts', 'changa', (320, 256, 0, 976, 465, 240, 144, 16, 12), None, 'petite'),
    (['pts', 'Pts'], 'changa', (320, 0, 0, 896, 465, 232, 24, 24, 12), None, 'petite'),
]
# compteur F 49 (chiffres 12 x 16, teintés en jaune par le jeu)
CATALOGUE += [(str(k), 'changa', (384, 256, 0, 800, 460, 128 + 12 * k, 176, 12, 16), ATLAS, 'gros') for k in range(10)]
# chrono et vitesse (chiffres penchés 8 x 16, puis signes des minutes et des secondes, en forme de virgule)
CATALOGUE += [(str(k), 'changa', (384, 256, 0, 864, 461, 80 + 8 * k, 60, 8, 16), ATLAS, 'chrono') for k in range(10)]
CATALOGUE += [([',', "'"], 'changa', (384, 256, 0, 864, 461, 160, 60, 8, 16), ATLAS, 'chrono'),
              ([',,', '"'], 'changa', (384, 256, 0, 864, 461, 168, 60, 8, 16), ATLAS, 'chrono')]
CATALOGUE += [('km|/|h', ('changa', 'changa', 'changa'), (320, 256, 0, 784, 460, 168, 144, 24, 16), None, None),
              ('/|8', ('changa', 'caveat'), (320, 256, 0, 880, 460, 224, 144, 16, 16), None, None)]
# place : gros chiffre au pinceau (Caveat Brush, OFL : trait fin, boucles ouvertes ; Kalam croise le 8, Permanent Marker trop gras) + petit suffixe penché (Changa One),
# ajustés chacun dans sa partie de la case
CATALOGUE += [(t, ('caveat', 'changa'), (320, 256, 0, 864, 460, 24 * k, 232, 25, 24), ATLAS, 'places')
              for k, t in enumerate(['1|st', '2|nd', '3|rd', '4|TH', '5|TH', '6|TH', '7|TH', '8|TH'])]
# étiquettes du chrono (24 x 8 texels, lettres étroites et grasses : Anton)
CATALOGUE += [(t, 'anton', (384, 256, 0, 960, 460, u, v, 24, 8), None, 'etiq8')
              for t, u, v in [('TOTAL', 168, 36), ('SECT1', 168, 44), ('SECT2', 168, 52), ('SECT3', 112, 52)]]
# petite police manuscrite (planche ASCII 16 x 8 x 12, à partir de l'espace) : chiffres, ponctuation utile, majuscules
CATALOGUE += [(ch, 'marker', (320, 256, 0, 992, 460, (ord(ch) % 16) * 8, (ord(ch) - 32) // 16 * 12, 8, 12), ATLAS, 'petite')
              for ch in ':.-/!?' + 'ABCDEFGHIJKLMNOPQRSTUVWXYZ']
# police système du jeu (planche ASCII 16 x 6 de cases 8 x 8, blanc gras cerné de noir : temps des secteurs, menus) :
# Archivo Black (OFL), la plus proche au remplissage et à la silhouette parmi 9 polices grasses essayées
# (l'apostrophe du jeu, signe des minutes, a la forme d'une virgule : effilée vers le bas ; 92 : un ¥ à la place de
# la barre inverse)
CATALOGUE += [(',' if k == 39 else chr(k), 'archivo', (320, 256, 0, 768, 460, (k - 32) % 16 * 8, 80 + (k - 32) // 16 * 8, 8, 8), ATLAS, 'systeme')
              for k in range(33, 127) if k != 92]
# ses chiffres : penchés, ronds (Changa One ; le 0 de Permanent Marker fait une goutte)
CATALOGUE += [(ch, 'changa', (320, 256, 0, 992, 460, (ord(ch) % 16) * 8, (ord(ch) - 32) // 16 * 12, 8, 12), ATLAS, 'petite') for ch in '0123456789']

# petite police : minuscules aussi (« Press X Button or Start Button » du titre)
CATALOGUE += [(ch, 'marker', (320, 256, 0, 992, 460, (ord(ch) % 16) * 8, (ord(ch) - 32) // 16 * 12, 8, 12), ATLAS, 'petite') for ch in 'abcdefghijklmnopqrstuvwxyz']

# ---- Big Air : mots du juge (COOL / UNCOOL / STOOLIE), REPLAY ; half-pipe : panneau des juges (lettres étroites, Anton)
CATALOGUE += [
    ('COOL', 'changa', (320, 0, 0, 768, 466, 0, 0, 40, 12), None, 'cool'),
    ('UNCOOL', 'changa', (320, 0, 0, 784, 466, 40, 0, 64, 12), None, 'cool'),
    ('S|TOOLIE', 'changa', (320, 0, 0, 864, 467, 96, 180, 97, 25), None, 'cool/25'),      # grande S puis TOOLIE
    ('COOL', 'changa', (320, 0, 0, 928, 468, 128, 144, 64, 24), None, 'cool/24'),
    ('REPLAY', 'archivo', (320, 0, 0, 784, 466, 0, 48, 88, 24), None, 'replay'),
]
JUGES = (320, 0, 0, 768, 466)
CATALOGUE += [(t, 'anton', JUGES + (u, v, w, h), None, 'juges') for t, u, v, w, h in
              [('AMPLITUDE', 128, 0, 64, 12), ('LANDING', 192, 0, 56, 12), ('ROTATION', 0, 12, 64, 12), ('TECHNICAL MERIT', 64, 12, 104, 12),
               ('TOTAL', 208, 24, 40, 12), ('PTS', 176, 24, 32, 16), ('PTS', 176, 40, 24, 8), ('STANDARD MANEOUVRES', 88, 48, 136, 12)]]
CATALOGUE += [(str(k), 'anton', JUGES + (168 + 8 * k, 12, 8, 12), ATLAS, 'juges') for k in range(10)] + [('.', 'anton', JUGES + (248, 12, 8, 12), ATLAS, 'juges')]
CATALOGUE += [(str(k), 'anton', JUGES + (16 * k, 24, 16, 24), ATLAS, 'juges/gros') for k in range(10)] + [('.', 'anton', JUGES + (160, 24, 16, 24), ATLAS, 'juges/gros')]
# touches de la manette (R1 R2 L1 L2, flèches) : une planche, une palette par couleur d'affichage
for cl in range(800, 928, 16):
    CATALOGUE += [(t, 'archivo', (320, 0, 0, cl, 466, u, 16, 16, 12), ATLAS, 'touches') for t, u in [('R1', 0), ('R2', 16), ('L1', 32), ('L2', 48)]]
    # (les flèches → ← ↑ ↓ de la même planche sont des symboles dessinés, sans équivalent dans une police : laissées telles quelles)
# ---- écran du hub (BOARDER / BOARD / COURSE / START, lettres au gros pinceau), fiche du rider, options
CATALOGUE += [('BOARDER', 'knewave', (448, 256, 1, 768, 450, 0, 0, 120, 32), None, 'hub'), ('BOARD', 'knewave', (448, 256, 1, 768, 451, 0, 40, 120, 32), None, 'hub'),
              ('COURSE', 'knewave', (448, 256, 1, 768, 452, 0, 192, 96, 64), None, 'hub'), ('START', 'knewave', (576, 256, 0, 768, 463, 144, 72, 64, 48), None, 'hub'),
              ('options', 'marker', (640, 256, 0, 944, 456, 104, 112, 64, 32), None, None), ('t-1', 'caveat', (320, 0, 0, 880, 463, 96, 112, 33, 17), None, None)]
STATS = (576, 256, 0, 1008, 455)
CATALOGUE += [(t, 'lilita', STATS + (u, v, 80, 12), None, 'stats') for t, u, v in
              [('MAXSPEED', 160, 0), ('RESPONSE', 160, 12), ('STABILITY', 160, 24), ('JUMP', 160, 36), ('TECHNIQUE', 160, 48), ('POWER', 160, 60), ('BALANCE', 112, 232), ('QUICKNESS', 112, 244)]]
# (la dernière ligne et la dernière colonne de ces éléments portent un bout du voisin sur la planche : zone sans eux)
CATALOGUE += [dict(text=t, font='changa', r=r, zone=z, fam='options') for t, r, z in
              [('OPTIONS', (576, 256, 0, 896, 457, 0, 160, 89, 25), (0, 0, 89, 24)), ('VOLUME', (640, 0, 0, 800, 457, 80, 120, 105, 25), (0, 0, 100, 24)),
               ('RANKING', (640, 0, 0, 816, 457, 184, 96, 72, 24), (0, 0, 72, 23)), ('BOARD EDIT', (640, 0, 0, 848, 457, 80, 96, 105, 25), (0, 0, 104, 24)),
               ('YOUR NAME', (640, 0, 0, 880, 457, 88, 160, 97, 25), (0, 0, 96, 24)), ('AUTO SAVE', (704, 256, 0, 992, 457, 0, 72, 105, 25), (0, 0, 105, 24))]]
# ---- classements du half-pipe / free style, suffixes, chrono dans une autre palette, score du half-pipe (chiffres bulle)
CATALOGUE += [('RANKING', 'bangers', (448, 256, 0, 816, 463, 176, 192, 80, 24), None, 'rank'), ('HALFPIPE', 'bangers', (448, 256, 0, 832, 463, 0, 208, 80, 16), None, 'rank'),
              ('BEST TRICK', 'bangers', (448, 256, 0, 848, 463, 0, 192, 88, 16), None, 'rank')]
CATALOGUE += [(t, 'caveat', (448, 256, 0, 864, 463, u, v, 24, 16), None, 'rank/place') for t, u, v in [('1st', 208, 80), ('2nd', 232, 80), ('3rd', 192, 96)]]
CATALOGUE += [(ch, 'marker', (448, 256, 0, 864, 464, u, 96, 8, 16), None, 'petite16') for ch, u in [('p', 216), ('t', 224), ('s', 232)]]
CATALOGUE += [('TOTAL TRICK', 'marker', (384, 256, 0, 912, 460, 64, 132, 64, 12), None, 'etiq'), ('TRICK', 'anton', (384, 256, 0, 960, 460, 144, 36, 24, 8), None, 'etiq8')]
CATALOGUE += [(str(k), 'changa', (384, 256, 0, 992, 460, 80 + 8 * k, 60, 8, 16), ATLAS, 'chrono') for k in range(10)]
CATALOGUE += [([',', "'"], 'changa', (384, 256, 0, 992, 460, 160, 60, 8, 16), ATLAS, 'chrono'), ([',,', '"'], 'changa', (384, 256, 0, 992, 460, 168, 60, 8, 16), ATLAS, 'chrono')]
CATALOGUE += [(str(k), 'luckiest', (448, 256, 0, 784, 463, 16 * k, 0, 16, 16), ATLAS, 'bulle') for k in range(10)] + [('.', 'luckiest', (448, 256, 0, 784, 463, 160, 0, 16, 16), ATLAS, 'bulle')]
# ---- REMIX du menu des modes (lettres 24 x 22 du mod)
CATALOGUE += [(ch, 'changa', (384, 0, 0, 448, 192, 24 * k, 0, 24, 22), None, 'remix') for k, ch in enumerate('REMIX')]
# ---- recettes partielles : textes incrustés dans les images (écrans de chargement, écran titre, READY en trois bandes)
LOAD_G = (832, 0, 1, 768, 511, 64, 0, 160, 240); LOAD_D = (896, 0, 1, 768, 511, 96, 0, 160, 240)
TITRE = [((832, 0, 1, 768, 511, 64, 0, 160, 256), 0, 0), ((896, 0, 1, 768, 511, 96, 0, 160, 256), 160, 0)]
READY = [((320, 256, 0, 1008, 460, 128, v, 128, h), 0, v) for v, h in ((0, 11), (10, 6), (15, 17))]
# « 0PTS » du TOTAL TRICK : chiffres jaunes 8 x 16 (ligne v=80 de la planche jaune) et « PTS » écrit sur deux cases 8 x 16
# (le T est coupé entre les deux) : une seule zone de 16 x 8 à cheval sur les deux cases
PTS2 = [((384, 256, 0, 928, 460, 176, 76, 8, 16), 0, 0), ((384, 256, 0, 928, 460, 184, 76, 8, 16), 8, 0)]
CATALOGUE += [(str(k), 'changa', (384, 256, 0, 928, 460, 8 * k, 80, 8, 16), ATLAS, 'chrono') for k in range(10)]
CATALOGUE += [
    dict(text='PTS', font='changa', pieces=PTS2, zone=(0, 8, 16, 8), fond=[], fam='chrono'),      # fond = le transparent seul
    # GO!! (même lettrage que READY : dégradé clair, contour sombre imposé)
    dict(text='GO!!', font='knewave', r=(384, 256, 0, 768, 461, 0, 48, 80, 32), zone=(0, 0, 80, 32), fond=lambda c: c.max(-1) < 12,
         force=dict(orad=1.0, sdx=1, sdy=1, shadow=(7, 6, 6)), fam='ready'),
    dict(text=['Now Loading...', 'Now Loading..', 'Now Loading.', 'Now Loading'], font='comicrelief', r=LOAD_D, zone=(0, 14, 154, 32), texte=[0x7fff], tol=6, fam='chargement'),
    dict(text='COMMAND', font='comicrelief', r=LOAD_G, zone=(9, 168, 114, 21), texte=[0x7fff], tol=6, fam='chargement'),
    dict(text='↑+', font='liberation', r=LOAD_G, zone=(46, 188, 40, 34), texte=[0x7fff], tol=6, fam='chargement/fleche'),
    dict(text='R2', font='noto', r=LOAD_G, zone=(86, 188, 52, 34), fond=('lum', 6), fam='chargement/touche'),
    # REMIX du titre : lettres jaune-orangé en dégradé sur le logo (le « 2 » doré à gauche, le rouge au-dessus) : le texte = les
    # texels jaunes ; le contour brun n'est pas mesurable sur ce fond, il est imposé
    dict(text='REMIX', font=['noto', 'changa', 'bangers'], pieces=TITRE, zone=(218, 132, 90, 30), texte=lambda c: (c[..., 0] >= 17) & (c[..., 1] >= 11) & (c[..., 2] <= 13) & (c[..., 0] - c[..., 2] >= 9) & (c[..., 1] - c[..., 2] >= 4),
         force=dict(orad=1.0, sdx=1, sdy=1, shadow=(9, 2, 0)), fam='titre/remix'),
    dict(text='©', font='liberation', pieces=TITRE, zone=(83, 209, 14, 14), fond=('lum', 8), fam='titre/texte'),
    dict(text='1997 1998 UEP Systems,inc.', font='liberation', pieces=TITRE, zone=(100, 211, 142, 12), fond=('lum', 8), fam='titre/texte'),
    dict(text='Mod by soaresden - 11-2026', font='liberation', pieces=TITRE, zone=(93, 226, 134, 14), fond=('lum', 8), fam='titre/texte'),
    # READY chromé (dégradé bleu-blanc, contour sombre) : fond = les texels sombres ; contour imposé
    dict(text='READY', font=['kaushan', 'caveat', 'marker', 'knewave'], pieces=READY, zone=(0, 0, 128, 32), fond=lambda c: c.max(-1) < 12,
         force=dict(orad=1.0, sdx=1, sdy=1, shadow=(3, 5, 6)), fam='ready'),
    # boutons gris à texte coloré (RETRY bleu, EXIT rouge, SELECT violet) : le texte = les texels saturés
    dict(text='RETRY', font='archivo', r=(320, 256, 0, 848, 462, 196, 232, 56, 24), zone=(4, 4, 48, 16), texte='sat', tol=5, fam='boutons'),
    dict(text='EXIT', font='archivo', r=(384, 256, 0, 880, 462, 64, 188, 56, 24), zone=(4, 4, 48, 16), texte='sat', tol=5, fam='boutons'),
    dict(text='SELECT', font='archivo', r=(448, 256, 0, 864, 462, 104, 224, 56, 24), zone=(0, 2, 56, 20), texte='sat', tol=5, fam='boutons'),
    # les mêmes, grisés (bouton non sélectionné) : le fond = les couleurs du bord de la zone, tout l'opaque est du texte
    dict(text='RETRY', font='archivo', r=(320, 256, 0, 848, 462, 196, 232, 56, 24), zone=(4, 4, 48, 16), fond=None, tol=2, plein=True, fam='boutons/gris'),
    dict(text='EXIT', font='archivo', r=(384, 256, 0, 880, 462, 64, 188, 56, 24), zone=(4, 4, 48, 16), fond=None, tol=2, plein=True, fam='boutons/gris'),
    dict(text='SELECT', font='archivo', r=(448, 256, 0, 864, 462, 104, 224, 56, 24), zone=(0, 2, 56, 20), fond=None, tol=2, plein=True, fam='boutons/gris'),
]
# fiche du parcours : étiquettes peintes dans les taches vertes (fond vert texturé : 0x200 et ses variantes) ; nom du rider
VERTS = [0x200, 0x1c0, 0x1e0, 0x1a2, 0x120]
T1 = (384, 0, 0, 768, 468, 0, 0, 105, 71); T2 = (384, 0, 0, 800, 468, 0, 70, 105, 81); T3 = (384, 0, 0, 816, 468, 0, 150, 105, 35)
CATALOGUE += [dict(text=t, font='marker', r=r, zone=z, fond=VERTS, tol=2, fam='splash') for t, r, z in
              [('LENGTH', T1, (0, 3, 52, 21)), ('MAXSLOPE', T1, (0, 24, 58, 21)), ('AVESLOPE', T1, (0, 45, 57, 20)),
               ('BEST', T2, (8, 0, 58, 24)), ('TIME', T2, (0, 22, 42, 18)), ('TRICK', T2, (0, 40, 48, 17)), ('TOTAL', T2, (0, 58, 46, 18)),
               ('Pts', T2, (82, 40, 23, 17)), ('Pts', T2, (82, 58, 23, 18)), ('OFFICIAL TIME', T3, (2, 0, 102, 18))]]
CATALOGUE += [(t, 'caveat', (320, 0, 0, 768, 464, 80, 160, 49, 33), None, 'nom_rider') for t in ['YAGGI']]
# écran BOARD : types de planche, MAX, pilules du style (texte jaune saturé sur pilule bleu-gris)
CATALOGUE += [(t, 'marker', (320, 256, 0, 960, 455, u, 240, 64, 16), None, 'type') for t, u in [('TYPE-1', 0), ('TYPE-2', 64), ('TYPE-3', 128), ('SPECIAL', 192)]]
CATALOGUE += [('MAX', 'marker', (960, 256, 0, 960, 455, 160, 104, 64, 16), None, 'type')]
CATALOGUE += [dict(text=t, font='marker', r=r, zone=(4, 2, 104, 20), texte='sat', tol=9, fam='pilule') for t, r in
              [('FREESTYLE', (576, 256, 0, 896, 455, 0, 208, 112, 24)), ('ALL-AROUND', (576, 256, 0, 928, 455, 0, 232, 112, 24))]]
# pilules des parcours du free style (FREESTYLE jaune + T-1 blanc sur fond bleu-gris)
for u, v, suf in ((0, 48, 'T-1'), (96, 48, 'T-2'), (0, 72, 'T-3'), (96, 72, 'SP')):
    CATALOGUE += [dict(text='FREESTYLE', font='marker', r=(448, 256, 0, 800, 463, u, v, 96, 24), zone=(0, 2, 66, 20), texte='sat', tol=9, fam='pilule'),
                  dict(text=suf, font='marker', r=(448, 256, 0, 800, 463, u, v, 96, 24), zone=(64, 2, 32, 20), texte=[0x7fff, 0x779b, 0x7bde], tol=5, fam='pilule/suffixe')]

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


def fill_rows(rows, H):
    """lignes sans couleur : celle de la plus proche ; puis dégradé lissé [1 2 1] (le jeu alterne des bandes)"""
    rows = list(rows)
    if not any(r is not None for r in rows): return [(31, 31, 31)] * H
    for j in range(H):
        if rows[j] is None:
            k = min((k for k in range(H) if rows[k] is not None), key=lambda k: abs(k - j)); rows[j] = rows[k]
    if H >= 3:
        R0 = [np.array(r, float) for r in rows]
        rows = [tuple(int(round(v)) for v in (R0[max(0, j - 1)] + 2 * R0[j] + R0[min(H - 1, j + 1)]) / 4) for j in range(H)]
    return rows


def colors(t, c, alpha, fill, big=None):
    """couleurs mesurées : ombre (médiane des pixels sombres), lignes du remplissage (brutes, None = ligne vide), drapeaux
    de demi-transparence, teinte moyenne du remplissage (pour grouper les membres d'une famille)"""
    H = t.shape[0]; dark = alpha & ~fill
    shadow = tuple(int(round(v)) for v in np.median(c[dark], 0)) if dark.any() else (0, 0, 0)
    stp = (t & 0x8000) != 0
    stp_f = bool(stp[fill].mean() >= 0.5); stp_s = bool(stp[dark].mean() >= 0.5) if dark.any() else stp_f
    if big is None: raw = [row_color(c[j], fill[j]) for j in range(H)]
    else: raw = [row_color(c[j], fill[j] & big[j] if (fill[j] & big[j]).any() else fill[j]) for j in range(H)]   # couleur de la ligne : celle du gros morceau s'il y en a
    if fill.sum() <= 8:                                       # signe minuscule (apostrophe) : tout en sa couleur la plus
        raw = [tuple(int(v) for v in c[fill][int(np.argmax(c[fill].sum(1)))]) if r else None for r in raw]   # claire
    return dict(shadow=shadow, rows_raw=raw, rows=fill_rows(raw, H), stp_f=stp_f, stp_s=stp_s, ndark=int(dark.sum()),
                teinte=tuple(float(v) for v in c[fill].mean(0)), nfill=int(fill.sum()))


def fit(font, text, t, plein=False):
    """mesure la recette d'un élément (texels décodés t) ; plein : tout l'opaque est du remplissage (planche rayée une
    ligne sur deux, lettres chromées en dégradé) : le contour n'est pas mesuré, seulement imposé (force)"""
    H, W = t.shape; c = rgb(t); alpha = t != 0
    fill = alpha if plein else split_fill(c, alpha)          # intérieur (pas le contour ni l'ombre, clairs ou sombres)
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
    wg = 0                                                  # graisse : essayée, déforme (BIG AIR) ; gardée à 0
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
    R = dict(score=s, ombre_score=bs[0], skew=skew, track=track, box=box, C0=C, contours=contain(C, W, H, ro, sdx, sdy),
             orad=ro, sdx=sdx, sdy=sdy, wg=wg)
    R.update(colors(t, c, alpha, fill))
    return R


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


SPLITS = {'km|/|h': _kmh, '/|8': lambda x, y: 1 if x + 0.5 >= 11.0 - 0.5 * y else 0, 'S|TOOLIE': lambda x, y: 1 if x >= 17 else 0}
# morceaux de couleurs différentes : un calque (une recette) par morceau, même empreinte ; le moteur les superpose
LAYERED = {'/|8'}


def contain(C, W, H, ro, sdx, sdy, m=0.0):
    """rien de coupé : contours ramenés (homothétie, même centre) pour que remplissage + contour + ombre tiennent dans la
    case W x H (le rendu ne dessine rien hors de l'élément) ; une boîte accrochée au texel peut toucher la limite"""
    pts = np.array([p for c in C for p in flatten(c)])
    mx, my = pts.min(0); Mx, My = pts.max(0)
    lo_x, lo_y, hi_x, hi_y = ro + m, ro + m, W - ro - sdx - m, H - ro - sdy - m
    if mx >= lo_x - 1e-3 and my >= lo_y - 1e-3 and Mx <= hi_x + 1e-3 and My <= hi_y + 1e-3: return C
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
    P = []; C = []; segs_pc = []; segs_info = []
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
        Pp, Cc = place(f, seg, best[1], best[2], best[3]); P += Pp; C += Cc; segs_pc.append((Pp, Cc)); segs_info.append((seg, best[1], best[2], best[3]))
    if text in LAYERED:
        lab = np.array([[SPLITS[text](x, y) for x in range(W)] for y in range(H)])
        out = []
        for k, (Pp, Cc) in enumerate(segs_pc):
            R = finish(Pp, Cc, t, c, alpha & (lab == k), masks[k], masks[k])
            if R: out.append(R)
        if len(out) != len(segs_pc): return None
        sc = iou(raster(P, W, H) >= 0.5, fill)
        return dict(out[0], score=sc, ombre_score=min(r['ombre_score'] for r in out), layers=out, segs=segs_info)
    R = finish(P, C, t, c, alpha, fill, masks[0])
    if R: R['segs'] = segs_info
    return R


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
    R = dict(score=s, ombre_score=bs[0], skew=0, track=0, box=None, C0=C, contours=contain(C, W, H, bs[1] + max(0, wg), bs[2], bs[3]),
             orad=bs[1], sdx=bs[2], sdy=bs[3], wg=wg)
    R.update(colors(t, c, alpha, fill, big))
    return R


def c15(c, stp=False):
    v = c[0] | c[1] << 5 | c[2] << 10
    return v | 0x8000 if stp or not v else v


# ---------------------------------------------------------------- familles : paramètres unifiés, rapport des écarts
def _mediane_grille(vals, pas):
    v = sorted(vals); m = v[len(v) // 2] if len(v) % 2 else (v[len(v) // 2 - 1] + v[len(v) // 2]) / 2
    return round(m / pas) * pas


def _mode(vals):
    cnt = {}
    for v in vals: cnt[v] = cnt.get(v, 0) + 1
    return max(cnt, key=lambda k: (cnt[k], -abs(k[0]) - abs(k[1])))


def harmonise(recs, polices, rapport):
    """unifie les paramètres de chaque famille : police (contrôle), graisse, rayon du contour, ombre (médiane / mode des
    membres mesurés avec un contour), ombre et couleurs de remplissage (médiane ligne par ligne) par sous-groupe de même
    palette, même hauteur et même teinte ; puis replace les contours dans la case. Écrit les écarts dans rapport."""
    fams = {}
    for R in recs:
        if R.get('fam') and 'layers' not in R and not R.get('calque'): fams.setdefault(R['fam'].split('/')[0], []).append(R)
    for fam, G in sorted(fams.items()):
        fonts = sorted(set(R['font'] for R in G)); permises = FAMILLES.get(fam)
        for sf in sorted(set(R['fam'] for R in G)):          # une police par famille (« juges » et « juges/gros » peuvent différer)
            fs = sorted(set(R['font'] for R in G if R['fam'] == sf))
            if len(fs) > 1 and (permises is None or any(f not in permises for f in fs)): rapport.append('ERREUR famille %s : plusieurs polices %s' % (sf, fs))
        mes = [R for R in G if R['ndark'] >= 3] or G
        orad = _mediane_grille([R['orad'] for R in mes], 0.5); wg = _mediane_grille([R['wg'] for R in mes], 0.25)
        sdx, sdy = _mode([(R['sdx'], R['sdy']) for R in mes])
        shadow = tuple(int(round(v)) for v in np.median([R['shadow'] for R in mes], 0))
        # sous-groupes de couleurs : même palette, même hauteur, teinte moyenne proche (écart <= 5/31 par canal)
        sg = []
        for R in G:
            key = (R['cx'], R['cy'], R['h'])
            for s in sg:
                if s['key'] == key and all(abs(a - b) <= 5 for a, b in zip(s['teinte'], R['teinte'])): s['m'].append(R); break
            else: sg.append(dict(key=key, teinte=R['teinte'], m=[R]))
        for s in sg:
            H = s['key'][2]; raw = []
            for j in range(H):
                v = [R['rows_raw'][j] for R in s['m'] if R['rows_raw'][j] is not None]
                raw.append(tuple(int(round(x)) for x in np.median(v, 0)) if v else None)
            rows = fill_rows(raw, H)
            for R in s['m']: R['rows_fam'] = rows
        ecarts = []
        for R in G:
            d = []
            if R['orad'] != orad: d.append('contour %.1f>%.1f' % (R['orad'], orad))
            if R['wg'] != wg: d.append('graisse %+.2f>%+.2f' % (R['wg'], wg))
            if (R['sdx'], R['sdy']) != (sdx, sdy): d.append('ombre (%d,%d)>(%d,%d)' % (R['sdx'], R['sdy'], sdx, sdy))
            if max(abs(a - b) for a, b in zip(R['shadow'], shadow)) > 2: d.append('ombre couleur %s>%s' % (R['shadow'], shadow))
            dr = max(max(abs(a - b) for a, b in zip(x, y)) for x, y in zip(R['rows'], R['rows_fam']))
            if dr > 2: d.append('remplissage ecart %d/31' % dr)
            if d: ecarts.append('%s %08x : %s' % (R['text'], R['sum'], ', '.join(d)))
            R.update(orad=orad, wg=wg, sdx=sdx, sdy=sdy, shadow=shadow, rows=R['rows_fam'])
        aligne(G, polices, rapport)
        for R in G: R['contours'] = contain(R['C0'], R['w'], R['h'], orad + max(0, wg), sdx, sdy)
        rapport.append('famille %-10s %3d membres  police %-8s graisse %+.2f  contour %.1f  ombre (%d,%d) %s  %d groupes de couleurs  %d écarts corrigés' % (
            fam, len(G), '+'.join(fonts), wg, orad, sdx, sdy, shadow, len(sg), len(ecarts)))
        for e in ecarts: rapport.append('    ' + e)


# ---------------------------------------------------------------- alignement : ligne de base et haut des capitales communs, accrochés au texel
# Dans le jeu, les glyphes d'une même planche ne sont pas tous à la même hauteur dans leur case (le « 3 » du chrono est
# plus court que le « 0 », « SECT1 » est un demi-texel plus bas que ses chiffres). Ces écarts ne sont pas reproduits :
# par groupe (famille, taille de case), les glyphes seuls partagent la ligne de base, le haut des capitales, la pente,
# et chaque caractère sa boîte en x (médianes) ; un texte garde sa ligne de base et sa hauteur de capitale arrondies,
# ou celles qu'ALIGNE impose au groupe (étiquettes et valeurs d'une même ligne du HUD). Ligne de base et haut des
# capitales tombent sur des texels entiers (un pixel entier en x2, x3 et x4 : pas de bord flou), les côtés sur des
# demi-texels ; les rondes ne dépassent pas (bas et hauts identiques au pixel). Les minuscules sont posées d'après les
# métriques de la police (hauteur d'x, jambages) ; un jambage qui sortirait de la case est comprimé.
ALIGNE = {('chrono', 16): (2, 15), ('systeme', 8): (1, 7), ('etiq8', 8): (1, 7), ('petite', 12): (1, 10)}   # (haut des capitales, ligne de base)
# colonnes du HUD de course (correction d'affichage seule : l'exe décale les cases à l'écran, le jeu ne change pas) : les
# valeurs des lignes SECT1-3 (cases 8 x 8 à partir de x + 28 de l'étiquette, pas 8) sont posées à x + 34, au même x que
# la valeur de TIME (étiquette TIME de 32 texels, SECT de 24) ; le bloc RECORD (valeurs à x + 24) est déjà aligné
COLONNES = [(('SECT1', 'SECT2', 'SECT3'), 'etiq8', 8, 8, 28, 8, 8, 6)]   # (textes ancres, famille, case w, h, dx de la 1re, pas, nombre, décalage)


def _arr(v, pas=1.0): return round(v / pas) * pas


def _cap(font):
    """hauteur de capitale et d'x (unités de la police) : haut du H (sinon du 0) et du x"""
    def top(ch):
        g = font.cmap.get(ord(ch), 0); ys = [py for c in font.contours(g) for _, py, _ in c]
        return max(ys) if ys else None
    cap = top('H') or top('0') or font.upem * 0.7; xh = top('x') or cap * 0.72
    return cap, xh


def cap_texte(font, text, track):
    """haut des capitales d'un texte (unités de la police) : le plus haut de ses chiffres et majuscules (sinon le haut du
    texte : rien n'est écrasé au-dessus), et hauteur d'x de la police"""
    tops = []; allt = []
    for ch, cs in zip(text, layout_g(font, text, track)):
        ys = [y for c in cs for _, y, _ in c]
        if not ys: continue
        allt.append(min(ys))
        if ch.isdigit() or ch.isupper(): tops.append(min(ys))
    cap = -(min(tops) if tops else min(allt) if allt else -font.upem * 0.7)
    return cap, _cap(font)[1]


def layout_g(font, text, track):
    """contours du texte, glyphe par glyphe (unités de la police, y vers le bas, ligne de base y = 0)"""
    out = []; x = 0
    for ch in text:
        g = font.cmap.get(ord(ch), 0)
        out.append([[(x + px, -py, on) for px, py, on in c] for c in font.contours(g)])
        x += font.advance(g) + track * font.upem
    return out


def etendue(font, text, skew, track):
    """boîte (unités de la police) du texte penché de skew"""
    pts = [(x - skew * y, y) for cs in layout_g(font, text, track) for c in cs for x, y, _ in c]
    return min(p[0] for p in pts), min(p[1] for p in pts), max(p[0] for p in pts), max(p[1] for p in pts)


def pose(font, text, skew, track, T):
    """contours du texte penchés de skew puis passés par T(x, y) -> (X, Y) texels ; renvoie polygones, contours (avec
    drapeaux sur / hors courbe) et n° de glyphe de chaque contour"""
    polys = []; C = []; gi = []
    for k, cs in enumerate(layout_g(font, text, track)):
        for c in cs:
            c2 = [(x - skew * y, y, on) for x, y, on in c]
            C.append([T(x, y) + (on,) for x, y, on in c2]); polys.append([T(x, y) for x, y in flatten(c2)]); gi.append(k)
    return polys, C, gi


def pose_texte(font, text, skew, track, X0, X1, Yc, Yb, cap, lo_y, hi_y):
    """texte posé d'après ses métriques : capitales de Yc à Yb (ligne de base), x de X0 à X1 (boîte d'encre) ; ce qui
    dépasse au-dessus des capitales ou au-dessous de la ligne de base et sortirait de la case est comprimé.
    Renvoie (polygones, contours, n° de glyphe), (compression haute, compression basse)"""
    mx, my, Mx, My = etendue(font, text, skew, track)
    s = (Yb - Yc) / cap; sx = (X1 - X0) / max(1e-6, Mx - mx)
    top, bot = Yb + my * s, Yb + My * s; ka = kd = 1.0
    if bot > hi_y + 1e-6: kd = max(0.0, (hi_y - Yb) / (bot - Yb))
    if top < lo_y - 1e-6: ka = max(0.0, (Yc - lo_y) / (Yc - top))
    def T(x, y):
        Y = Yb + y * s
        if Y > Yb: Y = Yb + (Y - Yb) * kd
        elif Y < Yc: Y = Yc - (Yc - Y) * ka
        return (X0 + (x - mx) * sx, Y)
    return pose(font, text, skew, track, T), (ka, kd)


def pose_boite(font, text, skew, track, X0, Y0, X1, Y1):
    """texte dont la boîte d'encre penchée est mise exactement dans (X0, Y0, X1, Y1) : hauts et bas identiques"""
    mx, my, Mx, My = etendue(font, text, skew, track)
    sx = (X1 - X0) / max(1e-6, Mx - mx); sy = (Y1 - Y0) / max(1e-6, My - my)
    return pose(font, text, skew, track, lambda x, y: (X0 + (x - mx) * sx, Y0 + (y - my) * sy))


def aplanir(C, gi, lignes, tol):
    """chaque glyphe dont le bas ou le haut tombe à tol près d'une ligne (base, capitales, x) y est amené exactement :
    plus de dépassement des rondes, bas et hauts identiques au pixel"""
    out = list(C)
    for k in range(max(gi) + 1 if gi else 0):
        idx = [i for i, g in enumerate(gi) if g == k]
        pts = [p for i in idx for p in flatten(C[i])]
        if not pts: continue
        y0 = min(p[1] for p in pts); y1 = max(p[1] for p in pts)
        n0 = min(lignes, key=lambda L: abs(L - y0)); n1 = min(lignes, key=lambda L: abs(L - y1))
        n0 = n0 if abs(n0 - y0) <= tol else y0; n1 = n1 if abs(n1 - y1) <= tol else y1
        if (n0, n1) == (y0, y1) or n1 - n0 < 0.5 or y1 - y0 < 1e-6: continue
        a = (n1 - n0) / (y1 - y0)
        for i in idx: out[i] = [(x, n0 + (y - y0) * a, on) for x, y, on in C[i]]
    return out


def _tol(Yc, Yb): return 0.05 * (Yb - Yc) + 0.15


def aligne(G, fonts, rapport):
    """membres G d'une famille (paramètres déjà unifiés) : contours replacés, par groupe (famille, taille de case)"""
    groupes = {}
    for R in G:
        if R.get('calque') or 'layers' in R or not R.get('pk'): continue
        groupes.setdefault((R['fam'], R['w'], R['h']), []).append(R)
    for (fam, W, H), M in sorted(groupes.items()):
        ro = M[0]['orad'] + max(0, M[0]['wg']); sdx, sdy = M[0]['sdx'], M[0]['sdy']
        lo_y, hi_y, lo_x, hi_x = ro, H - ro - sdy, ro, W - ro - sdx
        Yb_max, Yc_min = math.floor(hi_y + 1e-6), math.ceil(lo_y - 1e-6)
        force = ALIGNE.get((fam, H)); info = {}; notes = []
        def bornes(Yc, Yb):
            Yb = int(min(Yb, Yb_max)); Yc = int(max(Yc, Yc_min))
            if Yb <= Yc: Yc = max(Yc_min, Yb - 1)
            return Yc, Yb
        def xb(x0, x1):
            a = max(_arr(x0, 0.5), lo_x); b = min(_arr(x1, 0.5), hi_x)
            if b - a < 0.5: a, b = max(lo_x, (a + b) / 2 - 0.25), min(hi_x, (a + b) / 2 + 0.25)
            return a, b
        for R in M:                                           # mesures implicites : ligne de base, hauteur de capitale
            if R.get('box') is None or isinstance(R['pk'], tuple): continue
            font = fonts[R['pk']]; cap, xh = _cap(font) if len(R['text']) == 1 else cap_texte(font, R['text'], R['track'])
            mx, my, Mx, My = etendue(font, R['text'], R['skew'], R['track'])
            x0, y0, x1, y1 = R['box']; sy = (y1 - y0) / max(1e-6, My - my)
            info[id(R)] = dict(font=font, cap=cap, xh=xh, Yb=y0 - my * sy, Hc=cap * sy, x0=x0, x1=x1, y0=y0, y1=y1)
        seuls = [R for R in M if id(R) in info and len(R['text']) == 1]
        textes = [R for R in M if id(R) in info and len(R['text']) > 1]
        morceaux = [R for R in M if R.get('segs') and id(R) not in info and not R.get('calque')]
        if seuls:                                             # planche de caractères : paramètres communs du groupe
            caps = [R for R in seuls if R['text'].isdigit() or R['text'].isupper()] or seuls
            Yb = _arr(np.median([info[id(R)]['Yb'] for R in caps])); Hc = max(1, _arr(np.median([info[id(R)]['Hc'] for R in caps])))
            if force: Hc, Yb = force[1] - force[0], force[1]
            Yc, Yb = bornes(Yb - Hc, Yb)
            skew = _mode([(R['skew'], 0) for R in seuls])[0]
            xbox = {}
            for ch in set(R['text'] for R in seuls):
                mm = [R for R in seuls if R['text'] == ch]
                xbox[ch] = xb(np.median([info[id(R)]['x0'] for R in mm]), np.median([info[id(R)]['x1'] for R in mm]))
            dmax = 0.0
            for R in seuls:
                ch = R['text']; I = info[id(R)]; font = I['font']; a, b = xbox[ch]
                if ch.isdigit() or ch.isupper():              # capitale : boîte commune exactement
                    _, C, gi = pose_boite(font, ch, skew, 0, a, Yc, b, Yb); box = (a, Yc, b, Yb)
                elif ch.islower():                            # minuscule : métriques de la police, jambages compris
                    (_, C, gi), (ka, kd) = pose_texte(font, ch, skew, 0, a, b, Yc, Yb, I['cap'], lo_y, hi_y)
                    s = (Yb - Yc) / I['cap']; C = aplanir(C, gi, [Yb, Yc, Yb - I['xh'] * s], _tol(Yc, Yb)); box = (a, Yc, b, Yb)
                    if min(ka, kd) < 0.999: notes.append('%s comprimé %.2f/%.2f' % (ch, ka, kd))
                else:                                         # ponctuation : sa propre boîte, arrondie au texel
                    y0, y1 = bornes(_arr(I['y0']), _arr(I['y1']))
                    if y1 <= y0: y1 = y0 + 1
                    _, C, gi = pose_boite(font, ch, skew, 0, a, y0, b, y1); box = (a, y0, b, y1)
                dmax = max(dmax, abs(I['y1'] - box[3]), abs(I['y0'] - box[1]))
                R.update(C0=C, box=box, skew=skew)
            rapport.append('    aligné %-12s %2dx%2d : %3d glyphes  capitales y %d-%d  pente %.2f  écart max %.2f texel%s' % (
                fam, W, H, len(seuls), Yc, Yb, skew, dmax, '  (ALIGNE)' if force else ''))
        for R in textes:                                      # texte entier : sa ligne de base et ses capitales arrondies
            I = info[id(R)]; font = I['font']
            if not any(ch.isalnum() for ch in R['text']):     # ponctuation seule (« ,, » : le signe des secondes) : sa boîte, arrondie
                y0, y1 = bornes(_arr(I['y0']), _arr(I['y1'])); a, b = xb(I['x0'], I['x1'])
                _, C, gi = pose_boite(font, R['text'], R['skew'], R['track'], a, y0, b, y1 if y1 > y0 else y0 + 1)
                R.update(C0=C, box=(a, y0, b, y1)); rapport.append('    aligné %-12s %2dx%2d : %-14s boîte y %d-%d' % (fam, W, H, R['text'], y0, y1)); continue
            Yb, Hc = (force[1], force[1] - force[0]) if force else (_arr(I['Yb']), max(1, _arr(I['Hc'])))
            Yc, Yb = bornes(Yb - Hc, Yb); a, b = xb(I['x0'], I['x1'])
            (_, C, gi), (ka, kd) = pose_texte(font, R['text'], R['skew'], R['track'], a, b, Yc, Yb, I['cap'], lo_y, hi_y)
            s = (Yb - Yc) / I['cap']; C = aplanir(C, gi, [Yb, Yc, Yb - I['xh'] * s], _tol(Yc, Yb))
            R.update(C0=C, box=(a, Yc, b, Yb))
            rapport.append('    aligné %-12s %2dx%2d : %-14s capitales y %d-%d (étaient %.2f-%.2f)%s%s' % (
                fam, W, H, R['text'], Yc, Yb, I['Yb'] - I['Hc'], I['Yb'], '  (ALIGNE)' if force else '', '  comprimé %.2f/%.2f' % (ka, kd) if min(ka, kd) < 0.999 else ''))
        if morceaux:                                          # texte en morceaux (places « 1st ») : par morceau, boîte commune au groupe
            n = min(len(R['segs']) for R in morceaux)
            for i in range(n):
                vals = []
                for R in morceaux:
                    seg, skew, track, box = R['segs'][i]; pk = R['pk'][i] if isinstance(R['pk'], tuple) else R['pk']
                    font = fonts[pk]; cap, xh = cap_texte(font, seg, track); mx, my, Mx, My = etendue(font, seg, skew, track)
                    sy = (box[3] - box[1]) / max(1e-6, My - my); vals.append((box[1] - my * sy, cap * sy))
                Yb = _arr(np.median([v[0] for v in vals])); Hc = max(1, _arr(np.median([v[1] for v in vals])))
                Yc, Yb = bornes(Yb - Hc, Yb)
                for R in morceaux:
                    seg, skew, track, box = R['segs'][i]; pk = R['pk'][i] if isinstance(R['pk'], tuple) else R['pk']
                    font = fonts[pk]; cap, xh = cap_texte(font, seg, track); a, b = xb(box[0], box[2])
                    (_, C, gi), (ka, kd) = pose_texte(font, seg, skew, track, a, b, Yc, Yb, cap, lo_y, hi_y)
                    s = (Yb - Yc) / cap; C = aplanir(C, gi, [Yb, Yc, Yb - xh * s], _tol(Yc, Yb))
                    R.setdefault('_C', []).extend(C)
                rapport.append('    aligné %-12s %2dx%2d : morceau %d (%s)  capitales y %d-%d  %d membres' % (fam, W, H, i, '/'.join(R['segs'][i][0] for R in morceaux), Yc, Yb, len(morceaux)))
            for R in morceaux: R['C0'] = R.pop('_C')
        for nte in notes: rapport.append('        ' + nte)


# ---------------------------------------------------------------- cache des mesures (hors dépôt)
def cache_path(): return os.environ.get('HD2D_CACHE') or os.path.join(tempfile.gettempdir(), 'hd2d_cache.pkl')


def mesure(fonts, text, fk, t, h, cache, plein=False):
    """meilleure mesure parmi les variantes de texte et de police ; mise en cache par (texte, police, empreinte, taille)"""
    textes = text if isinstance(text, list) else [text]
    polices = fk if isinstance(fk, list) else [fk]
    best = None
    for tx in textes:
        for pk in polices:
            key = (VERSION_MESURE, tx, str(pk), h, t.shape[1], t.shape[0]) + ((True,) if plein else ())
            R = cache[key] if key in cache else False
            if R is False or (R and '|' in tx and 'segs' not in R):       # (segs : boîtes des morceaux, ajoutées après les premières mesures)
                R = fit([fonts[k] for k in pk] if isinstance(pk, tuple) else fonts[pk], tx, t, plein)
                cache[key] = R; cache['_dirty'] = True
            if R and (not best or R['score'] > best['score']): best = dict(R, text=tx.replace('|', ''), font=str(pk) if isinstance(pk, tuple) else pk, pk=pk)
    return best


def present(els, r, want):
    """l'élément r est-il dessiné dans ce vidage ? (ATLAS : il suffit que sa planche serve)"""
    if want == ATLAS and any((e['px'], e['py'], e['dp'], e['cx'], e['cy']) == r[:5] for e in els): return True
    return any(min(e['u0'], e['u1']) == r[5] and min(e['v0'], e['v1']) == r[6] and abs(e['u1'] - e['u0']) + 1 == r[7]
               and abs(e['v1'] - e['v0']) + 1 == r[8] and (e['px'], e['py'], e['dp'], e['cx'], e['cy']) == r[:5] for e in els)


# ---------------------------------------------------------------- glyphes des petites polices ailleurs dans la mémoire vidéo
# Le jeu recopie ses planches de caractères (petite police 8 x 12, police système 8 x 8) à d'autres endroits et avec
# d'autres palettes (écran titre, chargements). Un glyphe y est reconnu à la forme exacte de ses texels opaques, comparée
# à la planche de référence ; il reçoit le même texte, la même police et la même famille.
PLANCHES = [('petite', (320, 256, 0, 992, 460), lambda k: ((k % 16) * 8, (k - 32) // 16 * 12, 8, 12), lambda ch: 'changa' if ch.isdigit() else 'marker'),
            ('systeme', (320, 256, 0, 768, 460), lambda k: ((k - 32) % 16 * 8, 80 + (k - 32) // 16 * 8, 8, 8), lambda ch: 'archivo')]


def auto_glyphes(dumps, deja):
    out = []
    for fam, page, cell, police in PLANCHES:
        ref = {}; w, h = cell(65)[2:]
        for els, vr in dumps:
            if not any((e['px'], e['py'], e['dp'], e['cx'], e['cy']) == page for e in els): continue
            for k in range(33, 127):
                if k == 92: continue
                u, v, _, _ = cell(k); t = decode(vr, page + (u, v, w, h)); m = (t != 0)
                if m.sum() < 3 or m.all(): continue
                ref.setdefault(m.tobytes(), ',' if (k == 39 and fam == 'systeme') else chr(k))
            if ref: break
        if not ref: continue
        vus = set()
        for els, vr in dumps:
            for e in els:
                u0, u1 = sorted((e['u0'], e['u1'])); v0, v1 = sorted((e['v0'], e['v1']))
                if u1 - u0 + 1 != w or v1 - v0 + 1 != h: continue
                r = (e['px'], e['py'], e['dp'], e['cx'], e['cy'], u0, v0, w, h)
                if r[:5] == page or r in vus: continue
                vus.add(r)
                t = decode(vr, r); ch = ref.get((t != 0).tobytes())
                if ch is None: continue
                hh = fnv(t)
                if (hh, w, h) in deja: continue
                deja.add((hh, w, h)); out.append((ch, police(ch), r, hh, fam))
    print(len(out), 'glyphes reconnus hors des planches de référence')
    return out


# ---------------------------------------------------------------- recettes partielles (texte incrusté dans une image)
def fond_masque(tz, fond, tol=3, texte=None):
    """texels du fond de la zone. texte = couleurs du texte (15 bits) : tout le reste est fond ; fond = ('lum', n) : canal
    le plus fort <= n ; liste de couleurs 15 bits : proches (tol par canal) ; None : couleurs du bord de la zone"""
    c = rgb(tz)
    if callable(texte): return ~texte(c) | (tz == 0)                           # prédicat sur les couleurs (r, g, b en 0..31)
    if callable(fond): return fond(c) | (tz == 0)
    if texte == 'sat': return (c.max(-1) - c.min(-1) <= tol) | (tz == 0)      # texte = les texels colorés (bouton gris)
    if texte is not None:
        T = np.array([[f & 31, (f >> 5) & 31, (f >> 10) & 31] for f in texte], float); m = np.zeros(tz.shape, bool)
        for f in T: m |= (np.abs(c - f) <= tol).all(-1)
        return ~m | (tz == 0)
    if isinstance(fond, tuple) and fond[0] == 'lum': return (c.max(-1) <= fond[1]) | (tz == 0)
    if fond is None:
        bord = np.concatenate([tz[0], tz[-1], tz[:, 0], tz[:, -1]])
        fond = sorted(set(int(v) & 0x7fff for v in bord))
    F = np.array([[f & 31, (f >> 5) & 31, (f >> 10) & 31] for f in fond], float)
    m = np.zeros(tz.shape, bool)
    for f in F: m |= (np.abs(c - f) <= tol).all(-1)
    return m | (tz == 0)


def mesure_partielle(ent, dumps, fonts, cache, seen):
    """ent : dict(text, font, r | pieces=[(r, dx, dy)], zone=(x, y, w, h), want, fam, fond | texte, tol, force). Une recette par morceau
    d'image que la zone recouvre ; empreinte = texels décodés de la partie de la zone qui tombe dans le morceau."""
    pieces = ent.get('pieces') or [(tuple(ent['r']), 0, 0)]; zx, zy, zw, zh = ent['zone']; want = ent.get('want')
    variants = {}
    for els, vr in dumps:
        if not all(present(els, tuple(r), None) for r, _, _ in pieces): continue
        dec = [decode(vr, tuple(r)) for r, _, _ in pieces]
        W = max(dx + r[7] for r, dx, _ in pieces); H = max(dy + r[8] for r, _, dy in pieces)
        canvas = np.zeros((H, W), np.uint16)
        for t, (r, dx, dy) in zip(dec, pieces): canvas[dy:dy + r[8], dx:dx + r[7]] = t
        tz = canvas[zy:zy + zh, zx:zx + zw].copy(); hz = fnv(tz)
        if want is not None and hz != want: continue
        variants.setdefault(hz, (tz, dec))
    out = []
    nom = ent['text'] if isinstance(ent['text'], str) else '/'.join(ent['text'])
    if not variants: print('  absent  %-14s (partielle)' % nom); return out
    for hz, (tz, dec) in variants.items():
        t = tz.copy(); t[fond_masque(tz, ent.get('fond'), ent.get('tol', 3), ent.get('texte'))] = 0
        if (t != 0).sum() < 4: print('  rejeté %-14s %08x (zone vide hors du fond)' % (nom, hz)); continue
        R = mesure(fonts, ent['text'], ent['font'], t, hz, cache, ent.get('plein') or ent.get('fam') in PLEIN)
        if not R or R['score'] < SEUIL: print('  rejeté %-14s %08x %s' % (nom, hz, R and round(R['score'], 2))); continue
        if ent.get('force'):                                  # contour / ombre imposés (fond trop sombre pour les mesurer)
            R.update(ent['force']); R['contours'] = contain(R['C0'], zw, zh, R['orad'] + max(0, R['wg']), R['sdx'], R['sdy'])
        print('%-18s %08x  recouvrement %.2f  silhouette %.2f  penche %.2f  espace %.2f  contour %.1f  ombre (%d,%d)  graisse %+.2f  %s (partielle)' % (
            R['text'], hz, R['score'], R['ombre_score'], R['skew'], R['track'], R['orad'], R['sdx'], R['sdy'], R['wg'], ent.get('fam') or ''))
        for tp, (r, dx, dy) in zip(dec, pieces):
            ox, oy = zx - dx, zy - dy
            x0, y0, x1, y1 = max(0, ox), max(0, oy), min(r[7], ox + zw), min(r[8], oy + zh)
            if x1 <= x0 or y1 <= y0: continue
            hp = fnv(tp[y0:y1, x0:x1])
            if (hp, zw, zh) in seen: continue
            seen.add((hp, zw, zh))
            out.append(dict(R, text=R['text'], font=R['font'], w=zw, h=zh, sum=hp, fam=ent.get('fam'), cx=r[3], cy=r[4], calque=False, ew=r[7], eh=r[8], ox=ox, oy=oy))
    return out


def charge_polices(): return {k: Font(v if os.path.isabs(v) else os.path.join(POL, v)) for k, v in FONTS.items()}


def main():
    import glob
    dump_dir = sys.argv[1]
    fonts = charge_polices()
    dumps = [load_dump(f) for f in sorted(glob.glob(os.path.join(dump_dir, '*.bin')))]
    print(len(dumps), 'vidages')
    cache = {}
    if os.path.exists(cache_path()):
        try: cache = pickle.load(open(cache_path(), 'rb'))
        except Exception: cache = {}
    cache['_dirty'] = False
    recs = []; seen = set(); rapport = []
    deja = set((e[3], e[2][7], e[2][8]) for e in CATALOGUE if isinstance(e, tuple) and e[3] not in (None, ATLAS))
    catalogue = CATALOGUE + auto_glyphes(dumps, deja)
    sauf = [f for f in os.environ.get('HD2D_SAUF', '').split(',') if f]       # familles laissées de côté (commits par étapes)
    seulement = [f for f in os.environ.get('HD2D_SEULEMENT', '').split(',') if f]
    def garde(fam):
        fam = fam or ''
        if seulement and not any(fam == f or fam.startswith(f + '/') for f in seulement): return False
        return not any(fam == f or fam.startswith(f + '/') for f in sauf)
    for ent in catalogue:
        if not garde(ent.get('fam') if isinstance(ent, dict) else (ent[4] if len(ent) > 4 else None)): continue
        if isinstance(ent, dict):
            if ent.get('fam') in POLICES: ent = dict(ent, font=POLICES[ent['fam']])
            recs += mesure_partielle(ent, dumps, fonts, cache, seen); continue
        text, fk, r, want = ent[:4]; fam = ent[4] if len(ent) > 4 else None
        if fam in POLICES and not isinstance(fk, tuple): fk = POLICES[fam]
        r = tuple(r); found = {}
        for els, vr in dumps:
            if not present(els, r, want): continue
            t = decode(vr, r); h = fnv(t)
            if want is not None and want != ATLAS and h != want: continue
            if not (t != 0).any(): continue
            if h not in found: found[h] = t
        nom = text if isinstance(text, str) else '/'.join(text)
        for h, t in found.items():
            if (h, r[7], r[8]) in seen: continue
            R = mesure(fonts, text, fk, t, h, cache, fam in PLEIN)
            if not R or R['score'] < SEUIL:
                print('  rejeté %-14s %08x %s' % (nom, h, R and round(R['score'], 2))); continue
            seen.add((h, r[7], r[8]))
            for L in R.get('layers', [R]): L.update(text=R['text'], font=R['font'], w=r[7], h=r[8], sum=h, fam=fam, cx=r[3], cy=r[4], calque='layers' in R)
            print('%-18s %08x  recouvrement %.2f  silhouette %.2f  penche %.2f  espace %.2f  contour %.1f  ombre (%d,%d)  graisse %+.2f  %s' % (
                R['text'], h, R['score'], R['ombre_score'], R['skew'], R['track'], R['orad'], R['sdx'], R['sdy'], R['wg'], fam or ''))
            recs += R.get('layers', [R])
        if not found: print('  absent  %-14s' % nom)
        if cache.get('_dirty') and len(cache) % 25 == 0: pickle.dump(cache, open(cache_path(), 'wb')); cache['_dirty'] = False
    if cache.get('_dirty'): pickle.dump(cache, open(cache_path(), 'wb'))
    harmonise(recs, fonts, rapport)
    print(NL + 'Familles (paramètres unifiés) :'); print(NL.join(rapport))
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
        L.append('    { 0x%08xu, %d, %d, p%d, n%d, %d, r%d, 0x%04x, %d, %d, %d, %d, %d, %d, %d, %d },   /* %s%s */' % (
            R['sum'], R['w'], R['h'], i, i, len(R['contours']), i, c15(R['shadow'], R['stp_s']), R['sdx'], R['sdy'],
            int(round(R['orad'] * 16)), int(round(R['wg'] * 16)), R.get('ew', R['w']), R.get('eh', R['h']), R.get('ox', 0), R.get('oy', 0),
            R['text'], ' (%s)' % R['fam'] if R.get('fam') else ''))
    L.append('};')
    L.append('const int hd2d_nrecettes = %d;' % len(recs))
    cols = []                                                 # colonnes du HUD : recettes ancres (étiquettes) et décalage des cases de leur ligne
    for textes, fam, cw, ch, dx, pas, n, decal in COLONNES:
        for R in recs:
            if R['text'] in textes and R.get('fam') == fam and not R.get('calque'):
                cols.append('    { 0x%08xu, %d, %d, %d, %d, %d, %d, %d, %d },   /* %s */' % (R['sum'], R['w'], R['h'], cw, ch, dx, pas, n, decal, R['text']))
    L.append('')
    L.append('/* Colonnes du HUD (affichage seul) : sur la ligne d\'une étiquette ancre, les cases cw x ch posées à x + dx, x + dx + pas, ... sont décalées de decal texels. */')
    L.append('const Hd2dColonne hd2d_colonnes[] = {')
    L += cols or ['    { 0, 0, 0, 0, 0, 0, 0, 0, 0 },']
    L.append('};')
    L.append('const int hd2d_ncolonnes = %d;' % len(cols))
    open(path, 'w', encoding='utf-8', newline=NL).write(NL.join(L) + NL)
    print(path, len(recs), 'recettes')


if __name__ == '__main__':
    main()

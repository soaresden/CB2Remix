# Planches en liste 2D (mod `boardlist`) : l'écran BOARD (carrousel 3D de planches qui tournent, puis l'écran DESIGN)
# devient une seule liste verticale : chaque ligne montre le motif de la planche à plat (son image du jeu, déjà en
# VRAM) et son nom ; Haut / Bas choisissent la planche, Gauche / Droite le motif de la ligne, X valide, Triangle /
# Rond annulent.
#
# MAIN_SEL : func_8006A998(ots, joueur) (écran BOARD) copie la planche 0x8005740A et le motif 0x80057410 (joueur 2 :
# 0x80057414 / 0x8005741A) dans ses cases de travail 0x8007D03C + 2 j / 0x8007D040 + 2 j, appelle en boucle
# func_8006B2D0 (carrousel : 0 = annulé) puis func_8006CED4 (DESIGN : 1 = validé, sinon retour au carrousel) et, à
# 1, recopie les cases dans les mots du jeu. Ici :
#   - 0x8006AB74 `jal func_8006B2D0` -> `jal blist` (même convention : 0 = annulé, 1 = cases écrites) ;
#   - 0x8006AB88 `jal func_8006CED4` -> `addiu v0, zero, 1` (validé : l'appelant recopie les cases).
#   Les deux fonctions n'ont pas d'autre appelant (ni saut ni pointeur dans aucun fichier, vérifié) : elles sont
#   mortes et leur place reçoit le code (en évitant les mots que changent les mods max et special, que l'écran
#   REMIX remet à l'origine quand on les coupe).
# Le modèle du jeu (lu dans le carrousel) : planche = style x 4 + type (style 0 FREE STYLE, 1 ALL-AROUND, 2 ALPINE ;
# type 0..2 TYPE-1..3, 3 SPECIAL), motif = style x 6 + k (k 0..5, choisi sur l'écran DESIGN), 18 + style pour une
# SPECIAL, 23 pour la planche du joueur (« custom », éditée dans BDEDIT : 0x80057452 = son style, 0x80057454 son
# type, -1 sans planche ; proposée dans les modes 2, 5, 7, 8 au-dessus du TYPE-1 de son style). Une SPECIAL n'est
# proposée que si le bit du style est mis dans 0x80057442 (ou si le mod special est en place : son mot 0x3405FFFF
# en 0x8006C5C8, lu dans la mémoire pour suivre l'interrupteur de l'écran REMIX). Mode 7 (half-pipe) : le jeu ne
# laisse pas changer de style, la liste ne montre que celui de la planche.
# Liste : lignes (planche, motif fixe ou 0xFF, k) dans le cadre de pile ; k de départ = motif actuel % 6. Image :
# motif d, dd = d < 16 ? d : d - 16 ; page 8 bits x = d % 4 >= 2 ? 896 : 768, y = d < 16 ? 0 : 256 ; palette
# (768, 491 + d) ; u = (dd % 2) x 128, v = (dd / 4) x 64 ; la face du dessus (128 x 32) en POLY_FT4, liée à l'entrée 10
# de l'OT comme les flèches du jeu (func_8005C490). Textes : func_8005E784 (ots, prims, chaîne, x, y, couleur, police).
# Image : fond func_8005C2AC(ots, p, 12), titre func_8006ED18(ots, p, 16, 24, 10), badge 1P / 2P func_8005CEF8 en
# 2 joueurs (mode 3), en haut à droite ; func_8005BFD0(ots) termine l'image. Manette : en 2 joueurs, l'écran du
# joueur 2 recopie les mots de sa manette sur ceux du joueur 1 (comme le jeu) ; Haut / Bas lisent le mot de répétition
# 0x8007D182, le reste les appuis 0x8007D186. Sons : 1 = ligne, 3 = motif, 4 = valider, 5 = retour.
# Limite : la ligne MAX du mod max (son drapeau est dans le code de max, pas à une adresse fixe) n'est pas proposée.
import struct
from asm import asm

OVL = 0x8005AEA8
MS = '/MAIN_SEL.BIN'
CALL1, CALL1_ORIG = 0x8006AB74, 0x0C01ACB4     # jal func_8006B2D0
CALL2, CALL2_ORIG = 0x8006AB88, 0x0C01B3B5     # jal func_8006CED4
DEAD = (0x8006B2D0, 0x8006E940)
# place du code, entre les mots que changent max (0x8006B544, 0x8006B68C, 0x8006BA80, 0x8006D38C...) et special (0x8006B4F0)
BLOCKS = {'A': (0x8006B690, 0x8006BA80), 'B': (0x8006CED4, 0x8006D38C), 'C': (0x8006B2D0, 0x8006B4F0)}
DATA, DATA_END = 0x8006E65C, 0x8006E940        # fin de func_8006CED4 (après 0x8006E658, max)
SPECIAL_SITE, SPECIAL_ON = 0x8006C5C8, 0x3405FFFF
SPECIAL_ORIG = 0x94A57442
# présentation (écran 320 x 240 ; les primitives sont centrées : x - 160, y - 120)
Y0, RH = 44, 15                 # première ligne, hauteur d'une ligne
IX, IW, IH = 112, 56, 14        # image de la planche
MX = 100                        # marque '>' de la ligne choisie
HX, TX = 12, 176                # nom du style (1re ligne du style), nom du type ('-' de la police : un trait haut)
TY = 10                         # y du texte par rapport à la ligne (la police du jeu dessine au-dessus de son y)
FONT = 1
BX, BY = 230, 12            # badge 1P / 2P (le carrousel le met en 16, 32 : ici sur le nom du 1er style)
ON, OFF = 0x808080, 0x404040
STRS = [('s_free', b'FREE STYLE'), ('s_all', b'ALL AROUND'), ('s_alp', b'ALPINE'), ('s_t1', b'TYPE 1'), ('s_t2', b'TYPE 2'),
        ('s_t3', b'TYPE 3'), ('s_sp', b'SPECIAL'), ('s_cu', b'CUSTOM'), ('s_mk', b'>')]
# pile de blist
FR = 0xA0
ROWS = 0x20                     # 13 lignes x 4 octets : planche, motif fixe (0xFF : au choix), k, 0
LI, LY, LB, LF, LOT = 0x58, 0x5C, 0x60, 0x64, 0x68   # ligne, y, planche, motif fixe, entrée de l'OT
SAVE = 0x70                     # s0..s7, fp, ra


def H(a): return ((a + 0x8000) >> 16) & 0xffff
def L(a): return a - (((a + 0x8000) >> 16) << 16)


def data():
    """chaînes (ASCII, 0 final), alignées sur 4 octets, et table des noms (style 0..2, type 0..3, custom)"""
    b = bytearray(); lab = {}
    for k, s in STRS:
        lab[k] = DATA + len(b); b += s + b'\0'
        b += bytes(-len(b) % 4)
    lab['t_sty'] = DATA + len(b)
    for k in ('s_free', 's_all', 's_alp'): b += struct.pack('<I', lab[k])
    lab['t_typ'] = DATA + len(b)
    for k in ('s_t1', 's_t2', 's_t3', 's_sp'): b += struct.pack('<I', lab[k])
    return bytes(b), lab


def code(lab):
    R = lambda o: f'{o}(sp)'
    S = ['blist:', f'addiu sp, sp, -{FR}'] + [f'sw {r}, {SAVE + 4 * i}(sp)' for i, r in enumerate('s0 s1 s2 s3 s4 s5 s6 s7 fp ra'.split())]
    S += ['move s0, a0', 'sll s1, a1, 16', 'sra s1, s1, 16', 'sll t0, s1, 1',
          'lui s4, 0x8008', 'addiu s4, s4, -12228', 'addu s4, s4, t0',          # 0x8007D03C + 2 j : planche
          'lui s5, 0x8008', 'addiu s5, s5, -12224', 'addu s5, s5, t0',          # 0x8007D040 + 2 j : motif
          f'addiu s6, sp, {ROWS}',
          # SPECIAL : fp = bits des styles permis
          'lui t0, 0x8005', 'lhu fp, 0x7442(t0)', f'lui t1, {H(SPECIAL_SITE)}', f'lw t1, {L(SPECIAL_SITE)}(t1)',
          f'lui t2, {SPECIAL_ON >> 16:#x}', f'ori t2, t2, {SPECIAL_ON & 0xffff:#x}', 'bne t1, t2, bl1', 'lw t9, 0x7420(t0)', 'addiu fp, zero, 7',
          # styles : t4 .. t5 - 1 (mode 7 : celui de la planche)
          'bl1:', 'lh t3, 0(s4)', 'move t4, zero', 'addiu t5, zero, 3', 'sra t3, t3, 2', 'addiu t1, zero, 7', 'bne t9, t1, bl2', 'nop',
          'move t4, t3', 'addiu t5, t3, 1',
          # planche du joueur (custom) : t6 = son style (modes 2, 5, 7, 8), sinon -1 ; t7 = son type
          'bl2:', 'addiu t6, zero, -1', 'lh t7, 0x7454(t0)', 'addiu t1, zero, 2', 'beq t9, t1, bl3', 'addiu t1, zero, 5', 'beq t9, t1, bl3',
          'addiu t1, t9, -7', 'sltiu t1, t1, 2', 'beqz t1, bl4', 'nop', 'bl3:', 'lh t6, 0x7452(t0)',
          # k de départ : motif % 6 (0 pour les SPECIAL et la custom)
          'bl4:', 'lh t8, 0(s5)', 'nop', 'slti t1, t8, 18', 'bnez t1, bl5', 'nop', 'move t8, zero',
          'bl5:', 'slti t1, t8, 6', 'bnez t1, bl6', 'nop', 'j bl5', 'addiu t8, t8, -6',
          'bl6:', 'move s3, zero', 'move t0, s6',
          'bls:', 'slt t1, t4, t5', 'beqz t1, blc', 'sll t2, t4, 2',
          'bne t4, t6, blt', 'addu t1, t2, t7', 'sb t1, 0(t0)', 'addiu t1, zero, 23', 'sb t1, 1(t0)', 'sb zero, 2(t0)', 'addiu t0, t0, 4', 'addiu s3, s3, 1',
          'blt:', 'move t3, zero',
          'bly:', 'addu t1, t2, t3', 'sb t1, 0(t0)', 'addiu t1, zero, 0xFF', 'sb t1, 1(t0)', 'sb t8, 2(t0)',
          'addiu t1, zero, 3', 'bne t3, t1, blz', 'srlv t1, fp, t4', 'andi t1, t1, 1', 'beqz t1, bln', 'addiu t1, t4, 18', 'sb t1, 1(t0)',
          'blz:', 'addiu t0, t0, 4', 'addiu s3, s3, 1',
          'bln:', 'addiu t3, t3, 1', 'slti t1, t3, 4', 'bnez t1, bly', 'nop', 'j bls', 'addiu t4, t4, 1',
          # curseur : la ligne de la planche actuelle (custom : la ligne 23)
          'blc:', 'move s2, zero', 'lh t1, 0(s4)', 'lh t2, 0(s5)', 'move t3, zero', 'move t0, s6', 'xori t2, t2, 23', 'sltiu t2, t2, 1',
          'blf:', 'slt t4, t3, s3', 'beqz t4, frame', 'lbu t4, 0(t0)', 'lbu t5, 1(t0)', 'bne t4, t1, blg', 'xori t5, t5, 23', 'sltiu t5, t5, 1',
          'bne t5, t2, blg', 'nop', 'j frame', 'move s2, t3',
          'blg:', 'addiu t3, t3, 1', 'j blf', 'addiu t0, t0, 4']
    A = S
    # ---- une image
    S = ['frame:', 'jal 0x8005DAC4', 'nop',
          'move a0, s0', 'lui a1, 0x8006', 'lw a1, -29172(a1)', 'jal 0x8005C2AC', 'addiu a2, zero, 12',
          'move a0, s0', 'move a1, v0', 'addiu a2, zero, 16', 'addiu a3, zero, 24', 'addiu t0, zero, 10', 'jal 0x8006ED18', 'sw t0, 0x10(sp)',
          'move s7, v0', 'lui t0, 0x8005', 'lw t0, 0x7420(t0)', 'addiu t1, zero, 3', 'bne t0, t1, fr1', 'move a0, s0',
          'move a1, s7', f'addiu a2, zero, {BX}', f'addiu a3, zero, {BY}', 'addiu t0, zero, 10', 'sw t0, 0x10(sp)', 'sw s1, 0x14(sp)', 'addiu t0, zero, 1',
          'jal 0x8005CEF8', 'sw t0, 0x18(sp)', 'move s7, v0',
          # entrée 10 de l'OT courante : *(ots + 20 i + 4) + 40
          'fr1:', 'jal 0x8002E228', 'nop', 'sll t0, v0, 2', 'addu t0, t0, v0', 'sll t0, t0, 2', 'addu t0, t0, s0', 'lw t0, 4(t0)', 'nop',
          'addiu t0, t0, 40', f'sw t0, {LOT}(sp)', f'sw zero, {LI}(sp)']
    # boucle des lignes
    S += ['row:', f'lw t9, {LI}(sp)', 'nop', 'slt t0, t9, s3', 'beqz t0, pad', 'sll t0, t9, 2', 'addu t0, t0, s6',
          'lbu t1, 0(t0)', 'lbu t2, 1(t0)', 'lbu t3, 2(t0)',
          # t8 = y de la ligne (écran)
          f'addiu t8, zero, {RH}', 'mult t9, t8', 'mflo t8', f'addiu t8, t8, {Y0}',
          f'sw t8, {LY}(sp)', f'sw t1, {LB}(sp)', f'sw t2, {LF}(sp)',
          # motif d (t4) : fixe, sinon style x 6 + k
          'move t4, t2', 'addiu t5, zero, 0xFF', 'bne t2, t5, rw1', 'srl t5, t1, 2', 'sll t4, t5, 2', 'sll t5, t5, 1', 'addu t4, t4, t5', 'addu t4, t4, t3',
          'rw1:', 'addiu t5, zero, 23', 'beq t4, t5, rwt', 'nop',
          # POLY_FT4 en s7
          f'lui t5, {ON >> 16 | 0x2C00:#x}', f'ori t5, t5, {ON & 0xffff:#x}', 'beq t9, s2, rw2', 'nop', f'lui t5, {OFF >> 16 | 0x2C00:#x}', f'ori t5, t5, {OFF & 0xffff:#x}',
          'rw2:', 'sw t5, 4(s7)',
          f'addiu t5, t8, -120', 'sll t5, t5, 16', f'ori t6, t5, {(IX - 160) & 0xffff:#x}', 'sw t6, 8(s7)', f'ori t6, t5, {(IX + IW - 160) & 0xffff:#x}', 'sw t6, 0x10(s7)',
          f'addiu t5, t8, {IH - 120}', 'sll t5, t5, 16', f'ori t6, t5, {(IX - 160) & 0xffff:#x}', 'sw t6, 0x18(s7)', f'ori t6, t5, {(IX + IW - 160) & 0xffff:#x}', 'sw t6, 0x20(s7)',
          # dd, u, v
          'slti t5, t4, 16', 'move t6, t4', 'bnez t5, rw3', 'nop', 'addiu t6, t4, -16',
          'rw3:', 'andi t7, t6, 1', 'sll t7, t7, 7', 'srl t6, t6, 2', 'sll t6, t6, 6',          # t7 = u, t6 = v
          'sb t7, 0xC(s7)', 'sb t6, 0xD(s7)', 'sb t7, 0x1C(s7)', 'addiu t5, t6, 31', 'sb t5, 0x1D(s7)', 'sb t5, 0x25(s7)',
          'addiu t5, t7, 127', 'sb t5, 0x14(s7)', 'sb t6, 0x15(s7)', 'sb t5, 0x24(s7)',
          # palette (768, 491 + d), page : 8 bits, x 768 / 896, y 0 / 256
          'addiu t5, t4, 491', 'sll t5, t5, 6', 'ori t5, t5, 48', 'sh t5, 0xE(s7)',
          'andi t5, t4, 2', 'sll t5, t5, 0', 'addiu t5, t5, 0x8C', 'slti t6, t4, 16', 'bnez t6, rw4', 'nop', 'addiu t5, t5, 0x10',
          'rw4:', 'sh t5, 0x16(s7)',
          # lien : OT[10]
          f'lw t0, {LOT}(sp)', 'lui t6, 0xFF', 'lw t5, 0(t0)', 'ori t6, t6, 0xFFFF', 'and t7, t5, t6', 'lui t1, 0x0900', 'or t7, t7, t1', 'sw t7, 0(s7)',
          'lui t1, 0xFF00', 'and t5, t5, t1', 'and t7, s7, t6', 'or t5, t5, t7', 'sw t5, 0(t0)', 'addiu s7, s7, 40',
          # textes : style (1re ligne du style ou de la liste), type ou CUSTOM, marque
          'rwt:', f'lw t1, {LB}(sp)', f'lw t2, {LF}(sp)', f'lw t9, {LI}(sp)', 'srl t3, t1, 2', 'beqz t9, rw5', 'nop',
          'addiu t0, s6, -4', 'sll t5, t9, 2', 'addu t0, t0, t5', 'lbu t5, 0(t0)', 'nop', 'srl t5, t5, 2', 'beq t5, t3, rw6', 'nop',
          'rw5:', 'sll t5, t3, 2', f'lui t0, {H(lab["t_sty"])}', 'addu t0, t0, t5', f'lw a2, {L(lab["t_sty"])}(t0)', 'move a0, s0', 'move a1, s7',
          f'addiu a3, zero, {HX}', f'lw t0, {LY}(sp)', 'sw zero, 0x14(sp)', f'addiu t0, t0, {TY}', 'sw t0, 0x10(sp)', f'addiu t0, zero, {FONT}',
          'jal 0x8005E784', 'sw t0, 0x18(sp)', 'move s7, v0',
          'rw6:', f'lw t1, {LB}(sp)', f'lw t2, {LF}(sp)', 'andi t3, t1, 3', 'sll t3, t3, 2', f'lui t0, {H(lab["t_typ"])}', 'addu t0, t0, t3',
          f'lw a2, {L(lab["t_typ"])}(t0)', 'addiu t5, zero, 23', 'bne t2, t5, rw7', 'nop', f'lui a2, {H(lab["s_cu"])}', f'addiu a2, a2, {L(lab["s_cu"])}',
          'rw7:', 'move a0, s0', 'move a1, s7', f'addiu a3, zero, {TX}', f'lw t0, {LY}(sp)', 'sw zero, 0x14(sp)', f'addiu t0, t0, {TY}', 'sw t0, 0x10(sp)',
          f'addiu t0, zero, {FONT}', 'jal 0x8005E784', 'sw t0, 0x18(sp)', 'move s7, v0',
          f'lw t9, {LI}(sp)', 'nop', 'bne t9, s2, rw8', 'move a0, s0', 'move a1, s7', f'lui a2, {H(lab["s_mk"])}', f'addiu a2, a2, {L(lab["s_mk"])}',
          f'addiu a3, zero, {MX}', f'lw t0, {LY}(sp)', 'sw zero, 0x14(sp)', f'addiu t0, t0, {TY}', 'sw t0, 0x10(sp)', f'addiu t0, zero, {FONT}',
          'jal 0x8005E784', 'sw t0, 0x18(sp)', 'move s7, v0',
          'rw8:', f'lw t9, {LI}(sp)', 'nop', 'addiu t9, t9, 1', 'j row', f'sw t9, {LI}(sp)']
    B = S
    # ---- fin de l'image, manette
    S = ['pad:', 'lui at, 0x8006', 'sw s7, -29172(at)', 'jal 0x8005BFD0', 'move a0, s0',
          'lui t0, 0x8005', 'lw t0, 0x7420(t0)', 'addiu t1, zero, 3', 'bne t0, t1, pd1', 'addiu t1, zero, 1', 'bne s1, t1, pd1', 'lui t0, 0x8008',
          'lhu t1, -11896(t0)', 'lhu t2, -11904(t0)', 'lhu t3, -11900(t0)', 'sh t1, -11898(t0)', 'sh t2, -11906(t0)', 'sh t3, -11902(t0)',
          'pd1:', 'lui t0, 0x8008', 'lhu s7, -11898(t0)', 'lhu t9, -11902(t0)', 'sll t0, s2, 2', 'addu t0, t0, s6',
          'andi t1, s7, 0x40', 'beqz t1, pd2', 'andi t1, s7, 0x30',
          # X : cases de travail, 1
          'lbu t1, 0(t0)', 'lbu t2, 1(t0)', 'lbu t3, 2(t0)', 'sh t1, 0(s4)', 'addiu t4, zero, 0xFF', 'bne t2, t4, pdx', 'srl t1, t1, 2',
          'sll t2, t1, 2', 'sll t1, t1, 1', 'addu t2, t2, t1', 'addu t2, t2, t3',
          'pdx:', 'sh t2, 0(s5)', 'addiu a0, zero, 4', 'jal 0x80015BFC', 'addiu a1, zero, 127', 'j out', 'addiu v0, zero, 1',
          'pd2:', 'beqz t1, pd3', 'nop', 'addiu a0, zero, 5', 'jal 0x80015BFC', 'addiu a1, zero, 127', 'j out', 'move v0, zero',
          # Haut / Bas (répétition) : ligne ; Gauche / Droite : motif de la ligne
          'pd3:', 'andi t1, t9, 0x1000', 'beqz t1, pd4', 'andi t1, t9, 0x4000', 'addiu s2, s2, -1', 'bgez s2, pdm', 'nop', 'addiu s2, s3, -1', 'j pdm', 'nop',
          'pd4:', 'beqz t1, pd5', 'nop', 'addiu s2, s2, 1', 'slt t1, s2, s3', 'bnez t1, pdm', 'nop', 'move s2, zero',
          'pdm:', 'addiu a0, zero, 1', 'jal 0x80015BFC', 'addiu a1, zero, 127', 'j frame', 'nop',
          'pd5:', 'andi t1, s7, 0xA000', 'beqz t1, frame', 'lbu t2, 1(t0)', 'addiu t4, zero, 0xFF', 'bne t2, t4, frame', 'lbu t3, 2(t0)',
          'andi t1, s7, 0x2000', 'beqz t1, pd6', 'addiu t3, t3, -1', 'addiu t3, t3, 2',
          'pd6:', 'bgez t3, pd7', 'slti t1, t3, 6', 'addiu t3, zero, 5', 'addiu t1, zero, 1', 'pd7:', 'bnez t1, pd8', 'nop', 'move t3, zero',
          'pd8:', 'sb t3, 2(t0)', 'addiu a0, zero, 3', 'jal 0x80015BFC', 'addiu a1, zero, 127', 'j frame', 'nop',
          # ra d'abord : `jr ra` juste après `lw ra` lirait l'ancien ra (délai de chargement du R3000)
          'out:', f'lw ra, {SAVE + 36}(sp)'] + [f'lw {r}, {SAVE + 4 * i}(sp)' for i, r in enumerate('s0 s1 s2 s3 s4 s5 s6 s7 fp'.split())] + ['jr ra', f'addiu sp, sp, {FR}']
    C = S
    lb = dict(lab); lb.update({k: 0 for k in ('frame', 'pad', 'out', 'blist')})
    for _ in range(3):                      # les blocs sautent les uns vers les autres : étiquettes en plusieurs passes
        out = []
        for name, blk in (('A', A), ('B', B), ('C', C)):
            c, l = asm(blk, BLOCKS[name][0], lb); lb.update(l)
            assert c[-1][0] < BLOCKS[name][1], (name, hex(c[-1][0]))
            out += c
    return out, lb


def ops(disc):
    d = disc.read_file(MS)
    w = lambda a: struct.unpack_from('<I', d, a - OVL)[0]
    assert w(CALL1) == CALL1_ORIG and w(CALL2) == CALL2_ORIG and w(CALL1 + 4) == 0x02002821 and w(CALL2 + 4) == 0x02002821
    assert w(SPECIAL_SITE) == SPECIAL_ORIG
    db, lab = data()
    c, l = code(lab)
    assert DATA + len(db) <= DATA_END
    out = [['w', MS, a - OVL, w(a), n] for a, n in c]
    out += [['w', MS, DATA + i - OVL, w(DATA + i), struct.unpack_from('<I', db, i)[0]] for i in range(0, len(db), 4)]
    out.append(['w', MS, CALL1 - OVL, CALL1_ORIG, (3 << 26) | ((l['blist'] >> 2) & 0x3ffffff)])
    out.append(['w', MS, CALL2 - OVL, CALL2_ORIG, 0x24020001])
    return out


if __name__ == '__main__':
    db, lab = data(); c, l = code(lab)
    print(len(c), 'mots', 'données', len(db), {k: hex(l[k]) for k in ('blist', 'frame', 'pad')})

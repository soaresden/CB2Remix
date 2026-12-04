# Choix du rider rapide (mod `ridersel`) : écran BOARDER (MAIN_SEL) sans la présentation, changement de rider
# immédiat, barres de stats pleines tout de suite, et Haut / Bas pour changer de rangée dans la grille 2 x 5 de crew.
#
# Boucle de l'écran BOARDER : sel_drawBoarderStats (0x80061020, appelée par le hub func_80060200). Gauche / Droite
# (s4 = 1 / -1) lancent un glissement de 10 images (s5 = image, table de 10 pas copiée de 0x8007A32C en sp + 48,
# position 0x8007C400) : à la 4e image la position passe à -/+4096, le rider change (func_80063E7C, crochet navB de
# crew en 0x80061570 ; modèle func_80064A08) et les barres repartent de 0 ; la manette n'est pas lue pendant le
# glissement. Changements :
#   - 0x80061540 `li v0, 4` -> 1 et 0x800615C0 `li v1, 10` -> 1 : le rider change dès la 1re image et le glissement
#     s'arrête là ; 0x80061558 `sw v0, 0(a1)` -> `sw zero` : la position revient à 0 (le rider est en place).
#   - barres (sp + 32, 6 demi-mots, + 8 par image jusqu'à 9 x stat) : + 0x400 par image à l'ouverture (0x800612DC),
#     dans la boucle (0x80061494) et à la sortie (0x800618EC) : pleines en une image (9 x stat < 0x400 + marge 16 bits).
#   - présentation func_80064300 (le rider se tourne, 2e animation, cri, musique baissée, 10 images d'attente) :
#     appels en 0x80061700 (X sur un rider >= 4 : Boss, Gray, Snowman ; 5 avec le mod crew, qui ouvre WEAR pour Boss)
#     et 0x8006231C (après l'écran WEAR) -> nop. Elle n'a pas d'autre appelant (ni saut ni pointeur dans aucun
#     fichier, vérifié) : son début devient la place du code ci-dessous (avant le premier mot que crew y change,
#     0x800643D4 ; max change des mots plus loin). Elle ne laisse aucun état (volume remis, compteur de rotation
#     0x8007C412 que la boucle fait de toute façon tourner).
#   - Haut / Bas (si le mod crew est là : son crochet navB est en place en 0x80061570, sinon rien ne change) : la
#     lecture des appuis `lhu v1, 0xD186(v1)` en 0x80061628 devient `jal rpad`. La grille de crew : 10 cases dans
#     l'ordre de la liste (YAGGI JIN CINDY IRIN JICCHI / NICK KELLY BOSS GRAY SNOWMAN), case = ACUR + 3 pour un alias
#     de crew, sinon rider (< 4) ou rider + 3. Bas = Droite (rider suivant), Haut = Gauche, répétés une image sur deux
#     (le jeu traite l'appui, glisse une image, relit) jusqu'à avoir avancé de 5 cases (même colonne, autre rangée) ;
#     les riders verrouillés sont sautés par le jeu lui-même : au-delà de 5, on reste si la case est dans l'autre
#     rangée, sinon un pas en arrière si on est passé par l'autre rangée, sinon (autre rangée toute verrouillée) on
#     continue jusqu'au départ ; arrêt dès que le rider n'avance plus (bloqué ou revenu au départ). Pendant le saut,
#     les vrais appuis sont ignorés (les riders dont le modèle se charge du CD le rallongent : ~25 images au pire).
#     État dans sp + 0x44 du cadre de sel_drawBoarderStats (mot jamais utilisé par la fonction) :
#     0x5250 << 16 | autre rangée vue << 9 | sens << 8 | distance << 4 | case de départ, remis à 0 à la fin.
#   En 2 joueurs, l'écran du joueur 2 recopie déjà les mots de sa manette sur ceux du joueur 1 avant 0x80061628 ;
#   le rider lu est 0x8007B310 + 2 x joueur (sp + 0x48).
import struct
from asm import asm
import crew

OVL = 0x8005AEA8
MS = '/MAIN_SEL.BIN'
NAV_SITE, NAV_ORIG = 0x80061570, 0x0C018F9F           # jal func_80063E7C (crew : jal navB)
PAD_SITE = 0x80061628                                  # lhu v1, -0x2E7A(v1) : appuis 0x8007D186
CODE, CODE_END = 0x80064300, 0x800643D4                # début de la présentation, morte avec ce mod
CODE2, CODE2_END = 0x80064400, 0x800644B4              # suite (0x800643D4 / 0x800643FC : crew ; 0x800644B4 : max)
STATE = 0x44                                           # sp + 0x44 du cadre de sel_drawBoarderStats
MAGIC = 0x5250
FILL = 0x400
WORDS = [   # (adresse, mot d'origine, nouveau mot)
    (0x80061540, 0x24020004, 0x24020001),              # li v0, 4 -> 1 : changement à la 1re image
    (0x80061558, 0xACA20000, 0xACA00000),              # sw v0, 0(a1) -> sw zero, 0(a1) : position 0
    (0x800615C0, 0x2403000A, 0x24030001),              # li v1, 10 -> 1 : fin du glissement
    (0x800612DC, 0x24630008, 0x24630000 | FILL),       # barres à l'ouverture
    (0x80061494, 0x24630008, 0x24630000 | FILL),       # barres dans la boucle
    (0x800618EC, 0x24630008, 0x24630000 | FILL),       # barres à la sortie
    (0x80061700, 0x0C0190C0, 0x00000000),              # jal func_80064300 (riders >= 4)
    (0x8006231C, 0x0C0190C0, 0x00000000),              # jal func_80064300 (après WEAR)
]


def H(a): return ((a + 0x8000) >> 16) & 0xffff
def L(a): return a - (((a + 0x8000) >> 16) << 16)


def code():
    S = ['rpad:', 'lhu v1, -11898(v1)',                         # appuis du jeu (v1 = 0x8008)
         f'lui t1, {H(NAV_SITE):#x}', f'lw t1, {L(NAV_SITE)}(t1)', f'lui t2, {NAV_ORIG >> 16:#x}', f'ori t2, t2, {NAV_ORIG & 0xffff:#x}',
         'beq t1, t2, rpz', 'lhu t1, 0x48(sp)',                 # pas de crew : comme le jeu
         f'lui t2, {H(crew.ACUR):#x}', f'lw t2, {L(crew.ACUR)}(t2)', 'sll t1, t1, 1', 'lui t3, 0x8008', 'addu t3, t3, t1',
         'lh t3, -19696(t3)',                                    # rider sous le curseur (0x8007B310 + 2 x joueur)
         'bnez t2, rp1', 'addiu t4, t2, 3', 'slti t4, t3, 4', 'bnez t4, rp1', 'move t4, t3', 'addiu t4, t3, 3',
         'rp1:', f'lw t0, {STATE}(sp)', f'ori t3, zero, {MAGIC:#x}', 'srl t2, t0, 16', 'beq t2, t3, rpa', 'andi t5, t0, 15',
         # pas de saut en cours : Haut / Bas viennent d'être appuyés ?
         'andi t1, v1, 0x5000', 'beqz t1, rpz', 'andi t1, v1, 0x4000', 'sll t3, t3, 16', 'or t0, t3, t4',
         'beqz t1, rpu', 'ori v1, zero, 0x8000', 'ori t0, t0, 0x100', 'ori v1, zero, 0x2000',
         'rpu:', 'jr ra', f'sw t0, {STATE}(sp)',
         'rpe:', f'sw zero, {STATE}(sp)',
         'rpz:', 'jr ra', 'nop']
    S2 = [  # saut en cours : t7 = cases parcourues dans le sens du saut (0..9), t8 = avant le dernier pas,
            # t1 / t2 = rangée de la case / du départ ; 0x200 = déjà passé par l'autre rangée
         'rpa:', 'andi t6, t0, 0x100', 'bnez t6, rpf', 'subu t7, t4, t5', 'subu t7, t5, t4',
         'rpf:', 'bgez t7, rpg', 'srl t8, t0, 4', 'addiu t7, t7, 10',
         'rpg:', 'andi t8, t8, 15', 'slt t9, t8, t7', 'beqz t9, rpe', 'slti t1, t4, 5',   # pas avancé (bloqué, revenu au départ) : fin
         'slti t2, t5, 5', 'slti t9, t7, 5', 'bnez t9, rpn', 'addiu t9, t7, -5',             # moins de 5 : on continue
         'beqz t9, rpe', 'nop',                                                               # 5 : arrivé
         'bne t1, t2, rpe', 'andi t9, t0, 0x200',                     # plus de 5 (riders verrouillés sautés), autre rangée : reste
         'beqz t9, rpn', 'nop',                                       # jamais passé par l'autre rangée (vide) : jusqu'au départ
         'xori t6, t6, 0x100', f'sw zero, {STATE}(sp)', 'b rpd', 'nop',   # sinon un pas en arrière, dans l'autre rangée
         'rpn:', 'beq t1, t2, rpn1', 'sll t9, t7, 4', 'ori t0, t0, 0x200',
         'rpn1:', 'andi t0, t0, 0x30F', f'lui t3, {MAGIC:#x}', 'or t0, t0, t3', 'or t0, t0, t9', f'sw t0, {STATE}(sp)',
         'rpd:', 'beqz t6, rpz', 'ori v1, zero, 0x8000', 'jr ra', 'ori v1, zero, 0x2000']
    c1, l1 = asm(S, CODE, {'rpa': CODE2})
    c2, l2 = asm(S2, CODE2, l1)
    assert c1[-1][0] < CODE_END and c2[-1][0] < CODE2_END and l2['rpa'] == CODE2
    return c1 + c2, l2


def ops(disc):
    d = disc.read_file(MS)
    w = lambda a: struct.unpack_from('<I', d, a - OVL)[0]
    out = []
    for a, old, new in WORDS:
        assert w(a) == old, hex(a)
        out.append(['w', MS, a - OVL, old, new])
    # la présentation n'est appelée que par les deux jal neutralisés ci-dessus (vérifié dans tous les fichiers)
    assert w(NAV_SITE) == NAV_ORIG and w(PAD_SITE) == 0x9463D186 and w(PAD_SITE + 4) == 0 and w(PAD_SITE - 4) == 0x3C038008
    c, lb = code()
    assert w(CODE) == 0x27BDFF90                                # addiu sp, sp, -112 : début de func_80064300
    out += [['w', MS, a - OVL, w(a), n] for a, n in c]
    out.append(['w', MS, PAD_SITE - OVL, w(PAD_SITE), (3 << 26) | ((lb['rpad'] >> 2) & 0x3ffffff)])
    return out


if __name__ == '__main__':
    c, lb = code()
    print(len(c), 'mots', ', '.join('%08X %08X' % x for x in c))

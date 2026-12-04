# Speedometer (mod `speedo`, v86): the game's own speedometer (3 red digits and the km/h sprite, bottom right) in every
# race mode, in km/h or mph (REMIX screen, GAME tab: SPEEDOMETER, SPEED IN MPH).
#
# Each race overlay has the routine riderSpeed (per rider, every frame): d = horizontal distance covered in one game
# frame (from the positions +0x84/+0x8C and +0xDC/+0xE4), kept at rider +0x1E0; when its argument `show` is not 0 it
# also draws km/h = d * 90000 / 170500 * 100 / 110 (~0.48 d) with NUM (3 digits, x 96, y 96 from the centre) and the
# sprite 0 of the HUD (UNIT, km/h, x 120). It is called by draw_shadows(a0 = race state, a1 = show), which passes
# `show` to the player only in the race (state 2) and not in camera mode 3. The race loops pass -1 in the Boarder Cross
# (SBC2), the Free Style (FREE) and the 2-player race (VS), 0 elsewhere (SBC1, BP, HP, OMT, TM): no speedometer there,
# although the sprite is loaded in all of them.
# Hooks (per overlay, code in one dead function: no call, jump, pointer or Remix word in it):
#   S: draw_shadows + 0x10 (`move s5, a1`) -> `j sps` (the next instruction, `sw s1, 28(sp)`, stays as delay slot):
#      s5 = a1, or -1 when the switch is on; back to draw_shadows + 0x18. Not in VS (always shown there).
#   N: riderSpeed + 0xE8 (`jal NUM`, a1 = km/h, s2 = d) -> `jal spn`: in mph, a1 = (d * 19542) >> 16 (~0.298 d = the
#      game's km/h / 1.609), then `j NUM`.
#   U: riderSpeed + 0xF8 (`jal UNIT`, a0 = OT entry, a1 = x, a2 = y) -> `jal spu`: in km/h `j UNIT`; in mph the text
#      "MPH" with the overlay's HUD text routine PRINT(entry, font, string, x, y, 0), font index from its FONT word.
# Switches: bits of the riders mask 0x80057440 (saved; a new game sets it to 15; the game uses bits 0..6, the title's
# signature bit 15): bit 14 set = speedometer as in the original game, bit 13 set = mph (lines 33, 34 of options.py).
# The game frame is 1/25 s: the game's km/h is about 1.4 times the real speed (White Resort: about 270 units a metre,
# the formula's 187.6); the mod keeps the game's formula, as the speedometer players already see in the Boarder Cross.
import struct
from asm import asm

OVL = 0x8005AEA8
WORD, OFF_BIT, MPH_BIT = 0x80057440, 0x4000, 0x2000
MPH = 19542                         # 65536 / 1.609344 / ... : (d * MPH) >> 16 = d * 0.2982 (game km/h / 1.609)
TEXT_DY = 4                         # the text's top 4 pixels lower than the sprite's (lined up with the digits)
COLOR = (40, 190, 90)               # the text's colour (FONT_COLOR, 128 = as drawn: the font is white): the km/h sprite's green
COLOR_FN = 0x38C                    # FONT_COLOR(font, r, g, b) = PRINT + 0x38C in every race overlay (checked)
# file, draw_shadows + 0x10 (None: no S hook), riderSpeed, PRINT, FONT word, code cave (start, end)
SITES = [('/SBC1.BIN', 0x8005F280, 0x8006AA38, 0x8008882C, 0x80091000, (0x8006F944, 0x8006F944 + 0x194)),
         ('/SBC2.BIN', 0x80060004, 0x8006BBCC, 0x8008AFC8, 0x8009BBC0, (0x80074D98, 0x80074D98 + 0x1B0)),
         ('/FREE.BIN', 0x8005F89C, 0x8006BAA8, 0x800942E4, 0x800A3FB8, (0x8008BD70, 0x8008BD70 + 0x1EC)),
         ('/BP.BIN', 0x8005F378, 0x80069B8C, 0x80093A5C, 0x800A0038, (0x8008B6D4, 0x8008B6D4 + 0x3C4)),
         ('/HP.BIN', 0x8005F420, 0x8006AB20, 0x8008F9F8, 0x8009BE68, (0x8006FCF8, 0x8006FCF8 + 0x278)),
         ('/OMT.BIN', 0x8005F3A0, 0x80069CCC, 0x8008FE00, 0x8009C338, (0x8007313C, 0x8007313C + 0x360)),
         ('/TM.BIN', 0x8005F3D8, 0x80069D08, 0x8008FFF4, 0x8009DF70, (0x80072D88, 0x80072D88 + 0x360)),
         ('/VS.BIN', None, 0x8006AFF8, 0x80093B64, 0x800A3888, (0x800744E0, 0x800744E0 + 0x360))]
MOVE_S5_A1, SW_S1 = 0x00A0A821, 0xAFB1001C


def H(a): return (a + 0x8000) >> 16
def L(a): return a - (H(a) << 16)
def J(op, t): return (op << 26) | ((t >> 2) & 0x3ffffff)


def code(cave, s_site, num, unit, prt, font):
    S = []
    if s_site:
        S += ['sps:', 'lui t0, 0x8005', f'lhu t0, {WORD & 0xffff:#x}(t0)', 'move s5, a1', f'andi t0, t0, {OFF_BIT:#x}', 'bnez t0, sps9', 'nop',
              'addiu s5, zero, -1', 'sps9:', f'j {s_site + 8}', 'nop']
    S += ['spn:', 'lui t0, 0x8005', f'lhu t0, {WORD & 0xffff:#x}(t0)', 'nop', f'andi t0, t0, {MPH_BIT:#x}', 'beqz t0, spn9', f'addiu t1, zero, {MPH}',
          'mult s2, t1', 'mflo a1', 'sra a1, a1, 16', 'spn9:', f'j {num}', 'nop',
          'spu:', 'lui t0, 0x8005', f'lhu t0, {WORD & 0xffff:#x}(t0)', 'nop', f'andi t0, t0, {MPH_BIT:#x}', 'bnez t0, spu1', 'nop', f'j {unit}', 'nop',
          'spu1:', 'addiu sp, sp, -40', 'sw ra, 36(sp)', 'move a3, a1', f'addiu t0, a2, {TEXT_DY}', 'sw t0, 16(sp)', 'sw zero, 20(sp)',
          'sw a0, 32(sp)', 'sw a3, 28(sp)',
          f'lui t0, {H(font)}', f'lw a0, {L(font)}(t0)', f'addiu a1, zero, {COLOR[0]}', f'addiu a2, zero, {COLOR[1]}', f'jal {prt + COLOR_FN}',
          f'addiu a3, zero, {COLOR[2]}',
          'lw a0, 32(sp)', 'lw a3, 28(sp)', f'lui t0, {H(font)}', f'lw a1, {L(font)}(t0)', f'lui a2, {H(cave)}', f'jal {prt}', f'addiu a2, a2, {L(cave)}',
          f'lui t0, {H(font)}', f'lw a0, {L(font)}(t0)', 'addiu a1, zero, 128', 'addiu a2, zero, 128', f'jal {prt + COLOR_FN}', 'addiu a3, zero, 128',
          'lw ra, 36(sp)', 'nop', 'jr ra', 'addiu sp, sp, 40']
    c, l = asm(S, cave + 4)          # the text "MPH" first, the code after it
    return [(cave, struct.unpack('<I', b'MPH\0')[0])] + c, l


def ops(disc):
    out = []
    ref = ref_col = None
    for f, s_site, rs, prt, font, (lo, hi) in SITES:
        b = disc.read_file(f)
        w = lambda a: struct.unpack_from('<I', b, a - OVL)[0]
        nj, uj = w(rs + 0xE8), w(rs + 0xF8)
        assert nj >> 26 == 3 and uj >> 26 == 3, f
        num, unit = (rs & 0xF0000000) | (nj & 0x3ffffff) << 2, (rs & 0xF0000000) | (uj & 0x3ffffff) << 2
        # riderSpeed is the same routine in every overlay (calls aside): s2 = d at N
        body = [w(rs + 4 * i) for i in range(0x40)]
        body = [x if x >> 26 != 3 else 3 << 26 for x in body]
        body = [x & 0xffff0000 if x >> 26 == 9 else x for x in body]     # addiu: VS places its digits elsewhere (2 players)
        if ref is None: ref = body
        assert body == ref, 'riderSpeed différente : ' + f
        if s_site: assert w(s_site) == MOVE_S5_A1 and w(s_site + 4) == SW_S1, f
        col = [w(prt + COLOR_FN + 4 * i) & (0xffff0000 if i < 2 else 0xffffffff) for i in range(12)]   # its table (lui / addiu) aside
        if ref_col is None: ref_col = col
        assert col == ref_col, 'FONT_COLOR ailleurs : ' + f
        c, l = code(lo, s_site, num, unit, prt, font)
        assert c[-1][0] + 4 <= hi, f
        P = c + [(rs + 0xE8, J(3, l['spn'])), (rs + 0xF8, J(3, l['spu']))]
        if s_site: P.append((s_site, J(2, l['sps'])))
        out += [['w', f, a - OVL, w(a), x] for a, x in P]
    return out

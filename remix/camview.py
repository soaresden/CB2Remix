# More camera views (mod `camview`, v87): Triangle (the game's camera button) goes through
# NORMAL -> LOW -> FAR -> first person -> NORMAL, in every one-player race (not in the 2-player race VS).
#
# The race camera (rider +0x6D8 -> camera block) has a mode (+0: 0 behind, 1 first person, 2 / 5 / 6 fixed or higher
# views used by the game itself). set_camera_mode(rider, mode) writes the mode's values: +10 projection distance,
# +0x84 height of the camera above the rider on the ground (the following camera moves its height +0x11C towards
# -[+0x84] on the ground and towards -[+0x86] in the air), +0x86 height in the air, +0x14 distance behind the rider.
# Mode 0: 150, 350, 200, 512. next_camera(rider) (Triangle pressed, or the game's own changes: a crash or a brake in
# first person goes back to mode 0 for a while, then back to 1) cycles 0 -> 1 -> 0 and starts a 4-frame transition.
# Hooks (per overlay, code in the dead function of remix/speedo.py, after the speedometer's code: cave + CODE_AT):
#   C: next_camera + 0 (`lw a1, 0x6D8(a0)`, kept in the delay slot) -> `j ncm`: in mode 0, when Triangle was just
#      pressed (rider +0x80 pad, +0xD8 previous pad, the overlay's camera buttons word, as the game tests them) and the
#      view is NORMAL or LOW, the view goes to the next one and the camera stays in mode 0 (no transition: the caller
#      then calls set_camera_mode(0)); otherwise the view goes back to NORMAL and next_camera goes on as in the game.
#   M: set_camera_mode epilogue (`lw ra, 0x14(sp)` / `lw s0, 0x10(sp)`, s0 = camera block) -> `j scm` / nop: in mode 0
#      with the view LOW or FAR, the heights and the distance of the view are written over the mode's values, and the
#      following camera's current height (+0x11C) is set to the new ground height; then the epilogue's loads and back.
# The view is kept in the last word of a dead function of the exe (VIEW, its `nop` delay slot: 0 = NORMAL at boot),
# so it stays from one race to the next.
import struct
from asm import asm
import speedo

OVL = 0x8005AEA8
EXE_BASE = 0x8000F800
VIEW = 0x8002E860                   # exe: delay slot (nop) of the dead function 0x8002E7D0 (rear.py uses up to 0x8002E834)
CODE_AT = 0xF0                      # offset in speedo's cave: its code ends there in every overlay (checked)
VIEWS = {1: (120, 60, 512),         # LOW: ground height, air height, distance (NORMAL: 350, 200, 512)
         2: (450, 300, 700)}        # FAR
# file, next_camera (set_camera_mode = + 0x6C, its epilogue = + 0x284), camera buttons word
SITES = [('/SBC1.BIN', 0x80060174, 0x8008E9E4), ('/SBC2.BIN', 0x80061EBC, 0x800913CC), ('/FREE.BIN', 0x8006051C, 0x8009E1FC),
         ('/BP.BIN', 0x8005FC3C, 0x8009DA08), ('/HP.BIN', 0x8005FEDC, 0x80099838), ('/OMT.BIN', 0x8005FDF0, 0x80099D34),
         ('/TM.BIN', 0x8005FCDC, 0x8009B91C)]
NEXT_HEAD = [0x8C8506D8, 0x00000000, 0x84A30000]                  # lw a1, 0x6d8(a0) / nop / lh v1, 0(a1)
SET_HEAD = [0x27BDFFE8, 0xAFBF0014, 0xAFB00010]                   # addiu sp, -0x18 / sw ra / sw s0
SET_LOAD_CAM = 0x8C9006D8                                         # lw s0, 0x6d8(a0) (set_camera_mode + 0x10)
SET_TAIL = [0x8FBF0014, 0x8FB00010, 0x27BD0018, 0x03E00008, 0x00000000]   # lw ra / lw s0 / addiu sp / jr ra / nop
LHU_CB = 0x25 << 26                                               # lhu: how the race loop reads the buttons word


def H(a): return (a + 0x8000) >> 16
def L(a): return a - (H(a) << 16)


def code(org, nxt, cb):
    sm = nxt + 0x6C + 0x284
    S = ['ncm:', f'lui t0, {H(VIEW):#x}', 'lh v1, 0(a1)', 'lw t2, 0x80(a0)', 'bnez v1, nc9', f'lbu t1, {L(VIEW)}(t0)',
         'lw t3, 0xD8(a0)', f'lui t4, {H(cb):#x}', f'lhu t4, {L(cb)}(t4)', 'xor t3, t2, t3', 'and t3, t3, t2',
         'and t3, t3, t4', 'beqz t3, nc8', 'sltiu t2, t1, 2', 'beqz t2, nc8', 'addiu t1, t1, 1',
         'jr ra', f'sb t1, {L(VIEW)}(t0)',
         'nc8:', f'sb zero, {L(VIEW)}(t0)',
         'nc9:', f'j {nxt + 8:#x}', 'nop',
         # set_camera_mode's end: LOW writes its heights (its distance is mode 0's 512), FAR its heights and distance;
         # the following camera's current height (+0x11C) goes straight to the ground height (no slow climb)
         'scm:', 'lh t0, 0(s0)', f'lui t1, {H(VIEW):#x}', 'bnez t0, sc9', f'lbu t1, {L(VIEW)}(t1)',
         f'addiu t3, zero, {VIEWS[1][0]}', 'beqz t1, sc9', 'addiu t1, t1, -1', 'beqz t1, sc2', f'addiu t4, zero, {VIEWS[1][1]}',
         f'addiu t3, zero, {VIEWS[2][0]}', f'addiu t4, zero, {VIEWS[2][1]}', f'addiu t5, zero, {VIEWS[2][2]}', 'sw t5, 0x14(s0)',
         'sc2:', 'sh t3, 0x84(s0)', 'sh t4, 0x86(s0)', 'subu t3, zero, t3', 'sw t3, 0x11C(s0)',
         'sc9:', 'lw ra, 0x14(sp)', f'j {sm + 8:#x}', 'lw s0, 0x10(sp)']
    assert VIEWS[1][2] == 512
    return asm(S, org)


def ops(disc):
    out = []
    sp_ops = speedo.ops(disc)
    for (f, nxt, cb), sp in zip(SITES, speedo.SITES):
        assert sp[0] == f
        lo, hi = sp[5]
        d = disc.read_file(f)
        w = lambda a: struct.unpack_from('<I', d, a - OVL)[0]
        st = nxt + 0x6C
        assert [w(nxt + 4 * i) for i in range(3)] == NEXT_HEAD, f
        assert [w(st + 4 * i) for i in range(3)] == SET_HEAD and w(st + 0x10) == SET_LOAD_CAM, f
        assert [w(st + 0x284 + 4 * i) for i in range(5)] == SET_TAIL, f
        # the buttons word is the one the race loop reads with lhu (lui + lhu pair somewhere in the overlay)
        W = struct.unpack_from(f'<{len(d) // 4}I', d)
        assert any(W[i] >> 26 == 0x25 and W[j] >> 26 == 0xF and (W[j] >> 16) & 31 == (W[i] >> 21) & 31 and
                   ((W[j] & 0xffff) << 16) + ((W[i] & 0xffff) ^ 0x8000) - 0x8000 == cb
                   for i in range(len(W)) for j in range(max(0, i - 12), i)), (f, hex(cb))
        org = lo + CODE_AT
        assert all(op[2] + OVL < org for op in sp_ops if op[1] == f and lo <= op[2] + OVL < hi), f
        c, l = code(org, nxt, cb)
        assert c[-1][0] < hi, (f, hex(c[-1][0]), hex(hi))
        for a, n in c:
            out.append(['w', f, a - OVL, w(a), n])
        out.append(['w', f, nxt - OVL, w(nxt), (2 << 26) | ((l['ncm'] >> 2) & 0x3ffffff)])
        out.append(['w', f, nxt + 4 - OVL, w(nxt + 4), NEXT_HEAD[0]])
        out.append(['w', f, st + 0x284 - OVL, w(st + 0x284), (2 << 26) | ((l['scm'] >> 2) & 0x3ffffff)])
        out.append(['w', f, st + 0x288 - OVL, w(st + 0x288), 0])
    return out

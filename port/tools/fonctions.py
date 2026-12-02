#!/usr/bin/env python3
"""Carte des fonctions du jeu, pour la décompilation lisible (port/src/game).

Lit les programmes du jeu depuis les fichiers du joueur (exe SCES_009.92 et overlays *.BIN, par ex. cb2-decomp/work/fs)
et rien d'autre : la sortie reste sur sa machine.

  python3 fonctions.py FS liste [--profil prof.txt]       fonctions (adresse, taille, empreinte, appels, part du temps)
  python3 fonctions.py FS dis ADRESSE [--ovl sbc2]          désassemblage d'une fonction (avec étiquettes et noms)

Une fonction commence à une cible de `jal` (ou à un nom de config/symbols.*.txt) et va jusqu'au début de la suivante.
L'empreinte (CRC32 des mots de la fonction) et la taille sont ce qu'une fonction lisible déclare : l'exe ne la prend que
si le code en mémoire est exactement celui-là (une fonction retouchée par le Remix garde le code d'origine traduit)."""
import os, re, struct, sys, zlib

HERE = os.path.dirname(os.path.abspath(__file__))
CONFIG = os.path.join(HERE, '..', '..', 'config')
OVL_BASE = 0x8005AEA8
R = ['zero', 'at', 'v0', 'v1', 'a0', 'a1', 'a2', 'a3', 't0', 't1', 't2', 't3', 't4', 't5', 't6', 't7',
     's0', 's1', 's2', 's3', 's4', 's5', 's6', 's7', 't8', 't9', 'k0', 'k1', 'gp', 'sp', 'fp', 'ra']


def load(fs, ovl):
    """(adresse de base, mots, début et fin du code)"""
    if ovl in (None, 'main'):
        d = open(os.path.join(fs, 'SCES_009.92'), 'rb').read()
        t_addr, t_size = struct.unpack_from('<II', d, 0x18)
        body = d[0x800:0x800 + t_size]
        return t_addr, list(struct.unpack('<%dI' % (len(body) // 4), body[:len(body) // 4 * 4])), 0x80012134, 0x80045684
    d = open(os.path.join(fs, ovl.upper() + '.BIN'), 'rb').read()
    w = list(struct.unpack('<%dI' % (len(d) // 4), d[:len(d) // 4 * 4]))
    return OVL_BASE, w, OVL_BASE + 4, OVL_BASE + len(w) * 4


def symbols(ovl):
    out = {}
    p = os.path.join(CONFIG, 'symbols.%s.txt' % (ovl or 'main'))
    names = [p] if ovl in (None, 'main') else [p, os.path.join(CONFIG, 'symbols.main.txt')]
    for f in names:
        if not os.path.exists(f):
            continue
        for l in open(f, encoding='utf-8'):
            m = re.match(r'\s*(\w+)\s*=\s*0x([0-9A-Fa-f]+);\s*//\s*type:func', l)
            if m:
                out.setdefault(int(m.group(2), 16), m.group(1))
    return out


def dis(pc, op, name):
    o, rs, rt, rd, sa, f = op >> 26, (op >> 21) & 31, (op >> 16) & 31, (op >> 11) & 31, (op >> 6) & 31, op & 63
    imm = op & 0xffff; simm = imm - 0x10000 if imm & 0x8000 else imm
    bt = (pc + 4 + (simm << 2)) & 0xffffffff
    jt = ((pc + 4) & 0xf0000000) | ((op & 0x3ffffff) << 2)
    if op == 0:
        return 'nop'
    if o == 0:
        n = {0: 'sll', 2: 'srl', 3: 'sra', 4: 'sllv', 6: 'srlv', 7: 'srav', 8: 'jr', 9: 'jalr', 12: 'syscall', 13: 'break',
             16: 'mfhi', 17: 'mthi', 18: 'mflo', 19: 'mtlo', 24: 'mult', 25: 'multu', 26: 'div', 27: 'divu', 32: 'add',
             33: 'addu', 34: 'sub', 35: 'subu', 36: 'and', 37: 'or', 38: 'xor', 39: 'nor', 42: 'slt', 43: 'sltu'}.get(f)
        if n is None: return '.word 0x%08x' % op
        if f <= 3: return '%s %s, %s, %d' % (n, R[rd], R[rt], sa)
        if f <= 7: return '%s %s, %s, %s' % (n, R[rd], R[rt], R[rs])
        if f == 8: return 'jr %s' % R[rs]
        if f == 9: return 'jalr %s, %s' % (R[rd], R[rs])
        if f in (12, 13): return n
        if f in (16, 18): return '%s %s' % (n, R[rd])
        if f in (17, 19): return '%s %s' % (n, R[rs])
        if 24 <= f <= 27: return '%s %s, %s' % (n, R[rs], R[rt])
        if f == 33 and rt == 0: return 'move %s, %s' % (R[rd], R[rs])
        return '%s %s, %s, %s' % (n, R[rd], R[rs], R[rt])
    if o == 1:
        n = ('bgez' if rt & 1 else 'bltz') + ('al' if (rt & 0x1e) == 0x10 else '')
        return '%s %s, %s' % (n, R[rs], name(bt))
    if o in (2, 3): return '%s %s' % ('j' if o == 2 else 'jal', name(jt))
    if o in (4, 5): return '%s %s, %s, %s' % ('beq' if o == 4 else 'bne', R[rs], R[rt], name(bt))
    if o in (6, 7): return '%s %s, %s' % ('blez' if o == 6 else 'bgtz', R[rs], name(bt))
    if 8 <= o <= 14:
        n = ['addi', 'addiu', 'slti', 'sltiu', 'andi', 'ori', 'xori'][o - 8]
        if o == 9 and rs == 0: return 'li %s, %d' % (R[rt], simm)
        return '%s %s, %s, %s' % (n, R[rt], R[rs], hex(imm) if o >= 12 else simm)
    if o == 15: return 'lui %s, 0x%04x' % (R[rt], imm)
    if o == 0x10:
        return {0: 'mfc0 %s, $%d', 4: 'mtc0 %s, $%d'}.get(rs, 'cop0 %s, $%d') % (R[rt], rd) if rs != 0x10 else 'rfe'
    if o == 0x12:
        if op & (1 << 25): return 'gte 0x%07x' % (op & 0x1ffffff)
        return {0: 'mfc2 %s, $%d', 2: 'cfc2 %s, $%d', 4: 'mtc2 %s, $%d', 6: 'ctc2 %s, $%d'}.get(rs, 'cop2 %s, $%d') % (R[rt], rd)
    m = {0x20: 'lb', 0x21: 'lh', 0x22: 'lwl', 0x23: 'lw', 0x24: 'lbu', 0x25: 'lhu', 0x26: 'lwr', 0x28: 'sb', 0x29: 'sh',
         0x2a: 'swl', 0x2b: 'sw', 0x2e: 'swr', 0x32: 'lwc2', 0x3a: 'swc2'}.get(o)
    if m: return '%s %s, %d(%s)' % (m, '$%d' % rt if o in (0x32, 0x3a) else R[rt], simm, R[rs])
    return '.word 0x%08x' % op


def functions(fs, ovl):
    base, w, lo, hi = load(fs, ovl)
    syms = symbols(ovl)
    starts = {a for a in syms if lo <= a < hi}
    starts.add(lo)
    calls = {}
    for i, op in enumerate(w):
        a = base + 4 * i
        if not lo <= a < hi: continue
        if op >> 26 == 3:
            t = ((a + 4) & 0xf0000000) | ((op & 0x3ffffff) << 2)
            if lo <= t < hi:
                starts.add(t); calls.setdefault(t, set()).add(a)
    # une fonction finit après « jr ra » + délai si aucun branchement ne va plus loin : la suite est une autre fonction
    todo = sorted(starts)
    while todo:
        s0 = todo.pop()
        a, far = s0, s0
        while lo <= a < hi:
            op = w[(a - base) // 4]; o = op >> 26
            if o == 1 or 4 <= o <= 7:
                imm = op & 0xffff; simm = imm - 0x10000 if imm & 0x8000 else imm
                far = max(far, a + 4 + (simm << 2))
            if op == 0x03E00008 and far <= a + 4:
                nxt = a + 8
                while nxt < hi and w[(nxt - base) // 4] == 0: nxt += 4
                if nxt < hi and nxt not in starts: starts.add(nxt); todo.append(nxt)
                break
            a += 4
            if a in starts and a != s0: break
    st = sorted(starts)
    fns = []
    for k, s in enumerate(st):
        e = st[k + 1] if k + 1 < len(st) else hi
        words = w[(s - base) // 4:(e - base) // 4]
        while len(words) > 1 and words[-1] == 0 and words[-2] == 0: words = words[:-1]   # bourrage
        crc = zlib.crc32(struct.pack('<%dI' % len(words), *words))
        fns.append(dict(addr=s, n=len(words), crc=crc, name=syms.get(s, 'func_%08X' % s), calls=len(calls.get(s, ())), words=words))
    return base, w, fns


def main():
    fs, cmd = sys.argv[1], sys.argv[2]
    args = sys.argv[3:]
    ovl = args[args.index('--ovl') + 1] if '--ovl' in args else None
    if cmd == 'liste':
        prof = {}
        if '--profil' in args:
            for l in open(args[args.index('--profil') + 1]):
                a, n = l.split(); prof[int(a, 16)] = int(n)
        base, w, fns = functions(fs, ovl)
        tot = sum(prof.values()) or 1
        rows = []
        for f in fns:
            t = sum(n for a, n in prof.items() if f['addr'] <= (a | 0x80000000) < f['addr'] + 4 * f['n'])
            leaf = not any(op >> 26 == 3 or (op >> 26 == 0 and op & 63 == 9) for op in f['words'])
            rows.append((t, f, leaf))
        if prof: rows.sort(key=lambda r: -r[0])
        for t, f, leaf in rows:
            print('%08X %5d mots crc %08X  appelée par %3d  %s %6.2f%%  %s' % (f['addr'], f['n'], f['crc'], f['calls'],
                  'feuille' if leaf else '       ', 100.0 * t / tot, f['name']))
    elif cmd == 'tout':
        # toutes les fonctions de l'exe et des overlays : « programme adresse mots crc nom » (pour --couverture)
        ovls = ['main'] + open(os.path.join(CONFIG, 'overlays.txt')).read().split()
        for o in ovls:
            base, w, fns = functions(fs, o)
            for f in fns:
                print('%s %08X %d %08X %s' % (o, f['addr'], f['n'], f['crc'], f['name']))
    elif cmd == 'dis':
        addr = int(args[0], 16)
        base, w, fns = functions(fs, ovl)
        names = {f['addr']: f['name'] for f in fns}
        f = next(f for f in fns if f['addr'] <= addr < f['addr'] + 4 * f['n'])
        labels = set()
        for i, op in enumerate(f['words']):
            a = f['addr'] + 4 * i; o = op >> 26
            if o == 1 or 4 <= o <= 7:
                simm = (op & 0xffff) - 0x10000 if op & 0x8000 else op & 0xffff
                labels.add((a + 4 + (simm << 2)) & 0xffffffff)
        name = lambda t: names.get(t) or ('.L%08X' % t if t in labels else '0x%08X' % t)
        print('/* %s : 0x%08X, %d mots, crc %08X */' % (f['name'], f['addr'], f['n'], f['crc']))
        # chaînes de texte du même programme (ou de l'exe) désignées par lui/addiu ou lui/ori
        mb, mw, _, _ = load(fs, None)
        def cstr(t):
            for bb, ww in ((base, w), (mb, mw)):
                o = t - bb
                if 0 <= o < len(ww) * 4:
                    raw = struct.pack('<%dI' % len(ww), *ww)
                    e = raw.find(b'\0', o); s = raw[o:e]
                    if 3 <= len(s) < 100 and all(32 <= c < 127 or c in (9, 10) for c in s): return s.decode()
            return None
        hi = {}                     # valeurs connues des registres (lui, puis addiu/ori), oubliées dès qu'ils changent
        for i, op in enumerate(f['words']):
            a = f['addr'] + 4 * i
            if a in labels: print('.L%08X:' % a); hi = {}
            note = ''
            o, rs, rt = op >> 26, (op >> 21) & 31, (op >> 16) & 31
            if o == 15: hi[rt] = (op & 0xffff) << 16
            elif o in (9, 13) and rs in hi:
                imm = op & 0xffff
                if o == 9 and imm & 0x8000: imm -= 0x10000
                t = (hi[rs] + imm) & 0xffffffff if o == 9 else hi[rs] | imm
                hi[rt] = t
                st = cstr(t)
                note = '   # 0x%08X' % t + (' "%s"' % st.replace(chr(10), '\\n') if st else '')
            elif o == 0: hi.pop((op >> 11) & 31, None)
            elif 8 <= o <= 14 or 32 <= o <= 38: hi.pop(rt, None)
            elif o == 3: hi = {}
            print('  %08X  %08X  %s%s' % (a, op, dis(a, op, name), note))


if __name__ == '__main__':
    main()

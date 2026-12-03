#!/usr/bin/env python3
"""Copies des fonctions lisibles d'un overlay vers un autre (port/src/game).

Les overlays de course (SBC1, SBC2, FREE…) se chargent tous à 0x8005AEA8 et partagent beaucoup de fonctions : même
code, adresses différentes (variables, appelées). Pour chaque fonction lisible d'un fichier source dont le code se
retrouve tel quel dans le programme cible, ce script relève la correspondance des adresses dans les deux codes (cibles
des jal, adresses formées par lui + addiu/ori/lw/sw…) et écrit une copie du fichier où chaque adresse de l'overlay est
remplacée par son équivalente :

  python3 copies.py FS SRC_PROG DST_PROG src/game/sbc1_a.c [...] [--couts sortie_de_verifier.sh ...] [--verifiees]
      ->  src/game/<dst>_de_<fichier source>.c   (--couts : coût mesuré de chaque copie au lieu de celui de l'original ;
      --verifiees : ne garde que les copies vérifiées sans écart dans ces sorties)

Ne garde que les fonctions dont tout le code (aides comprises) n'utilise que des adresses trouvées ; la copie se
vérifie ensuite comme les autres (verifier.sh). Lit seulement les fichiers du joueur (FS) ; n'écrit que du code.
Une copie ne se modifie pas à la main : corriger l'original et refaire la copie."""
import os, re, sys
from collections import Counter, defaultdict

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import fonctions as F

OVL_LO, OVL_HI = 0x8005AEA8, 0x800C0000          # adresses propres à l'overlay chargé (code, données, bss)


def norm(ws):
    """code sans les champs qui portent des adresses (cible des j/jal, immédiats)"""
    out = []
    for op in ws:
        o = op >> 26
        if o in (2, 3): out.append(o << 26)
        elif 8 <= o <= 15 or 32 <= o <= 46 or o in (50, 58): out.append(op & 0xffff0000)
        else: out.append(op)
    return tuple(out)


def simm(op):
    i = op & 0xffff
    return i - 0x10000 if i & 0x8000 else i


def pair_map(fa, fb, strict=True):
    """adresses (a -> b) relevées en lisant les deux codes en parallèle ; None si un immédiat diffère sans être une
    adresse (le code n'est pas le même)"""
    wa, wb = fa['words'], fb['words']
    labels = set()
    for i, op in enumerate(wa):
        o = op >> 26
        if o == 1 or 4 <= o <= 7: labels.add(i + 1 + simm(op))
    m = []; ha = {}; hb = {}; last = None
    for i, (x, y) in enumerate(zip(wa, wb)):
        # (aux étiquettes, les valeurs connues sont gardées : un registre d'adresse posé avant une boucle ou dans le
        # délai d'un saut sert après ; une erreur ici ne ferait qu'écarter une copie, ou serait vue à la vérification)
        prev, last = last, None
        o, rs, rt = x >> 26, (x >> 21) & 31, (x >> 16) & 31
        if o in (2, 3):
            ta = (fa['addr'] & 0xf0000000) | ((x & 0x3ffffff) << 2)
            tb = (fb['addr'] & 0xf0000000) | ((y & 0x3ffffff) << 2)
            m.append((ta, tb))
            if o == 3:
                for r in (1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 24, 25, 31): ha.pop(r, None); hb.pop(r, None)
            continue
        if o == 15:
            ha[rt] = (x & 0xffff) << 16; hb[rt] = (y & 0xffff) << 16; last = rt
            continue
        if o in (9, 13) and rs in ha and rs in hb:          # addiu / ori sur une valeur connue
            va = (ha[rs] + simm(x)) & 0xffffffff if o == 9 else ha[rs] | (x & 0xffff)
            vb = (hb[rs] + simm(y)) & 0xffffffff if o == 9 else hb[rs] | (y & 0xffff)
            m.append((va, vb)); ha[rt] = va; hb[rt] = vb; last = rt
            continue
        if (32 <= o <= 46 or o in (50, 58)) and rs in ha and rs in hb:   # lecture / écriture à une adresse connue
            m.append(((ha[rs] + simm(x)) & 0xffffffff, (hb[rs] + simm(y)) & 0xffffffff))
            if o <= 38: ha.pop(rt, None); hb.pop(rt, None)
            continue
        if x != y:
            if strict: return None                          # immédiat différent : pas une simple copie
            ha.pop(rt, None); hb.pop(rt, None); continue
        if o == 0 and x & 63 == 0x21 and (rs in ha) != (rt in ha) and (rs in hb) == (rs in ha):
            k = rs if rs in ha else rt                      # addu d, base, indice : la base reste l'adresse
            d = (x >> 11) & 31; ha[d] = ha[k]; hb[d] = hb[k]; last = d
            continue
        if o == 0: ha.pop((x >> 11) & 31, None); hb.pop((x >> 11) & 31, None)
        elif 8 <= o <= 14 or 32 <= o <= 38: ha.pop(rt, None); hb.pop(rt, None)
    return m


def code(fns):
    """tout le code d'un programme d'un seul tenant (fonctions bout à bout, bourrage compris)"""
    a0 = fns[0]['addr']; ws = []
    for f in fns:
        ws += [0] * ((f['addr'] - a0) // 4 - len(ws)) + f['words']
    return dict(addr=a0, words=ws)


def collect(fa_list, fb_list):
    """votes pour chaque correspondance d'adresse, et paires de fonctions identiques (adresse a -> fonctions b)"""
    import difflib
    votes = defaultdict(Counter); pairs = {}
    byn = defaultdict(list)
    for f in fb_list: byn[(f['n'], norm(f['words']))].append(f)
    for f in fa_list:                                # fonctions identiques (poids fort)
        for g in byn.get((f['n'], norm(f['words'])), ()):
            m = pair_map(f, g)
            if m is None: continue
            pairs.setdefault(f['addr'], []).append(g)
            votes[f['addr']][g['addr']] += 10
            for a, b in m: votes[a][b] += 10
    # tout le code des deux overlays aligné : les parties communes (même dans des fonctions un peu différentes)
    # donnent d'autres adresses, et les débuts de fonctions qui s'y trouvent
    ca, cb = code(fa_list), code(fb_list)
    sm = difflib.SequenceMatcher(None, norm(ca['words']), norm(cb['words']), autojunk=False)
    starts = {f['addr'] for f in fa_list}
    for blk in sm.get_matching_blocks():
        if blk.size < 4: continue
        sa = dict(addr=ca['addr'] + 4 * blk.a, words=ca['words'][blk.a:blk.a + blk.size])
        sb = dict(addr=cb['addr'] + 4 * blk.b, words=cb['words'][blk.b:blk.b + blk.size])
        for a, b in pair_map(sa, sb, strict=False): votes[a][b] += 1
        for k in range(blk.size):
            if sa['addr'] + 4 * k in starts: votes[sa['addr'] + 4 * k][sb['addr'] + 4 * k] += 3
    return votes, pairs


def tables(path):
    """entrées des tables d'un fichier : (adresse, mots, crc, enveloppe, nom, ligne)"""
    out = []
    for ln in open(path, encoding='utf-8'):
        m = re.match(r'\s*\{\s*0x([0-9A-Fa-f]{8}),\s*(\d+),\s*0x([0-9A-Fa-f]{8}),\s*(\w+),\s*"(\w+)"', ln)
        if m: out.append((int(m.group(1), 16), int(m.group(2)), int(m.group(3), 16), m.group(4), m.group(5), ln))
    return out


# ---- découpage du C en éléments de premier niveau (fonctions, #define, déclarations) ----

def items(src):
    """liste de (début, fin, nom défini, texte) ; les commentaires et lignes vides avant un élément lui sont joints"""
    res = []; i = 0; n = len(src); start = 0
    while i < n:
        c = src[i]
        if src.startswith('/*', i):
            j = src.index('*/', i + 2) + 2; i = j; continue
        if src.startswith('//', i):
            i = src.index('\n', i) + 1 if '\n' in src[i:] else n; continue
        if c in ' \t\n\r': i += 1; continue
        if c == '#':                                         # directive (suites de ligne et commentaires compris)
            e = i
            while e < n:
                if src.startswith('/*', e): e = src.index('*/', e + 2) + 2; continue
                if src[e] == '\\' and src.startswith('\n', e + 1): e += 2; continue
                if src[e] == '\n': break
                e += 1
            text = src[i:e]
            m = re.match(r'#\s*define\s+(\w+)', text)
            res.append((start, e + 1, m.group(1) if m else None, src[start:e + 1])); i = e + 1; start = i
            continue
        # déclaration ou fonction : jusqu'au ';' ou à la '}' de niveau 0
        j = i; depth = 0
        while j < n:
            if src.startswith('/*', j): j = src.index('*/', j + 2) + 2; continue
            if src.startswith('//', j): j = src.index('\n', j); continue
            ch = src[j]
            if ch in '"\'':
                k = j + 1
                while src[k] != ch: k += 2 if src[k] == '\\' else 1
                j = k + 1; continue
            if ch == '{': depth += 1
            elif ch == '}':
                depth -= 1
                if depth == 0:
                    k = j + 1
                    while k < n and src[k] in ' \t': k += 1
                    semi = k < n and src[k] == ';'
                    if semi: k += 1
                    # une fonction finit à sa '}' ; un initialiseur (= { … };) au ';'
                    head = src[i:src.index('{', i)]
                    # (struct { … } nom[] = { … } : pas de parenthèse avant la première accolade)
                    if ('=' not in head and '(' in head) or semi:
                        j = k; break
            elif ch == ';' and depth == 0: j += 1; break
            j += 1
        e = src.find('\n', j)
        e = n if e < 0 else e + 1
        text = src[start:e]
        head = src[i:j]
        m = re.search(r'(\w+)\s*\(', head.split('{')[0]) if '(' in head.split('{')[0].split('=')[0] else None
        if not m:                                    # nom d'une variable : hors des accolades (struct { … } nom)
            top = head
            while re.search(r'\{[^{}]*\}', top): top = re.sub(r'\{[^{}]*\}', ' ', top)
            m = re.search(r'(\w+)\s*(\[[^\]]*\]\s*)*(=|;)', top)
            if re.match(r'\s*(typedef\s+)?enum\b[^{]*\{', head) and (not m or m.group(1) == 'enum'):
                m = re.search(r'\{\s*(\w+)()()', head)    # enum sans nom : sa première constante
        res.append((start, e, m.group(1) if m else None, text)); i = e; start = i
    if start < n: res.append((start, n, None, src[start:]))
    return res


def main():
    args = sys.argv[1:]
    only_ok = '--verifiees' in args
    if only_ok: args.remove('--verifiees')
    costs = {}; bad_runs = set()   # coût mesuré (« origine N instr./appel ») des sorties de verifier.sh données
    while '--couts' in args:
        k = args.index('--couts'); path = args[k + 1]; del args[k:k + 2]
        for ln in open(path, encoding='utf-8', errors='replace'):
            m = re.match(r'\s+(\w+)\s+([0-9a-f]{8})\s+appels\s+\d+\s+vérifiés\s+(\d+)\s+écarts\s+(\d+)\s+(?:\(trop longue\)\s+)?origine\s+(\d+)', ln)
            if not m: continue
            k = (int(m.group(2), 16), m.group(1))
            if int(m.group(4)) or '(trop longue)' in ln: bad_runs.add(k)       # un écart, ou jamais allée au bout
            elif int(m.group(3)) > 0: costs[k] = max(costs.get(k, 0), int(m.group(5)))
    for k in bad_runs: costs.pop(k, None)
    fs, sp, dp, files = args[0], args[1], args[2], args[3:]
    _, _, fa_list = F.functions(fs, sp)
    _, _, fb_list = F.functions(fs, dp)
    byn = defaultdict(list)
    for f in fb_list: byn[(f['n'], norm(f['words']))].append(f)
    votes, pairs = collect(fa_list, fb_list)
    amap = {}; ambig = set()
    for a, c in votes.items():
        (b, k), = c.most_common(1)
        if len(c) > 1 and c.most_common(2)[1][1] == k: ambig.add(a)
        else: amap[a] = b
    keys = sorted(amap)

    def remap(v):
        if not OVL_LO <= v < OVL_HI: return v
        if v in amap: return amap[v]
        if v in ambig: return None
        if v & 0xffff == 0: return None              # moitié haute seule (lui) : son équivalent dépend de l'usage
        # adresse proche d'une adresse connue (champ d'une variable) : même décalage si les voisines s'accordent
        import bisect
        i = bisect.bisect_right(keys, v)
        lo = keys[i - 1] if i else None; hi = keys[i] if i < len(keys) else None
        if lo is not None and v - lo < 0x200 and OVL_LO <= lo:
            d = amap[lo] - lo
            if hi is None or hi - v >= 0x200 or amap[hi] - hi == d: return v + d
        return None

    fa_by = {f['addr']: f for f in fa_list}
    gdir = os.path.dirname(files[0]) if files else 'src/game'
    done = set()
    for g in os.listdir(gdir):                       # fonctions de la cible déjà lisibles (ailleurs)
        if g.endswith('.c'):
            for t in tables(os.path.join(gdir, g)): done.add((t[0], t[2]))
    for path in files:
        src = open(path, encoding='utf-8').read()
        stem = os.path.basename(path)[:-2]
        out_name = '%s_de_%s' % (dp, stem)
        out_path = os.path.join(gdir, out_name + '.c')
        # garde les entrées de table dont la fonction a sa copie dans la cible
        keep = {}
        for addr, n, crc, wrap, name, ln in tables(path):
            f = fa_by.get(addr)
            if not f or f['crc'] != crc: continue
            gs = list(pairs.get(addr, ()))           # une seule correspondance, même si l'autre est déjà lisible :
            if len(gs) > 1: gs = [g for g in gs if g['addr'] == amap.get(addr)]  # sinon celle des références
            if len(gs) != 1 or (gs[0]['addr'], gs[0]['crc']) in done: continue   # (code identique, tables différentes)
            if only_ok and (gs[0]['addr'], re.sub(r'\b%s_' % sp, dp + '_', name)) not in costs: continue
            keep[wrap] = (gs[0], ln, name)
        if not keep:
            print('%s : aucune fonction à copier' % path); continue
        its = items(src)
        # valeurs de chaque élément ; éléments « mauvais » (adresse sans équivalent), puis propagation
        names = {nm: k for k, (_, _, nm, _) in enumerate(its) if nm}
        for k, (_, _, nm, text) in enumerate(its):           # constantes d'un enum : toutes définies par l'élément
            code = re.sub(r'/\*.*?\*/|//[^\n]*', ' ', text, flags=re.S)
            e = re.match(r'\s*(typedef\s+)?enum\b[^{]*\{([^}]*)\}', code)
            if e:
                for w in re.findall(r'(\w+)\s*(?:=[^,]*)?(?:,|$)', e.group(2).strip()): names.setdefault(w, k)
        bad = set(); uses = []
        for k, (_, _, nm, text) in enumerate(its):
            code = re.sub(r'/\*.*?\*/|//[^\n]*', ' ', text, flags=re.S)
            for h in re.findall(r'0x([0-9A-Fa-f]{8})', code):
                if remap(int(h, 16)) is None:
                    bad.add(k)
                    if os.environ.get('COPIES_DEBUG'): print('  sans équivalent : 0x%s dans %s' % (h, nm))
            uses.append({names[w] for w in set(re.findall(r'\b\w+\b', code)) if w in names and names[w] != k})
        changed = True
        while changed:
            changed = False
            for k, u in enumerate(uses):
                if k not in bad and u & bad: bad.add(k); changed = True
        keep = {w: v for w, v in keep.items() if w in names and names[w] not in bad}
        if not keep:
            print('%s : aucune fonction à copier' % path); continue
        # éléments nécessaires : depuis les enveloppes gardées (et les éléments sans nom : include, commentaires)
        need = set(); todo = [names[w] for w in keep]
        for g, ln, name in keep.values():                # noms utilisés par les lignes de table gardées (OUT_…)
            todo += [names[w] for w in re.findall(r'\b\w+\b', ln) if w in names]
        while todo:
            k = todo.pop()
            if k in need: continue
            need.add(k); todo.extend(uses[k])
        tab_k = [k for k, it in enumerate(its) if it[2] and it[3].lstrip().find('const GameFn') >= 0 or
                 (it[2] or '').startswith('game_')]
        sp_up, dp_up = sp.upper(), dp.upper()
        out = []
        for k, (_, _, nm, text) in enumerate(its):
            if k in tab_k:
                continue
            if nm is not None and k not in need: continue
            bare = re.sub(r'/\*.*?\*/|//[^\n]*', '', text, flags=re.S).strip()
            if nm is None and bare and not bare.startswith('#include'): continue
            out.append(text)
        body = ''.join(out)
        # adresses de l'overlay -> équivalentes ; préfixes des noms
        body = re.sub(r'0x([0-9A-Fa-f]{8})', lambda m: '0x%08X' % (remap(int(m.group(1), 16)) or int(m.group(1), 16)), body)
        body = re.sub(r'\b%s_' % sp, dp + '_', body); body = re.sub(r'\b%s_' % sp_up, dp_up + '_', body)
        body = body.replace('%s.BIN' % sp_up, '%s.BIN' % dp_up)
        rows = []
        for w, (g, ln, name) in sorted(keep.items(), key=lambda x: x[1][0]['addr']):
            m = re.match(r'(\s*\{\s*)0x[0-9A-Fa-f]{8}(,\s*\d+,\s*)0x[0-9A-Fa-f]{8}(.*)', ln.rstrip('\n'))
            row = '%s0x%08X%s0x%08X%s' % (m.group(1), g['addr'], m.group(2), g['crc'], m.group(3))
            row = re.sub(r'\b%s_' % sp, dp + '_', row)
            c = costs.get((g['addr'], re.sub(r'\b%s_' % sp, dp + '_', name)))
            if c: row = re.sub(r'\d+(\s*\},?\s*(/\*.*)?)$', lambda m: str(c) + m.group(1), row)
            rows.append(row)
        head = ('/* Généré par tools/copies.py depuis %s (overlay %s -> %s) : même code, adresses de l\'overlay\n'
                ' * remplacées par leurs équivalentes. Ne pas modifier : corriger l\'original et refaire la copie. */\n'
                % (os.path.basename(path), sp_up, dp_up))
        text = head + body.rstrip() + '\n\nconst GameFn game_%s[] = {\n%s\n    { 0 } };\n' % (out_name, '\n'.join(rows))
        open(out_path, 'w', encoding='utf-8', newline='\n').write(text)
        print('%s : %d fonctions -> %s (%d écartées : adresse sans équivalent)' %
              (path, len(keep), out_path, len([1 for _ in tables(path)]) - len(keep)))


if __name__ == '__main__':
    main()

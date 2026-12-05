"""Cool Boarders 2 disc access in pure Python (no chdman needed).

- read a CHD v5 (CD codecs cdlz / cdzl, uncompressed and self-referencing hunks) or a raw BIN (MODE2/2352);
- list and read the ISO9660 files of the data track;
- apply a Remix delta patch (format CB2D, see delta/mkdelta.py in the Remix sources);
- write the result as a new CHD (only the touched hunks are rewritten, uncompressed) or a new BIN.

Same algorithms as the web site's disc.js / chdpatch.js, so both produce the same files.
"""
import re, struct, zlib
try:
    import lzma
except ImportError:      # some Python builds (e.g. Batocera's) have no _lzma: pure-Python decoder below
    lzma = None

SEC, FRAME = 2352, 2448
SYNC = bytes([0] + [255] * 10 + [0])

# ------------------------------------------------------------------ CD-ROM EDC / ECC (mode 2)
_ecc_f = [0] * 256; _ecc_b = [0] * 256; _edc = [0] * 256
for _i in range(256):
    _j = ((_i << 1) ^ (0x11d if _i & 0x80 else 0)) & 0xff
    _ecc_f[_i] = _j; _ecc_b[_i ^ _j] = _i
    _e = _i
    for _ in range(8): _e = (_e >> 1) ^ (0xd8018001 if _e & 1 else 0)
    _edc[_i] = _e

def edc(d, a, n):
    e = 0; t = _edc
    for x in d[a:a + n]: e = (e >> 8) ^ t[(e ^ x) & 0xff]
    return e

def _ecc_part(sec, majc, minc, majm, mininc, dst):
    size = majc * minc; f = _ecc_f
    for maj in range(majc):
        idx = (maj >> 1) * majm + (maj & 1); a = b = 0
        for _ in range(minc):
            t = sec[0xc + idx]; idx += mininc
            if idx >= size: idx -= size
            a ^= t; b ^= t; a = f[a]
        a = _ecc_b[f[a] ^ b]; sec[dst + maj] = a; sec[dst + maj + majc] = a ^ b

def ecc(sec):
    """mode 2 form 1 parity (the header counts as zero)"""
    hdr = bytes(sec[0xc:0x10]); sec[0xc:0x10] = b'\0\0\0\0'
    _ecc_part(sec, 86, 24, 2, 86, 0x81c); _ecc_part(sec, 52, 43, 86, 88, 0x8c8)
    sec[0xc:0x10] = hdr

def fix_sector(sec):
    """recompute EDC (and ECC for form 1) of a mode 2 sector, in place"""
    if sec[0x12] & 0x20:
        sec[0x92c:0x930] = edc(sec, 0x10, 8 + 2324).to_bytes(4, 'little')
    else:
        sec[0x818:0x81c] = edc(sec, 0x10, 8 + 2048).to_bytes(4, 'little'); ecc(sec)
    return sec

# ------------------------------------------------------------------ CHD v5 map
_CRC = []
for _i in range(256):
    _c = _i << 8
    for _ in range(8): _c = ((_c << 1) ^ 0x1021) & 0xffff if _c & 0x8000 else (_c << 1) & 0xffff
    _CRC.append(_c)

def crc16(d, c=0xffff):
    t = _CRC
    for x in d: c = ((c << 8) & 0xffff) ^ t[(c >> 8) ^ x]
    return c

class _BR:
    def __init__(s, b): s.b = b; s.p = 0
    def read(s, n):
        v = 0
        for _ in range(n):
            by = s.b[s.p >> 3] if (s.p >> 3) < len(s.b) else 0
            v = (v << 1) | ((by >> (7 - (s.p & 7))) & 1); s.p += 1
        return v

class _BW:
    def __init__(s): s.out = bytearray(); s.cur = 0; s.n = 0
    def write(s, v, n):
        for i in range(n - 1, -1, -1):
            s.cur = (s.cur << 1) | ((v >> i) & 1); s.n += 1
            if s.n == 8: s.out.append(s.cur); s.cur = 0; s.n = 0
    def bytes(s):
        o = bytearray(s.out)
        if s.n: o.append((s.cur << (8 - s.n)) & 0xff)
        return bytes(o)

def _canon(lens):
    histo = [0] * 33
    for l in lens: histo[l] += 1
    cur = 0
    for L in range(32, 0, -1):
        nx = (cur + histo[L]) >> 1
        if L != 1 and nx * 2 != cur + histo[L]: raise ValueError('arbre huffman invalide')
        histo[L] = cur; cur = nx
    codes = []
    for l in lens:
        if l > 0: codes.append(histo[l]); histo[l] += 1
        else: codes.append(-1)
    return codes

def _rawmap(typ, ln, off, crc):
    r = bytearray(len(typ) * 12)
    for h in range(len(typ)):
        p = h * 12; r[p] = typ[h]
        r[p + 1:p + 4] = ln[h].to_bytes(3, 'big'); r[p + 4:p + 10] = off[h].to_bytes(6, 'big'); r[p + 10:p + 12] = crc[h].to_bytes(2, 'big')
    return bytes(r)

def decode_map(logical, hunkbytes, m):
    n = -(-logical // hunkbytes)
    mapbytes = int.from_bytes(m[0:4], 'big'); first = int.from_bytes(m[4:10], 'big'); mapcrc = int.from_bytes(m[10:12], 'big')
    lb, sb, pb = m[12], m[13], m[14]
    br = _BR(m[16:16 + mapbytes]); lens = []
    while len(lens) < 16:
        nb = br.read(4)
        if nb != 1: lens.append(nb)
        else:
            nb = br.read(4)
            if nb == 1: lens.append(1)
            else: lens += [nb] * (br.read(4) + 3)
    codes = _canon(lens); table = {(l, codes[s]): s for s, l in enumerate(lens) if l > 0}
    def sym():
        c = 0
        for l in range(1, 17):
            c = (c << 1) | br.read(1)
            if (l, c) in table: return table[(l, c)]
        raise ValueError('code huffman invalide')
    typ = [0] * n; rep = 0; last = 0
    for h in range(n):
        if rep > 0: typ[h] = last; rep -= 1; continue
        v = sym()
        if v == 7: typ[h] = last; rep = 2 + sym()
        elif v == 8: typ[h] = last; rep = 2 + 16 + (sym() << 4); rep += sym()
        else: typ[h] = last = v
    ln = [0] * n; off = [0] * n; crc = [0] * n; cur = first; lastself = 0
    for h in range(n):
        t = typ[h]; o = cur; l = 0; c = 0
        if t <= 3: l = br.read(lb); cur += l; c = br.read(16)
        elif t == 4: l = hunkbytes; cur += l; c = br.read(16)
        elif t == 5: lastself = o = br.read(sb)
        elif t in (9, 10):
            if t == 10: lastself += 1
            t = 5; o = lastself
        else: raise ValueError('type de hunk CHD non géré : %d' % t)
        typ[h] = t; ln[h] = l; off[h] = o; crc[h] = c
    if crc16(_rawmap(typ, ln, off, crc)) != mapcrc: raise ValueError('CRC de la carte CHD incorrect')
    return dict(n=n, first=first, lb=lb, sb=sb, pb=pb, typ=typ, ln=ln, off=off, crc=crc)

def _lzma_raw(src, size):
    if lzma is None: return _lzma_raw_py(bytes(src), size)
    d = lzma.LZMADecompressor(lzma.FORMAT_RAW, filters=[{'id': lzma.FILTER_LZMA1, 'lc': 3, 'lp': 0, 'pb': 2, 'dict_size': 1 << 24}])
    out = d.decompress(bytes(src), max_length=size)
    if len(out) != size: raise ValueError('bloc LZMA incomplet')
    return out

def _lzma_raw_py(src, size, lc=3, lp=0, pb=2):
    """raw LZMA1 stream (no header) -> size bytes, after the reference LzmaSpec.cpp (same as the site's lzma.js)"""
    out = bytearray(size); op = 0
    st = [0xFFFFFFFF, int.from_bytes(src[1:5], 'big'), 5]       # range, code, input position
    n_src = len(src)
    def bit(probs, i):
        rng, code, p = st; v = probs[i]; bound = (rng >> 11) * v
        if code < bound:
            probs[i] = v + ((2048 - v) >> 5); rng = bound; b = 0
        else:
            probs[i] = v - (v >> 5); code -= bound; rng -= bound; b = 1
        if rng < 0x1000000:
            rng = (rng << 8) & 0xFFFFFFFF; code = ((code << 8) | (src[p] if p < n_src else 0)) & 0xFFFFFFFF; p += 1
        st[0] = rng; st[1] = code; st[2] = p
        return b
    def direct(n):
        rng, code, p = st; res = 0
        for _ in range(n):
            rng >>= 1
            if code >= rng: code -= rng; res = (res << 1) | 1
            else: res <<= 1
            if rng < 0x1000000:
                rng = (rng << 8) & 0xFFFFFFFF; code = ((code << 8) | (src[p] if p < n_src else 0)) & 0xFFFFFFFF; p += 1
        st[0] = rng; st[1] = code; st[2] = p
        return res
    def tree(probs, base, nb):
        m = 1
        for _ in range(nb): m = (m << 1) + bit(probs, base + m)
        return m - (1 << nb)
    def tree_rev(probs, base, nb):
        m = 1; sym = 0
        for i in range(nb):
            b = bit(probs, base + m); m = (m << 1) + b; sym |= b << i
        return sym
    P = lambda n: [1024] * n
    literal = P(0x300 << (lc + lp)); pos_slot = P(4 << 6); pos_dec = P(1 + 114); align = P(16)
    is_match = P(12 << 4); is_rep = P(12); g0 = P(12); g1 = P(12); g2 = P(12); rep0_long = P(12 << 4)
    lens = [(P(2), P(16 << 3), P(16 << 3), P(256)) for _ in range(2)]
    def length(k, ps):
        ch, lo, mi, hi = lens[k]
        if bit(ch, 0) == 0: return tree(lo, ps << 3, 3)
        if bit(ch, 1) == 0: return 8 + tree(mi, ps << 3, 3)
        return 16 + tree(hi, 0, 8)
    rep0 = rep1 = rep2 = rep3 = 0; state = 0; pbm = (1 << pb) - 1; lpm = (1 << lp) - 1
    while op < size:
        ps = op & pbm
        if bit(is_match, (state << 4) + ps) == 0:
            prev = out[op - 1] if op else 0
            base = 0x300 * (((op & lpm) << lc) + (prev >> (8 - lc))); sym = 1
            if state >= 7:
                mb_ = out[op - rep0 - 1]
                while sym < 0x100:
                    mb = (mb_ >> 7) & 1; mb_ <<= 1
                    b = bit(literal, base + ((1 + mb) << 8) + sym); sym = (sym << 1) | b
                    if mb != b: break
            while sym < 0x100: sym = (sym << 1) | bit(literal, base + sym)
            out[op] = sym - 0x100; op += 1
            state = 0 if state < 4 else state - 3 if state < 10 else state - 6
            continue
        if bit(is_rep, state):
            if bit(g0, state) == 0:
                if bit(rep0_long, (state << 4) + ps) == 0:
                    state = 9 if state < 7 else 11; out[op] = out[op - rep0 - 1]; op += 1; continue
            else:
                if bit(g1, state) == 0: dist = rep1
                else:
                    if bit(g2, state) == 0: dist = rep2
                    else: dist = rep3; rep3 = rep2
                    rep2 = rep1
                rep1 = rep0; rep0 = dist
            ln = length(1, ps); state = 8 if state < 7 else 11
        else:
            rep3 = rep2; rep2 = rep1; rep1 = rep0
            ln = length(0, ps); state = 7 if state < 7 else 10
            slot = tree(pos_slot, min(ln, 3) << 6, 6)
            if slot < 4: rep0 = slot
            else:
                nd = (slot >> 1) - 1; dist = (2 | (slot & 1)) << nd
                if slot < 14: dist += tree_rev(pos_dec, dist - slot, nd)
                else: dist += (direct(nd - 4) << 4) + tree_rev(align, 0, 4)
                rep0 = dist
                if rep0 == 0xFFFFFFFF: break
        ln += 2; s0 = op - rep0 - 1
        if s0 < 0: raise ValueError('bloc LZMA incorrect')
        end = min(op + ln, size)
        while op < end: out[op] = out[s0]; op += 1; s0 += 1
    if op != size: raise ValueError('bloc LZMA incomplet')
    return bytes(out)

def _inflate(src): return zlib.decompress(bytes(src), -15)


# ------------------------------------------------------------------ FLAC (codec cdfl: CD audio, and some data hunks)
class _FB:
    def __init__(s, b): s.b = b; s.p = 0
    def read(s, n):
        v = 0
        while n:
            i = s.p >> 3
            if i >= len(s.b): raise ValueError('FLAC : fin de données inattendue')
            off = s.p & 7; take = min(8 - off, n)
            v = (v << take) | ((s.b[i] >> (8 - off - take)) & ((1 << take) - 1)); s.p += take; n -= take
        return v
    def signed(s, n):
        v = s.read(n); return v - (1 << n) if n and v >> (n - 1) else v
    def unary(s):
        q = 0
        while True:
            i = s.p >> 3
            if i >= len(s.b): raise ValueError('FLAC : fin de données inattendue')
            off = s.p & 7; byte = (s.b[i] << off) & 0xff
            if byte:
                z = 8 - byte.bit_length(); q += z; s.p += z + 1; return q
            q += 8 - off; s.p += 8 - off
_BS = [0, 192, 576, 1152, 2304, 4608, 0, 0, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768]
_SS = [16, 8, 12, 0, 16, 20, 24, 0]
def _residual(br, out, n, order):
    method = br.read(2); pb = 4 if method == 0 else 5; esc = 15 if method == 0 else 31; po = br.read(4)
    i = order
    for p in range(1 << po):
        cnt = (n >> po) - (order if p == 0 else 0); k = br.read(pb)
        if k == esc:
            bits = br.read(5)
            for _ in range(cnt): out[i] = br.signed(bits); i += 1
            continue
        for _ in range(cnt):
            u = (br.unary() << k) | (br.read(k) if k else 0); out[i] = -((u + 1) >> 1) if u & 1 else u >> 1; i += 1
def _subframe(br, n, bps):
    br.read(1); typ = br.read(6); wasted = 0
    if br.read(1): wasted = br.unary() + 1
    bps -= wasted; s = [0] * n
    if typ == 0: s = [br.signed(bps)] * n
    elif typ == 1: s = [br.signed(bps) for _ in range(n)]
    elif 8 <= typ <= 12:
        o = typ - 8
        for i in range(o): s[i] = br.signed(bps)
        _residual(br, s, n, o)
        for i in range(o, n):
            if o == 1: s[i] += s[i-1]
            elif o == 2: s[i] += 2*s[i-1] - s[i-2]
            elif o == 3: s[i] += 3*s[i-1] - 3*s[i-2] + s[i-3]
            elif o == 4: s[i] += 4*s[i-1] - 6*s[i-2] + 4*s[i-3] - s[i-4]
    elif typ >= 32:
        o = typ - 31
        for i in range(o): s[i] = br.signed(bps)
        prec = br.read(4) + 1; shift = br.signed(5); c = [br.signed(prec) for _ in range(o)]
        _residual(br, s, n, o)
        for i in range(o, n):
            acc = 0
            for j in range(o): acc += c[j] * s[i-1-j]
            s[i] += acc >> shift
    else: raise ValueError('FLAC : sous-trame inconnue %d' % typ)
    if wasted: s = [x << wasted for x in s]
    return s
def flac_decode(src, total):
    """FLAC frames (no 'fLaC' header) -> (list of int16 samples L R L R ..., bytes consumed)"""
    br = _FB(src); pcm = []
    while len(pcm) < total * 2:
        if br.read(14) != 0x3ffe: raise ValueError('FLAC : synchro de trame introuvable')
        br.read(2); bsc = br.read(4); src_ = br.read(4); ch = br.read(4); ssc = br.read(3); br.read(1)
        x = br.read(8); extra = 0
        while x & 0x80: extra += 1; x = (x << 1) & 0xff
        for _ in range(1, extra): br.read(8)
        n = _BS[bsc]
        if bsc == 6: n = br.read(8) + 1
        elif bsc == 7: n = br.read(16) + 1
        if src_ == 12: br.read(8)
        elif src_ in (13, 14): br.read(16)
        br.read(8)
        if not n or ch > 10: raise ValueError('FLAC : en-tête de trame invalide')
        bps = _SS[ssc] or 16; nch = ch + 1 if ch < 8 else 2
        chans = [_subframe(br, n, bps + (1 if (ch == 8 and c == 1) or (ch == 9 and c == 0) or (ch == 10 and c == 1) else 0)) for c in range(nch)]
        br.p = (br.p + 7) & ~7; br.read(16)
        L = chans[0]; R = chans[1] if nch > 1 else chans[0]
        if ch == 8: R = [a - b for a, b in zip(L, chans[1])]
        elif ch == 9: L = [a + b for a, b in zip(chans[0], chans[1])]
        elif ch == 10:
            L = []; R = []
            for m, sd in zip(chans[0], chans[1]):
                m = (m << 1) | (sd & 1); L.append((m + sd) >> 1); R.append((m - sd) >> 1)
        m = min(n, total - len(pcm) // 2)
        for i in range(m): pcm.append(L[i]); pcm.append(R[i])
    return pcm, br.p >> 3

# ------------------------------------------------------------------ images
class CHD:
    kind = 'chd'
    def __init__(s, path):
        s.path = path; s.f = open(path, 'rb'); h = s.f.read(124); s.head = h
        if h[:8] != b'MComprHD' or struct.unpack('>I', h[12:16])[0] != 5: raise ValueError("ce fichier n'est pas un CHD v5")
        s.logical, s.mapoffset = struct.unpack('>QQ', h[32:48]); s.hunkbytes = struct.unpack('>I', h[56:60])[0]
        s.sha1 = h[84:104]
        s.codecs = [h[16 + 4 * i:20 + 4 * i].decode('latin1') for i in range(4)]
        s.f.seek(s.mapoffset); mh = s.f.read(16); s.f.seek(s.mapoffset)
        s.M = decode_map(s.logical, s.hunkbytes, s.f.read(16 + int.from_bytes(mh[0:4], 'big')))
        if s.hunkbytes % FRAME: raise ValueError("ce CHD n'est pas un CD")
        s.fph = s.hunkbytes // FRAME; s.cache = {}
    def _read(s, a, b): s.f.seek(a); return s.f.read(b - a)
    def _root(s, i):
        t, r, k = s.M['typ'][i], i, 0
        while t == 5 and k < 64: r = s.M['off'][r]; t = s.M['typ'][r]; k += 1
        return r, t
    def hunk(s, i):
        """-> (frames bytes with the data as stored, ecc flags or None, compressed subcode or None, codec)"""
        if i in s.cache: return s.cache[i]
        r, t = s._root(i)
        src = s._read(s.M['off'][r], s.M['off'][r] + s.M['ln'][r])
        if t == 4: out = (src, None, None, None)
        else:
            codec = s.codecs[t]; n = s.fph; hb = s.hunkbytes
            eccb = (n + 7) >> 3; clb = 2 if hb < 65536 else 3; hdrb = eccb + clb
            cbase = int.from_bytes(src[eccb:eccb + clb], 'big')
            if codec == 'cdlz': base = _lzma_raw(src[hdrb:hdrb + cbase], n * SEC)
            elif codec == 'cdzl': base = _inflate(src[hdrb:hdrb + cbase])
            elif codec == 'cdfl':   # FLAC, no ECC flags / length header; samples rebuilt as big-endian bytes
                pcm, used = flac_decode(src, n * SEC // 4)
                base = struct.pack('>%dh' % len(pcm), *pcm)
                fr = bytearray(hb)
                for k in range(n): fr[k * FRAME:k * FRAME + SEC] = base[k * SEC:(k + 1) * SEC]
                out = (bytes(fr), bytes(eccb), src[used:], codec)
                if len(s.cache) > 64: s.cache.clear()
                s.cache[i] = out
                return out
            else: raise ValueError('codec CHD non géré : %s' % codec)
            fr = bytearray(hb)
            for k in range(n): fr[k * FRAME:k * FRAME + SEC] = base[k * SEC:(k + 1) * SEC]
            out = (bytes(fr), src[:eccb], src[hdrb + cbase:], codec)
        if len(s.cache) > 64: s.cache.clear()
        s.cache[i] = out
        return out
    def sector(s, lba):
        h = s.hunk(lba // s.fph)[0]; f = lba % s.fph
        return h[f * FRAME:f * FRAME + SEC]
    def raw_hunk(s, i):
        """the full hunk, frames with sync / ECC rebuilt where the codec stripped them, plus the subcode"""
        fr, flags, sub, codec = s.hunk(i)
        out = bytearray(fr)
        if flags is None: return out
        subd = _inflate(sub)
        for k in range(s.fph):
            out[k * FRAME + SEC:(k + 1) * FRAME] = subd[k * 96:(k + 1) * 96]
            if flags[k >> 3] & (1 << (k & 7)):
                sec = out[k * FRAME:k * FRAME + SEC]; sec[0:12] = SYNC; ecc(sec); out[k * FRAME:k * FRAME + SEC] = sec
        return out

class BIN:
    """raw sectors of 2352 bytes: the data track (track 1) at the start of the file"""
    kind = 'bin'
    def __init__(s, path):
        import os
        s.path = path; s.f = open(path, 'rb'); s.size = os.path.getsize(path)
    def sector(s, lba): s.f.seek(lba * SEC); return s.f.read(SEC)

def _bcd(x): return (x // 10) * 16 + x % 10
def _msf_bytes(lba):
    a = lba + 150; return bytes([_bcd(a // 4500), _bcd(a // 75 % 60), _bcd(a % 75)])
K_NONE, K_DATA, K_EOF, K_VD, K_F2, K_STR, K_STRL = range(7)

class ISO:
    """.iso: 2048 bytes of user data per sector. sector() rebuilds a raw sector (sync, header, subheader; EDC/ECC left
    at 0, fix_sector computes them) with the subheaders of a PS1 disc, from the file system (Disc.iso_map): system
    area 0..11 data / 12..15 form 2, volume descriptors 0x09 (terminator 0x89), path tables / directories / files 0x08
    and 0x89 on their last sector, movies (.STR / .XA): video sectors (word 0x80010160) file 1 channel 1 0x48, empty
    sectors file 1, other sectors = XA sound (file 1 channel 1, form 2, 0x64, coding 1: their 2048 bytes are the start
    of the 2324 of the disc), EOF bit on the last sector; elsewhere 0. Checked on both Cool Boarders 2 discs: every
    rebuilt subheader is the one of the disc (same rules as port/src/cdrom.c and site/remix/disc.js)."""
    kind = 'iso'
    def __init__(s, path):
        import os
        s.path = path; s.f = open(path, 'rb'); s.size = os.path.getsize(path); s.n = s.size // 2048; s.smap = None
    def user(s, lba):
        if lba >= s.n: return bytes(2048)
        s.f.seek(lba * 2048); return s.f.read(2048)
    def sector(s, lba):
        d = s.user(lba); k = s.smap[lba] if s.smap is not None and lba < len(s.smap) else K_NONE
        sh = (0, 0, 0, 0)
        if k == K_DATA: sh = (0, 0, 0x08, 0)
        elif k == K_EOF: sh = (0, 0, 0x89, 0)
        elif k == K_VD: sh = (0, 0, 0x09, 0)
        elif k == K_F2: sh = (0, 0, 0x20, 0)
        elif k in (K_STR, K_STRL):
            eof = 0x80 if k == K_STRL else 0
            if d[:4] == b'\x60\x01\x01\x80': sh = (1, 1, 0x48 | eof, 0)
            elif not any(d): sh = (1, 0, 0, 0)
            else: sh = (1, 1, 0x64 | eof, 1)
        return SYNC + _msf_bytes(lba) + b'\x02' + bytes(sh) * 2 + d + bytes(SEC - 24 - 2048)

def parse_cue(path):
    """-> [{'path', 'type' (BINARY, MOTOROLA, WAVE), 'tracks': [{'n', 'mode', 'index': {n: frames}, 'pregap'}]}]"""
    import os
    files = []; cur = None; tr = None
    base = os.path.dirname(os.path.abspath(path))
    for line in open(path, encoding='latin1').read().lstrip('\ufeff\xef\xbb\xbf').splitlines():
        w = line.strip()
        m = re.match(r'FILE\s+(?:"([^"]*)"|(\S+))\s*(\S*)', w, re.I)
        if m:
            name = m.group(1) if m.group(1) is not None else m.group(2)
            cur = {'path': name if os.path.isabs(name) else os.path.join(base, name), 'name': name, 'type': (m.group(3) or 'BINARY').upper(), 'tracks': []}
            files.append(cur); continue
        m = re.match(r'TRACK\s+(\d+)\s+(\S+)', w, re.I)
        if m and cur is not None:
            tr = {'n': int(m.group(1)), 'mode': m.group(2).upper(), 'index': {}, 'pregap': 0}; cur['tracks'].append(tr); continue
        m = re.match(r'(INDEX\s+(\d+)|PREGAP)\s+(\d+):(\d+):(\d+)', w, re.I)
        if m and tr is not None:
            f = (int(m.group(3)) * 60 + int(m.group(4))) * 75 + int(m.group(5))
            if m.group(2) is not None: tr['index'][int(m.group(2))] = f
            else: tr['pregap'] = f
    if not files or not files[0]['tracks']: raise ValueError("ce .cue n'a pas de piste")
    return files

def find_cue(path):
    """the .cue next to a .bin / .iso that names it (same base name first), or None"""
    import os
    d = os.path.dirname(os.path.abspath(path)); fn = os.path.basename(path)
    same = os.path.splitext(path)[0]
    for c in (same + '.cue', same + '.CUE'):
        if os.path.isfile(c):
            try:
                if any(os.path.basename(f['name'].replace('\\', '/')).lower() == fn.lower() for f in parse_cue(c)): return c
            except Exception: pass
    try: names = sorted(os.listdir(d))
    except OSError: return None
    for c in names:
        if not c.lower().endswith('.cue'): continue
        p = os.path.join(d, c)
        try:
            if os.path.getsize(p) < 1 << 20 and any(os.path.basename(f['name'].replace('\\', '/')).lower() == fn.lower() for f in parse_cue(p)): return p
        except Exception: pass
    return None

class Disc:
    """ISO9660 view of the data track of a CHD, BIN/CUE (one or several .bin), lone BIN or ISO"""
    def __init__(s, path):
        import os
        s.cue = None; s.cue_path = None
        if path.lower().endswith('.cue'):
            s.cue_path = path; s.cue = parse_cue(path)
            f0 = s.cue[0]; t0 = f0['tracks'][0]
            if t0['n'] != 1 or t0['mode'] == 'AUDIO': raise ValueError("la piste 1 de ce .cue n'est pas la piste de données")
            if t0['index'].get(1, 0): raise ValueError('piste 1 décalée dans son fichier : non gérée')
            if t0['mode'].endswith('/2048'): s.img = ISO(f0['path'])
            elif t0['mode'].endswith('/2352'): s.img = BIN(f0['path'])
            else: raise ValueError('piste de données %s non gérée (MODE2/2352 ou /2048)' % t0['mode'])
        else:
            with open(path, 'rb') as f: magic = f.read(16)
            size = os.path.getsize(path)
            if magic[:8] == b'MComprHD': s.img = CHD(path)
            else:
                iso = False
                if magic[:12] != SYNC and size % 2048 == 0 and size >= 17 * 2048:
                    with open(path, 'rb') as f: f.seek(16 * 2048); iso = f.read(8)[1:6] == b'CD001'
                s.img = ISO(path) if iso else BIN(path)
                c = find_cue(path)
                if c:
                    cue = parse_cue(c)
                    if os.path.basename(cue[0]['name'].replace('\\', '/')).lower() == os.path.basename(path).lower(): s.cue_path = c; s.cue = cue
        s.kind = s.img.kind
        pvd = s.user(16)
        if pvd[1:6] != b'CD001': raise ValueError("pas de système de fichiers ISO9660 sur ce disque")
        s.files = {}; s.dirs = [(struct.unpack_from('<I', pvd, 158)[0], struct.unpack_from('<I', pvd, 166)[0])]
        s._walk(struct.unpack_from('<I', pvd, 158)[0], struct.unpack_from('<I', pvd, 166)[0], '')
        if s.kind == 'iso': s.img.smap = s.iso_map()
    def user(s, lba):
        if s.kind == 'iso': return s.img.user(lba)
        return s.img.sector(lba)[24:24 + 2048]
    def _walk(s, lba, size, path):
        for k in range(-(-size // 2048)):
            d = s.user(lba + k); i = 0
            while i < 2048:
                L = d[i]
                if not L: break
                elba, esz = struct.unpack_from('<I', d, i + 2)[0], struct.unpack_from('<I', d, i + 10)[0]
                fl, nl = d[i + 25], d[i + 32]; name = d[i + 33:i + 33 + nl]
                if name not in (b'\0', b'\1'):
                    p = path + '/' + name.decode('latin1').split(';')[0]
                    s.files[p] = (elba, esz, fl & 2 != 0)
                    if fl & 2: s._walk(elba, esz, p)
                i += L
    def iso_map(s):
        """kind of each sector of the data track (K_*), from the file system: subheaders of an .iso"""
        n = s.img.n; m = bytearray(n)
        def mark(lba, cnt, k):
            for i in range(cnt):
                if lba + i < n: m[lba + i] = (K_STRL if k == K_STR else K_EOF if k == K_DATA else k) if i == cnt - 1 else k
        mark(0, 12, K_DATA); m[11] = K_DATA; mark(12, 4, K_F2)
        pvd = s.user(16)
        for l in range(16, 48):
            d = s.user(l)
            if d[0] == 255: mark(l, 1, K_EOF); break
            mark(l, 1, K_VD)
        pn = -(-struct.unpack_from('<I', pvd, 132)[0] // 2048)
        for a in (struct.unpack_from('<I', pvd, 140)[0], struct.unpack_from('<I', pvd, 144)[0], struct.unpack_from('>I', pvd, 148)[0], struct.unpack_from('>I', pvd, 152)[0]):
            if a: mark(a, pn, K_DATA)
        mark(s.dirs[0][0], -(-s.dirs[0][1] // 2048), K_DATA)
        for p, (a, sz, isdir) in s.files.items():
            film = not isdir and p.upper().endswith(('.STR', '.XA'))
            mark(a, max(1, -(-sz // 2048)), K_STR if film else K_DATA)
        return m
    def read_file(s, p):
        lba, size, _ = s.files[p]
        return b''.join(s.user(lba + k) for k in range(-(-size // 2048)))[:size]
    def read_user(s, addr, n):
        out = bytearray()
        while len(out) < n:
            a = addr + len(out); l, o = divmod(a, 2048); m = min(n - len(out), 2048 - o)
            out += s.user(l)[o:o + m]
        return bytes(out)
    def data_frames(s):
        """sectors of the data track"""
        if s.kind == 'chd': return next(int(cht2(dt)['FRAMES']) for tg, _, dt in read_meta(s.img) if tg in (b'CHT2', b'CHTR'))
        if s.kind == 'iso': return s.img.n
        if s.cue and len(s.cue[0]['tracks']) > 1: return s.cue[0]['tracks'][1]['index'].get(0, s.cue[0]['tracks'][1]['index'].get(1))
        da = s.audio_tracks()
        return da[0][0] - 150 if da else s.img.size // SEC
    def audio_tracks(s):
        """lone .bin / .iso: the /CDDA/*.DA files (start of each audio track, INDEX 01 = their sector) -> [(lba, frames)]"""
        return sorted((l, -(-sz // 2048)) for p, (l, sz, d) in s.files.items() if not d and p.upper().endswith('.DA'))
    def has_audio(s):
        """the image holds the CD audio tracks (music)"""
        import os
        if s.kind == 'chd': return any(cht2(dt).get('TYPE') == 'AUDIO' for tg, _, dt in read_meta(s.img) if tg in (b'CHT2', b'CHTR'))
        if s.kind == 'iso': return False
        if s.cue: return any(t['mode'] == 'AUDIO' and os.path.isfile(f['path']) for f in s.cue for t in f['tracks'])
        da = s.audio_tracks()
        return bool(da) and da[0][0] < s.img.size // SEC

# ------------------------------------------------------------------ Remix delta (CB2D v1)
def boot_exe(disc):
    """path of the executable named by SYSTEM.CNF (SCES_009.92 in Europe, SCUS_943.58 in the USA)"""
    try:
        m = re.search(rb'BOOT\s*=\s*cdrom:\\?([^;\s]+)', disc.read_file('/SYSTEM.CNF'), re.I)
        if m: return '/' + m.group(1).decode('latin1').lstrip('\\')
    except KeyError: pass
    return '/SCES_009.92'

class SourceError(ValueError):
    """the disc is not the original game the patch expects"""

def apply_delta(disc, P, log=lambda m: None):
    """-> {lba: (subheader 8 bytes, user data 2048 bytes)}"""
    if P[:4] != b'CB2D': raise ValueError('patch invalide')
    crc, size, n = struct.unpack_from('<III', P, 8)
    exe = disc.read_file(boot_exe(disc))
    if len(exe) != size or zlib.crc32(exe) != crc: raise SourceError("ce disque n'est pas le Cool Boarders 2 d'origine attendu par ce patch")
    o = 20; mods = {}
    for i in range(n):
        lba = struct.unpack_from('<I', P, o)[0]; sub = P[o + 4:o + 12]; nops = struct.unpack_from('<H', P, o + 12)[0]; o += 14
        data = bytearray()
        for _ in range(nops):
            kind, ln = P[o], struct.unpack_from('<H', P, o + 1)[0]; o += 3
            if kind == 0: data += disc.read_user(struct.unpack_from('<I', P, o)[0], ln); o += 4
            else: data += P[o:o + ln]; o += ln
        assert len(data) == 2048, (lba, len(data))
        mods[lba] = (bytes(sub), bytes(data))
        if i % 256 == 0: log('%d/%d secteurs' % (i, n))
    return mods

def _patch_sector(sec, m):
    s = bytearray(sec)
    if isinstance(m, tuple): s[16:24] = m[0]; s[24:24 + 2048] = m[1]
    else: s[24:24 + 2048] = m
    if s[0] != 0 or s[1] != 255: s[0:12] = SYNC
    return fix_sector(s)

def write_patched(disc, mods, dst, log=lambda m: None, progress=lambda f: None):
    """write a copy of the disc image with the given user-data sectors replaced
    mods: {lba: (subheader8, data2048) | data2048}"""
    img = disc.img; lbas = sorted(mods)
    if img.kind == 'iso':                     # user data only (subheaders, EDC/ECC: not in an .iso)
        with open(dst, 'wb') as out:
            cur = 0
            for l in lbas + [None]:
                end = img.size if l is None else l * 2048
                img.f.seek(cur)
                while cur < end:
                    b = img.f.read(min(1 << 22, end - cur)); out.write(b); cur += len(b); progress(cur / img.size)
                if l is None: break
                m = mods[l]; out.write(m[1] if isinstance(m, tuple) else m); cur = (l + 1) * 2048
        return
    if img.kind == 'bin':
        with open(dst, 'wb') as out:
            cur = 0
            for l in lbas + [None]:
                end = img.size if l is None else l * SEC
                img.f.seek(cur)
                while cur < end:
                    b = img.f.read(min(1 << 22, end - cur)); out.write(b); cur += len(b); progress(cur / img.size)
                if l is None: break
                out.write(_patch_sector(img.sector(l), mods[l])); cur = (l + 1) * SEC
        return
    hunks = {}
    for l in lbas:
        hi, f = divmod(l, img.fph)
        if hi not in hunks: hunks[hi] = img.raw_hunk(hi)
        h = hunks[hi]; h[f * FRAME:f * FRAME + SEC] = _patch_sector(h[f * FRAME:f * FRAME + SEC], mods[l])
    log('%d blocs CHD réécrits' % len(hunks))
    patch_hunks(img, {i: (crc16(d), bytes(d)) for i, d in hunks.items()}, dst, progress=progress)

def output_ext(disc):
    """extension of the image write_output makes from this source: .chd, .cue (BIN/CUE) or .iso"""
    if disc.cue: return '.cue'
    return {'chd': '.chd', 'iso': '.iso'}.get(disc.kind, '.cue')

def _msf(f): return '%02d:%02d:%02d' % (f // 4500, f // 75 % 60, f % 75)

def write_output(disc, mods, dst, log=lambda m: None, progress=lambda f: None):
    """the patched image, same format as the source, at dst (output_ext(disc)); returns the written files.
    - CHD: write_patched;  .iso: an .iso (no music: an .iso has no audio tracks);
    - BIN/CUE with one .bin per track: dst.cue + "<name> (Track 01).bin" (patched data track) + the other tracks copied
      under the new name;  one .bin (with its .cue, or a lone .bin): dst.cue + <name>.bin, the .cue rewritten (lone
      .bin: made from the /CDDA/*.DA files, INDEX 00 two seconds before each audio track).
    Each file is written as .part, then renamed."""
    import os, shutil
    if disc.kind == 'chd' or (disc.kind == 'iso' and not disc.cue):
        write_patched(disc, mods, dst + '.part', log=log, progress=progress); os.replace(dst + '.part', dst); return [dst]
    dext = '.iso' if disc.kind == 'iso' else '.bin'                    # data track of the .cue: .bin, or .iso (MODE2/2048)
    base = os.path.splitext(dst)[0]; name = os.path.basename(base); out_dir = os.path.dirname(os.path.abspath(dst))
    done = []
    def fin():
        for f in done: os.replace(f + '.part', f)
    if disc.cue and len(disc.cue) > 1:                                   # one file per track
        lines = []; total = sum(os.path.getsize(f['path']) for f in disc.cue if os.path.isfile(f['path'])); pos = [0]
        for k, f in enumerate(disc.cue):
            ns = [t['n'] for t in f['tracks']]
            fn = '%s (Track %02d).bin' % (name, ns[0]) if len(ns) == 1 else '%s (Track %02d-%02d).bin' % (name, ns[0], ns[-1])
            if f['type'] == 'WAVE': fn = fn[:-4] + '.wav'
            elif k == 0: fn = fn[:-4] + dext
            outp = os.path.join(out_dir, fn)
            if k == 0:
                write_patched(disc, mods, outp + '.part', log=log, progress=lambda x: progress(x * os.path.getsize(f['path']) / total))
                pos[0] += os.path.getsize(f['path'])
            else:
                if not os.path.isfile(f['path']): raise ValueError('piste du .cue introuvable : %s' % f['path'])
                with open(f['path'], 'rb') as a, open(outp + '.part', 'wb') as b:
                    while True:
                        blk = a.read(1 << 22)
                        if not blk: break
                        b.write(blk); pos[0] += len(blk); progress(pos[0] / total)
            done.append(outp)
            lines.append('FILE "%s" %s' % (fn, f['type']))
            for t in f['tracks']:
                lines.append('  TRACK %02d %s' % (t['n'], t['mode']))
                if t['pregap']: lines.append('    PREGAP %s' % _msf(t['pregap']))
                for i in sorted(t['index']): lines.append('    INDEX %02d %s' % (i, _msf(t['index'][i])))
        log('%d fichiers .bin écrits' % len(done))
    else:                                                               # one .bin
        binp = base + dext
        write_patched(disc, mods, binp + '.part', log=log, progress=progress); done.append(binp)
        if disc.cue:
            lines = []
            for f in disc.cue:
                lines.append('FILE "%s" %s' % (os.path.basename(binp), f['type']))
                for t in f['tracks']:
                    lines.append('  TRACK %02d %s' % (t['n'], t['mode']))
                    if t['pregap']: lines.append('    PREGAP %s' % _msf(t['pregap']))
                    for i in sorted(t['index']): lines.append('    INDEX %02d %s' % (i, _msf(t['index'][i])))
        else:
            lines = ['FILE "%s" BINARY' % os.path.basename(binp), '  TRACK 01 MODE2/2352', '    INDEX 01 00:00:00']
            n = disc.img.size // SEC; t = 2
            for l, fr in disc.audio_tracks():
                if l >= n: break
                lines += ['  TRACK %02d AUDIO' % t, '    INDEX 00 %s' % _msf(l - 150), '    INDEX 01 %s' % _msf(l)]; t += 1
            if t == 2: log('.bin sans pistes audio : .cue de la piste de données seule (pas de musique)')
    with open(base + '.cue.part', 'w', encoding='latin1', newline='\n') as c: c.write('\n'.join(lines) + '\n')
    done.append(base + '.cue'); fin()
    return done

def patch_hunks(img, hunks, dst, progress=lambda f: None):
    """new CHD = the source with the given hunks replaced by uncompressed ones (hunks: {i: (crc16, data)})"""
    M = img.M; N = M['n']; hb = img.hunkbytes
    typ = [0] * N; ln = [0] * N; off = [0] * N; crc = [0] * N; parts = []; cur = M['first']
    def root(t):
        k = 0
        while M['typ'][t] == 5 and k < 64: t = M['off'][t]; k += 1
        return t
    for i in range(N):
        if i in hunks:
            c, d = hunks[i]; typ[i] = 4; ln[i] = hb; off[i] = cur; crc[i] = c; parts.append(d); cur += hb; continue
        t = M['typ'][i]; r = i
        if t == 5:
            r = root(M['off'][i])
            if r not in hunks and M['off'][i] not in hunks:
                typ[i] = 5; ln[i] = 0; off[i] = M['off'][i]; crc[i] = 0; continue
            t = M['typ'][r]
        typ[i] = t; ln[i] = M['ln'][r]; crc[i] = M['crc'][r]; off[i] = cur
        a = M['off'][r]; b = a + M['ln'][r]
        if parts and isinstance(parts[-1], list) and parts[-1][1] == a: parts[-1][1] = b
        else: parts.append([a, b])
        cur += M['ln'][r]
    lb, sb = M['lb'], M['sb']
    for i in range(N):
        if typ[i] <= 3:
            while ln[i] >= (1 << lb): lb += 1
        if typ[i] == 5:
            while off[i] >= (1 << sb): sb += 1
    bw = _BW(); bw.write(1, 4); bw.write(4, 4); bw.write(13, 4)   # 16 codes of 4 bits: code == symbol
    for i in range(N): bw.write(typ[i], 4)
    for i in range(N):
        if typ[i] <= 3: bw.write(ln[i], lb); bw.write(crc[i], 16)
        elif typ[i] == 4: bw.write(crc[i], 16)
        else: bw.write(off[i], sb)
    bits = bw.bytes()
    mapcrc = crc16(_rawmap(typ, [hb if typ[i] == 4 else ln[i] for i in range(N)], off, crc))
    mhdr = len(bits).to_bytes(4, 'big') + M['first'].to_bytes(6, 'big') + mapcrc.to_bytes(2, 'big') + bytes([lb, sb, M['pb'], 0])
    prefix = bytearray(img._read(0, M['first'])); prefix[40:48] = cur.to_bytes(8, 'big')
    total = cur; done = 0
    with open(dst, 'wb') as out:
        out.write(prefix)
        for p in parts:
            if isinstance(p, list):
                a, b = p
                while a < b:
                    blk = img._read(a, min(b, a + (1 << 22))); out.write(blk); a += len(blk); done += len(blk); progress(done / total)
            else: out.write(p); done += len(p); progress(done / total)
        out.write(mhdr); out.write(bits)

# ------------------------------------------------------------------ soundtrack swap (music of another disc)
def read_meta(img):
    """CHD metadata entries -> [(tag, flags, data)] in file order"""
    out = []; mo = struct.unpack('>Q', img.head[48:56])[0]
    while mo:
        h = img._read(mo, mo + 16); tag = h[:4]; flags = h[4]; ln = int.from_bytes(h[5:8], 'big'); nxt = struct.unpack('>Q', h[8:16])[0]
        out.append((tag, flags, img._read(mo + 16, mo + 16 + ln))); mo = nxt
    return out

def cht2(data):
    s = data.split(b'\0')[0].decode('latin1')
    return {k: v for k, v in (x.split(':', 1) for x in s.split())}

# Cool Boarders 2: which track of the USA disc plays where the European game expects BGMx (from the play calls of
# both versions: menus 2 and 3 identical, 13/16/17/18 in Europe = 14/17/18/19 in the USA, the race tracks 4..12 in order)
CB2_US_MUSIC = {k: (k if k <= 12 else k + 1) for k in range(2, 21)}
# the other way (USA game, European music): USA 2..13 -> same number (USA BGML, track 13, has no European counterpart
# and no fixed play call: it takes the European 13), USA 14..21 -> 13..20
CB2_PAL_MUSIC = {k: (k if k <= 13 else k - 1) for k in range(2, 22)}

def compose_soundtrack(eu, us, mods, dst, mapping=CB2_US_MUSIC, log=lambda m: None, progress=lambda f: None):
    """New CHD = data track of `eu` (with the user-data sectors `mods` replaced, e.g. the Remix) + all audio tracks of
    `us`, copied as they are (still compressed). The /CDDA/BGMx.DA records of `eu` are pointed at the `us` tracks given
    by `mapping` (European BGM number -> USA track number, BGMA = 2). Both must be CHD (Disc objects).
    Works both ways: eu = USA disc, us = European disc, mapping = CB2_PAL_MUSIC (the USA game finds its music through
    the /CDDA records too)."""
    A, B = eu.img, us.img
    if A.kind != 'chd' or B.kind != 'chd': raise ValueError('les deux disques doivent être des CHD')
    if A.hunkbytes != B.hunkbytes: raise ValueError('CHD de géométries différentes')
    if A.codecs != B.codecs: raise ValueError('CHD compressés différemment (recompresse-les avec la même version de chdman)')
    ma, mb = read_meta(A), read_meta(B)
    ta = [(t, f, cht2(d)) for t, f, d in ma if t in (b'CHT2', b'CHTR')]; tb = [(t, f, cht2(d)) for t, f, d in mb if t in (b'CHT2', b'CHTR')]
    a1 = int(ta[0][2]['FRAMES']); b1 = int(tb[0][2]['FRAMES'])
    start = b1 + (-b1) % 4                                   # first CHD frame of the audio of `us`
    fph = A.fph
    if start % 4: raise ValueError('disposition des pistes inattendue (piste de données %d secteurs)' % b1)
    # The audio hunks of `us` are copied as stored: they keep their place in the hunk grid, moved down by k whole
    # hunks when the data track of `eu` is longer than the one of `us` (USA disc + European music: 65799 > 65795
    # sectors, k = 1). The data track is grown to b1 + k * fph sectors (empty mode 2 sectors), so that the audio
    # starts sh = k * fph frames later than on `us`. A hunk holding both data and audio frames is rebuilt.
    k = max(0, -(-(a1 - b1) // fph)); sh = k * fph
    nb1, nstart = b1 + sh, start + sh                        # new data track length, first audio frame
    HA, HB = nstart // fph, -(-nstart // fph)                # hunks before / from the audio (HA < HB: mixed hunk)
    # ---- /CDDA records of `eu` -> tracks of `us`
    us_rec = {p.split('/')[-1]: (l, s) for p, (l, s, d) in us.files.items() if p.startswith('/CDDA/')}
    mods = dict(mods)
    def user(l):
        m = mods.get(l)
        return bytearray(m[1] if isinstance(m, tuple) else m) if m is not None else bytearray(eu.user(l))
    dlba = eu.files['/CDDA'][0]; dsec = -(-eu.files['/CDDA'][1] // 2048)
    for kk in range(dsec):
        d = user(dlba + kk); i = 0
        while i < 2048 and d[i]:
            L = d[i]; nl = d[i + 32]; name = d[i + 33:i + 33 + nl].decode('latin1').split(';')[0]
            if name.startswith('BGM') and name.endswith('.DA'):
                n = ord(name[3]) - ord('A') + 2; m = mapping.get(n)
                src = 'BGM%s.DA' % chr(ord('A') + m - 2) if m else None
                if src in us_rec:
                    l, s = us_rec[src]; l += sh
                    d[i + 2:i + 10] = struct.pack('<I', l) + struct.pack('>I', l); d[i + 10:i + 18] = struct.pack('<I', s) + struct.pack('>I', s)
                    log('%s -> piste %s de l\'autre disque' % (name, src))
            i += L
        old = mods.get(dlba + kk)
        mods[dlba + kk] = (old[0], bytes(d)) if isinstance(old, tuple) else bytes(d)
    # ---- data hunks of `eu`: changed ones rebuilt (uncompressed), the rest copied as stored
    empty = bytearray(SEC)
    new = {}                                                 # hunk -> raw bytes
    for l in sorted(mods):
        hi, f = divmod(l, fph)
        if hi not in new: new[hi] = A.raw_hunk(hi)
        h = new[hi]; h[f * FRAME:f * FRAME + SEC] = _patch_sector(h[f * FRAME:f * FRAME + SEC], mods[l])
    for hi in range(a1 // fph, HB):                          # hunks where the data track grows (and the mixed one)
        h = new.get(hi) or A.raw_hunk(hi); new[hi] = h
        for f in range(fph):
            fr = hi * fph + f
            if fr < a1: continue
            if fr >= nstart:                                  # first audio frames of `us`, with their subcode
                bh = B.raw_hunk((fr - sh) // fph); g = (fr - sh) % fph
                h[f * FRAME:(f + 1) * FRAME] = bh[g * FRAME:(g + 1) * FRAME]; continue
            if fr < nb1:                                      # empty mode 2 form 1 sector
                s = bytearray(SEC); s[0:12] = SYNC; a = fr + 150
                s[12:16] = bytes([(a // 4500) // 10 * 16 + (a // 4500) % 10, ((a // 75) % 60) // 10 * 16 + (a // 75) % 60 % 10, (a % 75) // 10 * 16 + a % 75 % 10, 2])
                fix_sector(s); h[f * FRAME:f * FRAME + SEC] = s
            else: h[f * FRAME:f * FRAME + SEC] = empty
            h[f * FRAME + SEC:(f + 1) * FRAME] = bytes(FRAME - SEC)
    # ---- the map: hunks 0..HB-1 from A, HB.. from B (B hunk j = new hunk j + k)
    N = B.M['n'] + k; typ = [0] * N; ln = [0] * N; off = [0] * N; crc = [0] * N; parts = []
    hdr = bytearray(A.head); first = len(hdr); cur = first
    def root(M, t):
        n_ = 0
        while M['typ'][t] == 5 and n_ < 64: t = M['off'][t]; n_ += 1
        return t
    for i in range(N):
        if i in new:
            d = bytes(new[i]); typ[i] = 4; ln[i] = A.hunkbytes; off[i] = cur; crc[i] = crc16(d); parts.append(d); cur += len(d); continue
        img, M, lo, hi_, dk = (A, A.M, 0, HB, 0) if i < HB else (B, B.M, HB - k, B.M['n'], k)
        j = i - dk                                           # index of the hunk in its source CHD
        t = M['typ'][j]; r = j
        if t == 5:
            r = root(M, M['off'][j])
            if lo <= r < hi_ and r + dk not in new and M['off'][j] < j and lo <= M['off'][j] < hi_:
                typ[i] = 5; off[i] = M['off'][j] + dk; continue
            t = M['typ'][r]
        typ[i] = t; ln[i] = M['ln'][r]; crc[i] = M['crc'][r]; off[i] = cur
        parts.append((img, M['off'][r], M['off'][r] + M['ln'][r])); cur += M['ln'][r]
    # ---- metadata: track 1 from the European disc (grown to the USA length), audio tracks from the USA disc
    meta = []
    t, f, _ = ta[0]
    for tag, flags, data in ma:
        if tag in (b'CHT2', b'CHTR'): continue
        meta.append((tag, flags, data))
    d1 = [d for tg, fl, d in ma if tg in (b'CHT2', b'CHTR')][0].split(b'\0')[0].decode('latin1')
    d1 = re.sub(r'FRAMES:\d+', 'FRAMES:%d' % nb1, d1).encode('latin1') + b'\0'
    meta.append((t, f, d1))
    meta += [(tg, fl, d) for tg, fl, d in mb if tg in (b'CHT2', b'CHTR')][1:]
    metablob = bytearray(); metaoff = cur
    for k, (tag, flags, data) in enumerate(meta):
        nxt = 0 if k == len(meta) - 1 else metaoff + len(metablob) + 16 + len(data)
        metablob += tag + bytes([flags]) + len(data).to_bytes(3, 'big') + nxt.to_bytes(8, 'big') + data
    cur += len(metablob)
    # ---- map encoding (16 codes of 4 bits, same as patch_hunks)
    lb, sb = 0, 0
    for i in range(N):
        if typ[i] <= 3:
            while ln[i] >= (1 << lb): lb += 1
        if typ[i] == 5:
            while off[i] >= (1 << sb): sb += 1
    bw = _BW(); bw.write(1, 4); bw.write(4, 4); bw.write(13, 4)
    for i in range(N): bw.write(typ[i], 4)
    for i in range(N):
        if typ[i] <= 3: bw.write(ln[i], lb); bw.write(crc[i], 16)
        elif typ[i] == 4: bw.write(crc[i], 16)
        else: bw.write(off[i], sb)
    bits = bw.bytes()
    mapcrc = crc16(_rawmap(typ, [A.hunkbytes if typ[i] == 4 else ln[i] for i in range(N)], off, crc))
    mhdr = len(bits).to_bytes(4, 'big') + first.to_bytes(6, 'big') + mapcrc.to_bytes(2, 'big') + bytes([lb, sb, B.M['pb'], 0])
    hdr[32:40] = (N * A.hunkbytes).to_bytes(8, 'big'); hdr[40:48] = cur.to_bytes(8, 'big'); hdr[48:56] = metaoff.to_bytes(8, 'big')
    total = cur + 16 + len(bits); done = 0
    with open(dst, 'wb') as out:
        out.write(hdr)
        for p in parts:
            if isinstance(p, tuple):
                img, a, b = p
                while a < b:
                    blk = img._read(a, min(b, a + (1 << 22))); out.write(blk); a += len(blk); done += len(blk)
            else: out.write(p); done += len(p)
            progress(done / total)
        out.write(metablob); out.write(mhdr); out.write(bits)
    log('%d blocs : %d du disque de base, %d de l\'autre disque' % (N, HB, N - HB))

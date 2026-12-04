# Lecture minimale d'une police TrueType (contours quadratiques) : cmap 4/12, loca, glyf (simples et composés), hmtx.
import struct

class Font:
    def __init__(self, path):
        self.d = d = open(path, 'rb').read()
        n = struct.unpack_from('>H', d, 4)[0]
        self.t = {d[12 + 16 * i:16 + 16 * i].decode('latin1'): struct.unpack_from('>II', d, 20 + 16 * i) for i in range(n)}
        h = self.t['head'][0]
        self.upem = struct.unpack_from('>H', d, h + 18)[0]
        self.locfmt = struct.unpack_from('>h', d, h + 50)[0]
        self.nglyph = struct.unpack_from('>H', d, self.t['maxp'][0] + 4)[0]
        hh = self.t['hhea'][0]
        self.ascent, self.descent = struct.unpack_from('>hh', d, hh + 4)
        self.nhm = struct.unpack_from('>H', d, hh + 34)[0]
        self.cmap = self._cmap()

    def _cmap(self):
        d = self.d; c = self.t['cmap'][0]; n = struct.unpack_from('>H', d, c + 2)[0]; best = None
        for i in range(n):
            pid, eid, off = struct.unpack_from('>HHI', d, c + 4 + 8 * i)
            fmt = struct.unpack_from('>H', d, c + off)[0]
            if pid == 3 and eid in (1, 10) or pid == 0:
                if fmt in (4, 12) and (best is None or fmt == 12): best = (fmt, c + off)
        fmt, o = best; m = {}
        if fmt == 4:
            sc = struct.unpack_from('>H', d, o + 6)[0] // 2
            ends = struct.unpack_from('>%dH' % sc, d, o + 14); st = struct.unpack_from('>%dH' % sc, d, o + 16 + 2 * sc)
            dl = struct.unpack_from('>%dh' % sc, d, o + 16 + 4 * sc); ro_o = o + 16 + 6 * sc; ro = struct.unpack_from('>%dH' % sc, d, ro_o)
            for i in range(sc):
                for ch in range(st[i], min(ends[i], 0x2FFF) + 1):
                    if ro[i] == 0: g = (ch + dl[i]) & 0xFFFF
                    else:
                        a = ro_o + 2 * i + ro[i] + 2 * (ch - st[i]); g = struct.unpack_from('>H', d, a)[0]
                        if g: g = (g + dl[i]) & 0xFFFF
                    m[ch] = g
        else:
            ng = struct.unpack_from('>I', d, o + 12)[0]
            for i in range(ng):
                a, b, g = struct.unpack_from('>III', d, o + 16 + 12 * i)
                if a > 0x2FFF: continue
                for ch in range(a, min(b, 0x2FFF) + 1): m[ch] = g + ch - a
        return m

    def advance(self, g):
        h = self.t['hmtx'][0]
        return struct.unpack_from('>H', self.d, h + 4 * min(g, self.nhm - 1))[0]

    def kern(self, a, b): return 0

    def _loc(self, g):
        l = self.t['loca'][0]
        if self.locfmt == 0: a, b = struct.unpack_from('>HH', self.d, l + 2 * g); return 2 * a, 2 * b
        return struct.unpack_from('>II', self.d, l + 4 * g)

    def contours(self, g, depth=0):
        """liste de contours ; chaque contour : liste de (x, y, sur_la_courbe)"""
        d = self.d; a, b = self._loc(g)
        if a == b: return []
        o = self.t['glyf'][0] + a
        nc = struct.unpack_from('>h', d, o)[0]
        if nc >= 0:
            ends = struct.unpack_from('>%dH' % nc, d, o + 10); p = o + 10 + 2 * nc
            il = struct.unpack_from('>H', d, p)[0]; p += 2 + il
            npt = ends[-1] + 1 if nc else 0; flags = []
            while len(flags) < npt:
                f = d[p]; p += 1; flags.append(f)
                if f & 8: r = d[p]; p += 1; flags += [f] * r
            xs = []; x = 0
            for f in flags:
                if f & 2: v = d[p]; p += 1; x += v if f & 16 else -v
                elif not f & 16: x += struct.unpack_from('>h', d, p)[0]; p += 2
                xs.append(x)
            ys = []; y = 0
            for f in flags:
                if f & 4: v = d[p]; p += 1; y += v if f & 32 else -v
                elif not f & 32: y += struct.unpack_from('>h', d, p)[0]; p += 2
                ys.append(y)
            out = []; s = 0
            for e in ends: out.append([(xs[i], ys[i], flags[i] & 1) for i in range(s, e + 1)]); s = e + 1
            return out
        out = []; p = o + 10
        while True:
            fl, gi = struct.unpack_from('>HH', d, p); p += 4
            if fl & 1: dx, dy = struct.unpack_from('>hh', d, p); p += 4
            else: dx, dy = struct.unpack_from('>bb', d, p); p += 2
            m = (1, 0, 0, 1)
            if fl & 8: s = struct.unpack_from('>h', d, p)[0] / 16384; p += 2; m = (s, 0, 0, s)
            elif fl & 0x40: sx, sy = struct.unpack_from('>hh', d, p); p += 4; m = (sx / 16384, 0, 0, sy / 16384)
            elif fl & 0x80: m = tuple(v / 16384 for v in struct.unpack_from('>hhhh', d, p)); p += 8
            for c in self.contours(gi, depth + 1):
                out.append([(m[0] * x + m[2] * y + dx, m[1] * x + m[3] * y + dy, on) for x, y, on in c])
            if not fl & 0x20: break
        return out

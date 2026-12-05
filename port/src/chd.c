/* Lecture d'une image CHD v5 de CD (codecs cdzl, cdlz, cdfl ; blocs non compressés et autoréférencés),
 * même algorithme que tools/cb2disc.py. Permet d'ouvrir directement le .chd du joueur (celui de Batocera). */
#include "chd.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SEC 2352
#define FRAME 2448

struct Chd {
    FILE *f;
    u64 logical, mapoff, metaoff; u32 hunkbytes, fph, nhunks;
    char codecs[4][5];
    u8 *typ; u32 *len; u64 *off;
    /* petit cache de blocs décodés */
    struct { s64 idx; u8 *data; } cache[8]; int cnext;
    u8 *src; u32 srccap;
};

static u64 be(const u8 *p, int n) { u64 v = 0; for (int i = 0; i < n; i++) v = v << 8 | p[i]; return v; }

/* ------------------------------------------------------------------ lecteur de bits (poids fort d'abord) */
typedef struct { const u8 *b; size_t n, p; } Bits;
static u32 bits_read(Bits *r, int n) {
    u32 v = 0;
    while (n--) { size_t i = r->p >> 3; u8 by = i < r->n ? r->b[i] : 0; v = v << 1 | ((by >> (7 - (r->p & 7))) & 1); r->p++; }
    return v;
}

/* ------------------------------------------------------------------ carte des blocs */
static int decode_map(Chd *c, const u8 *m, size_t mlen) {
    u32 mapbytes = (u32)be(m, 4); u64 first = be(m + 4, 6); int lb = m[12], sb = m[13];
    if (16 + (size_t)mapbytes > mlen) return 0;
    Bits br = { m + 16, mapbytes, 0 };
    int lens[16], nl = 0;
    while (nl < 16) {
        int nb = (int)bits_read(&br, 4);
        if (nb != 1) lens[nl++] = nb;
        else { nb = (int)bits_read(&br, 4); if (nb == 1) lens[nl++] = 1; else { int rep = (int)bits_read(&br, 4) + 3; while (rep-- && nl < 16) lens[nl++] = nb; } }
    }
    /* codes canoniques à la manière de chdman */
    u32 histo[33] = { 0 }, codes[16];
    for (int i = 0; i < 16; i++) histo[lens[i]]++;
    u32 cur = 0;
    for (int L = 32; L > 0; L--) { u32 nx = (cur + histo[L]) >> 1; histo[L] = cur; cur = nx; }
    for (int i = 0; i < 16; i++) codes[i] = lens[i] > 0 ? histo[lens[i]]++ : 0xffffffffu;
#define SYM(out) do { u32 cc = 0; int found = -1; for (int l = 1; l <= 16 && found < 0; l++) { cc = cc << 1 | bits_read(&br, 1); \
        for (int s = 0; s < 16; s++) if (lens[s] == l && codes[s] == cc) { found = s; break; } } if (found < 0) return 0; out = found; } while (0)
    u32 n = c->nhunks; int rep = 0, last = 0;
    for (u32 h = 0; h < n; h++) {
        if (rep > 0) { c->typ[h] = (u8)last; rep--; continue; }
        int v; SYM(v);
        if (v == 7) { int a; SYM(a); c->typ[h] = (u8)last; rep = 2 + a; }
        else if (v == 8) { int a, b; SYM(a); SYM(b); c->typ[h] = (u8)last; rep = 2 + 16 + (a << 4) + b; }
        else c->typ[h] = (u8)(last = v);
    }
    u64 curoff = first, lastself = 0;
    for (u32 h = 0; h < n; h++) {
        int t = c->typ[h]; u64 o = curoff; u32 l = 0;
        if (t <= 3) { l = bits_read(&br, lb); curoff += l; bits_read(&br, 16); }
        else if (t == 4) { l = c->hunkbytes; curoff += l; bits_read(&br, 16); }
        else if (t == 5) { lastself = o = bits_read(&br, sb); }
        else if (t == 9 || t == 10) { if (t == 10) lastself++; t = 5; o = lastself; }
        else return 0;
        c->typ[h] = (u8)t; c->len[h] = l; c->off[h] = o;
    }
    return 1;
#undef SYM
}

/* ------------------------------------------------------------------ inflate (deflate brut) */
typedef struct { const u8 *s; size_t n, p; u32 bb; int bc; u8 *o; size_t on, op; } Inf;
static int inf_bit(Inf *d) { if (!d->bc) { d->bb = d->p < d->n ? d->s[d->p++] : 0; d->bc = 8; } int b = d->bb & 1; d->bb >>= 1; d->bc--; return b; }
static u32 inf_bits(Inf *d, int n) { u32 v = 0; for (int i = 0; i < n; i++) v |= (u32)inf_bit(d) << i; return v; }
typedef struct { u16 count[16], sym[288]; } Huff;
static void huff_build(Huff *h, const u8 *len, int n) {
    u16 offs[16]; memset(h->count, 0, sizeof h->count);
    for (int i = 0; i < n; i++) h->count[len[i]]++;
    h->count[0] = 0; offs[1] = 0;
    for (int i = 1; i < 15; i++) offs[i + 1] = offs[i] + h->count[i];
    for (int i = 0; i < n; i++) if (len[i]) h->sym[offs[len[i]]++] = (u16)i;
}
static int huff_dec(Inf *d, const Huff *h) {
    int code = 0, first = 0, idx = 0;
    for (int l = 1; l < 16; l++) {
        code |= inf_bit(d); int cnt = h->count[l];
        if (code - cnt < first) return h->sym[idx + (code - first)];
        idx += cnt; first += cnt; first <<= 1; code <<= 1;
    }
    return -1;
}
static const u16 lbase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
static const u8 lext[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const u16 dbase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const u8 dext[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
static int inflate_raw(const u8 *src, size_t n, u8 *out, size_t on) {
    Inf d = { src, n, 0, 0, 0, out, on, 0 };
    Huff lt, dt; int last;
    do {
        last = inf_bit(&d); int type = (int)inf_bits(&d, 2);
        if (type == 0) {
            d.bc = 0; if (d.p + 4 > n) return 0;
            u32 len = src[d.p] | src[d.p + 1] << 8; d.p += 4;
            if (d.p + len > n || d.op + len > on) return 0;
            memcpy(out + d.op, src + d.p, len); d.p += len; d.op += len; continue;
        }
        u8 lens[320];
        if (type == 1) {
            int i = 0; for (; i < 144; i++) lens[i] = 8; for (; i < 256; i++) lens[i] = 9; for (; i < 280; i++) lens[i] = 7; for (; i < 288; i++) lens[i] = 8;
            huff_build(&lt, lens, 288); for (i = 0; i < 30; i++) lens[i] = 5; huff_build(&dt, lens, 30);
        } else if (type == 2) {
            int hl = (int)inf_bits(&d, 5) + 257, hd = (int)inf_bits(&d, 5) + 1, hc = (int)inf_bits(&d, 4) + 4;
            static const u8 ord[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
            u8 cl[19] = { 0 }; for (int i = 0; i < hc; i++) cl[ord[i]] = (u8)inf_bits(&d, 3);
            Huff ch; huff_build(&ch, cl, 19);
            int i = 0;
            while (i < hl + hd) {
                int s = huff_dec(&d, &ch); if (s < 0) return 0;
                if (s < 16) lens[i++] = (u8)s;
                else { int rep, v = 0; if (s == 16) { if (!i) return 0; v = lens[i - 1]; rep = 3 + (int)inf_bits(&d, 2); } else if (s == 17) rep = 3 + (int)inf_bits(&d, 3); else rep = 11 + (int)inf_bits(&d, 7);
                       while (rep-- && i < hl + hd) lens[i++] = (u8)v; }
            }
            huff_build(&lt, lens, hl); huff_build(&dt, lens + hl, hd);
        } else return 0;
        for (;;) {
            int s = huff_dec(&d, &lt); if (s < 0) return 0;
            if (s < 256) { if (d.op >= on) return 0; out[d.op++] = (u8)s; continue; }
            if (s == 256) break;
            s -= 257; if (s >= 29) return 0;
            u32 len = lbase[s] + inf_bits(&d, lext[s]);
            int ds = huff_dec(&d, &dt); if (ds < 0 || ds >= 30) return 0;
            u32 dist = dbase[ds] + inf_bits(&d, dext[ds]);
            if (dist > d.op || d.op + len > on) return 0;
            for (u32 k = 0; k < len; k++, d.op++) out[d.op] = out[d.op - dist];
        }
    } while (!last);
    return (int)d.op;
}

int chd_inflate(const u8 *src, size_t n, u8 *out, size_t on) { return inflate_raw(src, n, out, on); }   /* images PNG (custom.c) */

/* ------------------------------------------------------------------ LZMA brut (lc=3 lp=0 pb=2), d'après LzmaSpec */
typedef struct { const u8 *s; size_t n, p; u32 range, code; } Rc;
static int rc_bit(Rc *r, u16 *pr) {
    u32 v = *pr, bound = (r->range >> 11) * v; int b;
    if (r->code < bound) { *pr = (u16)(v + ((2048 - v) >> 5)); r->range = bound; b = 0; }
    else { *pr = (u16)(v - (v >> 5)); r->code -= bound; r->range -= bound; b = 1; }
    if (r->range < 0x1000000) { r->range <<= 8; r->code = r->code << 8 | (r->p < r->n ? r->s[r->p++] : 0); }
    return b;
}
static u32 rc_direct(Rc *r, int n) {
    u32 res = 0;
    while (n--) { r->range >>= 1; if (r->code >= r->range) { r->code -= r->range; res = res << 1 | 1; } else res <<= 1;
        if (r->range < 0x1000000) { r->range <<= 8; r->code = r->code << 8 | (r->p < r->n ? r->s[r->p++] : 0); } }
    return res;
}
static u32 rc_tree(Rc *r, u16 *pr, int nb) { u32 m = 1; for (int i = 0; i < nb; i++) m = (m << 1) + rc_bit(r, pr + m); return m - (1u << nb); }
static u32 rc_tree_rev(Rc *r, u16 *pr, int nb) { u32 m = 1, s = 0; for (int i = 0; i < nb; i++) { int b = rc_bit(r, pr + m); m = (m << 1) + b; s |= (u32)b << i; } return s; }
typedef struct { u16 ch[2], lo[16 << 3], mi[16 << 3], hi[256]; } LenDec;
static u32 len_dec(Rc *r, LenDec *l, int ps) {
    if (!rc_bit(r, &l->ch[0])) return rc_tree(r, l->lo + (ps << 3), 3);
    if (!rc_bit(r, &l->ch[1])) return 8 + rc_tree(r, l->mi + (ps << 3), 3);
    return 16 + rc_tree(r, l->hi, 8);
}
static int lzma_raw(const u8 *src, size_t n, u8 *out, size_t size) {
    static u16 lit[0x300 << 3], pos_slot[4 << 6], pos_dec[1 + 114], align[16], is_match[12 << 4], is_rep[12], g0[12], g1[12], g2[12], rep0_long[12 << 4];
    static LenDec lens[2];
    u16 *all[] = { lit, pos_slot, pos_dec, align, is_match, is_rep, g0, g1, g2, rep0_long };
    size_t sz[] = { sizeof lit, sizeof pos_slot, sizeof pos_dec, sizeof align, sizeof is_match, sizeof is_rep, sizeof g0, sizeof g1, sizeof g2, sizeof rep0_long };
    for (int i = 0; i < 10; i++) for (size_t k = 0; k < sz[i] / 2; k++) all[i][k] = 1024;
    for (int j = 0; j < 2; j++) { u16 *p = (u16 *)&lens[j]; for (size_t k = 0; k < sizeof(LenDec) / 2; k++) p[k] = 1024; }
    if (n < 5) return 0;
    Rc r = { src, n, 5, 0xffffffffu, (u32)be(src + 1, 4) };
    u32 rep0 = 0, rep1 = 0, rep2 = 0, rep3 = 0; int state = 0; size_t op = 0;
    const int lc = 3, pbm = 3;
    while (op < size) {
        int ps = (int)(op & pbm);
        if (!rc_bit(&r, &is_match[(state << 4) + ps])) {
            u32 prev = op ? out[op - 1] : 0, base = 0x300 * (prev >> (8 - lc)), sym = 1;
            if (state >= 7) {
                u32 mb_ = out[op - rep0 - 1];
                while (sym < 0x100) { u32 mb = (mb_ >> 7) & 1; mb_ <<= 1; u32 b = rc_bit(&r, &lit[base + ((1 + mb) << 8) + sym]); sym = sym << 1 | b; if (mb != b) break; }
            }
            while (sym < 0x100) sym = sym << 1 | rc_bit(&r, &lit[base + sym]);
            out[op++] = (u8)(sym - 0x100);
            state = state < 4 ? 0 : state < 10 ? state - 3 : state - 6;
            continue;
        }
        u32 ln;
        if (rc_bit(&r, &is_rep[state])) {
            if (!rc_bit(&r, &g0[state])) {
                if (!rc_bit(&r, &rep0_long[(state << 4) + ps])) { state = state < 7 ? 9 : 11; if (op < rep0 + 1) return 0; out[op] = out[op - rep0 - 1]; op++; continue; }
            } else {
                u32 dist;
                if (!rc_bit(&r, &g1[state])) dist = rep1;
                else { if (!rc_bit(&r, &g2[state])) dist = rep2; else { dist = rep3; rep3 = rep2; } rep2 = rep1; }
                rep1 = rep0; rep0 = dist;
            }
            ln = len_dec(&r, &lens[1], ps); state = state < 7 ? 8 : 11;
        } else {
            rep3 = rep2; rep2 = rep1; rep1 = rep0;
            ln = len_dec(&r, &lens[0], ps); state = state < 7 ? 7 : 10;
            u32 slot = rc_tree(&r, pos_slot + ((ln < 3 ? ln : 3) << 6), 6);
            if (slot < 4) rep0 = slot;
            else {
                int nd = (int)(slot >> 1) - 1; u32 dist = (2 | (slot & 1)) << nd;
                if (slot < 14) dist += rc_tree_rev(&r, pos_dec + dist - slot, nd);
                else dist += (rc_direct(&r, nd - 4) << 4) + rc_tree_rev(&r, align, 4);
                rep0 = dist;
                if (rep0 == 0xffffffffu) break;
            }
        }
        ln += 2;
        if (op < (size_t)rep0 + 1) return 0;
        size_t s0 = op - rep0 - 1, end = op + ln < size ? op + ln : size;
        while (op < end) out[op++] = out[s0++];
    }
    return op == size;
}

/* ------------------------------------------------------------------ FLAC (audio CD : échantillons rendus gros-boutistes) */
typedef struct { const u8 *b; size_t n, p; int err; } Fb;
static u32 fb_read(Fb *r, int n) {
    u32 v = 0;
    while (n) {
        size_t i = r->p >> 3; if (i >= r->n) { r->err = 1; return 0; }
        int off = (int)(r->p & 7), take = 8 - off < n ? 8 - off : n;
        v = (v << take) | ((r->b[i] >> (8 - off - take)) & ((1u << take) - 1)); r->p += take; n -= take;
    }
    return v;
}
static s32 fb_signed(Fb *r, int n) { if (!n) return 0; u32 v = fb_read(r, n); return (v >> (n - 1)) ? (s32)(v - (1ull << n)) : (s32)v; }
static u32 fb_unary(Fb *r) {
    u32 q = 0;
    for (;;) {
        size_t i = r->p >> 3; if (i >= r->n) { r->err = 1; return 0; }
        int off = (int)(r->p & 7); u8 by = (u8)(r->b[i] << off);
        if (by) { int z = 0; while (!(by & 0x80)) { by <<= 1; z++; } q += z; r->p += z + 1; return q; }
        q += 8 - off; r->p += 8 - off;
    }
}
static void flac_residual(Fb *br, s32 *out, int n, int order) {
    int method = (int)fb_read(br, 2), pb = method == 0 ? 4 : 5, esc = method == 0 ? 15 : 31, po = (int)fb_read(br, 4);
    int i = order;
    for (int p = 0; p < (1 << po) && !br->err; p++) {
        int cnt = (n >> po) - (p == 0 ? order : 0), k = (int)fb_read(br, pb);
        if (k == esc) { int bits = (int)fb_read(br, 5); for (int j = 0; j < cnt; j++) out[i++] = fb_signed(br, bits); continue; }
        for (int j = 0; j < cnt && !br->err; j++) { u32 u = (fb_unary(br) << k) | (k ? fb_read(br, k) : 0); out[i++] = (u & 1) ? -(s32)((u + 1) >> 1) : (s32)(u >> 1); }
    }
}
static void flac_subframe(Fb *br, s32 *s, int n, int bps) {
    fb_read(br, 1); int typ = (int)fb_read(br, 6), wasted = 0;
    if (fb_read(br, 1)) wasted = (int)fb_unary(br) + 1;
    bps -= wasted;
    if (typ == 0) { s32 v = fb_signed(br, bps); for (int i = 0; i < n; i++) s[i] = v; }
    else if (typ == 1) for (int i = 0; i < n; i++) s[i] = fb_signed(br, bps);
    else if (typ >= 8 && typ <= 12) {
        int o = typ - 8;
        for (int i = 0; i < o; i++) s[i] = fb_signed(br, bps);
        flac_residual(br, s, n, o);
        for (int i = o; i < n; i++) {
            if (o == 1) s[i] += s[i - 1];
            else if (o == 2) s[i] += 2 * s[i - 1] - s[i - 2];
            else if (o == 3) s[i] += 3 * s[i - 1] - 3 * s[i - 2] + s[i - 3];
            else if (o == 4) s[i] += 4 * s[i - 1] - 6 * s[i - 2] + 4 * s[i - 3] - s[i - 4];
        }
    } else if (typ >= 32) {
        int o = typ - 31; s32 c[32];
        for (int i = 0; i < o; i++) s[i] = fb_signed(br, bps);
        int prec = (int)fb_read(br, 4) + 1, shift = fb_signed(br, 5);
        for (int i = 0; i < o; i++) c[i] = fb_signed(br, prec);
        flac_residual(br, s, n, o);
        for (int i = o; i < n; i++) { s64 acc = 0; for (int j = 0; j < o; j++) acc += (s64)c[j] * s[i - 1 - j]; s[i] += (s32)(acc >> shift); }
    } else br->err = 1;
    if (wasted) for (int i = 0; i < n; i++) s[i] <<= wasted;
}
static int flac_decode(const u8 *src, size_t n, u8 *out, u32 total) {
    static const int BS[16] = { 0, 192, 576, 1152, 2304, 4608, 0, 0, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768 };
    static const int SS[8] = { 16, 8, 12, 0, 16, 20, 24, 0 };
    static s32 ch[2][32768];
    Fb br = { src, n, 0, 0 }; u32 done = 0;
    while (done < total && !br.err) {
        if (fb_read(&br, 14) != 0x3ffe) return 0;
        fb_read(&br, 2); int bsc = (int)fb_read(&br, 4), sr = (int)fb_read(&br, 4), cha = (int)fb_read(&br, 4), ssc = (int)fb_read(&br, 3); fb_read(&br, 1);
        u32 x = fb_read(&br, 8); int extra = 0; while (x & 0x80) { extra++; x = (x << 1) & 0xff; }
        for (int i = 1; i < extra; i++) fb_read(&br, 8);
        int bn = BS[bsc];
        if (bsc == 6) bn = (int)fb_read(&br, 8) + 1; else if (bsc == 7) bn = (int)fb_read(&br, 16) + 1;
        if (sr == 12) fb_read(&br, 8); else if (sr == 13 || sr == 14) fb_read(&br, 16);
        fb_read(&br, 8);
        if (!bn || bn > 32768 || cha > 10) return 0;
        int bps = SS[ssc] ? SS[ssc] : 16, nch = cha < 8 ? cha + 1 : 2;
        if (nch > 2) return 0;
        for (int c = 0; c < nch; c++) flac_subframe(&br, ch[c], bn, bps + (((cha == 8 && c == 1) || (cha == 9 && c == 0) || (cha == 10 && c == 1)) ? 1 : 0));
        br.p = (br.p + 7) & ~(size_t)7; fb_read(&br, 16);
        for (int i = 0; i < bn && done < total; i++, done++) {
            s32 L = ch[0][i], R = nch > 1 ? ch[1][i] : L;
            if (cha == 8) R = L - ch[1][i];
            else if (cha == 9) L = ch[0][i] + ch[1][i];
            else if (cha == 10) { s32 m = (ch[0][i] << 1) | (ch[1][i] & 1), sd = ch[1][i]; L = (m + sd) >> 1; R = (m - sd) >> 1; }
            u8 *o = out + (size_t)done * 4; o[0] = (u8)(L >> 8); o[1] = (u8)L; o[2] = (u8)(R >> 8); o[3] = (u8)R;
        }
    }
    return !br.err && done == total;
}

/* ------------------------------------------------------------------ blocs */
unsigned chd_hunks;                   /* blocs du .chd décodés (journal de la fenêtre) */
static const u8 *hunk(Chd *c, u32 i) {
    for (int k = 0; k < 8; k++) if (c->cache[k].idx == (s64)i) return c->cache[k].data;
    chd_hunks++;
    u32 r = i; int t = c->typ[r], guard = 0;
    while (t == 5 && guard++ < 64) { r = (u32)c->off[r]; if (r >= c->nhunks) return 0; t = c->typ[r]; }
    int slot = c->cnext; c->cnext = (c->cnext + 1) & 7;
    u8 *out = c->cache[slot].data; c->cache[slot].idx = -1;
    u32 ln = t == 4 ? c->hunkbytes : c->len[r];
    if (ln > c->srccap) { c->srccap = ln; c->src = realloc(c->src, ln); }
    if (_fseeki64(c->f, (long long)c->off[r], SEEK_SET) || fread(c->src, 1, ln, c->f) != ln) return 0;
    if (t == 4) memcpy(out, c->src, c->hunkbytes);
    else {
        const char *codec = c->codecs[t]; u32 n = c->fph, hb = c->hunkbytes;
        static u8 base[FRAME * 64];
        if (n * SEC > sizeof base) return 0;
        memset(out, 0, hb);
        if (!strcmp(codec, "cdfl")) {
            if (!flac_decode(c->src, ln, base, n * SEC / 4)) return 0;
        } else {
            u32 eccb = (n + 7) >> 3, clb = hb < 65536 ? 2 : 3, hdrb = eccb + clb;
            u32 cbase = (u32)be(c->src + eccb, clb);
            if (hdrb + cbase > ln) return 0;
            if (!strcmp(codec, "cdlz")) { if (!lzma_raw(c->src + hdrb, cbase, base, n * SEC)) return 0; }
            else if (!strcmp(codec, "cdzl")) { if (inflate_raw(c->src + hdrb, cbase, base, n * SEC) != (int)(n * SEC)) return 0; }
            else return 0;
        }
        for (u32 k = 0; k < n; k++) memcpy(out + k * FRAME, base + k * SEC, SEC);
    }
    c->cache[slot].idx = i;
    return out;
}

int chd_read_frame(Chd *c, u32 frame, u8 *out) {
    u32 h = frame / c->fph;
    if (h >= c->nhunks) return 0;
    const u8 *d = hunk(c, h); if (!d) return 0;
    memcpy(out, d + (frame % c->fph) * FRAME, SEC);
    return 1;
}

void chd_close(Chd *c) {
    if (!c) return;
    fclose(c->f); free(c->typ); free(c->len); free(c->off); free(c->src);
    for (int k = 0; k < 8; k++) free(c->cache[k].data);
    free(c);
}

Chd *chd_open(const char *path, ChdTrack *tracks, int *ntracks) {
    FILE *f = fopen(path, "rb"); if (!f) return 0;
    u8 h[124];
    if (fread(h, 1, 124, f) != 124 || memcmp(h, "MComprHD", 8) || be(h + 12, 4) != 5) { fclose(f); return 0; }
    Chd *c = calloc(1, sizeof *c); c->f = f;
    for (int i = 0; i < 4; i++) { memcpy(c->codecs[i], h + 16 + 4 * i, 4); c->codecs[i][4] = 0; }
    c->logical = be(h + 32, 8); c->mapoff = be(h + 40, 8); c->metaoff = be(h + 48, 8); c->hunkbytes = (u32)be(h + 56, 4);
    if (!c->hunkbytes || c->hunkbytes % FRAME) goto fail;
    c->fph = c->hunkbytes / FRAME; c->nhunks = (u32)((c->logical + c->hunkbytes - 1) / c->hunkbytes);
    c->typ = calloc(c->nhunks, 1); c->len = calloc(c->nhunks, 4); c->off = calloc(c->nhunks, 8);
    for (int k = 0; k < 8; k++) { c->cache[k].idx = -1; c->cache[k].data = malloc(c->hunkbytes); }
    u8 mh[16];
    _fseeki64(f, (long long)c->mapoff, SEEK_SET); if (fread(mh, 1, 16, f) != 16) goto fail;
    u32 mb = (u32)be(mh, 4); u8 *m = malloc(16 + mb);
    _fseeki64(f, (long long)c->mapoff, SEEK_SET);
    if (fread(m, 1, 16 + mb, f) != 16 + mb || !decode_map(c, m, 16 + mb)) { free(m); goto fail; }
    free(m);
    /* pistes (métadonnées CHT2) */
    *ntracks = 0;
    u64 mo = c->metaoff;
    while (mo && *ntracks < 99) {
        u8 e[16]; _fseeki64(f, (long long)mo, SEEK_SET); if (fread(e, 1, 16, f) != 16) break;
        u32 ml = (u32)be(e + 5, 3); u64 next = be(e + 8, 8);
        if (!memcmp(e, "CHT2", 4) || !memcmp(e, "CHTR", 4)) {
            char txt[256] = { 0 }; size_t rl = ml < 255 ? ml : 255; if (fread(txt, 1, rl, f) != rl) break;
            ChdTrack *t = &tracks[*ntracks]; memset(t, 0, sizeof *t);
            char type[32] = "", pgtype[32] = "";
            int num = 0, frames = 0, pregap = 0;
            char *p;
            if ((p = strstr(txt, "TRACK:"))) num = atoi(p + 6);
            if ((p = strstr(txt, "TYPE:"))) sscanf(p + 5, "%31s", type);
            if ((p = strstr(txt, "FRAMES:"))) frames = atoi(p + 7);
            if ((p = strstr(txt, "PREGAP:"))) pregap = atoi(p + 7);
            if ((p = strstr(txt, "PGTYPE:"))) sscanf(p + 7, "%31s", pgtype);
            t->number = num; t->frames = (u32)frames; t->pregap = (u32)pregap; t->pregap_stored = pgtype[0] == 'V';
            t->audio = !strcmp(type, "AUDIO");
            (*ntracks)++;
        }
        mo = next;
    }
    return c;
fail:
    fclose(f); free(c); return 0;
}

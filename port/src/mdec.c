/* MDEC : décodeur des vidéos (blocs RLE -> IDCT -> YUV -> RGB 15 ou 24 bits).
 * Le processeur fait le décodage Huffman (libpress) ; le MDEC reçoit les mots RLE par DMA0 et rend les pixels par DMA1. */
#include "psx.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>

static const u8 zigzag[64] = {
    0, 1, 5, 6, 14, 15, 27, 28, 2, 4, 7, 13, 16, 26, 29, 42, 3, 8, 12, 17, 25, 30, 41, 43, 9, 11, 18, 24, 31, 40, 44, 53,
    10, 19, 23, 32, 39, 45, 52, 54, 20, 22, 33, 38, 46, 51, 55, 60, 21, 34, 37, 47, 50, 56, 59, 61, 35, 36, 48, 49, 57, 58, 62, 63 };
static u8 zagzig[64];

static u8 iq_y[64], iq_uv[64];
static s16 scale[64];
static u32 ctrl_;                      /* bits 30/29 : demandes DMA activées */

/* commande en cours */
static u32 cmd_word; static int cmd_active;
static u32 *in_buf; static u32 in_cap, in_len, in_need;
/* sortie */
static u32 *out_buf; static u32 out_cap, out_len, out_pos;
static int out_pending; static u32 out_madr, out_bcr;     /* DMA1 lancé avant que les pixels soient prêts */

void mdec_reset(void) {
    for (int i = 0; i < 64; i++) zagzig[zigzag[i]] = (u8)i;
    cmd_active = 0; in_len = in_need = 0; out_len = out_pos = 0; out_pending = 0; ctrl_ = 0;
}

static void out_push(u32 w) {
    if (out_len >= out_cap) { out_cap = out_cap ? out_cap * 2 : 65536; out_buf = realloc(out_buf, out_cap * 4); }
    out_buf[out_len++] = w;
}

static inline int s10(u32 v) { return ((s32)(v << 22)) >> 22; }

/* décode un bloc 8x8 ; renvoie 0 si les données manquent */
static int rl_block(s16 *blk, const u16 *src, u32 n16, u32 *pos, const u8 *qt) {
    s32 tmp[64];
    for (int i = 0; i < 64; i++) tmp[i] = 0;
    u32 p = *pos;
    u16 n;
    do { if (p >= n16) return 0; n = src[p++]; } while (n == 0xfe00);
    int k = 0, q = (n >> 10) & 63;
    s32 val = s10(n) * qt[0];
    for (;;) {
        if (q == 0) val = s10(n) * 2;
        if (val < -0x400) val = -0x400; if (val > 0x3ff) val = 0x3ff;
        if (q > 0) tmp[zagzig[k]] = val; else tmp[k] = val;
        if (p >= n16) return 0;
        n = src[p++];
        k += ((n >> 10) & 63) + 1;
        if (k > 63) break;
        val = (s10(n) * qt[k] * q + 4) / 8;
    }
    *pos = p;
    /* IDCT : deux passes avec la table d'échelle du jeu */
    s32 a[64], b[64];
    memcpy(a, tmp, sizeof a);
    for (int pass = 0; pass < 2; pass++) {
        s32 *s = pass ? b : a, *d = pass ? a : b;
        for (int x = 0; x < 8; x++)
            for (int y = 0; y < 8; y++) {
                s64 sum = 0;
                for (int z = 0; z < 8; z++) sum += (s64)s[y + z * 8] * (scale[x + z * 8] / 8);
                d[x + y * 8] = (s32)((sum + 0xfff) >> 13);
            }
    }
    for (int i = 0; i < 64; i++) { s32 v = a[i]; blk[i] = (s16)(v < -128 ? -128 : v > 127 ? 127 : v); }
    return 1;
}

static void decode(void) {
    int depth = (cmd_word >> 27) & 3, sgn = (cmd_word >> 26) & 1, b15 = (cmd_word >> 25) & 1;
    const u16 *src = (const u16 *)in_buf; u32 n16 = in_len * 2, pos = 0;
    s16 cr[64], cb[64], yb[4][64];
    for (;;) {
        if (depth >= 2) {
            if (!rl_block(cr, src, n16, &pos, iq_uv) || !rl_block(cb, src, n16, &pos, iq_uv)) break;
            int ok = 1; for (int i = 0; i < 4 && ok; i++) ok = rl_block(yb[i], src, n16, &pos, iq_y);
            if (!ok) break;
            u8 px[16 * 16 * 3];
            for (int i = 0; i < 4; i++) {
                int xx = (i & 1) * 8, yy = (i >> 1) * 8;
                for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++) {
                    int R = cr[((x + xx) >> 1) + ((y + yy) >> 1) * 8], B = cb[((x + xx) >> 1) + ((y + yy) >> 1) * 8];
                    int G = (-22524 * B - 46811 * R) >> 16;            /* -0,3437 B - 0,7143 R */
                    R = (91881 * R) >> 16; B = (116130 * B) >> 16;   /* 1,402 R ; 1,772 B */
                    int Y = yb[i][x + y * 8];
                    int r = Y + R, g = Y + G, bl = Y + B;
                    r = r < -128 ? -128 : r > 127 ? 127 : r; g = g < -128 ? -128 : g > 127 ? 127 : g; bl = bl < -128 ? -128 : bl > 127 ? 127 : bl;
                    if (!sgn) { r ^= 0x80; g ^= 0x80; bl ^= 0x80; }
                    u8 *o = px + ((x + xx) + (y + yy) * 16) * 3; o[0] = (u8)r; o[1] = (u8)g; o[2] = (u8)bl;
                }
            }
            if (depth == 2) { for (int i = 0; i < 16 * 16 * 3; i += 4) out_push(px[i] | px[i + 1] << 8 | px[i + 2] << 16 | (u32)px[i + 3] << 24); }
            else {
                u16 h[256];
                for (int i = 0; i < 256; i++) { u8 *o = px + i * 3; h[i] = (u16)((o[0] >> 3) | ((o[1] >> 3) << 5) | ((o[2] >> 3) << 10) | (b15 ? 0x8000 : 0)); }
                for (int i = 0; i < 256; i += 2) out_push(h[i] | (u32)h[i + 1] << 16);
            }
        } else {
            s16 y[64]; if (!rl_block(y, src, n16, &pos, iq_y)) break;
            u8 v[64]; for (int i = 0; i < 64; i++) v[i] = (u8)(sgn ? y[i] : y[i] ^ 0x80);
            if (depth == 1) for (int i = 0; i < 64; i += 4) out_push(v[i] | v[i + 1] << 8 | v[i + 2] << 16 | (u32)v[i + 3] << 24);
            else for (int i = 0; i < 64; i += 8) { u32 w = 0; for (int j = 0; j < 8; j++) w |= (u32)(v[i + j] >> 4) << (j * 4); out_push(w); }
        }
    }
}

static void mdec_try_out(void);

static void command_done(void) {
    u32 op = cmd_word >> 29;
    if (op == 1) decode();
    else if (op == 2) {
        const u8 *b = (const u8 *)in_buf;
        memcpy(iq_y, b, 64); if (cmd_word & 1) memcpy(iq_uv, b + 64, 64);
    } else if (op == 3) memcpy(scale, in_buf, 128);
    cmd_active = 0; in_len = 0;
    mdec_try_out();
}

static void in_word(u32 w) {
    if (!cmd_active) {
        cmd_word = w; in_len = 0;
        { static int nlog; if (P->trace && nlog++ < 12) fprintf(stderr, "[mdec] cmd %08x\n", w); }
        u32 op = w >> 29;
        if (op == 1) in_need = w & 0xffff;
        else if (op == 2) in_need = (w & 1) ? 32 : 16;
        else if (op == 3) in_need = 32;
        else { in_need = 0; return; }
        if (op == 1) { out_len = out_pos = 0; }
        cmd_active = 1;
        if (!in_need) command_done();
        return;
    }
    if (in_len >= in_cap) { in_cap = in_cap ? in_cap * 2 : 65536; in_buf = realloc(in_buf, in_cap * 4); }
    in_buf[in_len++] = w;
    if (in_len >= in_need) command_done();
}

void mdec_write(int reg, u32 v) {
    if (reg == 0) { in_word(v); return; }
    if (v & 0x80000000u) { cmd_active = 0; in_len = 0; out_len = out_pos = 0; }
    ctrl_ = v & 0x60000000u;
}

u32 mdec_read(int reg) {
    if (reg == 0) return out_pos < out_len ? out_buf[out_pos++] : 0;
    u32 s = 0;
    if (out_pos >= out_len) s |= 1u << 31;
    if (cmd_active) s |= 1u << 29;
    if ((ctrl_ & 0x40000000u) && cmd_active) s |= 1u << 28;
    if ((ctrl_ & 0x20000000u) && out_pos < out_len) s |= 1u << 27;
    s |= ((cmd_word >> 25) & 15) << 23;
    s |= cmd_active ? ((in_need - in_len - 1) & 0xffff) : 0xffff;
    return s;
}

void mdec_dma_in(u32 madr, u32 bcr) {
    u32 n = (bcr >> 16) * (bcr & 0xffff); if (!n) n = bcr & 0xffff;
    for (u32 k = 0; k < n; k++) in_word(*(u32 *)(P->ram + ((madr + k * 4) & 0x1ffffc)));
}

void dma_finish(int ch);
static int transfer(void) {
    u32 n = (out_bcr >> 16) * (out_bcr & 0xffff); if (!n) n = out_bcr & 0xffff;
    if (out_len - out_pos < n) return 0;
    for (u32 k = 0; k < n; k++) dma_w32(out_madr + k * 4, out_buf[out_pos++]);
    out_pending = 0;
    return 1;
}
static void mdec_try_out(void) { if (out_pending && transfer()) dma_finish(1); }

/* 1 = transfert fait ; 0 = en attente des pixels (fini plus tard par dma_finish) */
int mdec_dma_out(u32 madr, u32 bcr) {
    out_pending = 1; out_madr = madr; out_bcr = bcr;
    return transfer();
}

/* sauvegarde rapide : tables, commande en cours, mots reçus et pixels pas encore rendus */
void mdec_state(StIo io, int load) {
    io(iq_y, sizeof iq_y); io(iq_uv, sizeof iq_uv); io(scale, sizeof scale); io(&ctrl_, sizeof ctrl_);
    io(&cmd_word, sizeof cmd_word); io(&cmd_active, sizeof cmd_active);
    io(&in_len, sizeof in_len); io(&in_need, sizeof in_need);
    io(&out_len, sizeof out_len); io(&out_pos, sizeof out_pos);
    io(&out_pending, sizeof out_pending); io(&out_madr, sizeof out_madr); io(&out_bcr, sizeof out_bcr);
    if (load) {
        if (in_len > (1u << 24) || out_len > (1u << 24) || out_pos > out_len) { in_len = out_len = out_pos = 0; cmd_active = out_pending = 0; }
        if (in_len > in_cap) { in_cap = in_len; in_buf = realloc(in_buf, (size_t)in_cap * 4); }
        if (out_len > out_cap) { out_cap = out_len; out_buf = realloc(out_buf, (size_t)out_cap * 4); }
    }
    if (in_len) io(in_buf, (size_t)in_len * 4);
    if (out_len) io(out_buf, (size_t)out_len * 4);
}

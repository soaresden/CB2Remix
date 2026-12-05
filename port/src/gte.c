/* GTE (coprocesseur 2) : calculs 3D, éclairage et projection, comme le matériel (division UNR comprise). */
#include "psx.h"
#include "vitesse.h"
#include <string.h>

#define D (P->gte.d)
#define C (P->gte.c)

static u8 unr[0x101];
static int unr_ready;
static u32 flag;
static int sf, lm;

static inline s16 lo16(u32 v) { return (s16)(v & 0xffff); }
static inline s16 hi16(u32 v) { return (s16)(v >> 16); }

/* registres décomposés */
#define VX(i) lo16(D[(i) * 2])
#define VY(i) hi16(D[(i) * 2])
#define VZ(i) ((s16)D[(i) * 2 + 1])
#define IR0 ((s16)D[8])
#define IR1 ((s16)D[9])
#define IR2 ((s16)D[10])
#define IR3 ((s16)D[11])

static s64 mac_check(int i, s64 v) {      /* débordement 44 bits de MAC1..3 */
    if (v >= (1LL << 43)) flag |= 1u << (31 - i);
    else if (v < -(1LL << 43)) flag |= 1u << (28 - i);
    return (v << 20) >> 20;
}
static s64 raw[4];                         /* MAC1..3 avant le décalage sf (pour l'interpolation) */
static void set_mac(int i, s64 v) { raw[i] = mac_check(i, v); D[24 + i] = (u32)(s32)(v >> (sf * 12)); }
static s32 sat_ir(int i, s32 v, int l) {
    s32 lo = l ? 0 : -0x8000;
    if (v < lo) { flag |= 1u << (25 - i); return lo; }
    if (v > 0x7fff) { flag |= 1u << (25 - i); return 0x7fff; }
    return v;
}
static void mac_to_ir(int l) {
    for (int i = 1; i <= 3; i++) D[8 + i] = (u32)sat_ir(i, (s32)D[24 + i], l);
}
static void set_mac0(s64 v) {
    if (v > 0x7fffffffLL) flag |= 1u << 16; else if (v < -0x80000000LL) flag |= 1u << 15;
    D[24] = (u32)(s32)v;
}
static u8 sat_col(int i, s32 v) {
    if (v < 0) { flag |= 1u << (22 - i); return 0; }
    if (v > 255) { flag |= 1u << (22 - i); return 255; }
    return (u8)v;
}
static void push_color(void) {
    u32 code = D[6] >> 24;
    D[20] = D[21]; D[21] = D[22];
    D[22] = sat_col(1, (s32)D[25] >> 4) | (sat_col(2, (s32)D[26] >> 4) << 8) | (sat_col(3, (s32)D[27] >> 4) << 16) | (code << 24);
}
static void push_sz(s64 v) {
    if (v < 0) { flag |= 1u << 18; v = 0; } else if (v > 0xffff) { flag |= 1u << 18; v = 0xffff; }
    D[16] = D[17]; D[17] = D[18]; D[18] = D[19]; D[19] = (u32)v;
}
static void push_sxy(s64 x, s64 y) {
    if (x < -0x400) { flag |= 1u << 14; x = -0x400; } else if (x > 0x3ff) { flag |= 1u << 14; x = 0x3ff; }
    if (y < -0x400) { flag |= 1u << 13; y = -0x400; } else if (y > 0x3ff) { flag |= 1u << 13; y = 0x3ff; }
    D[12] = D[13]; D[13] = D[14]; D[14] = ((u32)x & 0xffff) | ((u32)y << 16);
}
static void set_ir0(s64 v) {
    if (v < 0) { flag |= 1u << 12; v = 0; } else if (v > 0x1000) { flag |= 1u << 12; v = 0x1000; }
    D[8] = (u32)v;
}

static void init_unr(void) {
    for (int i = 0; i < 0x101; i++) { int v = (0x40000 / (i + 0x100) + 1) / 2 - 0x101; unr[i] = (u8)(v < 0 ? 0 : v); }
    unr_ready = 1;
}
static u32 divide(u32 h, u32 sz) {
    if (h < sz * 2) {
        int z = 0; while (z < 16 && !(sz & (0x8000 >> z))) z++;
        u64 n = (u64)h << z; u32 d = sz << z;
        u32 u = unr[((d & 0x7fff) + 0x40) >> 7] + 0x101;
        d = (u32)((0x2000080 - (s64)d * u) >> 8);
        d = (u32)((0x0000080 + (s64)d * u) >> 8);
        u64 q = (n * d + 0x8000) >> 16;
        return q > 0x1ffff ? 0x1ffff : (u32)q;
    }
    flag |= 1u << 17;
    return 0x1ffff;
}

/* matrices (lignes de 3 s16) */
static void matrix(int base, s16 m[3][3]) {
    u32 w[5] = { C[base], C[base + 1], C[base + 2], C[base + 3], C[base + 4] };
    s16 v[9] = { lo16(w[0]), hi16(w[0]), lo16(w[1]), hi16(w[1]), lo16(w[2]), hi16(w[2]), lo16(w[3]), hi16(w[3]), lo16(w[4]) };
    for (int i = 0; i < 9; i++) m[i / 3][i % 3] = v[i];
}

/* ------------------------------------------------------------------ sommets précis (sous-pixel, comme le PGXP)
 * À chaque projection, on garde la position d'écran exacte (avant l'arrondi à l'entier) dans une table indexée par le
 * mot SXY produit. Quand ce mot arrive au GPU comme sommet de polygone, le GPU reprend la position exacte : les
 * polygones ne « tremblent » plus d'un pixel à l'autre. Une entrée ne sert que pendant 4 VBlank.
 * Chaque sommet reçoit aussi une identité stable d'une image du jeu à l'autre (adresse d'où il a été chargé par lwc2,
 * ses coordonnées dans le modèle, et son rang parmi les sommets identiques de l'image) : elle sert à l'interpolation
 * des images (60 images/s). */
typedef struct { u32 key, frame, id, seq; float x, y, z, vx, vy; s16 m[3]; } PrecV;   /* z : profondeur (SZ exact), pour la perspective ; seq : ordre ;
                                                                               * vx, vy : position dans l'espace de la caméra ; m : coordonnées dans le modèle (fx.c) */
static u32 prec_seq;
#define PC_BITS 15                 /* 32768 cases de PC_WAYS places */
#define PC_WAYS 8
static PrecV pc[(1 << PC_BITS) * PC_WAYS];
static PrecV *pc_set(u32 k) { return &pc[((k * 2654435761u) >> (32 - PC_BITS)) * PC_WAYS]; }
u32 gte_prec_lookups, gte_prec_hits;
/* d'où vient chaque sommet V0..V2 (adresse du lwc2 de VXY ; 0 : écrit par mtc2) */
static u32 vsrc[3];
u32 gte_rtp_known, gte_rtp_total;
void gte_vsrc(int reg, u32 addr) { if (reg < 6 && !(reg & 1)) vsrc[reg >> 1] = addr; }

int gte_precise(u32 word, float *x, float *y, float *z, u32 *id) {
    gte_prec_lookups++;
    const PrecV *b = pc_set(word), *e = 0;
    for (int i = 0; i < PC_WAYS; i++) if (b[i].key == word && (!e || b[i].seq > e->seq)) e = &b[i];
    if (!e || P->frames - e->frame > 4) return 0;
    *x = e->x; *y = e->y; *z = e->z; *id = e->id; gte_prec_hits++;
    return 1;
}
/* Plusieurs sommets peuvent tomber sur le même pixel (montagne du fond derrière le rider) : le GPU ne voit que le mot
 * SXY, il choisit parmi ces candidats celui qui s'accorde avec les autres sommets du polygone. */
int gte_precise_all(u32 word, GteCand *out) {
    gte_prec_lookups++;
    const PrecV *b = pc_set(word); int n = 0;
    for (int i = 0; i < PC_WAYS; i++) if (b[i].key == word && P->frames - b[i].frame <= 4) {
        int j = n++;
        while (j > 0 && b[i].seq > out[j - 1].id) { out[j] = out[j - 1]; j--; }   /* tri : le plus récent d'abord (id = rang provisoire) */
        out[j].id = b[i].seq; out[j].x = b[i].x; out[j].y = b[i].y; out[j].z = b[i].z;
        out[j].vx = b[i].vx; out[j].vy = b[i].vy; out[j].m[0] = b[i].m[0]; out[j].m[1] = b[i].m[1]; out[j].m[2] = b[i].m[2];
    }
    for (int k = 0; k < n; k++) for (int i = 0; i < PC_WAYS; i++) if (b[i].key == word && b[i].seq == out[k].id) { out[k].id = b[i].id; break; }
    if (n) gte_prec_hits++;
    return n;
}

/* rang d'un sommet parmi ceux de même origine depuis le dernier changement d'image affichée */
typedef struct { u32 k, epoch, n; } Occ;
static Occ occ[1 << 15];
static u32 vertex_id(int i) {
    u32 a = vsrc[i];
    if (!a) return 0;
    u32 k = a * 0x9E3779B1u ^ ((u32)(u16)VX(i) | (u32)(u16)VY(i) << 16) * 0x85EBCA77u ^ (u32)(u16)VZ(i) * 0xC2B2AE3Du;
    k ^= k >> 15; if (!k) k = 1;
    u32 h = (k * 2654435761u) >> 17, n = 0;
    for (int j = 0; j < 64; j++, h = (h + 1) & 0x7fff) {
        Occ *o = &occ[h];
        if (o->epoch != gpu_flips || o->k == 0) { o->k = k; o->epoch = gpu_flips; o->n = 1; n = 0; break; }
        if (o->k == k) { n = o->n++; break; }
    }
    u32 id = k ^ (n + 1) * 0x27D4EB2Fu;
    id ^= id >> 13; id *= 0x165667B1u; id ^= id >> 16;
    return id ? id : 1;
}

float gte_hproj = 0;                /* distance de projection H de la dernière projection (fx.c) */
static void prec_store(const s64 full[3], int ir_lo, u32 id, int vi) {
    u32 key = D[14];
    s32 xi = lo16(key), yi = hi16(key);
    double k = sf ? 4096.0 : 1.0;
    double ir[2];
    for (int c = 0; c < 2; c++) { double v = full[c] / k; ir[c] = v < ir_lo ? ir_lo : v > 0x7fff ? 0x7fff : v; }
    double z = full[2] / 4096.0; if (z < 0) z = 0; if (z > 0xffff) z = 0xffff;
    double h = (u16)C[26], q = h < z * 2 ? h / z : 0x1ffff / 65536.0;
    double x = (s32)C[24] / 65536.0 + q * ir[0], y = (s32)C[25] / 65536.0 + q * ir[1];
    if (x < -0x400) x = -0x400; if (x > 0x3ff) x = 0x3ff; if (y < -0x400) y = -0x400; if (y > 0x3ff) y = 0x3ff;
    /* garde-fou : la valeur exacte doit tomber près de l'entier calculé par le matériel */
    if (x < xi - 1 || x > xi + 2 || y < yi - 1 || y > yi + 2) return;
    /* même mot et même sommet : on le met à jour ; sinon la place la plus ancienne (plusieurs sommets d'un même pixel
     * restent candidats) */
    float zs = h < z * 2 ? (float)z : 0;
    PrecV *b = pc_set(key), *e = &b[0], *same = 0;
    for (int i = 0; i < PC_WAYS; i++) {
        if (b[i].key == key && b[i].id == id) { e = &b[i]; same = 0; break; }
        if (!same && b[i].key == key && P->frames - b[i].frame <= 4 && b[i].z * 20 > zs * 19 && b[i].z * 19 < zs * 20) same = &b[i];
        if (b[i].seq < e->seq) e = &b[i];
    }
    /* un sommet de même pixel et de même profondeur (à 5 %) prend sa place : le pixel du centre de l'écran reçoit
     * beaucoup de sommets (rider, objets), les autres profondeurs (montagne du fond) restent candidates */
    if (same) e = same;
    e->seq = ++prec_seq;
    /* division saturée (sommet tout près ou derrière la caméra) : la position d'écran ne suit plus la profondeur, une
     * texture corrigée en perspective se tordrait (fond de montagne du Big Air) : pas de profondeur, placage d'origine */
    e->key = key; e->frame = P->frames; e->id = id; e->x = (float)x; e->y = (float)y; e->z = zs;
    e->vx = (float)(full[0] / 4096.0); e->vy = (float)(full[1] / 4096.0); e->m[0] = VX(vi); e->m[1] = VY(vi); e->m[2] = VZ(vi);
    gte_hproj = (float)h;
}

static void rtp(int i, int last) {
    s16 m[3][3]; matrix(0, m);
    s64 tr[3] = { (s32)C[5], (s32)C[6], (s32)C[7] };
    s64 v[3] = { VX(i), VY(i), VZ(i) };
    s64 mac3 = 0, full[3];
    for (int r = 0; r < 3; r++) {
        s64 a = mac_check(r + 1, tr[r] * 0x1000 + m[r][0] * v[0]);
        a = mac_check(r + 1, a + m[r][1] * v[1]);
        a = mac_check(r + 1, a + m[r][2] * v[2]);
        D[25 + r] = (u32)(s32)(a >> (sf * 12));
        full[r] = a;
        if (r == 2) mac3 = a;
    }
    D[9] = (u32)sat_ir(1, (s32)D[25], lm);
    D[10] = (u32)sat_ir(2, (s32)D[26], lm);
    { /* IR3 : le drapeau se règle sur MAC3 >> 12 (bizarrerie du matériel), la valeur sur MAC3 */
        s32 v3 = (s32)D[27], lo = lm ? 0 : -0x8000;
        s32 f = (s32)(mac3 >> 12);
        if (f < -0x8000 || f > 0x7fff) flag |= 1u << 22;
        D[11] = (u32)(v3 < lo ? lo : v3 > 0x7fff ? 0x7fff : v3);
    }
    push_sz(mac3 >> 12);
    u32 q = divide((u16)C[26], (u16)D[19]);
    s64 x = (s64)q * IR1 + (s32)C[24]; set_mac0(x);
    s64 y = (s64)q * IR2 + (s32)C[25]; set_mac0(y);
    push_sxy(x >> 16, y >> 16);
    gte_rtp_total++; if (vsrc[i]) gte_rtp_known++;
    prec_store(full, lm ? 0 : -0x8000, vertex_id(i), i);
    if (vit_gte_on) {                                /* sensation de vitesse : mouvement de la caméra (vitesse.c) */
        if (vit_gte_dirty) { s32 t3[3] = { (s32)C[5], (s32)C[6], (s32)C[7] }; vit_gte_group(m, t3, (s32)C[24], (s32)C[25], (u16)C[26]); }
        vit_gte_vertex(full[0] / 4096.0, full[1] / 4096.0, full[2] / 4096.0, lo16(D[14]), hi16(D[14]));
    }
    if (last) { s64 z = (s64)q * (s16)C[27] + (s32)C[28]; set_mac0(z); set_ir0(z >> 12); }
}

static void mvm(s16 m[3][3], const s64 *cv, const s64 *v) {     /* MAC = cv*1000h + m*v */
    for (int r = 0; r < 3; r++) {
        s64 a = mac_check(r + 1, cv[r] * 0x1000 + m[r][0] * v[0]);
        a = mac_check(r + 1, a + m[r][1] * v[1]);
        a = mac_check(r + 1, a + m[r][2] * v[2]);
        raw[r + 1] = a; D[25 + r] = (u32)(s32)(a >> (sf * 12));
    }
}

static void nc_core(int i) {     /* LLM*V puis BK + LCM*IR */
    s16 m[3][3]; s64 zero[3] = { 0, 0, 0 }, v[3] = { VX(i), VY(i), VZ(i) };
    matrix(8, m); mvm(m, zero, v); mac_to_ir(lm);
    s64 bk[3] = { (s32)C[13], (s32)C[14], (s32)C[15] }, ir[3] = { IR1, IR2, IR3 };
    matrix(16, m); mvm(m, bk, ir); mac_to_ir(lm);
}
static void color_mul(void) {    /* MAC = [R*IR1, G*IR2, B*IR3] << 4 */
    u32 rgb = D[6];
    s64 c[3] = { rgb & 0xff, (rgb >> 8) & 0xff, (rgb >> 16) & 0xff }, ir[3] = { IR1, IR2, IR3 };
    for (int k = 0; k < 3; k++) set_mac(k + 1, (c[k] * ir[k]) << 4);
}
static void depth_cue(void) {    /* MAC = MAC + (FC - MAC) * IR0, à partir des MAC courants (déjà décalés) */
    s64 fc[3] = { (s32)C[21], (s32)C[22], (s32)C[23] };
    s64 mac[3];
    for (int k = 0; k < 3; k++) mac[k] = raw[k + 1];
    for (int k = 0; k < 3; k++) {
        s64 t = mac_check(k + 1, (fc[k] << 12) - mac[k]);
        D[9 + k] = (u32)sat_ir(k + 1, (s32)(t >> (sf * 12)), 0);
    }
    s64 ir[3] = { IR1, IR2, IR3 };
    for (int k = 0; k < 3; k++) set_mac(k + 1, ir[k] * IR0 + mac[k]);
}
static void finish_color(void) { push_color(); mac_to_ir(lm); }

void gte_command(u32 op) {
    if (!unr_ready) init_unr();
    flag = 0; sf = (op >> 19) & 1; lm = (op >> 10) & 1;
    switch (op & 0x3f) {
    case 0x01: rtp(0, 1); break;                                   /* RTPS */
    case 0x30: rtp(0, 0); rtp(1, 0); rtp(2, 1); break;              /* RTPT */
    case 0x06: {                                                   /* NCLIP */
        s64 x0 = lo16(D[12]), y0 = hi16(D[12]), x1 = lo16(D[13]), y1 = hi16(D[13]), x2 = lo16(D[14]), y2 = hi16(D[14]);
        set_mac0(x0 * y1 + x1 * y2 + x2 * y0 - x0 * y2 - x1 * y0 - x2 * y1); break;
    }
    case 0x0c: {                                                   /* OP */
        s64 d1 = lo16(C[0]), d2 = lo16(C[2]), d3 = lo16(C[4]);
        set_mac(1, IR3 * d2 - IR2 * d3); set_mac(2, IR1 * d3 - IR3 * d1); set_mac(3, IR2 * d1 - IR1 * d2);
        mac_to_ir(lm); break;
    }
    case 0x10: {                                                   /* DPCS */
        u32 rgb = D[6];
        for (int k = 0; k < 3; k++) set_mac(k + 1, ((s64)((rgb >> (k * 8)) & 0xff)) << 16);
        depth_cue(); finish_color(); break;
    }
    case 0x2a:                                                     /* DPCT */
        for (int n = 0; n < 3; n++) {
            u32 rgb = D[20];
            for (int k = 0; k < 3; k++) set_mac(k + 1, ((s64)((rgb >> (k * 8)) & 0xff)) << 16);
            depth_cue(); finish_color();
        }
        break;
    case 0x11:                                                     /* INTPL */
        for (int k = 0; k < 3; k++) set_mac(k + 1, ((s64)(s16)D[9 + k]) << 12);
        depth_cue(); finish_color(); break;
    case 0x29: color_mul(); depth_cue(); finish_color(); break;   /* DCPL */
    case 0x12: {                                                   /* MVMVA */
        int mx = (op >> 17) & 3, vv = (op >> 15) & 3, cv = (op >> 13) & 3;
        s16 m[3][3];
        if (mx == 3) { s16 r = (s16)(((D[6] & 0xff) << 4)); s16 g[3][3] = { { (s16)-r, r, IR0 }, { lo16(C[1]), lo16(C[1]), lo16(C[1]) }, { lo16(C[2]), lo16(C[2]), lo16(C[2]) } }; for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) m[a][b] = g[a][b]; }
        else matrix(mx * 8, m);
        s64 v[3];
        if (vv == 3) { v[0] = IR1; v[1] = IR2; v[2] = IR3; } else { v[0] = VX(vv); v[1] = VY(vv); v[2] = VZ(vv); }
        s64 t[3] = { 0, 0, 0 };
        if (cv == 0) { t[0] = (s32)C[5]; t[1] = (s32)C[6]; t[2] = (s32)C[7]; }
        else if (cv == 1) { t[0] = (s32)C[13]; t[1] = (s32)C[14]; t[2] = (s32)C[15]; }
        else if (cv == 2) { t[0] = (s32)C[21]; t[1] = (s32)C[22]; t[2] = (s32)C[23]; }
        mvm(m, t, v); mac_to_ir(lm); break;
    }
    case 0x13: nc_core(0); color_mul(); depth_cue(); finish_color(); break;     /* NCDS */
    case 0x16: for (int n = 0; n < 3; n++) { nc_core(n); color_mul(); depth_cue(); finish_color(); } break;   /* NCDT */
    case 0x1b: nc_core(0); color_mul(); finish_color(); break;                  /* NCCS */
    case 0x3f: for (int n = 0; n < 3; n++) { nc_core(n); color_mul(); finish_color(); } break;   /* NCCT */
    case 0x1e: nc_core(0); finish_color(); break;                               /* NCS */
    case 0x20: for (int n = 0; n < 3; n++) { nc_core(n); finish_color(); } break;   /* NCT */
    case 0x14: case 0x1c: {                                        /* CDP, CC */
        s16 m[3][3]; s64 bk[3] = { (s32)C[13], (s32)C[14], (s32)C[15] }, ir[3] = { IR1, IR2, IR3 };
        matrix(16, m); mvm(m, bk, ir); mac_to_ir(lm);
        color_mul(); if ((op & 0x3f) == 0x14) depth_cue(); finish_color(); break;
    }
    case 0x28: set_mac(1, (s64)IR1 * IR1); set_mac(2, (s64)IR2 * IR2); set_mac(3, (s64)IR3 * IR3); mac_to_ir(lm); break;   /* SQR */
    case 0x2d: { s64 v = (s64)(s16)C[29] * ((u16)D[17] + (u16)D[18] + (u16)D[19]); set_mac0(v); break; }   /* AVSZ3 */
    case 0x2e: { s64 v = (s64)(s16)C[30] * ((u16)D[16] + (u16)D[17] + (u16)D[18] + (u16)D[19]); set_mac0(v); break; }
    case 0x3d: for (int k = 0; k < 3; k++) set_mac(k + 1, (s64)(s16)D[9 + k] * IR0); finish_color(); break;   /* GPF */
    case 0x3e: for (int k = 0; k < 3; k++) set_mac(k + 1, ((s64)(s32)D[25 + k] << (sf * 12)) + (s64)(s16)D[9 + k] * IR0); finish_color(); break;   /* GPL */
    default: break;
    }
    /* AVSZ3/4 : OTZ */
    if ((op & 0x3f) == 0x2d || (op & 0x3f) == 0x2e) {
        s64 v = (s64)(s32)D[24] >> 12;
        if (v < 0) { flag |= 1u << 18; v = 0; } else if (v > 0xffff) { flag |= 1u << 18; v = 0xffff; }
        D[7] = (u32)v;
    }
    if (flag & 0x7f87e000) flag |= 0x80000000u;
    C[31] = flag;
}

/* ------------------------------------------------------------------ accès aux registres */
static u32 sat5(s16 v) { s32 x = v >> 7; return x < 0 ? 0 : x > 0x1f ? 0x1f : (u32)x; }

u32 gte_read_data(int r) {
    switch (r) {
    case 1: case 3: case 5: case 8: case 9: case 10: case 11: return (u32)(s32)(s16)D[r];
    case 7: case 16: case 17: case 18: case 19: return D[r] & 0xffff;
    case 15: return D[14];
    case 28: case 29: return sat5(IR1) | (sat5(IR2) << 5) | (sat5(IR3) << 10);
    default: return D[r];
    }
}
void gte_write_data(int r, u32 v) {
    if (r < 6 && !(r & 1)) vsrc[r >> 1] = 0;          /* lwc2 la renote juste après */
    switch (r) {
    case 15: D[12] = D[13]; D[13] = D[14]; D[14] = v; break;
    case 28: D[28] = v & 0x7fff; D[9] = (v & 0x1f) << 7; D[10] = ((v >> 5) & 0x1f) << 7; D[11] = ((v >> 10) & 0x1f) << 7; break;
    case 29: break;
    case 30: { D[30] = v; u32 x = (v & 0x80000000) ? ~v : v; int n = 0; while (n < 32 && !(x & (0x80000000u >> n))) n++; D[31] = n; break; }
    case 31: break;
    default: D[r] = v; break;
    }
}
u32 gte_read_ctrl(int r) {
    switch (r) {
    case 4: case 12: case 20: case 26: case 27: case 29: case 30: return (u32)(s32)(s16)C[r];
    default: return C[r];
    }
}
void gte_write_ctrl(int r, u32 v) {
    switch (r) {
    case 4: case 12: case 20: case 26: case 27: case 29: case 30: C[r] = (u32)(s32)(s16)v; break;
    case 31: C[31] = v & 0x7ffff000; if (C[31] & 0x7f87e000) C[31] |= 0x80000000u; break;
    default: C[r] = v; break;
    }
    if (r < 8) vit_gte_dirty = 1;                    /* matrice de rotation ou translation : nouveau groupe (vitesse.c) */
}

/* sauvegarde rapide : registres internes (le reste est dans P->gte) ; au chargement, la table des positions précises
 * (affichage seulement) est vidée : elle se remplit dès les projections suivantes */
void gte_state(StIo io, int load) {
    io(&flag, sizeof flag); io(&sf, sizeof sf); io(&lm, sizeof lm); io(raw, sizeof raw); io(vsrc, sizeof vsrc);
    io(&prec_seq, sizeof prec_seq);
    if (load) { memset(pc, 0, sizeof pc); memset(occ, 0, sizeof occ); }
}

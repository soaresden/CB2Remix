/* Grosses fonctions de l'exe (programme main) : printf et sprintf (libc de Sony), découpage des polygones proches,
 * tri des objets et décodage des primitives TMD (libgs), réglage des voix (libspu), réception du flux continu (libcd). */
#include "../game.h"

/* ---------------------------------------------------------------- fonctions appelées */
#define STRLEN          0x80044CF0u   /* strlen (BIOS A0:1B) */
#define MEMCHR          0x800455BCu   /* memchr(p, c, n) */
#define MEMMOVE         0x800455CCu   /* memmove(dst, src, n) */

/* ---------------------------------------------------------------- variables de la libc */
#define PRINTF_INIT     0x800505A8u   /* 3 mots : drapeaux, largeur, précision de départ d'une conversion */
#define HEX_UPPER       0x80012058u   /* chiffres hexadécimaux majuscules */
#define HEX_LOWER       0x8001206Cu   /* chiffres hexadécimaux minuscules */

/* appel d'une fonction du BIOS par sa table (0xA0, 0xB0 ou 0xC0) : t1 = numéro ; arguments dans A0..A3 */
static u32 bios(u32 table, u32 n) { T2 = table; T1 = n; return game_call(table, 0, 0, 0, 0, 0); }

/* ================================================================ printf / sprintf */

/* 0x80044D50 : printf, fonction A0:3F du BIOS */
static void printf_(void) { V0 = bios(0xA0, 0x3F); }

/* drapeaux d'une conversion de sprintf */
enum { F_LEFT = 1, F_PLUS = 2, F_ALT = 4, F_ZERO = 8, F_PREC = 0x10, F_SHORT = 0x20, F_LONG = 0x40, F_LDBL = 0x80 };

/* 0x80044D60 : sprintf(buf, fmt, ...) ; conversions d i u o x X p c s n, drapeaux - + espace # 0, largeur et
 * précision (nombres ou *), tailles h l L. Une conversion inconnue arrête tout. Les chiffres sont composés à
 * l'envers dans le cadre de pile (sous sp + 528) puis recopiés par memmove ; renvoie le nombre de caractères écrits. */
static u32 sprintf_c(u32 buf, u32 fmt) {
    u32 E = SP;
    wr32(E + 4, A1); wr32(E + 8, A2); wr32(E + 12, A3);   /* arguments variables à la suite, sur la pile */
    SP -= 584;
    u32 ap = E + 8;
#define VA_ARG() (ap += 4, rd32(ap - 4))
    u32 p = fmt;                                          /* caractère courant du format */
    u32 c = rd8(p);
    s32 n = 0;                                            /* caractères écrits */
    while (c) {
        if (c != '%') { wr8(buf + n++, (u8)c); c = rd8(++p); continue; }
        u32 flags = rd32(PRINTF_INIT);
        s32 width = rds32(PRINTF_INIT + 4), prec = rds32(PRINTF_INIT + 8);
        u8 sign = (u8)(flags >> 8);                       /* caractère de signe à mettre devant (0 : aucun) */
        for (;;) {                                        /* drapeaux */
            c = rd8(++p);
            if (c == '-') flags |= F_LEFT;
            else if (c == '+') flags |= F_PLUS;
            else if (c == ' ') sign = ' ';
            else if (c == '#') flags |= F_ALT;
            else if (c == '0') flags |= F_ZERO;
            else break;
        }
        if (c == '*') {                                   /* largeur */
            width = (s32)VA_ARG();
            if (width < 0) { width = -width; flags |= F_LEFT; }
            c = rd8(++p);
        } else
            while (c - '0' < 10u) { width = (s32)((u32)width * 10 - 48 + c); c = rd8(++p); }
        if (c == '.') {                                   /* précision */
            c = rd8(++p);
            if (c == '*') { prec = (s32)VA_ARG(); c = rd8(++p); }
            else while (c - '0' < 10u) { prec = (s32)((u32)prec * 10 - 48 + c); c = rd8(++p); }
            if (prec >= 0) flags |= F_PREC;
        }
        if (flags & F_LEFT) flags &= ~(u32)F_ZERO;
        for (;; c = rd8(++p)) {                           /* tailles */
            if (c == 'h') flags |= F_SHORT;
            else if (c == 'l') flags |= F_LONG;
            else if (c == 'L') flags |= F_LDBL;
            else break;
        }
        u32 s = SP + 528;                                 /* texte de la conversion (chiffres : vers le bas) */
        s32 len = 0;
        u32 v, digits = HEX_LOWER;
        switch (c) {
        case 'd': case 'i':
            v = VA_ARG();
            if (flags & F_SHORT) v = (u32)(s32)(s16)v;
            if ((s32)v < 0) { v = 0u - v; sign = '-'; }
            else if (flags & F_PLUS) sign = '+';
            goto decimal;
        case 'u':
            v = VA_ARG();
            if (flags & F_SHORT) v &= 0xffff;
            sign = 0;
        decimal:
            if (!(flags & F_PREC)) {
                if (flags & F_ZERO) { prec = width; if (sign) prec = width - 1; }
                if (prec <= 0) prec = 1;
            }
            for (; v; v /= 10, len++) wr8(--s, (u8)('0' + v % 10));
            for (; len < prec; len++) wr8(--s, '0');
            if (sign) { wr8(--s, sign); len++; }
            break;
        case 'o':
            v = VA_ARG();
            if (flags & F_SHORT) v &= 0xffff;
            if (!(flags & F_PREC)) {
                if (flags & F_ZERO) prec = width;
                if (prec <= 0) prec = 1;
            }
            for (; v; v >>= 3, len++) wr8(--s, (u8)('0' + (v & 7)));
            if ((flags & F_ALT) && len != 0 && rd8(s) != '0') { wr8(--s, '0'); len++; }
            for (; len < prec; len++) wr8(--s, '0');
            break;
        case 'p':                                         /* pointeur : 8 chiffres hexadécimaux majuscules */
            prec = 8;
            flags |= F_PREC | F_LONG;
            /* suite comme %X */
        case 'X':
            digits = HEX_UPPER;
            /* suite */
        case 'x':
            v = VA_ARG();
            if (flags & F_SHORT) v &= 0xffff;
            if (!(flags & F_PREC)) {
                if (flags & F_ZERO) { prec = width; if (flags & F_ALT) prec = width - 2; }
                if (prec <= 0) prec = 1;
            }
            for (; v; v >>= 4, len++) wr8(--s, rd8(digits + (v & 15)));
            for (; len < prec; len++) wr8(--s, '0');
            if (flags & F_ALT) { wr8(--s, (u8)c); wr8(--s, '0'); len += 2; }   /* « 0x » */
            break;
        case 'c':
            wr8(--s, (u8)VA_ARG());
            len = 1;
            break;
        case 's':
            s = VA_ARG();
            if (flags & F_ALT) {                          /* chaîne précédée de sa longueur (octet) */
                len = rd8(s++);
                if ((flags & F_PREC) && prec < len) len = prec;
            } else if (!(flags & F_PREC))
                len = (s32)CALL1(STRLEN, s);
            else {
                u32 z = CALL3(MEMCHR, s, 0, (u32)prec);
                len = z ? (s32)(z - s) : prec;
            }
            break;
        case 'n':                                         /* nombre de caractères écrits jusqu'ici */
            v = VA_ARG();
            if (flags & F_SHORT) wr16(v, (u16)n); else wr32(v, (u32)n);
            c = rd8(++p);
            continue;
        case '%':
            wr8(buf + n++, '%');
            c = rd8(++p);
            continue;
        default:                                          /* conversion inconnue : fin */
            goto done;
        }
        /* recopie, cadrée sur la largeur (à droite par défaut) */
        if (len < width && !(flags & F_LEFT))
            do { wr8(buf + n++, ' '); width--; } while (len < width);
        CALL3(MEMMOVE, buf + n, s, (u32)len);
        n += len;
        for (; len < width; len++) wr8(buf + n++, ' ');
        c = rd8(++p);
    }
done:
#undef VA_ARG
    wr8(buf + n, 0);
    wr32(E + 4, p);                                       /* le jeu y garde son pointeur dans le format */
    SP += 584;
    return (u32)n;
}
static void sprintf_(void) { V0 = sprintf_c(A0, A1); }

/* ================================================================ découpage des polygones proches */
/* Sommet de découpage (44 octets, voir main_b.c) : +8 x, +12 y, +16 z dans la vue, +36 et +40 : z rapporté aux
 * bords de la vue en x et en y. Les sommets créés sont pris dans le tampon CLIP_BUF_PTR, à la suite de ceux du
 * polygone de départ. */
#define CLIP_BUF_PTR    0x800505B4u   /* pointeur vers le tampon des sommets de découpage */
#define CLIP_KX         0x80050610u   /* s32 : distance de l'écran / demi-largeur (x 4096) */
#define CLIP_KY         0x80050618u   /* s32 : distance de l'écran / demi-hauteur (x 4096) */
#define CLIP_FAR        0x8005061Cu   /* s32 : plan lointain (z) */
#define CLIP_NEAR       0x80050620u   /* s32 : plan proche (z) */
#define CLIP_LERP_FT    0x80023724u   /* point d'un bord (texturé) */
#define CLIP_LERP_GT    0x80024598u   /* point d'un bord (texturé et ombré) */

/* les six plans de découpage, dans l'ordre du jeu */
enum { PL_FAR, PL_NEAR, PL_TOP, PL_BOTTOM, PL_LEFT, PL_RIGHT };

static s32 neg(s32 x) { return (s32)(0u - (u32)x); }
static s32 mul_lo12(s32 k, s32 x) { return (s32)((u32)k * (u32)x) >> 12; }

/* le sommet v est-il du bon côté du plan ? */
static int clip_inside(int plane, u32 v) {
    s32 x = rds32(v + 8), y = rds32(v + 12), z = rds32(v + 16), wx = rds32(v + 36), wy = rds32(v + 40);
    switch (plane) {
    case PL_FAR:    return z < rds32(CLIP_FAR);
    case PL_NEAR:   return z >= rds32(CLIP_NEAR);
    case PL_TOP:    return y >= neg(wy);
    case PL_BOTTOM: return y <= wy;
    case PL_LEFT:   return x >= neg(wx);
    default:        return x <= wx;
    }
}

/* distance signée au plan (planes des bords : z + ou - k.x) */
static s32 clip_dist(int plane, u32 v) {
    s32 z = rds32(v + 16);
    switch (plane) {
    case PL_TOP:    return z + mul_lo12(rds32(CLIP_KY), rds32(v + 12));
    case PL_BOTTOM: return z - mul_lo12(rds32(CLIP_KY), rds32(v + 12));
    case PL_LEFT:   return z + mul_lo12(rds32(CLIP_KX), rds32(v + 8));
    default:        return z - mul_lo12(rds32(CLIP_KX), rds32(v + 8));
    }
}

/* 0x80022F24 (texturé) et 0x80023D98 (texturé et ombré) : découpe le polygone de n sommets (liste de leurs
 * adresses, de 10 places, suivie d'une seconde liste de travail) par les six plans de la vue, à la façon de
 * Sutherland-Hodgman ; chaque bord qui traverse un plan donne un nouveau sommet (lerp) ; renvoie le nombre de
 * sommets restants (dans la première liste) */
static u32 clip_poly(u32 lerp, s32 n, u32 list) {
    u32 lists[2] = { list, list + 40 };
    u32 fresh = (u32)n;                                   /* prochain sommet libre du tampon */
    SP -= 112;
    for (int plane = PL_FAR; plane <= PL_RIGHT; plane++) {
        u32 in = lists[plane & 1], out = lists[(plane & 1) ^ 1];
        s32 cnt = 0;
        for (s32 i = 0; i < n; i++) {
            u32 cur = rd32(in + 4 * (u32)i), nxt = rd32(i + 1 == n ? in : in + 4 * (u32)(i + 1));
            u32 a, b;                                     /* a : sommet dehors, b : sommet dedans */
            if (clip_inside(plane, cur)) {
                wr32(out + 4 * (u32)cnt++, cur);
                if (clip_inside(plane, nxt)) continue;
                a = nxt; b = cur;
            } else {
                if (!clip_inside(plane, nxt)) continue;
                a = cur; b = nxt;
            }
            s32 num, den;                                 /* fraction du bord a-b où il traverse le plan */
            if (plane == PL_FAR || plane == PL_NEAR) {
                s32 k = rds32(plane == PL_FAR ? CLIP_FAR : CLIP_NEAR);
                num = k - rds32(a + 16);
                den = rds32(b + 16) - rds32(a + 16);
            } else {
                num = clip_dist(plane, a);
                den = num - clip_dist(plane, b);
            }
            wr32(SP + 16, (u32)den);
            CALL4(lerp, a, b, rd32(CLIP_BUF_PTR) + 44 * fresh, (u32)num);
            wr32(out + 4 * (u32)cnt++, rd32(CLIP_BUF_PTR) + 44 * fresh);
            fresh++;
        }
        n = cnt;
    }
    SP += 112;
    return (u32)n;
}
static void clip_poly_ft_(void) { V0 = clip_poly(CLIP_LERP_FT, (s32)A0, A1); }
static void clip_poly_gt_(void) { V0 = clip_poly(CLIP_LERP_GT, (s32)A0, A1); }

/* ================================================================ libspu : réglage des voix */
#define SPU_REGS_PTR      0x8004FC08u   /* pointeur vers les registres du SPU (0x1F801C00) */
#define SPU_VOICE_SNOTE   0x8004F7D0u   /* u16 par voix : note de l'échantillon (octave << 8 | fin) */
#define SPU_SET_ADDR_REG  0x8003EF48u   /* écrit une adresse de la mémoire du son dans un registre du SPU */
#define SPU_NOTE2PITCH    0x800403F4u   /* _spu_note2pitch(note de l'échantillon, note jouée) -> hauteur */

/* bits du masque de SpuVoiceAttr (0 : tous les champs) */
enum {
    SPU_VOLL = 1, SPU_VOLR = 2, SPU_VOLMODEL = 4, SPU_VOLMODER = 8, SPU_PITCH = 0x10, SPU_NOTE = 0x20,
    SPU_SAMPLE_NOTE = 0x40, SPU_WDSA = 0x80, SPU_AMODE = 0x100, SPU_SMODE = 0x200, SPU_RMODE = 0x400,
    SPU_AR = 0x800, SPU_DR = 0x1000, SPU_SR = 0x2000, SPU_RR = 0x4000, SPU_SL = 0x8000, SPU_LSAX = 0x10000,
    SPU_ADSR1 = 0x20000, SPU_ADSR2 = 0x40000
};

/* volume d'un côté : sans mode, la valeur telle quelle (15 bits) ; avec un mode de glissement (1 à 7), le bit de
 * mode et la vitesse bornée à 0..127 */
static u16 spu_volume(int with_mode, u32 attr, u32 vol_off, u32 mode_off) {
    u32 mode = 0;
    if (with_mode) {
        u32 m = (u32)(s32)rds16(attr + mode_off);
        if (m >= 1 && m < 8) mode = 0x8000 + (m - 1) * 0x1000;
    }
    if (!mode) return (u16)(rd16(attr + vol_off) & 0x7fff);
    s32 v = rds16(attr + vol_off);
    if (v >= 128) v = 127;
    else if (v < 0) v = 0;
    return (u16)(((u32)v & 0x7fff) | mode);
}

/* registre d'une voix du SPU (16 octets par voix) */
static u32 spu_voice_reg(u32 v, u32 off) { return rd32(SPU_REGS_PTR) + v * 16 + off; }

/* 0x8003FD84 : _SpuSetVoiceAttr(attr, première voix, dernière voix, sans_attente) : pour chaque voix de
 * attr->voice entre les deux, écrit les champs demandés par attr->mask (tous s'il est nul) dans les registres du
 * SPU ; SpuVoiceAttr : +0 voix, +4 masque, +8/+10 volume, +12/+14 modes du volume, +20 hauteur, +22 note,
 * +24 note de l'échantillon, +28 adresse, +32 adresse de boucle, +36/+40/+44 modes de l'attaque, du maintien et
 * de l'extinction, +48 ar, +50 dr, +52 sr, +54 rr, +56 sl, +58/+60 adsr1 et adsr2 bruts ; renvoie 0, ou -3 si les
 * voix sont hors de 0..23 */
static u32 _SpuSetVoiceAttr(u32 attr, s32 first, s32 last, u32 no_wait);
static u32 spu_set_voice_attr_body(u32 attr, s32 first, s32 last) {
    u32 mask = rd32(attr + 4);
    int all = mask == 0;
#define HAS(bit) (all || (mask & (bit)))
    if (first < 0) first = 0;
    if (first >= 24) return (u32)-3;
    if (last >= 24) last = 23;
    if (last < 0 || last < first) return (u32)-3;
    for (u32 v = (u32)first; (s32)v <= last; v++) {
        if (!(rd32(attr) & (1u << v))) continue;
        if (HAS(SPU_PITCH)) wr16(spu_voice_reg(v, 4), rd16(attr + 20));
        if (HAS(SPU_SAMPLE_NOTE)) wr16(SPU_VOICE_SNOTE + 2 * v, rd16(attr + 24));
        if (HAS(SPU_NOTE)) {
            u16 sn = rd16(SPU_VOICE_SNOTE + 2 * v), note = rd16(attr + 22);
            u32 pitch = CALL4(SPU_NOTE2PITCH, sn >> 8, sn & 0xff, note >> 8, note & 0xff);
            wr16(spu_voice_reg(v, 4), (u16)pitch);
        }
        if (HAS(SPU_ADSR1)) wr16(spu_voice_reg(v, 8), rd16(attr + 58));
        if (HAS(SPU_ADSR2)) wr16(spu_voice_reg(v, 10), rd16(attr + 60));
        if (HAS(SPU_VOLL)) wr16(spu_voice_reg(v, 0), spu_volume(HAS(SPU_VOLMODEL), attr, 8, 12));
        if (HAS(SPU_VOLR)) wr16(spu_voice_reg(v, 2), spu_volume(HAS(SPU_VOLMODER), attr, 10, 14));
        if (HAS(SPU_LSAX)) CALL2(SPU_SET_ADDR_REG, v * 8 | 7, rd32(attr + 32));   /* adresse de boucle */
        if (HAS(SPU_WDSA)) CALL2(SPU_SET_ADDR_REG, v * 8 | 3, rd32(attr + 28));   /* adresse de départ */
        if (HAS(SPU_AR)) {                                /* attaque : bit 15 du registre ADSR1 = exponentielle */
            u32 exp = HAS(SPU_AMODE) && rd32(attr + 36) == 5 ? 0x80 : 0;
            u32 ar = rd16(attr + 48);
            if (ar >= 128) ar = 127;
            u32 r = spu_voice_reg(v, 8);
            wr16(r, (u16)((rd16(r) & 0xff) | (ar | exp) << 8));
        }
        if (HAS(SPU_DR)) {
            u32 dr = rd16(attr + 50);
            if (dr >= 16) dr = 15;
            u32 r = spu_voice_reg(v, 8);
            wr16(r, (u16)((rd16(r) & 0xff0f) | dr << 4));
        }
        if (HAS(SPU_SL)) {
            u32 sl = rd16(attr + 56);
            if (sl >= 16) sl = 15;
            u32 r = spu_voice_reg(v, 8);
            wr16(r, (u16)((rd16(r) & 0xfff0) | sl));
        }
        if (HAS(SPU_SR)) {                                /* maintien : sens et forme (bits 14-15 de ADSR2) */
            u32 m = 0;
            if (HAS(SPU_SMODE))
                switch (rds32(attr + 40)) {
                case 1: m = 0; break;
                case 5: m = 0x200; break;
                case 7: m = 0x300; break;
                default: m = 0x100; break;
                }
            u32 sr = rd16(attr + 52);
            if (sr >= 128) sr = 127;
            u32 r = spu_voice_reg(v, 10);
            wr16(r, (u16)((rd16(r) & 0x3f) | (sr | m) << 6));
        }
        if (HAS(SPU_RR)) {                                /* extinction : bit 5 de ADSR2 = exponentielle */
            u32 exp = HAS(SPU_RMODE) && rd32(attr + 44) == 7 ? 0x20 : 0;
            u32 rr = rd16(attr + 54);
            if (rr >= 32) rr = 31;
            u32 r = spu_voice_reg(v, 10);
            wr16(r, (u16)((rd16(r) & 0xffc0) | rr | exp));
        }
    }
#undef HAS
    return 0;
}
static u32 _SpuSetVoiceAttr(u32 attr, s32 first, s32 last, u32 no_wait) {
    SP -= 80;
    u32 r = spu_set_voice_attr_body(attr, first, last);
    (void)no_wait;      /* sans_attente nul : le jeu fait une courte boucle de calcul sur sa pile, sans effet */
    SP += 80;
    return r;
}
static void _SpuSetVoiceAttr_(void) { V0 = _SpuSetVoiceAttr(A0, (s32)A1, (s32)A2, A3); }

/* ================================================================ libgs : tri d'un objet (GsSortObject4J) */
#define GS_PACKET_P       0x80058E0Cu   /* u32 : prochaine primitive à écrire (GsOUT_PACKET_P) */
#define GS_OBJ_MATERIAL   0x80058E14u   /* s32 : atténuation des matières (attribut, bits 0-2) */
#define GS_OBJ_LMODE      0x8005837Cu   /* s32 : mode de lumière de l'objet (bits 3-4 : bit 0 = brouillard) */
#define GS_OBJ_LOFF       0x80058380u   /* s32 : calcul de la lumière (bit 5 : 0 normal, 1 réglé par l'objet) */
#define GS_OBJ_NBACKC     0x80058378u   /* s32 : faces de dos gardées (bit 6) */
#define GS_OBJ_DIV        0x8005AE98u   /* s32 : niveau de subdivision des polygones (bits 9-11) */
#define GS_OBJ_ALPHA      0x8005AAE8u   /* s32 : semi-transparence (bit 30) */
#define GS_LIGHT_MODE     0x8005AE58u   /* s32 : mode de lumière général (GsSetLightMode : bit 0 = brouillard) */
#define GS_DIV_PARAM1     0x80059150u   /* deux mots recopiés dans le scratch des objets subdivisés */
#define GS_DIV_PARAM2     0x80059158u
#define S_NOT_SUPPORTED   0x800118FCu   /* "non supported code %x %x\n" */
#define PRINTF            0x80044D50u

/* fonctions de tri par type de paquet TMD (code de la primitive, bit 1 ignoré) :
 * avec normales (lumière calculée) : tables de 3 fonctions (sans lumière / brouillard / faces de dos) par niveau de
 * subdivision, et tables des primitives dégradées (couleur par sommet, drapeau 4 du paquet) ;
 * sans normales (code impair) : une fonction par niveau de subdivision. Taille d'une primitive du paquet en octets. */
typedef struct { u8 code; u8 lit; u32 table, grd_table; u8 size, grd_size; } GsPrimKind;
static const GsPrimKind gs_prim_kinds[] = {
    { 0x20, 1, 0x8004E4C0u, 0x8004E5C0u, 16, 24 },   /* F3 */
    { 0x24, 1, 0x8004E500u, 0,           24, 0  },   /* FT3 */
    { 0x30, 1, 0x8004E4E0u, 0x8004E5CCu, 20, 28 },   /* G3 */
    { 0x34, 1, 0x8004E520u, 0,           28, 0  },   /* GT3 */
    { 0x28, 1, 0x8004E540u, 0x8004E5D8u, 20, 32 },   /* F4 */
    { 0x2C, 1, 0x8004E580u, 0,           32, 0  },   /* FT4 */
    { 0x38, 1, 0x8004E560u, 0x8004E5E4u, 24, 36 },   /* G4 */
    { 0x3C, 1, 0x8004E5A0u, 0,           36, 0  },   /* GT4 */
    { 0x21, 0, 0x8004E4D8u, 0,           16, 0  },   /* F3 sans lumière */
    { 0x25, 0, 0x8004E518u, 0,           28, 0  },   /* FT3 */
    { 0x31, 0, 0x8004E4F8u, 0,           24, 0  },   /* G3 */
    { 0x35, 0, 0x8004E538u, 0,           36, 0  },   /* GT3 */
    { 0x29, 0, 0x8004E558u, 0,           16, 0  },   /* F4 */
    { 0x2D, 0, 0x8004E598u, 0,           32, 0  },   /* FT4 */
    { 0x39, 0, 0x8004E578u, 0,           28, 0  },   /* G4 */
    { 0x3D, 0, 0x8004E5B8u, 0,           44, 0  },   /* GT4 */
};

/* 0x800329D8 : GsSortObject4J(objet, ot, décalage, scratch) : lit l'attribut de l'objet (GsDOBJ2 : +0 attribut,
 * +8 modèle TMD), puis passe chaque paquet de primitives du modèle (en-tête : +0 u16 nombre, +2 drapeaux, +3 code)
 * à la fonction de tri de son type, qui remplit les primitives à GS_PACKET_P et les range dans la table d'ordre */
static void GsSortObject4J(u32 obj, u32 ot, u32 shift, u32 scratch) {
    SP -= 88;
    u32 attr = rd32(obj);
    if ((s32)attr < 0) goto out;                          /* GsDOFF : objet caché */
    wr32(GS_OBJ_MATERIAL, attr & 7);
    wr32(GS_OBJ_LMODE, attr >> 3 & 3);
    wr32(GS_OBJ_LOFF, attr >> 5 & 1);
    wr32(GS_OBJ_NBACKC, attr >> 6 & 1);
    u32 div = attr >> 9 & 7;
    wr32(GS_OBJ_DIV, div);
    wr32(GS_OBJ_ALPHA, attr >> 30 & 1);
    u32 sub = 0;                                          /* tables des polygones subdivisés */
    if (div) {
        wr32(scratch, div);
        wr32(scratch + 4, rd32(GS_DIV_PARAM1));
        wr32(scratch + 8, rd32(GS_DIV_PARAM2));
        sub = 1;
    }
    u32 shade;                                            /* 0 lumière, 1 brouillard, 2 faces de dos gardées */
    if (rd32(GS_OBJ_NBACKC) == 1) shade = 2;
    else if (rd32(GS_OBJ_LOFF) == 0) shade = rd32(GS_LIGHT_MODE) & 1;
    else if (rd32(GS_OBJ_LOFF) == 1) shade = rd32(GS_OBJ_LMODE) & 1;
    else shade = 0;

    u32 tmd = rd32(obj + 8);
    u32 prim = rd32(tmd + 16), nprim = rd32(tmd + 20), vert = rd32(tmd + 0), norm = rd32(tmd + 8);
    while (nprim != 0) {
        u32 code = rd8(prim + 3) & 0xfd;
        const GsPrimKind *k = 0;
        for (u32 i = 0; i < sizeof gs_prim_kinds / sizeof *gs_prim_kinds; i++)
            if (gs_prim_kinds[i].code == code) k = &gs_prim_kinds[i];
        if (!k) { CALL3(PRINTF, S_NOT_SUPPORTED, code, prim); continue; }   /* (le jeu boucle alors sans fin) */
        u32 size = k->size, fn;
        if (k->lit) {
            if (k->grd_table && (rd16(prim + 2) & 4)) { fn = rd32(k->grd_table + 4 * shade); size = k->grd_size; }
            else fn = rd32(k->table + 12 * sub + 4 * shade);
            wr32(SP + 16, rd16(prim)); wr32(SP + 20, shift); wr32(SP + 24, ot); wr32(SP + 28, scratch);
            wr32(GS_PACKET_P, CALL4(fn, prim, vert, norm, rd32(GS_PACKET_P)));
        } else {
            fn = rd32(k->table + 4 * sub);
            wr32(SP + 16, shift); wr32(SP + 20, ot); wr32(SP + 24, scratch);
            wr32(GS_PACKET_P, CALL4(fn, prim, vert, rd32(GS_PACKET_P), rd16(prim)));
        }
        u32 n = rd16(prim);
        nprim -= n;
        prim += n * size;
    }
out:
    SP += 88;
}
static void GsSortObject4J_(void) { GsSortObject4J(A0, A1, A2, A3); }

/* ================================================================ libgs : décodage d'une primitive TMD */
#define MEMSET            0x80044D20u
#define GET_GRAPH_DEBUG   0x800297B0u   /* niveau de débogage de la libgpu */
#define S_UNSUPPORTED     0x8001172Cu   /* "unsupported type (%08x)\n" */

/* Forme d'une primitive TMD (mot d'en-tête : olen, ilen, drapeaux, mode, sans le bit 25 = côté double) et place
 * de ses champs dans le paquet : couleurs (premier octet r, g, b ; pas 0 = une couleur pour tous les sommets,
 * 4 = une par sommet ; -1 : aucune), indices des normales (pas 0 = une seule, -1 : aucune), des sommets ;
 * texturée : UV aux octets 4, 8, 12 (16), CLUT au demi-mot 6, page au demi-mot 10. */
typedef struct {
    u32 key, name; u8 size, corners, textured;
    s8 rgb, rgb_step, norm, norm_step, vert, vert_step;
} TmdPrimForm;
static const TmdPrimForm tmd_forms[] = {
    /* clé         nom          taille sommets tex  rgb  pas  norm  pas vert pas */
    { 0x20000304, 0x800116BCu, 16, 3, 0,   4,  0,   8,  0,  10, 2 },   /* F3L */
    { 0x30000406, 0x800116C4u, 20, 3, 0,   4,  0,   8,  4,  10, 4 },   /* G3L */
    { 0x24000507, 0x800116CCu, 24, 3, 1,  -1,  0,  16,  0,  18, 2 },   /* FT3L */
    { 0x34000609, 0x800116D4u, 28, 3, 1,  -1,  0,  16,  4,  18, 4 },   /* GT3L */
    { 0x21010304, 0x800116DCu, 16, 3, 0,   4,  0,  -1,  0,   8, 2 },   /* F3 */
    { 0x31010506, 0x800116E0u, 24, 3, 0,   4,  4,  -1,  0,  16, 2 },   /* G3 */
    { 0x25010607, 0x800116E4u, 28, 3, 1,  16,  0,  -1,  0,  20, 2 },   /* FT3 */
    { 0x35010809, 0x800116ECu, 36, 3, 1,  16,  4,  -1,  0,  28, 2 },   /* GT3 */
    { 0x28000405, 0x800116F4u, 20, 4, 0,   4,  0,   8,  0,  10, 2 },   /* F4L */
    { 0x38000508, 0x800116FCu, 24, 4, 0,   4,  0,   8,  4,  10, 4 },   /* G4L */
    { 0x2C000709, 0x80011704u, 32, 4, 1,  -1,  0,  20,  0,  22, 2 },   /* FT4L */
    { 0x3C00080C, 0x8001170Cu, 36, 4, 1,  -1,  0,  20,  4,  22, 4 },   /* GT4L */
    { 0x29010305, 0x80011714u, 16, 4, 0,   4,  0,  -1,  0,   8, 2 },   /* F4 */
    { 0x39010608, 0x80011718u, 28, 4, 0,   4,  4,  -1,  0,  20, 2 },   /* G4 */
    { 0x2D010709, 0x8001171Cu, 32, 4, 1,  20,  0,  -1,  0,  24, 2 },   /* FT4 */
    { 0x3D010A0C, 0x80011724u, 44, 4, 1,  20,  4,  -1,  0,  36, 2 },   /* GT4 */
};

/* 0x8002CAA8 : décode la primitive TMD src dans out (120 octets, mis à zéro) : +0 mot d'en-tête, +4 + 4i couleur
 * du sommet i, +20 page de texture, +22 CLUT, +24 + 2i UV du sommet i, +104 + 2i indice du sommet i, +112 + 2i
 * indice de sa normale ; renvoie la taille de la primitive en octets, ou -1 si son type n'est pas reconnu (au
 * niveau de débogage 2, affiche le nom du type) */
static u32 tmd_unpack(u32 src, u32 out) {
    SP -= 32;
    CALL3(MEMSET, out, 0, 120);
    u32 head = rd32(src);
    wr32(out, head);
    const TmdPrimForm *f = 0;
    for (u32 i = 0; i < sizeof tmd_forms / sizeof *tmd_forms; i++)
        if (tmd_forms[i].key == (head & 0xFDFFFFFFu)) f = &tmd_forms[i];
    u32 r;
    if (!f) {
        CALL2(PRINTF, S_UNSUPPORTED, rd32(out) & 0xFDFFFFFFu);
        r = (u32)-1;
    } else {
        if (CALL0(GET_GRAPH_DEBUG) == 2) CALL1(PRINTF, f->name);
        for (u32 i = 0; i < f->corners; i++) {
            if (f->rgb >= 0)
                for (u32 k = 0; k < 3; k++) wr8(out + 4 + 4 * i + k, rd8(src + (u32)f->rgb + f->rgb_step * i + k));
            if (f->textured) {
                wr8(out + 24 + 2 * i, rd8(src + 4 + 4 * i));
                wr8(out + 25 + 2 * i, rd8(src + 5 + 4 * i));
            }
            wr16(out + 104 + 2 * i, rd16(src + (u32)f->vert + f->vert_step * i));
            if (f->norm >= 0) wr16(out + 112 + 2 * i, rd16(src + (u32)f->norm + f->norm_step * i));
        }
        if (f->textured) {
            wr16(out + 20, rd16(src + 10));                /* page de texture */
            wr16(out + 22, rd16(src + 6));                 /* CLUT */
        }
        r = f->size;
    }
    SP += 32;
    return r;
}
static void tmd_unpack_(void) { V0 = tmd_unpack(A0, A1); }

/* ================================================================ libcd : flux continu (St*), secteur prêt */
/* pointeurs vers les registres du lecteur et du DMA (copies de la libcd) */
#define CD_P_REG0       0x80050548u   /* -> 0x1F801800 : index et état */
#define CD_P_DATA       0x80050550u   /* -> 0x1F801802 : octets des données du secteur */
#define CD_P_REG3       0x80050554u   /* -> 0x1F801803 : demande */
#define CD_P_DELAY      0x80050558u   /* -> réglage du bus du lecteur */
#define CD_P_COM_DELAY  0x8005055Cu   /* -> COM_DELAY */
#define CD_P_DMA_BUSY1  0x80050568u   /* -> registre de contrôle d'un canal DMA (bit 24 : en cours) */
#define CD_P_DMA3_CHCR  0x80050578u   /* -> contrôle du DMA 3 (lecteur de CD) */
#define DMA_BUSY        0x01000000u
/* état du flux (StSetStream, StSetMask…) */
#define ST_RING         0x8005AE90u   /* anneau : en-têtes de 32 octets, puis les secteurs de 2016 octets */
#define ST_RING_SIZE    0x8005AEA0u   /* nombre de secteurs de l'anneau */
#define ST_NEXT_IDX     0x8005AAF4u   /* secteur suivant à recevoir */
#define ST_WRITE_IDX    0x8005AAFCu   /* premier secteur de l'image en cours de réception */
#define ST_DMA_BUSY     0x80059180u   /* 1 : copie du dernier secteur d'une image en cours */
#define ST_MODE         0x80058390u   /* mode de StSetStream (bit 0) */
#define ST_NO_SUBHDR    0x80058394u   /* non nul : les 12 premiers octets du secteur ne sont pas lus à part */
#define ST_MASK         0x8005AE88u   /* StSetMask : 1 tant que la première image n'est pas trouvée */
#define ST_START        0x80058E94u   /* StSetMask : première image */
#define ST_END          0x8005AE80u   /* StSetMask : dernière image */
#define ST_FUNC2        0x80058E18u   /* fonction appelée à la fin des images ou quand l'anneau est plein */
#define ST_CHANNEL      0x80059048u   /* canal attendu (bits 10-14 du 2e demi-mot de l'en-tête) */
#define ST_NEXT_CHANNEL 0x80058E90u   /* canal à attendre après l'image en cours */
#define ST_SECTOR       0x8005838Cu   /* s16 : numéro du secteur attendu dans l'image */
#define ST_FRAME        0x80058368u   /* numéro de l'image en cours (0 : aucune) */
#define ST_CUR_HDR      0x80057400u   /* en-tête du secteur reçu (dans l'anneau) */
#define ST_DEST         0x8005AE8Cu   /* adresse des données du secteur reçu */
#define ST_STATUS       0x80050590u   /* résultat du dernier secteur (1..10, voir StCdInterrupt) */
#define ST_OVERRUN      0x80058E48u   /* 1 : secteur arrivé pendant la copie du précédent */
#define ST_MEM_SRC      0x8005AE74u   /* non nul : les secteurs sont lus en mémoire à cette adresse (sans CD) */
#define ST_MEM_SECTOR   0x800592B8u   /* secteur courant de ST_MEM_SRC (2048 octets chacun) */
#define CD_SYNC         0x80040B2Cu   /* CdSync(mode, résultat) */
#define DMA_START       0x80044628u   /* dma_start(canal, adresse, blocs, taille, contrôle, fin) */
#define COPY_WORDS      0x800445F4u   /* copie de n mots */
#define ST_CLEAR_STATUS 0x80043B64u   /* efface l'état de n secteurs de l'anneau */
#define ST_DATA_CALLBACK 0x80043934u  /* fin de la copie d'un secteur */

static void st_mem_next(void) { if (rd32(ST_MEM_SRC)) wr32(ST_MEM_SECTOR, rd32(ST_MEM_SECTOR) + 1); }

/* copie len mots du secteur reçu vers dst : par le DMA 3 depuis le lecteur, ou depuis ST_MEM_SRC */
static void st_fetch(u32 dst, u32 len, u32 mem_off, u32 chcr, u32 irq) {
    u32 mem = rd32(ST_MEM_SRC);
    if (mem) {
        CALL4(COPY_WORDS, dst, mem + (rd32(ST_MEM_SECTOR) << 11) + mem_off, len, irq);
        return;
    }
    wr32(SP + 16, chcr); wr32(SP + 20, irq); wr32(SP + 24, 0);
    CALL4(DMA_START, 3, dst, 0, len);
}

/* abandonne les secteurs reçus de l'image en cours */
static void st_drop_frame(void) {
    u32 first = rd32(ST_WRITE_IDX), n = rd32(ST_NEXT_IDX) - first;
    wr32(ST_FRAME, 0);
    wr16(ST_SECTOR, 0);
    CALL2(ST_CLEAR_STATUS, first, n);
    wr32(ST_NEXT_IDX, rd32(ST_WRITE_IDX));
    wr16(rd32(ST_CUR_HDR), 0);
}

/* fin des images ou anneau plein : la fonction ST_FUNC2 est appelée */
static void st_call_func2(void) {
    u32 f = rd32(ST_FUNC2);
    wr32(ST_MASK, 1);
    if (f) CALL0(f);
}

/* 0x80043C84 : StCdInterrupt : un secteur du flux est prêt dans le lecteur : lit son en-tête dans l'anneau, le
 * contrôle (type 0x160, canal, numéro du secteur et de l'image, place dans l'anneau), puis lance la copie de ses
 * données ; ST_STATUS : 1 copie précédente pas finie, 3 erreur du lecteur, 4 place occupée, 5 mauvais secteur,
 * 6 image incomplète abandonnée, 7 dernière image passée, 8 anneau plein, 9 début de l'anneau occupé, 10 reçu */
static void st_cd_interrupt_body(void) {
    if (rd32(ST_DMA_BUSY) == 1) return;
    if (rd32(ST_MODE) && (rd32(rd32(CD_P_DMA_BUSY1)) & DMA_BUSY)) {
        wr32(ST_OVERRUN, 1);
        st_mem_next();
        wr32(ST_STATUS, 1);
        return;
    }
    if (CALL2(CD_SYNC, 1, SP + 48) == 5) return;          /* erreur du disque */
    if (rd8(SP + 48) & 4) { wr32(ST_STATUS, 3); return; }
    u32 hdr = rd32(ST_RING) + rd32(ST_NEXT_IDX) * 32;
    wr32(ST_CUR_HDR, hdr);
    if (rd16(hdr) != 0) { st_mem_next(); wr32(ST_STATUS, 4); return; }

    /* lecture de l'en-tête du secteur (8 mots) */
    wr8(rd32(CD_P_REG0), 0);
    wr8(rd32(CD_P_REG3), 0);
    wr8(rd32(CD_P_REG0), 0);
    wr8(rd32(CD_P_REG3), 0x80);                           /* demande des données */
    wr32(rd32(CD_P_DELAY), 0x20943);
    wr32(rd32(CD_P_COM_DELAY), 0x1323);
    if (rd32(ST_NO_SUBHDR) == 0) {                        /* 4 octets gardés, 8 sautés */
        for (u32 i = 0; i < 4; i++) wr8(SP + 40 + i, rd8(rd32(CD_P_DATA)));
        u32 data = rd32(CD_P_DATA);
        for (u32 i = 0; i < 8; i++) (void)rd8(data);
    }
    st_fetch(rd32(ST_CUR_HDR), 8, 0, 0x11000000, 0);
    u32 chcr = rd32(CD_P_DMA3_CHCR);
    while (rd32(chcr) & DMA_BUSY) { }
    hdr = rd32(ST_CUR_HDR);
    for (u32 i = 0; i < 4; i++) wr8(hdr + 28 + i, rd8(SP + 40 + i));
    wr32(rd32(CD_P_DELAY), 0x20843);
    wr32(rd32(CD_P_COM_DELAY), 0x1325);

    /* attente de la première image (StSetMask) */
    if (rd32(ST_MASK) == 1) {
        u32 start = rd32(ST_START);
        if (start != 0) {
            hdr = rd32(ST_CUR_HDR);
            if (start != rd16(hdr + 8)) { wr16(hdr, 0); st_mem_next(); return; }
            wr32(ST_MASK, 0);
        }
    }
    hdr = rd32(ST_CUR_HDR);
    if (rd16(hdr) != 0x160 || (u32)(rd16(hdr + 2) >> 10 & 0x1f) != rd32(ST_CHANNEL)) {
        if (rd32(ST_MEM_SRC)) wr32(ST_MEM_SECTOR, 0);
        wr32(ST_STATUS, 5);
        wr16(rd32(ST_CUR_HDR), 0);
        return;
    }
    if ((u32)(s32)rds16(ST_SECTOR) != rd16(hdr + 4) || (rd32(ST_FRAME) != 0 && rd32(ST_FRAME) != rd16(hdr + 8))) {
        st_drop_frame();                                  /* secteur perdu : l'image est abandonnée */
        st_mem_next();
        wr32(ST_STATUS, 6);
        return;
    }
    hdr = rd32(ST_CUR_HDR);
    if (rd16(hdr + 4) == 0) {                             /* premier secteur d'une image */
        u32 frame = rd16(hdr + 8), end = rd32(ST_END);
        wr16(ST_SECTOR, 0);
        wr32(ST_FRAME, frame);
        if (end != 0 && frame >= end) {
            st_drop_frame();
            st_call_func2();
            st_mem_next();
            wr32(ST_STATUS, 7);
            return;
        }
        hdr = rd32(ST_CUR_HDR);
        if (rd32(ST_RING_SIZE) - rd32(ST_NEXT_IDX) - 1 < rd16(hdr + 6)) {   /* l'image ne tient pas à la suite */
            if (rd32(ST_END) == 0) {
                wr16(hdr, 1);
                st_call_func2();
                st_mem_next();
                wr32(ST_STATUS, 8);
                return;
            }
            if (rds16(rd32(ST_RING)) != 0) { wr16(hdr, 0); st_mem_next(); wr32(ST_STATUS, 9); return; }
            wr16(hdr, 1);                                 /* on repart au début de l'anneau */
            u32 dst = rd32(ST_RING), src = rd32(ST_CUR_HDR);
            wr32(ST_NEXT_IDX, 0);
            for (u32 i = 0; i < 8; i++) wr32(dst + 4 * i, rd32(src + 4 * i));
            wr32(ST_CUR_HDR, rd32(ST_RING));
        }
        wr32(ST_WRITE_IDX, rd32(ST_NEXT_IDX));
    }

    /* copie des données du secteur (504 mots) */
    wr32(ST_STATUS, 10);
    u32 sector = rd16(ST_SECTOR);
    u32 dest = rd32(ST_RING) + rd32(ST_RING_SIZE) * 32 + rd32(ST_NEXT_IDX) * 2016;
    wr16(ST_SECTOR, (u16)(sector + 1));
    wr32(ST_DEST, dest);
    if (rd32(ST_MODE)) {
        wr32(rd32(CD_P_DELAY), 0x20943);
        wr32(rd32(CD_P_COM_DELAY), 0x1323);
        chcr = 0x11000000;
    } else {
        wr32(rd32(CD_P_DELAY), 0x21020843);
        chcr = 0x11400100;
    }
    hdr = rd32(ST_CUR_HDR);
    int last = rd16(hdr + 6) - 1u == rd16(hdr + 4);      /* dernier secteur de l'image */
    if (last) wr32(ST_DMA_BUSY, 1);
    int mem = rd32(ST_MEM_SRC) != 0;
    st_fetch(rd32(ST_DEST), 504, 32, chcr, last ? 1 : 0);
    if (mem) wr32(ST_MEM_SECTOR, rd32(ST_MEM_SECTOR) + 1);
    if (last) {
        u32 next_channel = rd32(ST_NEXT_CHANNEL);
        wr16(ST_SECTOR, 0);
        wr32(ST_FRAME, 0);
        wr32(ST_CHANNEL, next_channel);
    }
    wr32(rd32(CD_P_COM_DELAY), 0x1325);
    wr16(rd32(ST_CUR_HDR), 3);
    wr32(ST_NEXT_IDX, rd32(ST_NEXT_IDX) + 1);
    if (rd32(ST_MEM_SRC) && rd32(ST_DMA_BUSY)) CALL0(ST_DATA_CALLBACK);   /* sans DMA : fin tout de suite */
}
static void StCdInterrupt(void) {
    SP -= 64;
    st_cd_interrupt_body();
    SP += 64;
}
static void StCdInterrupt_(void) { StCdInterrupt(); }

const GameFn game_main_g[] = {
    { 0x80044D50,   4, 0xC6E7DAE4, printf_,  "printf",  OUT_V0, 8944 },
    { 0x80044D60, 535, 0xD6BBD26C, sprintf_, "sprintf", OUT_V0, 290 },
    { 0x80022F24, 512, 0x7F9DD201, clip_poly_ft_, "clip_poly_ft", OUT_V0, 1237 },
    { 0x80023D98, 512, 0xE457E1EF, clip_poly_gt_, "clip_poly_gt", OUT_V0, 1518 },
    { 0x8003FD84, 412, 0xF560DAF1, _SpuSetVoiceAttr_, "_SpuSetVoiceAttr", OUT_V0, 749 },
    { 0x800329D8, 549, 0x51922902, GsSortObject4J_, "GsSortObject4J", 0, 3736 },
    { 0x8002CAA8, 1120, 0xE9325B03, tmd_unpack_, "tmd_unpack", OUT_V0, 607 },
    { 0x80043C84, 604, 0xECA0499A, StCdInterrupt_, "StCdInterrupt", 0, 729 },
    { 0 } };

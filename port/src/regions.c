/* Contenus de l'autre version (onglet VERSIONS du menu, tout coupé par défaut) : écran titre, panneaux publicitaires
 * et musique de chargement du disque européen (SCES-00992) dans le jeu américain (SCUS-94358), ou l'inverse. L'autre
 * disque est celui des musiques de l'autre version (version.c : chemin donné, sinon cherché à côté du disque ou de
 * l'exe) ; ses fichiers sont lus à l'exécution, rien n'est copié dans le dépôt. Enquête : docs/pal_vs_usa.md.
 *
 * Écran titre et panneaux : quand le jeu lit sur le CD un secteur d'un des fichiers ci-dessous, le lecteur
 * (cdrom.c, read_next) lui sert à la place le contenu préparé ici (même fichier, même taille, mêmes secteurs) :
 *   - écran titre : ETC/CB2T1E.FBD et CB2T2E.FBD (Europe, 320 x 256, image 8 bits en (864,0) de la mémoire vidéo,
 *     palette en (768,511)) / CB2T1A.FBD et CB2T2A.FBD (USA, 320 x 240) ; T2 = écran du mode câble. L'image de
 *     l'autre version est mise à la hauteur de celle du jeu ligne par ligne (une ligne sur 15 doublée de 240 à 256,
 *     une sur 16 sautée dans l'autre sens) : sur une télévision, 256 lignes PAL et 240 lignes NTSC prennent la même
 *     hauteur, les proportions restent celles de l'original ; pas de lissage, la palette est celle de l'image.
 *   - panneaux : DATA/CRSFBD/HS.FBD (half-pipe) et TS.FBD, textures 4 bits du parcours : les panneaux Butterfinger
 *     américains sont aux mêmes places que leurs remplaçants européens (logos spoon, « Bust a Trick! »), mêmes
 *     palettes : le fichier entier de l'autre version. Dans le half-pipe américain, 6 objets de plus (panneaux spoon
 *     et Butterfinger, textures (768..831, 384..447), palettes (928,449) et (944,449)) : dans le fichier européen ces
 *     textures et palettes sont vides (transparentes), ils disparaissent comme dans la version européenne.
 *     AS3.FBD (la ville) : la version européenne a enlevé les deux panneaux Butterfinger du modèle du parcours (et
 *     rangé autrement les textures libérées) ; sur le disque américain, leurs palettes (944,451) et (960,451) sont
 *     prises du fichier européen (vides : panneaux transparents) ; sur le disque européen, rien à faire (le modèle du
 *     parcours, qui porte aussi le jeu, n'est pas touché).
 * Musique de chargement : le son 8 (à 0x8490 du fichier) de deux banques, SOUND/ETC/SEL_SE.VB (menus) et
 * SOUND/ETC/SBC_SEL.VB (choix du parcours) ; les sons 0 à 7 sont les mêmes dans les deux versions. Il est joué sur la
 * voix 23 pendant les chargements : avant le menu principal (SEL_SE, Europe seulement) et avant une course (SBC_SEL).
 * Les sons n'ont pas la même longueur (SEL_SE : Europe 7,5 s en boucle, USA 4,5 s d'intro puis 6 s en boucle) : la
 * banque du jeu ne peut pas contenir l'autre. Quand la voix part au début d'un de ces sons (mêmes octets dans la
 * mémoire du SPU que ceux du disque du jeu), le SPU (spu.c) fait entendre le son de l'autre disque, décodé ici à la
 * même hauteur, avec l'enveloppe et le volume de la voix ; la voix elle-même continue comme d'habitude (état du
 * SPU inchangé) : même --hash avec ou sans cette option. Écran titre et panneaux changent les octets que le jeu lit
 * (donc --hash) seulement quand ils sont choisis ; tout coupé, rien n'est préparé ni servi. */
#include "psx.h"
#include "menu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

int cd_read_sector_user(u32 lba, u8 *out);        /* disque du jeu (cdrom.c), numéro ISO */
int cd_other_read_user(u32 lba, u8 *out);         /* autre disque (celui des musiques de l'autre version) */
int version_other_open(void);                     /* version.c : ouvre l'autre disque ; sa version, ou -1 */

int reg_title, reg_panels, reg_loadmus;           /* options (cb2native.ini) */
static int other_ver = -1;

/* ------------------------------------------------------------------ fichiers des deux disques */
static int rd(int other, u32 lba, u8 *b) { return other ? cd_other_read_user(lba, b) : cd_read_sector_user(lba, b); }
static u32 le32(const u8 *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24); }

/* chemin « /DATA/CRSFBD/HS.FBD » -> premier secteur et taille */
static int iso_path(int other, const char *path, u32 *lba, u32 *size) {
    u8 b[2048];
    if (!rd(other, 16, b) || memcmp(b + 1, "CD001", 5)) return 0;
    u32 dl = le32(b + 156 + 2), ds = le32(b + 156 + 10);
    while (*path == '/') path++;
    while (*path) {
        const char *e = strchr(path, '/'); size_t nl = e ? (size_t)(e - path) : strlen(path);
        int found = 0;
        for (u32 s = 0; s < (ds + 2047) / 2048 && !found; s++) {
            if (!rd(other, dl + s, b)) return 0;
            for (u32 o = 0; o + 33 < 2048 && b[o]; o += b[o]) {
                u8 len = b[o + 32]; const char *n = (const char *)b + o + 33;
                if (len < nl || o + 33 + len > 2048 || (len > nl && n[nl] != ';')) continue;
                size_t k = 0; while (k < nl && toupper((unsigned char)n[k]) == toupper((unsigned char)path[k])) k++;
                if (k < nl) continue;
                dl = le32(b + o + 2); ds = le32(b + o + 10); found = 1; break;
            }
        }
        if (!found) return 0;
        path += nl; while (*path == '/') path++;
    }
    *lba = dl; *size = ds;
    return 1;
}
/* fichier entier, en secteurs entiers (octets après la fin du fichier : ceux du disque) ; libérer avec free */
static u8 *read_file(int other, const char *path, u32 *lba, u32 *size) {
    u32 l, s; if (!iso_path(other, path, &l, &s) || !s || s > 4u << 20) return 0;
    u32 n = (s + 2047) / 2048; u8 *d = malloc((size_t)n * 2048); if (!d) return 0;
    for (u32 k = 0; k < n; k++) if (!rd(other, l + k, d + (size_t)k * 2048)) { free(d); return 0; }
    if (lba) *lba = l;
    *size = s; return d;
}

/* ------------------------------------------------------------------ secteurs servis à la place de ceux du disque */
typedef struct { u32 lba, n; u8 *data; } Sub;
static Sub subs[8]; static int nsubs;

void regions_sector(u32 lba, u8 *raw) {           /* lba absolu (00:02:00 = 150) ; raw : secteur de 2352 octets */
    if (!nsubs || lba < 150) return;
    u32 l = lba - 150;
    for (int i = 0; i < nsubs; i++)
        if (l >= subs[i].lba && l < subs[i].lba + subs[i].n) { memcpy(raw + 24, subs[i].data + (size_t)(l - subs[i].lba) * 2048, 2048); return; }
}

/* en-tête d'un FBD (20 octets) : « FB », 1, palette x y w h, image x y w h */
typedef struct { int cx, cy, cw, ch, ix, iy, iw, ih; u32 clut, img; } Fbd;
static int fbd(const u8 *d, u32 size, Fbd *f) {
    const u16 *h = (const u16 *)d;
    if (size < 20 || h[0] != 0x4246 || h[1] != 1) return 0;
    f->cx = h[2]; f->cy = h[3]; f->cw = h[4]; f->ch = h[5]; f->ix = h[6]; f->iy = h[7]; f->iw = h[8]; f->ih = h[9];
    f->clut = 20; f->img = 20 + (u32)f->cw * f->ch * 2;
    return f->img + (u32)f->iw * f->ih * 2 <= size;
}
/* place d'un mot de la mémoire vidéo (x, y) dans le fichier, 0 s'il n'y est pas */
static u32 fbd_at(const Fbd *f, int x, int y) {
    if (x >= f->cx && x < f->cx + f->cw && y >= f->cy && y < f->cy + f->ch) return f->clut + ((u32)(y - f->cy) * f->cw + (x - f->cx)) * 2;
    if (x >= f->ix && x < f->ix + f->iw && y >= f->iy && y < f->iy + f->ih) return f->img + ((u32)(y - f->iy) * f->iw + (x - f->ix)) * 2;
    return 0;
}

enum { WHOLE, RECTS, TITLE };
typedef struct { int x, y, w; } Row;             /* un bout de ligne (w mots) pris dans le fichier de l'autre version */

/* prépare le fichier path_own du disque du jeu à partir de path_other de l'autre disque */
static void prepare(const char *path_own, const char *path_other, int kind, const Row *rows, int nrows) {
    if (nsubs >= 8) return;
    u32 lo, so, sa; u8 *own = read_file(0, path_own, &lo, &so), *oth = read_file(1, path_other, 0, &sa);
    Fbd fo, fa; int ok = own && oth && fbd(own, so, &fo) && fbd(oth, sa, &fa);
    if (ok && kind == WHOLE) {
        ok = so == sa && !memcmp(own, oth, 20);
        if (ok) memcpy(own, oth, so);
    } else if (ok && kind == RECTS) {
        for (int r = 0; r < nrows && ok; r++) {
            u32 a = fbd_at(&fo, rows[r].x, rows[r].y), b = fbd_at(&fa, rows[r].x, rows[r].y);
            u32 a2 = fbd_at(&fo, rows[r].x + rows[r].w - 1, rows[r].y), b2 = fbd_at(&fa, rows[r].x + rows[r].w - 1, rows[r].y);
            ok = a && b && a2 == a + 2u * (rows[r].w - 1) && b2 == b + 2u * (rows[r].w - 1);
            if (ok) memcpy(own + a, oth + b, 2u * rows[r].w);
        }
    } else if (ok && kind == TITLE) {
        /* même palette, même largeur et même place ; hauteur du jeu, lignes de l'autre image au plus proche */
        ok = fo.cw == fa.cw && fo.ch == fa.ch && fo.iw == fa.iw && fo.ix == fa.ix && fo.iy == fa.iy && fa.ih > 0;
        if (ok) {
            memcpy(own + fo.clut, oth + fa.clut, (size_t)fo.cw * fo.ch * 2);
            for (int y = 0; y < fo.ih; y++)
                memcpy(own + fo.img + (size_t)y * fo.iw * 2, oth + fa.img + (size_t)(y * fa.ih / fo.ih) * fa.iw * 2, (size_t)fo.iw * 2);
        }
    }
    free(oth);
    if (!ok) { free(own); fprintf(stderr, "versions : %s pas préparé\n", path_own); return; }
    subs[nsubs].lba = lo; subs[nsubs].n = (so + 2047) / 2048; subs[nsubs].data = own; nsubs++;
}

/* ------------------------------------------------------------------ musique de chargement (voix du SPU) */
#define LOADMUS_OFF 0x8490u                       /* son 8 des banques SEL_SE.VB et SBC_SEL.VB */
#define HEAD 16384u                               /* octets comparés au départ de la voix */
static const char *const LOADMUS_BANK[2] = { "/SOUND/ETC/SEL_SE.VB", "/SOUND/ETC/SBC_SEL.VB" };
static struct { u8 *own, *mus; u32 own_len, mus_len; } T[2];   /* son du jeu (début), son de l'autre disque */
u32 regions_spu_alt;                              /* voix qui font entendre le son de l'autre disque */
static struct { const u8 *mus; u32 len, pos, counter, rep; s16 dec[28], old, older, last; u8 flags; } A[24];
static const int fpos[5] = { 0, 60, 115, 98, 122 }, fneg[5] = { 0, 0, -52, -55, -60 };

static void alt_decode(int v) {
    const u8 *b = A[v].mus + A[v].pos;
    int shift = b[0] & 15, filt = (b[0] >> 4) & 7;
    if (shift > 12) shift = 9;
    if (filt > 4) filt = 4;
    A[v].flags = b[1];
    if (b[1] & 4) A[v].rep = A[v].pos;
    for (int i = 0; i < 28; i++) {
        int nib = (b[2 + i / 2] >> ((i & 1) * 4)) & 15;
        s32 s = ((s32)(s16)(nib << 12)) >> shift;
        s += (A[v].old * fpos[filt] + A[v].older * fneg[filt] + 32) >> 6;
        if (s > 32767) s = 32767; if (s < -32768) s = -32768;
        A[v].dec[i] = (s16)s; A[v].older = A[v].old; A[v].old = (s16)s;
    }
}
/* une voix part (spu.c, key_on) à l'adresse addr de la mémoire du SPU : si c'est le début d'un des deux sons de
 * chargement du jeu (mêmes octets), elle fera entendre celui de l'autre disque */
void regions_spu_key_on(int v, const u8 *spu_ram, u32 addr) {
    regions_spu_alt &= ~(1u << v);
    if (!reg_loadmus) return;
    for (int k = 0; k < 2; k++) {
        if (!T[k].mus || addr + T[k].own_len > 512 * 1024 || memcmp(spu_ram + addr, T[k].own, T[k].own_len)) continue;
        memset(&A[v], 0, sizeof A[v]);
        A[v].mus = T[k].mus; A[v].len = T[k].mus_len;
        alt_decode(v);
        regions_spu_alt |= 1u << v;
        return;
    }
}
/* échantillon suivant de la voix v (avant l'enveloppe), comme spu_tick le fait pour la mémoire du SPU */
s32 regions_spu_sample(int v, u32 pitch) {
    u32 idx = A[v].counter >> 12, frac = A[v].counter & 0xfff;
    s32 s0 = idx ? A[v].dec[idx - 1] : A[v].last, s1 = A[v].dec[idx];
    s32 smp = s0 + (((s1 - s0) * (s32)frac) >> 12);
    if (pitch > 0x3fff) pitch = 0x3fff;
    A[v].counter += pitch;
    while ((A[v].counter >> 12) >= 28) {
        A[v].counter -= 28 << 12;
        A[v].last = A[v].dec[27];
        if (A[v].flags & 1) {
            if (!(A[v].flags & 2)) { regions_spu_alt &= ~(1u << v); break; }   /* fin sans boucle : silence */
            A[v].pos = A[v].rep;
        } else A[v].pos += 16;
        if (A[v].pos + 16 > A[v].len) { regions_spu_alt &= ~(1u << v); break; }
        alt_decode(v);
    }
    return smp;
}
static void prepare_loadmus(void) {
    for (int k = 0; k < 2; k++) {
        u32 so, sa; u8 *own = read_file(0, LOADMUS_BANK[k], 0, &so), *oth = read_file(1, LOADMUS_BANK[k], 0, &sa);
        /* les sons 0 à 7 de la banque sont les mêmes dans les deux versions : sinon ce n'est pas le fichier attendu */
        if (own && oth && so >= LOADMUS_OFF + 4096 && sa >= LOADMUS_OFF + 4096 && !memcmp(own, oth, LOADMUS_OFF)) {
            T[k].own_len = so - LOADMUS_OFF < HEAD ? (so - LOADMUS_OFF) & ~15u : HEAD;
            T[k].mus_len = (sa - LOADMUS_OFF) & ~15u;
            T[k].own = malloc(T[k].own_len); T[k].mus = malloc(T[k].mus_len);
            if (T[k].own && T[k].mus) { memcpy(T[k].own, own + LOADMUS_OFF, T[k].own_len); memcpy(T[k].mus, oth + LOADMUS_OFF, T[k].mus_len); }
            else { free(T[k].own); free(T[k].mus); T[k].own = T[k].mus = 0; }
        } else fprintf(stderr, "versions : musique de chargement de %s pas préparée\n", LOADMUS_BANK[k]);
        free(own); free(oth);
    }
}

/* ------------------------------------------------------------------ préparation (au lancement, à chaque changement) */
void regions_apply(void) {
    for (int i = 0; i < nsubs; i++) free(subs[i].data);
    nsubs = 0; regions_spu_alt = 0; other_ver = -1;
    for (int k = 0; k < 2; k++) { free(T[k].own); free(T[k].mus); T[k].own = T[k].mus = 0; }
    if (!(reg_title || reg_panels || reg_loadmus) || (cb2_version != CB2_EUROPE && cb2_version != CB2_USA)) return;
    other_ver = version_other_open();
    if (other_ver < 0) return;
    int eu = cb2_version == CB2_EUROPE;
    if (reg_title) {
        prepare(eu ? "/ETC/CB2T1E.FBD" : "/ETC/CB2T1A.FBD", eu ? "/ETC/CB2T1A.FBD" : "/ETC/CB2T1E.FBD", TITLE, 0, 0);
        prepare(eu ? "/ETC/CB2T2E.FBD" : "/ETC/CB2T2A.FBD", eu ? "/ETC/CB2T2A.FBD" : "/ETC/CB2T2E.FBD", TITLE, 0, 0);
    }
    if (reg_panels) {
        prepare("/DATA/CRSFBD/HS.FBD", "/DATA/CRSFBD/HS.FBD", WHOLE, 0, 0);
        prepare("/DATA/CRSFBD/TS.FBD", "/DATA/CRSFBD/TS.FBD", WHOLE, 0, 0);
        static const Row as3[] = { { 944, 451, 16 }, { 960, 451, 16 } };   /* palettes des deux panneaux Butterfinger */
        if (!eu) prepare("/DATA/CRSFBD/AS3.FBD", "/DATA/CRSFBD/AS3.FBD", RECTS, as3, 2);
    }
    if (reg_loadmus) prepare_loadmus();
}

/* ------------------------------------------------------------------ menu (onglet VERSIONS) et réglages */
static const char *label(int on) {
    if (!on) return "d'origine";
    if (other_ver < 0) return "autre version introuvable";
    return other_ver == CB2_USA ? "de la version US" : "de la version PAL";
}
int regions_menu_lines(MenuLine *out) {
    if (cb2_version != CB2_EUROPE && cb2_version != CB2_USA) return 0;
    snprintf(out[0].label, sizeof out[0].label, "Écran titre"); snprintf(out[0].value, sizeof out[0].value, "%s", label(reg_title));
    snprintf(out[1].label, sizeof out[1].label, "Panneaux publicitaires"); snprintf(out[1].value, sizeof out[1].value, "%s", label(reg_panels));
    snprintf(out[2].label, sizeof out[2].label, "Musique de chargement"); snprintf(out[2].value, sizeof out[2].value, "%s", label(reg_loadmus));
    return 3;
}
void regions_menu_toggle(int line) {
    if (line == 0) reg_title ^= 1; else if (line == 1) reg_panels ^= 1; else if (line == 2) reg_loadmus ^= 1; else return;
    regions_apply();
}
int regions_ini(const char *k, int v) {           /* 1 si la clé est d'ici */
    if (!strcmp(k, "ecran_titre_autre_version")) reg_title = !!v;
    else if (!strcmp(k, "panneaux_autre_version")) reg_panels = !!v;
    else if (!strcmp(k, "musique_chargement_autre_version")) reg_loadmus = !!v;
    else return 0;
    return 1;
}
void regions_ini_save(FILE *f) {
    fprintf(f, "ecran_titre_autre_version=%d\npanneaux_autre_version=%d\nmusique_chargement_autre_version=%d\n", reg_title, reg_panels, reg_loadmus);
}

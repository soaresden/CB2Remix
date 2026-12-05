/* Sauvegarde rapide : l'état complet de la machine émulée (processeur, GTE, RAM, scratchpad, registres du matériel,
 * DMA, timers, mémoire vidéo et GPU, SPU et sa mémoire, lecteur CD, MDEC, manette) dans un fichier, puis rechargé.
 *
 * Chaque module décrit son état par une fonction X_state(io) qui passe ses variables à io : la même liste sert à écrire
 * et à relire. Le fichier : en-tête (« CB2ETAT », version, tailles des structures de cet exe, empreinte du disque,
 * image du test), puis les modules dans un ordre fixe. Écrit en entier en mémoire puis dans un fichier temporaire
 * renommé à la fin (jamais de fichier à moitié écrit) ; au chargement, l'état actuel est gardé en mémoire et remis si le
 * fichier est illisible ou tronqué.
 *
 * Pas dans l'état : le BIOS et le disque (ceux du joueur, vérifiés par l'empreinte), la carte mémoire (le fichier
 * .mcd reste celui du joueur), les caches d'affichage (copie agrandie, interpolation, positions précises : refaits).
 * L'état se prend entre deux images, hors de toute fonction lisible en cours (main.c) : rien n'est alors gardé sur la
 * pile du C. */
#include "psx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#define ETAT_MAGIC "CB2ETAT"
#define ETAT_VERSION 1

const char *etat_erreur = "";

/* ------------------------------------------------------------------ tampon en mémoire */
static u8 *sb; static size_t sb_cap, sb_pos, sb_len; static int sb_read, sb_err;
static void st_io(void *p, size_t n) {
    if (sb_read) {
        if (sb_err || sb_pos + n > sb_len) { sb_err = 1; return; }
        memcpy(p, sb + sb_pos, n); sb_pos += n; return;
    }
    if (sb_pos + n > sb_cap) {
        size_t c = sb_cap ? sb_cap : 1u << 22; while (c < sb_pos + n) c *= 2;
        u8 *q = realloc(sb, c); if (!q) { sb_err = 1; return; }
        sb = q; sb_cap = c;
    }
    memcpy(sb + sb_pos, p, n); sb_pos += n;
}

/* empreinte du disque : descripteur de volume (secteur 16, porte aussi la marque du Remix) et répertoire racine */
static u32 crc_t[256];
static u32 crc32b(u32 c, const u8 *p, size_t n) {
    if (!crc_t[1]) for (u32 i = 0; i < 256; i++) { u32 k = i; for (int j = 0; j < 8; j++) k = (k & 1) ? 0xedb88320u ^ (k >> 1) : k >> 1; crc_t[i] = k; }
    c = ~c; while (n--) c = crc_t[(c ^ *p++) & 255] ^ (c >> 8); return ~c;
}
static u32 disc_id(void) {
    u8 b[2048]; u32 c = 0;
    if (cd_read_sector_user(16, b)) {
        c = crc32b(c, b, sizeof b);
        u32 root = b[156 + 2] | b[156 + 3] << 8 | b[156 + 4] << 16 | (u32)b[156 + 5] << 24;
        if (cd_read_sector_user(root, b)) c = crc32b(c, b, sizeof b);
    }
    return c;
}

typedef struct { char magic[8]; u32 version, sz_psx, sz_cpu, sz_gte, disc, meta; } Head;

/* toute la machine, dans un ordre fixe */
static void machine(int load) {
    st_io(&P->cpu, sizeof P->cpu); st_io(&P->gte, sizeof P->gte); st_io(P->ram, RAM_SIZE);
    st_io(P->scratch, offsetof(Psx, trace) - offsetof(Psx, scratch));   /* scratchpad, interruptions, DMA, timers, balayage */
    cpu_state(st_io); hw_state(st_io); gte_state(st_io, load); gpu_state(st_io, load);
    cd_state(st_io); spu_state(st_io, load); mdec_state(st_io, load); sio_state(st_io);
}
static void head_fill(Head *h, u32 meta) {
    memset(h, 0, sizeof *h); memcpy(h->magic, ETAT_MAGIC, 8);
    h->version = ETAT_VERSION; h->sz_psx = sizeof(Psx); h->sz_cpu = sizeof(Cpu); h->sz_gte = sizeof(Gte);
    h->disc = disc_id(); h->meta = meta;
}
static void snapshot(u32 meta) {                     /* état actuel -> tampon */
    Head h; head_fill(&h, meta);
    sb_read = 0; sb_err = 0; sb_pos = 0;
    st_io(&h, sizeof h); machine(0);
    sb_len = sb_pos;
}

int etat_sauver(const char *path, u32 meta) {
    snapshot(meta);
    if (sb_err) { etat_erreur = "mémoire insuffisante"; return 0; }
    char tmp[800]; snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb"); if (!f) { etat_erreur = "fichier impossible à écrire"; return 0; }
    size_t w = fwrite(sb, 1, sb_len, f);
    if (fclose(f) != 0 || w != sb_len) { remove(tmp); etat_erreur = "écriture incomplète"; return 0; }
#ifdef _WIN32
    if (!MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING)) { remove(tmp); etat_erreur = "fichier impossible à remplacer"; return 0; }
#else
    if (rename(tmp, path)) { remove(tmp); etat_erreur = "fichier impossible à remplacer"; return 0; }
#endif
    return 1;
}

int etat_charger(const char *path, u32 *meta) {
    FILE *f = fopen(path, "rb"); if (!f) { etat_erreur = "pas de sauvegarde rapide"; return 0; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    u8 *file = n > (long)sizeof(Head) ? malloc((size_t)n) : 0;
    if (!file || fread(file, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(file); etat_erreur = "fichier illisible"; return 0; }
    fclose(f);
    Head want, got; head_fill(&want, 0); memcpy(&got, file, sizeof got);
    if (memcmp(got.magic, want.magic, 8) || got.version != want.version) { free(file); etat_erreur = "ce n'est pas une sauvegarde rapide de cet exe"; return 0; }
    if (got.sz_psx != want.sz_psx || got.sz_cpu != want.sz_cpu || got.sz_gte != want.sz_gte) { free(file); etat_erreur = "sauvegarde d'une autre version de l'exe"; return 0; }
    if (got.disc != want.disc) { free(file); etat_erreur = "sauvegarde faite avec un autre disque"; return 0; }
    snapshot(0);                                     /* état actuel gardé, remis si le fichier est mauvais */
    if (sb_err) { free(file); etat_erreur = "mémoire insuffisante"; return 0; }
    u8 *keep = sb; size_t keep_len = sb_len, keep_cap = sb_cap;
    sb = file; sb_cap = sb_len = (size_t)n; sb_read = 1; sb_err = 0; sb_pos = sizeof(Head);
    machine(1);
    int ok = !sb_err && sb_pos == sb_len;
    free(file);
    sb = keep; sb_len = keep_len; sb_cap = keep_cap;
    if (!ok) {
        sb_read = 1; sb_err = 0; sb_pos = sizeof(Head); machine(1);
        etat_erreur = "fichier tronqué ou abîmé : rien n'a changé"; return 0;
    }
    sb_read = 0;
    if (meta) *meta = got.meta;
    return 1;
}

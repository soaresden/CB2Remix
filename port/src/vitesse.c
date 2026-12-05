/* Sensation de vitesse dans l'image agrandie (x2 à x4) : « je descends vite et je me prends de la neige dans la
 * figure ». S'ajoute aux particules du jeu (gardées telles quelles).
 *
 * Rien ne change pour le jeu : ni la mémoire du jeu ni la mémoire vidéo d'origine ne sont touchées, l'effet est peint
 * sur l'image affichée. Tout est procédural (aucune image ni donnée du jeu).
 *
 * Mouvement de la caméra : le GTE reçoit, pour chaque morceau du décor, la matrice monde -> caméra et l'origine du
 * morceau dans l'espace de la caméra (registres de rotation et de translation). Les morceaux du décor ont tous la même
 * matrice (à l'échelle près : 1 ou 1/2) ; d'une image du jeu à l'autre, l'origine d'un morceau fixe passe de t à R t - d
 * (R : rotation de la caméra, d : son déplacement dans son propre espace). Chaque morceau d'avant, tourné, est rapproché
 * du plus proche d'aujourd'hui, et d est la médiane des écarts (les ombres et les adversaires, qui bougent, ne pèsent
 * pas). On en tire la vitesse, la verticale du monde, le virage, les sauts (chute libre : vitesse verticale qui baisse
 * régulièrement) et les réceptions (vitesse verticale qui remonte d'un coup). Le rider est l'objet à petite échelle
 * (0,17) le plus proche de la caméra : sa boîte donne la position de la planche. Rien ne dépend des adresses du jeu :
 * même code pour toutes les courses et pour les deux versions (PAL, US).
 *
 * Particules (dans l'espace de la caméra, avancées à chaque image du jeu ; dessinées entre deux images quand
 * l'affichage est interpolé) :
 *  - flocons et cristaux dans l'air, devant la caméra : immobiles dans le monde (légère chute, vent), ils arrivent
 *    vers la caméra et la frôlent ; plus nombreux à vitesse élevée ; traînée = trajet pendant l'obturateur (flou de
 *    mouvement) ; flou de profondeur (mise au point sur le rider : un flocon tout près est un grand disque très pâle) ;
 *  - poudreuse soulevée par la planche : nuage qui grossit, freiné par l'air, retombe ; plus fort dans les virages
 *    (projetée vers l'extérieur) et aux freinages ; bouffée en anneau à la réception d'un saut ;
 *  - flocons sur l'objectif (au plus 4, plus souvent vite et aux réceptions) : étoile blanche laiteuse qui fond en
 *    goutte floue au bord irrégulier, petite loupe sur l'image (à l'endroit, floue), poussée vers le bord par le vent,
 *    disparue en moins d'une seconde et demie.
 * Plus un léger flou radial depuis le point de fuite du mouvement et un vignettage, selon la vitesse.
 *
 * Profondeur : le tampon d'informations de fx.c (1/z par pixel, ciel, interface) cache les particules derrière le
 * décor et le rider, les adoucit près des surfaces, et laisse l'interface (chrono, place, compteur) intacte ; il est
 * recopié une fois par image en un tableau compact (distance par pixel affiché, -1 pour l'interface).
 * Coût : tout est réparti sur les cœurs (gpu_parallel) ; une traînée ne parcourt que les pixels de sa capsule, ligne
 * par ligne.
 */
#include "vitesse.h"
#include "fx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

int fx_speed, vit_course;
int vit_gte_on, vit_gte_dirty;
float vit_alpha = 1;

/* mesure du temps (VIT_PROF, voir vit_post) */
static int prof = -1;
#ifdef _WIN32
#include <windows.h>
#include <intrin.h>
static double now_ms(void) {
    if (prof == 2) {   /* temps processeur du fil (en tops de l'horloge de référence, étalonnée une fois) : insensible aux autres programmes */
        static double mhz; ULONG64 c;
        if (!mhz) { LARGE_INTEGER f, a, b; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&a); unsigned long long r0 = __rdtsc(); Sleep(30); QueryPerformanceCounter(&b); mhz = (double)(__rdtsc() - r0) / ((double)(b.QuadPart - a.QuadPart) / (double)f.QuadPart) / 1e6; }
        QueryThreadCycleTime(GetCurrentThread(), &c); return (double)c / (mhz * 1000.0);
    }
    static LARGE_INTEGER f; LARGE_INTEGER t; if (!f.QuadPart) QueryPerformanceFrequency(&f); QueryPerformanceCounter(&t); return (double)t.QuadPart * 1000.0 / (double)f.QuadPart;
}
#else
static double now_ms(void) { return 0; }
#endif

/* ------------------------------------------------------------------ réglages fins (VIT_TUNE="nom=valeur,...") */
static struct { const char *n; float v; } T[] = {
    { "v0", 500.0f },    /* vitesse (unités par seconde) où l'effet commence (le jeu affiche environ v / 27 km/h) */
    { "v1", 2300.0f },   /* vitesse de l'effet plein */
    { "nair", 800.0f },  /* flocons dans l'air (au plus) */
    { "amin", 0.12f },   /* part des flocons visibles à l'arrêt */
    { "zfar", 1500.0f }, /* profondeur des flocons les plus loin */
    { "tube", 700.0f },  /* demi-largeur du tube des flocons (unités ; demi-hauteur : 0,7 fois) */
    { "fr", 2.5f },      /* rayon d'un flocon (unités) */
    { "fa", 1.0f },     /* opacité d'un flocon */
    { "sh", 1.0f },      /* obturateur (VBlank) : longueur des traînées */
    { "coc", 2.2f },     /* flou de profondeur (pixels en x4 pour un rapport de distance de 2) */
    { "fall", 60.0f },   /* chute des flocons (unités par seconde) */
    { "sp", 1.0f },      /* poudreuse de la planche : débit */
    { "spr", 13.0f },     /* rayon d'une bouffée de poudreuse (unités, à la naissance) */
    { "spa", 0.65f },    /* opacité de la poudreuse */
    { "land", 1.0f },    /* bouffée de réception */
    { "lens", 1.0f },    /* flocons sur l'objectif : fréquence */
    { "rb", 0.030f },    /* flou radial (part de la distance au point de fuite, au bord, effet plein) */
    { "vig", 0.16f },    /* vignettage (effet plein) */
    { "ls", 0.35f },     /* traînée : la lumière s'étale moins vite que la longueur (exposant) */
    { "dbg", 0.0f },     /* 1 : repères (rider, planche, point de fuite) */
};
enum { V0, V1, NAIR, AMIN, ZFAR, TUBE, FR, FA, SH, COC, FALL, SP, SPR, SPA, LAND, LENS, RB, VIG, LS, DBG, NT };
static int tuned;
static void tune(void) {
    if (tuned) return; tuned = 1;
    const char *e = getenv("VIT_TUNE"); if (!e) return;
    char buf[512]; snprintf(buf, sizeof buf, "%s", e);
    for (char *t = strtok(buf, ","); t; t = strtok(0, ",")) {
        char *q = strchr(t, '='); if (!q) continue; *q = 0;
        for (int i = 0; i < NT; i++) if (!strcmp(T[i].n, t)) T[i].v = (float)atof(q + 1);
    }
}
#define P_(i) (T[i].v)

/* ------------------------------------------------------------------ petits calculs */
static u32 rs = 0x2545F491u;                   /* hasard des particules (à part de celui du jeu) */
static inline float rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return (float)(rs >> 8) * (1.0f / 16777216.0f); }
static inline float rnd2(void) { return rnd() * 2 - 1; }
static inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
static inline float sstep(float a, float b, float x) { float t = clampf((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }
static void inv3(const float m[9], float o[9]) {
    float a = m[0], b = m[1], c = m[2], d = m[3], e = m[4], f = m[5], g_ = m[6], h = m[7], i = m[8];
    float A = e * i - f * h, B = -(d * i - f * g_), C = d * h - e * g_;
    float det = a * A + b * B + c * C; if (fabsf(det) < 1e-12f) det = 1e-12f;
    float k = 1 / det;
    o[0] = A * k; o[1] = -(b * i - c * h) * k; o[2] = (b * f - c * e) * k;
    o[3] = B * k; o[4] = (a * i - c * g_) * k; o[5] = -(a * f - c * d) * k;
    o[6] = C * k; o[7] = -(a * h - b * g_) * k; o[8] = (a * e - b * d) * k;
}
static void mul3(const float a[9], const float b[9], float o[9]) {
    for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) o[r * 3 + c] = a[r * 3] * b[c] + a[r * 3 + 1] * b[3 + c] + a[r * 3 + 2] * b[6 + c];
}
static void mv3(const float m[9], const float v[3], float o[3]) { for (int r = 0; r < 3; r++) o[r] = m[r * 3] * v[0] + m[r * 3 + 1] * v[1] + m[r * 3 + 2] * v[2]; }
static float det3(const float m[9]) { return m[0] * (m[4] * m[8] - m[5] * m[7]) - m[1] * (m[3] * m[8] - m[5] * m[6]) + m[2] * (m[3] * m[7] - m[4] * m[6]); }
static inline float dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static inline float len3(const float v[3]) { return sqrtf(dot3(v, v)); }
static void norm3(float v[3]) { float l = len3(v); if (l > 1e-9f) { v[0] /= l; v[1] /= l; v[2] /= l; } }
static void cross3(const float a[3], const float b[3], float o[3]) { o[0] = a[1] * b[2] - a[2] * b[1]; o[1] = a[2] * b[0] - a[0] * b[2]; o[2] = a[0] * b[1] - a[1] * b[0]; }
static int cmpd(const void *a, const void *b) { double x = *(const double *)a, y = *(const double *)b; return x < y ? -1 : x > y; }
static int cmpf(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return x < y ? -1 : x > y; }

/* ------------------------------------------------------------------ groupes de sommets du GTE (une image du jeu) */
typedef struct { float m[9]; float t[3]; float ofx, ofy, h; int n; float s[3], mn[3], mx[3]; int smn[2], smx[2]; float lo, lov[3]; } Grp;   /* smn, smx : boîte à l'écran */
#define NG 1024
static Grp gr[NG]; static int ng; static u32 gflip;
static Grp *g;                                 /* groupe en cours (NULL : plein) */
static float upv[3] = { 0, -1, 0 };            /* haut du monde vu par la caméra (image précédente) : point le plus bas */
static int dbg = -2;

/* caméra d'une image du jeu */
typedef struct {
    int ok;                    /* décor reconnu */
    float N[9], Ni[9];         /* monde -> caméra sans l'échelle, et l'inverse */
    int nc; float ct[64][3]; float csc[64];   /* morceaux du décor : origine dans l'espace de la caméra, échelle */
    int rider; float rc[3], rlo[3], rhi[3], rfeet[3];   /* rider le plus proche : centre, boîte, point le plus bas */
    float h, ofx, ofy;         /* projection (en pixels d'origine) */
    u32 vbl;                   /* VBlank de l'image */
} Cam;
static Cam cams[2]; static int cc;             /* image actuelle : cams[cc] */

/* mouvement, lu par la simulation et le dessin */
static struct {
    int ok, n;                 /* mouvement connu ; images de suite où il l'est */
    float d[3];                /* déplacement de la caméra pendant l'image, par VBlank (espace de la caméra actuelle) :
                                * un point fixe du monde passe de p à R p - d dv */
    float R[9];                /* rotation de la caméra (image précédente -> actuelle) */
    float up[3];               /* haut du monde dans l'espace de la caméra (normé) */
    float v[3];                /* vitesse lissée de la caméra (unités par seconde, espace de la caméra) */
    float speed, vy, vyraw, yaw;   /* vitesse (u/s), vitesse verticale lissée et brute (vers le haut), virage (rad/s) */
    int cut;                   /* changement de plan (caméra qui saute) */
    u32 dv;                    /* VBlank depuis l'image précédente */
} mv;

static void analyse(const Grp *G, int n, u32 vbl) {
    Cam *c = &cams[cc ^ 1], *p = &cams[cc];
    memset(c, 0, sizeof *c); c->vbl = vbl;
    mv.cut = 0;
    /* matrice du décor : celle (à l'échelle près) qui porte le plus de sommets parmi les groupes d'échelle >= 0,3 */
    static float sc[NG];
    for (int i = 0; i < n; i++) sc[i] = cbrtf(fabsf(det3(G[i].m)));
    float best[9] = { 0 }; int bn = 0;
    for (int i = 0; i < n; i++) {
        if (sc[i] < 0.3f || G[i].n < 1) continue;
        if (bn && i > 0 && !memcmp(G[i].m, G[i - 1].m, sizeof G[i].m)) continue;   /* même matrice que le précédent */
        float Nn[9]; for (int k = 0; k < 9; k++) Nn[k] = G[i].m[k] / sc[i];
        int tot = 0;
        for (int j = 0; j < n; j++) {
            if (sc[j] < 0.3f) continue;
            float e = 0; for (int k = 0; k < 9; k++) e = fmaxf(e, fabsf(G[j].m[k] / sc[j] - Nn[k]));
            if (e < 0.01f) tot += G[j].n;
        }
        if (tot > bn) { bn = tot; memcpy(best, Nn, sizeof best); }
    }
    if (bn < 30) { cc ^= 1; mv.ok = 0; mv.n = 0; return; }
    memcpy(c->N, best, sizeof best); inv3(c->N, c->Ni);
    for (int i = 0; i < n && c->nc < 64; i++) {
        if (sc[i] < 0.3f) continue;
        float e = 0; for (int k = 0; k < 9; k++) e = fmaxf(e, fabsf(G[i].m[k] / sc[i] - best[k]));
        if (e >= 0.01f || fabsf(G[i].t[0]) + fabsf(G[i].t[1]) + fabsf(G[i].t[2]) < 1) continue;   /* le ciel suit la caméra */
        int dup = 0; for (int j = 0; j < c->nc; j++) if (c->csc[j] == sc[i] && c->ct[j][0] == G[i].t[0] && c->ct[j][1] == G[i].t[1] && c->ct[j][2] == G[i].t[2]) dup = 1;
        if (dup) continue;
        memcpy(c->ct[c->nc], G[i].t, 12); c->csc[c->nc++] = sc[i];
    }
    c->ok = c->nc >= 2;
    /* rider : objets à petite échelle (0,1..0,3) devant la caméra ; le plus proche, et ses morceaux à moins de 400 */
    int ri = -1; float rd = 1e30f;
    for (int i = 0; i < n; i++) {
        if (sc[i] < 0.1f || sc[i] >= 0.3f || G[i].n < 3 || G[i].t[2] < 50) continue;
        float d = len3(G[i].t); if (d < rd) { rd = d; ri = i; }
    }
    if (ri >= 0 && rd < 2500) {
        float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f }, sm[3] = { 0, 0, 0 }, low = 1e30f; int k = 0;
        for (int i = 0; i < n; i++) {
            if (sc[i] < 0.1f || sc[i] >= 0.3f || G[i].n < 1) continue;
            float dd[3] = { G[i].t[0] - G[ri].t[0], G[i].t[1] - G[ri].t[1], G[i].t[2] - G[ri].t[2] };
            if (len3(dd) > 400) continue;
            for (int a = 0; a < 3; a++) { lo[a] = fminf(lo[a], G[i].mn[a]); hi[a] = fmaxf(hi[a], G[i].mx[a]); sm[a] += G[i].s[a]; }
            if (G[i].lo < low) { low = G[i].lo; memcpy(c->rfeet, G[i].lov, 12); }
            k += G[i].n;
        }
        if (k) { c->rider = 1; for (int a = 0; a < 3; a++) { c->rc[a] = sm[a] / k; c->rlo[a] = lo[a]; c->rhi[a] = hi[a]; } }
    }
    for (int i = 0; i < n; i++) if (G[i].h > 0 && sc[i] >= 0.3f && G[i].n >= 4) { c->h = G[i].h; c->ofx = G[i].ofx; c->ofy = G[i].ofy; break; }   /* projection du décor */
    cc ^= 1;
    if (!c->ok || !p->ok) { mv.ok = 0; mv.n = 0; return; }
    u32 dv = c->vbl - p->vbl; if (dv < 1 || dv > 8) { mv.ok = 0; mv.n = 0; return; }
    mv.dv = dv;
    float R[9]; mul3(c->N, p->Ni, R);
    /* déplacement : chaque morceau d'avant, tourné, comparé au plus proche d'aujourd'hui (même échelle) */
    float dx[64], dy[64], dz[64]; int m = 0;
    for (int j = 0; j < c->nc; j++) {
        float bd = 1e30f, b3[3] = { 0, 0, 0 };
        for (int i = 0; i < p->nc; i++) {
            if (fabsf(p->csc[i] - c->csc[j]) > 0.03f * c->csc[j]) continue;
            float q[3]; mv3(R, p->ct[i], q);
            float d3[3] = { q[0] - c->ct[j][0], q[1] - c->ct[j][1], q[2] - c->ct[j][2] }, l = len3(d3);
            if (l < bd) { bd = l; memcpy(b3, d3, 12); }
        }
        if (bd < 150.0f * dv) { dx[m] = b3[0]; dy[m] = b3[1]; dz[m] = b3[2]; m++; }
    }
    if (m < 2) { mv.ok = 0; mv.n = 0; return; }
    qsort(dx, m, 4, cmpf); qsort(dy, m, 4, cmpf); qsort(dz, m, 4, cmpf);
    float d[3] = { dx[m / 2] / dv, dy[m / 2] / dv, dz[m / 2] / dv };
    float hz = (float)hw_hz;
    float upw[3] = { 0, -1, 0 }, up[3]; mv3(c->N, upw, up); norm3(up);
    memcpy(upv, up, 12);
    float yaw = (R[2] - R[6]) * 0.5f * hz / dv;              /* rad/s autour de la verticale de l'écran */
    float vr[3]; mv3(R, mv.v, vr);                           /* l'ancienne vitesse dans le repère actuel */
    float dn[3] = { d[0] * hz, d[1] * hz, d[2] * hz };
    float jump = sqrtf((dn[0] - vr[0]) * (dn[0] - vr[0]) + (dn[1] - vr[1]) * (dn[1] - vr[1]) + (dn[2] - vr[2]) * (dn[2] - vr[2]));
    /* changement de plan : rotation ou déplacement impossibles pour une caméra qui suit le rider */
    if (fabsf(R[2] - R[6]) > 0.25f || fabsf(R[5] - R[7]) > 0.25f || (mv.n && jump > 2500)) { mv.cut = 1; mv.n = 0; yaw = 0; }
    memcpy(mv.R, R, sizeof R); memcpy(mv.up, up, 12);
    float vyraw = dot3(dn, up);
    for (int a = 0; a < 3; a++) { mv.d[a] = d[a]; mv.v[a] = mv.n ? vr[a] + (dn[a] - vr[a]) * 0.5f : dn[a]; }
    mv.speed = len3(mv.v);
    mv.vy = dot3(mv.v, up);
    mv.yaw = mv.n ? mv.yaw + (yaw - mv.yaw) * 0.5f : yaw;
    mv.vyraw = vyraw;
    mv.ok = 1; mv.n++;
}

/* ------------------------------------------------------------------ particules */
typedef struct {
    float p[3], q[3];          /* position actuelle et précédente (chacune dans l'espace de sa caméra) */
    float u[3];                /* vitesse propre (dans le monde, axes de la caméra actuelle ; u/s) */
    float age, life, r, a, rank;
    int kind;                  /* 0 : libre ; 1 : flocon dans l'air ; 2 : poudreuse */
} Pt;
#define NAIRM 800
#define NSPR 1400
static Pt air[NAIRM], spr[NSPR];
typedef struct { float x, y, r, age, life, vx, vy, p[3], p2; int on; } Drop;   /* goutte sur l'objectif (x, y : 0..1 de l'image) */
#define NDROP 16
static Drop drop[NDROP];
static struct {
    int on;                    /* état connu (au moins une image analysée) */
    float k;                   /* force de l'effet selon la vitesse (0..1), lissée */
    float tx, ty;              /* demi-ouverture de l'image : x / z et y / z au bord */
    float h, ofx, ofy;
    float dw, dh;              /* taille de l'image affichée (pixels d'origine) */
    float zf;                  /* distance de mise au point (rider) */
    float feet[3], side[3], gn[3];   /* planche (espace de la caméra), axe de la planche, normale du sol */
    int rider, air;            /* rider vu ; en l'air (saut) */
    float sprq;                /* poudreuse en attente (fraction de particule) */
    float vyp, accp;           /* vitesse verticale brute et accélération de l'image précédente */
    int fall;                  /* images de chute libre de suite */
    float land;                /* bouffée de réception à faire (force) */
    float speedp;              /* vitesse de l'image précédente */
    u32 vbl;                   /* VBlank de la dernière avance */
    float t;                   /* temps (s) */
} st;
static int air_init;

/* flocons dans un tube autour de l'axe de la caméra (demi-largeur TX, demi-hauteur TY, de ZN à ZFAR) : la densité
 * reste la même partout (l'avant se remplit en roulant), et peu de flocons sont perdus au loin, où ils seraient trop
 * petits ou cachés par le décor */
#define ZN 20.0f
static float tube_x(void) { return P_(TUBE); }
static float tube_y(void) { return P_(TUBE) * 0.7f; }
static void air_spawn(Pt *f, int loin) {
    float z = loin ? P_(ZFAR) - (P_(ZFAR) - ZN) * 0.1f * rnd() : ZN + (P_(ZFAR) - ZN) * rnd();
    f->p[2] = z; f->p[0] = rnd2() * tube_x(); f->p[1] = rnd2() * tube_y();
    memcpy(f->q, f->p, 12);
    f->u[0] = rnd2() * 30; f->u[1] = rnd2() * 30; f->u[2] = rnd2() * 30;
    f->age = loin ? 0 : 1; f->life = 1e9f; float sz = rnd(); f->r = P_(FR) * (0.35f + 1.3f * sz * sz * sz); f->a = 0.55f + 0.45f * rnd();   /* surtout des petits */
    f->kind = 1;
}
static void drop_add(float x, float y, float strength) {
    int k = -1, n = 0; for (int i = 0; i < NDROP; i++) { if (!drop[i].on) k = i; else n++; }
    if (n >= 4) return;                               /* quelques-uns à la fois, pas une averse */
    if (k < 0) return;
    Drop *d = &drop[k];
    d->on = 1; d->x = x; d->y = y; d->r = (0.012f + 0.022f * rnd()) * (0.7f + 0.6f * strength);
    d->age = 0; d->life = 0.5f + 0.7f * rnd(); d->vx = d->vy = 0;
    for (int i = 0; i < 3; i++) d->p[i] = 6.2832f * rnd();
    d->p2 = 6.2832f * rnd();
}
static void spray_emit(int n, float spd, float spread, float upk, float outk, int ring) {
    for (int e = 0; e < n; e++) {
        int k = -1;
        for (int i = 0; i < 8; i++) { int j = (int)(rnd() * NSPR) % NSPR; if (!spr[j].kind) { k = j; break; } }
        if (k < 0) return;
        Pt *f = &spr[k];
        float s = rnd2();
        for (int a = 0; a < 3; a++) f->p[a] = st.feet[a] + st.side[a] * s * 55 + st.gn[a] * 6;
        memcpy(f->q, f->p, 12);
        float fwd[3]; cross3(st.gn, st.side, fwd);
        float ang = rnd() * 6.2831853f, ca = cosf(ang), sa = sinf(ang);
        for (int a = 0; a < 3; a++) {
            if (ring)                                     /* réception : anneau le long du sol */
                f->u[a] = mv.v[a] * 0.6f + (st.side[a] * ca + fwd[a] * sa) * spd * (0.4f + 0.6f * rnd()) + st.gn[a] * upk * (0.3f + 0.7f * rnd());
            else
                f->u[a] = mv.v[a] * (0.55f + 0.3f * rnd()) + st.side[a] * (outk + rnd2() * spread) + st.gn[a] * upk * (0.3f + 0.7f * rnd()) + rnd2() * spread * 0.5f;
        }
        f->age = 0; f->life = 0.55f + 0.8f * rnd(); f->r = P_(SPR) * (0.6f + 0.8f * rnd()); f->a = 0.5f + 0.5f * rnd();
        f->kind = 2;
    }
}

/* une avance de la simulation (une image du jeu, dv VBlank) */
static void step(const Cam *c) {
    float hz = (float)hw_hz, dt = mv.dv / hz;
    st.t += dt;
    if (c->h > 0) {
        st.h = c->h; st.ofx = c->ofx; st.ofy = c->ofy;
        st.tx = (st.dw > 0 ? st.dw * 0.5f : 160) / st.h; st.ty = (st.dh > 0 ? st.dh * 0.5f : 120) / st.h;
    }
    float spd = mv.speed, k = sstep(P_(V0), P_(V1), spd);
    st.k += (k - st.k) * 0.35f;
    /* rider et planche */
    st.rider = c->rider;
    if (c->rider) {
        st.zf = st.zf > 0 ? st.zf + (c->rc[2] - st.zf) * 0.3f : c->rc[2];
        for (int a = 0; a < 3; a++) st.feet[a] = c->rfeet[a] + mv.up[a] * 18;  /* au ras de la neige (la planche s'y enfonce un peu) */
    } else st.zf = st.zf > 0 ? st.zf : 600;
    /* sol : contient la direction du mouvement (la pente) ; axe de la planche : en travers du mouvement */
    float vh[3]; memcpy(vh, mv.v, 12); if (len3(vh) < 50) { vh[0] = 0; vh[1] = 0; vh[2] = 1; } norm3(vh);
    for (int a = 0; a < 3; a++) st.gn[a] = mv.up[a] - dot3(mv.up, vh) * vh[a];
    norm3(st.gn);
    cross3(st.gn, vh, st.side); norm3(st.side);
    /* saut : chute libre (la vitesse verticale baisse régulièrement) ; réception : elle remonte d'un coup */
    float acc = (mv.vyraw - st.vyp) / dt;
    if (mv.n >= 2) {
        if (acc < -150 && acc > -2500 && st.accp < -150) st.fall++; else if (acc > -150) st.fall = 0;
        st.air = st.fall >= 2;
        if (acc > 2500 && st.vyp < -200 && mv.n >= 3) st.land = fminf(1, (acc - 2500) / 6000 + 0.4f) * sstep(300, 1400, spd);
    }
    st.vyp = mv.vyraw; st.accp = acc;
    /* avance des particules : p -> R (p + u dt) - d dv ; u tourne avec la caméra */
    float D[3] = { mv.d[0] * mv.dv, mv.d[1] * mv.dv, mv.d[2] * mv.dv };
    float wind[3] = { 40, 0, 15 }, windc[3]; mv3(c->N, wind, windc);   /* vent léger (monde) */
    if (!air_init) { for (int i = 0; i < NAIRM; i++) { air_spawn(&air[i], 0); air[i].rank = (i + 0.5f) / NAIRM; } air_init = 1; }
    int nair = (int)fminf(P_(NAIR), NAIRM);
    for (int i = 0; i < nair; i++) {
        Pt *f = &air[i];
        if (mv.cut) { air_spawn(f, 0); continue; }
        float x[3] = { f->p[0] + f->u[0] * dt, f->p[1] + f->u[1] * dt, f->p[2] + f->u[2] * dt }, np[3], nu[3];
        mv3(mv.R, x, np); mv3(mv.R, f->u, nu);
        memcpy(f->q, f->p, 12);
        for (int a = 0; a < 3; a++) {
            f->p[a] = np[a] - D[a];
            /* chute, vent, tourbillons lents */
            float tw = 25 * sinf(st.t * (0.7f + f->rank) + f->rank * 40 + a * 2.1f);
            float target = windc[a] - mv.up[a] * P_(FALL) * (0.6f + f->rank * 0.8f) + tw;
            f->u[a] = nu[a] + (target - nu[a]) * fminf(1, 2 * dt);
        }
        f->age += dt;
        float z = f->p[2];
        if (z < -150) air_spawn(f, 1);                    /* passé la caméra (sa dernière traînée est dessinée) : revient au fond */
        else {
            /* sorti du tube : rentre de l'autre côté */
            float L = P_(ZFAR) - ZN, X = tube_x(), Y = tube_y(); int w = 0;
            if (z > P_(ZFAR)) { f->p[2] -= L; w = 1; }
            if (f->p[0] > X) { f->p[0] -= 2 * X; w = 1; } else if (f->p[0] < -X) { f->p[0] += 2 * X; w = 1; }
            if (f->p[1] > Y) { f->p[1] -= 2 * Y; w = 1; } else if (f->p[1] < -Y) { f->p[1] += 2 * Y; w = 1; }
            if (w) { memcpy(f->q, f->p, 12); f->age = 0; }
        }
    }
    /* flocons qui se collent sur l'objectif : au hasard, plus souvent en allant vite (par seconde) */
    if (!mv.cut && rnd() < P_(LENS) * 0.9f * st.k * st.k * dt) {
        float x = 0.5f + rnd2() * 0.42f, y = 0.42f + rnd2() * 0.4f;
        drop_add(x, y, st.k);
    }
    /* poudreuse : émission à la planche */
    if (st.rider && !mv.cut && c->rider) {
        float decel = fmaxf(0, (st.speedp - spd) / dt);   /* freinage (u/s²) */
        float turn = fabsf(mv.yaw);
        float rate = 0;                                   /* particules par seconde */
        if (!st.air)
            rate = 260 * sstep(250, 1800, spd) + 900 * sstep(0.15f, 1.0f, turn) * sstep(300, 1200, spd) + 600 * sstep(400, 2500, decel) * sstep(200, 800, spd);
        st.sprq += rate * P_(SP) * dt;
        int ne = (int)st.sprq; st.sprq -= ne;
        if (ne > 120) ne = 120;
        /* virage : vers l'extérieur ; yaw > 0 : la caméra tourne vers la gauche (vu à l'écran) */
        float out = -(mv.yaw > 0 ? 1 : -1) * (250 + 500 * sstep(0.15f, 1.0f, turn));
        if (ne) spray_emit(ne, 0, 180, 260 + 200 * sstep(0.2f, 1, turn), turn > 0.1f ? out : 0, 0);
        if (st.land > 0) {
            spray_emit((int)(150 * st.land * P_(LAND)), 700 + 500 * st.land, 0, 380, 0, 1);
            for (int i = (int)(st.land * 3 * P_(LENS) + rnd()); i > 0; i--) drop_add(0.5f + rnd2() * 0.4f, 0.55f + rnd2() * 0.35f, 1);
            st.land = 0;
        }
    } else st.land = 0;
    st.speedp = spd;
    for (int i = 0; i < NSPR; i++) {
        Pt *f = &spr[i]; if (!f->kind) continue;
        if (mv.cut) { f->kind = 0; continue; }
        float x[3] = { f->p[0] + f->u[0] * dt, f->p[1] + f->u[1] * dt, f->p[2] + f->u[2] * dt }, np[3], nu[3];
        mv3(mv.R, x, np); mv3(mv.R, f->u, nu);
        memcpy(f->q, f->p, 12);
        float drag = fminf(1, 2.6f * dt);
        for (int a = 0; a < 3; a++) {
            f->p[a] = np[a] - D[a];
            f->u[a] = nu[a] + (windc[a] - nu[a]) * drag - mv.up[a] * 260 * dt;
        }
        f->age += dt; f->r += 40 * dt;                    /* la bouffée s'étale */
        float hgt = (f->p[0] - st.feet[0]) * st.gn[0] + (f->p[1] - st.feet[1]) * st.gn[1] + (f->p[2] - st.feet[2]) * st.gn[2];
        if (f->age > f->life || f->p[2] < 8) {
            if (f->p[2] < 8 && f->q[2] > 8) {
                float sx = f->q[0] / f->q[2], sy = f->q[1] / f->q[2];
                if (fabsf(sx) < st.tx && fabsf(sy) < st.ty && rnd() < 0.12f * P_(LENS)) drop_add(0.5f + 0.5f * sx / st.tx, 0.5f + 0.5f * sy / st.ty, 1);
            }
            f->kind = 0;
        } else if (hgt < -15 && st.rider) f->life = fminf(f->life, f->age + 0.15f);   /* sous le sol : s'efface */
    }
    /* gouttes : le vent les pousse vers le bord, elles fondent */
    for (int i = 0; i < NDROP; i++) {
        Drop *d = &drop[i]; if (!d->on) continue;
        d->age += dt;
        if (d->age > d->life) { d->on = 0; continue; }
        float ex = d->x - 0.5f, ey = d->y - 0.5f, ph = d->age / d->life;
        float push = 0.25f * st.k * sstep(0.25f, 0.6f, ph);
        d->x += ex * push * dt * 4; d->y += (ey * push * 4 + 0.02f * sstep(0.3f, 1, ph)) * dt;
    }
    st.on = 1;
}

static void frame_end(void) {
    if (dbg == -2) { const char *e = getenv("VIT_DBG"); dbg = e ? atoi(e) : -1; tune(); }
    if (dbg >= 0 && P->frames >= (u32)dbg && P->frames < (u32)dbg + 4)
        for (int i = 0; i < ng; i++) { const Grp *q = &gr[i]; fprintf(stderr, "g%d h=%.0f n=%d sc=%.3f t=(%.0f %.0f %.0f) moy=(%.0f %.0f %.0f) ecran x %d..%d y %d..%d\n", i, q->h, q->n, cbrtf(fabsf(det3(q->m))), q->t[0], q->t[1], q->t[2], q->s[0] / (q->n ? q->n : 1), q->s[1] / (q->n ? q->n : 1), q->s[2] / (q->n ? q->n : 1), q->smn[0], q->smx[0], q->smn[1], q->smx[1]); }
    analyse(gr, ng, P->frames);
    const Cam *c = &cams[cc];
    if (mv.ok) { step(c); st.vbl = P->frames; }
    if (dbg >= 0 && P->frames >= (u32)dbg && P->frames < (u32)dbg + 600)
        fprintf(stderr, "%u ok=%d cut=%d |v|=%.0f vy=%.0f vyr=%.0f yaw=%.3f k=%.2f air=%d land=%.2f rider=%d feet=(%.0f %.0f %.0f) acc=%.0f\n",
            P->frames, mv.ok, mv.cut, mv.speed, mv.vy, mv.vyraw, mv.yaw, st.k, st.air, st.land, c->rider, st.feet[0], st.feet[1], st.feet[2], st.accp);
    ng = 0; g = 0;
}

void vit_gte_group(const s16 m[3][3], const s32 tr[3], s32 ofx, s32 ofy, u16 h) {
    if (gflip != gpu_flips) { frame_end(); gflip = gpu_flips; }
    vit_gte_dirty = 0;
    if (ng >= NG) { g = 0; return; }
    g = &gr[ng++];
    for (int i = 0; i < 9; i++) g->m[i] = m[i / 3][i % 3] / 4096.0f;
    for (int i = 0; i < 3; i++) { g->t[i] = (float)tr[i]; g->s[i] = 0; g->mn[i] = 1e30f; g->mx[i] = -1e30f; }
    g->ofx = ofx / 65536.0f; g->ofy = ofy / 65536.0f; g->h = h; g->n = 0;
}
void vit_gte_vertex(double x, double y, double z, int sx, int sy) {
    if (!g) return;
    float v[3] = { (float)x, (float)y, (float)z };
    if (!g->n) { g->smn[0] = g->smx[0] = sx; g->smn[1] = g->smx[1] = sy; g->lo = 1e30f; }
    float hu = v[0] * upv[0] + v[1] * upv[1] + v[2] * upv[2];
    if (hu < g->lo) { g->lo = hu; memcpy(g->lov, v, 12); }
    if (sx < g->smn[0]) g->smn[0] = sx; if (sx > g->smx[0]) g->smx[0] = sx; if (sy < g->smn[1]) g->smn[1] = sy; if (sy > g->smx[1]) g->smx[1] = sy;
    g->n++;
    for (int i = 0; i < 3; i++) { g->s[i] += v[i]; if (v[i] < g->mn[i]) g->mn[i] = v[i]; if (v[i] > g->mx[i]) g->mx[i] = v[i]; }
}

/* ------------------------------------------------------------------ dessin */
typedef struct { float x0, y0, x1, y1, z0, z1, r, a, cr, cg, cb, sd, tp; int bx0, by0, bx1, by1; } Seg;   /* traînée (pixels de l'image) ; sd : ombrage (volume) ; tp : traînée effilée */
#define NSEG (NAIRM + NSPR)
static Seg seg[NSEG]; static int nseg;
static struct {
    u32 *fb; u32 *src, *half; const FxG *g; int S, X, Y, W, H, st, wrap;
    float *zb;                  /* profondeur par pixel affiché : distance (ciel : très loin), -1 : interface */
    int zmerge;                 /* la profondeur est remplie par copy_part */
    float fx, fy, rb, vig;      /* point de fuite (pixels), flou radial, vignettage */
    float px0, py0;             /* centre de la projection dans l'image (pixels) */
} dp;
static size_t drow[4096];

/* bande de lignes du cœur t (contiguë : chaque cœur garde ses lignes en cache) */
static inline void band(int t, int N, int *j0, int *j1) { *j0 = dp.H * t / N; *j1 = dp.H * (t + 1) / N; }

/* profondeur compacte de l'image affichée, tirée du tampon d'informations de fx.c (une seule lecture par pixel) */
static void zb_rows(int j0, int j1) {
    for (int j = j0; j < j1; j++) {
        float *o = dp.zb + (size_t)j * dp.W;
        const float *w = dp.g->w + drow[j]; const u32 *in = dp.g->info + drow[j];
        int n1 = dp.wrap ? dp.st - dp.X : dp.W;          /* jusqu'au bord du tampon, puis la suite depuis 0 */
        for (int part = 0; part < 2; part++) {
            const float *ww = part ? w : w + dp.X; const u32 *ii = part ? in : in + dp.X;
            float *oo = part ? o + n1 : o; int n = part ? dp.W - n1 : n1;
            for (int i = 0; i < n; i++) { float v = ww[i]; oo[i] = v > 0 ? 1 / v : (ii[i] & FX_SKY) ? 1e30f : -1; }
        }
    }
}
static void zb_part(int t, int N) { int j0, j1; band(t, N, &j0, &j1); zb_rows(j0, j1); }
static inline int is_hud(int i, int j) { return dp.zb && dp.zb[(size_t)j * dp.W + i] < 0; }

/* copie de l'image (lue par le flou et les gouttes pendant qu'on peint dessus) et image moitié (moyenne de 2 x 2
 * pixels ; bit 24 : il y a de l'interface dans le bloc) où le flou prend ses échantillons */
static void copy_part(int t, int N) {
    int W = dp.W, hw = W / 2, j0, j1; band(t, N, &j0, &j1);
    j0 &= ~1; j1 = t == N - 1 ? dp.H : (j1 & ~1);
    if (dp.zmerge) zb_rows(j0, j1);                  /* profondeur des mêmes lignes dans le même passage */
    memcpy(dp.src + (size_t)j0 * W, dp.fb + (size_t)j0 * W, (size_t)(j1 - j0) * W * 4);
    for (int j = j0; j + 1 < j1; j += 2) {
        const u32 *a = dp.src + (size_t)j * W, *b = a + W;
        const float *za = dp.zb ? dp.zb + (size_t)j * W : 0, *zb2 = za ? za + W : 0;
        u32 *o = dp.half + (size_t)(j / 2) * hw;
        for (int i = 0; i < hw; i++) {
            u32 p = a[2 * i], q = a[2 * i + 1], r = b[2 * i], s = b[2 * i + 1];
            u32 rb = ((p & 0xff00ff) + (q & 0xff00ff) + (r & 0xff00ff) + (s & 0xff00ff) + 0x20002) >> 2 & 0xff00ff;
            u32 g = ((p & 0xff00) + (q & 0xff00) + (r & 0xff00) + (s & 0xff00) + 0x200) >> 2 & 0xff00;
            u32 hud = za && (za[2 * i] < 0 || za[2 * i + 1] < 0 || zb2[2 * i] < 0 || zb2[2 * i + 1] < 0);
            o[i] = rb | g | hud << 24;
        }
    }
}

/* flou radial (depuis le point de fuite) et vignettage ; l'interface reste nette. Par bloc de 2 x 2 pixels : direction,
 * longueur et échantillons (dans l'image moitié, déjà adoucie) sont communs au bloc ; chaque pixel garde sa propre
 * couleur au centre du mélange, donc le détail reste au pixel près. */
static void blur_part(int t, int N) {
    int W = dp.W, H = dp.H, hw = W / 2, hh = H / 2, HB = (H + 1) / 2, j0 = HB * t / N, j1 = HB * (t + 1) / N;
    float cx = W * 0.5f, cy = H * 0.5f, rmax = sqrtf(cx * cx + cy * cy), k = dp.rb / rmax;
    float vk = dp.vig * 1.6f * 0.25f, icx2 = 1 / (cx * cx), icy2 = 1 / (cy * cy);
    float lmin2 = 0.25f * dp.S * dp.S;                   /* flou plus court qu'un demi-pixel d'origine : invisible, sauté */
    const u32 *s = dp.src, *hb = dp.half; const float *zb = dp.zb;
    for (int bj = j0; bj < j1; bj++) {
        float yc = bj * 2 + 1.0f, dy = dp.fy - yc, ey2 = (yc - cy) * (yc - cy) * icy2;
        int ya = bj * 2, yb = ya + 1 < H ? ya + 1 : ya;
        for (int bi = 0; bi < (W + 1) / 2; bi++) {
            float xc = bi * 2 + 1.0f, dx = dp.fx - xc, d2 = dx * dx + dy * dy;
            float rr = (xc - cx) * (xc - cx) * icx2 + ey2, vg = 1 - vk * rr * rr;
            float L2 = k * k * d2 * d2;                  /* longueur du flou au carré (nulle au point de fuite) */
            int br = 0, bg = 0, bb = 0, wt = 0;
            if (L2 > lmin2) {
                int n1 = L2 > 9.0f * dp.S * dp.S ? 3 : 2;    /* 3 ou 2 échantillons en plus du pixel */
                float sc = k * sqrtf(d2) / n1 * 0.5f, sx = dx * sc, sy = dy * sc;   /* pas dans l'image moitié */
                for (int q = 1; q <= n1; q++) {
                    int x = (int)(bi + 0.5f + sx * q), y = (int)(bj + 0.5f + sy * q);
                    if ((unsigned)x >= (unsigned)hw || (unsigned)y >= (unsigned)hh) break;
                    u32 v = hb[(size_t)y * hw + x];
                    if (v >> 24) continue;               /* pas d'interface étalée dans la scène */
                    int w = (n1 + 1 - q) * 2;                /* 6 4 2 ou 4 2 (le pixel : 8) */
                    br += (v >> 16 & 255) * w; bg += (v >> 8 & 255) * w; bb += (v & 255) * w; wt += w;
                }
            }
            if (!wt && vg >= 0.999f) continue;
            float iw = vg / (8 + wt);
            for (int y = ya; y <= yb; y++) for (int x = bi * 2; x <= bi * 2 + 1 && x < W; x++) {
                size_t p = (size_t)y * W + x;
                if (zb && zb[p] < 0) continue;
                u32 c = s[p];
                dp.fb[p] = (u32)(((c >> 16 & 255) * 8 + br) * iw) << 16 | (u32)(((c >> 8 & 255) * 8 + bg) * iw) << 8 | (u32)(((c & 255) * 8 + bb) * iw);
            }
        }
    }
}

static void seg_part(int t, int N) {
    int W = dp.W;
    const float *zb = P_(DBG) != 2 ? dp.zb : 0;
    for (int s = 0; s < nseg; s++) {                       /* lignes réparties une à une : les gros flocons flous ne chargent pas un seul cœur */
        const Seg *e = &seg[s];
        /* rayon utile : au-delà, le profil (1 - d²)² donne moins d'un demi-niveau sur 255 (traînées pâles : bien plus petites) */
        float dl = fminf(1, fmaxf(0.05f, 1 - sqrtf(0.002f / e->a))), re = e->r * sqrtf(dl);
        int y0 = (int)floorf(fminf(e->y0, e->y1) - re), y1 = (int)ceilf(fmaxf(e->y0, e->y1) + re);
        if (y0 < e->by0) y0 = e->by0;
        if (y1 > e->by1) y1 = e->by1;
        int ya = y0 + ((t - y0) % N + N) % N, yb = y1;
        if (ya > yb) continue;
        float ax = e->x1 - e->x0, ay = e->y1 - e->y0, l2 = ax * ax + ay * ay, il2 = l2 > 1e-6f ? 1 / l2 : 0, ir = 1 / e->r, ir2 = ir * ir;
        float iay = fabsf(ay) > 1e-4f ? 1 / ay : 0;
        for (int j = ya; j <= yb; j += N) {
            u32 *o = dp.fb + (size_t)j * W;
            float py = j + 0.5f - e->y0;
            /* plage de x de la capsule sur cette ligne : points du segment à moins de r en y, élargis de r */
            int xa = (int)floorf(fminf(e->x0, e->x1) - re), xb = (int)ceilf(fmaxf(e->x0, e->x1) + re);
            if (xa < e->bx0) xa = e->bx0;
            if (xb > e->bx1) xb = e->bx1;
            if (iay) {
                float u0 = (py - re) * iay, u1 = (py + re) * iay;
                if (u0 > u1) { float tmp = u0; u0 = u1; u1 = tmp; }
                u0 = u0 < 0 ? 0 : u0; u1 = u1 > 1 ? 1 : u1;
                if (u0 > u1) continue;
                float xa0 = e->x0 + ax * u0, xa1 = e->x0 + ax * u1;
                int a = (int)floorf(fminf(xa0, xa1) - re), b = (int)ceilf(fmaxf(xa0, xa1) + re);
                if (a > xa) xa = a;
                if (b < xb) xb = b;
            }
            for (int i = xa; i <= xb; i++) {
                float px = i + 0.5f - e->x0, u = (px * ax + py * ay) * il2;
                u = u < 0 ? 0 : u > 1 ? 1 : u;
                float qx = px - ax * u, qy = py - ay * u, d2 = (qx * qx + qy * qy) * ir2;
                if (d2 >= dl) continue;
                float a = e->a * (1 - d2) * (1 - d2);
                if (e->tp) a *= 0.4f + 0.6f * u;           /* plus vif à la tête de la traînée */
                if (zb) {                                  /* caché derrière le décor, adouci près des surfaces */
                    float zd = zb[(size_t)j * W + i];
                    if (zd < 0) continue;
                    float f = (zd - (e->z0 + (e->z1 - e->z0) * u)) * (1.0f / 25);   /* 25 unités de fondu */
                    if (f <= 0) continue;
                    if (f < 1) a *= f;
                }
                u32 c = o[i];
                float r = (float)(c >> 16 & 255), gg = (float)(c >> 8 & 255), b = (float)(c & 255);
                float cr = e->cr, cg = e->cg, cb = e->cb;
                if (e->sd > 0) {                           /* bouffée : dessus éclairé, dessous à l'ombre (bleutée) */
                    float l = clampf(0.5f - 0.6f * qy * ir, 0, 1), m = e->sd * (1 - l);
                    cr -= 62 * m; cg -= 52 * m; cb -= 34 * m;
                }
                r += (cr - r) * a; gg += (cg - gg) * a; b += (cb - b) * a;
                o[i] = (u32)r << 16 | (u32)gg << 8 | (u32)b;
            }
        }
    }
}

/* traînée d'une particule : positions entre (a - obturateur) et a, coupée au plan proche */
static void add_seg(const Pt *f, float al, float shut, float rad, float alpha, float cr, float cg, float cb, float shade, float zn) {   /* zn : plan proche */
    if (nseg >= NSEG || alpha < 0.004f) return;
    float S = (float)dp.S;
    float u0 = al - shut, u1 = al;
    float A[3], B[3];
    for (int a = 0; a < 3; a++) { A[a] = f->q[a] + (f->p[a] - f->q[a]) * u0; B[a] = f->q[a] + (f->p[a] - f->q[a]) * u1; }
    if (A[2] < zn && B[2] < zn) return;
    if (A[2] < zn) { float s = (zn - B[2]) / (A[2] - B[2]); for (int a = 0; a < 3; a++) A[a] = B[a] + (A[a] - B[a]) * s; }
    if (B[2] < zn) { float s = (zn - A[2]) / (B[2] - A[2]); for (int a = 0; a < 3; a++) B[a] = A[a] + (B[a] - A[a]) * s; }
    float h = st.h * S;
    Seg *e = &seg[nseg];
    e->x0 = dp.px0 + h * A[0] / A[2]; e->y0 = dp.py0 + h * A[1] / A[2];
    e->x1 = dp.px0 + h * B[0] / B[2]; e->y1 = dp.py0 + h * B[1] / B[2];
    e->z0 = A[2]; e->z1 = B[2];
    float z = B[2], rp = h * rad / z, rc = P_(COC) * S / 4 * fabsf(1 - st.zf / z) * 0.5f;
    rc = fminf(rc, 34 * S / 4);                          /* flou de mise au point borné : un flocon tout près reste une tache douce */
    float r = sqrtf(rp * rp + rc * rc + 0.36f);
    float cov = (rp * rp + 0.5f) / (r * r);              /* lumière étalée par le flou */
    float L = sqrtf((e->x1 - e->x0) * (e->x1 - e->x0) + (e->y1 - e->y0) * (e->y1 - e->y0));
    float a = alpha * fminf(1, cov) * powf(2 * r / (2 * r + L), P_(LS));
    float rcap = 90 * S / 4;                             /* au-delà de 90 pixels en x4 : très pâle et très coûteux */
    a *= 1 - sstep(rcap * 0.6f, rcap, r);
    if (a < 0.004f || r > rcap) return;
    e->r = r + 0.7f; e->a = fminf(a, 0.95f);
    e->cr = cr; e->cg = cg; e->cb = cb; e->sd = shade; e->tp = L > 3 * r;
    e->bx0 = (int)floorf(fminf(e->x0, e->x1) - e->r); e->bx1 = (int)ceilf(fmaxf(e->x0, e->x1) + e->r);
    e->by0 = (int)floorf(fminf(e->y0, e->y1) - e->r); e->by1 = (int)ceilf(fmaxf(e->y0, e->y1) + e->r);
    if (e->bx1 < 0 || e->by1 < 0 || e->bx0 >= dp.W || e->by0 >= dp.H) return;
    if (e->bx0 < 0) e->bx0 = 0;
    if (e->by0 < 0) e->by0 = 0;
    if (e->bx1 >= dp.W) e->bx1 = dp.W - 1;
    if (e->by1 >= dp.H) e->by1 = dp.H - 1;
    nseg++;
}

/* goutte (ou flocon qui fond) sur l'objectif. L'objectif est au point sur la piste : la goutte est floue, son bord
 * irrégulier ; elle agit comme une petite loupe (image du voisinage agrandie, à l'endroit, floue, un peu plus claire),
 * bord sombre du côté du ciel et clair du côté opposé, un reflet. Au début c'est un flocon : étoile blanche laiteuse
 * (6 branches) qui fond en goutte. */
static void draw_drop(const Drop *d, int t, int N) {   /* lignes j avec j % N == t */
    int W = dp.W, H = dp.H;
    float R = d->r * H, cx = d->x * W, cy = d->y * H, ph = d->age / d->life;
    float frost = 1 - sstep(0.0f, 0.4f, ph), fade = 1 - sstep(0.55f, 1.0f, ph);
    R *= 0.8f + 0.25f * sstep(0, 0.4f, ph);               /* le flocon fond et s'étale un peu */
    float Rb = R * 1.25f;                                 /* bord irrégulier : jusqu'à +25 % */
    int x0 = (int)(cx - Rb - 1), x1 = (int)(cx + Rb + 1), y0 = (int)(cy - Rb - 1), y1 = (int)(cy + Rb + 1);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= W) x1 = W - 1;
    if (y1 >= H) y1 = H - 1;
    y0 += ((t - y0) % N + N) % N;
    float bl = (R * 0.4f + dp.S) * 0.5f;                  /* flou de la réfraction (pixels de l'image moitié) */
    int hw = W / 2, hh = H / 2;
    for (int j = y0; j <= y1; j += N) for (int i = x0; i <= x1; i++) {
        float ex = (i + 0.5f - cx) / R, ey = (j + 0.5f - cy) / R, d2 = ex * ex + ey * ey;
        if (d2 >= 1.6f) continue;
        float th = atan2f(ey, ex);
        float rad = 1 + 0.10f * sinf(3 * th + d->p[0]) + 0.06f * sinf(5 * th + d->p[1]) + 0.05f * sinf(2 * th + d->p2);
        float rn = sqrtf(d2) / rad;                       /* rayon ramené au bord irrégulier */
        if (rn >= 1) continue;
        if (is_hud(i, j)) continue;
        size_t k = (size_t)j * W + i;
        float edge = 1 - sstep(0.78f, 1.0f, rn);         /* bord flou */
        /* loupe : le centre agrandit le voisinage (x2), le bord le resserre */
        float m = R * (0.7f + 0.3f * rn * rn);
        float sx = cx + ex * m, sy = cy + ey * m;
        float r = 0, gg = 0, b = 0;
        /* 13 points sur deux couronnes dans l'image moitié (déjà adoucie) : la goutte n'est pas au point */
        static const float ox[13] = { 0, .5f, -.5f, .25f, -.25f, .25f, -.25f, 0, 0, .87f, -.87f, .87f, -.87f },
                           oy[13] = { 0, 0, 0, .43f, .43f, -.43f, -.43f, 1, -1, .5f, .5f, -.5f, -.5f };
        for (int q = 0; q < 13; q++) {
            int x = (int)(sx * 0.5f + ox[q] * bl), y = (int)(sy * 0.5f + oy[q] * bl);
            x = x < 0 ? 0 : x >= hw ? hw - 1 : x; y = y < 0 ? 0 : y >= hh ? hh - 1 : y;
            u32 e = dp.half[(size_t)y * hw + x]; r += e >> 16 & 255; gg += e >> 8 & 255; b += e & 255;
        }
        r *= 1.08f / 13; gg *= 1.08f / 13; b *= 1.09f / 13;   /* l'eau diffuse un peu de lumière */
        /* bord : sombre en haut à gauche (il renvoie le sol), clair en bas à droite (il concentre le ciel) */
        float ring = sstep(0.6f, 0.93f, rn) * (1 - sstep(0.93f, 1.0f, rn)), side = (ex + ey) * 0.7f / (sqrtf(d2) + 1e-3f);
        float dk = ring * (0.06f - 0.06f * side), lt = ring * fmaxf(0, side) * 0.3f;
        r = r * (1 - dk) + (255 - r) * lt; gg = gg * (1 - dk) + (255 - gg) * lt; b = b * (1 - dk) + (255 - b) * lt;
        float hl = expf(-((ex + 0.32f) * (ex + 0.32f) + (ey + 0.38f) * (ey + 0.38f)) * 60);   /* petit reflet */
        r += (255 - r) * hl * 0.25f; gg += (255 - gg) * hl * 0.25f; b += (255 - b) * hl * 0.25f;
        /* flocon qui fond : étoile laiteuse à 6 branches, puis voile qui s'éclaircit */
        if (frost > 0) {
            float star = 0.55f + 0.45f * fabsf(cosf(3 * (th - d->p[2])));
            float fr = frost * (0.8f - 0.45f * rn) * (rn < star ? 1 : sstep(star + 0.25f, star, rn));
            r += (238 - r) * fr; gg += (243 - gg) * fr; b += (250 - b) * fr;
        }
        u32 c = dp.fb[k];
        float a = edge * fade * 0.85f;
        float R0 = (float)(c >> 16 & 255), G0 = (float)(c >> 8 & 255), B0 = (float)(c & 255);
        R0 += (r - R0) * a; G0 += (gg - G0) * a; B0 += (b - B0) * a;
        dp.fb[k] = (u32)clampf(R0, 0, 255) << 16 | (u32)clampf(G0, 0, 255) << 8 | (u32)clampf(B0, 0, 255);
    }
}

static void drop_part(int t, int N) { for (int i = 0; i < NDROP; i++) if (drop[i].on) draw_drop(&drop[i], t, N); }

static void mark(int x, int y, u32 col) {
    for (int a = -6; a <= 6; a++) {
        if (x + a >= 0 && x + a < dp.W && y >= 0 && y < dp.H) dp.fb[(size_t)y * dp.W + x + a] = col;
        if (y + a >= 0 && y + a < dp.H && x >= 0 && x < dp.W) dp.fb[(size_t)(y + a) * dp.W + x] = col;
    }
}

/* VIT_PROF=1 : temps par image ; VIT_PROF=2 : tout sur un seul cœur (coût total, moins sensible à la charge de la
 * machine que le temps sur 15 cœurs) */
static void par(void (*f)(int, int)) { if (prof == 2) f(0, 1); else gpu_parallel(f); }

void vit_post(u32 *fb, const u16 *buf, int S, int X, int Y, int W, int H) {
    static int pn; static double PT[5][32];   /* mesure (VIT_PROF) : total, profondeur et copie, flou, traînées, gouttes */
    if (prof < 0) { const char *e = getenv("VIT_PROF"); prof = e ? atoi(e) : 0; }
    double t0 = prof ? now_ms() : 0;
    tune();
    if (!st.on || !vit_course || S < 2 || H > 4096 || W > 4096 || P->frames - st.vbl > 12) return;
    float k = st.k;
    int ndrop = 0; for (int i = 0; i < NDROP; i++) ndrop += drop[i].on;
    dp.fb = fb; dp.S = S; dp.X = X; dp.Y = Y; dp.W = W; dp.H = H; dp.st = 1024 * S; dp.wrap = X + W > dp.st;
    dp.g = fx_info(buf, S);
    for (int j = 0; j < H; j++) drow[j] = (size_t)((Y + j) % (512 * S)) * dp.st;
    /* profondeur compacte (une lecture du tampon d'informations par pixel, partagée par le flou, les traînées, les gouttes) */
    static float *zb; static size_t zcap; size_t npx = (size_t)W * H;
    static u32 *src; static size_t cap;
    dp.rb = P_(RB) * k * k; dp.vig = P_(VIG) * k;
    int needsrc = dp.rb > 0.002f || dp.vig > 0.01f || ndrop;   /* copie de l'image (flou radial, gouttes) */
    if (needsrc && npx > cap) { free(src); src = malloc(npx * 5); cap = src ? npx : 0; }   /* image + image moitié */
    if (needsrc && !src) return;
    dp.zb = 0; dp.zmerge = 0;
    if (dp.g) {
        if (npx > zcap) { free(zb); zb = malloc(npx * 4); zcap = zb ? npx : 0; }
        dp.zb = zb; dp.zmerge = zb && needsrc;
    }
    if (needsrc) { dp.src = src; dp.half = src + npx; par(copy_part); }
    else if (dp.zb) par(zb_part);
    if (prof) PT[1][pn] = now_ms() - t0;
    float al = clampf(vit_alpha, 0, 1);
    /* point de fuite : la direction du mouvement à l'écran */
    float h = st.h * S;
    /* centre de la projection : décalage du dessin (ramené au tampon affiché) + décalage du GTE */
    {
        int ox, oy, w0 = W / S, h0 = H / S; gpu_draw_offset(&ox, &oy);
        st.dw = (float)w0; st.dh = (float)h0;
        dp.px0 = ((float)((((ox - X / S) % w0) + w0) % w0) + st.ofx) * S;
        dp.py0 = ((float)((((oy - Y / S) % h0) + h0) % h0) + st.ofy) * S;
        if (dbg >= 0) fprintf(stderr, "post %u : off=(%d %d) X,Y=(%d %d) %dx%d ofs GTE=(%.1f %.1f) h=%.0f -> centre (%.0f %.0f) rider=%d rc=(%.0f %.0f %.0f) lo=(%.0f %.0f %.0f) hi=(%.0f %.0f %.0f)\n", P->frames, ox, oy, X, Y, W, H, st.ofx, st.ofy, st.h, dp.px0, dp.py0,
            cams[cc].rider, cams[cc].rc[0], cams[cc].rc[1], cams[cc].rc[2], cams[cc].rlo[0], cams[cc].rlo[1], cams[cc].rlo[2], cams[cc].rhi[0], cams[cc].rhi[1], cams[cc].rhi[2]);
    }
    if (mv.v[2] > 100) { dp.fx = dp.px0 + h * mv.v[0] / mv.v[2]; dp.fy = dp.py0 + h * mv.v[1] / mv.v[2]; }
    else { dp.fx = W * 0.5f; dp.fy = H * 0.5f; }
    dp.fx = clampf(dp.fx, W * 0.2f, W * 0.8f); dp.fy = clampf(dp.fy, H * 0.2f, H * 0.8f);
    double t1 = prof ? now_ms() : 0;
    if (dp.rb > 0.002f || dp.vig > 0.01f) par(blur_part);
    if (prof) PT[2][pn] = now_ms() - t1;
    /* traînées */
    nseg = 0;
    float shut = P_(SH) / (mv.dv ? mv.dv : 2);
    float dens = P_(AMIN) + (1 - P_(AMIN)) * k;
    int nair = (int)fminf(P_(NAIR), NAIRM);
    for (int i = 0; i < nair; i++) {
        const Pt *f = &air[i];
        float vis = sstep(dens, dens - 0.08f, f->rank) * sstep(0, 0.35f, f->age);
        if (vis <= 0) continue;
        add_seg(f, al, shut, f->r, P_(FA) * f->a * vis, 246, 249, 255, 0, 35);   /* un flocon plus près que 35 a déjà frôlé la caméra (et coûterait un disque énorme) */
    }
    int nsa = nseg;
    for (int i = 0; i < NSPR; i++) {
        const Pt *f = &spr[i]; if (!f->kind) continue;
        float ph = f->age / f->life, vis = sstep(0, 0.08f, ph) * (1 - sstep(0.35f, 1.0f, ph));
        add_seg(f, al, shut, f->r, P_(SPA) * f->a * vis, 250, 252, 255, 1, 10);
    }
    if (dbg >= 0) {
        int na = 0, ns = 0; for (int i = 0; i < NSPR; i++) ns += spr[i].kind != 0;
        for (int i = 0; i < nair; i++) na += air[i].p[2] > 10;
        fprintf(stderr, "post %u : %d traînées, air %d, poudreuse %d, k=%.2f, gouttes %d, info %s\n", P->frames, nseg, na, ns, k, ndrop, dp.g ? "oui" : "non");
        for (int i = 0; i < 6 && i < nseg; i++) fprintf(stderr, "  seg (%.0f %.0f)-(%.0f %.0f) z %.0f r %.1f a %.3f\n", seg[i].x0, seg[i].y0, seg[i].x1, seg[i].y1, seg[i].z1, seg[i].r, seg[i].a);
    }
    if (prof == 3) {   /* surface couverte par les traînées (pixels) : flocons, poudreuse */
        double A[2] = { 0, 0 };
        for (int i = 0; i < nseg; i++) { float L = hypotf(seg[i].x1 - seg[i].x0, seg[i].y1 - seg[i].y0); A[i >= nsa] += 3.14f * seg[i].r * seg[i].r + 2 * seg[i].r * L; }
        fprintf(stderr, "surface %u : flocons %d %.0f px, poudreuse %d %.0f px\n", P->frames, nsa, A[0], nseg - nsa, A[1]);
    }
    double t2 = prof ? now_ms() : 0;
    if (nseg) par(seg_part);
    double t3 = prof ? now_ms() : 0;
    if (ndrop) par(drop_part);
    if (prof) { PT[3][pn] = t3 - t2; PT[4][pn] = now_ms() - t3; }
    if (P_(DBG) == 1) {
        mark((int)dp.fx, (int)dp.fy, 0xff0000);
        if (st.rider && st.feet[2] > 10) mark((int)(dp.px0 + h * st.feet[0] / st.feet[2]), (int)(dp.py0 + h * st.feet[1] / st.feet[2]), 0x00ff00);
        float sd[3] = { st.feet[0] + st.side[0] * 55, st.feet[1] + st.side[1] * 55, st.feet[2] + st.side[2] * 55 };
        if (st.rider && sd[2] > 10) mark((int)(dp.px0 + h * sd[0] / sd[2]), (int)(dp.py0 + h * sd[1] / sd[2]), 0x0000ff);
    }
    if (prof) {   /* minimum et médiane sur 24 images : le minimum approche le coût sur une machine au repos */
        PT[0][pn] = now_ms() - t0;
        if (++pn >= 24) {
            double m[5][2];
            for (int q = 0; q < 5; q++) { qsort(PT[q], pn, sizeof(double), cmpd); m[q][0] = PT[q][0]; m[q][1] = PT[q][pn / 2]; }
            fprintf(stderr, "vitesse : %.2f ms par image, médiane %.2f (profondeur et copie %.2f/%.2f, flou %.2f/%.2f, traînées %.2f/%.2f, gouttes %.2f/%.2f ; %d traînées)\n",
                m[0][0], m[0][1], m[1][0], m[1][1], m[2][0], m[2][1], m[3][0], m[3][1], m[4][0], m[4][1], nseg);
            pn = 0;
        }
    }
}

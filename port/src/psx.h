/* Cool Boarders 2 natif : état de la machine (processeur R3000A, mémoire, matériel).
 * Aucune donnée du jeu ici : le BIOS et le disque sont lus depuis les fichiers du joueur au lancement. */
#ifndef PSX_H
#define PSX_H
#include <stdint.h>
#include <stddef.h>

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef uint64_t u64;
typedef int8_t s8; typedef int16_t s16; typedef int32_t s32; typedef int64_t s64;

#define RAM_SIZE   (2 * 1024 * 1024)
#define BIOS_SIZE  (512 * 1024)
#define CPU_HZ     33868800
#define FRAME_CYCLES (CPU_HZ / 50)          /* PAL */
#define LINES_PER_FRAME 314
#define LINE_CYCLES (FRAME_CYCLES / LINES_PER_FRAME)

/* ---- processeur */
typedef struct {
    u32 r[32], hi, lo, pc, next_pc, cur_pc;
    u32 cop0[32];
    int in_delay, branch_taken;
    u32 load_reg, load_val;                 /* chargement retardé (1 instruction) */
    u64 cycles;
} Cpu;

enum { C0_BADV = 8, C0_SR = 12, C0_CAUSE = 13, C0_EPC = 14, C0_PRID = 15 };
enum { EXC_INT = 0, EXC_ADEL = 4, EXC_ADES = 5, EXC_SYS = 8, EXC_BP = 9, EXC_RI = 10, EXC_COPU = 11, EXC_OV = 12 };

/* ---- GTE */
typedef struct { u32 d[32], c[32]; } Gte;

/* ---- interruptions */
enum { IRQ_VBLANK = 0, IRQ_GPU = 1, IRQ_CDROM = 2, IRQ_DMA = 3, IRQ_TMR0 = 4, IRQ_TMR1 = 5, IRQ_TMR2 = 6, IRQ_SIO0 = 7, IRQ_SPU = 9 };

typedef struct Psx Psx;
struct Psx {
    Cpu cpu; Gte gte;
    u8 ram[RAM_SIZE];
    u8 bios[BIOS_SIZE];
    u8 scratch[1024];
    u32 i_stat, i_mask;
    u32 mem_ctrl[9], ram_size, cache_ctrl;
    /* DMA */
    u32 dma_madr[7], dma_bcr[7], dma_chcr[7], dpcr, dicr;
    /* timers */
    struct { u32 count, mode, target; u64 last; } tmr[3];
    u64 frame_start; int line; u64 next_line;
    int frame_done; u32 frames;
    /* sortie de debug */
    int trace;
};

extern Psx *P;

/* bus */
u32 mem_read32(u32 a); u16 mem_read16(u32 a); u8 mem_read8(u32 a);
void mem_write32(u32 a, u32 v); void mem_write16(u32 a, u16 v); void mem_write8(u32 a, u8 v);

/* processeur */
void cpu_reset(void);
void cpu_step(void);                 /* une instruction (interpréteur) */
#define RC_MAXB 64                   /* longueur maximale d'un bloc */
void cpu_block_interp(void);         /* un bloc (interpréteur) */
void cpu_block(void);                /* un bloc : code recompilé s'il existe, sinon interpréteur (recomp.c) */
int  rc_is_branch(u32 op); int rc_is_term(u32 op);
const u32 *rc_code_ptr(u32 a);
extern int cpu_exc_taken;
extern int rc_atomic;                /* pas d'interruption (vérification des fonctions lisibles) */
u32  rc_io_read(u32 a, int size); void rc_io_write(u32 a, u32 v, int size);   /* matériel, notable/rejouable (game.c) */
int  game_try(u32 pc);
void rc_dma_note(u32 a, u32 v);      /* écriture d'un DMA en RAM, notée pendant une vérification (game.c) */
extern int rc_io_mode;
static inline void dma_w32(u32 a, u32 v) { *(u32 *)(P->ram + (a & 0x1ffffc)) = v; if (rc_io_mode == 1) rc_dma_note(a, v); }               /* fonction lisible à cette adresse (game.c) */
void cpu_exception(int code, int bd_override);
void irq_raise(int n);
int  cpu_irq_pending(void);

/* GTE */
void gte_command(u32 op);
u32  gte_read_data(int r); void gte_write_data(int r, u32 v);
u32  gte_read_ctrl(int r); void gte_write_ctrl(int r, u32 v);

/* matériel */
void hw_reset(void);
u32  io_read(u32 a, int size); void io_write(u32 a, u32 v, int size);
void hw_tick(void);                  /* avance les événements jusqu'à cpu.cycles */
extern int hw_hz, hw_vbl_line;       /* 50 / 288 (PAL) ou 60 / 240 (NTSC) */
void hw_set_ntsc(int on);

/* GPU */
void gpu_reset(void);
void gpu_gp0(u32 v); void gpu_gp1(u32 v);
u32  gpu_read(void); u32 gpu_stat(void);
void gpu_dma(u32 madr, u32 bcr, u32 chcr);
extern u16 *gpu_vram;                /* 1024 x 512 */
extern u16 *gpu_hvram;               /* (1024 x 512) x gpu_scale², NULL en x1 : affichage seulement */
extern int gpu_scale;
void gpu_set_scale(int s);
int  gte_precise(u32 sxy, float *x, float *y, float *z, u32 *id);   /* position exacte et profondeur d'un sommet projeté */
typedef struct { float x, y, z; u32 id; float vx, vy; s16 m[3]; } GteCand;   /* vx, vy, z : espace de la caméra ; m : modèle */
extern float gte_hproj;
int  gte_precise_all(u32 sxy, GteCand *out);   /* les (au plus 8) sommets projetés récemment sur ce pixel, le plus récent d'abord */
extern u32 gte_prec_lookups, gte_prec_hits;
extern int gpu_subpixel, gpu_perspective, gpu_hdtex, gpu_hd2d;
extern u32 gpu_flips;
extern int gpu_interp, gpu_interp_display;               /* interpolation des images : enregistrer chaque image du jeu */
extern u16 *gpu_ivram;               /* image interpolée (même format que gpu_hvram) */
int  gpu_interp_info(u32 *shown, u32 *dt);
int  gpu_interp_render(double alpha, int *dx, int *dy);
void gpu_hv_refresh(void);            /* avant de lire gpu_hvram : la refaire si elle est périmée (mode fluide) */
/* aperçu « sans / avec » du menu (apercu.c) : dernière image redessinée telle quelle dans gpu_ivram à l'échelle S
 * (1 à 4), réglages globaux du moment + mode simulé (bits RR_*) ; what : primitives dont la boîte (pixels d'origine,
 * relatifs au coin dx, dy) est rendue dans box[4] ; alpha : 1 telle quelle, 0,5 à mi-chemin de l'image précédente ;
 * renvoie 0 : aucune image, sinon bit 0 : faite, bit 1 : boîte trouvée, bit 2 : glissement fait (alpha < 1) */
extern int gpu_record;               /* 1 : enregistrer la dernière image même sans interpolation */
enum { RR_SNAP = 1, RR_PRECISE = 2, RR_NOPERSP = 4, RR_PERSP = 8, RR_NOSNOW = 16, RR_SNOW = 32 };
enum { RR_WHAT_NONE, RR_WHAT_HDTEX, RR_WHAT_HD2D, RR_WHAT_CIEL, RR_WHAT_SNOW, RR_WHAT_3D, RR_WHAT_ARB, RR_WHAT_TISSU };
int  gpu_rerender(int S, int mode, int what, double alpha, int *dx, int *dy, int box[4]);
void gte_vsrc(int reg, u32 addr);   /* lwc2 : adresse d'où vient un sommet du GTE */
extern u32 gte_rtp_known, gte_rtp_total;
extern int cpu_cyc;
void gpu_flush(void);                /* dessine le lot en attente dans la mémoire agrandie */
void gpu_display_rect(int *x, int *y, int *w, int *h, int *is24);
void gpu_draw_offset(int *x, int *y);   /* décalage du dessin (commande E5) */
void gpu_vblank(void);

/* CD-ROM */
int  cd_open(const char *path);         /* .chd, .cue (un ou plusieurs .bin), .bin seul, .iso (cdrom.c) */
const char *cd_disc_kind(void);       /* format de l'image ouverte, pour le journal */
const char *cd_disc_info(void);       /* ce qui lui manque (musique, son des films), "" si rien */
void cd_print_toc(void *file);         /* --toc : FILE * */
void cd_reset(void);
u8   cd_read(int reg); void cd_write(int reg, u8 v);
void cd_dma(u32 madr, u32 bcr);
void cd_tick(void);
int  cd_read_sector_user(u32 lba, u8 *out2048);
int  iso_find(const char *name, u32 *lba, u32 *size);
extern char cd_licence;              /* région rendue par GetID : 'E' (Europe), 'A' (Amérique), 'I' (Japon) */
/* musiques d'un autre disque (version.c) : pistes audio lues sur ce disque à la place de celles du jeu */
int  cd_music_open(const char *path);                 /* 1 si le disque s'ouvre */
void cd_music_close(void);
void cd_music_map(const u8 *map);                    /* map[piste du jeu] = piste de l'autre disque (0 : la sienne) */
void cd_music_enable(int on);                        /* prend effet tout de suite, même en pleine lecture */
int  cd_music_ready(void);                           /* un disque de musiques est ouvert */
int  cd_image_boot(const char *path, char *exe, int n);   /* nom de l'exe de démarrage d'une image (SYSTEM.CNF) */

/* SIO0 (manettes) */
void sio_reset(void);
u32  sio_read(u32 a, int size); void sio_write(u32 a, u32 v, int size);
void sio_tick(void);
extern volatile u16 pad_buttons;     /* actif à 1 : bits de la manette PS (SELECT=0 .. SQUARE=15) */

/* SPU (pour l'instant : registres seulement) */
void spu_reset(void);
u16  spu_read(u32 a); void spu_write(u32 a, u16 v);
void spu_dma(u32 madr, u32 bcr, u32 chcr);

/* sauvegarde rapide (etat.c) : chaque module passe son état à io (écrit, ou relu quand load est vrai) ; seulement
 * l'état de la machine émulée, pas les caches d'affichage (refaits après un chargement) */
typedef void (*StIo)(void *p, size_t n);
void cpu_state(StIo io); void hw_state(StIo io); void gte_state(StIo io, int load);
void gpu_state(StIo io, int load); void cd_state(StIo io); void spu_state(StIo io, int load);
void mdec_state(StIo io, int load); void sio_state(StIo io);
int  etat_sauver(const char *path, u32 meta);           /* 1 si écrit */
int  etat_charger(const char *path, u32 *meta);         /* 1 si chargé ; 0 : machine inchangée (etat_erreur dit pourquoi) */
extern const char *etat_erreur;

/* événements planifiés (cycles absolus) */
void sched_add(int id, u64 at);
enum { EV_CD = 0, EV_SIO = 1, EV_COUNT };
extern u64 sched_at[EV_COUNT];

#endif

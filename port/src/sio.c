/* SIO0 : manette numérique et carte mémoire en port 1 (fichier .mcd de 128 Ko à côté de l'exe). */
#include "psx.h"
#include <stdio.h>
#include <string.h>

volatile u16 pad_buttons;

static u16 ctrl, mode, baud;
static u8 rx, rx_full;
static int irq_flag, ack_pending;

/* échange en cours : 0 rien, 1 manette, 2 carte ; idx = octet de l'échange */
static int dev, idx;

/* ------------------------------------------------------------------ carte mémoire */
static u8 card[128 * 1024];               /* la carte vue par le jeu */
static u8 card_real[128 * 1024];          /* celle du joueur (le fichier .mcd) */
static u8 card_virt[1024];                /* secteurs de la vue qui ne viennent pas du joueur (planche perso) : jamais écrits */
static char card_path[700];
static u8 card_flag = 0x08;               /* bit 3 : carte neuve (pas encore écrite depuis la mise en route) */
static u8 card_cmd, card_msb, card_lsb, card_chk, card_prev, card_buf[128];

static void card_format(void) {
    memset(card, 0, sizeof card);
    for (int f = 0; f < 64; f++) {
        u8 *p = card + f * 128;
        if (f == 0 || f == 63) { p[0] = 'M'; p[1] = 'C'; }
        else if (f < 16) { p[0] = 0xa0; p[8] = p[9] = 0xff; }
        else if (f < 36) { p[0] = p[1] = p[2] = p[3] = 0xff; p[8] = p[9] = 0xff; }
        else continue;
        u8 x = 0; for (int i = 0; i < 127; i++) x ^= p[i]; p[127] = x;
    }
}

void card_open(const char *path) {
    snprintf(card_path, sizeof card_path, "%s", path);
    FILE *f = fopen(path, "rb");
    if (f && fread(card, 1, sizeof card, f) == sizeof card) { fclose(f); memcpy(card_real, card, sizeof card); return; }
    if (f) fclose(f);
    card_format(); memcpy(card_real, card, sizeof card);
    f = fopen(path, "wb"); if (f) { fwrite(card, 1, sizeof card, f); fclose(f); }
}

/* planche perso (custom.c) : la carte du joueur (0 : pas de carte), et la carte montrée au jeu (0 : celle du joueur).
 * Les secteurs de la vue qui diffèrent de la carte du joueur restent en mémoire : si le jeu les réécrit, la vue change,
 * pas le fichier ; les autres écritures (sauvegardes du jeu) vont dans la carte du joueur comme d'habitude. */
u8 *card_player(void) { return card_path[0] ? card_real : 0; }
void card_view(const u8 *view) {
    memcpy(card, view ? view : card_real, sizeof card);
    for (int s = 0; s < 1024; s++) card_virt[s] = view && memcmp(card + s * 128, card_real + s * 128, 128) != 0;
}

static void card_save_sector(u32 s) {
    if (!card_path[0] || card_virt[s]) return;
    memcpy(card_real + s * 128, card + s * 128, 128);
    FILE *f = fopen(card_path, "r+b"); if (!f) return;
    fseek(f, (long)s * 128, SEEK_SET); fwrite(card + s * 128, 1, 128, f); fclose(f);
}

/* renvoie l'octet reçu ; *ack = la carte répond (sauf au dernier octet) */
static u8 card_exchange(u8 tx, int *ack) {
    *ack = 1;
    u32 sec = (u32)card_msb << 8 | card_lsb;
    switch (idx++) {
    case 0: return 0xff;                                       /* 81h reçu */
    case 1: card_cmd = tx; if (P->trace) fprintf(stderr, "[carte %u] %c\n", P->frames, tx >= 32 && tx < 127 ? tx : '?'); if (tx != 'R' && tx != 'W' && tx != 'S') { *ack = 0; dev = 0; } return card_flag;
    case 2: return 0x5a;
    case 3: return 0x5d;
    }
    if (card_cmd == 'S') {
        static const u8 id[6] = { 0x5c, 0x5d, 0x04, 0x00, 0x00, 0x80 };
        int k = idx - 5; if (k >= 5) { *ack = 0; dev = 0; } return k < 6 ? id[k] : 0xff;
    }
    int k = idx - 1;                                           /* k = numéro de l'octet qu'on vient de recevoir (4 = MSB) */
    if (card_cmd == 'R') {
        if (k == 4) { card_msb = tx; return 0x00; }
        if (k == 5) { card_lsb = tx; if (P->trace) fprintf(stderr, "[carte] lecture secteur %u\n", (u32)card_msb << 8 | tx); return card_msb; }
        if (k == 6) return 0x5c;
        if (k == 7) return 0x5d;
        if (k == 8) { card_chk = card_msb ^ card_lsb; if (sec > 0x3ff) { *ack = 0; dev = 0; return 0xff; } return card_msb; }
        if (k == 9) return card_lsb;
        if (k >= 10 && k < 138) { u8 b = card[sec * 128 + (k - 10)]; card_chk ^= b; return b; }
        if (k == 138) return card_chk;
        *ack = 0; dev = 0; return 0x47;
    }
    /* écriture */
    if (k == 4) { card_msb = tx; card_prev = tx; return 0x00; }
    if (k == 5) { card_lsb = tx; card_chk = card_msb ^ tx; u8 r = card_prev; card_prev = tx; return r; }
    if (k >= 6 && k < 134) { card_buf[k - 6] = tx; card_chk ^= tx; u8 r = card_prev; card_prev = tx; return r; }
    if (k == 134) { u8 r = card_prev; card_prev = tx; card_chk ^= tx; return r; }   /* tx = somme de contrôle (xor : 0 si juste) */
    if (k == 135) return 0x5c;
    if (k == 136) return 0x5d;
    *ack = 0; dev = 0;
    if (sec > 0x3ff) return 0xff;
    if (card_chk != 0) return 0x4e;
    memcpy(card + sec * 128, card_buf, 128); card_save_sector(sec); card_flag = 0x00;
    if (P->trace) fprintf(stderr, "[carte] écriture secteur %u\n", sec);
    return 0x47;
}

/* ------------------------------------------------------------------ manette */
static u8 pad_exchange(u8 tx, int *ack) {
    u16 b = (u16)~pad_buttons;
    *ack = 1;
    switch (idx++) {
    case 0: return 0xff;
    case 1: return 0x41;
    case 2: return 0x5a;
    case 3: return (u8)b;
    default: *ack = 0; dev = 0; (void)tx; return (u8)(b >> 8);
    }
}

void sio_reset(void) { ctrl = mode = 0; baud = 0x88; rx = 0xff; rx_full = 0; dev = 0; idx = 0; irq_flag = 0; ack_pending = 0; }

void sio_tick(void) {
    if (ack_pending) {
        ack_pending = 0;
        if (ctrl & 0x1000) { irq_flag = 1; irq_raise(IRQ_SIO0); }
    }
}

u32 sio_read(u32 a, int size) {
    (void)size;
    switch (a & 0xf) {
    case 0x0: { u8 v = rx; rx_full = 0; rx = 0xff; return v | 0xffffff00u; }
    case 0x4: return 1 | (rx_full ? 2 : 0) | 4 | (irq_flag ? 0x200 : 0);
    case 0x8: return mode;
    case 0xa: return ctrl;
    case 0xe: return baud;
    }
    return 0;
}

void sio_write(u32 a, u32 v, int size) {
    (void)size;
    switch (a & 0xf) {
    case 0x0: {
        u8 tx = (u8)v; int ack = 0;
        if (!(ctrl & 2) || (ctrl & 0x2000)) { rx = 0xff; rx_full = 1; break; }     /* rien de branché en port 2 */
        if (dev == 0 && idx == 0) {
            if (tx == 0x01) dev = 1; else if (tx == 0x81 && card_path[0]) dev = 2; else { rx = 0xff; rx_full = 1; idx = 99; break; }
        }
        if (dev == 1) rx = pad_exchange(tx, &ack);
        else if (dev == 2) rx = card_exchange(tx, &ack);
        else rx = 0xff;
        rx_full = 1;
        if (ack) { ack_pending = 1; sched_add(EV_SIO, P->cpu.cycles + 1500); }
        break;
    }
    case 0x8: mode = (u16)v; break;
    case 0xa:
        ctrl = (u16)v;
        if (v & 0x40) { sio_reset(); break; }
        if (v & 0x10) irq_flag = 0;
        if (!(v & 2)) { idx = 0; dev = 0; }
        break;
    case 0xe: baud = (u16)v; break;
    }
}

/* sauvegarde rapide : échange en cours avec la manette ou la carte. Le contenu de la carte mémoire n'en fait pas
 * partie : recharger un état ne remet pas une carte plus ancienne à la place de celle du joueur. */
void sio_state(StIo io) {
    io(&ctrl, sizeof ctrl); io(&mode, sizeof mode); io(&baud, sizeof baud); io(&rx, sizeof rx); io(&rx_full, sizeof rx_full);
    io(&irq_flag, sizeof irq_flag); io(&ack_pending, sizeof ack_pending); io(&dev, sizeof dev); io(&idx, sizeof idx);
    io(&card_flag, sizeof card_flag); io(&card_cmd, sizeof card_cmd); io(&card_msb, sizeof card_msb); io(&card_lsb, sizeof card_lsb);
    io(&card_chk, sizeof card_chk); io(&card_prev, sizeof card_prev); io(card_buf, sizeof card_buf);
}

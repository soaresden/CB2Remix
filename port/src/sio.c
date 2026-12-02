/* SIO0 : manette numérique en port 1 (pas encore de carte mémoire : aucune réponse). */
#include "psx.h"

volatile u16 pad_buttons;

static u16 ctrl, mode, baud;
static u8 rx, rx_full;
static int idx, irq_flag, ack_pending;
static u8 tx_pending;

void sio_reset(void) { ctrl = mode = 0; baud = 0x88; rx = 0xff; rx_full = 0; idx = 0; irq_flag = 0; ack_pending = 0; }

static u8 pad_exchange(u8 tx, int *ack) {
    int port2 = (ctrl >> 13) & 1;
    *ack = 0;
    if (port2) return 0xff;
    u16 b = (u16)~pad_buttons;
    switch (idx) {
    case 0: if (tx == 0x01) { *ack = 1; idx = 1; } else idx = 99; return 0xff;
    case 1: *ack = 1; idx = 2; return 0x41;
    case 2: *ack = 1; idx = 3; return 0x5a;
    case 3: *ack = 1; idx = 4; return (u8)b;
    case 4: idx = 99; return (u8)(b >> 8);
    default: return 0xff;
    }
}

void sio_tick(void) {
    if (ack_pending) {
        ack_pending = 0;
        if (ctrl & 0x1000) { irq_flag = 1; irq_raise(IRQ_SIO0); }
    }
}

u32 sio_read(u32 a, int size) {
    switch (a & 0xf) {
    case 0x0: { u8 v = rx; rx_full = 0; rx = 0xff; (void)size; return v | 0xffffff00u; }
    case 0x4: return 1 | (rx_full ? 2 : 0) | 4 | (irq_flag ? 0x200 : 0);
    case 0x8: return mode;
    case 0xa: return ctrl;
    case 0xe: return baud;
    }
    return 0;
}

void sio_write(u32 a, u32 v, int size) {
    (void)size; (void)tx_pending;
    switch (a & 0xf) {
    case 0x0: {
        if (!(ctrl & 2)) { rx = 0xff; rx_full = 1; break; }
        int ack; rx = pad_exchange((u8)v, &ack); rx_full = 1;
        if (ack) { ack_pending = 1; sched_add(EV_SIO, P->cpu.cycles + 1500); }
        break;
    }
    case 0x8: mode = (u16)v; break;
    case 0xa:
        ctrl = (u16)v;
        if (v & 0x40) { sio_reset(); break; }
        if (v & 0x10) irq_flag = 0;
        if (!(v & 2)) idx = 0;
        break;
    case 0xe: baud = (u16)v; break;
    }
}

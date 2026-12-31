/*
 * airpods fix for the ipod nano 7g on 1.1.2 (39A10023). three ram patches, no apps:
 *
 *  1. rtp timestamps count samples (+128 per sbc frame), not milliseconds
 *  2. the bluetooth device id stops saying "apple usb device". airpods go quiet on that id
 *  3. headphones with remote volume get set to START_VOLUME when they connect.
 *     built with CURVE, they follow the ipod's volume instead
 *
 * loaded once per boot from /Library/resident.hbapp by the NanoApps firmware.
 * each patch only happens if the stock bytes match, and it's all gone after a reboot.
 *
 * patch 1 is from Merquice/NanoBtFix, the hook points for 2 and 3 were found by
 * danfragoso/n7airpods, the loader contract is from nfzerox/NanoApps. all MIT, see LICENSE.
 */
#include <stdint.h>

#define ACTION_SLOT    0x087cbb6cu
#define RAW_SLOT       0x087cbb64u
#define TEMPLATE_SLOT  0x087ab8a4u
#define STOCK_ACTION   0x082ae8ddu
#define STOCK_RAW      0x081c4505u
#define STOCK_TEMPLATE 0x081e0a03u

#define RTP_ADDR 0x082b2bd6u
#define DI_ADDR  0x080f34c0u /* OI_DI_Register(record, handle) */

/* the id the airpods played fine with in testing */
#define NEW_VENDOR  0x1d6bu
#define NEW_PRODUCT 0x0246u
#define NEW_VERSION 0x0542u
#define SOURCE_USB  2u

#define RX_ADDR    0x080e3750u /* avrcp packet received (channel, packet, length) */
#define CMD_ADDR   0x080f0948u /* send avrcp command (peer, label, command) */
#define CHAN_STATE 0x080f2058u /* pointer to the l2cap channel table */
#define CHAN_SIZE  0x88u

#ifndef START_VOLUME
#define START_VOLUME 95u /* 0-127, so 75%. the ipod's own volume still applies on top */
#endif

static const uint8_t rtp_stock[28] = {
    0x01,0xee,0x10,0xca, 0x91,0xed,0x01,0x0a, 0xb8,0xee,0x40,0x0b,
    0xb8,0xee,0x41,0x1b, 0x08,0xee,0x01,0x0b, 0xbc,0xee,0xc0,0x0b,
    0x81,0xed,0x01,0x0a
};
/* ldr r0,[r1,#4]; add.w r0,r0,r12,lsl #7; str r0,[r1,#4]; nops */
static const uint8_t rtp_fixed[28] = {
    0x48,0x68, 0x00,0xeb,0xcc,0x10, 0x48,0x60,
    0x00,0xbf, 0x00,0xbf, 0x00,0xbf, 0x00,0xbf, 0x00,0xbf,
    0x00,0xbf, 0x00,0xbf, 0x00,0xbf, 0x00,0xbf, 0x00,0xbf
};
/* push.w {r4-fp,lr}; mov.w r7,#7 */
static const uint8_t di_stock[8] = { 0x2d,0xe9,0xf0,0x4f, 0x4f,0xf0,0x07,0x07 };

static const uint8_t rx_stock[8]  = { 0x38,0xb5,0x0d,0x46, 0x4f,0xf0,0x00,0x01 };
static const uint8_t cmd_stock[8] = { 0x03,0x4b,0x1b,0x69, 0x0b,0xb1,0x10,0xf0 };

typedef int (*action_fn)(void *, const char *, void *);
typedef int (*raw_fn)(void *, void *);
typedef void (*template_fn)(void *, void *, int, int);
typedef int (*di_fn)(volatile uint16_t *, void *);
typedef uint32_t (*rx_fn)(uint32_t, const uint8_t *, uint32_t);
typedef struct { uint8_t ctype, type, id, opcode; const uint8_t *body; uint16_t len; } cmd_t;
typedef uint32_t (*cmd_fn)(const uint8_t *, uint8_t *, const cmd_t *);

/* stock prologue, then a jump back into the function */
static uint32_t di_original[4], rx_original[4];

static void flush(uint32_t addr, uint32_t size)
{
    register uint32_t r12 __asm__("r12") = 7;
    register uint32_t r0 __asm__("r0") = addr;
    register uint32_t r1 __asm__("r1") = size;
    __asm__ volatile("dsb sy\n\tsvc #70\n\tdsb sy\n\tisb sy"
                     : "+r"(r12), "+r"(r0), "+r"(r1) : : "r2", "r3", "cc", "memory");
}

static uint32_t irq_off(void)
{
    register uint32_t r0 __asm__("r0") = 0;
    register uint32_t r12 __asm__("r12") = 0;
    __asm__ volatile("svc #70" : "+r"(r0), "+r"(r12) : : "r1", "r2", "r3", "cc", "memory");
    return r0;
}

static void irq_restore(uint32_t saved)
{
    register uint32_t r0 __asm__("r0") = saved;
    register uint32_t r12 __asm__("r12") = 1;
    __asm__ volatile("svc #70" : "+r"(r0), "+r"(r12) : : "r1", "r2", "r3", "cc", "memory");
}

static int same(uint32_t addr, const uint8_t *want, uint32_t n)
{
    const volatile uint8_t *p = (const volatile uint8_t *)addr;
    for (uint32_t i = 0; i < n; i++)
        if (p[i] != want[i]) return 0;
    return 1;
}

static void fix_timestamps(void)
{
    if (!same(RTP_ADDR, rtp_stock, sizeof rtp_stock)) return;
    uint32_t saved = irq_off();
    for (uint32_t i = 0; i < sizeof rtp_fixed; i++)
        ((volatile uint8_t *)RTP_ADDR)[i] = rtp_fixed[i];
    flush(RTP_ADDR & ~31u, 64);
    irq_restore(saved);
}

__attribute__((used, noinline))
static int di_hook(volatile uint16_t *rec, void *handle)
{
    /* only touch the exact record we know: apple, usb */
    if (rec && rec[0] == 0x05acu && rec[6] == SOURCE_USB) {
        rec[0] = NEW_VENDOR;
        rec[1] = NEW_PRODUCT;
        rec[2] = NEW_VERSION;
    }
    return ((di_fn)((uint32_t)di_original | 1u))(rec, handle);
}

static int in_ram(uint32_t p, uint32_t n)
{
    return p >= 0x08000000u && p < 0x0c000000u && n <= 0x0c000000u - p;
}

/* bluetooth address on the other end of an open remote control channel */
static int find_peer(uint32_t channel, uint8_t peer[6])
{
    uint32_t st = *(volatile uint32_t *)CHAN_STATE;
    if (!in_ram(st, 8) || (st & 3u)) return 0;
    uint32_t n = *(volatile uint16_t *)(st + 2), base = *(volatile uint32_t *)(st + 4);
    if (!n || n > 24u || !in_ram(base, n * CHAN_SIZE)) return 0;
    const volatile uint8_t *c = (const volatile uint8_t *)base;
    for (uint32_t i = 0; i < n; i++, c += CHAN_SIZE) {
        if (c[0] != 2 || (c[4] | c[5] << 8) != 0x17 || (uint32_t)(c[2] | c[3] << 8) != channel)
            continue;
        for (int j = 0; j < 6; j++) peer[j] = c[0x2e + j];
        return 1;
    }
    return 0;
}

/* is this the headphones listing the events they support, with volume (0x0d) in there? */
static int has_volume(const uint8_t *p, uint32_t n)
{
    if (!in_ram((uint32_t)p, n) || n < 15u) return 0;
    if ((p[0] & 15) != 2 || p[3] != 0x0c || p[6] != 0 || p[7] != 0x19 || p[8] != 0x58 ||
        p[9] != 0x10 || p[13] != 3 || p[14] > n - 15u) return 0;
    for (uint32_t i = 0; i < p[14]; i++)
        if (p[15 + i] == 0x0d) return 1;
    return 0;
}

#ifdef CURVE
__attribute__((always_inline))
static inline int send_volume(uint32_t channel, uint8_t volume)
{
    uint8_t peer[6];
    if (!find_peer(channel, peer)) return 0;
    uint8_t body[8], label = 0xff;
    volatile uint8_t *b = body; /* bluetooth sig id, SetAbsoluteVolume, 1 byte */
    b[0] = 0; b[1] = 0x19; b[2] = 0x58; b[3] = 0x50;
    b[4] = 0; b[5] = 0; b[6] = 1; b[7] = volume;
    cmd_t cmd = { 0, 9, 0, 0, body, sizeof body };
    ((cmd_fn)(CMD_ADDR | 1u))(peer, &label, &cmd);
    return 1;
}

/* curved version: the headphones' volume follows the ipod's volume, 20% * 5^x.
 * small steps at the bottom, big ones at the top. the ipod's own number isn't touched */
#define VOL_ADDR    0x081e47a8u /* volume manager set(manager, route, volume, ...) */
#define VOL_MANAGER 0x08812ce0u /* pointer to it */
#define VOL_VTABLE  0x087a04b0u
#define VOL_NOW     0x6cu
#define VOL_MAX     0x84u       /* vtable slot */
#define ROUTE_BT    5u
#define POST_ADDR   0x084173dcu /* run a function on the bluetooth task */

static const uint8_t vol_stock[8]  = { 0x2d,0xe9,0xf0,0x47, 0x04,0x46,0x00,0x20 };
static const uint8_t post_stock[8] = { 0x13,0x46,0x00,0x22, 0x03,0xf0,0xea,0xbe };
static const uint8_t curve[17] = {
    25, 28, 31, 34, 38, 42, 46, 51, 57, 63, 69, 77, 85, 94, 104, 115, 127
};

typedef int (*vol_fn)(void *, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);
typedef uint32_t (*post_fn)(void (*)(void *), void *, void *);

static uint32_t vol_original[4];
static volatile uint32_t vol_channel, vol_pending, vol_sent;

static uint8_t curved_volume(void)
{
    uint32_t m = *(volatile uint32_t *)VOL_MANAGER;
    if (!in_ram(m, VOL_NOW + 4u) || (m & 3u) || *(volatile uint32_t *)m != VOL_VTABLE)
        return START_VOLUME;
    uint32_t max = ((uint32_t (*)(void *))*(volatile uint32_t *)(VOL_VTABLE + VOL_MAX))((void *)m);
    uint32_t now = *(volatile uint32_t *)(m + VOL_NOW);
    if (!max || max > 0x10000u) return START_VOLUME;
    if (now >= max) return curve[16];
    uint32_t x = 0; /* now * 256 / max, this cpu has no divide */
    for (int i = 0; i < 8; i++) {
        now <<= 1;
        x <<= 1;
        if (now >= max) { now -= max; x |= 1u; }
    }
    uint32_t a = curve[x >> 4], b = curve[(x >> 4) + 1u];
    return (uint8_t)(a + (((b - a) * (x & 15u) + 8u) >> 4));
}

static void follow_volume(void *unused)
{
    (void)unused;
    __atomic_store_n(&vol_pending, 0u, __ATOMIC_SEQ_CST); /* clicks from here on post again */
    uint32_t channel = vol_channel, volume = curved_volume();
    if (!channel || vol_sent == volume) return;
    if (send_volume(channel, (uint8_t)volume)) vol_sent = volume;
    else vol_channel = 0; /* they left */
}

__attribute__((used, noinline))
static int vol_hook(void *manager, uint32_t route, uint32_t volume, uint32_t a, uint32_t b, uint32_t c)
{
    int result = ((vol_fn)((uint32_t)vol_original | 1u))(manager, route, volume, a, b, c);
    if (route == ROUTE_BT && vol_channel &&
        !__atomic_exchange_n(&vol_pending, 1u, __ATOMIC_SEQ_CST) &&
        ((post_fn)(POST_ADDR | 1u))(follow_volume, 0, 0))
        __atomic_store_n(&vol_pending, 0u, __ATOMIC_SEQ_CST);
    return result;
}
#endif

/* that list shows up once per connection, so the volume gets set once per connection */
__attribute__((used, noinline))
static uint32_t rx_hook(uint32_t channel, const uint8_t *p, uint32_t n)
{
    int set = has_volume(p, n);
    uint32_t result = ((rx_fn)((uint32_t)rx_original | 1u))(channel, p, n);
#ifdef CURVE
    if (set) {
        uint32_t volume = curved_volume();
        if (send_volume(channel, (uint8_t)volume)) {
            vol_sent = volume;
            vol_channel = channel;
        }
    }
#else
    uint8_t peer[6];
    if (set && find_peer(channel, peer)) {
        uint8_t body[8], label = 0xff;
        volatile uint8_t *b = body; /* bluetooth sig id, SetAbsoluteVolume, 1 byte */
        b[0] = 0; b[1] = 0x19; b[2] = 0x58; b[3] = 0x50;
        b[4] = 0; b[5] = 0; b[6] = 1; b[7] = START_VOLUME;
        cmd_t cmd = { 0, 9, 0, 0, body, sizeof body };
        ((cmd_fn)(CMD_ADDR | 1u))(peer, &label, &cmd);
    }
#endif
    return result;
}

static void hook(uint32_t addr, const uint8_t *stock, uint32_t *original, uint32_t target)
{
    volatile uint32_t *fn = (volatile uint32_t *)addr;
    if (!same(addr, stock, 8)) return;
    original[0] = fn[0];
    original[1] = fn[1];
    original[2] = 0xf000f8dfu; /* ldr.w pc,[pc] */
    original[3] = (addr + 8u) | 1u;
    flush((uint32_t)original, 16);
    uint32_t saved = irq_off();
    fn[0] = 0xf000f8dfu;
    fn[1] = target | 1u;
    flush(addr, 8);
    irq_restore(saved);
}

/* the loader wants these three pointed into this file. they just pass through */
__attribute__((used, noinline))
static int action_hook(void *self, const char *name, void *msg)
{
    if (name) { /* the loader's own hello, stock doesnt know it */
        const char *p = name, *want = "NanoAppsInitialize";
        while (*want && *want == *p) { want++; p++; }
        if (!*want && !*p) return 1;
    }
    return ((action_fn)STOCK_ACTION)(self, name, msg);
}

__attribute__((used, noinline))
static int raw_hook(void *self, void *msg)
{
    return ((raw_fn)STOCK_RAW)(self, msg);
}

__attribute__((used, noinline))
static void template_hook(void *self, void *holder, int a, int b)
{
    ((template_fn)STOCK_TEMPLATE)(self, holder, a, b);
}

static void set_slot(uint32_t slot, uint32_t fn)
{
    *(volatile uint32_t *)slot = fn | 1u;
    flush(slot, 4);
}

__attribute__((used, noinline))
void payload_entry(void *base, uint32_t span, uint32_t version)
{
    (void)base; (void)span; (void)version;
    /* id first, bluetooth might be starting up right now */
    hook(DI_ADDR, di_stock, di_original, (uint32_t)&di_hook);
    fix_timestamps();
    if (same(CMD_ADDR, cmd_stock, sizeof cmd_stock))
        hook(RX_ADDR, rx_stock, rx_original, (uint32_t)&rx_hook);
#ifdef CURVE
    if (same(CMD_ADDR, cmd_stock, sizeof cmd_stock) && same(POST_ADDR, post_stock, sizeof post_stock))
        hook(VOL_ADDR, vol_stock, vol_original, (uint32_t)&vol_hook);
#endif
    set_slot(RAW_SLOT, (uint32_t)&raw_hook);
    set_slot(TEMPLATE_SLOT, (uint32_t)&template_hook);
    set_slot(ACTION_SLOT, (uint32_t)&action_hook);
}

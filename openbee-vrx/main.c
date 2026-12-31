/* Our own firmware for the SpeedyBee 5.8GHz VRX: tuning, signal strength, band scanner, screen and buttons.
 * Main chip: Artery AT32F415. No interrupts, no USB, internal 8 MHz clock.
 * The overlay chip is only told to pass video through. Our settings live in the unused
 * 4 KB between stock's program and stock's settings, so neither stock nor the bootloader is touched. */
#include <stdint.h>
#define REG(a) (*(volatile uint32_t *)(a))

#define CRM_CTRL   REG(0x40021000)
#define CRM_CFG    REG(0x40021004)
#define CRM_INT    REG(0x40021008)
#define CRM_APB2EN REG(0x40021018)
#define CRM_MISC1  REG(0x40021030)
#define IOMUX_7    REG(0x40010030)
#define WDT_CMD    REG(0x40003000)
#define SYSTICK_CTRL REG(0xE000E010)
#define CRM_APB1EN REG(0x4002101C)
#define TMR2_CTRL1 REG(0x40000000)
#define TMR2_SWEVT REG(0x40000014)
#define TMR2_CVAL  REG(0x40000024)
#define TMR2_DIV   REG(0x40000028)
#define TMR2_PR    REG(0x4000002C)
#define SCB_VTOR   REG(0xE000ED08)
#define SCB_AIRCR  REG(0xE000ED0C)

#define PA 0x40010800
#define PB 0x40010C00
#define CFGL(p) REG((p) + 0x00)
#define CFGH(p) REG((p) + 0x04)
#define SET(p)  REG((p) + 0x10)
#define CLR(p)  REG((p) + 0x14)

#define ADC_STS   REG(0x40012400)
#define ADC_CTRL2 REG(0x40012408)
#define ADC_SPT2  REG(0x40012410)
#define ADC_OSQ1  REG(0x4001242C)
#define ADC_OSQ3  REG(0x40012434)
#define ADC_ODT   REG(0x4001244C)

#define UART_STS  REG(0x40004400)          /* serial link to the second controller */
#define UART_DT   REG(0x40004404)
#define UART_BAUD REG(0x40004408)
#define UART_CTRL1 REG(0x4000440C)

#define FLASH_UNLOCK REG(0x40022004)
#define FLASH_STS    REG(0x4002200C)
#define FLASH_CTRL   REG(0x40022010)
#define FLASH_ADDR   REG(0x40022014)

/* ---------- startup ---------- */
extern uint32_t _stack, _data, _edata, _ldata, _bss, _ebss;
int main(void);

static void clock_init(void)
{
    CRM_CTRL |= 1;                          /* internal oscillator on */
    while (!(CRM_CTRL & 2)) {}
    CRM_CFG &= ~3u;                         /* run from it */
    while (CRM_CFG & 0xC) {}
    CRM_CFG = 0;
    CRM_CTRL &= 0xFEF2FFFF;                 /* PLL and crystal off, same as the stock startup */
    CRM_MISC1 = 0x100000;
    CRM_INT = 0x9F0000;
}

__attribute__((noreturn)) void reset(void)
{
    __asm volatile("cpsid i");
    SYSTICK_CTRL = 0;                       /* the bootloader may leave these running */
    for (int i = 0; i < 3; i++) {
        REG(0xE000E180 + 4 * i) = 0xFFFFFFFF;
        REG(0xE000E280 + 4 * i) = 0xFFFFFFFF;
    }
    SCB_VTOR = 0x08005000;
    clock_init();
    for (uint32_t *s = &_ldata, *d = &_data; d < &_edata;) *d++ = *s++;
    for (uint32_t *d = &_bss; d < &_ebss;) *d++ = 0;
    main();
    for (;;) {}
}

/* On a crash, restart instead of hanging. */
__attribute__((noreturn)) static void fault(void)
{
    SCB_AIRCR = 0x05FA0004;
    for (;;) {}
}

__attribute__((section(".vectors"), used))
static void *const vectors[92] = { &_stack, reset, [2 ... 6] = fault, [11 ... 12] = fault, [14 ... 91] = fault };

/* ---------- time: timer 2 counts milliseconds by itself, wrapping every 65 s ---------- */
static uint32_t now_ms;
static uint16_t last_tick;
static void time_init(void)
{
    CRM_APB1EN |= 1;
    TMR2_DIV = 8000 - 1;                    /* 8 MHz down to 1 kHz */
    TMR2_PR = 0xFFFF;
    TMR2_SWEVT = 1;                         /* load the divider now */
    TMR2_CTRL1 = 1;
}
static uint32_t millis(void)
{
    uint16_t t = (uint16_t)TMR2_CVAL;
    now_ms += (uint16_t)(t - last_tick);
    last_tick = t;
    return now_ms;
}
static void uart_poll(void);
static void delay_ms(uint32_t n) { uint32_t s = millis(); while (millis() - s <= n) uart_poll(); }

/* ---------- pins ---------- */
static void pins_init(void)
{
    CRM_APB2EN |= 1 | 1 << 2 | 1 << 3 | 1 << 9;     /* pin mux, port A, port B, ADC */
    /* JTAG off so PB3, PB4 and PA15 are usable. Unlike stock, SWD stays on for a debugger. */
    IOMUX_7 = (IOMUX_7 & ~(7u << 16)) | 2u << 16;

    /* Set levels before switching to outputs. Tuner and overlay lines rest high, as stock leaves them. */
    SET(PA) = 1 << 5 | 1 << 6 | 1 << 8 | 1 << 10 | 1u << 15;
    SET(PB) = 1 << 3 | 1 << 4 | 1 << 5;
    SET(PA) = 1 << 3;                               /* serial input pulled up */
    SET(PB) = 1 << 2;                               /* audio muted until tuned */
    CLR(PB) = 1 << 0;                               /* beeper off */

    /* 4 bits per pin: 0 analogue, 1 output, 8 input with pull, 9 serial output */
    CFGL(PA) = (CFGL(PA) & ~0xFFF0FF0Fu) | 0x81108900;          /* PA0 button, PA2/PA3 serial, PA5-7 overlay */
    CFGH(PA) = (CFGH(PA) & ~0xF0000F0Fu) | 0x10000101;          /* PA8, PA10, PA15 */
    CFGL(PB) = (CFGL(PB) & ~0x00FFFF0Fu) | 0x00111101;          /* PB0, PB2 mute, PB3, PB4, PB5 */
}

/* ---------- 5-way button: one analogue pin, one voltage per direction ---------- */
static void adc_init(void)
{
    ADC_SPT2 = 7;                           /* PA0: longest sample time */
    ADC_OSQ1 = 0;                           /* one conversion */
    ADC_OSQ3 = 0;                           /* channel 0 */
    ADC_CTRL2 = 0x001E0001;                 /* on, software trigger */
    delay_ms(1);
    ADC_CTRL2 |= 8;                         /* reset calibration, then calibrate */
    while (ADC_CTRL2 & 8) {}
    ADC_CTRL2 |= 4;
    while (ADC_CTRL2 & 4) {}
}

static uint32_t adc_read(void)
{
    ADC_CTRL2 |= 1u << 22;
    while (!(ADC_STS & 2)) {}
    return ADC_ODT & 0xFFF;
}

enum { NONE, PRESS, RIGHT, LEFT, UP, DOWN, HOLD };

static int decode(uint32_t v)               /* voltage windows from the stock firmware */
{
    if (v > 0x244 && v < 0x3DE) return PRESS;
    if (v > 0x4B0 && v < 0x578) return UP;
    if (v > 0x640 && v < 0x73A) return DOWN;
    if (v > 0x769 && v <= 0x830) return LEFT;
    if (v > 0x86A && v < 0x932) return RIGHT;
    return NONE;
}

/* Called often while drawing and sending the screen, so quick taps count. Samples every 5 ms. */
static int held, pressed;                   /* pressed keeps a new press until main() takes it */
static void scan_step(void);
static void poll(void)
{
    static int seen, same, long_done;
    static uint32_t since;
    static uint32_t next;
    if ((int32_t)(millis() - next) < 0) return;
    next = millis() + 5;
    int k = decode(adc_read());
    same = k == seen ? same + 1 : 0;
    seen = k;
    if (same >= 2 && k != held) {
        if (held == PRESS && !long_done) pressed = PRESS;       /* a short press counts when it is let go */
        held = k;
        since = millis();
        long_done = 0;
        if (k != NONE && k != PRESS) pressed = k;
    }
    if (held == PRESS && !long_done && millis() - since >= 700) { long_done = 1; pressed = HOLD; }
    scan_step();
}

/* ---------- second controller: ask it for the signal strength of both antennas ----------
 * It answers "+RSI" and two numbers. The port holds one byte, so uart_poll() is called at least every millisecond. */
static const char ask[] = "AT+RSI=?\n";
static char line[24];
static int line_len, ask_pos = sizeof ask - 1;
static int rssi[2];
static uint32_t rssi_time, ask_time;
static int rssi_ok;
static uint32_t rssi_count;                 /* goes up with every answer */

static void uart_init(void)
{
    CRM_APB1EN |= 1u << 17;
    UART_BAUD = 833;                        /* 9600 at 8 MHz */
    UART_CTRL1 = 1 << 13 | 1 << 3 | 1 << 2;
}

static void parse_line(void)
{
    int i = 0, v[2] = { 0, 0 };
    while (line[i] && !(line[i] == '+' && line[i + 1] == 'R' && line[i + 2] == 'S' && line[i + 3] == 'I')) i++;
    if (!line[i]) return;
    for (i += 4; line[i] && (line[i] < '0' || line[i] > '9');) i++;
    for (int n = 0; n < 2; n++) {
        if (line[i] < '0' || line[i] > '9') return;
        while (line[i] >= '0' && line[i] <= '9' && v[n] < 1000) v[n] = v[n] * 10 + line[i++] - '0';
        if (n == 0 && line[i++] != ',') return;
    }
    for (int n = 0; n < 2; n++) rssi[n] = v[n] > 110 ? 0 : v[n] > 100 ? 100 : v[n];   /* above 110 is noise, as in stock */
    rssi_time = millis();
    rssi_ok = 1;
    rssi_count++;
}

static void uart_poll(void)
{
    uint32_t st = UART_STS;
    if (st & 1 << 5) {
        char c = (char)UART_DT;
        if (c == '\n') { line[line_len] = 0; line_len = 0; parse_line(); }
        else if (line_len < (int)sizeof line - 1) line[line_len++] = c;
        else line_len = 0;
    }
    if (st & 1 << 7 && ask[ask_pos]) UART_DT = (uint8_t)ask[ask_pos++];
}

static void rssi_update(void)
{
    if (millis() - ask_time >= 200) { ask_time = millis(); ask_pos = 0; }
    if (rssi_ok && millis() - rssi_time > 1000) rssi_ok = 0;
}

/* ---------- 5.8 GHz tuner: PB3 select, PB5 clock, PA15 data, lowest bit first ---------- */
static const uint16_t mhz[6][8] = {
    { 5865, 5845, 5825, 5805, 5785, 5765, 5745, 5725 },     /* A */
    { 5733, 5752, 5771, 5790, 5809, 5828, 5847, 5866 },     /* B */
    { 5705, 5685, 5665, 5645, 5885, 5905, 5925, 5945 },     /* E */
    { 5740, 5760, 5780, 5800, 5820, 5840, 5860, 5880 },     /* F */
    { 5658, 5695, 5732, 5769, 5806, 5843, 5880, 5917 },     /* R */
    { 5362, 5399, 5436, 5473, 5510, 5547, 5584, 5621 },     /* L */
};
static const char bands[] = "ABEFRL";
static int audio = 1;
static uint32_t mute_start;
static int muting;
#define TWAIT for (volatile int d = 0; d < 2; d++) {}

static void tune(uint32_t f)
{
    SET(PB) = 1 << 2;                       /* mute while the tuner settles */
    muting = 1; mute_start = millis();
    uint32_t n = (f - 479) / 2;             /* the tuner counts 2 MHz steps above 479 MHz */
    uint32_t bits = 1 | 1 << 4 | ((n / 32) << 7 | n % 32) << 5;     /* register 1, write, value */
    CLR(PB) = 1 << 3;
    for (int i = 0; i < 25; i++, bits >>= 1) {
        CLR(PB) = 1 << 5;
        if (bits & 1) SET(PA) = 1u << 15; else CLR(PA) = 1u << 15;
        TWAIT SET(PB) = 1 << 5; TWAIT
    }
    CLR(PB) = 1 << 5; CLR(PA) = 1u << 15; TWAIT
    SET(PB) = 1 << 3;                       /* the tuner acts on this edge */
}

static void audio_update(void)
{
    if (muting && millis() - mute_start >= 500) muting = 0;
    if (muting || !audio) SET(PB) = 1 << 2; else CLR(PB) = 1 << 2;
}

/* ---------- band scanner: step the tuner through the band and ask for the signal at each stop ---------- */
#define POINTS 62
#define SCAN_START 5340                     /* 10 MHz steps, 5340 to 5950 */
static uint8_t level[POINTS];
static int scanning, scan_at, sweeps, scan_waiting;
static uint32_t scan_time, scan_count;

static void scan_begin(void)
{
    for (int i = 0; i < POINTS; i++) level[i] = 0;
    scan_at = 0; sweeps = 0; scan_waiting = 0;
    tune(SCAN_START);
    scan_time = millis();
    scanning = 1;
}

static void scan_step(void)                 /* called every 5 ms or so */
{
    if (!scanning) return;
    uint32_t t = millis() - scan_time;
    if (!scan_waiting) {
        if (t < 25) return;                 /* let the tuner settle; stock allows 20 ms */
        line_len = 0;
        scan_count = rssi_count;
        ask_pos = 0;
        scan_waiting = 1;
        scan_time = millis();
        return;
    }
    if (rssi_count == scan_count) {
        if (t > 100) scan_waiting = 0;      /* no answer: ask again */
        return;
    }
    level[scan_at] = (uint8_t)(rssi[0] > rssi[1] ? rssi[0] : rssi[1]);
    if (++scan_at == POINTS) { scan_at = 0; sweeps++; }
    tune(SCAN_START + 10 * (uint32_t)scan_at);
    scan_time = millis();
    scan_waiting = 0;
}

/* Channel (band * 8 + number) nearest the strongest signal, or -1 if nothing stands out. */
static int strongest(void)
{
    static const uint8_t prefer[6] = { 2, 3, 4, 1, 0, 5 };      /* near ties go to R, then F, then A */
    int top = 0, sum = 0;
    for (int i = 0; i < POINTS; i++) { sum += level[i]; if (level[i] > level[top]) top = i; }
    if (level[top] < sum / POINTS + 15) return -1;
    /* A close transmitter maxes out the scale and gives a flat top, so take the middle of the hump:
     * halfway between where the graph rises past three quarters of the peak and where it falls below again. */
    int cut = level[top] * 3 / 4, from = top, to = top;
    while (from > 0 && level[from - 1] > cut) from--;
    while (to < POINTS - 1 && level[to + 1] > cut) to++;
    int left = SCAN_START + 10 * from, right = SCAN_START + 10 * to;
    if (from > 0) left -= 10 * (level[from] - cut) / (level[from] - level[from - 1]);
    if (to < POINTS - 1) right += 10 * (level[to] - cut) / (level[to] - level[to + 1]);
    int mean = (left + right) / 2;
    int best = 0, least = 10000;
    for (int c = 0; c < 48; c++) {
        int d = mhz[c / 8][c % 8] - mean;
        d = (d < 0 ? -d : d) + prefer[c / 8];
        if (d < least) { least = d; best = c; }
    }
    return best;
}

/* The next channel up or down in frequency. */
static int neighbour(int from, int dir)
{
    int f = mhz[from / 8][from % 8] * 48 + from, best = from, gap = 1 << 30;
    for (int c = 0; c < 48; c++) {
        int d = (mhz[c / 8][c % 8] * 48 + c - f) * dir;
        if (d > 0 && d < gap) { gap = d; best = c; }
    }
    return best;
}

/* ---------- overlay chip: PA10 select, PA5 clock, PA6 data, highest bit first ---------- */
static void osd_write(uint8_t reg, uint8_t val)
{
    uint32_t b = (uint32_t)reg << 8 | val;
    CLR(PA) = 1 << 5; CLR(PA) = 1 << 10; TWAIT
    for (int i = 15; i >= 0; i--) {
        if (b >> i & 1) SET(PA) = 1 << 6; else CLR(PA) = 1 << 6;
        TWAIT SET(PA) = 1 << 5; TWAIT CLR(PA) = 1 << 5;
    }
    TWAIT SET(PA) = 1 << 10;
}

/* ---------- OLED: 128x64, bit-banged I2C on PA8 (clock) and PB4 (data) ---------- */
#define WAIT  __asm volatile("nop\nnop\nnop\nnop")   /* half a microsecond, within the screen's limits */
#define SCL_H do { SET(PA) = 1 << 8; WAIT; } while (0)
#define SCL_L do { CLR(PA) = 1 << 8; WAIT; } while (0)
#define SDA_H do { SET(PB) = 1 << 4; WAIT; } while (0)
#define SDA_L do { CLR(PB) = 1 << 4; WAIT; } while (0)
static uint8_t fb[1024];

static void i2c_start(void) { SDA_H; SCL_H; SDA_L; SCL_L; }
static void i2c_stop(void)  { SDA_L; SCL_H; SDA_H; }
static void i2c_byte(uint8_t b)
{
    uart_poll();
    for (int i = 0; i < 8; i++, b <<= 1) {
        if (b & 0x80) { SDA_H; } else { SDA_L; }
        SCL_H; SCL_L;
    }
    SCL_H; SCL_L;                           /* acknowledge clock; ignored, as stock does */
}

static void oled_cmds(const uint8_t *c, int n)
{
    i2c_start(); i2c_byte(0x78); i2c_byte(0x00);
    while (n--) i2c_byte(*c++);
    i2c_stop();
}

static void oled_init(void)                 /* same settings as the stock firmware */
{
    static const uint8_t c[] = { 0xAE, 0x00, 0x10, 0x40, 0x81, 0xCF, 0xA1, 0xC8, 0xA6, 0xA8, 0x3F, 0xD3, 0x00,
        0xD5, 0x80, 0xD9, 0xF1, 0xDA, 0x12, 0xDB, 0x40, 0x20, 0x00, 0x8D, 0x14, 0xA4, 0xA6 };
    oled_cmds(c, sizeof c);
}

static void oled_show(void)
{
    static const uint8_t c[] = { 0x21, 0, 127, 0x22, 0, 7 };
    oled_cmds(c, sizeof c);
    i2c_start(); i2c_byte(0x78); i2c_byte(0x40);
    for (int i = 0; i < 1024; i++) { if (!(i & 31)) poll(); i2c_byte(fb[i]); }
    i2c_stop();
}

/* ---------- saved settings ----------
 * Two sectors, at 0x08018000 and 0x08018800. Stock's program ends below the first; its settings start after the second.
 * Each save goes in the next empty slot. When a sector is full, the other is erased and used, so the last good save
 * always survives a power cut. These functions take a sector and slot number, never an address, so they can't reach
 * the bootloader, the program or stock's settings. */
#define SLOTS 128                           /* 1 KB per sector: works with 1 KB and 2 KB sector chips */
struct slot { uint16_t seq, value, not_seq, not_value; };
static volatile struct slot *slot_at(int sector, int n)
{
    return (volatile struct slot *)(0x08018000u + ((uint32_t)sector & 1) * 0x800 + ((uint32_t)n & (SLOTS - 1)) * 8);
}
static int newest_sector, newest_slot = -1; /* -1: nothing saved */
static uint16_t newest_seq;

static int slot_good(volatile struct slot *p)
{
    return (uint16_t)~p->seq == p->not_seq && (uint16_t)~p->value == p->not_value;
}
static int slot_empty(volatile struct slot *p)
{
    return p->seq == 0xFFFF && p->value == 0xFFFF && p->not_seq == 0xFFFF && p->not_value == 0xFFFF;
}

static int load(void)                       /* the last saved value, or -1 */
{
    int value = -1;
    for (int s = 0; s < 2; s++) for (int n = 0; n < SLOTS; n++) {
        volatile struct slot *p = slot_at(s, n);
        if (!slot_good(p) || (value >= 0 && (int16_t)(p->seq - newest_seq) <= 0)) continue;
        newest_sector = s; newest_slot = n; newest_seq = p->seq; value = p->value;
    }
    return value;
}

static void flash_wait(void) { uint32_t t = millis(); while ((FLASH_STS & 1) && millis() - t < 500) {} }

static void slot_put(volatile uint16_t *to, uint16_t v)
{
    FLASH_CTRL = 1;                         /* program */
    *to = v;
    flash_wait();
    FLASH_CTRL = 0;
}

static int save(uint16_t value)             /* 1 if it reads back correctly */
{
    int s = newest_sector, n = newest_slot + 1;
    while (n < SLOTS && !slot_empty(slot_at(s, n))) n++;        /* skip a slot spoiled by a power cut */
    FLASH_UNLOCK = 0x45670123;
    FLASH_UNLOCK = 0xCDEF89AB;
    FLASH_STS = 0x34;                       /* clear old error flags */
    if (n == SLOTS) {
        s ^= 1; n = 0;
        FLASH_CTRL = 2;                     /* erase one sector */
        FLASH_ADDR = (uint32_t)slot_at(s, 0);
        FLASH_CTRL = 2 | 1 << 6;
        flash_wait();
        FLASH_CTRL = 0;
    }
    volatile struct slot *p = slot_at(s, n);
    uint16_t seq = newest_seq + 1;
    if (slot_empty(p)) {
        slot_put(&p->seq, seq); slot_put(&p->value, value);
        slot_put(&p->not_seq, (uint16_t)~seq); slot_put(&p->not_value, (uint16_t)~value);
    }
    FLASH_CTRL = 1 << 7;                    /* lock again */
    if (!slot_good(p) || p->seq != seq || p->value != value) return 0;
    newest_sector = s; newest_slot = n; newest_seq = seq;
    return 1;
}

/* ---------- drawing ---------- */
static void px(int x, int y, int on)
{
    if (x < 0 || x > 127 || y < 0 || y > 63) return;
    if (on) fb[y / 8 * 128 + x] |= 1 << (y & 7); else fb[y / 8 * 128 + x] &= ~(1 << (y & 7));
}
static void box(int x, int y, int w, int h, int on)
{
    for (int j = 0; j < h; j++) { poll(); uart_poll(); for (int i = 0; i < w; i++) px(x + i, y + j, on); }
}
static void frame(int x, int y, int w, int h) { box(x, y, w, h, 1); box(x + 1, y + 1, w - 2, h - 2, 0); }

/* 5x7 font, one byte per column, lowest bit at the top */
static const char glyphs[] = " .:-0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
static const uint8_t font[][5] = {
    {0,0,0,0,0},{0,0x60,0x60,0,0},{0,0x36,0x36,0,0},{8,8,8,8,8},
    {0x3E,0x51,0x49,0x45,0x3E},{0,0x42,0x7F,0x40,0},{0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4B,0x31},
    {0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x30},{1,0x71,9,5,3},
    {0x36,0x49,0x49,0x49,0x36},{6,0x49,0x49,0x29,0x1E},
    {0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},{0x7F,0x41,0x41,0x22,0x1C},
    {0x7F,0x49,0x49,0x49,0x41},{0x7F,9,9,9,1},{0x3E,0x41,0x49,0x49,0x7A},{0x7F,8,8,8,0x7F},{0,0x41,0x7F,0x41,0},
    {0x20,0x40,0x41,0x3F,1},{0x7F,8,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40},{0x7F,2,0x0C,2,0x7F},{0x7F,4,8,0x10,0x7F},
    {0x3E,0x41,0x41,0x41,0x3E},{0x7F,9,9,9,6},{0x3E,0x41,0x51,0x21,0x5E},{0x7F,9,0x19,0x29,0x46},{0x46,0x49,0x49,0x49,0x31},
    {1,1,0x7F,1,1},{0x3F,0x40,0x40,0x40,0x3F},{0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},{0x63,0x14,8,0x14,0x63},
    {7,8,0x70,8,7},{0x61,0x51,0x49,0x45,0x43},
};
static void text(int x, int y, const char *s, int scale)
{
    for (; *s; s++, x += 6 * scale) {
        int g = 0;
        while (glyphs[g] && glyphs[g] != *s) g++;
        if (!glyphs[g]) g = 0;
        for (int c = 0; c < 5; c++) for (int r = 0; r < 7; r++)
            if (font[g][c] >> r & 1) box(x + c * scale, y + r * scale, scale, scale, 1);
    }
}
static void number(int x, int y, uint32_t v, int digits, int scale)
{
    char b[11];
    b[digits] = 0;
    for (int i = digits - 1; i >= 0; i--, v /= 10) b[i] = '0' + v % 10;
    text(x, y, b, scale);
}

static void beep(void)                      /* a short chirp; always ends with the pin low */
{
    for (int i = 0; i < 60; i++) {
        uart_poll();
        SET(PB) = 1; for (volatile int d = 0; d < 100; d++) {}
        CLR(PB) = 1; for (volatile int d = 0; d < 100; d++) {}
    }
}

/* ---------- screens ---------- */
static void title(int x, const char *t)     /* text cut out of a white bar */
{
    box(0, 0, 128, 11, 1);
    for (int i = 0; t[i]; i++) {
        int g = 0;
        while (glyphs[g] && glyphs[g] != t[i]) g++;
        for (int c = 0; c < 5; c++) {
            uart_poll();
            for (int r = 0; r < 7; r++) if (font[g][c] >> r & 1) px(x + i * 6 + c, 2 + r, 0);
        }
    }
}

static void draw_main(int band, int ch, const char *note)
{
    title(22, "CUSTOM VRX 0.4");
    char name[3] = { bands[band], (char)('1' + ch), 0 };
    text(2, 14, name, 4);
    number(60, 15, mhz[band][ch], 4, 2);
    text(110, 22, "MHZ", 1);
    text(60, 34, note ? note : audio ? "AUDIO ON" : "AUDIO OFF", 1);
    for (int n = 0; n < 2; n++) {           /* one signal bar per antenna */
        int y = 46 + n * 10;
        text(0, y, n ? "L" : "U", 1);
        if (!rssi_ok) { text(12, y, "NO REPLY", 1); continue; }
        frame(9, y - 1, 96, 9);
        box(10, y, rssi[n] * 94 / 100, 7, 1);
        number(109, y, (uint32_t)rssi[n], 3, 1);
    }
}

static void draw_scan(int *pick, int follow)
{
    title(37, "BAND SCAN");
    int best = strongest();
    if (follow && sweeps && best >= 0) *pick = best;
    if (follow && !sweeps) text(4, 13, "SCANNING", 1);
    else if (follow && best < 0) text(4, 13, "NO SIGNAL", 1);
    else {
        char name[3] = { bands[*pick / 8], (char)('1' + *pick % 8), 0 };
        text(4, 13, name, 1);
        number(22, 13, mhz[*pick / 8][*pick % 8], 4, 1);
        if (follow) text(58, 13, "STRONGEST", 1);
        int x = 3 + (mhz[*pick / 8][*pick % 8] - SCAN_START) / 5;
        for (int y = 22; y < 55; y += 2) px(x, y, 1);           /* dotted line at the chosen channel */
    }
    for (int i = 0; i < POINTS; i++) {      /* one bar per stop, 32 pixels = 100 */
        int h = level[i] * 32 / 100;
        box(2 + i * 2, 55 - h, 2, h, 1);
    }
    box(2, 55, 124, 1, 1);
    box(2 + scan_at * 2, 54, 2, 3, 1);      /* where the sweep is now */
    number(4, 57, SCAN_START, 4, 1);
    number(100, 57, SCAN_START + 10 * (POINTS - 1), 4, 1);
}

/* ---------- the program ---------- */
int main(void)
{
    time_init();
    pins_init();
    delay_ms(100);                          /* let the screen power up */
    oled_init();
    adc_init();
    oled_show();                            /* clear it before turning it on */
    static const uint8_t on = 0xAF;
    oled_cmds(&on, 1);

    osd_write(0, 2);                        /* reset the overlay chip, then let video through untouched */
    delay_ms(50);
    osd_write(0, 0x20);
    uart_init();

    int band = 0, ch = 0;
    const volatile uint8_t *saved = (const volatile uint8_t *)0x08019000;   /* start on stock's last channel */
    if (saved[0] == 0xA5 && saved[1] < 8 && saved[2] < 6) { ch = saved[1]; band = saved[2]; }
    int was = load();                       /* our own saved settings win: 0x50 marks ours, then audio, then the channel */
    if (was >= 0 && was >> 8 == 0x50 && (was & 0x3F) < 48) { band = (was & 0x3F) / 8; ch = was & 7; audio = was >> 6 & 1; }
    tune(mhz[band][ch]);
    int saved_as = 0x5000 | audio << 6 | (band * 8 + ch);
    uint32_t changed = 0, note_time = 0;
    const char *note = 0;

    int pick = 0, follow = 1;               /* scanner: chosen channel, and whether it follows the strongest */
    for (;;) {
        WDT_CMD = 0xAAAA;                   /* harmless if the watchdog is off */
        int k = pressed;
        pressed = NONE;
        if (scanning) {
            if (k == RIGHT || k == LEFT) { pick = neighbour(pick, k == RIGHT ? 1 : -1); follow = 0; }
            if (k == UP) follow = 1;
            if (k == PRESS && (!follow || (sweeps && strongest() >= 0))) { band = pick / 8; ch = pick % 8; }
            if (k == PRESS || k == HOLD) { scanning = 0; rssi_ok = 0; tune(mhz[band][ch]); }
        } else {
            if (k == PRESS) audio = !audio;
            if (k == RIGHT) band = band == 5 ? 0 : band + 1;
            if (k == LEFT)  band = band == 0 ? 5 : band - 1;
            if (k == UP)    ch = ch == 7 ? 0 : ch + 1;
            if (k == DOWN)  ch = ch == 0 ? 7 : ch - 1;
            if (k == HOLD)  { pick = band * 8 + ch; follow = 1; scan_begin(); }
            else if (k != NONE && k != PRESS) tune(mhz[band][ch]);
        }
        if (k != NONE) { beep(); changed = millis(); }
        audio_update();
        int want = 0x5000 | audio << 6 | (band * 8 + ch);
        if (!scanning && want != saved_as && millis() - changed >= 2000) {      /* wait until the choice has settled */
            note = save((uint16_t)want) ? "SAVED" : "NOT SAVED";
            saved_as = want;                /* one try per change */
            note_time = millis();
        }
        if (note && millis() - note_time > 1500) note = 0;
        if (!scanning) rssi_update();
        for (int i = 0; i < 1024; i++) { if (!(i & 63)) uart_poll(); fb[i] = 0; }
        if (scanning) draw_scan(&pick, follow); else draw_main(band, ch, note);
        oled_show();
    }
}

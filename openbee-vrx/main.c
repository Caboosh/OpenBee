/* Our own firmware for the SpeedyBee 5.8GHz VRX: tuning, signal strength, band scanner, menu, goggle text.
 * Main chip: Artery AT32F415. No interrupts, no USB, internal 8 MHz clock.
 * Our settings live in the unused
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
#define IDR(p)  REG((p) + 0x08)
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

enum { NONE, PRESS, RIGHT, LEFT, UP, DOWN, HOLD, LONG };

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
static int held;
static int queue[4], queued;                /* new presses wait here until main() takes them, so fast taps aren't lost */
static void push(int k) { if (queued < 4) queue[queued++] = k; }
static int take(void)
{
    if (!queued) return NONE;
    int k = queue[0];
    queued--;
    for (int i = 0; i < queued; i++) queue[i] = queue[i + 1];
    return k;
}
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
        if (held == PRESS && !long_done) push(PRESS);       /* a short press counts when it is let go */
        held = k;
        since = millis();
        long_done = 0;
        if (k != NONE && k != PRESS) push(k);
    }
    if (held == PRESS && !long_done && millis() - since >= 700) { long_done = 1; push(HOLD); }
    if (held == PRESS && long_done == 1 && millis() - since >= 3000) { long_done = 2; push(LONG); }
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
static int audio = 1, locked, goggles;     /* goggles: text on a grey page, over the picture when there is one, or off */
enum { GREY, VIDEO, OFF };
static int live_bars;                       /* signal bars over the video on the home page: 0 off, 1 near the top, 2 near the bottom */
static int long_bars;                       /* 0 short, 1 most of the picture's width */
static uint32_t mute_start;
static int muting;
static uint32_t tuned_time;
static int standard, probe, probe_tries;    /* what the overlay chip said the picture is: 0 not known, 1 NTSC, 2 PAL */
#define TWAIT for (volatile int d = 0; d < 2; d++) {}

static void tune(uint32_t f)
{
    SET(PB) = 1 << 2;                       /* mute while the tuner settles */
    muting = 1; mute_start = tuned_time = millis();
    standard = 0; probe_tries = 0;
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

static uint8_t osd_read(uint8_t reg)        /* reg has its top bit set; PA7 carries the answer */
{
    uint8_t v = 0;
    CLR(PA) = 1 << 5; CLR(PA) = 1 << 10; TWAIT
    for (int i = 7; i >= 0; i--) {
        if (reg >> i & 1) SET(PA) = 1 << 6; else CLR(PA) = 1 << 6;
        TWAIT SET(PA) = 1 << 5; TWAIT CLR(PA) = 1 << 5;
    }
    CLR(PA) = 1 << 6;
    for (int i = 0; i < 8; i++) {
        TWAIT SET(PA) = 1 << 5; TWAIT
        v = (uint8_t)(v << 1 | (IDR(PA) >> 7 & 1));
        CLR(PA) = 1 << 5;
    }
    TWAIT SET(PA) = 1 << 10;
    return v;
}

/* Text in the goggles: 30 columns, and 13 rows that fit both picture standards (PAL has 16; only
 * the live bars use those). Pages are built in osd_want, and only cells that changed are sent. The codes are the ones stock sends, for the font already stored in the overlay chip. */
#define ROWS 16
#define COLS 30
static uint8_t osd_want[ROWS * COLS], osd_have[ROWS * COLS];
static int osd_known[ROWS * COLS / 32 + 1]; /* one bit per cell: what the chip holds is known */
static int osd_mode;                        /* what the goggles show */
enum { HIDDEN, PLAIN, LIVE };               /* video only, text on a blank page, text over the video */
static int osd_stay_plain;

static int best_rssi(void) { return !rssi_ok ? 0 : rssi[0] > rssi[1] ? rssi[0] : rssi[1]; }

static void osd_text(int row, int col, const char *t)
{
    for (; *t && col < COLS; t++, col++) {
        char c = *t;
        osd_want[row * COLS + col] = c >= '1' && c <= '9' ? c - '0' : c == '0' ? 0x0A : c >= 'A' && c <= 'Z' ? c - 'A' + 0x0B
            : c == '.' ? 0x41 : c == '-' ? 0x49 : c == '<' ? 0x4A : 0;
    }
}
static void osd_number(int row, int col, uint32_t v, int digits)
{
    char b[11];
    b[digits] = 0;
    for (int i = digits - 1; i >= 0; i--, v /= 10) b[i] = '0' + v % 10;
    osd_text(row, col, b);
}
static void osd_bars(int row)               /* both antennas, same bar pieces as stock */
{
    for (int n = 0; n < 2; n++, row++) {
        osd_text(row, 5, n ? "LOWER" : "UPPER");
        if (!rssi_ok) { osd_text(row, 11, "NO REPLY"); continue; }
        uint8_t *c = &osd_want[row * COLS + 11];
        *c++ = 0xED;
        for (int i = 0; i < 10; i++) *c++ = i * 10 + 5 <= rssi[n] ? 0xEE : 0xF2;
        *c = 0xF3;
        osd_number(row, 24, (uint32_t)rssi[n], 3);
    }
}

/* The live bars: two thin dashed lines, upper antenna above lower, with nothing behind them, so little of the picture is
 * covered. A dot marks where a full bar ends, and stays on its own when there is no signal. With no reading, nothing shows. */
static void osd_live_bars(void)
{
    int row = live_bars == 1 ? 1 : standard == 2 ? 13 : 10, cells = long_bars ? 25 : 8;
    if (!rssi_ok) return;
    for (int n = 0; n < 2; n++, row++) {
        osd_text(row, 2 + cells - 1, ".");
        for (int i = 0; i < cells; i++) if (rssi[n] * cells >= 100 * i + 50) osd_text(row, 2 + i, "-");
    }
}

static void osd_send(void)                  /* send the cells that differ */
{
    int high = -1;
    for (int i = 0; i < ROWS * COLS; i++) {
        if (!(i & 7)) { poll(); uart_poll(); }
        if (osd_known[i / 32] >> (i & 31) & 1 && osd_have[i] == osd_want[i]) continue;
        if (high != i >> 8) { high = i >> 8; osd_write(5, (uint8_t)high); }     /* the chip keeps this between cells */
        osd_write(6, (uint8_t)i); osd_write(7, osd_want[i]);
        osd_have[i] = osd_want[i];
        osd_known[i / 32] |= 1 << (i & 31);
        uart_poll();
    }
}

static void osd_reset(void)
{
    osd_write(0, 2);
    uint32_t t = millis();
    while (millis() - t < 10) { poll(); uart_poll(); }
}

/* Register 0 values are stock's: 0x20 video only, 0x38 blank page made by the chip, 0x28 over NTSC, 0x68 over PAL. */
static void osd_set(int mode)
{
    if (mode == osd_mode) return;
    osd_mode = mode;
    probe = 0;
    osd_reset();
    if (mode == HIDDEN) { osd_write(0, 0x20); return; }
    osd_write(2, 0x21);
    if (mode == LIVE && standard == 2) osd_write(3, 8);
    osd_write(4, 0x40);
    for (unsigned i = 0; i < sizeof osd_known / sizeof *osd_known; i++) osd_known[i] = 0;
    osd_send();                             /* fill in the page before turning it on */
    osd_write(0, mode == PLAIN ? 0x38 : standard == 2 ? 0x68 : 0x28);
}

/* visible: a menu or other page is open, and goggle text isn't off */
static void osd_update(int visible)
{
    static uint32_t probe_time, good_time, heard_time;
    uint32_t t = millis();
    if (best_rssi() >= 5) good_time = t;
    /* After half a minute of silence the next picture may come from another drone, so ask again what it is. Not sooner:
     * asking resets the chip and leaves it free to swap a weak picture for a plain page, which must not happen in flight. */
    if (!rssi_ok || best_rssi() >= 5) heard_time = t;
    if (t - heard_time > 30000) { standard = 0; probe_tries = 0; }
    if (!visible) osd_stay_plain = 0;
    int mode = visible ? PLAIN : HIDDEN;
    if (mode == PLAIN && goggles == VIDEO && standard && !osd_stay_plain && (osd_mode == LIVE ? t - good_time < 1000 : best_rssi() >= 20))
        mode = LIVE;
    if (mode == PLAIN) osd_stay_plain = 1;  /* don't jump back and forth while a page is open */
    /* The live bars stay on through a weak or lost signal. Register 0 then differs from video only just in the text bit
     * and the PAL bit, so the chip passes the video exactly as before, and nothing is switched while flying. */
    if (!visible && live_bars && standard) mode = LIVE;
    osd_set(mode);
    if (mode != HIDDEN) { osd_send(); return; }

    /* Once a new channel has a good signal, ask the chip if the picture is PAL or NTSC. As in stock: reset, wait, read. */
    if (scanning || (goggles == OFF && !live_bars) || standard) {
        if (probe) { probe = 0; osd_write(0, 0x20); }
    } else if (!probe) {
        if (probe_tries < 3 && best_rssi() >= 20 && t - tuned_time > 700 && (!probe_tries || t - probe_time > 4000)) {
            probe = 1; probe_tries++; probe_time = t;
            osd_write(0, 2);
        }
    } else if (t - probe_time >= 1000) {
        int v = osd_read(0xA0) & 3;
        standard = v == 1 ? 2 : v == 2 ? 1 : 0;
        probe = 0;
        osd_write(0, 0x20);
    }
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

/* Our own font in three sizes, made by tools/font.py. The big one has only digits and band letters. */
struct font { const char *letters; const void *rows; uint8_t w, h, bytes; };
#include "font.h"
static int step(char c, const struct font *f) { return f->w + (f->w > 7 ? 2 : 1) - (f->w == 7 && c == ' ' ? 3 : 0); }
static int width(const char *s, const struct font *f) { int w = 0; while (*s) w += step(*s++, f); return w - (f->w > 7 ? 2 : 1); }
static void text(int x, int y, const char *s, const struct font *f, int on)
{
    for (; *s; x += step(*s++, f)) {
        int g = 0;
        while (f->letters[g] && f->letters[g] != *s) g++;
        if (!f->letters[g]) continue;
        for (int r = 0; r < f->h; r++) {
            int i = g * f->h + r;
            uint32_t bits = f->bytes == 1 ? ((const uint8_t *)f->rows)[i] : ((const uint16_t *)f->rows)[i];
            if (!(r & 3)) { poll(); uart_poll(); }
            for (int c = x; bits; bits >>= 1, c++) if (bits & 1) px(c, y + r, on);
        }
    }
}
static void number(int x, int y, uint32_t v, int digits, const struct font *f)
{
    char b[11];
    b[digits] = 0;
    for (int i = digits - 1; i >= 0; i--, v /= 10) b[i] = '0' + v % 10;
    text(x, y, b, f, 1);
}
static void reading(int right, int y, int v, const struct font *f)     /* up to 3 digits against the right edge, no leading zeros */
{
    int digits = v > 99 ? 3 : v > 9 ? 2 : 1;
    number(right - digits * step('0', f) + 1 + (f->w > 7), y, (uint32_t)v, digits, f);
}
static void picture(int x, int y, const uint16_t *rows, int h, int on)
{
    for (int r = 0; r < h; r++) for (int i = 0; i < 16; i++) if (rows[r] >> i & 1) px(x + i, y + r, on);
}
static void hexagon(int x, int y, int w, int h, int on)        /* a honeycomb cell, points at the left and right */
{
    for (int r = 0; r < h; r++) {
        int from_middle = 2 * r - (h - 1), in = (from_middle < 0 ? -from_middle : from_middle) * 3 / 10;
        box(x + in, y + r, w - 2 * in, 1, on);
    }
}
static void tag(int x, int y, int w, int h)         /* a filled box with its corners off */
{
    box(x, y, w, h, 1);
    for (int i = 0; i < 2; i++) for (int j = 0; j < 2 - i; j++) {
        px(x + i, y + j, 0); px(x + w - 1 - i, y + j, 0); px(x + i, y + h - 1 - j, 0); px(x + w - 1 - i, y + h - 1 - j, 0);
    }
}
/* A signal bar made of slanted blocks. Empty ones show as a dot on the bottom line. */
static void blocks(int x, int y, int w, int h, int size, int v)
{
    int n = w / size;
    for (int i = 0; i < n; i++) {
        int lit = v * n >= 100 * i + 50;
        for (int r = lit ? 0 : h - 1; r < h; r++) box(x + i * size + (h - 1 - r) / 3, y + r, lit ? size - 2 : 2, 1, 1);
    }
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
#define VERSION "0.10"
static void heading(const char *left, const char *right)
{
    text(1, 0, left, &small, 1);
    text(127 - width(right, &small), 0, right, &small, 1);
    for (int x = 0; x < 128; x += 2) px(x, 9, 1);
}

static const uint16_t icon_speaker[] = { 0x10, 0x98, 0x11C, 0x15F, 0x15F, 0x15F, 0x11C, 0x98, 0x10 };
static const uint16_t icon_muted[] = { 0x10, 0x18, 0x45C, 0x2DF, 0x11F, 0x2DF, 0x45C, 0x18, 0x10 };
static const uint16_t icon_locked[] = { 0x38, 0x44, 0x44, 0xFE, 0xFE, 0xEE, 0xEE, 0xFE, 0xFE };
static const uint16_t icon_open[] = { 0x38, 0x44, 0x40, 0xFE, 0xFE, 0xEE, 0xEE, 0xFE, 0xFE };

static void draw_signal(int y, int size, int h)     /* one bar per antenna, upper first */
{
    for (int n = 0; n < 2; n++, y += h + 2) {
        text(1, y + (h - 7) / 2, n ? "L" : "U", &small, 1);
        if (!rssi_ok) { text(12, y + (h - 7) / 2, "NO REPLY", &small, 1); continue; }
        blocks(10, y, 98, h, size, rssi[n]);
        reading(127, y + (h - 7) / 2, rssi[n], &small);
    }
}

static void draw_splash(void)
{
    hexagon(49, 2, 30, 26, 1);              /* three cells of honeycomb */
    hexagon(52, 5, 24, 20, 0);
    hexagon(23, 15, 30, 26, 1);
    hexagon(75, 15, 30, 26, 1);
    hexagon(78, 18, 24, 20, 0);
    text(36, 43, "OPENBEE", &medium, 1);
    text(64 - width("VERSION " VERSION, &small) / 2, 57, "VERSION " VERSION, &small, 1);
}

static void draw_main(int band, int ch, const char *note)
{
    char name[3] = { bands[band], (char)('1' + ch), 0 };
    /* the channel in a honeycomb cell, frequency beside it */
    hexagon(0, 0, 54, 42, 1);
    text(10, 8, name, &big, 0);
    number(57, 0, mhz[band][ch], 4, &big);
    if (note) { tag(57, 29, 70, 13); text(92 - width(note, &small) / 2, 32, note, &small, 0); }
    else {
        text(58, 32, "MHZ", &small, 1);
        picture(101, 31, locked ? icon_locked : icon_open, 9, 1);
        picture(115, 31, audio ? icon_speaker : icon_muted, 9, 1);
    }
    draw_signal(45, 6, 8);
}

static void draw_scan(int *pick, int follow)
{
    int best = strongest();
    if (follow && sweeps && best >= 0) *pick = best;
    if (follow && (!sweeps || best < 0)) heading("BAND SCAN", sweeps ? "NO SIGNAL" : "SCANNING");
    else {
        char name[3] = { bands[*pick / 8], (char)('1' + *pick % 8), 0 };
        tag(0, 0, 21, 15);
        text(3, 2, name, &medium, 0);
        number(25, 2, mhz[*pick / 8][*pick % 8], 4, &medium);
        text(127 - width(follow ? "STRONGEST" : "CHOSEN", &small), 4, follow ? "STRONGEST" : "CHOSEN", &small, 1);
        int x = 3 + (mhz[*pick / 8][*pick % 8] - SCAN_START) / 5;
        for (int i = 0; i < 3; i++) box(x - 2 + i, 17 + i, 5 - 2 * i, 1, 1);    /* an arrow at the chosen channel */
        for (int y = 21; y < 55; y += 2) px(x, y, 1);
    }
    for (int i = 0; i < POINTS; i++) {      /* one bar per stop, 32 pixels = 100 */
        int h = level[i] * 32 / 100;
        box(2 + i * 2, 54 - h, 1, h, 1);
    }
    for (int f = 5400; f < 5950; f += 100) px(3 + (f - SCAN_START) / 5, 55, 1);     /* a tick every 100 MHz */
    box(2, 54, 124, 1, 1);
    box(2 + scan_at * 2, 53, 2, 3, 1);      /* where the sweep is now */
    number(2, 57, SCAN_START, 4, &small);
    number(103, 57, SCAN_START + 10 * (POINTS - 1), 4, &small);
    text(56, 57, "MHZ", &small, 1);
}

static const char *const items[] = { "BAND SCAN", "FINDER", "LOCK", "AUDIO", "GOGGLE TEXT", "SIGNAL BARS", "BAR LENGTH", "EXIT" };
enum { M_SCAN, M_FINDER, M_LOCK, M_AUDIO, M_GOGGLES, M_BARS, M_LENGTH, M_EXIT, M_COUNT };
static const char *item_value(int i)
{
    static const char *const g[] = { "GREY", "VIDEO", "OFF" }, *const b[] = { "OFF", "TOP", "BOTTOM" };
    return i == M_LOCK ? locked ? "ON" : "OFF" : i == M_AUDIO ? audio ? "ON" : "OFF" : i == M_GOGGLES ? g[goggles] : i == M_BARS ? b[live_bars]
        : i == M_LENGTH ? long_bars ? "LONG" : "SHORT" : "";
}

/* The chosen line is large and stays in the middle; the list goes round it, two lines above and two below. */
static void draw_menu(int at, const char *note)
{
    char place[4] = { (char)('1' + at), '/', '0' + M_COUNT, 0 };
    heading(note ? note : "MENU", place);
    for (int d = -2; d <= 2; d++) {
        int i = (at + d + M_COUNT) % M_COUNT, y = d < 0 ? 29 + d * 9 : 39 + d * 9;
        const char *v = item_value(i);
        if (!d) {
            tag(0, 29, 128, 17);
            text(3, 32, items[i], &medium, 0);
            text(126 - width(v, &small), 34, v, &small, 0);
        } else {
            text(3, y, items[i], &small, 1);
            text(126 - width(v, &small), y, v, &small, 1);
        }
    }
}

static void draw_finder(void)
{
    heading("FINDER", "");
    for (int n = 0; n < 2; n++) {
        int y = 13 + n * 27;
        text(1, y + 7, n ? "L" : "U", &medium, 1);
        if (!rssi_ok) { text(14, y + 9, "NO REPLY", &small, 1); continue; }
        blocks(12, y, 50, 24, 10, rssi[n]);
        reading(127, y - 1, rssi[n], &big);
    }
}

/* The same pages for the goggles */
static void osd_name(int row, int col, int c)
{
    char name[3] = { bands[c / 8], (char)('1' + c % 8), 0 };
    osd_text(row, col, name);
    osd_number(row, col + 4, mhz[c / 8][c % 8], 4);
}
static void osd_channel(int c, const char *note)
{
    osd_name(3, 11, c);
    for (int i = 0; i < 6; i++) { char b[3] = { bands[i], i == c / 8 ? '<' : ' ', 0 }; osd_text(5, 6 + i * 3, b); }
    for (int i = 0; i < 8; i++) { char b[3] = { (char)('1' + i), i == c % 8 ? '<' : ' ', 0 }; osd_text(6, 3 + i * 3, b); }
    osd_bars(8);
    if (note) osd_text(11, 11, note);
}
static void osd_menu(int at, const char *note)
{
    osd_text(1, 13, "MENU");
    for (int i = 0; i < M_COUNT; i++) {
        osd_text(3 + i, 5, items[i]);
        osd_text(3 + i, 19, item_value(i));
        if (i == at) osd_text(3 + i, 25, "<");
    }
    if (note) osd_text(11, 11, note);
}
static void osd_scan(int pick, int follow)
{
    osd_text(3, 11, "BAND SCAN");
    if (follow && !sweeps) osd_text(5, 11, "SCANNING");
    else if (follow && strongest() < 0) osd_text(5, 11, "NO SIGNAL");
    else {
        osd_name(5, 11, pick);
        if (follow) osd_text(6, 11, "STRONGEST");
        osd_text(8, 8, "PRESS TO TUNE");
    }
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
    int was = load();                       /* our own saved settings win: a leading 5 (6 with long bars) marks ours */
    static const uint8_t goggles_from[4] = { GREY, GREY, OFF, VIDEO };      /* 0 and 1 were AUTO and BLANK in 0.5 */
    if (was >= 0 && (was >> 12 == 5 || was >> 12 == 6) && (was >> 10 & 3) < 3 && (was & 0x3F) < 48) {     /* before 0.8, bits 10 and 11 were 0 */
        band = (was & 0x3F) / 8; ch = was & 7; audio = was >> 6 & 1;
        locked = was >> 7 & 1; goggles = goggles_from[was >> 8 & 3]; live_bars = was >> 10 & 3;
        long_bars = was >> 12 == 6;
    }
    tune(mhz[band][ch]);
#define SETTINGS ((long_bars ? 0x6000 : 0x5000) | live_bars << 10 | (goggles == VIDEO ? 3 : goggles) << 8 | locked << 7 | audio << 6 | (band * 8 + ch))
    int saved_as = SETTINGS;
    uint32_t changed = 0, note_time = 0, choosing = 0, last_beep = 0;
    const char *note = 0;

    enum { HOME, MENU, SCAN, FINDER } page = HOME;
    int choice = 0;                         /* on the home page: show the channel page in the goggles for now */
    int unlocking = 0;
    int at = 0;                             /* menu line */
    int pick = 0, follow = 1;               /* scanner: chosen channel, and whether it follows the strongest */
    for (;;) {
        WDT_CMD = 0xAAAA;                   /* harmless if the watchdog is off */
        int k = take(), start = 0;
        if (k != NONE) { beep(); changed = millis(); }
        if (page == SCAN) {
            if (k == RIGHT || k == LEFT) { pick = neighbour(pick, k == RIGHT ? 1 : -1); follow = 0; }
            if (k == UP) follow = 1;
            if (k == PRESS && (!follow || (sweeps && strongest() >= 0))) { band = pick / 8; ch = pick % 8; }
            if (k == PRESS || k == HOLD) {
                scanning = 0; rssi_ok = 0; page = HOME; tune(mhz[band][ch]);
                choice = 1; choosing = millis();
            }
        } else if (page == MENU) {
            if (k == UP) at = at ? at - 1 : M_COUNT - 1;
            if (k == DOWN) at = at == M_COUNT - 1 ? 0 : at + 1;
            if (k == PRESS || k == RIGHT || k == LEFT) {
                if (at == M_LOCK) locked = !locked;
                if (at == M_AUDIO) audio = !audio;
                if (at == M_GOGGLES) { goggles = (goggles + (k == LEFT ? 2 : 1)) % 3; osd_stay_plain = 0; }
                if (at == M_BARS) live_bars = (live_bars + (k == LEFT ? 2 : 1)) % 3;
                if (at == M_LENGTH) long_bars = !long_bars;
            }
            if (k == PRESS && at == M_SCAN) start = 1;
            if (k == PRESS && at == M_FINDER) page = FINDER;
            if ((k == PRESS && at == M_EXIT) || k == HOLD || millis() - changed > 20000) page = HOME;
        } else if (page == FINDER) {
            if (k == PRESS || k == HOLD) page = MENU;
            /* beeps closer together as the signal gets stronger */
            if (best_rssi() >= 5 && millis() - last_beep > 1100 - 10 * (uint32_t)best_rssi()) { last_beep = millis(); beep(); }
        } else {
            if (locked) {                   /* nothing here opens or changes, so a knocked button can't hide the picture */
                if (k != NONE) { note = "HOLD 3 SECS"; note_time = millis(); }
                if (note && held == PRESS) note_time = millis();
                if (k == HOLD) unlocking = 1;       /* only a hold that began on this page counts */
                if (k == LONG && unlocking) { locked = 0; note = "UNLOCKED"; }
                if (held != PRESS) unlocking = 0;
            }
            else if (k == PRESS) { page = MENU; at = 0; choice = 0; }
            else if (k == HOLD) start = 1;
            else if (k != NONE && k != LONG) {
                if (k == RIGHT) band = band == 5 ? 0 : band + 1;
                if (k == LEFT)  band = band == 0 ? 5 : band - 1;
                if (k == UP)    ch = ch == 7 ? 0 : ch + 1;
                if (k == DOWN)  ch = ch == 0 ? 7 : ch - 1;
                tune(mhz[band][ch]);
                choice = 1; choosing = millis();
            }
        }
        if (start && locked) { note = "LOCKED"; note_time = millis(); }
        else if (start) { page = SCAN; choice = 0; pick = band * 8 + ch; follow = 1; scan_begin(); }
        if (choice && millis() - choosing > 3500) choice = 0;

        audio_update();
        int want = SETTINGS;
        if (!scanning && want != saved_as && millis() - changed >= 2000) {      /* wait until the choice has settled */
            note = save((uint16_t)want) ? "SAVED" : "NOT SAVED";
            saved_as = want;                /* one try per change */
            note_time = millis();
        }
        if (note && millis() - note_time > 1500) note = 0;
        if (!scanning) rssi_update();

        for (int i = 0; i < 1024; i++) { if (!(i & 63)) uart_poll(); fb[i] = 0; }
        for (int i = 0; i < ROWS * COLS; i++) { if (!(i & 63)) uart_poll(); osd_want[i] = 0; }
        int visible = (page != HOME || choice) && goggles != OFF;
        if (page == SCAN) { draw_scan(&pick, follow); if (visible) osd_scan(pick, follow); }
        else if (page == MENU) { draw_menu(at, note); if (visible) osd_menu(at, note); }
        else if (page == FINDER) { draw_finder(); if (visible) { osd_text(3, 12, "FINDER"); osd_bars(5); } }
        else if (!changed && millis() < 2000) draw_splash();      /* until the first button press */
        else { draw_main(band, ch, note); if (visible) osd_channel(band * 8 + ch, note); }
        if (!visible && live_bars) osd_live_bars();
        osd_update(visible);
        oled_show();
    }
}

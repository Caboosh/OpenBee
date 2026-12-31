/* Our own firmware for the SpeedyBee 5.8GHz VRX: screen and buttons.
 * Main chip: Artery AT32F415. No interrupts, no USB, no flash writes, internal 8 MHz clock.
 * It does not tune the receiver or touch the video overlay yet. */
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
static void delay_ms(uint32_t n) { uint32_t s = millis(); while (millis() - s <= n) {} }

/* ---------- pins ---------- */
static void pins_init(void)
{
    CRM_APB2EN |= 1 | 1 << 2 | 1 << 3 | 1 << 9;     /* pin mux, port A, port B, ADC */
    /* JTAG off so PB3, PB4 and PA15 are usable. Unlike stock, SWD stays on for a debugger. */
    IOMUX_7 = (IOMUX_7 & ~(7u << 16)) | 2u << 16;

    /* Set levels before switching to outputs. Tuner and overlay lines rest high, as stock leaves them. */
    SET(PA) = 1 << 5 | 1 << 6 | 1 << 8 | 1 << 10 | 1u << 15;
    SET(PB) = 1 << 3 | 1 << 4 | 1 << 5;
    CLR(PB) = 1 << 0;                               /* beeper off */

    /* 4 bits per pin: 0 analogue, 1 output, 4 input */
    CFGL(PA) = (CFGL(PA) & ~0x0FF0000Fu) | 0x01100000;          /* PA0 button, PA5, PA6 */
    CFGH(PA) = (CFGH(PA) & ~0xF0000F0Fu) | 0x10000101;          /* PA8, PA10, PA15 */
    CFGL(PB) = (CFGL(PB) & ~0x00FFF00Fu) | 0x00111001;          /* PB0, PB3, PB4, PB5 */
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

enum { NONE, PRESS, RIGHT, LEFT, UP, DOWN };
static const char *const names[] = { "", "PRESS", "RIGHT", "LEFT", "UP", "DOWN" };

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
static uint32_t adc_now;
static int held, pressed;                   /* pressed keeps a new press until main() takes it */
static void poll(void)
{
    static int seen, same;
    static uint32_t next;
    if ((int32_t)(millis() - next) < 0) return;
    next = millis() + 5;
    adc_now = adc_read();
    int k = decode(adc_now);
    same = k == seen ? same + 1 : 0;
    seen = k;
    if (same >= 2 && k != held) { held = k; if (k != NONE) pressed = k; }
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

/* ---------- drawing ---------- */
static void px(int x, int y, int on)
{
    if (x < 0 || x > 127 || y < 0 || y > 63) return;
    if (on) fb[y / 8 * 128 + x] |= 1 << (y & 7); else fb[y / 8 * 128 + x] &= ~(1 << (y & 7));
}
static void box(int x, int y, int w, int h, int on)
{
    for (int j = 0; j < h; j++) { poll(); for (int i = 0; i < w; i++) px(x + i, y + j, on); }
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
static void number(int x, int y, uint32_t v, int digits)
{
    char b[11];
    b[digits] = 0;
    for (int i = digits - 1; i >= 0; i--, v /= 10) b[i] = '0' + v % 10;
    text(x, y, b, 1);
}

static void beep(void)                      /* a short chirp; always ends with the pin low */
{
    for (int i = 0; i < 60; i++) {
        SET(PB) = 1; for (volatile int d = 0; d < 100; d++) {}
        CLR(PB) = 1; for (volatile int d = 0; d < 100; d++) {}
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

    int x = 100, y = 39, last = NONE;
    uint32_t presses = 0;
    for (;;) {
        WDT_CMD = 0xAAAA;                   /* harmless if the watchdog is off */
        if (pressed != NONE) {
            last = pressed; pressed = NONE; presses++;
            if (last == PRESS) { x = 100; y = 39; }
            beep();
        }
        if (held == RIGHT) x += 2;
        if (held == LEFT)  x -= 2;
        if (held == UP)    y -= 2;
        if (held == DOWN)  y += 2;
        if (x < 78) x = 78;
        if (x > 121) x = 121;
        if (y < 18) y = 18;
        if (y > 57) y = 57;

        for (int i = 0; i < 1024; i++) fb[i] = 0;
        box(0, 0, 128, 11, 1);
        /* white title bar with the text cut out */
        static const char title[] = "CUSTOM VRX 0.1";
        for (int i = 0; title[i]; i++) {
            int g = 0;
            while (glyphs[g] && glyphs[g] != title[i]) g++;
            for (int c = 0; c < 5; c++) for (int r = 0; r < 7; r++) if (font[g][c] >> r & 1) px(22 + i * 6 + c, 2 + r, 0);
        }
        text(0, 17, last ? names[last] : "TRY ME", 2);
        text(0, 36, "ADC", 1);    number(30, 36, adc_now, 4);
        text(0, 46, "COUNT", 1);  number(36, 46, presses % 1000, 3);
        text(0, 56, "TIME", 1);   number(30, 56, millis() / 1000, 5); text(62, 56, "S", 1);
        frame(75, 15, 53, 49);
        box(x - 2, y - 2, 5, 5, 1);
        oled_show();
    }
}

#include "board.h"
#include "sd.h"
#include <string.h>

void wait_us(unsigned duration)
{
    uint32_t start = now_us();
    while (now_us() - start < duration) {}
}

bool wait_clear(uint32_t address, uint32_t mask, unsigned timeout)
{
    uint32_t start = now_us();
    while (MMIO(address) & mask)
        if (now_us() - start >= timeout) return false;
    return true;
}

static uint32_t be32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

bool model_is_sh5(const void *data, size_t available)
{
    const uint8_t *dt = data;
    if (available < 40 || be32(dt) != 0xd00dfeed)
        return false;
    const size_t total = be32(dt + 4), tree = be32(dt + 8), names = be32(dt + 12);
    const size_t names_size = be32(dt + 32), tree_size = be32(dt + 36);
    if (total > available || total > 0x100000 || tree > total || names > total ||
        tree_size > total - tree || names_size > total - names ||
        tree_size < 8 || be32(dt + tree) != 1 || dt[tree + 4])
        return false;
    const size_t end = tree + tree_size;
    for (size_t p = tree + 8; p + 4 <= end;) {
        const unsigned tag = be32(dt + p);
        p += 4;
        if (tag == 4) continue;
        if (tag != 3 || end - p < 8) return false;
        size_t length = be32(dt + p), name = be32(dt + p + 4);
        p += 8;
        if (length > end - p || name >= names_size) return false;
        if (names_size - name >= sizeof "compatible" &&
            !memcmp(dt + names + name, "compatible", sizeof "compatible"))
            return length >= sizeof "sharp,pw-sh5" &&
                   !memcmp(dt + p, "sharp,pw-sh5", sizeof "sharp,pw-sh5");
        p += (length + 3) & ~3u;
    }
    return false;
}

void ram_cache_enable(void)
{
    static uint32_t sections[4096] __attribute__((aligned(16384)));
    /* ARMv5 section descriptors also require bit 4 to be set. */
    enum { SECTION = 0x12, ACCESS_RW = 3u << 10, WRITE_BACK = 3u << 2 };
    uint32_t control;
    __asm__ volatile("mrc p15, 0, %0, c1, c0, 0" : "=r"(control));
    if (control & 5u) return;

    /* Identity-map the bus. CPU-only RAM is cacheable; the LCD and SAIF
       buffers at 0x42d00000 and peripheral registers are uncached. */
    for (unsigned i = 0; i < 4096; ++i) {
        bool cache = (i >= 0x420 && i < 0x42d) || (i >= 0x430 && i < 0x450);
        sections[i] = (i << 20) | ACCESS_RW | SECTION | (cache ? WRITE_BACK : 0);
    }

    /* A taken branch flushes the ARM926 prefetch queue after changing SCTLR. */
    __asm__ volatile(
        "mcr p15, 0, %[zero], c7, c10, 4\n\t"
        "mcr p15, 0, %[zero], c7, c6, 0\n\t"
        "mcr p15, 0, %[zero], c7, c5, 0\n\t"
        "mcr p15, 0, %[zero], c8, c7, 0\n\t"
        "mcr p15, 0, %[table], c2, c0, 0\n\t"
        "mcr p15, 0, %[domain], c3, c0, 0\n\t"
        "mcr p15, 0, %[control], c1, c0, 0\n\t"
        "b 1f\n\t"
        "nop\n"
        "1:"
        :: [zero] "r"(0), [table] "r"(sections), [domain] "r"(1),
           [control] "r"(control | 5u) : "memory");
}

enum { RUN = 1, CLOCK_GATE = 1u << 30, SOFT_RESET = 1u << 31, LCD_TIMEOUT = 100000 };
static uint32_t command_buffer[16] DMA_BUFFER;
/* UI rectangles are below the game area. Reuse the packed video buffer
   for these transfers once the preceding LCD DMA has completed. */
enum { PARTIAL_PIXELS = PORTRAIT_W * (PORTRAIT_H - 312) };
uint16_t lcd_pixels[PARTIAL_PIXELS] DMA_BUFFER;
static uint32_t transfer_started;
static struct Rect window;

static void lcd_run(void)
{
    publish_dma();
    SET(LCDIF) = RUN;
}

static bool lcd_command(unsigned byte, bool data)
{
    command_buffer[0] = byte;
    MMIO(LCDIF) = (1u << 5) | (data ? 1u << 16 : 0);
    MMIO(LCDIF + 0x40) = (uintptr_t)command_buffer;
    MMIO(LCDIF + 0x50) = (uintptr_t)command_buffer;
    MMIO(LCDIF + 0x10) = 3u << 16;
    MMIO(LCDIF + 0x30) = 0x10001;
    lcd_run();
    return wait_clear(LCDIF, RUN, LCD_TIMEOUT) && !(MMIO(LCDIF + 0x10) & (1u << 25));
}

static bool lcd_register(unsigned reg, const uint8_t *data, unsigned count)
{
    if (!lcd_command(reg, false)) return false;
    for (unsigned i = 0; i < count; ++i)
        if (!lcd_command(data[i], true)) return false;
    return true;
}

bool lcd_init(void)
{
    const unsigned clock = CLOCKS + 0x120;
    if (!wait_clear(clock, 1u << 29, LCD_TIMEOUT)) return false;
    if (MMIO(clock) & SOFT_RESET) {
        if (!(MMIO(clock) & 0x1fff)) return false;
        MMIO(clock) = MMIO(clock) & ~SOFT_RESET;
    }
    if (!wait_clear(clock, SOFT_RESET | (1u << 29), LCD_TIMEOUT)) return false;

    /* Stop the U-Boot command loop on APBH channel 13. */
    if (!(MMIO(0x80004000) & (SOFT_RESET | CLOCK_GATE)))
        SET(0x80004000) = 1u << 13;
    CLEAR(LCDIF) = SOFT_RESET;
    wait_us(2);
    CLEAR(LCDIF) = CLOCK_GATE;
    if (!wait_clear(LCDIF, SOFT_RESET | CLOCK_GATE, LCD_TIMEOUT)) return false;
    SET(LCDIF) = SOFT_RESET;
    uint32_t start = now_us();
    while (!(MMIO(LCDIF) & CLOCK_GATE))
        if (now_us() - start >= LCD_TIMEOUT) return false;
    CLEAR(LCDIF) = SOFT_RESET;
    wait_us(2);
    CLEAR(LCDIF) = CLOCK_GATE;
    if (!wait_clear(LCDIF, SOFT_RESET | CLOCK_GATE | RUN, LCD_TIMEOUT)) return false;

    MMIO(LCDIF) = 0;
    SET(LCDIF + 0x10) = 1u << 21;
    CLEAR(LCDIF + 0x10) = 1u << 21;
    MMIO(LCDIF + 0x10) = 3u << 16;
    MMIO(LCDIF + 0x30) = 0x10001;
    MMIO(LCDIF + 0x60) = 0x01010101;

    const uint8_t format[] = {0x55}, orientation[] = {0x21};
    if (!lcd_register(0x3a, format, sizeof format) ||
        !lcd_register(0x36, orientation, sizeof orientation) ||
        !lcd_command(0x29, false))
        return false;
    wait_us(20000);
    window = (struct Rect){0};
    return true;
}

bool lcd_ready(void)
{
    return !(MMIO(LCDIF) & RUN);
}

bool lcd_stalled(void)
{
    return (MMIO(LCDIF + 0x10) & (1u << 25)) ||
           now_us() - transfer_started >= LCD_TIMEOUT;
}

static bool lcd_address(unsigned cmd, unsigned start, unsigned end)
{
    const uint8_t data[] = {start >> 8, start & 255, end >> 8, end & 255};
    return lcd_register(cmd, data, sizeof data);
}

static bool lcd_valid(struct Rect region)
{
    return lcd_ready() && region.w && region.h &&
           region.x < PORTRAIT_W && region.w <= PORTRAIT_W - region.x &&
           region.y < PORTRAIT_H && region.h <= PORTRAIT_H - region.y;
}

static bool lcd_upload(const uint16_t *pixels, unsigned left, unsigned top,
                       unsigned width, unsigned height)
{
    if (MMIO(LCDIF + 0x10) & (1u << 25)) {
        CLEAR(LCDIF + 0x10) = 1u << 25;
        window = (struct Rect){0};
        return false;
    }
    if (window.x != left || window.y != top || window.w != width || window.h != height) {
        if (!lcd_address(0x2a, left, left + width - 1) ||
            !lcd_address(0x2b, top, top + height - 1)) {
            window = (struct Rect){0};
            return false;
        }
        window = (struct Rect){left, top, width, height};
    }
    if (!lcd_command(0x2c, false)) return false;

    MMIO(LCDIF + 0x10) = 15u << 16;
    MMIO(LCDIF) = 0x10020;
    MMIO(LCDIF + 0x40) = (uintptr_t)pixels;
    MMIO(LCDIF + 0x50) = (uintptr_t)pixels;
    MMIO(LCDIF + 0x30) = (height << 16) | width;
    transfer_started = now_us();
    lcd_run();
    return true;
}

bool lcd_present(const uint16_t *framebuffer, struct Rect region)
{
    if (!lcd_valid(region)) return false;
    /* LCDIF packs two RGB565 pixels per word. Round the native row width
       out to even pixels. The rotated layout exchanges X and Y. */
    unsigned left = region.y & ~1u;
    unsigned top = LCD_H - region.x - region.w;
    unsigned width = ((region.y + region.h + 1) & ~1u) - left;
    unsigned height = region.w;
    const uint16_t *pixels = framebuffer + top * LCD_W + left;
    if (width != LCD_W) {
        if (width*height > PARTIAL_PIXELS) return false;
        for (unsigned i = 0; i < height; ++i)
            memcpy(lcd_pixels + i * width, pixels + i * LCD_W, width * sizeof *pixels);
        pixels = lcd_pixels;
    }
    return lcd_upload(pixels, left, top, width, height);
}

bool lcd_present_packed(const uint16_t *pixels, struct Rect region)
{
    if (!lcd_valid(region) || ((region.y | region.h) & 1u)) return false;
    return lcd_upload(pixels, region.y, LCD_H-region.x-region.w, region.h, region.w);
}

void keys_init(void)
{
    CLEAR(GPIO_OE(4)) = 0x1ff;
    CLEAR(PINCTRL + 0x640) = 0xdf;
    CLEAR(GPIO_OE(2)) = 0x1f0000;
    CLEAR(GPIO_OUT(2)) = 0x1f0000;
    CLEAR(GPIO_OUT(4)) = 0x100;
    SET(PIN_MUX(5)) = 0x3ff;
    SET(PIN_MUX(8)) = 0x3ffff;
    SET(GPIO_OE(2)) = 0x1f0000;
    SET(GPIO_OE(4)) = 0x100;
    sd_test_key_column();
}

KeyMask keys_read(void)
{
    uint8_t rows[7] = {0};
    /* Physical key number plus one, indexed by output column and GPIO bit.
       GPIO bit 5 is skipped, so matrix rows 5 and 6 use bits 6 and 7. */
    static const uint8_t key_at[7][8] = {
        {SCAN_PAGE_FIRST+1, 28, 31, 8, 5, 0, SCAN_HOME+1, 23},
        {SCAN_PAGE_FIRST+7, 18, 32, 26, 4, 0, 33, 6},
        {SCAN_PAGE_FIRST+6, 27, 12, 19, 2, 0, 34, 7},
        {SCAN_PAGE_FIRST+5, 16, 37, 1, 3, 0, 35, 15},
        {SCAN_PAGE_FIRST+4, 17, 13, 20, 10, 0, 36, SCAN_VOLUME_UP+1},
        {SCAN_PAGE_FIRST+3, 29, 11, 21, 25, 0, 38, SCAN_VOLUME_DOWN+1},
        {SCAN_PAGE_FIRST+2, 30, 14, 22, 24, 0, 0, 9}
    };
    const bool shared = sd_key_column_enabled();
    unsigned outputs = 0x1f0000;
    if (shared) outputs |= SD_POWER_PIN;
    bool shared_high = true;
    for (unsigned col = 0; col < 7; ++col) {
        if (col == SD_KEY_COLUMN && !shared) continue;
        const unsigned bank = col == 6 ? 4 : 2;
        const uint32_t mask = col == 6 ? 0x100 : 1u << (16 + col);
        /* Let undriven columns float so a chord cannot short two outputs. */
        CLEAR(GPIO_OE(2)) = col == 6 ? outputs : outputs & ~mask;
        if (col != 6) CLEAR(GPIO_OE(4)) = 0x100;
        wait_us(32);
        unsigned low = MMIO(GPIO_IN(4));
        SET(GPIO_OUT(bank)) = mask;
        wait_us(col == SD_KEY_COLUMN ? 100 : 32);
        rows[col] = MMIO(GPIO_IN(4)) & ~low & 0xdf;
        if (col == SD_KEY_COLUMN) shared_high = MMIO(GPIO_IN(2)) & SD_POWER_PIN;
        CLEAR(GPIO_OUT(bank)) = mask;
        SET(GPIO_OE(2)) = outputs;
        SET(GPIO_OE(4)) = 0x100;
    }
    if (shared) {
        wait_us(2);
        /* Check the restored low level before the next SD operation. */
        if (!sd_check_key_column(shared_high)) rows[SD_KEY_COLUMN] = 0;
    }
    unsigned stuck = rows[0] & rows[1] & rows[2] & rows[3] & rows[4] & rows[6];
    KeyMask result = 0;
    for (unsigned col = 0; col < 7; ++col) {
        for (unsigned pressed = rows[col] & ~stuck; pressed; pressed &= pressed-1) {
            unsigned key = key_at[col][__builtin_ctz(pressed)];
            if (key) result |= UINT64_C(1) << (key-1);
        }
    }
    return result;
}

enum { ADC_CHANNEL = 1u << 6, ADC_PLATES = 0xbf0000, DETECT = 1u << 23 };
enum AdcPhase { DETECTING, SETTLE_X, SAMPLE_X, SETTLE_Y, SAMPLE_Y, RECHECK };
static struct {
    enum AdcPhase phase;
    uint32_t since, release_since;
    unsigned x, y;
    uint32_t saved_source, saved_divider;
    bool initialized, releasing;
    struct Touch touch;
} pen;

static void electrodes(uint32_t plates)
{
    CLEAR(LRADC) = ADC_PLATES;
    SET(LRADC) = plates;
}

static void adc_sample(unsigned source)
{
    CLEAR(LRADC + 0x140) = 15u << 24;
    SET(LRADC + 0x140) = source << 24;
    MMIO(LRADC + 0xb0) = 0;
    CLEAR(LRADC + 0x10) = ADC_CHANNEL;
    SET(LRADC) = ADC_CHANNEL;
}

struct Touch touch_read(uint32_t time)
{
    if (!pen.initialized) {
        if (MMIO(LRADC) & ADC_CHANNEL) return pen.touch;
        pen.saved_source = MMIO(LRADC + 0x140) & (15u << 24);
        pen.saved_divider = MMIO(LRADC + 0x20) & (1u << 30);
        CLEAR(LRADC) = SOFT_RESET | CLOCK_GATE | (1u << 22);
        CLEAR(LRADC + 0x20) = 1u << 30;
        electrodes(DETECT);
        pen.since = time;
        pen.initialized = true;
        return pen.touch;
    }

    const uint32_t age = time - pen.since;
    switch (pen.phase) {
    case DETECTING:
    case RECHECK:
        if (age < 850) return pen.touch;
        if (!(MMIO(LRADC + 0x40) & 1)) {
            /* A resistive panel can briefly drop contact while the pen moves. */
            if (pen.touch.down && !pen.releasing) pen.release_since = time;
            pen.releasing = pen.touch.down && time-pen.release_since < 16000;
            if (!pen.releasing) pen.touch.down = false;
            pen.phase = DETECTING;
        } else {
            pen.releasing = false;
            if (pen.phase == RECHECK) {
                pen.touch = (struct Touch){.down = true, .raw_x = pen.x, .raw_y = pen.y};
                pen.phase = DETECTING;
            } else {
                electrodes(0x050000);
                pen.phase = SETTLE_X;
            }
        }
        break;
    case SETTLE_X:
    case SETTLE_Y:
        if (age < 1000) return pen.touch;
        adc_sample(pen.phase == SETTLE_X ? 3 : 4);
        ++pen.phase;
        break;
    case SAMPLE_X:
    case SAMPLE_Y:
        if (!(MMIO(LRADC + 0x10) & ADC_CHANNEL)) {
            if (age < 50000) return pen.touch;
            CLEAR(LRADC) = ADC_CHANNEL;
            CLEAR(LRADC + 0x10) = ADC_CHANNEL;
            electrodes(0);
            CLEAR(LRADC + 0x140) = 15u << 24;
            SET(LRADC + 0x140) = pen.saved_source;
            SET(LRADC + 0x20) = pen.saved_divider;
            pen.touch.down = pen.releasing = pen.initialized = false;
            pen.phase = DETECTING;
            break;
        }
        if (pen.phase == SAMPLE_X) {
            pen.x = MMIO(LRADC + 0xb0) & 4095;
            electrodes(0x280000);
            pen.phase = SETTLE_Y;
        } else {
            pen.y = MMIO(LRADC + 0xb0) & 4095;
            electrodes(DETECT);
            pen.phase = RECHECK;
        }
        CLEAR(LRADC + 0x10) = ADC_CHANNEL;
        break;
    }
    pen.since = time;
    return pen.touch;
}

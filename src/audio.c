#include "board.h"
#include "emulator.h"

enum {
    SAIF = 0x80042000, APBX = 0x80024000, DMA_CH = 1u << 4,
    DMA_SEMA = APBX + 0x300, DMA_NEXT = APBX + 0x2d0,
    SCL = 1u << 24, SDA = 1u << 25, DMA_DEPTH = 8, BLOCK = 256, PCM_CAP = 4096,
};
static struct Descriptor { uint32_t next, command, buffer, unused; }
    descriptors[DMA_DEPTH] __attribute__((aligned(32)));
static uint32_t playback[DMA_DEPTH][BLOCK] __attribute__((aligned(32)));
static int16_t pcm_ring[PCM_CAP];
static unsigned head, tail, dma_slot, dma_feeds;
static bool dma_on, codec_on;

static void gpio_line(uint32_t pin, bool high)
{
    if (high) CLEAR(GPIO_OE(3)) = pin;
    else SET(GPIO_OE(3)) = pin;
    wait_us(5);
}

static bool i2c_clock(void)
{
    gpio_line(SCL, true);
    uint32_t start = now_us();
    while (!(MMIO(GPIO_IN(3)) & SCL))
        if (now_us() - start >= 1000) return false;
    return true;
}

static bool i2c_start(void)
{
    gpio_line(SDA, true);
    if (!i2c_clock() || !(MMIO(GPIO_IN(3)) & SDA)) return false;
    gpio_line(SDA, false);
    gpio_line(SCL, false);
    return true;
}

static bool i2c_stop(void)
{
    gpio_line(SDA, false);
    bool ok = i2c_clock();
    gpio_line(SDA, true);
    return ok;
}

static int i2c_bit(bool release)
{
    gpio_line(SDA, release);
    if (!i2c_clock()) return -1;
    int value = !!(MMIO(GPIO_IN(3)) & SDA);
    gpio_line(SCL, false);
    return value;
}

static bool i2c_byte(unsigned byte)
{
    for (unsigned bit = 0x80; bit; bit >>= 1)
        if (i2c_bit((byte & bit) != 0) != ((byte & bit) != 0)) return false;
    return i2c_bit(true) == 0;
}

static bool codec_write(unsigned address, unsigned value)
{
    bool ok = i2c_start() && i2c_byte(0x34) && i2c_byte(address | 1) && i2c_byte(value);
    return i2c_stop() && ok;
}

static int codec_read(unsigned address)
{
    bool ok = i2c_start() && i2c_byte(0x34) && i2c_byte(address & ~1u) &&
              i2c_start() && i2c_byte(0x35);
    int value = 0;
    for (unsigned i = 0; ok && i < 8; ++i) {
        int bit = i2c_bit(true);
        if (bit < 0) ok = false;
        else value = (value << 1) | bit;
    }
    ok = ok && i2c_bit(true) == 1;
    return i2c_stop() && ok ? value : -1;
}

static unsigned dma_queued(void)
{
    return (MMIO(DMA_SEMA) >> 16) & 255;
}

static bool dma_reset(void)
{
    uint32_t stamp = now_us();
    while ((MMIO(APBX + 0x310) & 31) == 8)
        if (now_us() - stamp >= 10000) return false;
    SET(APBX + 0x30) = DMA_CH << 16;
    if (!wait_clear(APBX + 0x30, DMA_CH << 16, 10000) || dma_queued()) return false;
    CLEAR(APBX + 0x30) = DMA_CH;
    CLEAR(APBX + 0x10) = (DMA_CH << 16) | DMA_CH;
    CLEAR(APBX + 0x20) = DMA_CH;
    return true;
}

static bool dma_start(void)
{
    CLEAR(APBX) = 0x80000000u;
    CLEAR(APBX) = 0x40000000u;
    if (!wait_clear(APBX, 0xc0000000u, 10000) || !dma_reset()) return false;

    CLEAR(PIN_MUX(7)) = 0xff00;
    CLEAR(CLOCKS + 0x1d0) = 1;
    MMIO(CLOCKS + 0x100) = 0x10000 | 3082;
    if (!wait_clear(CLOCKS + 0x100, 1u << 29, 10000)) return false;

    SET(SAIF) = 0x80000000u;
    wait_us(2);
    CLEAR(SAIF) = 0x80000000u;
    CLEAR(SAIF) = 0x40000000u;
    if (!wait_clear(SAIF, 0xc0000000u, 10000)) return false;
    MMIO(SAIF) = 0x800; /* Master, I2S frame delay, two 16-bit words. */
    CLEAR(SAIF + 0x10) = 0x60;
    for (unsigned i = 0; i < DMA_DEPTH; ++i) {
        descriptors[i].next = (uintptr_t)&descriptors[(i + 1) % DMA_DEPTH];
        descriptors[i].command = (sizeof playback[i] << 16) | 2 | 4 | 64;
        descriptors[i].buffer = (uintptr_t)playback[i];
        for (unsigned j = 0; j < BLOCK; ++j) playback[i][j] = 0;
    }
    head = tail = dma_slot = dma_feeds = 0;
    publish_dma();
    MMIO(DMA_NEXT) = (uintptr_t)descriptors;
    SET(SAIF) = 1;
    wait_us(60);
    MMIO(DMA_SEMA) = DMA_DEPTH;
    dma_on = true;
    return true;
}

bool audio_active(void)
{
    return dma_on;
}

void audio_service(void)
{
    if (!dma_on) return;
    unsigned queued = dma_queued();
    if (!queued || queued > DMA_DEPTH || (MMIO(APBX + 0x20) & DMA_CH) ||
        (MMIO(SAIF + 0x10) & 0x60)) {
        audio_stop();
        return;
    }
    if (queued == DMA_DEPTH) return;

    for (unsigned i = 0; i < BLOCK; ++i) {
        uint16_t sample = 0;
        if (head != tail) {
            sample = pcm_ring[tail];
            tail = (tail + 1) % PCM_CAP;
        }
        playback[dma_slot][i] = sample | ((uint32_t)sample << 16);
    }
    publish_dma();
    MMIO(DMA_SEMA) = 1;
    dma_slot = (dma_slot + 1) % DMA_DEPTH;
    ++dma_feeds;
}

void audio_push(const int16_t *pcm, unsigned samples)
{
    if (!dma_on) return;
    for (unsigned i = 0; i < samples; ++i) {
        unsigned next = (head + 1) % PCM_CAP;
        if (next == tail) break;
        pcm_ring[head] = pcm[i];
        head = next;
    }
    audio_service();
}

static bool warmup(void)
{
    const uint32_t start = now_us();
    const unsigned initial = dma_feeds;
    do { audio_service(); } while (dma_on && now_us() - start < 100000);
    return dma_on && dma_feeds - initial >= 12;
}

bool audio_start(void)
{
    if (dma_on) return true;
    CLEAR(GPIO_OE(3)) = SCL | SDA;
    CLEAR(GPIO_OUT(3)) = SCL | SDA;
    SET(PIN_MUX(7)) = 0xf0000;
    wait_us(20);
    if (codec_read(0x1c) != 0) return false;
    int format = codec_read(0x60);
    if (format != 0x80 && format != 0xc0) return false;
    codec_on = true;

    /* BU26154 map 0, 1 and 2. Bring up the DAC muted with the speaker amp off. */
    static const uint8_t configure[][2] = {
        {0x68,0x10},{0x26,0x04},{0x12,0},{0x20,0},
        {0x1c,1},{0x20,0},{0x82,0x11},{0x84,4},{0x1c,2},{0x20,4},{0x1c,0},
        {0x60,0x80},{0x62,0x80},{0x3a,2},{0x26,0x15},{0x3e,0x9f},
    };
    for (unsigned i = 0; i < sizeof configure / sizeof configure[0]; ++i)
        if (!codec_write(configure[i][0], configure[i][1])) goto failure;
    if (!dma_start()) goto failure;

    static const uint8_t dsp[][2] = {
        {0x12,0},{0x0c,1},{0,7},{0x0e,6},{0x60,0x80},{0x62,0x80},
        {0x64,0},{0x66,1},{0x58,0x20},{0x0c,5},
        {0x12,0},{0x20,9},{0x22,0},{0x24,6},{0x14,0x20},{0x68,0x10},
    };
    for (unsigned i = 0; i < sizeof dsp / sizeof dsp[0]; ++i) {
        if (!codec_write(dsp[i][0], dsp[i][1])) goto failure;
        audio_service();
    }
    if (!warmup() || !codec_write(0x20,10) || !codec_write(0x12,2) || !warmup())
        goto failure;

    if (!codec_write(0x1c,1) || !codec_write(0x82,0x11) || !codec_write(0x84,5) ||
        !codec_write(0x1c,0) || !codec_write(0x26,0x15) || !codec_write(0x3a,7) ||
        !codec_write(0x3e,0x9f) || !codec_write(0x26,0x17) || !codec_write(0x68,0))
        goto failure;
    audio_service();
    return dma_on;
failure:
    audio_stop();
    return false;
}

void audio_stop(void)
{
    if (codec_on && codec_write(0x1c,0)) {
        codec_write(0x68,0x10);
        codec_write(0x26,0x04);
        codec_write(0x12,0);
        codec_write(0x20,0);
    }
    codec_on = false;
    if (dma_on) {
        dma_on = false;
        uint32_t start = now_us();
        while (dma_queued() && now_us() - start < 50000) {}
        if (dma_queued() && !dma_reset()) SET(APBX + 0x30) = DMA_CH;
        CLEAR(SAIF) = 1;
    }
    CLEAR(GPIO_OE(3)) = SCL | SDA;
}

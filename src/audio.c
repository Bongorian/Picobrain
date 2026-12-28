#include "board.h"
#include "emulator.h"
#include <string.h>

enum {
    SAIF = 0x80042000, APBX = 0x80024000, DMA_CH = 1u << 4,
    DMA_SEMA = APBX + 0x300, DMA_NEXT = APBX + 0x2d0,
    SCL = 1u << 24, SDA = 1u << 25, DMA_DEPTH = 8, BLOCK = 256, PCM_CAP = 4096,
};
static struct Descriptor { uint32_t next, command, buffer, unused; }
    descriptors[DMA_DEPTH] DMA_BUFFER;
static uint32_t playback[DMA_DEPTH][BLOCK] DMA_BUFFER;
static int16_t pcm_ring[PCM_CAP];
static unsigned head, tail, dma_slot, dma_feeds;
static bool dma_on, codec_on, route_saved;
static uint8_t saved_route[4];
static bool feed_dma(void);
static const char *audio_failure;
static enum AudioRoute active_route;
static unsigned active_level;

/* BU26154 gain codes measured by the board reference. The final two
   speaker steps raise the analog level with the DAC below its reserved code. */
static const uint8_t speaker_gain[SPEAKER_MAX+1] = {
    0x6f, 0xa9, 0xaf, 0xb5, 0xbb, 0xc1, 0xc7, 0xcd, 0xd3, 0xd9,
    0xdf, 0xe5, 0xeb, 0xf1, 0xf6, 0xfa, 0xfe, 0xfe, 0xfe,
};

static unsigned dac_gain(enum AudioRoute route, unsigned level)
{
    if (route == AUDIO_SPEAKER) return speaker_gain[level];
    return level == HEADPHONES_MAX ? 0xfe : 0x6f + 6*level;
}

static unsigned speaker_analog(unsigned level)
{
    return level > 16 ? 7 + (level-16) : 7;
}

static const struct RouteRegister {
    uint8_t bank, reg, mask, value;
} route_registers[] = {
    {1, 0x20, 0xff, 0x00},
    {1, 0x82, 0xff, 0x11},
    {2, 0x04, 0x04, 0x04},
    {2, 0x20, 0xff, 0x04},
};
_Static_assert(sizeof saved_route == sizeof route_registers / sizeof *route_registers,
               "codec route snapshot");

static void gpio_line(uint32_t pin, bool high)
{
    /* During codec transactions the I2S stream still needs DMA tokens. */
    if (dma_on) feed_dma();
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
    wait_us(5);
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
    gpio_line(SCL, false);
    gpio_line(SDA, false);
    bool ok = i2c_clock();
    gpio_line(SDA, true);
    return ok && (MMIO(GPIO_IN(3)) & SDA);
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

static bool dma_prime(void)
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

static void dma_stop(void)
{
    if (!dma_on) return;
    dma_on = false;
    const uint32_t start = now_us();
    while (dma_queued() && now_us() - start < 50000) {}
    if (dma_queued() && !dma_reset()) SET(APBX + 0x30) = DMA_CH;
    CLEAR(SAIF) = 1;
}

static bool dma_start(void)
{
    /* A startup underrun can occur before SAIF and DMA are synchronized.
       Retry with the codec muted, and stop on an APBX bus error. */
    for (unsigned attempt = 0; attempt < 3; ++attempt) {
        if (!dma_prime()) return false;
        wait_us(250);
        if (MMIO(APBX + 0x20) & DMA_CH) {
            dma_stop();
            return false;
        }
        if (!(MMIO(SAIF + 0x10) & 0x60)) return true;
        dma_stop();
    }
    return false;
}

bool audio_active(void)
{
    return dma_on;
}

static bool dma_healthy(unsigned queued)
{
    return queued && queued <= DMA_DEPTH &&
           !(MMIO(APBX + 0x20) & DMA_CH) && !(MMIO(SAIF + 0x10) & 0x60);
}

static void stereo_copy(uint32_t *out, const int16_t *in, unsigned count)
{
    for (unsigned i = 0; i < count; ++i) {
        uint32_t sample = (uint16_t)in[i];
        out[i] = sample | sample << 16;
    }
}

static bool feed_dma(void)
{
    for (unsigned i = 0; i < DMA_DEPTH; ++i) {
        unsigned queued = dma_queued();
        if (!dma_healthy(queued)) return false;
        if (queued == DMA_DEPTH) return true;

        unsigned samples = (head-tail) & (PCM_CAP-1);
        if (samples > BLOCK) samples = BLOCK;
        unsigned linear = PCM_CAP-tail;
        if (linear > samples) linear = samples;
        uint32_t *out = playback[dma_slot];
        stereo_copy(out, pcm_ring+tail, linear);
        stereo_copy(out+linear, pcm_ring, samples-linear);
        memset(out+samples, 0, (BLOCK-samples) * sizeof *out);
        tail = (tail+samples) % PCM_CAP;
        publish_dma();
        unsigned remaining = dma_queued();
        if (!dma_healthy(remaining) || remaining > queued) return false;
        MMIO(DMA_SEMA) = 1;
        dma_slot = (dma_slot + 1) % DMA_DEPTH;
        ++dma_feeds;
    }
    return true;
}

void audio_service(void)
{
    if (dma_on && !feed_dma()) audio_stop();
}

bool audio_can_frame(void)
{
    return !dma_on || ((tail-head-1) & (PCM_CAP-1)) >= AUDIO_RATE/50;
}

void audio_push(const int16_t *pcm, unsigned samples)
{
    if (!dma_on) return;
    const unsigned free = (tail-head-1) & (PCM_CAP-1);
    if (samples > free) samples = free;
    unsigned linear = PCM_CAP-head;
    if (linear > samples) linear = samples;
    memcpy(pcm_ring+head, pcm, linear * sizeof *pcm);
    memcpy(pcm_ring, pcm+linear, (samples-linear) * sizeof *pcm);
    head = (head+samples) % PCM_CAP;
    audio_service();
}

static bool warmup(void)
{
    const uint32_t start = now_us();
    const unsigned initial = dma_feeds;
    do {
        if (!feed_dma()) return false;
    } while (now_us() - start < 100000);
    return dma_feeds - initial >= 12;
}

static bool select_dac_route(void)
{
    for (unsigned i = 0; i < sizeof saved_route; ++i) {
        const struct RouteRegister *r = &route_registers[i];
        if (!codec_write(0x1c, r->bank)) return false;
        int old = codec_read(r->reg);
        if (old < 0) return false;
        saved_route[i] = old;
    }
    route_saved = true;
    for (unsigned i = 0; i < sizeof saved_route; ++i) {
        const struct RouteRegister *r = &route_registers[i];
        unsigned value = (saved_route[i] & ~r->mask) | r->value;
        if (!codec_write(0x1c, r->bank) || !codec_write(r->reg, value)) return false;
    }
    return codec_write(0x1c, 0);
}

static bool restore_dac_route(void)
{
    if (!route_saved) return true;
    bool ok = true;
    for (unsigned i = 0; i < sizeof saved_route; ++i) {
        const struct RouteRegister *r = &route_registers[i];
        if (!codec_write(0x1c, r->bank) || !codec_write(r->reg, saved_route[i]))
            ok = false;
    }
    ok &= codec_write(0x1c, 0);
    if (ok) route_saved = false;
    return ok;
}

static bool stop_codec(void)
{
    if (!codec_write(0x1c, 0)) return false;
    bool ok = codec_write(0x68, 0x10);
    int amp = codec_read(0x26);
    ok &= codec_write(0x26, amp < 0 ? 4 : amp & ~2);
    /* Switch off the amplifiers before dropping their supply. */
    if (!codec_write(0x20, 0x0a)) return false;
    ok &= codec_write(0x12, 0x00);
    ok &= codec_write(0x22, 0x00);
    ok &= codec_write(0x24, 0x00);
    ok &= codec_write(0x20, 0x00);
    return restore_dac_route() && ok;
}

bool audio_start(enum AudioRoute route, unsigned level)
{
    if (dma_on) return true;
    audio_failure = "INVALID AUDIO SETTING";
    if (route != AUDIO_SPEAKER && route != AUDIO_HEADPHONES) return false;
    const bool speaker = route == AUDIO_SPEAKER;
    if (level > (speaker ? SPEAKER_MAX : HEADPHONES_MAX)) return false;
    const int gain = dac_gain(route, level);
    const int analog = speaker_analog(level);
    audio_failure = "CODEC STOP FAILED";
    if (codec_on) {
        audio_stop();
        if (codec_on) return false;
    }
    CLEAR(GPIO_OE(3)) = SCL | SDA;
    CLEAR(GPIO_OUT(3)) = SCL | SDA;
    SET(PIN_MUX(7)) = 0xf0000;
    wait_us(20);
    audio_failure = "CODEC NOT RESPONDING";
    if ((MMIO(GPIO_IN(3)) & (SCL | SDA)) != (SCL | SDA) || codec_read(0x1c) != 0) return false;
    int format = codec_read(0x60);
    if (format != 0x80 && format != 0xc0) return false;
    codec_on = true;

    /* Ensure both amplifiers are off and the output is muted before routing. */
    audio_failure = "CODEC SETUP FAILED";
    int amp = codec_read(0x26), power = codec_read(0x20);
    if (amp < 0 || power < 0 || !codec_write(0x68, 0x10) ||
        !codec_write(0x26, amp & ~2) || !codec_write(0x20, power & 0x3f))
        goto failure;
    static const uint8_t configure[][2] = {
        {0x12,0},{0x1c,1},{0x84,4},{0x1c,0},{0x60,0x80},{0x62,0x80},{0x3a,2},
    };
    for (unsigned i = 0; i < sizeof configure / sizeof configure[0]; ++i)
        if (!codec_write(configure[i][0], configure[i][1])) goto failure;
    if (!select_dac_route() || !codec_write(0x26, route == AUDIO_SPEAKER ? 0x15 : 4) ||
        !codec_write(0x3e, gain))
        goto failure;
    audio_failure = "DMA START FAILED";
    if (!dma_start()) goto failure;
    audio_failure = "AUDIO SETUP FAILED";

    static const uint8_t dsp[][2] = {
        {0x12,0},{0x0c,1},{0,7},{0x0e,6},{0x60,0x80},{0x62,0x80},
        {0x64,0},{0x66,1},{0x58,0x20},{0x0c,5},
        {0x12,0},{0x20,9},{0x22,0},{0x24,6},{0x14,0x20},{0x68,0x10},
    };
    for (unsigned i = 0; i < sizeof dsp / sizeof dsp[0]; ++i)
        if (!codec_write(dsp[i][0], dsp[i][1]) || !feed_dma()) goto failure;
    if (!warmup() || !codec_write(0x20,10) || !codec_write(0x12,2) || !warmup())
        goto failure;

    const unsigned final_power = route == AUDIO_HEADPHONES ? 0xca : 10;
    const unsigned final_amp = route == AUDIO_HEADPHONES ? 4 : 0x17;
    if (route == AUDIO_SPEAKER && (!codec_write(0x1c,1) || !codec_write(0x82,0x11) ||
        !codec_write(0x84,5) || codec_read(0x82) != 0x11 || codec_read(0x84) != 5 ||
        !codec_write(0x1c,0) || !codec_write(0x26,0x15) || !codec_write(0x3a,analog) || codec_read(0x3a) != analog))
        goto failure;
    if (!codec_write(0x20,final_power) || !codec_write(0x26,final_amp) ||
        !codec_write(0x3e,gain) || codec_read(0x20) != (int)final_power ||
        codec_read(0x26) != (int)final_amp || codec_read(0x3e) != gain || !feed_dma() ||
        !codec_write(0x68,0))
        goto failure;
    int mute = codec_read(0x68);
    if (mute < 0 || (mute & 0x10) || !feed_dma()) goto failure;
    active_route = route;
    active_level = level;
    audio_failure = NULL;
    return true;
failure:
    audio_stop();
    return false;
}

void audio_set_level(unsigned level)
{
    const bool speaker = active_route == AUDIO_SPEAKER;
    if (!dma_on || level > (speaker ? SPEAKER_MAX : HEADPHONES_MAX) || level == active_level)
        return;
    const int gain = dac_gain(active_route, level);
    const int analog = speaker_analog(level);
    if ((speaker && analog != (int)speaker_analog(active_level) &&
         (!codec_write(0x3a, analog) || codec_read(0x3a) != analog)) ||
        (gain != (int)dac_gain(active_route, active_level) &&
         (!codec_write(0x3e, gain) || codec_read(0x3e) != gain)) ||
        !feed_dma()) {
        audio_stop();
        return;
    }
    active_level = level;
}

void audio_stop(void)
{
    if (codec_on && (stop_codec() || stop_codec())) codec_on = false;
    dma_stop();
    CLEAR(GPIO_OE(3)) = SCL | SDA;
}

const char *audio_test(enum AudioRoute route, unsigned level)
{
    enum { TONE_BLOCKS = 80, TONE_CYCLE = AUDIO_RATE / 441 };
    if (!level) return "TURN UP VOLUME TO TEST";
    if (dma_on) audio_stop();
    if (!audio_start(route, level)) return audio_failure;

    /* Play a 441 Hz triangle with short fades through the same PCM ring
       and output chain used for cartridges, with the game paused. */
    const uint32_t start = now_us();
    const unsigned initial = dma_feeds;
    unsigned remaining = TONE_BLOCKS, phase = 0;
    bool complete = false;
    do {
        if (remaining && ((tail-head-1) & (PCM_CAP-1)) >= BLOCK) {
            for (unsigned i = 0; i < BLOCK; ++i) {
                int triangle = (int)(phase < TONE_CYCLE/2 ? phase : TONE_CYCLE-phase) - TONE_CYCLE/4;
                unsigned fade = remaining == TONE_BLOCKS ? i :
                                remaining == 1 ? BLOCK-1-i : BLOCK;
                pcm_ring[head] = triangle * 320 * (int)fade / BLOCK;
                head = (head+1) % PCM_CAP;
                if (++phase == TONE_CYCLE) phase = 0;
            }
            --remaining;
        }
        if (!feed_dma()) break;
        /* Count the trailing silence as well, so the DMA has retired the
           last tone block before the codec is muted again. */
        complete = dma_feeds - initial >= TONE_BLOCKS + DMA_DEPTH;
    } while (!complete && now_us() - start < 1500000);
    audio_stop();
    if (codec_on || dma_queued()) return "AUDIO STOP FAILED";
    return complete ? "TONE PLAYBACK COMPLETE" : "AUDIO STREAM STOPPED";
}

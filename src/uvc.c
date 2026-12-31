#include "board.h"
#include "uvc.h"
#include <string.h>

/* i.MX28 RM chapter 31, USB device controller in polled mode. */
#define USB_REG(offset) MMIO(0x80080000u + (offset))
#define USB_PHY 0x8007c000u
#define BUS_ADDRESS(pointer) ((uint32_t)(uintptr_t)(pointer))
enum {
    CMD = 0x140, STATUS = 0x144, INTERRUPT = 0x148, ADDRESS = 0x154,
    LIST = 0x158, PORT = 0x184, MODE = 0x1a8, SETUP = 0x1ac,
    PRIME = 0x1b0, FLUSH = 0x1b4, BUSY = 0x1b8, COMPLETE = 0x1bc,
    EP0_CONTROL = 0x1c0, EP1_CONTROL = 0x1c4,
    BUS_RESET = 1u << 6, SETUP_TRIPWIRE = 1u << 13,
    OUT = 0, CONTROL_IN = 1, VIDEO_IN = 3,
    CONTROL_BITS = 0x10001, VIDEO_BIT = 0x20000,
    TERMINATE = 1, ACTIVE = 1u << 7, INTERRUPT_ON_COMPLETION = 1u << 15, TRANSFER_ERROR = 0x68,
    EP_TX_ENABLE = 1u << 23, EP_TX_RESET_TOGGLE = 1u << 22,
    EP_TX_BULK = 2u << 18, EP_TX_STALL = 1u << 16,
    HIGH_SPEED = 2u << 26, SPEED_MASK = 3u << 26,
    CONTROL_BYTES = 26, PACKET_DATA = 4096,
};

struct Transfer {
    uint32_t next, token, pages[5], reserved;
};

struct Queue {
    uint32_t capabilities, current;
    struct Transfer overlay;
    uint32_t setup[2], reserved[4];
};

struct VideoPacket {
    uint16_t pad;
    uint8_t header[2];
    uint32_t pairs[PACKET_DATA/4];
};

_Static_assert(sizeof(struct Queue) == 64 && offsetof(struct Queue, setup) == 40,
               "i.MX28 device queue layout");
_Static_assert(sizeof(struct Transfer) == 32, "i.MX28 transfer layout");
_Static_assert(offsetof(struct VideoPacket, pairs) == 4, "aligned YUY2 DMA payload");

static volatile struct Queue queue[4] DMA_BUFFER __attribute__((aligned(2048)));
static volatile struct Transfer transfer[4] DMA_BUFFER;
static uint8_t control_in[256] DMA_BUFFER;
static uint8_t control_out[64] DMA_BUFFER;
static struct VideoPacket packets[2] DMA_BUFFER;
static struct Video frame;

static struct {
    bool open, configured, committed, setup_pending, high_speed, sending;
    bool video_in_flight, timing_marker, repeat_pairs;
    uint8_t set_selector, fid, request_error;
    uint16_t frame_number;
    uint32_t setup[2], next_frame;
    unsigned x, y, packet_slot, packet_length;
} stream;

#define LE16(n) ((n) & 255), (((n) >> 8) & 255)
#define LE32(n) LE16(n), LE16((n) >> 16)
enum { HS_W = 320, HS_H = 240, HS_FPS = 30, HS_INTERVAL = 333333,
       FS_W = 160, FS_H = 120, FS_FPS = 10, FS_INTERVAL = 1000000,
       CONFIG_SIZE = 159 };

/* A single uncompressed YUY2 format, with one fixed frame size per bus speed.
   The bulk endpoint is active on alternate setting zero. */
#define CONFIG(descriptor, width, height, fps, interval, packet) \
    9, descriptor, LE16(CONFIG_SIZE), 2, 1, 0, 0x80, 250, \
    8, 11, 0, 2, 0x0e, 3, 0, 0, \
    9, 4, 0, 0, 0, 0x0e, 1, 0, 0, \
    13, 0x24, 1, LE16(0x0100), LE16(40), LE32(48000000), 1, 1, \
    18, 0x24, 2, 1, LE16(0x0201), 0, 0, LE16(0), LE16(0), LE16(0), 3, 0, 0, 0, \
    9, 0x24, 3, 2, LE16(0x0101), 0, 1, 0, \
    9, 4, 1, 0, 1, 0x0e, 2, 0, 0, \
    14, 0x24, 1, 1, LE16(77), 0x81, 0, 2, 0, 0, 0, 1, 0, \
    27, 0x24, 4, 1, 1, 'Y','U','Y','2', 0,0,0x10,0,0x80,0,0,0xaa,0,0x38,0x9b,0x71, \
        16, 1, 0, 0, 0, 0, \
    30, 0x24, 5, 1, 0, LE16(width), LE16(height), LE32((width)*(height)*16*(fps)), \
        LE32((width)*(height)*16*(fps)), LE32((width)*(height)*2), LE32(interval), 1, LE32(interval), \
    6, 0x24, 0x0d, 1, 1, 4, \
    7, 5, 0x81, 2, LE16(packet), 0

static const uint8_t high_config[] = { CONFIG(2, HS_W, HS_H, HS_FPS, HS_INTERVAL, 512) };
static const uint8_t full_config[] = { CONFIG(2, FS_W, FS_H, FS_FPS, FS_INTERVAL, 64) };
static const uint8_t other_full[] = { CONFIG(7, FS_W, FS_H, FS_FPS, FS_INTERVAL, 64) };
static const uint8_t other_high[] = { CONFIG(7, HS_W, HS_H, HS_FPS, HS_INTERVAL, 512) };
_Static_assert(sizeof high_config == CONFIG_SIZE && sizeof full_config == CONFIG_SIZE,
               "UVC configuration total length");

static uint32_t endpoint_bit(unsigned endpoint)
{
    return UINT32_C(1) << (endpoint/2 + (endpoint & 1)*16);
}

static void submit(unsigned endpoint, void *buffer, unsigned length)
{
    const uint32_t address = BUS_ADDRESS(buffer);
    const uint32_t page = address & ~UINT32_C(4095);
    transfer[endpoint] = (struct Transfer){.next = TERMINATE,
        .token = length << 16 | INTERRUPT_ON_COMPLETION | ACTIVE,
        .pages = {address, page+4096, page+8192, page+12288, page+16384}};
    queue[endpoint].overlay.next = BUS_ADDRESS(&transfer[endpoint]);
    queue[endpoint].overlay.token = 0;
    publish_dma();
}

static void reply(const void *data, unsigned size, unsigned length)
{
    if (size > length) size = length;
    if (size) memcpy(control_in, data, size);
    submit(OUT, control_out, 0);
    submit(CONTROL_IN, control_in, size);
    USB_REG(PRIME) = CONTROL_BITS;
}

static void acknowledge(void)
{
    submit(CONTROL_IN, control_in, 0);
    USB_REG(PRIME) = endpoint_bit(CONTROL_IN);
}

static void discard_video(void)
{
    stream.sending = stream.video_in_flight = false;
    stream.packet_length = 0;
}

static void abort_video(void)
{
    if ((USB_REG(PRIME) | USB_REG(BUSY)) & VIDEO_BIT) USB_REG(FLUSH) = VIDEO_BIT;
    discard_video();
    stream.committed = false;
}

static bool descriptor(unsigned value, unsigned length)
{
    /* pid.codes shared test VID/PID. This mode is for local experiments. */
    static const uint8_t device[] = {
        18, 1, LE16(0x0200), 0xef, 2, 1, 64, LE16(0x1209), LE16(0x0002),
        LE16(0x0100), 0, 1, 0, 1
    };
    static const uint8_t qualifier[] = { 10, 6, LE16(0x0200), 0xef, 2, 1, 64, 1, 0 };
    static const uint8_t language[] = { 4, 3, 9, 4 };
    static const uint8_t name[] = {
        28, 3, 'P',0,'i',0,'c',0,'o',0,'b',0,'r',0,'a',0,'i',0,'n',0,' ',0,'U',0,'V',0,'C',0
    };
    switch (value) {
    case 0x0100: reply(device, sizeof device, length); return true;
    case 0x0200: reply(stream.high_speed ? high_config : full_config, CONFIG_SIZE, length); return true;
    case 0x0300: reply(language, sizeof language, length); return true;
    case 0x0301: reply(name, sizeof name, length); return true;
    case 0x0600: reply(qualifier, sizeof qualifier, length); return true;
    case 0x0700: reply(stream.high_speed ? other_full : other_high, CONFIG_SIZE, length); return true;
    }
    return false;
}

static bool class_request(unsigned request, unsigned type, unsigned value, unsigned index, unsigned length)
{
    if (!stream.configured) return false;
    if (!index && type == 0xa1 && value == 0x0200 && request == 0x81 && length) {
        reply(&stream.request_error, 1, length);
        stream.request_error = 0;
        return true;
    }
    if (index != 1 || (value != 0x0100 && value != 0x0200)) return false;
    if (request == 1 && type == 0x21 && length == CONTROL_BYTES) {
        stream.set_selector = value >> 8;
        submit(OUT, control_out, length);
        USB_REG(PRIME) = endpoint_bit(OUT);
        return true;
    }
    if (type != 0xa1 || !length) return false;
    const uint8_t info[] = {3}, size[] = {CONTROL_BYTES, 0};
    const uint8_t fast[] = {LE16(1), 1, 1, LE32(HS_INTERVAL), 0,0,0,0,0,0,0,0,0,0,
                            LE32(HS_W*HS_H*2), LE32(PACKET_DATA+2)};
    const uint8_t full[] = {LE16(1), 1, 1, LE32(FS_INTERVAL), 0,0,0,0,0,0,0,0,0,0,
                            LE32(FS_W*FS_H*2), LE32(PACKET_DATA+2)};
    switch (request) {
    case 0x81: case 0x82: case 0x83: case 0x84: case 0x87:
        reply(stream.high_speed ? fast : full, CONTROL_BYTES, length); return true;
    case 0x85: reply(size, sizeof size, length); return true;
    case 0x86: reply(info, sizeof info, length); return true;
    }
    return false;
}

static bool setup_request(void)
{
    const uint32_t a = stream.setup[0], b = stream.setup[1];
    const unsigned type = a & 255, request = (a >> 8) & 255;
    const unsigned value = a >> 16, index = b & 65535, length = b >> 16;
    const uint8_t zero[2] = {0};
    if ((type & 0x60) == 0x20) return class_request(request, type, value, index, length);
    if (type == 0x80 && request == 6 && length && (index == 0 || index == 0x0409))
        return descriptor(value, length);
    if (!type && request == 5 && !index && !length && value < 128) {
        USB_REG(ADDRESS) = value << 25 | 1u << 24;
    } else if (!type && request == 9 && !index && !length && value <= 1) {
        abort_video();
        stream.configured = value;
        queue[VIDEO_IN].capabilities = (stream.high_speed ? 512u : 64u) << 16 | 1u << 29;
        publish_dma();
        USB_REG(EP1_CONTROL) = value ? EP_TX_ENABLE | EP_TX_RESET_TOGGLE | EP_TX_BULK : 0;
    } else if (type == 0x80 && request == 8 && !value && !index && length == 1) {
        const uint8_t config = stream.configured;
        reply(&config, 1, length);
        return true;
    } else if (type == 0x81 && request == 10 && !value && index <= 1 && length == 1 && stream.configured) {
        reply(zero, 1, length);
        return true;
    } else if (type == 1 && request == 11 && !value && index <= 1 && !length && stream.configured) {
        /* Only alternate setting zero is advertised. */
    } else if (type == 2 && request == 1 && !value && index == 0x81 && !length && stream.configured) {
        abort_video();
        USB_REG(EP1_CONTROL) = EP_TX_ENABLE | EP_TX_RESET_TOGGLE | EP_TX_BULK;
    } else if (type >= 0x80 && type <= 0x82 && request == 0 && !value && length == 2 &&
               ((type == 0x80 && !index) || (type == 0x81 && index <= 1) ||
                (type == 0x82 && (!index || index == 0x80 || index == 0x81)))) {
        reply(zero, sizeof zero, length);
        return true;
    } else {
        return false;
    }
    acknowledge();
    return true;
}

bool uvc_open(void)
{
    if (!(MMIO(CLOCKS+0x10) & (1u << 31))) return false;
    SET(CLOCKS) = 1u << 18;
    CLEAR(0x8001c000u) = 4;
    SET(USB_PHY+0x30) = 1u << 31;
    wait_us(10);
    CLEAR(USB_PHY+0x30) = 3u << 30;
    if (!wait_clear(USB_PHY+0x30, 3u << 30, 10000)) return false;
    MMIO(USB_PHY) = 0;
    SET(USB_PHY+0x30) = 3u << 14;
    wait_us(10);
    USB_REG(CMD) = 0;
    USB_REG(CMD) = 2;
    if (!wait_clear(0x80080000u+CMD, 2, 10000)) return false;
    USB_REG(MODE) = 2 | 8;
    if ((USB_REG(MODE) & 3) != 2) return false;
    USB_REG(INTERRUPT) = 0;
    USB_REG(PORT) = 0;
    USB_REG(ADDRESS) = 0;
    for (unsigned i = 0; i < 4; ++i) queue[i] = (struct Queue){.overlay.next = TERMINATE};
    queue[OUT].capabilities = 64u << 16 | 1u << 15;
    queue[CONTROL_IN].capabilities = 64u << 16;
    publish_dma();
    USB_REG(LIST) = BUS_ADDRESS(queue);
    USB_REG(STATUS) = USB_REG(STATUS);
    USB_REG(SETUP) = USB_REG(SETUP);
    USB_REG(COMPLETE) = USB_REG(COMPLETE);
    memset(&stream, 0, sizeof stream);
    stream.open = true;
    USB_REG(CMD) = 1;
    return true;
}

void uvc_close(void)
{
    USB_REG(CMD) = 0;
    stream.open = false;
}

static void stall_control(void)
{
    stream.request_error = 7; /* Invalid request */
    USB_REG(EP0_CONTROL) |= CONTROL_BITS;
}

struct ConvertedColor {
    uint32_t chroma, luma_and_parity;
};

static struct ConvertedColor colors[1u << 16];

static __attribute__((noinline)) struct ConvertedColor convert_color(uint16_t pixel)
{
    const int r5 = pixel >> 11, g6 = pixel >> 5 & 63, b5 = pixel & 31;
    const int r = (r5 << 3) | (r5 >> 2);
    const int g = (g6 << 2) | (g6 >> 4);
    const int b = (b5 << 3) | (b5 >> 2);
    const int u = -38*r-74*g+112*b, v = 112*r-94*g-18*b;
    const unsigned y = 16 + ((66*r+129*g+25*b+128) >> 8);
    /* Bias each half coefficient so two pixels fit in independent 16-bit
       lanes. The two remainder bits restore exact pair rounding. */
    const uint32_t chroma = ((u >> 1)+16448) | (uint32_t)((v >> 1)+16448) << 16;
    const struct ConvertedColor result = {chroma, (y << 8) | (u & 1) | ((v & 1) << 16)};
    colors[pixel] = result;
    return result;
}

static inline struct ConvertedColor color(uint16_t pixel)
{
    const struct ConvertedColor cached = colors[pixel];
    return cached.luma_and_parity ? cached : convert_color(pixel);
}

static inline uint32_t yuy2_pair(uint16_t a, uint16_t b)
{
    const struct ConvertedColor first = color(a), second = color(b);
    const uint32_t chroma = first.chroma + second.chroma +
                            (first.luma_and_parity & second.luma_and_parity & 0x10001);
    return ((first.luma_and_parity >> 8) & 255) | ((second.luma_and_parity & 0xff00) << 8) |
           (chroma & 0xff00ff00);
}

static __attribute__((noinline)) void convert_repeating(uint32_t *out, const uint16_t *source,
                                                       unsigned count)
{
    const uint16_t *aligned = __builtin_assume_aligned(source, 4);
    uint32_t previous = 0, converted = 0x80108010u;
    /* Tile runs often repeat the same pair. Load both RGB565 pixels at
       once and reuse their YUY2 word until either color changes. */
    for (unsigned i = 0; i < count; ++i) {
        uint32_t pixels;
        __builtin_memcpy(&pixels, aligned + 2*i, sizeof pixels);
        if (pixels != previous) {
            previous = pixels;
            converted = yuy2_pair((uint16_t)pixels, pixels >> 16);
        }
        out[i] = converted;
    }
}

static inline void convert_pairs(uint32_t *out, const uint16_t *source, unsigned count, unsigned step)
{
    if (stream.repeat_pairs && !((uintptr_t)source & 3u))
        convert_repeating(out, source, count);
    else
        for (unsigned i = 0; i < count; ++i, source += 2*step)
            out[i] = yuy2_pair(source[0], source[step]);
}

static __attribute__((noinline)) void render_span(uint32_t *out, const uint16_t *row,
                                                  unsigned x, unsigned end, unsigned left,
                                                  unsigned width, unsigned pair_shift)
{
    const unsigned advance = 1u << pair_shift, step = advance/2;
    const unsigned right = left+width;
    if (row) {
        for (; x < end && x+step < left; x += advance) *out++ = 0x80108010u;
        if (x < end && x < left) {
            const uint16_t b = x+step < right ? row[x+step-left] : 0;
            *out++ = yuy2_pair(0, b);
            x += advance;
        }
        if (x < end && x+step < right) {
            const unsigned available = ((right-1-x-step) >> pair_shift)+1;
            const unsigned room = (end-x) >> pair_shift;
            const unsigned count = available < room ? available : room;
            convert_pairs(out, row+x-left, count, step);
            out += count;
            x += count*advance;
        }
        if (x < end && x < right) {
            *out++ = yuy2_pair(row[x-left], 0);
            x += advance;
        }
    }
    for (; x < end; x += advance) *out++ = 0x80108010u;
}

static void prepare_video_packet(void)
{
    struct VideoPacket *packet = &packets[stream.packet_slot];
    const unsigned pair_shift = stream.high_speed ? 1 : 2;
    const unsigned advance = 1u << pair_shift;
    const unsigned left = (HS_W-frame.w)/2, top = (HS_H-frame.h)/2;
    unsigned x = stream.x, y = stream.y, n = 0;
    while (n < PACKET_DATA/4 && y < HS_H) {
        const uint16_t *row = y-top < frame.h ? frame.pixels[frame.y+y-top] + frame.x : NULL;
        const unsigned room = PACKET_DATA/4-n;
        const unsigned remaining = (HS_W-x) >> pair_shift;
        const unsigned count = remaining < room ? remaining : room;
        const unsigned end = x+count*advance;
        if (row && x >= left && end-advance/2 < left+frame.w)
            convert_pairs(&packet->pairs[n], row+x-left, count, advance/2);
        else
            render_span(&packet->pairs[n], row, x, end, left, frame.w, pair_shift);
        /* Optional strip for counting source frames in a desktop recording. */
        if (stream.timing_marker && y < 8) {
            unsigned i = n;
            for (unsigned at = x; at < end; at += advance) {
                const unsigned cell = at / 16;
                const bool white = cell == 1 || cell == 19 ||
                    (cell >= 3 && cell < 19 && (stream.frame_number >> (cell-3) & 1u));
                packet->pairs[i++] = white ? 0x80eb80ebu : 0x80108010u;
            }
        }
        n += count;
        x = end;
        if (x == HS_W) {
            x = 0;
            y += advance/2;
        }
    }
    stream.x = x;
    stream.y = y;
    stream.sending = y < HS_H;
    packet->header[0] = 2;
    packet->header[1] = 0x80 | stream.fid | (stream.sending ? 0 : 2);
    stream.packet_length = n*4+2;
}

void uvc_poll(void)
{
    if (!stream.open) return;
    const uint32_t status = USB_REG(STATUS);
    if (status & BUS_RESET) {
        USB_REG(STATUS) = BUS_RESET;
        USB_REG(ADDRESS) = 0;
        USB_REG(SETUP) = USB_REG(SETUP);
        USB_REG(COMPLETE) = USB_REG(COMPLETE);
        USB_REG(FLUSH) = CONTROL_BITS | VIDEO_BIT;
        discard_video();
        stream.configured = stream.committed = stream.setup_pending = false;
        stream.set_selector = stream.request_error = 0;
        return;
    }
    if (USB_REG(SETUP) & 1) {
        USB_REG(SETUP) = 1;
        USB_REG(CMD) |= SETUP_TRIPWIRE;
        stream.setup[0] = queue[OUT].setup[0];
        stream.setup[1] = queue[OUT].setup[1];
        if (!(USB_REG(CMD) & SETUP_TRIPWIRE)) return;
        USB_REG(CMD) &= ~SETUP_TRIPWIRE;
        stream.set_selector = 0;
        stream.setup_pending = true;
    }
    if (stream.setup_pending) {
        if ((USB_REG(PRIME) | USB_REG(FLUSH)) & CONTROL_BITS) return;
        if (USB_REG(BUSY) & CONTROL_BITS) {
            USB_REG(FLUSH) = CONTROL_BITS;
            return;
        }
        stream.high_speed = (USB_REG(PORT) & SPEED_MASK) == HIGH_SPEED;
        stream.setup_pending = false;
        USB_REG(COMPLETE) = CONTROL_BITS;
        USB_REG(EP0_CONTROL) &= ~CONTROL_BITS;
        if (!setup_request()) stall_control();
    } else {
        const uint32_t completed = USB_REG(COMPLETE);
        if (completed) USB_REG(COMPLETE) = completed;
        if ((completed & endpoint_bit(OUT)) && stream.set_selector) {
            if ((transfer[OUT].token & (0x7fff0000 | TRANSFER_ERROR)) ||
                control_out[2] > 1 || control_out[3] > 1) {
                stall_control();
            } else {
                if (stream.set_selector == 2) {
                    abort_video();
                    stream.committed = true;
                    stream.next_frame = now_us();
                }
                acknowledge();
            }
            stream.set_selector = 0;
        }
        if ((completed & VIDEO_BIT) && stream.video_in_flight) {
            stream.video_in_flight = false;
            if (transfer[VIDEO_IN].token & TRANSFER_ERROR) discard_video();
        }
    }
    /* Only the other slot may be written while USB owns an in-flight packet. */
    if (!stream.packet_length && stream.sending) prepare_video_packet();
    if (stream.packet_length && !stream.video_in_flight &&
        !((USB_REG(PRIME) | USB_REG(FLUSH) | USB_REG(BUSY)) & VIDEO_BIT)) {
        submit(VIDEO_IN, packets[stream.packet_slot].header, stream.packet_length);
        USB_REG(PRIME) = VIDEO_BIT;
        stream.video_in_flight = true;
        stream.packet_slot ^= 1;
        stream.packet_length = 0;
    }
}

bool uvc_frame_due(uint32_t now)
{
    return stream.committed && !stream.sending && !stream.packet_length && !stream.video_in_flight &&
           (int32_t)(now-stream.next_frame) >= 0 &&
           !((USB_REG(PRIME) | USB_REG(FLUSH) | USB_REG(BUSY)) & VIDEO_BIT);
}

static bool repeated_pairs(const struct Video *source)
{
    unsigned matches = 0, total = 0;
    /* Sample several scanlines at different tile offsets. Leave the simpler
       conversion loop in use for frames with little repetition. */
    for (unsigned band = 0; band < 4; ++band) {
        const uint16_t *row = source->pixels[source->y + source->h*(2*band+1)/8] + source->x;
        for (unsigned x = 2*band; x+3 < source->w; x += 16) {
            matches += row[x] == row[x+2] && row[x+1] == row[x+3];
            ++total;
        }
    }
    return matches*3 > total;
}

void uvc_frame(const struct Video *source, uint32_t now, bool timing_marker)
{
    if (!uvc_frame_due(now) || !source->w || !source->h) return;
    frame = *source;
    stream.repeat_pairs = stream.high_speed && repeated_pairs(source);
    stream.x = stream.y = 0;
    stream.timing_marker = timing_marker;
    ++stream.frame_number;
    stream.fid ^= 1;
    stream.sending = true;
    const unsigned period = (stream.high_speed ? HS_INTERVAL : FS_INTERVAL) / 10;
    /* Keep the output cadence on PAL too, where rendered frames start every
       20 ms. When the host backs up, resume without sending stale frames. */
    if (now-stream.next_frame >= period) stream.next_frame = now;
    stream.next_frame += period;
}

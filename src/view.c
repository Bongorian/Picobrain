#include "view.h"
#include <string.h>

enum {
    CASE = 0x1927, INK = 0x1064, FRAME = 0x326c, PALE = 0xf712,
    PAPER = 0xff38, PAPER_SHADE = 0xe6b1, FOLD = 0x9c4c,
    PAD = 0x2149, GRID = 0x2a0c, ACCENT = 0x7fe9, TEXT = 0xdedb,
};

static void box(uint16_t *fb, unsigned x, unsigned y, unsigned w, unsigned h, uint16_t color)
{
    uint16_t *start = fb + landscape_index(x + w - 1, y);
    for (unsigned col = 0; col < w; ++col) {
        uint16_t *row = start + (size_t)col * LCD_W;
        for (unsigned i = 0; i < h; ++i) row[i] = color;
    }
}

/* Each column contains seven pixels, top at bit 0. */
static const uint8_t glyphs[][5] = {
    {0x3e,0x51,0x49,0x45,0x3e}, {0,0x42,0x7f,0x40,0},
    {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4b,0x31},
    {0x18,0x14,0x12,0x7f,0x10}, {0x27,0x45,0x45,0x45,0x39},
    {0x3c,0x4a,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1e},
    {0x7e,0x11,0x11,0x11,0x7e}, {0x7f,0x49,0x49,0x49,0x36},
    {0x3e,0x41,0x41,0x41,0x22}, {0x7f,0x41,0x41,0x22,0x1c},
    {0x7f,0x49,0x49,0x49,0x41}, {0x7f,0x09,0x09,0x09,0x01},
    {0x3e,0x41,0x49,0x49,0x7a}, {0x7f,0x08,0x08,0x08,0x7f},
    {0,0x41,0x7f,0x41,0}, {0x20,0x40,0x41,0x3f,0x01},
    {0x7f,0x08,0x14,0x22,0x41}, {0x7f,0x40,0x40,0x40,0x40},
    {0x7f,0x02,0x0c,0x02,0x7f}, {0x7f,0x04,0x08,0x10,0x7f},
    {0x3e,0x41,0x41,0x41,0x3e}, {0x7f,0x09,0x09,0x09,0x06},
    {0x3e,0x41,0x51,0x21,0x5e}, {0x7f,0x09,0x19,0x29,0x46},
    {0x46,0x49,0x49,0x49,0x31}, {1,1,0x7f,1,1},
    {0x3f,0x40,0x40,0x40,0x3f}, {0x1f,0x20,0x40,0x20,0x1f},
    {0x3f,0x40,0x38,0x40,0x3f}, {0x63,0x14,0x08,0x14,0x63},
    {7,8,0x70,8,7}, {0x61,0x51,0x49,0x45,0x43},
};

static void label(uint16_t *fb, unsigned x, unsigned y, const char *s, uint16_t color, unsigned size)
{
    for (; *s; ++s, x += 6 * size) {
        const uint8_t *g;
        if (*s >= '0' && *s <= '9') g = glyphs[*s - '0'];
        else if (*s >= 'A' && *s <= 'Z') g = glyphs[*s - 'A' + 10];
        else continue;
        for (unsigned i = 0; i < 5; ++i)
            for (unsigned j = 0; j < 7; ++j)
                if (g[i] & (1u << j))
                    box(fb, x+i*size, y+j*size, size, size, color);
    }
}

void view_background(uint16_t *fb, bool running)
{
    box(fb, 0, 0, PORTRAIT_W, PORTRAIT_H, CASE);
    box(fb, TV_X-4, TV_Y-4, TV_W+8, TV_H+8, FRAME);
    box(fb, TV_X, TV_Y, TV_W, TV_H, INK);
    if (!running) {
        label(fb, 195, 136, "PICO", TEXT, 4);
        label(fb, 151, 186, "STORY BIN REQUIRED", TEXT, 2);
    }
    label(fb, BOOK_X, 317, "STORYWARE", TEXT, 2);
    label(fb, PAD_X, 597, "TOUCH PAD", TEXT, 2);
    view_audio(fb, false);
}

void view_book(uint16_t *fb, const uint16_t *page, unsigned number)
{
    const char count[] = {'P','A','G','E',' ',(char)('0' + number),0};
    box(fb, 394, 316, 72, 16, CASE);
    label(fb, 394, 317, count, TEXT, 2);
    if (!page) {
        box(fb, BOOK_X, BOOK_Y, BOOK_W, BOOK_H, PAPER_SHADE);
        box(fb, BOOK_X+4, BOOK_Y+3, BOOK_W/2-4, BOOK_H-9, PAPER);
        box(fb, BOOK_X+BOOK_W/2, BOOK_Y+3, BOOK_W/2-4, BOOK_H-9, PAPER);
        box(fb, BOOK_X+BOOK_W/2-1, BOOK_Y+3, 2, BOOK_H-9, FOLD);
        return;
    }
    for (unsigned x = 0; x < BOOK_W; ++x) {
        uint16_t *out = fb + landscape_index(BOOK_X+x, BOOK_Y);
        const uint16_t *in = page + x;
        for (unsigned y = 0; y < BOOK_H; ++y, in += BOOK_W) out[y] = *in;
    }
}

static uint16_t pad_pixel(unsigned x, unsigned y)
{
    if (x == 0 || x == PAD_W - 1 || y == 0 || y == PAD_H - 1) return FRAME;
    return (x % 28 == 2 && y % 28 == 0) ? GRID : PAD;
}

void view_pad(uint16_t *fb)
{
    for (unsigned x = 0; x < PAD_W; ++x) {
        uint16_t *out = fb + landscape_index(PAD_X+x, PAD_Y);
        for (unsigned y = 0; y < PAD_H; ++y) out[y] = pad_pixel(x, y);
    }
}

void view_pen(uint16_t *fb, struct Point p, bool erase)
{
    for (int dx = -10; dx <= 10; ++dx) {
        const unsigned x = p.x + dx - PAD_X;
        if (x >= PAD_W) continue;
        uint16_t *out = fb + landscape_index(PAD_X+x, PAD_Y);
        for (int dy = -10; dy <= 10; ++dy) {
            unsigned y = p.y + dy - PAD_Y;
            int r = dx * dx + dy * dy;
            if (y < PAD_H && ((r <= 100 && r >= 58) || r <= 4))
                out[y] = erase ? pad_pixel(x,y) : ACCENT;
        }
    }
}

void view_video(uint16_t *fb, const struct Video *v)
{
    /* Output pixels describe a 4:3 television, independent of VDP mode. */
    const unsigned h = TV_H, w = h * 4 / 3;
    const unsigned dx = TV_X + (TV_W - w) / 2;
    unsigned rows[TV_H];
    for (unsigned y = 0; y < h; ++y)
        rows[y] = v->y + y * v->h / h;
    for (unsigned x = 0; x < w; ++x) {
        unsigned sx = v->x + x * v->w / w;
        uint16_t *out = fb + landscape_index(dx + x, TV_Y);
        for (unsigned y = 0; y < h; ++y)
            out[y] = v->pixels[rows[y]][sx];
    }
}

void view_audio(uint16_t *fb, bool audible)
{
    box(fb, 358, 596, 108, 16, CASE);
    label(fb, audible ? 370 : 358, 597, audible ? "SOUND ON" : "SOUND OFF", audible ? ACCENT : TEXT, 2);
}

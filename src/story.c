#include "story.h"

enum { HEADER_SIZE = 48 };

static uint32_t read32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static bool read_pages(const uint16_t **pages, const uint8_t *bytes, size_t size,
                       unsigned table, size_t next)
{
    for (unsigned i = 0; i < STORY_PAGES; ++i) {
        const uint32_t offset = read32(bytes + table + 4 * i);
        if (!offset) continue;
        if (offset != next || BOOK_PAGE_SIZE > size - next) return false;
        pages[i] = (const uint16_t *)(const void *)(bytes + offset);
        next += BOOK_PAGE_SIZE;
    }
    return next == size;
}

bool story_book(struct Story *story, const void *data, size_t size)
{
    const uint8_t *bytes = data;
    const uint16_t *pages[STORY_PAGES] = {0};
    if (!bytes || size <= BOOK_HEADER_SIZE || size > BOOK_LIMIT ||
        read32(bytes) != 0x314b4250 || read32(bytes + 4) != size ||
        !read_pages(pages, bytes, size, 8, BOOK_HEADER_SIZE))
        return false;
    for (unsigned i = 0; i < STORY_PAGES; ++i)
        story->pages[i] = pages[i];
    return true;
}

bool story_open(struct Story *story, const void *data, size_t size)
{
    const uint8_t *bytes = data;
    struct Story result = {.right = 4095, .top = 4095};

    *story = result;
    if (!bytes || size < HEADER_SIZE || size > STORY_LIMIT ||
        read32(bytes) != 0x314f4350 || read32(bytes + 4) != size)
        return false;
    const uint32_t rom_size = read32(bytes + 8);
    if (rom_size < 0x200 || rom_size > ROM_LIMIT || rom_size > size - HEADER_SIZE)
        return false;
    size_t next = (HEADER_SIZE + rom_size + 3u) & ~3u;
    if (next > size || !read_pages(result.pages, bytes, size, 12, next))
        return false;

    const uint32_t h = read32(bytes + 40);
    const uint32_t v = read32(bytes + 44);
    result.left = h & 0xffff;
    result.right = h >> 16;
    result.bottom = v & 0xffff;
    result.top = v >> 16;
    if (result.left >= result.right || result.right > 4095 ||
        result.bottom >= result.top || result.top > 4095)
        return false;
    result.rom = bytes + HEADER_SIZE;
    result.rom_size = rom_size;
    *story = result;
    return true;
}

static unsigned scale(unsigned value, unsigned low, unsigned high, unsigned end)
{
    if (value <= low) return 0;
    if (value >= high) return end;
    return (value - low) * end / (high - low);
}

struct Point portrait_touch(const struct Story *s, unsigned rx, unsigned ry)
{
    /* Clockwise rotation. Native X becomes portrait Y and SH5 raw Y
       already grows upwards, towards portrait X. */
    return (struct Point){
        scale(ry, s->bottom, s->top, PORTRAIT_W - 1),
        scale(rx, s->left, s->right, PORTRAIT_H - 1),
    };
}

static int calibration_det(const struct Calibration *c)
{
    const int dx = c->raw[1][0]-c->raw[0][0], dy = c->raw[1][1]-c->raw[0][1];
    const int ex = c->raw[2][0]-c->raw[0][0], ey = c->raw[2][1]-c->raw[0][1];
    return dx*ey - dy*ex;
}

bool calibration_valid(const struct Calibration *c)
{
    for (unsigned i = 0; i < 3; ++i)
        if (c->raw[i][0] > 4095 || c->raw[i][1] > 4095) return false;
    int area = calibration_det(c);
    return area >= 512*512 || area <= -512*512;
}

static unsigned clamp_axis(int64_t coordinate, unsigned limit)
{
    if (coordinate < 0) return 0;
    if (coordinate >= limit) return limit-1;
    return coordinate;
}

struct Point calibrated_touch(const struct Calibration *c, unsigned rx, unsigned ry)
{
    const int dx = c->raw[1][0]-c->raw[0][0], dy = c->raw[1][1]-c->raw[0][1];
    const int ex = c->raw[2][0]-c->raw[0][0], ey = c->raw[2][1]-c->raw[0][1];
    const int x = (int)rx-c->raw[0][0], y = (int)ry-c->raw[0][1];
    const int determinant = calibration_det(c);
    if (!determinant) return (struct Point){0};
    return (struct Point){
        clamp_axis(CAL_LEFT + (int64_t)(x*ey-y*ex)*(CAL_RIGHT-CAL_LEFT)/determinant,
                   PORTRAIT_W),
        clamp_axis(CAL_TOP + (int64_t)(dx*y-dy*x)*(CAL_BOTTOM-CAL_TOP)/determinant,
                   PORTRAIT_H),
    };
}

size_t landscape_index(unsigned x, unsigned y)
{
    return (size_t)(LCD_H - 1 - x) * LCD_W + y;
}

struct Rect rect_union(struct Rect a, struct Rect b)
{
    if (!a.w) return b;
    if (!b.w) return a;
    const unsigned x = a.x < b.x ? a.x : b.x;
    const unsigned y = a.y < b.y ? a.y : b.y;
    const unsigned right = a.x + a.w > b.x + b.w ? a.x + a.w : b.x + b.w;
    const unsigned bottom = a.y + a.h > b.y + b.h ? a.y + a.h : b.y + b.h;
    return (struct Rect){x, y, right-x, bottom-y};
}

KeyMask portrait_keys(KeyMask keys)
{
    return (keys & ~UINT64_C(15)) | ((keys & KEY_UP) << 3) |
           ((keys & KEY_RIGHT) >> 2) | ((keys & KEY_DOWN) << 1) |
           ((keys & KEY_LEFT) >> 2);
}

static enum Surface hit(struct Point p)
{
    if (p.x >= BOOK_X && p.x < BOOK_X + BOOK_W &&
        p.y >= BOOK_Y && p.y < BOOK_Y + BOOK_H)
        return SURFACE_BOOK;
    if (p.x >= PAD_X && p.x < PAD_X + PAD_W &&
        p.y >= PAD_Y && p.y < PAD_Y + PAD_H)
        return SURFACE_PAD;
    return SURFACE_NONE;
}

struct Pen story_pen(struct Contact *contact, struct Touch touch)
{
    enum Surface surface = hit(touch.pos);
    if (touch.down && !contact->down)
        contact->surface = surface;
    if (!touch.down)
        contact->surface = SURFACE_NONE;
    contact->down = touch.down;
    if (contact->surface == SURFACE_NONE || surface != contact->surface)
        return (struct Pen){0};

    if (surface == SURFACE_BOOK) {
        return (struct Pen){
            0x03c + (touch.pos.x-BOOK_X) * (0x17c-0x03c) / (BOOK_W-1),
            0x2f8 + (touch.pos.y-BOOK_Y) * (0x3f3-0x2f8) / (BOOK_H-1),
            true,
        };
    }
    return (struct Pen){
        0x03c + (touch.pos.x-PAD_X) * (0x17c-0x03c) / (PAD_W-1),
        0x1fc + (touch.pos.y-PAD_Y) * (0x2f7-0x1fc) / (PAD_H-1),
        true,
    };
}

struct Touch touch_on_landscape_pad(struct Touch touch, struct Rect native_video)
{
    const unsigned x = touch.pos.y, y = LCD_H-1-touch.pos.x;
    touch.pos = (struct Point){0};
    if (native_video.w > 1 && native_video.h > 1 &&
        x >= native_video.x && x-native_video.x < native_video.w &&
        y >= native_video.y && y-native_video.y < native_video.h) {
        touch.pos.x = PAD_X + (x-native_video.x)*(PAD_W-1)/(native_video.w-1);
        touch.pos.y = PAD_Y + (y-native_video.y)*(PAD_H-1)/(native_video.h-1);
    }
    return touch;
}

unsigned page_move(unsigned page, unsigned presses, KeyMask physical)
{
    const unsigned jump = (physical >> SCAN_PAGE_FIRST) & ((1u << STORY_PAGES)-1);
    if (jump && !(jump & (jump-1))) return __builtin_ctz(jump);
    if (jump) return page;
    unsigned turn = presses & (KEY_PREV | KEY_NEXT);
    if (turn == KEY_PREV && page > 0) return page - 1;
    if (turn == KEY_NEXT && page + 1 < STORY_PAGES) return page + 1;
    return page;
}

#include "view.h"
#include <string.h>

enum {
    YELLOW = 0xfe60, NAVY = 0x214f, ORANGE = 0xf420, RED = 0xf1c2,
    GREEN = 0x052a, WHITE = 0xffff,
    INK = 0x08a8, RIM = 0x4251, PAPER = 0xef7f, PAPER_EDGE = 0xce9d,
    GUTTER = 0xb5dc, PAD_BLUE = 0x2954, GRID = 0x52d4, PAD_GUIDE = 0x8cbd,
    LOGO_W = 448, LOGO_H = 130, MENU_LOGO_W = 224, MENU_LOGO_H = 65,
};

const struct Rect view_screen = {0, 0, PORTRAIT_W, PORTRAIT_H};
const struct Rect view_tv = {TV_X, TV_Y, TV_W, TV_H};
_Static_assert(BOOK_X == PLAY_MARGIN + PLAY_EDGE && BOOK_W + 2 * PLAY_EDGE == PLAY_W,
               "book edges must align with the other panels");
struct ColorRun { uint16_t length, color; };
extern const struct ColorRun boot_mark[], menu_mark[];

#ifdef __arm__
static __attribute__((noinline)) void fill_blocks(uint16_t *out, unsigned blocks, uint32_t pair)
{
    /* Four aligned words per STM keep solid fills off the per-pixel path. */
    __asm__ volatile(
        "mov r4, %[pair]\n\t"
        "mov r5, %[pair]\n\t"
        "mov r6, %[pair]\n\t"
        "mov r7, %[pair]\n"
        "1: stmia %[out]!, {r4-r7}\n\t"
        "subs %[blocks], %[blocks], #1\n\t"
        "bne 1b"
        : [out] "+&r"(out), [blocks] "+&r"(blocks)
        : [pair] "r"(pair)
        : "r4", "r5", "r6", "r7", "cc", "memory");
}
#endif

static inline void fill_pixels(uint16_t *out, unsigned count, uint16_t color)
{
    if (count && ((uintptr_t)out & 2u)) {
        *out++ = color;
        --count;
    }
    if (count >= 2) {
        const uint32_t pair = (uint32_t)color << 16 | color;
#ifdef __arm__
        if (count >= 32) {
            unsigned blocks = count / 8;
            fill_blocks(out, blocks, pair);
            out += 8 * blocks;
            count %= 8;
        }
#endif
        uint16_t *aligned = __builtin_assume_aligned(out, 4);
        for (unsigned i = 0; i+1 < count; i += 2)
            __builtin_memcpy(aligned + i, &pair, sizeof pair);
    }
    if (count & 1) out[count-1] = color;
}

static void box(uint16_t *fb, unsigned x, unsigned y, unsigned w, unsigned h, uint16_t color)
{
    uint16_t *start = fb + landscape_index(x + w - 1, y);
    if (h == LCD_W) {
        fill_pixels(start, w*h, color);
        return;
    }
    for (unsigned col = 0; col < w; ++col, start += LCD_W)
        fill_pixels(start, h, color);
}

static void mark(uint16_t *fb, unsigned x, unsigned y, unsigned w, unsigned h,
                 const struct ColorRun *run)
{
    uint16_t *column = fb + landscape_index(x + w - 1, y);
    for (unsigned i = 0; i < w; ++i, column += LCD_W) {
        unsigned drawn = 0;
        do {
            if (run->color != YELLOW)
                fill_pixels(column + drawn, run->length, run->color);
            drawn += run++->length;
        } while (drawn < h);
    }
}

static void image(uint16_t *fb, const uint16_t *pixels, unsigned x, unsigned y,
                  unsigned width, unsigned height)
{
    for (unsigned column = 0; column < width; ++column) {
        uint16_t *out = fb + landscape_index(x+column, y);
        const uint16_t *in = pixels + column;
        for (unsigned row = 0; row < height; ++row, in += width) out[row] = *in;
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

static void draw_label(uint16_t *fb, unsigned x, unsigned y, const char *s,
                       uint16_t color, unsigned size, bool native)
{
    static const uint8_t dot[] = {0,0,0x60,0x60,0};
    static const uint8_t question[] = {2,1,0x51,9,6};
    static const uint8_t dash[] = {8,8,8,8,8};
    static const uint8_t underscore[] = {64,64,64,64,64};
    static const uint8_t tilde[] = {8,4,8,16,8};
    static const uint8_t slash[] = {0x60,0x18,0x06,1,0};
    for (; *s; ++s, x += 6 * size) {
        const uint8_t *g;
        if (*s >= '0' && *s <= '9') g = glyphs[*s - '0'];
        else if (*s >= 'A' && *s <= 'Z') g = glyphs[*s - 'A' + 10];
        else if (*s == '.') g = dot;
        else if (*s >= 'a' && *s <= 'z') g = glyphs[*s - 'a' + 10];
        else if (*s == '/') g = slash;
        else if (*s == '-') g = dash;
        else if (*s == '_') g = underscore;
        else if (*s == '~') g = tilde;
        else if (*s != ' ') g = question;
        else continue;
        for (unsigned i = 0; i < 5; ++i)
            for (unsigned j = 0; j < 7; ++j)
                if (g[i] & (1u << j)) {
                    if (native) {
                        uint16_t *out = fb + (y+j*size)*LCD_W + x+i*size;
                        for (unsigned row = 0; row < size; ++row, out += LCD_W)
                            for (unsigned col = 0; col < size; ++col) out[col] = color;
                    } else if (size == 1) fb[landscape_index(x+i, y+j)] = color;
                    else box(fb, x+i*size, y+j*size, size, size, color);
                }
    }
}

static void label(uint16_t *fb, unsigned x, unsigned y, const char *s, uint16_t color, unsigned size)
{
    draw_label(fb, x, y, s, color, size, false);
}

static unsigned label_width(const char *s, unsigned size)
{
    return *s ? (strlen(s)*6-1)*size : 0;
}

static void centered(uint16_t *fb, unsigned y, const char *s, uint16_t color, unsigned size)
{
    label(fb, (PORTRAIT_W-label_width(s, size))/2, y, s, color, size);
}

void view_boot(uint16_t *fb)
{
    box(fb, 0, 0, PORTRAIT_W, PORTRAIT_H, YELLOW);
    mark(fb, (PORTRAIT_W-LOGO_W)/2, (PORTRAIT_H-LOGO_H)/2, LOGO_W, LOGO_H, boot_mark);
    centered(fb, 527, "CHECKING CARTRIDGE", NAVY, 2);
}

void view_background(uint16_t *fb, enum LaunchMode mode, bool external_video)
{
    box(fb, 0, 0, PORTRAIT_W, PORTRAIT_H, YELLOW);
    if (external_video) return;
    box(fb, PLAY_MARGIN, TV_PANEL_Y, PLAY_W, TV_PANEL_H, NAVY);
    box(fb, PLAY_MARGIN+PLAY_EDGE, TV_PANEL_Y+PLAY_EDGE,
        PLAY_W-2*PLAY_EDGE, TV_PANEL_H-2*PLAY_EDGE, INK);
    if (mode < LAUNCH_DEMO) {
        centered(fb, 105, mode == LAUNCH_INVALID ? "CARTRIDGE ERROR" : "INSERT CARTRIDGE",
                 mode == LAUNCH_INVALID ? ORANGE : WHITE, 3);
        centered(fb, 153, "ADD ROMS TO SD /ROMS/PICO", PAPER, 2);
        centered(fb, 178, "BACK / ROM LIBRARY", PAPER, 2);
    }
    if (mode == LAUNCH_RECOVERY)
        label(fb, PLAY_MARGIN, PLAY_FOOTER_Y+4, "STORY ERROR", NAVY, 1);
}

struct Rect view_book(uint16_t *fb, const struct Story *story, unsigned number, bool external_video)
{
    const struct Rect book = story_area(SURFACE_BOOK, external_video);
    const uint16_t *page = story->pages[number];
    bool has_book = false;
    for (unsigned i = 0; i < STORY_PAGES; ++i) has_book |= story->pages[i] != NULL;

    const unsigned gap_y = book.y+book.h+PLAY_EDGE;
    box(fb, PLAY_MARGIN, book.y-PLAY_EDGE, PLAY_W, BOOK_H+2*PLAY_EDGE, NAVY);
    box(fb, PLAY_MARGIN, gap_y, PLAY_W, PLAY_GAP, YELLOW);
    if (page) {
        image(fb, page, book.x, book.y, book.w, book.h);
    } else {
        box(fb, book.x, book.y, book.w, book.h, PAPER);
        if (has_book)
            box(fb, book.x+book.w/2-1, book.y, 2, book.h, GUTTER);
        else
            centered(fb, book.y+(book.h-21)/2, "NO BOOK", NAVY, 3);
    }
    if (has_book) {
        const char count[] = {(char)('0'+number),' ','/',' ','6',0};
        centered(fb, gap_y+(PLAY_GAP-7)/2, count, NAVY, 1);
    }
    return (struct Rect){PLAY_MARGIN, book.y-PLAY_EDGE, PLAY_W, BOOK_H+2*PLAY_EDGE+PLAY_GAP};
}

void view_pad(uint16_t *fb, bool external_video)
{
    const struct Rect pad = story_area(SURFACE_PAD, external_video);
    box(fb, PLAY_MARGIN, pad.y-PLAY_EDGE, PLAY_W, pad.h+2*PLAY_EDGE, NAVY);
    box(fb, pad.x, pad.y, pad.w, pad.h, PAD_BLUE);
    const unsigned grid_x = PAD_X+(PAD_W-6*62-2)/2;
    const unsigned grid_y = pad.y+(pad.h-3*50-2)/2;
    for (unsigned x = grid_x; x <= grid_x+6*62; x += 62)
        for (unsigned y = grid_y; y <= grid_y+3*50; y += 50)
            box(fb, x, y, 2, 2, GRID);
    enum { INSET = 12, GUIDE = 9 };
    for (unsigned right = 0; right < 2; ++right) {
        const unsigned x = PAD_X+(right ? PAD_W-INSET-GUIDE : INSET);
        for (unsigned bottom = 0; bottom < 2; ++bottom) {
            const unsigned y = pad.y+(bottom ? pad.h-INSET-GUIDE : INSET);
            box(fb, x, y+(bottom ? GUIDE-1 : 0), GUIDE, 1, PAD_GUIDE);
            box(fb, x+(right ? GUIDE-1 : 0), y, 1, GUIDE, PAD_GUIDE);
        }
    }
}

struct Rect view_cursor_clear(uint16_t *fb, struct Cursor *cursor)
{
    struct Rect area = cursor->area;
    for (unsigned x = 0; x < area.w; ++x) {
        uint16_t *out = fb + landscape_index(area.x+x, area.y);
        for (unsigned y = 0; y < area.h; ++y)
            out[y] = cursor->under[x*CURSOR_SIDE+y];
    }
    cursor->area = (struct Rect){0};
    return area;
}

void view_cursor_draw(uint16_t *fb, struct Cursor *cursor, struct Point p, enum Surface surface,
                      bool pen_check, bool external_video)
{
    if (surface == SURFACE_NONE) return;
    const struct Rect clip = story_area(surface, external_video);
    if (p.x < clip.x || p.x >= clip.x+clip.w || p.y < clip.y || p.y >= clip.y+clip.h)
        return;
    const unsigned left = p.x > clip.x+CURSOR_RADIUS ? p.x-CURSOR_RADIUS : clip.x;
    const unsigned top = p.y > clip.y+CURSOR_RADIUS ? p.y-CURSOR_RADIUS : clip.y;
    const unsigned right = p.x+CURSOR_RADIUS < clip.x+clip.w ? p.x+CURSOR_RADIUS+1 : clip.x+clip.w;
    const unsigned bottom = p.y+CURSOR_RADIUS < clip.y+clip.h ? p.y+CURSOR_RADIUS+1 : clip.y+clip.h;
    const uint16_t highlight = !pen_check ? WHITE : surface == SURFACE_BOOK ? GREEN : ORANGE;
    cursor->area = (struct Rect){left, top, right-left, bottom-top};
    for (unsigned x = left; x < right; ++x) {
        uint16_t *out = fb + landscape_index(x, top);
        int dx = (int)x - (int)p.x;
        for (unsigned y = top; y < bottom; ++y) {
            int dy = (int)y - (int)p.y;
            const unsigned r = dx*dx + dy*dy;
            cursor->under[(x-left)*CURSOR_SIDE+y-top] = out[y-top];
            if ((r >= 77 && r <= 144) || r <= 4)
                out[y-top] = (r >= 96 && r <= 122) || r <= 4 ? highlight : INK;
        }
    }
}

static void digits(char *out, unsigned value, unsigned count)
{
    while (count) {
        out[--count] = '0' + value%10;
        value /= 10;
    }
}

void view_pen_check(uint16_t *fb, struct Pen pen, enum Surface surface)
{
    const struct Rect area = {104, PLAY_FOOTER_Y, 240, PORTRAIT_H-PLAY_FOOTER_Y};
    box(fb, area.x, area.y, area.w, area.h, YELLOW);
    if (surface == SURFACE_NONE) {
        centered(fb, area.y+1, "TAP BOOK OR PAD", NAVY, 2);
        return;
    }
    char text[] = "BOOK X0000 Y0000";
    if (surface == SURFACE_PAD) memcpy(text, "PAD ", 4);
    digits(text+6, pen.x, 4);
    digits(text+12, pen.y, 4);
    const unsigned x = (PORTRAIT_W-label_width(text, 2))/2;
    box(fb, x-16, area.y+5, 7, 7, surface == SURFACE_BOOK ? GREEN : ORANGE);
    label(fb, x, area.y+1, text, INK, 2);
}

struct Rect view_debug(uint16_t *fb, bool landscape, bool sampled, unsigned emu, unsigned lcd)
{
    const struct Rect area = landscape ? (struct Rect){454, 4, 22, 32} :
                                         (struct Rect){0, 24, PLAY_MARGIN, 40};
    char emu_text[] = "E ---", lcd_text[] = "L ---";
    if (sampled) {
        const unsigned limit = landscape ? 999 : 99;
        digits(emu_text+2, emu > limit ? limit : emu, 3);
        digits(lcd_text+2, lcd > limit ? limit : lcd, 3);
    }
    box(fb, area.x, area.y, area.w, area.h, YELLOW);
    if (landscape) {
        draw_label(fb, 5, 6, emu_text, INK, 1, true);
        draw_label(fb, 5, 17, lcd_text, INK, 1, true);
    } else {
        label(fb, 4, area.y+3, "E", INK, 1);
        label(fb, 1, area.y+11, emu_text+3, INK, 1);
        label(fb, 4, area.y+22, "L", INK, 1);
        label(fb, 1, area.y+30, lcd_text+3, INK, 1);
    }
    return area;
}

static inline void video_pair(uint32_t *out, const uint16_t *first,
                              const uint16_t *second, unsigned column)
{
    const uint32_t pixels = (uint32_t)second[column] << 16 | first[column];
    __builtin_memcpy(out, &pixels, sizeof pixels);
}

static void video_rows(uint16_t *out, unsigned stride, const uint16_t *xs,
                       const uint16_t *const *rows, unsigned width, unsigned height)
{
    unsigned x = 0;
    /* The panel rows are even-strided, so peel the same leading pixel
       from every column when the destination starts on a halfword. */
    if (!(stride & 1)) {
        const unsigned start = ((uintptr_t)out & 2u) != 0;
        const unsigned end = (height - start) / 2 * 2 + start;
        for (; x+3 < width; x += 4, out += 4*stride) {
            const unsigned a = xs[x], b = xs[x+1], c = xs[x+2], d = xs[x+3];
            uint16_t *col_b = out + stride;
            uint16_t *col_c = out + 2*stride;
            uint16_t *col_d = out + 3*stride;
            if (start) {
                out[0] = rows[0][a];
                col_b[0] = rows[0][b];
                col_c[0] = rows[0][c];
                col_d[0] = rows[0][d];
            }
            uint32_t *pa = __builtin_assume_aligned(out + start, 4);
            uint32_t *pb = __builtin_assume_aligned(col_b + start, 4);
            uint32_t *pc = __builtin_assume_aligned(col_c + start, 4);
            uint32_t *pd = __builtin_assume_aligned(col_d + start, 4);
            for (unsigned y = start; y < end; y += 2) {
                const uint16_t *first = rows[y], *second = rows[y+1];
                video_pair(pa++, first, second, a);
                video_pair(pb++, first, second, b);
                video_pair(pc++, first, second, c);
                video_pair(pd++, first, second, d);
            }
            if (end < height) {
                out[end] = rows[end][a];
                col_b[end] = rows[end][b];
                col_c[end] = rows[end][c];
                col_d[end] = rows[end][d];
            }
        }
    }
    for (; x < width; ++x, out += stride) {
        unsigned col = xs[x];
        for (unsigned y = 0; y < height; ++y)
            out[y] = rows[y][col];
    }
}

struct Rect view_native_area(const struct Video *v)
{
    return (struct Rect){TV_X + (TV_W-v->w)/2, TV_Y + (TV_H-v->h)/2, v->w, v->h};
}

static bool rotate_native(uint16_t *out, unsigned stride, const struct Video *v)
{
    if ((v->x | v->h | stride) & 1u || (v->w & 3u) || ((uintptr_t)out & 3u))
        return false;

    /* Native pixels are consecutive. Transpose two rows of four pixels
       using aligned words and start at the right of the source for rotation. */
    for (unsigned x = 0; x < v->w; x += 4, out += 4*stride) {
        const unsigned col = v->x+v->w-4-x;
        uint32_t *a = __builtin_assume_aligned(out, 4);
        uint32_t *b = __builtin_assume_aligned(out + stride, 4);
        uint32_t *c = __builtin_assume_aligned(out + 2*stride, 4);
        uint32_t *d = __builtin_assume_aligned(out + 3*stride, 4);
        const uint16_t (*row)[VIDEO_W] = &v->pixels[v->y];
        for (unsigned pairs = v->h/2; pairs; --pairs, row += 2) {
            uint32_t top[2], bottom[2];
            __builtin_memcpy(&top, __builtin_assume_aligned(&row[0][col], 4), sizeof top);
            __builtin_memcpy(&bottom, __builtin_assume_aligned(&row[1][col], 4), sizeof bottom);
            const uint32_t pa = (top[1] >> 16) | (bottom[1] & 0xffff0000u);
            const uint32_t pb = (top[1] & 0xffffu) | (bottom[1] << 16);
            const uint32_t pc = (top[0] >> 16) | (bottom[0] & 0xffff0000u);
            const uint32_t pd = (top[0] & 0xffffu) | (bottom[0] << 16);
            __builtin_memcpy(a++, &pa, sizeof pa);
            __builtin_memcpy(b++, &pb, sizeof pb);
            __builtin_memcpy(c++, &pc, sizeof pc);
            __builtin_memcpy(d++, &pd, sizeof pd);
        }
    }
    return true;
}

static void video_map(uint16_t *out, unsigned stride, const struct Video *v,
                      enum DisplayMode mode)
{
    static unsigned ax, ay, aw, ah;
    static enum DisplayMode previous;
    static const struct Video *source;
    static uint16_t source_x[TV_W];
    static const uint16_t *rows[TV_H];
    unsigned width = mode == DISPLAY_NATIVE ? v->w : TV_W;
    unsigned height = mode == DISPLAY_NATIVE ? v->h : TV_H;
    if (source != v || ax != v->x || ay != v->y || aw != v->w || ah != v->h || previous != mode) {
        ax = v->x; ay = v->y; aw = v->w; ah = v->h;
        source = v;
        previous = mode;
        unsigned crop_x = mode == DISPLAY_ZOOM ? aw/20 : 0;
        unsigned crop_y = mode == DISPLAY_ZOOM ? ah/20 : 0;
        for (unsigned x = 0; x < width; ++x)
            source_x[x] = ax + crop_x + (width-1-x)*(aw-2*crop_x)/width;
        for (unsigned y = 0; y < height; ++y)
            rows[y] = v->pixels[ay + crop_y + y*(ah-2*crop_y)/height];
    }
    video_rows(out, stride, source_x, rows, width, height);
}

static void compose_native(uint16_t *out, unsigned stride, const struct Video *v)
{
    const unsigned left = (TV_W-v->w+1)/2, top = (TV_H-v->h)/2;
    for (unsigned x = 0; x < TV_W; ++x) {
        uint16_t *column = out + stride*x;
        if (x < left || x >= left+v->w) {
            fill_pixels(column, TV_H, INK);
        } else {
            fill_pixels(column, top, INK);
            fill_pixels(column + top + v->h, TV_H-top-v->h, INK);
        }
    }
    out += stride*left + top;
    if (!rotate_native(out, stride, v))
        video_map(out, stride, v, DISPLAY_NATIVE);
}

void view_video_scaled(uint16_t *out, unsigned stride, const struct Video *v,
                       enum DisplayMode mode)
{
    if (!v->w || !v->h) return;
    if (mode == DISPLAY_NATIVE)
        compose_native(out, stride, v);
    else
        video_map(out, stride, v, mode);
}

void view_video_native(uint16_t *out, const struct Video *v)
{
    if (v->w && v->h && !rotate_native(out, v->h, v))
        video_map(out, v->h, v, DISPLAY_NATIVE);
}

void view_video(uint16_t *out, unsigned stride, const struct Video *v)
{
    view_video_scaled(out, stride, v, DISPLAY_FIT);
}

struct Rect view_landscape_area(const struct Video *v)
{
    const unsigned w = 2*v->w, h = 2*v->h;
    return (struct Rect){(LCD_W-w)/2, (LCD_H-h)/2, w, h};
}

void view_landscape_background(uint16_t *fb)
{
    fill_pixels(fb, LCD_W*LCD_H, YELLOW);
}

void view_landscape_video(uint16_t *fb, const struct Video *v, struct Rect area)
{
    uint16_t *row = fb + area.y*LCD_W + area.x;
    for (unsigned y = 0; y < v->h; ++y) {
        const uint16_t *source = v->pixels[v->y+y] + v->x;
        uint16_t *second = row + LCD_W;
        for (unsigned x = 0; x < v->w; ++x) {
            const uint16_t color = source[x];
            row[2*x] = row[2*x+1] = color;
            second[2*x] = second[2*x+1] = color;
        }
        row += 2*LCD_W;
    }
}

struct Rect view_landscape_packed(uint16_t *pixels, const struct Video *v, struct Rect area)
{
    const unsigned border = area.x & 1;
    const unsigned stride = area.w + 2*border;
    for (unsigned y = 0; y < v->h; ++y) {
        const uint16_t *source = v->pixels[v->y+y] + v->x;
        uint16_t *row = __builtin_assume_aligned(pixels, 4);
        uint16_t *second = __builtin_assume_aligned(row + stride, 4);
        if (border) {
            /* An odd left edge adds a yellow pixel before the first color.
               Carry its neighbor into the next aligned word. */
            uint32_t previous = YELLOW;
            for (unsigned x = 0; x < v->w; ++x) {
                const uint32_t color = source[x];
                const uint32_t pair = previous | color << 16;
                __builtin_memcpy(row + 2*x, &pair, sizeof pair);
                __builtin_memcpy(second + 2*x, &pair, sizeof pair);
                previous = color;
            }
            const uint32_t end = previous | (uint32_t)YELLOW << 16;
            __builtin_memcpy(row + 2*v->w, &end, sizeof end);
            __builtin_memcpy(second + 2*v->w, &end, sizeof end);
        } else {
            for (unsigned x = 0; x < v->w; ++x) {
                const uint32_t color = source[x];
                const uint32_t pair = color | color << 16;
                __builtin_memcpy(row + 2*x, &pair, sizeof pair);
                __builtin_memcpy(second + 2*x, &pair, sizeof pair);
            }
        }
        pixels += 2*stride;
    }
    /* The LCD API takes its window in the app's portrait coordinate space. */
    return (struct Rect){LCD_H-area.y-area.h, area.x-border, area.h, stride};
}

void view_thumbnail(uint16_t *out, const struct Video *v)
{
    unsigned w = THUMB_W, h = THUMB_W*v->h/v->w;
    if (h > THUMB_H) {
        h = THUMB_H;
        w = THUMB_H*v->w/v->h;
    }
    uint16_t columns[THUMB_W];
    for (unsigned x = 0; x < w; ++x) columns[x] = v->x+x*v->w/w;
    fill_pixels(out, THUMB_W*THUMB_H, INK);
    out += ((THUMB_H-h)/2)*THUMB_W + (THUMB_W-w)/2;
    for (unsigned y = 0; y < h; ++y, out += THUMB_W) {
        const uint16_t *row = v->pixels[v->y+y*v->h/h];
        for (unsigned x = 0; x < w; ++x) out[x] = row[columns[x]];
    }
}

void view_calibration(uint16_t *fb, unsigned step, const char *status)
{
    static const struct Point targets[] = {{CAL_LEFT, CAL_TOP}, {CAL_RIGHT, CAL_TOP},
                                            {CAL_LEFT, CAL_BOTTOM}};
    const struct Point p = targets[step];
    box(fb, 0, 0, PORTRAIT_W, PORTRAIT_H, NAVY);
    centered(fb, 42, "CALIBRATE PEN", YELLOW, 3);
    box(fb, p.x-14, p.y-14, 29, 29, WHITE);
    box(fb, p.x-11, p.y-1, 23, 3, RED);
    box(fb, p.x-1, p.y-11, 3, 23, RED);
    centered(fb, 801, status ? status : "TAP THE CROSS / BACK TO CANCEL", WHITE, 2);
}

static void slot_card(uint16_t *fb, unsigned y, const char *title,
                      const struct StatePreview *preview, bool selected)
{
    const unsigned x = 38, top = y+23;
    const uint16_t title_color = selected ? INK : WHITE;
    const uint16_t detail_color = selected ? NAVY : PAPER;
    box(fb, x-2, top-2, 2*THUMB_W+4, 2*THUMB_H+4, INK);
    label(fb, 222, y+30, title, title_color, 3);
    if (preview->kind == PREVIEW_IMAGE) {
        for (unsigned row = 0; row < THUMB_H; ++row)
            for (unsigned col = 0; col < THUMB_W; ++col) {
                uint16_t *dst = fb + landscape_index(x+2*col+1, top+2*row);
                uint16_t color = preview->pixels[row*THUMB_W+col];
                dst[0] = dst[1] = dst[LCD_W] = dst[LCD_W+1] = color;
            }
        char page[] = "PAGE 0";
        page[5] += preview->page;
        label(fb, 222, y+74, page, detail_color, 2);
        return;
    }
    static const char *const details[] = {
        [PREVIEW_EMPTY] = "EMPTY",
        [PREVIEW_OTHER_ROM] = "OTHER CARTRIDGE",
        [PREVIEW_SAVED] = "NO PREVIEW",
        [PREVIEW_UNAVAILABLE] = "SD UNAVAILABLE",
    };
    box(fb, x+74, top+49, 12, 2, GUTTER);
    label(fb, 222, y+74, details[preview->kind], detail_color, 2);
}

static void menu_button(uint16_t *fb, unsigned x, unsigned width, const char *text)
{
    box(fb, x, 774, width, 54, INK);
    box(fb, x, 826, width, 2, RIM);
    label(fb, x+(width-label_width(text, 2))/2, 794, text, WHITE, 2);
}

void view_menu(uint16_t *fb, const struct MenuView *menu)
{
    box(fb, 0, 0, PORTRAIT_W, PORTRAIT_H, NAVY);
    box(fb, 0, 0, PORTRAIT_W, 70, YELLOW);
    box(fb, 0, 70, 6, PORTRAIT_H-70, YELLOW);
    box(fb, PORTRAIT_W-6, 70, 6, PORTRAIT_H-70, YELLOW);
    box(fb, 0, PORTRAIT_H-6, PORTRAIT_W, 6, YELLOW);
    mark(fb, (PORTRAIT_W-MENU_LOGO_W)/2, 2, MENU_LOGO_W, MENU_LOGO_H, menu_mark);
    centered(fb, 80, menu->title, WHITE, 3);
    if (menu->cartridge) centered(fb, 108, menu->cartridge, PAPER_EDGE, 2);
    unsigned step = menu->row_step;
    for (unsigned i = 0; i < menu->count; ++i) {
        unsigned y = MENU_ROW_TOP + i*step;
        bool selected = i == menu->selected;
        unsigned height = step-6;
        unsigned text_y = y + (height-14)/2;
        unsigned width = menu->scroll_thumb.h ? MENU_SCROLL_X - 28 : 440;
        box(fb, 20, y, width, height, selected ? YELLOW : INK);
        box(fb, 20, y, 4, height, selected ? ORANGE : RIM);
        if (menu->previews) {
            slot_card(fb, y, menu->labels[i], &menu->previews[i], selected);
            continue;
        }
        const char *text = menu->labels[i];
        char shortened[33];
        if (menu->scroll_thumb.h && strlen(text) > sizeof shortened-1) {
            memcpy(shortened, text, sizeof shortened-3);
            memcpy(shortened+sizeof shortened-3, "..", 3);
            text = shortened;
        }
        label(fb, menu->scroll_thumb.h ? 30 : 36, text_y, text, selected ? INK : WHITE, 2);
        if (menu->values[i]) {
            const char *value = menu->values[i];
            label(fb, 441-label_width(value, 2), text_y, value, selected ? NAVY : PAPER, 2);
        }
    }
    if (menu->scroll_thumb.h) {
        struct Rect thumb = menu->scroll_thumb;
        box(fb, MENU_SCROLL_X, MENU_ROW_TOP, MENU_SCROLL_W, MENU_SCROLL_H, INK);
        box(fb, thumb.x+2, thumb.y, thumb.w-4, thumb.h, menu->scrolling ? ORANGE : YELLOW);
        for (int y = -8; y <= 8; y += 8)
            box(fb, thumb.x+8, (int)(thumb.y+thumb.h/2)+y, thumb.w-16, 2, INK);
    }
    if (menu->status) {
        box(fb, 20, 688, 440, 46, INK);
        box(fb, 20, 688, 5, 46, ORANGE);
        unsigned size = label_width(menu->status, 2) <= 408 ? 2 : 1;
        label(fb, 36, 688+(46-7*size)/2, menu->status, WHITE, size);
    }
    if (menu->hint) label(fb, 24, 662, menu->hint, PAPER, 2);
    if (!menu->root) menu_button(fb, 20, 150, "BACK");
    if (menu->prev) menu_button(fb, 182, 127, "PREV");
    if (menu->next) menu_button(fb, 321, 139, "NEXT");
}

struct Rect view_notice(uint16_t *fb, bool landscape, enum PlayNotice notice,
                        bool audible, unsigned level)
{
    enum { NATIVE_X = LCD_W-96, NATIVE_W = 84, NATIVE_Y = LCD_H-60, NATIVE_H = 44 };
    const struct Rect area = landscape
        ? (struct Rect){LCD_H-NATIVE_Y-NATIVE_H, NATIVE_X, NATIVE_H, NATIVE_W}
        : (struct Rect){PORTRAIT_W-PLAY_MARGIN-122, PLAY_FOOTER_Y,
                       122, PORTRAIT_H-PLAY_FOOTER_Y};
    box(fb, area.x, area.y, area.w, area.h, notice == NOTICE_NONE ? YELLOW : NAVY);
    if (notice == NOTICE_NONE) return area;

    char volume[] = "VOL 00";
    digits(volume+4, level, 2);
    const char *line = notice == NOTICE_SOUND ? "SOUND" : notice == NOTICE_UVC_ERROR ? "USB" : "SHOT";
    const char *state = notice == NOTICE_SOUND ? (audible ? "ON" : "OFF") :
                        notice == NOTICE_SHOT_OK ? "SAVED" : "ERROR";
    if (landscape) {
        if (notice != NOTICE_VOLUME) {
            draw_label(fb, NATIVE_X+(NATIVE_W-label_width(line, 2))/2,
                       NATIVE_Y+5, line, WHITE, 2, true);
            draw_label(fb, NATIVE_X+(NATIVE_W-label_width(state, 2))/2,
                       NATIVE_Y+24, state, YELLOW, 2, true);
        } else {
            draw_label(fb, NATIVE_X+(NATIVE_W-label_width(volume, 2))/2,
                       NATIVE_Y+(NATIVE_H-14)/2, volume, WHITE, 2, true);
        }
    } else {
        if (notice == NOTICE_VOLUME) {
            label(fb, area.x+(area.w-label_width(volume, 2))/2, area.y+1, volume, WHITE, 2);
        } else {
            const unsigned left = label_width(line, 2)+14;
            const unsigned x = area.x+(area.w-left-label_width(state, 2))/2;
            label(fb, x, area.y+1, line, WHITE, 2);
            label(fb, x+left, area.y+1, state, WHITE, 2);
        }
    }
    return area;
}

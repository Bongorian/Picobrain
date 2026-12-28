#include "view.h"
#include <string.h>

enum {
    YELLOW = 0xfe60, NAVY = 0x214f, ORANGE = 0xf420, RED = 0xf1c2,
    GREEN = 0x052a, WHITE = 0xffff,
    INK = 0x08a8, RIM = 0x4251, PAPER = 0xef7f, PAPER_EDGE = 0xce9d,
    GUTTER = 0xb5dc, GRID = 0x52d4,
    LOGO_W = 448, LOGO_H = 130, MENU_LOGO_W = 224, MENU_LOGO_H = 65,
};

const struct Rect view_screen = {0, 0, PORTRAIT_W, PORTRAIT_H};
const struct Rect view_tv = {TV_X, TV_Y, TV_W, TV_H};
const struct Rect view_spread = {BOOK_X-2, 316, BOOK_W+4, BOOK_Y+BOOK_H+4-316};
const struct Rect view_sound = {274, 594, 192, 19};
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

static void label(uint16_t *fb, unsigned x, unsigned y, const char *s, uint16_t color, unsigned size)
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
                if (g[i] & (1u << j))
                    box(fb, x+i*size, y+j*size, size, size, color);
    }
}

static void centered(uint16_t *fb, unsigned y, const char *s, uint16_t color, unsigned size)
{
    unsigned chars = 0;
    while (s[chars]) ++chars;
    label(fb, (PORTRAIT_W - (chars*6-1)*size)/2, y, s, color, size);
}

void view_boot(uint16_t *fb)
{
    box(fb, 0, 0, PORTRAIT_W, PORTRAIT_H, YELLOW);
    mark(fb, (PORTRAIT_W-LOGO_W)/2, (PORTRAIT_H-LOGO_H)/2, LOGO_W, LOGO_H, boot_mark);
    centered(fb, 527, "CHECKING CARTRIDGE", NAVY, 2);
}

void view_background(uint16_t *fb, enum LaunchMode mode)
{
    box(fb, 0, 0, PORTRAIT_W, PORTRAIT_H, YELLOW);
    box(fb, TV_X-8, TV_Y-6, TV_W+16, TV_H+11, NAVY);
    box(fb, TV_X-6, TV_Y-4, TV_W+12, TV_H+7, INK);
    box(fb, TV_X, TV_Y, TV_W, TV_H, INK);
    if (mode < LAUNCH_DEMO) {
        centered(fb, 105, mode == LAUNCH_INVALID ? "CARTRIDGE ERROR" : "INSERT CARTRIDGE",
                 mode == LAUNCH_INVALID ? ORANGE : WHITE, 3);
        centered(fb, 153, "ADD ROMS TO SD /ROMS/PICO", PAPER, 2);
        centered(fb, 178, "BACK / ROM LIBRARY", PAPER, 2);
    }
    box(fb, PAD_X-2, 590, PAD_W+4, PAD_Y-590, NAVY);
    box(fb, PAD_X+5, 597, 3, 14, ORANGE);
    label(fb, PAD_X+15, 597, "PEN TABLET", WHITE, 2);
    if (mode == LAUNCH_RECOVERY || mode == LAUNCH_DEMO)
        label(fb, 166, 600, mode == LAUNCH_RECOVERY ? "STORY ERROR / DEMO" : "DEMO",
              mode == LAUNCH_RECOVERY ? ORANGE : GUTTER, 1);
}

void view_book(uint16_t *fb, const uint16_t *page, unsigned number)
{
    const char count[] = {'0',(char)('0'+number),' ','/',' ','0','6',0};
    box(fb, view_spread.x, 316, view_spread.w, BOOK_Y-316, NAVY);
    box(fb, BOOK_X+5, 318, 3, 14, GREEN);
    label(fb, BOOK_X+15, 318, "STORYBOOK", WHITE, 2);
    label(fb, 379, 318, count, YELLOW, 2);
    box(fb, BOOK_X-2, BOOK_Y, BOOK_W+4, BOOK_H+4, NAVY);
    box(fb, BOOK_X+1, BOOK_Y+BOOK_H, BOOK_W-2, 3, PAPER_EDGE);
    if (!page) {
        box(fb, BOOK_X, BOOK_Y, BOOK_W, BOOK_H, PAPER_EDGE);
        box(fb, BOOK_X+4, BOOK_Y+3, BOOK_W/2-5, BOOK_H-8, PAPER);
        box(fb, BOOK_X+BOOK_W/2+1, BOOK_Y+3, BOOK_W/2-5, BOOK_H-8, PAPER);
        box(fb, BOOK_X+BOOK_W/2-1, BOOK_Y+3, 2, BOOK_H-8, GUTTER);
    } else {
        image(fb, page, BOOK_X, BOOK_Y, BOOK_W, BOOK_H);
    }
}

void view_pad(uint16_t *fb)
{
    box(fb, PAD_X-2, PAD_Y, PAD_W+4, PAD_H+4, NAVY);
    box(fb, PAD_X, PAD_Y, PAD_W, 1, RIM);
    for (unsigned x = PAD_X + 37; x < PAD_X + PAD_W - 30; x += 63)
        for (unsigned y = PAD_Y + 29; y < PAD_Y + PAD_H - 23; y += 55)
            box(fb, x, y, 2, 2, GRID);
    for (unsigned x = PAD_X + 9; x < PAD_X + PAD_W; x += PAD_W - 24) {
        for (unsigned y = PAD_Y + 9; y < PAD_Y + PAD_H; y += PAD_H - 24) {
            box(fb, x, y, 6, 1, PAPER_EDGE);
            box(fb, x, y, 1, 6, PAPER_EDGE);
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

void view_cursor_draw(uint16_t *fb, struct Cursor *cursor, struct Point p, enum Surface surface)
{
    if (surface == SURFACE_NONE) return;
    const struct Rect clip = surface == SURFACE_BOOK ?
        (struct Rect){BOOK_X, BOOK_Y, BOOK_W, BOOK_H} :
        (struct Rect){PAD_X, PAD_Y, PAD_W, PAD_H};
    if (p.x < clip.x || p.x >= clip.x+clip.w || p.y < clip.y || p.y >= clip.y+clip.h)
        return;
    const unsigned left = p.x > clip.x+CURSOR_RADIUS ? p.x-CURSOR_RADIUS : clip.x;
    const unsigned top = p.y > clip.y+CURSOR_RADIUS ? p.y-CURSOR_RADIUS : clip.y;
    const unsigned right = p.x+CURSOR_RADIUS < clip.x+clip.w ? p.x+CURSOR_RADIUS+1 : clip.x+clip.w;
    const unsigned bottom = p.y+CURSOR_RADIUS < clip.y+clip.h ? p.y+CURSOR_RADIUS+1 : clip.y+clip.h;
    cursor->area = (struct Rect){left, top, right-left, bottom-top};
    for (unsigned x = left; x < right; ++x) {
        uint16_t *out = fb + landscape_index(x, top);
        int dx = (int)x - (int)p.x;
        for (unsigned y = top; y < bottom; ++y) {
            int dy = (int)y - (int)p.y;
            const unsigned r = dx*dx + dy*dy;
            cursor->under[(x-left)*CURSOR_SIDE+y-top] = out[y-top];
            if ((r >= 77 && r <= 144) || r <= 4)
                out[y-top] = (r >= 96 && r <= 122) || r <= 4 ? WHITE : INK;
        }
    }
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

static void landscape_scale(uint16_t *dest, unsigned stride, const struct Video *v,
                            unsigned left_border, unsigned right_border)
{
    const unsigned row_width = 2*v->w + left_border + right_border;
    for (unsigned y = 0; y < v->h; ++y) {
        const uint16_t *source = v->pixels[v->y+y] + v->x;
        if (left_border) dest[0] = dest[stride] = YELLOW;
        uint16_t *row = dest + left_border;
        uint16_t *second = row + stride;
        for (unsigned x = 0; x < v->w; ++x) {
            const uint16_t color = source[x];
            row[2*x] = row[2*x+1] = color;
            second[2*x] = second[2*x+1] = color;
        }
        if (right_border) dest[row_width-1] = dest[stride+row_width-1] = YELLOW;
        dest += 2*stride;
    }
}

void view_landscape_video(uint16_t *fb, const struct Video *v, struct Rect area)
{
    landscape_scale(fb + area.y*LCD_W + area.x, LCD_W, v, 0, 0);
}

struct Rect view_landscape_packed(uint16_t *pixels, const struct Video *v, struct Rect area)
{
    const unsigned border = area.x & 1;
    const unsigned stride = area.w + 2*border;
    landscape_scale(pixels, stride, v, border, border);
    /* The LCD API takes its window in the app's portrait coordinate space. */
    return (struct Rect){LCD_H-area.y-area.h, area.x-border, area.h, stride};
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

void view_menu(uint16_t *fb, const struct MenuView *menu)
{
    box(fb, 0, 0, PORTRAIT_W, PORTRAIT_H, NAVY);
    box(fb, 0, 0, PORTRAIT_W, 70, YELLOW);
    mark(fb, (PORTRAIT_W-MENU_LOGO_W)/2, 2, MENU_LOGO_W, MENU_LOGO_H, menu_mark);
    centered(fb, 78, menu->title, WHITE, 3);
    if (menu->cartridge) centered(fb, 107, menu->cartridge, PAPER_EDGE, 2);
    unsigned step = menu->root ? MENU_HOME_STEP : MENU_ROW_STEP;
    for (unsigned i = 0; i < menu->count; ++i) {
        unsigned y = MENU_ROW_TOP + i*step;
        bool selected = i == menu->selected;
        unsigned height = step-6;
        unsigned text_y = y + (height-14)/2;
        unsigned width = menu->scroll_thumb.h ? MENU_SCROLL_X - 28 : 440;
        box(fb, 20, y, width, height, selected ? YELLOW : RIM);
        if (selected) box(fb, 20, y, 5, height, ORANGE);
        const char *text = menu->labels[i];
        char shortened[33];
        if (menu->scroll_thumb.h && strlen(text) > sizeof shortened-1) {
            memcpy(shortened, text, sizeof shortened-3);
            memcpy(shortened+sizeof shortened-3, "..", 3);
            text = shortened;
        }
        label(fb, menu->scroll_thumb.h ? 30 : 36, text_y, text, selected ? INK : WHITE, 2);
        if (menu->values[i])
            label(fb, 314, text_y, menu->values[i], selected ? NAVY : PAPER, 2);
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
        label(fb, 36, 704, menu->status, WHITE, 2);
    }
    if (!menu->root) {
        box(fb, 20, 774, 150, 54, RIM);
        label(fb, 39, 794, "BACK", WHITE, 2);
    }
    if (menu->prev) {
        box(fb, 182, 774, 127, 54, RIM);
        label(fb, 218, 794, "PREV", WHITE, 2);
    }
    if (menu->next) {
        box(fb, 321, 774, 139, 54, RIM);
        label(fb, 365, 794, "NEXT", WHITE, 2);
    }
}

void view_audio(uint16_t *fb, bool audible, unsigned level)
{
    box(fb, view_sound.x, view_sound.y, view_sound.w, view_sound.h, NAVY);
    char volume[] = "VOL 00";
    volume[4] += level/10;
    volume[5] += level%10;
    label(fb, 274, 597, volume, PAPER, 2);
    box(fb, 347, 601, 6, 6, audible ? GREEN : GRID);
    label(fb, 358, 597, audible ? "SOUND ON" : "SOUND OFF", WHITE, 2);
}

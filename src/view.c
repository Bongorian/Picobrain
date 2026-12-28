#include "view.h"

enum {
    CASE = 0xfe40, INK = 0x10a2, SURFACE = 0xffbb, RIM = 0x2982,
    TEXT = INK, SUBTLE = 0x51e0, ACCENT = 0xfc44, CORAL = 0xa900,
    PAPER = 0xffdf, PAPER_EDGE = 0xef1a, GUTTER = 0xc5eb,
    GRID = 0xb5bd, PAD = 0x2970, WHITE = 0xffff, GREEN = 0x2ba8,
    LOGO_W = 448, LOGO_H = 130,
};

const struct Rect view_screen = {0, 0, PORTRAIT_W, PORTRAIT_H};
const struct Rect view_tv = {TV_X, TV_Y, TV_W, TV_H};
const struct Rect view_spread = {BOOK_X-2, 316, BOOK_W+4, BOOK_Y+BOOK_H+4-316};
const struct Rect view_sound = {338, 594, 128, 19};
extern const uint16_t boot_mark[LOGO_H][LOGO_W];

static void box(uint16_t *fb, unsigned x, unsigned y, unsigned w, unsigned h, uint16_t color)
{
    uint16_t *start = fb + landscape_index(x + w - 1, y);
    const uint32_t pair = (uint32_t)color << 16 | color;
    for (unsigned col = 0; col < w; ++col) {
        uint16_t *row = start + (size_t)col * LCD_W;
        unsigned length = h;
        if (length && ((uintptr_t)row & 2)) {
            *row++ = color;
            --length;
        }
        if (length >= 2) {
            uint16_t *aligned = __builtin_assume_aligned(row, 4);
            for (unsigned i = 0; i+1 < length; i += 2)
                __builtin_memcpy(aligned + i, &pair, sizeof pair);
        }
        if (length & 1) row[length-1] = color;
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
    box(fb, 0, 0, PORTRAIT_W, PORTRAIT_H, CASE);
    image(fb, &boot_mark[0][0], (PORTRAIT_W-LOGO_W)/2, (PORTRAIT_H-LOGO_H)/2, LOGO_W, LOGO_H);
    centered(fb, 527, "CHECKING CARTRIDGE", SUBTLE, 2);
}

void view_background(uint16_t *fb, enum LaunchMode mode)
{
    box(fb, 0, 0, PORTRAIT_W, PORTRAIT_H, CASE);
    box(fb, TV_X-8, TV_Y-6, TV_W+16, TV_H+11, RIM);
    box(fb, TV_X-6, TV_Y-4, TV_W+12, TV_H+7, INK);
    box(fb, TV_X, TV_Y, TV_W, TV_H, INK);
    if (mode < LAUNCH_DEMO) {
        centered(fb, 105, mode == LAUNCH_INVALID ? "CARTRIDGE ERROR" : "INSERT CARTRIDGE", WHITE, 3);
        centered(fb, 153, "OPEN THE ROM LIBRARY", PAPER, 2);
        centered(fb, 178, "PRESS BACK", PAPER, 2);
    }
    label(fb, PAD_X, 597, "PEN TABLET", TEXT, 2);
    view_audio(fb, false);
    if (mode == LAUNCH_RECOVERY || mode == LAUNCH_DEMO)
        label(fb, 155, 597, mode == LAUNCH_RECOVERY ? "STORY ERROR / DEMO" : "DEMO",
              mode == LAUNCH_RECOVERY ? CORAL : SUBTLE, 1);
}

void view_book(uint16_t *fb, const uint16_t *page, unsigned number)
{
    const char count[] = {'0',(char)('0'+number),' ','/',' ','0','6',0};
    box(fb, view_spread.x, 316, view_spread.w, BOOK_Y-316, CASE);
    label(fb, BOOK_X, 318, "STORYBOOK", TEXT, 2);
    label(fb, 379, 318, count, SUBTLE, 2);
    box(fb, BOOK_X-2, BOOK_Y, BOOK_W+4, BOOK_H+4, RIM);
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
    box(fb, PAD_X-2, PAD_Y-2, PAD_W+4, PAD_H+4, RIM);
    box(fb, PAD_X, PAD_Y, PAD_W, PAD_H, PAD);
    for (unsigned x = PAD_X + 37; x < PAD_X + PAD_W - 30; x += 63)
        for (unsigned y = PAD_Y + 29; y < PAD_Y + PAD_H - 23; y += 55)
            box(fb, x, y, 2, 2, GRID);
    for (unsigned x = PAD_X + 9; x < PAD_X + PAD_W; x += PAD_W - 24) {
        for (unsigned y = PAD_Y + 9; y < PAD_Y + PAD_H; y += PAD_H - 24) {
            box(fb, x, y, 6, 1, PAPER);
            box(fb, x, y, 1, 6, PAPER);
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

static void video_map(uint16_t *out, unsigned stride, const struct Video *v,
                      enum DisplayMode mode, bool packed)
{
    static unsigned ax, ay, aw, ah;
    static enum DisplayMode previous;
    static const struct Video *source;
    static uint16_t source_x[TV_W];
    static const uint16_t *rows[TV_H];
    unsigned width = mode == DISPLAY_NATIVE ? v->w : TV_W;
    unsigned height = mode == DISPLAY_NATIVE ? v->h : TV_H;
    if (!width || !height || !v->w || !v->h) return;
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
    if (mode == DISPLAY_NATIVE && !packed) {
        unsigned left = (TV_W-width+1)/2, top = (TV_H-height)/2;
        for (unsigned x = 0; x < TV_W; ++x) {
            uint16_t *column = out + stride*x;
            if (x < left || x >= left+width) {
                for (unsigned y = 0; y < TV_H; ++y) column[y] = INK;
            } else {
                for (unsigned y = 0; y < top; ++y) column[y] = INK;
                for (unsigned y = top+height; y < TV_H; ++y) column[y] = INK;
            }
        }
        out += stride*left + top;
    }
    video_rows(out, stride, source_x, rows, width, height);
}

void view_video_scaled(uint16_t *out, unsigned stride, const struct Video *v,
                       enum DisplayMode mode)
{
    video_map(out, stride, v, mode, false);
}

void view_video_native(uint16_t *out, const struct Video *v)
{
    if ((v->x | v->h) & 1u || (v->w & 3u) || ((uintptr_t)out & 3u)) {
        video_map(out, v->h, v, DISPLAY_NATIVE, true);
        return;
    }

    /* Native pixels are consecutive. Transpose two rows of four pixels
       using aligned words and start at the right of the source for rotation. */
    for (unsigned x = 0; x < v->w; x += 4, out += 4*v->h) {
        const unsigned col = v->x+v->w-4-x;
        uint32_t *a = __builtin_assume_aligned(out, 4);
        uint32_t *b = __builtin_assume_aligned(out + v->h, 4);
        uint32_t *c = __builtin_assume_aligned(out + 2*v->h, 4);
        uint32_t *d = __builtin_assume_aligned(out + 3*v->h, 4);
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
}

void view_video(uint16_t *out, unsigned stride, const struct Video *v)
{
    view_video_scaled(out, stride, v, DISPLAY_FIT);
}

void view_calibration(uint16_t *fb, unsigned step, const char *status)
{
    static const struct Point targets[] = {{CAL_LEFT, CAL_TOP}, {CAL_RIGHT, CAL_TOP},
                                            {CAL_LEFT, CAL_BOTTOM}};
    const struct Point p = targets[step];
    box(fb, 0, 0, PORTRAIT_W, PORTRAIT_H, CASE);
    centered(fb, 42, "CALIBRATE PEN", TEXT, 3);
    box(fb, p.x-14, p.y-14, 29, 29, RIM);
    box(fb, p.x-11, p.y-1, 23, 3, ACCENT);
    box(fb, p.x-1, p.y-11, 3, 23, ACCENT);
    centered(fb, 801, status ? status : "TAP THE CROSS / BACK TO CANCEL", TEXT, 2);
}

void view_menu(uint16_t *fb, const struct MenuView *menu)
{
    box(fb, 0, 0, PORTRAIT_W, PORTRAIT_H, CASE);
    for (unsigned x = 0; x < LOGO_W/2; ++x) {
        uint16_t *out = fb + landscape_index((PORTRAIT_W-LOGO_W/2)/2+x, 5);
        for (unsigned y = 0; y < LOGO_H/2; ++y)
            out[y] = boot_mark[2*y][2*x];
    }
    centered(fb, 75, menu->title, TEXT, 3);
    if (menu->cartridge) centered(fb, 105, menu->cartridge, SUBTLE, 2);
    unsigned step = menu->root ? MENU_HOME_STEP : MENU_ROW_STEP;
    for (unsigned i = 0; i < menu->count; ++i) {
        unsigned y = MENU_ROW_TOP + i*step;
        bool selected = i == menu->selected;
        unsigned height = step-6;
        unsigned text_y = y + (height-14)/2;
        box(fb, 20, y, 440, height, selected ? RIM : SURFACE);
        if (selected) box(fb, 20, y, 4, height, ACCENT);
        label(fb, 36, text_y, menu->labels[i], selected ? WHITE : TEXT, 2);
        if (menu->values[i]) label(fb, 314, text_y, menu->values[i], selected ? PAPER : SUBTLE, 2);
    }
    if (menu->status) {
        box(fb, 20, 688, 440, 46, INK);
        label(fb, 36, 704, menu->status, ACCENT, 2);
    }
    if (!menu->root) {
        box(fb, 20, 774, 150, 54, RIM);
        label(fb, 39, 794, "BACK", WHITE, 2);
    }
    if (menu->prev) {
        box(fb, 182, 774, 127, 54, SURFACE);
        label(fb, 218, 794, "PREV", TEXT, 2);
    }
    if (menu->next) {
        box(fb, 321, 774, 139, 54, SURFACE);
        label(fb, 365, 794, "NEXT", TEXT, 2);
    }
}

void view_audio(uint16_t *fb, bool audible)
{
    box(fb, view_sound.x, view_sound.y, view_sound.w, view_sound.h, CASE);
    box(fb, 347, 602, 4, 4, audible ? GREEN : SUBTLE);
    label(fb, 358, 597, audible ? "SOUND ON" : "SOUND OFF", TEXT, 2);
}

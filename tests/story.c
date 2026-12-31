#include "view.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint16_t fb[LCD_W * LCD_H];
static uint16_t input[BOOK_W * BOOK_H];
static _Alignas(uint16_t) uint8_t book[BOOK_HEADER_SIZE + BOOK_PAGE_SIZE];
static _Alignas(4) uint16_t packed[LANDSCAPE_BUFFER_PIXELS];
static struct Video source;

static uint16_t pixel(unsigned x, unsigned y)
{
    return fb[landscape_index(x, y)];
}

static void put32(uint8_t *p, uint32_t n)
{
    for (unsigned i = 0; i < 4; ++i) p[i] = n >> (8*i);
}

int main(void)
{
    assert(landscape_index(0, 0) == (LCD_H-1)*LCD_W);
    assert(landscape_index(PORTRAIT_W-1, PORTRAIT_H-1) == LCD_W-1);

    uint8_t bundle[48 + 0x200] = {0};
    struct Story story;
    assert(!story_open(&story, NULL, 0));
    struct Point p = portrait_touch(&story, 0, 4095);
    assert(p.x == PORTRAIT_W-1 && p.y == 0);
    p = portrait_touch(&story, 4095, 0);
    assert(p.x == 0 && p.y == PORTRAIT_H-1);

    put32(bundle, 0x314f4350);
    put32(bundle+4, sizeof bundle);
    put32(bundle+8, 0x200);
    put32(bundle+40, 4095u << 16);
    put32(bundle+44, 4095u << 16);
    assert(story_open(&story, bundle, sizeof bundle) && story.rom == bundle+48);
    put32(book, 0x314b4250);
    put32(book+4, sizeof book);
    put32(book+8+4, BOOK_HEADER_SIZE);
    assert(story_book(&story, book, sizeof book));
    assert(story.rom == bundle+48 && story.right == 4095 && !story.pages[0]);
    assert((const void *)story.pages[1] == book+BOOK_HEADER_SIZE);
    put32(book+8, BOOK_HEADER_SIZE);
    assert(!story_book(&story, book, sizeof book));
    assert((const void *)story.pages[1] == book+BOOK_HEADER_SIZE);
    assert(!story_book(&story, book, sizeof book-1));
    put32(bundle+12, sizeof bundle);
    assert(!story_open(&story, bundle, sizeof bundle));
    assert(!story.rom && story.right == 4095);
    put32(bundle+12, 0);
    assert(!story_open(&story, bundle, sizeof bundle-1));
    put32(bundle+44, 0);
    assert(!story_open(&story, bundle, sizeof bundle));

    struct Contact contact = {0};
    struct Touch t = {.pos = {BOOK_X, BOOK_Y}, .down = true};
    struct Pen pen = story_pen(&contact, t, false);
    assert(pen.down && pen.x == 0x03c && pen.y == 0x2f8);
    t.pos = (struct Point){BOOK_X+BOOK_W-1, BOOK_Y+BOOK_H-1};
    pen = story_pen(&contact, t, false);
    assert(pen.down && pen.x == 0x17c && pen.y == 0x3f3);
    t.pos.y = PAD_Y;
    assert(!story_pen(&contact, t, false).down);
    t.pos.y = BOOK_Y;
    assert(story_pen(&contact, t, false).down);
    t.down = false;
    assert(!story_pen(&contact, t, false).down);
    t = (struct Touch){.pos = {PAD_X+PAD_W-1, PAD_Y+PAD_H-1}, .down = true};
    pen = story_pen(&contact, t, false);
    assert(pen.down && pen.x == 0x17c && pen.y == 0x2f7);
    contact = (struct Contact){0};
    t.pos = (struct Point){PORTRAIT_W/2, BOOK_Y+BOOK_H+PLAY_EDGE};
    assert(!story_pen(&contact, t, false).down);
    contact = (struct Contact){0};
    t.pos = (struct Point){PAD_X, PAD_Y};
    pen = story_pen(&contact, t, false);
    assert(pen.down && pen.x == 0x03c && pen.y == 0x1fc);
    const struct Calibration cal = {.raw = {{500, 3500}, {550, 600}, {3650, 3450}}};
    assert(calibration_valid(&cal));
    const struct Point corner = calibrated_touch(&cal, 3650, 3450);
    assert(corner.x == CAL_LEFT && corner.y == CAL_BOTTOM);
    const struct Point other = calibrated_touch(&cal, 550, 600);
    assert(other.x == CAL_RIGHT && other.y == CAL_TOP);
    assert(!calibration_valid(&(struct Calibration){0}));
    assert(page_move(0, KEY_PREV, 0) == 0 && page_move(1, KEY_PREV, 0) == 0);
    assert(page_move(0, KEY_NEXT, 0) == 1 && page_move(6, KEY_NEXT, 0) == 6);
    assert(page_move(3, KEY_PREV | KEY_NEXT, 0) == 3);
    for (unsigned n = 0; n < STORY_PAGES; ++n)
        assert(page_move(1, KEY_NEXT, UINT64_C(1) << (SCAN_PAGE_FIRST+n)) == n);
    assert(page_move(3, KEY_NEXT, UINT64_C(3) << SCAN_PAGE_FIRST) == 3);
    assert(portrait_keys(KEY_UP | KEY_HOME) == (KEY_RIGHT | KEY_HOME));
    assert(portrait_keys(KEY_RIGHT) == KEY_DOWN && portrait_keys(KEY_DOWN) == KEY_LEFT);
    assert(portrait_keys(KEY_LEFT) == KEY_UP);

    view_boot(fb);
    assert(pixel(0, 0) == 0xfe60 && pixel(479, 853) == 0xfe60);
    assert(pixel(196, 430) != pixel(0, 0));
    view_background(fb, LAUNCH_STORY, false);
    const struct Story bookless = {0};
    const unsigned no_book_left = (PORTRAIT_W-(7*6-1)*3)/2;
    const unsigned no_book_top = BOOK_Y+(BOOK_H-21)/2;
    view_book(fb, &bookless, 0, false);
    assert(pixel(no_book_left, no_book_top) == 0x214f);
    assert(pixel(BOOK_X, BOOK_Y) == 0xef7f);
    assert(pixel(PORTRAIT_W/2, PAD_Y-PLAY_EDGE-1) == 0xfe60);
    input[0] = 0x1234;
    input[BOOK_W*BOOK_H-1] = 0xabcd;
    const struct Story illustrated = {.pages = {input}};
    view_book(fb, &illustrated, 1, false);
    assert(pixel(PORTRAIT_W/2, BOOK_Y+BOOK_H/2) == 0xb5dc);
    view_book(fb, &illustrated, 0, false);
    assert(pixel(BOOK_X, BOOK_Y) == 0x1234);
    assert(pixel(BOOK_X+BOOK_W-1, BOOK_Y+BOOK_H-1) == 0xabcd);
    view_pad(fb, false);
    assert(pixel(PLAY_MARGIN-1, PAD_Y) == 0xfe60);
    assert(pixel(PLAY_MARGIN, PAD_Y) == 0x214f);
    assert(pixel(PAD_X, PAD_Y) == 0x2954);
    const uint16_t before = pixel(PAD_X, PAD_Y);
    struct Cursor cursor = {0};
    p = (struct Point){PAD_X, PAD_Y};
    view_cursor_draw(fb, &cursor, p, SURFACE_PAD, false, false);
    assert(pixel(PAD_X, PAD_Y) != before);
    struct Rect delta = view_cursor_clear(fb, &cursor);
    assert(delta.x == PAD_X && delta.y == PAD_Y && delta.w == CURSOR_RADIUS+1);
    assert(pixel(PAD_X, PAD_Y) == before);
    assert(pixel(BOOK_X, BOOK_Y) == 0x1234);
    p = (struct Point){BOOK_X, BOOK_Y};
    view_cursor_draw(fb, &cursor, p, SURFACE_BOOK, false, false);
    assert(pixel(BOOK_X, BOOK_Y) != 0x1234);
    view_cursor_clear(fb, &cursor);
    assert(pixel(BOOK_X, BOOK_Y) == 0x1234);

    const struct Rect remote_book = story_area(SURFACE_BOOK, true);
    const struct Rect remote_pad = story_area(SURFACE_PAD, true);
    assert(remote_book.y == PLAY_MARGIN+PLAY_EDGE && remote_book.h == BOOK_H);
    assert(remote_pad.y == remote_book.y+BOOK_H+2*PLAY_EDGE+PLAY_GAP && remote_pad.h > PAD_H);
    view_background(fb, LAUNCH_STORY, true);
    view_book(fb, &illustrated, 0, true);
    view_pad(fb, true);
    assert(pixel(BOOK_X, remote_book.y) == 0x1234);
    assert(pixel(PAD_X, remote_pad.y) == 0x2954);
    contact = (struct Contact){0};
    t = (struct Touch){.pos = {remote_book.x, remote_book.y}, .down = true};
    pen = story_pen(&contact, t, true);
    assert(pen.down && pen.x == 0x03c && pen.y == 0x2f8);
    contact = (struct Contact){0};
    t.pos = (struct Point){remote_pad.x+remote_pad.w-1, remote_pad.y+remote_pad.h-1};
    pen = story_pen(&contact, t, true);
    assert(pen.down && pen.x == 0x17c && pen.y == 0x2f7);
    view_cursor_draw(fb, &cursor, t.pos, SURFACE_PAD, false, true);
    assert(cursor.area.y == t.pos.y-CURSOR_RADIUS);
    view_cursor_clear(fb, &cursor);

    view_background(fb, LAUNCH_STORY, false);
    view_book(fb, &illustrated, 0, false);
    view_pad(fb, false);
    source.x = 32;
    source.y = 8;
    source.w = 256;
    source.h = 224;
    source.pixels[8][32] = 0x7777;
    uint16_t *tv = fb + landscape_index(TV_X+TV_W-1, TV_Y);
    view_video(tv, LCD_W, &source);
    assert(pixel(TV_X, TV_Y) == 0x7777);
    source.pixels[8][287] = 0x3333;
    view_video(tv, LCD_W, &source);
    assert(pixel(TV_X+TV_W-1, TV_Y) == 0x3333);
    assert(pixel(BOOK_X, BOOK_Y) == 0x1234);

    for (unsigned y = 0; y < VIDEO_H; ++y)
        for (unsigned x = 0; x < VIDEO_W; ++x)
            source.pixels[y][x] = VIDEO_W*y+x;
    view_video_scaled(packed, TV_H, &source, DISPLAY_FIT);
    for (unsigned x = 0; x < TV_W; ++x)
        for (unsigned y = 0; y < TV_H; ++y)
            assert(packed[x*TV_H+y] == source.pixels[source.y + y*source.h/TV_H]
                         [source.x + (TV_W-1-x)*source.w/TV_W]);
    /* Native compositing shares the fast rotation when the viewport is word aligned. */
    for (source.h = 222; source.h <= 224; source.h += 2) {
        view_video_native(packed, &source);
        view_video_scaled(tv, LCD_W, &source, DISPLAY_NATIVE);
        struct Rect native = view_native_area(&source);
        for (unsigned x = 0; x < native.w; ++x)
            for (unsigned y = 0; y < native.h; ++y) {
                uint16_t expected = source.pixels[source.y+y][source.x+x];
                assert(packed[(native.w-1-x)*native.h+y] == expected);
                assert(pixel(native.x+x, native.y+y) == expected);
            }
    }
    assert(pixel(TV_X, TV_Y) == 0x08a8);
    source.h = 224;
    const struct Rect area = view_landscape_area(&source);
    assert(area.x == 171 && area.y == 16 && area.w == 512 && area.h == 448);
    const struct Rect window = view_landscape_packed(packed, &source, area);
    assert(window.x == 16 && window.y == 170 && window.w == 448 && window.h == 514);
    assert(packed[0] == 0xfe60 && packed[513] == 0xfe60);
    view_landscape_background(fb);
    view_landscape_video(fb, &source, area);
    for (unsigned y = 0; y < area.h; ++y)
        for (unsigned x = 0; x < area.w; ++x) {
            const uint16_t expected = source.pixels[source.y+y/2][source.x+x/2];
            assert(packed[y*window.h+x+1] == expected);
            assert(fb[(area.y+y)*LCD_W+area.x+x] == expected);
        }
    assert(fb[0] == 0xfe60 && fb[area.y*LCD_W+area.x-1] == 0xfe60);
    /* An even edge requires no yellow padding in the packed window. */
    ++source.w;
    const struct Rect even = view_landscape_area(&source);
    const struct Rect tight = view_landscape_packed(packed, &source, even);
    assert(!(even.x & 1) && tight.y == even.x && tight.h == even.w);
    for (unsigned y = 0; y < even.h; ++y)
        for (unsigned x = 0; x < even.w; ++x)
            assert(packed[y*tight.h+x] == source.pixels[source.y+y/2][source.x+x/2]);
    puts("Story pack, rotated video, pen surfaces and page keys: OK");
}

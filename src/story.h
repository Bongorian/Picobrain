#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    LCD_W = 854, LCD_H = 480, PORTRAIT_W = LCD_H, PORTRAIT_H = LCD_W,
    PLAY_MARGIN = 12, PLAY_GAP = 12, PLAY_EDGE = 2,
    PLAY_W = PORTRAIT_W - 2 * PLAY_MARGIN,
    TV_PANEL_Y = PLAY_MARGIN, TV_PANEL_H = 316,
    PLAY_FOOTER_Y = PORTRAIT_H - 16,
    /* The book size is also the pixel format of PBK1 and PCO1. */
    BOOK_W = 452, BOOK_H = 250, BOOK_X = (PORTRAIT_W - BOOK_W) / 2,
    BOOK_Y = TV_PANEL_Y + TV_PANEL_H + PLAY_GAP + PLAY_EDGE,
    PAD_X = PLAY_MARGIN + PLAY_EDGE, PAD_W = PLAY_W - 2 * PLAY_EDGE,
    PAD_Y = BOOK_Y + BOOK_H + 2 * PLAY_EDGE + PLAY_GAP,
    PAD_H = PLAY_FOOTER_Y - PLAY_EDGE - PAD_Y,
    STORY_PAGES = 7, STORY_LIMIT = 0x600000, ROM_LIMIT = 0x400000,
    BOOK_HEADER_SIZE = 8 + 4 * STORY_PAGES, BOOK_PAGE_SIZE = 2 * BOOK_W * BOOK_H,
    BOOK_LIMIT = BOOK_HEADER_SIZE + STORY_PAGES * BOOK_PAGE_SIZE,
};

enum Key {
    KEY_UP = 1, KEY_DOWN = 2, KEY_LEFT = 4, KEY_RIGHT = 8, KEY_RED = 16,
    KEY_PREV = 32, KEY_NEXT = 64, KEY_RESET = 128, KEY_SOUND = 256, KEY_MENU = 512,
};

enum { GAME_KEYS = 9, PHYSICAL_KEYS = 38 };
typedef uint64_t KeyMask;
enum SystemKey {
    SCAN_M = 18, SCAN_SHIFT = 22,
    SCAN_VOLUME_DOWN = PHYSICAL_KEYS, SCAN_VOLUME_UP, SCAN_HOME, SCAN_PAGE_FIRST,
};
#define KEY_SCREENSHOT (UINT64_C(1) << SCAN_M)
#define KEY_SHIFT (UINT64_C(1) << SCAN_SHIFT)
#define KEY_VOLUME_DOWN (UINT64_C(1) << SCAN_VOLUME_DOWN)
#define KEY_VOLUME_UP (UINT64_C(1) << SCAN_VOLUME_UP)
#define KEY_HOME (UINT64_C(1) << SCAN_HOME)

struct Point { unsigned x, y; };
struct Rect { unsigned x, y, w, h; };
struct Touch { struct Point pos; bool down; uint16_t raw_x, raw_y; };
enum { CAL_LEFT = 56, CAL_RIGHT = PORTRAIT_W - 57, CAL_TOP = 128, CAL_BOTTOM = 736 };
struct Calibration { uint16_t raw[3][2]; };
enum AudioRoute { AUDIO_SPEAKER, AUDIO_HEADPHONES, AUDIO_ROUTES };
enum { SPEAKER_MAX = 18, HEADPHONES_MAX = 24, AUDIO_DEFAULT_LEVEL = 8 };
enum Surface { SURFACE_NONE, SURFACE_BOOK, SURFACE_PAD };
static inline struct Rect story_area(enum Surface surface, bool external_video)
{
    const unsigned shift = external_video ? TV_PANEL_H + PLAY_GAP : 0;
    return surface == SURFACE_BOOK
        ? (struct Rect){BOOK_X, BOOK_Y-shift, BOOK_W, BOOK_H}
        : (struct Rect){PAD_X, PAD_Y-shift, PAD_W, PAD_H+shift};
}
struct Pen { unsigned x, y; bool down; };
struct Contact { enum Surface surface; bool down; };

struct Story {
    const uint8_t *rom;
    size_t rom_size;
    const uint16_t *pages[STORY_PAGES];
    unsigned left, right, top, bottom;
};

bool story_open(struct Story *story, const void *data, size_t size);
bool story_book(struct Story *story, const void *data, size_t size);
struct Point portrait_touch(const struct Story *story, unsigned rx, unsigned ry);
bool calibration_valid(const struct Calibration *calibration);
struct Point calibrated_touch(const struct Calibration *calibration, unsigned rx, unsigned ry);
size_t landscape_index(unsigned x, unsigned y);
struct Rect rect_union(struct Rect a, struct Rect b);
KeyMask portrait_keys(KeyMask keys);
struct Pen story_pen(struct Contact *contact, struct Touch touch, bool external_video);
unsigned page_move(unsigned page, unsigned presses, KeyMask physical);

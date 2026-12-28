#pragma once
#include "bootstrap.h"
#include "emulator.h"

enum { TV_X = 40, TV_Y = 12, TV_W = 400, TV_H = 300, CURSOR_RADIUS = 12 };
enum { CURSOR_SIDE = 2 * CURSOR_RADIUS + 1 };

struct Cursor {
    struct Rect area;
    uint16_t under[CURSOR_SIDE * CURSOR_SIDE];
};

extern const struct Rect view_screen, view_tv, view_spread, view_sound;
void view_boot(uint16_t *fb);
void view_background(uint16_t *fb, enum LaunchMode mode);
void view_book(uint16_t *fb, const uint16_t *page, unsigned number);
void view_pad(uint16_t *fb);
void view_video(uint16_t *out, unsigned stride, const struct Video *source);
struct Rect view_cursor_clear(uint16_t *fb, struct Cursor *cursor);
void view_cursor_draw(uint16_t *fb, struct Cursor *cursor, struct Point p, enum Surface surface);
void view_audio(uint16_t *fb, bool audible);

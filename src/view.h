#pragma once
#include "bootstrap.h"
#include "emulator.h"
#include "menu.h"

enum { TV_W = 400, TV_H = 300,
       TV_X = (PORTRAIT_W-TV_W)/2, TV_Y = TV_PANEL_Y + (TV_PANEL_H-TV_H)/2,
       CURSOR_RADIUS = 12 };
enum { CURSOR_SIDE = 2 * CURSOR_RADIUS + 1 };
enum { LANDSCAPE_BUFFER_PIXELS = (2 * VIDEO_W + 2) * (2 * VIDEO_H) };
enum PlayNotice { NOTICE_NONE, NOTICE_SOUND, NOTICE_VOLUME, NOTICE_SHOT_OK, NOTICE_SHOT_ERROR,
                  NOTICE_UVC_ERROR };

struct Cursor {
    struct Rect area;
    uint16_t under[CURSOR_SIDE * CURSOR_SIDE];
};

struct MenuView {
    const char *title, *cartridge, *status, *hint;
    const char *labels[MENU_ROWS], *values[MENU_ROWS];
    const struct StatePreview *previews;
    struct Rect scroll_thumb;
    unsigned count, selected, row_step;
    bool root, prev, next, scrolling;
};

extern const struct Rect view_screen, view_tv;
void view_calibration(uint16_t *fb, unsigned step, const char *status);
void view_menu(uint16_t *fb, const struct MenuView *menu);
void view_boot(uint16_t *fb);
void view_background(uint16_t *fb, enum LaunchMode mode, bool external_video);
struct Rect view_book(uint16_t *fb, const struct Story *story, unsigned page, bool external_video);
void view_pad(uint16_t *fb, bool external_video);
void view_video(uint16_t *out, unsigned stride, const struct Video *source);
struct Rect view_native_area(const struct Video *v);
void view_video_native(uint16_t *out, const struct Video *v);
void view_video_scaled(uint16_t *out, unsigned stride, const struct Video *source,
                       enum DisplayMode mode);
struct Rect view_landscape_area(const struct Video *source);
void view_landscape_background(uint16_t *fb);
void view_landscape_video(uint16_t *fb, const struct Video *source, struct Rect area);
/* The packed LCD buffer starts on a 32-bit boundary. */
struct Rect view_landscape_packed(uint16_t *pixels, const struct Video *source, struct Rect area);
void view_thumbnail(uint16_t *out, const struct Video *source);
struct Rect view_cursor_clear(uint16_t *fb, struct Cursor *cursor);
void view_cursor_draw(uint16_t *fb, struct Cursor *cursor, struct Point p, enum Surface surface,
                      bool pen_check, bool external_video);
void view_pen_check(uint16_t *fb, struct Pen pen, enum Surface surface);
struct Rect view_debug(uint16_t *fb, bool landscape, bool sampled, unsigned emu, unsigned lcd);
struct Rect view_notice(uint16_t *fb, bool landscape, enum PlayNotice notice,
                        bool audible, unsigned level);

#include "board.h"
#include "bootstrap.h"
#include "emulator.h"
#include "view.h"

static uint16_t framebuffer[LCD_W * LCD_H] __attribute__((aligned(64)));
static uint16_t video_window[TV_W * TV_H] __attribute__((aligned(64)));
static struct Story story;
static struct Contact contact;
static struct Cursor cursor;
static bool video_painted;

static void paint_tv_in_frame(void)
{
    view_video(framebuffer + landscape_index(TV_X+TV_W-1, TV_Y), LCD_W, &video);
}

static bool recover_lcd(bool *full_refresh)
{
    *full_refresh = true;
    if (video_painted) paint_tv_in_frame();
    return lcd_init() && lcd_present(framebuffer, view_screen);
}

static bool present(struct Rect area, bool *full_refresh)
{
    if (lcd_present(framebuffer, *full_refresh ? view_screen : area))
        return true;
    return recover_lcd(full_refresh);
}

void brain_main(unsigned zero, unsigned mach, uintptr_t dt)
{
    (void)mach;
    if (zero || dt < 0x40000000 || dt >= 0x48000000 ||
        !model_is_sh5((const void *)dt, 0x48000000 - dt))
        return;
    if (!lcd_init()) return;
    view_boot(framebuffer);
    if (!lcd_present(framebuffer, view_screen)) return;

    struct Launch launch = bootstrap(&story);
    bool running = launch.mode >= LAUNCH_DEMO;
    keys_init();
    if (!wait_clear(LCDIF, 1, 100000)) return;
    view_background(framebuffer, launch.mode);
    view_book(framebuffer, story.pages[0], 0);
    view_pad(framebuffer);
    if (!present(view_screen, &launch.full_refresh)) return;

    unsigned page = 0, shown_page = 0, keys = 0, previous_raw = 0, carry = 0;
    bool shown_audio = false, pending_frame = false;
    enum Surface shown_surface = SURFACE_NONE;
    struct Point shown_point = {0};
    uint32_t next_scan = now_us(), next_frame = next_scan, next_video = next_scan;
    uint32_t next_ui = next_scan;
    const unsigned fps = running ? emulator_fps() : 60;
    const unsigned frame_us = 1000000 / fps;
    for (;;) {
        audio_service();
        bool audible = audio_active();
        uint32_t now = now_us();
        struct Touch touch = touch_read(&story, now);
        struct Pen pen = story_pen(&contact, touch);
        if ((int32_t)(now - next_scan) >= 0) {
            unsigned raw = keys_read();
            next_scan = now + 5000;
            if (raw == previous_raw) {
                unsigned presses = raw & ~keys;
                keys = raw;
                page = page_move(page, presses);
                if (running && (presses & KEY_RESET)) {
                    emulator_reset();
                    page = 0;
                }
                if (running && (presses & KEY_SOUND)) {
                    if (audible) audio_stop();
                    else audio_start();
                    audible = audio_active();
                    next_frame = now = now_us();
                }
            }
            previous_raw = raw;
        }

        int32_t lag = now - next_frame;
        if (running && lag >= 0) {
            bool draw = !pending_frame && (int32_t)(now - next_video) >= 0 &&
                        (unsigned)lag < frame_us;
            emulator_frame(keys, page, pen, draw);
            pending_frame |= draw;
            next_frame += frame_us;
            carry += 1000000 % fps;
            if (carry >= fps) { ++next_frame; carry -= fps; }
            if ((unsigned)lag >= 3 * frame_us) next_frame = now + frame_us;
        }
        if (!lcd_ready()) continue;

        const enum Surface surface = pen.down ? contact.surface : SURFACE_NONE;
        const bool moved = surface != shown_surface || (surface != SURFACE_NONE &&
                           (shown_point.x != touch.pos.x || shown_point.y != touch.pos.y));
        const bool ui_due = (int32_t)(now - next_ui) >= 0 &&
                            (page != shown_page || moved || audible != shown_audio);
        struct Rect dirty = {0};
        if (ui_due) {
            if (moved || page != shown_page) dirty = view_cursor_clear(framebuffer, &cursor);
            if (page != shown_page) {
                view_book(framebuffer, story.pages[page], page);
                dirty = rect_union(dirty, view_spread);
            }
            if (moved || page != shown_page) {
                view_cursor_draw(framebuffer, &cursor, touch.pos, surface);
                dirty = rect_union(dirty, cursor.area);
            }
            if (audible != shown_audio) {
                view_audio(framebuffer, audible);
                dirty = rect_union(dirty, view_sound);
            }
            shown_page = page;
            shown_audio = audible;
            shown_surface = surface;
            shown_point = touch.pos;
            next_ui = now + 16000;
        }
        if (pending_frame && (!dirty.w || launch.full_refresh)) {
            pending_frame = false;
            video_painted = true;
            next_video = now + (launch.full_refresh ? 33333 : frame_us);
            if (!launch.full_refresh) {
                view_video(video_window, TV_H, &video);
                if (!lcd_present_packed(video_window, view_tv) && !recover_lcd(&launch.full_refresh))
                    return;
                continue;
            }
            paint_tv_in_frame();
            dirty = rect_union(dirty, view_tv);
        }
        if (dirty.w && !present(dirty, &launch.full_refresh)) return;
    }
}

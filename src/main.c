#include "board.h"
#include "emulator.h"
#include "view.h"

static uint16_t framebuffer[LCD_W * LCD_H] __attribute__((aligned(64)));
static struct Story story;
static unsigned shown_page = STORY_PAGES;
static struct Contact contact;

void brain_main(unsigned zero, unsigned mach, uintptr_t dt)
{
    (void)mach;
    if (zero || dt < 0x40000000 || dt >= 0x48000000 ||
        !model_is_sh5((const void *)dt, 0x48000000 - dt))
        return;
    if (!lcd_init(framebuffer)) return;

    const uintptr_t content = 0x43000000;
    size_t size = *(const volatile uint32_t *)(content - 16);
    bool running = story_open(&story, (const void *)content, size) &&
                   emulator_load(story.rom, story.rom_size);
    keys_init();
    view_background(framebuffer, running);
    view_book(framebuffer, story.pages[0], 0);
    view_pad(framebuffer);
    lcd_present();

    unsigned page = 0, keys = 0, previous_raw = 0, carry = 0;
    bool audible = false, shown_audio = false, shown_pen = false, pending_frame = false;
    struct Point shown_point = {0};
    uint32_t next_scan = now_us(), next_frame = next_scan, next_paint = next_scan;
    unsigned fps = running ? emulator_fps() : 60;
    for (;;) {
        audio_service();
        audible = audio_active();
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
                    if (audible) { audio_stop(); audible = false; }
                    else audible = audio_start();
                    next_frame = now = now_us();
                }
            }
            previous_raw = raw;
        }
        const bool can_paint = (int32_t)(now - next_paint) >= 0 && lcd_ready();
        if (running && (int32_t)(now - next_frame) >= 0) {
            /* Limit LCD traffic to 30 Hz while keeping the machine at its full frame rate. */
            bool draw = can_paint && !pending_frame;
            emulator_frame(keys, page, pen, draw);
            pending_frame |= draw;
            next_frame += 1000000 / fps;
            carry += 1000000 % fps;
            if (carry >= fps) { ++next_frame; carry -= fps; }
            if ((int32_t)(now - next_frame) >= (int32_t)(2000000 / fps))
                next_frame = now;
        }
        const bool pad_contact = pen.down && contact.surface == SURFACE_PAD;
        bool moved = pad_contact != shown_pen ||
            (pad_contact && (shown_point.x != touch.pos.x || shown_point.y != touch.pos.y));
        if (can_paint && (pending_frame || page != shown_page || moved || audible != shown_audio)) {
            if (pending_frame) {
                view_video(framebuffer, &video);
                pending_frame = false;
            }
            if (page != shown_page) view_book(framebuffer, story.pages[page], page);
            if (audible != shown_audio) view_audio(framebuffer, audible);
            if (moved) {
                if (shown_pen) view_pen(framebuffer, shown_point, true);
                if (pad_contact) view_pen(framebuffer, touch.pos, false);
            }
            shown_page = page;
            shown_audio = audible;
            shown_pen = pad_contact;
            shown_point = touch.pos;
            lcd_present();
            next_paint = now + 33333;
        }
    }
}

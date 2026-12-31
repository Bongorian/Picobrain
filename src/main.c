#include "board.h"
#include "bootstrap.h"
#include "emulator.h"
#include "uvc.h"
#include "view.h"
#include <string.h>

static uint16_t framebuffer[LCD_W * LCD_H] DMA_BUFFER;
static union {
    uint16_t portrait[2][TV_W * TV_H];
    uint16_t landscape[LANDSCAPE_BUFFER_PIXELS];
} video_pixels DMA_BUFFER;
static struct Story story;
static struct Contact contact;
static struct Cursor cursor;
static bool video_painted, tv_composed, menu_visible, lcd_fallback;
static bool landscape, external_video;
static struct Rect landscape_visible;
static struct Menu menu;
static struct StatePreview previews[STATE_SLOTS];
static uint16_t thumbnail[THUMB_W * THUMB_H];
static bool rom_identified;
static uint32_t rom_crc;
static char rom_name[sizeof ((struct RomEntry *)0)->name];
static struct {
    uint32_t start;
    unsigned emulated, presented, emu_fps, lcd_fps;
    bool sampled;
} debug;
static struct {
    enum PlayNotice kind;
    uint32_t expires;
    bool dirty;
} play_notice;

static struct {
    struct Touch touch;
    KeyMask physical, previous_raw, presses;
    uint32_t next_scan;
    bool remap_touch;
} input;

static void poll_input(uint32_t now)
{
    struct Touch touch = touch_read(now);
    /* Keep the contact state current for the next orientation or menu. */
    if (touch.down && (!landscape || menu_visible)) {
        if (input.remap_touch || !input.touch.down ||
            touch.raw_x != input.touch.raw_x || touch.raw_y != input.touch.raw_y) {
            const bool default_story = !story.left && !story.bottom &&
                                       story.right == 4095 && story.top == 4095;
            touch.pos = default_story && menu.settings.calibrated
                ? calibrated_touch(&menu.settings.calibration, touch.raw_x, touch.raw_y)
                : portrait_touch(&story, touch.raw_x, touch.raw_y);
        } else {
            touch.pos = input.touch.pos;
        }
    }
    input.remap_touch = false;
    input.touch = touch;
    if ((int32_t)(now - input.next_scan) < 0) return;
    KeyMask raw = keys_read();
    input.next_scan = now + 5000;
    KeyMask agreed = ~(raw ^ input.previous_raw);
    KeyMask stable = (raw & agreed) | (input.physical & ~agreed);
    input.presses |= stable & ~input.physical;
    input.physical = stable;
    input.previous_raw = raw;
}

void emulator_poll_input(void)
{
    audio_service();
    if (external_video) uvc_poll();
    poll_input(now_us());
}

static void identify_rom(void)
{
    if (rom_identified) return;
    rom_crc = data_crc(story.rom, story.rom_size);
    rom_identified = true;
}

static bool slot_screen(enum MenuScreen screen)
{
    return screen == MENU_SAVE || screen == MENU_LOAD;
}

static void read_previews(void)
{
    if (storage_ready()) identify_rom();
    for (unsigned i = 0; i < STATE_SLOTS; ++i)
        emulator_preview(i+1, rom_crc, story.rom_size, &previews[i]);
}

static void menu_draw(void)
{
    if (menu.screen == MENU_TOUCH) {
        view_calibration(framebuffer, menu.calibration_step, menu.status);
        return;
    }
    struct MenuView view = {
        .title = menu_title(&menu), .cartridge = menu.cartridge, .status = menu.status,
        .selected = menu.selected-menu.first, .root = menu.screen == MENU_HOME,
        .prev = menu.first > 0, .hint = menu_hint(&menu), .row_step = menu_row_step(&menu),
        .previews = slot_screen(menu.screen) ? previews : NULL,
    };
    unsigned count = menu_count(&menu);
    if (menu.screen == MENU_ROMS && count > MENU_ROWS) {
        view.scroll_thumb = menu_scroll_thumb(count, menu.first);
        view.scrolling = menu.scrolling;
    }
    view.next = count > menu.first+MENU_ROWS;
    for (unsigned i = menu.first; i < count && view.count < MENU_ROWS; ++i) {
        view.labels[view.count] = menu_label(&menu, i);
        view.values[view.count++] = menu_value(&menu, i);
    }
    view_menu(framebuffer, &view);
}

static struct Rect paint_debug(void)
{
    return view_debug(framebuffer, landscape, debug.sampled, debug.emu_fps, debug.lcd_fps);
}

static void reset_debug(void)
{
    debug.start = now_us();
    debug.emulated = debug.presented = 0;
    debug.emu_fps = debug.lcd_fps = 0;
    debug.sampled = false;
}

static unsigned volume_level(void)
{
    return menu.settings.level[menu.settings.route];
}

static void show_notice(enum PlayNotice kind, uint32_t now)
{
    play_notice.kind = kind;
    play_notice.expires = now + 1500000;
    play_notice.dirty = true;
}

static bool screenshot_pressed(KeyMask presses)
{
    if (!(presses & KEY_SCREENSHOT) || menu.waiting) return false;
    if (menu_visible || (input.physical & KEY_SHIFT)) return true;
    for (unsigned i = 0; i < GAME_KEYS; ++i)
        if (menu.settings.binding[i] == SCAN_M) return false;
    return true;
}

static struct Rect paint_play_notice(void)
{
    return view_notice(framebuffer, landscape, play_notice.kind,
                             audio_active(), volume_level());
}

static void paint_tv_in_frame(void)
{
    if (landscape) {
        struct Rect area = view_landscape_area(&video);
        if (area.w != landscape_visible.w || area.h != landscape_visible.h) {
            view_landscape_background(framebuffer);
            if (menu.settings.options & OPT_DEBUG) paint_debug();
            if (play_notice.kind) paint_play_notice();
        }
        view_landscape_video(framebuffer, &video, area);
        landscape_visible = area;
    } else {
        view_video_scaled(framebuffer + landscape_index(TV_X+TV_W-1, TV_Y), LCD_W,
                          &video, menu.settings.display);
    }
    tv_composed = true;
}

static void paint_playfield(enum LaunchMode mode, unsigned page)
{
    landscape_visible = (struct Rect){0};
    if (landscape) {
        if (!video_painted) view_landscape_background(framebuffer);
    } else {
        view_background(framebuffer, mode, external_video);
        view_book(framebuffer, &story, page, external_video);
        view_pad(framebuffer, external_video);
        if (menu.settings.options & OPT_PEN_CHECK)
            view_pen_check(framebuffer, (struct Pen){0}, SURFACE_NONE);
    }
    tv_composed = external_video;
    if (video_painted && !external_video) paint_tv_in_frame();
    if (!external_video && (menu.settings.options & OPT_DEBUG)) paint_debug();
}

static struct Rect pack_tv(unsigned slot, struct Rect last_native)
{
    const enum DisplayMode mode = menu.settings.display;
    if (mode == DISPLAY_NATIVE) {
        struct Rect native = view_native_area(&video);
        /* Clear the old borders with a full TV window on geometry changes. */
        if (native.w == last_native.w && native.h == last_native.h &&
            native.w && native.h && !((native.y | native.h) & 1)) {
            view_video_native(video_pixels.portrait[slot], &video);
            return native;
        }
    }
    view_video_scaled(video_pixels.portrait[slot], TV_H, &video, mode);
    return view_tv;
}

static bool recover_lcd(bool *full_refresh)
{
    *full_refresh = lcd_fallback = true;
    if (!lcd_init()) return false;
    if (video_painted && !menu_visible && !tv_composed) paint_tv_in_frame();
    return lcd_present(framebuffer, view_screen);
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
    keys_init();
    menu_init(&menu);
    if (launch.mode == LAUNCH_INVALID && menu.card_readable) {
        struct Story demo;
        if (storage_demo(&demo) && emulator_load(demo.rom, demo.rom_size)) {
            story = demo;
            storage_keep_rom();
            launch.mode = LAUNCH_RECOVERY;
        }
    }
    bool running = launch.mode >= LAUNCH_DEMO;
    menu.cartridge = launch.mode == LAUNCH_STORY ? "STORY.BIN" :
                     running ? "DIAGNOSTIC DEMO" : NULL;
    const bool forced_full = launch.full_refresh;
    launch.full_refresh = forced_full || menu.settings.refresh == REFRESH_FULL;
    if (!wait_clear(LCDIF, 1, 100000)) return;
    if (launch.mode == LAUNCH_EMPTY) {
        menu_visible = true;
        menu_open_library(&menu);
        menu_draw();
    } else {
        paint_playfield(launch.mode, 0);
    }
    if (!present(view_screen, &launch.full_refresh)) return;

    unsigned page = 0, shown_page = 0, carry = 0, latched_buttons = 0;
    bool pending_frame = false, resume_sound = false;
    bool suppress_keys = false, suppress_touch = false;
    unsigned skipped_frames = 1;
    enum Surface shown_surface = SURFACE_NONE;
    struct Point shown_point = {0};
    struct Rect last_native = {0};
    struct Rect packed = {0};
    unsigned pack_slot = 0;
    if (menu_visible)
        input.physical = input.previous_raw = keys_read();
    input.next_scan = now_us();
    debug.start = input.next_scan;
    uint32_t next_frame = input.next_scan, next_video = next_frame;
    uint32_t next_ui = next_frame;
    unsigned fps = running ? emulator_fps() : 60;
    unsigned frame_us = 1000000 / fps, frame_remainder = 1000000 % fps;
    for (;;) {
        audio_service();
        if (external_video) uvc_poll();
        bool audible = audio_active();
        uint32_t now = now_us();
        poll_input(now);
        const bool screenshot = (!suppress_keys || menu_visible) && screenshot_pressed(input.presses);
        if ((menu_visible || screenshot || (input.presses & (KEY_MENU | KEY_HOME))) && !lcd_ready()) {
            if (lcd_stalled() && !recover_lcd(&launch.full_refresh)) return;
            continue;
        }
        struct Touch touch = input.touch;
        KeyMask presses = input.presses;
        input.presses = 0;
        if (suppress_keys && !input.physical) suppress_keys = false;
        if (suppress_touch && !touch.down) suppress_touch = false;

        if (screenshot) {
            if (!menu_visible && (video_painted || pending_frame) && !tv_composed) {
                /* Synchronize the full image with the latest packed game frame. */
                paint_tv_in_frame();
                if (!present(view_screen, &launch.full_refresh)) return;
                video_painted = true;
                pending_frame = false;
                packed = (struct Rect){0};
            }
            if (audible) audio_stop();
            const bool saved = storage_screenshot(framebuffer, !menu_visible && landscape);
            if (audible) audio_start(menu.settings.route, volume_level());
            next_frame = next_video = next_ui = now_us();
            if (!menu_visible) suppress_keys = input.physical != 0;
            if (menu_visible) {
                menu.status = saved ? "SCREENSHOT SAVED" : "SCREENSHOT FAILED";
                menu_draw();
                if (!present(view_screen, &launch.full_refresh)) return;
            } else {
                if (menu.settings.options & OPT_DEBUG) reset_debug();
                show_notice(saved ? NOTICE_SHOT_OK : NOTICE_SHOT_ERROR, next_frame);
            }
            continue;
        }

        if (!menu_visible && (presses & KEY_MENU)) {
            resume_sound = audible;
            if (audible) audio_stop();
            play_notice.kind = NOTICE_NONE;
            play_notice.dirty = false;
            menu_visible = true;
            input.remap_touch = true;
            menu_open(&menu, running, touch.down);
            menu_commit_volume(&menu);
            menu_draw();
            if (!present(view_screen, &launch.full_refresh)) return;
            continue;
        }
        if (menu_visible) {
            bool changed = presses || touch.down != menu.touch_down;
            unsigned previous_first = menu.first;
            enum MenuScreen previous_screen = menu.screen;
            enum MenuAction action = menu_input(&menu, presses, touch);
            changed |= menu.first != previous_first;
            if (menu.screen != previous_screen && slot_screen(menu.screen)) read_previews();
            if (action == MENU_ROM_SELECTED || action == MENU_SAVE_SLOT || action == MENU_LOAD_SLOT) {
                menu.status = action == MENU_SAVE_SLOT ? "SAVING STATE" :
                    action == MENU_LOAD_SLOT ? "READING STATE" : "READING ROM / BOOK";
                menu_draw();
                if (!present(view_screen, &launch.full_refresh)) return;
            }
            if (action == MENU_TEST_TONE) {
                menu.status = "PLAYING TEST TONE";
                menu_draw();
                if (!present(view_screen, &launch.full_refresh)) return;
                menu.status = audio_test(menu.settings.route, menu.settings.level[menu.settings.route]);
            }
            if (action == MENU_ROM_SELECTED) {
                const struct RomEntry *entry = &menu.library.roms[menu.selected];
                struct Story candidate;
                enum RomLoad result = storage_rom(entry, &candidate);
                if (result == ROM_OK && emulator_load(candidate.rom, candidate.rom_size)) {
                    story = candidate;
                    storage_keep_rom();
                    memcpy(rom_name, entry->name, sizeof rom_name);
                    menu.cartridge = rom_name;
                    launch.mode = LAUNCH_STORY;
                    rom_identified = false;
                    running = true;
                    page = 0;
                    video_painted = false;
                    action = MENU_RESUME;
                } else {
                    menu.status = result == ROM_BOOK_INVALID ? "COULD NOT LOAD BOOK" :
                                                             "COULD NOT LOAD ROM";
                }
            }
            if (action == MENU_SAVE_SLOT || action == MENU_LOAD_SLOT) {
                unsigned slot = menu.selected+1;
                identify_rom();
                if (action == MENU_SAVE_SLOT) {
                    bool have_image = video_painted && video.w && video.h;
                    if (have_image) view_thumbnail(thumbnail, &video);
                    bool saved = emulator_save(slot, rom_crc, story.rom_size, page,
                                               have_image ? thumbnail : NULL);
                    menu.status = saved ? "STATE SAVED" : "STATE WRITE FAILED";
                    if (saved) emulator_preview(slot, rom_crc, story.rom_size, &previews[slot-1]);
                } else if (emulator_restore(slot, rom_crc, story.rom_size, &page)) {
                    video_painted = false;
                    action = MENU_RESUME;
                } else {
                    menu.status = "NO VALID STATE FOR THIS ROM";
                }
            }
            if (action == MENU_RESET_GAME) {
                emulator_reset();
                page = 0;
                video_painted = false;
                action = MENU_RESUME;
            }
            if ((action == MENU_RESUME || changed) && !lcd_ready() && !wait_clear(LCDIF, 1, 100000)) {
                if (!recover_lcd(&launch.full_refresh) || !wait_clear(LCDIF, 1, 100000)) return;
            }
            if (action == MENU_RESUME) {
                menu_visible = false;
                input.remap_touch = true;
                suppress_keys = input.physical != 0;
                latched_buttons = 0;
                suppress_touch = touch.down;
                if (resume_sound) audio_start(menu.settings.route, volume_level());
                launch.full_refresh = forced_full || lcd_fallback || menu.settings.refresh == REFRESH_FULL;
                fps = running ? emulator_fps() : 60;
                frame_us = 1000000 / fps;
                frame_remainder = 1000000 % fps;
                carry = 0;
                pending_frame = false;
                packed = (struct Rect){0};
                skipped_frames = 1;
                contact = (struct Contact){0};
                cursor.area = (struct Rect){0};
                last_native = (struct Rect){0};
                shown_surface = SURFACE_NONE;
                shown_page = page;
                if (menu.settings.options & OPT_DEBUG) reset_debug();
                paint_playfield(launch.mode, page);
                if (!present(view_screen, &launch.full_refresh)) return;
                next_frame = next_video = next_ui = now_us();
            } else if (changed) {
                menu_draw();
                if (!present(view_screen, &launch.full_refresh)) return;
            }
            continue;
        }

        if (running && !suppress_keys && (presses & KEY_HOME)) {
            if (external_video) {
                uvc_close();
                external_video = false;
            } else if (input.physical & KEY_SHIFT) {
                if (!uvc_open()) {
                    show_notice(NOTICE_UVC_ERROR, now);
                    continue;
                }
                external_video = true;
                landscape = false;
            } else {
                landscape = !landscape;
            }
            input.remap_touch = true;
            suppress_touch = touch.down;
            contact = (struct Contact){0};
            cursor.area = (struct Rect){0};
            latched_buttons = 0;
            last_native = (struct Rect){0};
            packed = (struct Rect){0};
            shown_surface = SURFACE_NONE;
            shown_page = page;
            play_notice.kind = NOTICE_NONE;
            play_notice.dirty = false;
            video_painted |= pending_frame;
            pending_frame = false;
            if (menu.settings.options & OPT_DEBUG) reset_debug();
            paint_playfield(launch.mode, page);
            if (!present(view_screen, &launch.full_refresh)) return;
            continue;
        }

        if (suppress_touch) touch.down = false;
        struct Pen pen = {0};
        if (!landscape) pen = story_pen(&contact, touch, external_video);
        if (suppress_keys) presses = 0;
        unsigned actions = presses ? game_keys(&menu.settings, presses, !landscape) : 0;
        /* A tap can start and end while the 68000 is still in one frame. */
        latched_buttons |= actions & (KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT | KEY_RED);
        page = page_move(page, actions, presses);
        if (running && (actions & KEY_RESET)) {
            emulator_reset();
            pending_frame = false;
            packed = (struct Rect){0};
            page = 0;
        }
        enum PlayNotice requested_notice = NOTICE_NONE;
        if (running && (actions & KEY_SOUND)) {
            if (audible) {
                audio_stop();
                menu_commit_volume(&menu);
            } else {
                audio_start(menu.settings.route, volume_level());
            }
            audible = audio_active();
            next_frame = now = now_us();
            requested_notice = NOTICE_SOUND;
        }
        if (running && (presses & (KEY_VOLUME_DOWN | KEY_VOLUME_UP))) {
            int delta = !!(presses & KEY_VOLUME_UP) - !!(presses & KEY_VOLUME_DOWN);
            if (menu_change_volume(&menu, delta) && audible) {
                audio_set_level(volume_level());
                audible = audio_active();
                now = now_us();
            }
            if (delta) requested_notice = NOTICE_VOLUME;
        }
        if (requested_notice) show_notice(requested_notice, now);

        const bool debug_on = !external_video && (menu.settings.options & OPT_DEBUG);
        int32_t lag = now - next_frame;
        if (running && lag >= 0 && audio_can_frame()) {
            /* In partial mode, prepare each frame the LCD can accept. When
               behind, alternate drawing with a cheaper emulation-only frame
               instead of waiting through another fixed video deadline. */
            bool video_due = external_video ? uvc_frame_due(now) :
                !launch.full_refresh || (int32_t)(now - next_video) >= 0;
            unsigned allowed_skips = audible ? 2 : 1;
            bool draw = !pending_frame && video_due &&
                        (skipped_frames >= allowed_skips || (unsigned)lag < frame_us);
            unsigned held = suppress_keys ? 0 : game_keys(&menu.settings, input.physical, !landscape);
            emulator_frame(held | latched_buttons, page, pen, draw);
            if (debug_on) ++debug.emulated;
            latched_buttons = 0;
            touch = input.touch;
            if (suppress_touch) touch.down = false;
            if (!landscape) pen = story_pen(&contact, touch, external_video);
            if (draw) {
                if (external_video) {
                    uvc_frame(&video, now, menu.settings.options & OPT_DEBUG);
                    video_painted = true;
                } else {
                    pending_frame = true;
                    tv_composed = false;
                }
            }
            skipped_frames = draw ? 0 : skipped_frames + 1;
            now = now_us();
            next_frame += frame_us;
            carry += frame_remainder;
            if (carry >= fps) { ++next_frame; carry -= fps; }
            if ((int32_t)(now - next_frame) >= (int32_t)(2 * frame_us))
                next_frame = now - frame_us;
        }
        if (!lcd_ready()) {
            if (lcd_stalled()) {
                if (!recover_lcd(&launch.full_refresh)) return;
            } else if (!landscape && pending_frame && !launch.full_refresh && !packed.w &&
                       !touch.down && !cursor.area.w) {
                /* The other buffer belongs to the LCD until RUN clears. */
                packed = pack_tv(pack_slot, last_native);
            }
            continue;
        }

        struct Rect dirty = {0};
        if (debug_on && now - debug.start >= 1000000) {
            uint32_t milliseconds = (now - debug.start)/1000;
            debug.emu_fps = (debug.emulated*1000 + milliseconds/2)/milliseconds;
            debug.lcd_fps = (debug.presented*1000 + milliseconds/2)/milliseconds;
            debug.start = now;
            debug.emulated = debug.presented = 0;
            debug.sampled = true;
            dirty = paint_debug();
            /* Upload the small margin independently of TV and pen windows. */
            if (!launch.full_refresh) {
                if (!present(dirty, &launch.full_refresh)) return;
                continue;
            }
        }
        if (play_notice.kind && (int32_t)(now - play_notice.expires) >= 0) {
            play_notice.kind = NOTICE_NONE;
            play_notice.dirty = true;
        }
        if (play_notice.dirty) {
            struct Rect area = paint_play_notice();
            play_notice.dirty = false;
            if (!launch.full_refresh) {
                if (!present(area, &launch.full_refresh)) return;
                continue;
            }
            dirty = rect_union(dirty, area);
        }
        if (landscape) {
            if (!pending_frame) {
                if (dirty.w && !present(dirty, &launch.full_refresh)) return;
                continue;
            }
            pending_frame = false;
            video_painted = true;
            next_video = now + 33333;
            struct Rect area = view_landscape_area(&video);
            if (launch.full_refresh || area.w != landscape_visible.w || area.h != landscape_visible.h) {
                paint_tv_in_frame();
                if (!present(view_screen, &launch.full_refresh)) return;
            } else {
                struct Rect window = view_landscape_packed(video_pixels.landscape, &video, area);
                if (!lcd_present_packed(video_pixels.landscape, window) &&
                    !recover_lcd(&launch.full_refresh)) return;
            }
            if (debug_on) ++debug.presented;
            continue;
        }

        const enum Surface surface = pen.down ? contact.surface : SURFACE_NONE;
        const bool moved = surface != shown_surface || (surface != SURFACE_NONE &&
                           (shown_point.x != touch.pos.x || shown_point.y != touch.pos.y));
        const bool ui_due = (int32_t)(now - next_ui) >= 0 && (page != shown_page || moved);
        if (ui_due) {
            dirty = rect_union(dirty, view_cursor_clear(framebuffer, &cursor));
            if (page != shown_page) {
                const struct Rect spread = view_book(framebuffer, &story, page, external_video);
                if (audible) audio_service();
                dirty = rect_union(dirty, spread);
            }
            const bool pen_check = menu.settings.options & OPT_PEN_CHECK;
            view_cursor_draw(framebuffer, &cursor, touch.pos, surface, pen_check, external_video);
            dirty = rect_union(dirty, cursor.area);
            if (moved && pen_check) view_pen_check(framebuffer, pen, surface);
            shown_page = page;
            shown_surface = surface;
            shown_point = touch.pos;
            next_ui = now + 16000;
        }
        /* Keep cursor erasure and painting in a single panel update. A
           pen move can otherwise leave a band on the SH5 LCD. */
        if (ui_due && moved) {
            if ((pending_frame || video_painted) && !tv_composed) paint_tv_in_frame();
            if (pending_frame) {
                video_painted = true;
                if (debug_on) ++debug.presented;
                next_video = now + 33333;
                pending_frame = false;
                packed = (struct Rect){0};
            }
            if (!present(view_screen, &launch.full_refresh)) return;
            continue;
        }
        if (pending_frame && (!dirty.w || launch.full_refresh)) {
            pending_frame = false;
            video_painted = true;
            if (debug_on) ++debug.presented;
            next_video = now + 33333;
            if (!launch.full_refresh) {
                if (!packed.w) packed = pack_tv(pack_slot, last_native);
                if (menu.settings.display == DISPLAY_NATIVE)
                    last_native = view_native_area(&video);
                if (!lcd_present_packed(video_pixels.portrait[pack_slot], packed)) {
                    if (!recover_lcd(&launch.full_refresh)) return;
                } else {
                    pack_slot ^= 1;
                }
                packed = (struct Rect){0};
                continue;
            }
            packed = (struct Rect){0};
            paint_tv_in_frame();
            dirty = rect_union(dirty, view_tv);
        }
        if (dirty.w && !present(dirty, &launch.full_refresh)) return;
    }
}

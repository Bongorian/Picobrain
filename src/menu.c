#include "menu.h"

enum { SETTINGS_VERSION = 4 };
enum AudioRow { AUDIO_OUTPUT_ROW, AUDIO_VOLUME_ROW, AUDIO_TEST_ROW, AUDIO_ROWS };
enum DisplayRow { SCALE_ROW, REFRESH_ROW, PEN_CHECK_ROW, DEBUG_ROW, DISPLAY_ROWS };
enum { V1_SETTINGS_SIZE = offsetof(struct Settings, route),
       V2_SETTINGS_SIZE = offsetof(struct Settings, level),
       V3_SETTINGS_SIZE = offsetof(struct Settings, options) };
_Static_assert(V1_SETTINGS_SIZE == 12 && V2_SETTINGS_SIZE == 26 &&
               V3_SETTINGS_SIZE == 28, "legacy settings records");
static const uint8_t max_level[AUDIO_ROUTES] = {SPEAKER_MAX, HEADPHONES_MAX};
static const char *const physical_names[PHYSICAL_KEYS] = {
    "UP", "DOWN", "LEFT", "RIGHT", "ENTER", "Z", "X", "BACKSPACE", "ONSEI", "BACK",
    "F", "J", "G", "D", "C", "U", "Y", "O",
    "M", "N", "B", "V", "SHIFT", "SYMBOL", "SPACE", "MINUS",
    "I", "P", "T", "R", "L", "K", "Q", "W", "E", "A", "H", "S"
};
static const char *const main_items[] = {
    "RESUME", "ROM LIBRARY", "DISPLAY", "KEY MAPPING", "SAVE STATE", "LOAD STATE", "RESET",
    "CALIBRATE PEN", "AUDIO"
};
static const char *const key_items[] = {
    "UP", "DOWN", "LEFT", "RIGHT", "RED BUTTON", "PREVIOUS PAGE", "NEXT PAGE",
    "RESET", "SOUND", "RESTORE DEFAULTS"
};
static const char *const scales[] = {"4 / 3", "1 / 1", "ZOOM"};

static void defaults(struct Settings *settings)
{
    *settings = (struct Settings){.version = SETTINGS_VERSION,
                                  .level = {AUDIO_DEFAULT_LEVEL, AUDIO_DEFAULT_LEVEL}};
    for (unsigned i = 0; i < GAME_KEYS; ++i) settings->binding[i] = i;
}

static bool valid(const struct Settings *settings)
{
    if (settings->version != SETTINGS_VERSION || settings->display >= DISPLAY_MODES ||
        settings->refresh >= REFRESH_MODES || settings->route >= AUDIO_ROUTES ||
        (settings->options & ~(OPT_PEN_CHECK | OPT_DEBUG)) ||
        settings->level[AUDIO_SPEAKER] > SPEAKER_MAX ||
        settings->level[AUDIO_HEADPHONES] > HEADPHONES_MAX ||
        settings->calibrated > 1 || (settings->calibrated && !calibration_valid(&settings->calibration)))
        return false;
    KeyMask used = KEY_MENU;
    for (unsigned i = 0; i < GAME_KEYS; ++i) {
        unsigned key = settings->binding[i];
        if (key >= PHYSICAL_KEYS || (used & (UINT64_C(1) << key))) return false;
        used |= UINT64_C(1) << key;
    }
    return true;
}

void menu_init(struct Menu *menu)
{
    menu->card_readable = storage_mount();
    defaults(&menu->settings);
    struct Settings saved;
    defaults(&saved);
    if (storage_load(0, 0, 0, &saved, sizeof saved) && valid(&saved)) {
        menu->settings = saved;
        return;
    }
    defaults(&saved);
    bool found = storage_load(0, 0, 0, &saved, V3_SETTINGS_SIZE) && saved.version == 3;
    if (!found) {
        defaults(&saved);
        found = storage_load(0, 0, 0, &saved, V2_SETTINGS_SIZE) && saved.version == 2;
    }
    if (!found) {
        defaults(&saved);
        found = storage_load(0, 0, 0, &saved, V1_SETTINGS_SIZE) && saved.version == 1;
    }
    saved.version = SETTINGS_VERSION;
    if (found && valid(&saved)) menu->settings = saved;
}

static void settings_changed(struct Menu *menu)
{
    if (!storage_ready()) {
        menu->volume_pending = false;
        menu->status = "APPLIED FOR THIS SESSION";
    } else if (storage_save(0, 0, 0, &menu->settings, sizeof menu->settings, NULL, 0)) {
        menu->volume_pending = false;
        menu->status = "SETTINGS SAVED";
    } else {
        menu->status = "APPLIED / SD WRITE FAILED";
    }
}

bool menu_change_volume(struct Menu *menu, int delta)
{
    const unsigned route = menu->settings.route;
    uint8_t *level = &menu->settings.level[route];
    const int next = *level + delta;
    if (!delta || next < 0 || next > max_level[route]) return false;
    *level = next;
    menu->volume_pending = true;
    return true;
}

void menu_commit_volume(struct Menu *menu)
{
    if (menu->volume_pending) settings_changed(menu);
}

void menu_open(struct Menu *menu, bool running, bool touch_down)
{
    menu->screen = MENU_HOME;
    menu->selected = menu->first = 0;
    menu->waiting = false;
    menu->scrolling = false;
    menu->touch_down = touch_down;
    menu->running = running;
    menu->status = NULL;
}

unsigned game_keys(const struct Settings *settings, KeyMask physical, bool portrait)
{
    if (!physical) return 0;
    unsigned keys = 0;
    for (unsigned i = 0; i < GAME_KEYS; ++i)
        keys |= ((physical >> settings->binding[i]) & 1u) << i;
    if (portrait && settings->binding[0] == 0 && settings->binding[1] == 1 &&
        settings->binding[2] == 2 && settings->binding[3] == 3)
        keys = portrait_keys(keys);
    return keys;
}

unsigned menu_count(const struct Menu *menu)
{
    switch (menu->screen) {
    case MENU_HOME: return sizeof main_items / sizeof *main_items;
    case MENU_ROMS: return menu->library.count;
    case MENU_DISPLAY: return DISPLAY_ROWS;
    case MENU_KEYS: return GAME_KEYS + 1;
    case MENU_SAVE: case MENU_LOAD: return STATE_SLOTS;
    case MENU_RESET: return 2;
    case MENU_TOUCH: return 0;
    case MENU_AUDIO: return AUDIO_ROWS;
    }
    return 0;
}

unsigned menu_row_step(const struct Menu *menu)
{
    if (menu->screen == MENU_HOME) return MENU_HOME_STEP;
    if (menu->screen == MENU_SAVE || menu->screen == MENU_LOAD) return MENU_SLOT_STEP;
    return MENU_ROW_STEP;
}

const char *menu_title(const struct Menu *menu)
{
    static const char *const titles[] = {
        "PAUSE", "ROM LIBRARY", "DISPLAY", "KEY MAPPING", "SAVE STATE", "LOAD STATE", "RESET GAME",
        "CALIBRATE PEN", "AUDIO"
    };
    return titles[menu->screen];
}

const char *menu_label(const struct Menu *menu, unsigned row)
{
    static const char *const slots[] = {"SLOT 1", "SLOT 2", "SLOT 3"};
    switch (menu->screen) {
    case MENU_HOME: return main_items[row];
    case MENU_ROMS: return menu->library.roms[row].name;
    case MENU_DISPLAY: {
        static const char *const items[] = {"GAME SCALE", "LCD REFRESH", "PEN CHECK", "DEBUG INFO"};
        return items[row];
    }
    case MENU_KEYS: return key_items[row];
    case MENU_SAVE: case MENU_LOAD: return slots[row];
    case MENU_RESET: return row ? "RESET CARTRIDGE" : "CANCEL";
    case MENU_AUDIO: {
        static const char *const items[] = {"OUTPUT", "VOLUME", "TEST TONE"};
        return items[row];
    }
    case MENU_TOUCH: break;
    }
    return "";
}

const char *menu_value(const struct Menu *menu, unsigned row)
{
    if (menu->screen == MENU_AUDIO) {
        unsigned route = menu->settings.route;
        if (row == AUDIO_OUTPUT_ROW) return route == AUDIO_HEADPHONES ? "HEADPHONES" : "SPEAKER";
        if (row == AUDIO_TEST_ROW) return NULL;
        unsigned level = menu->settings.level[route], max = max_level[route];
        static char value[8];
        value[0] = '0' + level/10;
        value[1] = '0' + level%10;
        value[2] = ' ';
        value[3] = '/';
        value[4] = ' ';
        value[5] = '0' + max/10;
        value[6] = '0' + max%10;
        return value;
    }
    if (menu->screen == MENU_DISPLAY) {
        if (row == SCALE_ROW) return scales[menu->settings.display];
        if (row == REFRESH_ROW) return menu->settings.refresh == REFRESH_FULL ? "FULL" : "AUTO";
        unsigned flag = row == PEN_CHECK_ROW ? OPT_PEN_CHECK : OPT_DEBUG;
        return menu->settings.options & flag ? "ON" : "OFF";
    }
    if (menu->screen == MENU_KEYS && row < GAME_KEYS)
        return menu->waiting && row == menu->selected ? "PRESS KEY" :
            physical_names[menu->settings.binding[row]];
    return NULL;
}

const char *menu_hint(const struct Menu *menu)
{
    if (menu->screen != MENU_DISPLAY) return NULL;
    static const char *const hints[] = {
        "PORTRAIT GAME SCREEN SIZE", "LCD UPDATE METHOD",
        "BOOK / PAD COORDINATES IN PORTRAIT", "EMU / LCD FPS IN THE SIDE MARGIN",
    };
    return hints[menu->selected];
}

static void select_screen(struct Menu *menu, enum MenuScreen screen)
{
    menu->screen = screen;
    menu->selected = menu->first = 0;
    menu->scrolling = false;
    menu->status = NULL;
    menu->calibration_step = 0;
    if (screen == MENU_ROMS) {
        if (!menu->card_readable || !storage_library(&menu->library)) {
            menu->library.count = 0;
            menu->status = "SD CARD UNAVAILABLE";
        } else if (!menu->library.count) {
            menu->status = "ADD ROMS TO SD /ROMS/PICO";
        } else if (menu->library.more) {
            menu->status = "FIRST 256 ROMS";
        } else {
            menu->status = menu->library.legacy ? "SD /ROMS" : "SD /ROMS/PICO";
        }
    }
    if ((screen == MENU_SAVE || screen == MENU_LOAD) && !storage_ready())
        menu->status = "SAVE PARTITION UNAVAILABLE";
    if (screen == MENU_RESET) menu->status = "CURRENT PROGRESS WILL BE LOST";
}

void menu_open_library(struct Menu *menu)
{
    select_screen(menu, MENU_ROMS);
}

struct Rect menu_scroll_thumb(unsigned count, unsigned first)
{
    const unsigned height = MENU_SCROLL_H * MENU_ROWS / count;
    const unsigned y = (MENU_SCROLL_H-height) * first / (count-MENU_ROWS);
    return (struct Rect){MENU_SCROLL_X, MENU_ROW_TOP+y, MENU_SCROLL_W, height};
}

static bool scroll_roms(struct Menu *menu, unsigned count, struct Touch touch, bool tap)
{
    if (!touch.down) menu->scrolling = false;
    if (tap && touch.pos.x >= MENU_SCROLL_X && touch.pos.x < MENU_SCROLL_X+MENU_SCROLL_W &&
        touch.pos.y >= MENU_ROW_TOP && touch.pos.y < MENU_ROW_TOP+MENU_SCROLL_H) {
        const struct Rect thumb = menu_scroll_thumb(count, menu->first);
        menu->scrolling = true;
        menu->scroll_grab = touch.pos.y >= thumb.y && touch.pos.y < thumb.y+thumb.h
                           ? touch.pos.y-thumb.y : thumb.h/2;
        if (touch.pos.y >= thumb.y && touch.pos.y < thumb.y+thumb.h) return true;
    }
    if (!menu->scrolling) return false;
    const unsigned travel = MENU_SCROLL_H - menu_scroll_thumb(count, 0).h;
    int y = (int)touch.pos.y - MENU_ROW_TOP - (int)menu->scroll_grab;
    if (y < 0) y = 0;
    if ((unsigned)y > travel) y = travel;
    menu->first = ((unsigned)y * (count-MENU_ROWS) + travel/2) / travel;
    if (menu->selected < menu->first) menu->selected = menu->first;
    if (menu->selected >= menu->first+MENU_ROWS) menu->selected = menu->first+MENU_ROWS-1;
    return true;
}

static void rebind(struct Menu *menu, unsigned key)
{
    unsigned selected = menu->selected;
    unsigned old = menu->settings.binding[selected];
    for (unsigned i = 0; i < GAME_KEYS; ++i) {
        if (menu->settings.binding[i] == key) menu->settings.binding[i] = old;
    }
    menu->settings.binding[selected] = key;
    menu->waiting = false;
    if (old != key) settings_changed(menu);
    else menu->status = NULL;
}

enum MenuAction menu_input(struct Menu *menu, KeyMask presses, struct Touch touch)
{
    bool tap = touch.down && !menu->touch_down;
    menu->touch_down = touch.down;
    if ((presses & KEY_MENU) || (tap && menu->screen != MENU_HOME && menu->screen != MENU_TOUCH &&
                                touch.pos.y >= 772 && touch.pos.x < 178)) {
        if (menu->waiting) {
            menu->waiting = false;
            menu->status = NULL;
        } else if (menu->screen == MENU_HOME) {
            return MENU_RESUME;
        } else {
            select_screen(menu, MENU_HOME);
        }
        return MENU_STAY;
    }
    if (menu->waiting) {
        presses &= (UINT64_C(1) << PHYSICAL_KEYS)-1;
        if (presses) rebind(menu, __builtin_ctzll(presses));
        return MENU_STAY;
    }
    presses = portrait_keys(presses);

    if (menu->screen == MENU_TOUCH) {
        if (tap) {
            unsigned n = menu->calibration_step++;
            menu->calibration_samples.raw[n][0] = touch.raw_x;
            menu->calibration_samples.raw[n][1] = touch.raw_y;
            if (menu->calibration_step == 3) {
                if (calibration_valid(&menu->calibration_samples)) {
                    menu->settings.calibration = menu->calibration_samples;
                    menu->settings.calibrated = true;
                    select_screen(menu, MENU_HOME);
                    settings_changed(menu);
                } else {
                    menu->calibration_step = 0;
                    menu->status = "TRY AGAIN / TAP EACH CROSS";
                }
            }
        }
        return MENU_STAY;
    }
    unsigned count = menu_count(menu);
    if (!count) return MENU_STAY;
    const bool library = menu->screen == MENU_ROMS;
    const bool scrollbar = library && count > MENU_ROWS;
    if (scrollbar && scroll_roms(menu, count, touch, tap)) return MENU_STAY;
    bool choose = (presses & KEY_RED) != 0;
    unsigned step = menu_row_step(menu);
    if (tap && touch.pos.x >= 20 && touch.pos.x < (scrollbar ? MENU_SCROLL_X : 460) &&
        touch.pos.y >= MENU_ROW_TOP && touch.pos.y < MENU_ROW_TOP+count*step && touch.pos.y < MENU_ROW_TOP+MENU_ROWS*step) {
        unsigned row = (touch.pos.y - MENU_ROW_TOP)/step;
        if (menu->first + row < count) {
            menu->selected = menu->first + row;
            choose = true;
        }
    }
    bool prev = tap && touch.pos.y >= 772 && touch.pos.x >= 178 && touch.pos.x < 319;
    bool next = tap && touch.pos.y >= 772 && touch.pos.x >= 319;
    if ((presses & KEY_UP) && menu->selected) --menu->selected;
    if ((presses & KEY_DOWN) && menu->selected+1 < count) ++menu->selected;
    if (library) {
        if (prev || (presses & KEY_LEFT)) {
            menu->first = menu->first >= MENU_ROWS ? menu->first-MENU_ROWS : 0;
            menu->selected = menu->first;
        }
        if ((next || (presses & KEY_RIGHT)) && menu->first+MENU_ROWS < count) {
            menu->first += MENU_ROWS;
            if (menu->first > count-MENU_ROWS) menu->first = count-MENU_ROWS;
            menu->selected = menu->first;
        }
        if (menu->selected < menu->first) menu->first = menu->selected;
        if (menu->selected >= menu->first+MENU_ROWS)
            menu->first = menu->selected-MENU_ROWS+1;
    } else {
        menu->first = menu->selected / MENU_ROWS * MENU_ROWS;
    }
    if (menu->screen == MENU_AUDIO && (presses & (KEY_VOLUME_DOWN | KEY_VOLUME_UP))) {
        if (menu_change_volume(menu, !!(presses & KEY_VOLUME_UP) - !!(presses & KEY_VOLUME_DOWN)))
            menu_commit_volume(menu);
        return MENU_STAY;
    }
    if (menu->screen == MENU_AUDIO && menu->selected == AUDIO_VOLUME_ROW) {
        bool down = (presses & KEY_LEFT) || (tap && choose && touch.pos.x < PORTRAIT_W/2);
        bool up = (presses & KEY_RIGHT) || (choose && !down);
        if (menu_change_volume(menu, (int)up-(int)down)) {
            menu_commit_volume(menu);
        } else if (!menu->status) {
            menu->status = "LEFT / RIGHT TO ADJUST";
        }
        return MENU_STAY;
    }
    if (!choose) return MENU_STAY;

    unsigned row = menu->selected;
    switch (menu->screen) {
    case MENU_HOME: {
        if (!row) return MENU_RESUME;
        static const enum MenuScreen target[] = {
            MENU_HOME, MENU_ROMS, MENU_DISPLAY, MENU_KEYS, MENU_SAVE, MENU_LOAD, MENU_RESET,
            MENU_TOUCH, MENU_AUDIO
        };
        if (row >= 4 && row <= 6 && !menu->running) menu->status = "LOAD A CARTRIDGE FIRST";
        else select_screen(menu, target[row]);
        break;
    }
    case MENU_ROMS: return MENU_ROM_SELECTED;
    case MENU_DISPLAY:
        if (row == SCALE_ROW) menu->settings.display = (menu->settings.display+1) % DISPLAY_MODES;
        else if (row == REFRESH_ROW) menu->settings.refresh = (menu->settings.refresh+1) % REFRESH_MODES;
        else menu->settings.options ^= row == PEN_CHECK_ROW ? OPT_PEN_CHECK : OPT_DEBUG;
        settings_changed(menu);
        break;
    case MENU_KEYS:
        if (row == GAME_KEYS) {
            for (unsigned i = 0; i < GAME_KEYS; ++i) menu->settings.binding[i] = i;
            settings_changed(menu);
        } else {
            menu->waiting = true;
            menu->status = "PRESS A KEY / BACK TO CANCEL";
        }
        break;
    case MENU_SAVE:
        if (storage_ready()) return MENU_SAVE_SLOT;
        break;
    case MENU_LOAD:
        if (storage_ready()) return MENU_LOAD_SLOT;
        break;
    case MENU_AUDIO:
        if (row == AUDIO_TEST_ROW) return MENU_TEST_TONE;
        menu->settings.route = (menu->settings.route+1) % AUDIO_ROUTES;
        settings_changed(menu);
        break;
    case MENU_TOUCH:
        break;
    case MENU_RESET:
        if (row) return MENU_RESET_GAME;
        select_screen(menu, MENU_HOME);
        break;
    }
    return MENU_STAY;
}

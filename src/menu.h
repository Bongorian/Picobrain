#pragma once
#include "storage.h"

enum DisplayMode { DISPLAY_FIT, DISPLAY_NATIVE, DISPLAY_ZOOM, DISPLAY_MODES };
enum RefreshMode { REFRESH_AUTO, REFRESH_FULL, REFRESH_MODES };
enum DisplayOption { OPT_PEN_CHECK = 1u, OPT_DEBUG = 2u };

struct Settings {
    uint8_t version, display, refresh, binding[GAME_KEYS];
    uint8_t route, calibrated;
    struct Calibration calibration;
    uint8_t level[AUDIO_ROUTES];
    uint8_t options;
};

enum MenuScreen { MENU_HOME, MENU_ROMS, MENU_DISPLAY, MENU_KEYS, MENU_SAVE, MENU_LOAD, MENU_RESET, MENU_TOUCH, MENU_AUDIO };
enum MenuAction { MENU_STAY, MENU_RESUME, MENU_ROM_SELECTED, MENU_SAVE_SLOT,
                  MENU_LOAD_SLOT, MENU_RESET_GAME, MENU_TEST_TONE };

enum { MENU_ROWS = 10, MENU_ROW_TOP = 132, MENU_ROW_STEP = 54, MENU_HOME_STEP = 60,
       MENU_SLOT_STEP = 152 };
enum { MENU_SCROLL_X = 430, MENU_SCROLL_W = 30,
       MENU_SCROLL_H = MENU_ROWS * MENU_ROW_STEP - 6 };
struct Menu {
    enum MenuScreen screen;
    unsigned selected, first, calibration_step;
    bool waiting, running, card_readable, touch_down, scrolling, volume_pending;
    unsigned scroll_grab;
    const char *status;
    const char *cartridge;
    struct Settings settings;
    struct Calibration calibration_samples;
    struct Library library;
};

void menu_init(struct Menu *menu);
void menu_open_library(struct Menu *menu);
void menu_open(struct Menu *menu, bool running, bool touch_down);
enum MenuAction menu_input(struct Menu *menu, KeyMask presses, struct Touch touch);
unsigned menu_count(const struct Menu *menu);
unsigned menu_row_step(const struct Menu *menu);
struct Rect menu_scroll_thumb(unsigned count, unsigned first);
const char *menu_title(const struct Menu *menu);
const char *menu_label(const struct Menu *menu, unsigned index);
const char *menu_value(const struct Menu *menu, unsigned index);
const char *menu_hint(const struct Menu *menu);
unsigned game_keys(const struct Settings *settings, KeyMask physical, bool portrait);
bool menu_change_volume(struct Menu *menu, int delta);
void menu_commit_volume(struct Menu *menu);

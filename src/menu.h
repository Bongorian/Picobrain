#pragma once
#include "storage.h"

enum DisplayMode { DISPLAY_FIT, DISPLAY_NATIVE, DISPLAY_ZOOM, DISPLAY_MODES };
enum RefreshMode { REFRESH_AUTO, REFRESH_FULL, REFRESH_MODES };

struct Settings {
    uint8_t version, display, refresh, binding[GAME_KEYS];
};

enum MenuScreen { MENU_HOME, MENU_ROMS, MENU_DISPLAY, MENU_KEYS, MENU_SAVE, MENU_LOAD, MENU_RESET };
enum MenuAction { MENU_STAY, MENU_RESUME, MENU_ROM_SELECTED, MENU_SAVE_SLOT,
                  MENU_LOAD_SLOT, MENU_RESET_GAME };

enum { MENU_ROWS = 10, MENU_ROW_TOP = 132, MENU_ROW_STEP = 54, MENU_HOME_STEP = 74 };
struct Menu {
    enum MenuScreen screen;
    unsigned selected, first;
    bool waiting, running, card_readable, touch_down;
    const char *status;
    const char *cartridge;
    struct Settings settings;
    struct Library library;
};

void menu_init(struct Menu *menu);
void menu_open(struct Menu *menu, bool running, bool touch_down);
enum MenuAction menu_input(struct Menu *menu, unsigned presses, struct Touch touch);
unsigned menu_count(const struct Menu *menu);
const char *menu_title(const struct Menu *menu);
const char *menu_label(const struct Menu *menu, unsigned index);
const char *menu_value(const struct Menu *menu, unsigned index);
unsigned game_keys(const struct Settings *settings, unsigned physical);

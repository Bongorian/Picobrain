#include "bootstrap.h"
#include "board.h"
#include "emulator.h"

enum {
    STORY_ADDR = 0x43000000, DEMO_ADDR = 0x43800000,
    LOADER_V2 = 0x50424332, LOADER_FAST_RAM = 0x50424333,
    LOADER_AUTORUN = 0x50424131,
};

static bool start_pack(struct Story *story, uintptr_t addr, uint32_t length)
{
    return story_open(story, (const void *)addr, length) &&
           emulator_load(story->rom, story->rom_size);
}

struct Launch bootstrap(struct Story *story)
{
    const volatile uint32_t *const story_info = (const volatile uint32_t *)(STORY_ADDR - 16);
    const volatile uint32_t *const demo_info = (const volatile uint32_t *)(DEMO_ADDR - 16);
    const bool fast_ram = story_info[1] == LOADER_FAST_RAM;
    const bool versioned = fast_ram || story_info[1] == LOADER_V2;
    const uint32_t story_size = story_info[0], demo_size = versioned ? demo_info[0] : 0;
    struct Launch launch = {.full_refresh = !versioned || story_info[2] == 1};

    if (fast_ram && wait_clear(LCDIF, 1, 100000)) ram_cache_enable();

    if (story_info[3] != LOADER_AUTORUN) {
        story_open(story, NULL, 0);
        return launch;
    }
    if (start_pack(story, STORY_ADDR, story_size))
        launch.mode = LAUNCH_STORY;
    else if (demo_size && start_pack(story, DEMO_ADDR, demo_size))
        launch.mode = story_size ? LAUNCH_RECOVERY : LAUNCH_DEMO;
    else {
        story_open(story, NULL, 0);
        launch.mode = (story_size || demo_size) ? LAUNCH_INVALID : LAUNCH_EMPTY;
    }
    return launch;
}

#pragma once
#include "story.h"

enum { ROM_COUNT = 48, STATE_SLOTS = 3, STATE_LIMIT = 320 * 512 };
struct RomEntry {
    char name[13];
    uint32_t cluster, size;
};

struct Library {
    struct RomEntry roms[ROM_COUNT];
    unsigned count;
    bool more;
};

uint32_t data_crc(const void *data, size_t size);
bool storage_mount(void);
bool storage_library(struct Library *list);
bool storage_rom(const struct RomEntry *entry, struct Story *story);
bool storage_demo(struct Story *story);
void storage_keep_rom(void);
bool storage_ready(void);
bool storage_save(unsigned slot, uint32_t rom_crc, uint32_t rom_size,
                  const void *data, unsigned size);
bool storage_load(unsigned slot, uint32_t rom_crc, uint32_t rom_size,
                  void *data, unsigned size);

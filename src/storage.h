#pragma once
#include "story.h"

enum { ROM_COUNT = 256, ROM_NAME_SIZE = 36, FAT_NAME_SIZE = 256,
       STATE_SLOTS = 3, STATE_LIMIT = 320 * 512 };
struct CardFile { uint32_t cluster, size; };
struct RomEntry {
    char name[ROM_NAME_SIZE];
    uint16_t stem[FAT_NAME_SIZE];
    struct CardFile file;
};

struct Library {
    struct RomEntry roms[ROM_COUNT];
    unsigned count;
    bool more, legacy;
};

enum RomLoad { ROM_OK, ROM_INVALID, ROM_BOOK_INVALID };

uint32_t data_crc(const void *data, size_t size);
bool storage_mount(void);
bool storage_library(struct Library *list);
enum RomLoad storage_rom(const struct RomEntry *entry, struct Story *story);
bool storage_demo(struct Story *story);
void storage_keep_rom(void);
bool storage_ready(void);
bool storage_save(unsigned slot, uint32_t rom_crc, uint32_t rom_size,
                  const void *data, unsigned size);
bool storage_load(unsigned slot, uint32_t rom_crc, uint32_t rom_size,
                  void *data, unsigned size);

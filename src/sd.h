#pragma once
#include "story.h"

typedef union {
    uint8_t bytes[512];
    uint32_t words[128];
} Sector;

bool sd_read(uint32_t lba, Sector *sector);
bool sd_write(uint32_t lba, const Sector *sector);

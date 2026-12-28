#pragma once
#include "story.h"

typedef union {
    uint8_t bytes[512];
    uint32_t words[128];
} Sector;

enum { SD_KEY_COLUMN = 5, SD_POWER_PIN = 1u << 21 };
void sd_test_key_column(void);
bool sd_key_column_enabled(void);
bool sd_check_key_column(bool driven_high);
bool sd_read(uint32_t lba, Sector *sector);
bool sd_write(uint32_t lba, const Sector *sector);

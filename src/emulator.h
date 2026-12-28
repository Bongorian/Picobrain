#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "story.h"

enum { VIDEO_W = 320, VIDEO_H = 240, AUDIO_RATE = 44100 };

struct Video {
    unsigned x, y, w, h;
    uint16_t pixels[VIDEO_H][VIDEO_W];
};
struct StatePreview;

extern struct Video video;
bool emulator_load(const uint8_t *rom, size_t length);
void emulator_reset(void);
bool emulator_save(unsigned slot, uint32_t rom_crc, uint32_t rom_size, unsigned page,
                   const uint16_t *thumbnail);
void emulator_preview(unsigned slot, uint32_t rom_crc, uint32_t rom_size, struct StatePreview *preview);
bool emulator_restore(unsigned slot, uint32_t rom_crc, uint32_t rom_size, unsigned *page);
unsigned emulator_fps(void);
void emulator_frame(unsigned keys, unsigned page, struct Pen pen, bool draw);
void emulator_poll_input(void);
void audio_push(const int16_t *pcm, unsigned samples);

#pragma once
#include "emulator.h"

enum { TV_X = 34, TV_Y = 12, TV_W = 412, TV_H = 300 };

void view_background(uint16_t *fb, bool running);
void view_book(uint16_t *fb, const uint16_t *page, unsigned number);
void view_pad(uint16_t *fb);
void view_video(uint16_t *fb, const struct Video *source);
void view_pen(uint16_t *fb, struct Point p, bool erase);
void view_audio(uint16_t *fb, bool audible);

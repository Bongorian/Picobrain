#pragma once
#include "emulator.h"

bool uvc_open(void);
void uvc_close(void);
void uvc_poll(void);
bool uvc_frame_due(uint32_t now);
void uvc_frame(const struct Video *source, uint32_t now, bool timing_marker);

#pragma once
#include "story.h"

enum LaunchMode { LAUNCH_EMPTY, LAUNCH_INVALID, LAUNCH_DEMO, LAUNCH_RECOVERY, LAUNCH_STORY };
struct Launch {
    enum LaunchMode mode;
    bool full_refresh;
};

struct Launch bootstrap(struct Story *story);

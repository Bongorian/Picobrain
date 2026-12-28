#include "board.h"
#include <errno.h>
#include <sys/time.h>
#include <sys/types.h>

void *_sbrk(ptrdiff_t size)
{
    static uintptr_t end = 0x42400000;
    const uintptr_t next = end + size;
    if (next < 0x42400000 || next > 0x42800000) {
        errno = ENOMEM;
        return (void *)-1;
    }
    const uintptr_t before = end;
    end = next;
    return (void *)before;
}

int gettimeofday(struct timeval *value, void *zone)
{
    (void)zone;
    const uint32_t time = now_us();
    value->tv_sec = time / 1000000;
    value->tv_usec = time % 1000000;
    return 0;
}

void lprintf(const char *message, ...)
{
    (void)message;
}

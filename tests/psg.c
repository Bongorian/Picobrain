#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "sn76496.h"

/* Compile a second copy of the pinned implementation as the reference. */
extern int *reference_regs;
int reference_init(int clock, int rate);
void reference_write(int value);
void reference_update(short *buffer, int length, int stereo);
void reference_config(int panning);

static uint32_t sequence = 1;

static unsigned sample_value(void)
{
    sequence = 1664525u * sequence + 1013904223u;
    return sequence >> 16;
}

static void write_pair(int value)
{
    SN76496Write(value);
    reference_write(value);
}

int main(void)
{
    const int clocks[] = {3579545, 3546893};
    for (unsigned region = 0; region < sizeof clocks / sizeof *clocks; ++region) {
        SN76496_init(clocks[region], 44100);
        reference_init(clocks[region], 44100);
        for (unsigned i = 0; i < 512; ++i) {
            /* Exercise silent noise and then unmute it without resetting its phase. */
            if (!(i % 8)) {
                for (unsigned ch = 0; ch < 4; ++ch)
                    write_pair(0x9f | (ch << 5));
                write_pair(0xe0 | (sample_value() & 7));
                write_pair(0xc0 | (sample_value() & 15));
                write_pair(sample_value() & 63);
            } else if (i % 8 >= 4) {
                write_pair(0x80 | (sample_value() & 127));
                write_pair(0xf0 | (sample_value() & 7));
            }
            int panning = sample_value() & 255;
            SN76496Config(panning);
            reference_config(panning);
            short optimized[1764], reference[1764];
            for (unsigned j = 0; j < sizeof reference / sizeof *reference; ++j)
                optimized[j] = reference[j] = (short)(sample_value() & 4095);
            int length = sample_value() % 883;
            SN76496Update(optimized, length, i & 1);
            reference_update(reference, length, i & 1);
            assert(!memcmp(optimized, reference, sizeof reference));
            /* The serialized region includes the four counters and noise register. */
            assert(!memcmp(sn76496_regs, reference_regs, 28 * sizeof *reference_regs));
        }
    }
    puts("PSG muted spans match reference PCM and state (NTSC/PAL, mono/stereo)");
}

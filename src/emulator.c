#include "emulator.h"
#include <pico/pico_int.h>

struct Video video = {.w = VIDEO_W, .h = 224};
static int16_t samples[AUDIO_RATE / 50 + 4] __attribute__((aligned(16)));
static const size_t cartridge_limit = 0x400000;
static uint8_t *const cartridge = (uint8_t *)0x42800000;

void emu_video_mode_change(int line, int lines, int col, int cols)
{
    if (line < 0 || lines <= 0 || line + lines > VIDEO_H ||
        col < 0 || cols <= 0 || col + cols > VIDEO_W)
        return;
    video.x = col;
    video.y = line;
    video.w = cols;
    video.h = lines;
}

static void write_sound(int bytes)
{
    audio_push(samples, bytes / sizeof samples[0]);
}

bool emulator_load(const uint8_t *rom, size_t length)
{
    if (!rom || length < 0x200 || length > cartridge_limit)
        return false;

    const uint32_t pc = ((uint32_t)rom[4] << 24) | ((uint32_t)rom[5] << 16)
                      | ((uint32_t)rom[6] << 8) | rom[7];
    if ((pc & 1) || pc < 8 || pc >= length)
        return false;

    unsigned padded = (length + 3) & ~3u;
    memset(cartridge, 0xff, cartridge_limit + 4);
    for (unsigned i = 0; i < padded; i += 2) {
        if (i + 1 < length) cartridge[i] = rom[i + 1];
        if (i < length) cartridge[i + 1] = rom[i];
    }
    cartridge[padded] = 0x00;
    cartridge[padded + 1] = 0x60;
    cartridge[padded + 2] = 0xfe;
    cartridge[padded + 3] = 0xff;

    PicoIn.sndRate = AUDIO_RATE;
    PicoIn.sndOut = samples;
    PicoIn.writeSound = write_sound;
    PicoIn.opt = POPT_EN_PSG | POPT_DIS_IDLE_DET | POPT_DIS_32C_BORDER;
    PicoInit();
    Pico.rom = cartridge;
    Pico.romsize = padded;
    PicoInitPico();
    PicoMemSetupPico();
    PicoPower();
    PicoDrawSetOutFormat(PDF_RGB555, 0);
    PicoDrawSetOutBuf(video.pixels, sizeof video.pixels[0]);
    PicoLoopPrepare();
    return true;
}

void emulator_reset(void)
{
    PicoReset();
    PicoLoopPrepare();
}

unsigned emulator_fps(void)
{
    return Pico.m.pal ? 50 : 60;
}

void emulator_frame(unsigned keys, unsigned page, struct Pen pen, bool draw)
{
    PicoIn.pad[0] = (keys & 31) | (pen.down ? 32 : 0);
    PicoPicohw.pen_pos[0] = pen.x | (pen.down ? 0 : 0x8000);
    PicoPicohw.pen_pos[1] = pen.y | (pen.down ? 0 : 0x8000);
    PicoPicohw.page = page;
    PicoIn.skipFrame = !draw;
    PicoFrame();
}

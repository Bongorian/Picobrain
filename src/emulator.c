#include "emulator.h"
#include <pico/pico_int.h>
#include <pico/memory.h>
#include <pico/sound/sn76496.h>
#include "storage.h"

struct Video video;
static void (*pico_line_hook)(void);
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

static void service_scanline(void)
{
    pico_line_hook();
    if (!(Pico.m.scanline & 15)) emulator_poll_input();
}

bool emulator_load(const uint8_t *rom, size_t length)
{
    if (!rom || length < 0x200 || length > cartridge_limit)
        return false;

    const uint32_t pc = ((uint32_t)rom[4] << 24) | ((uint32_t)rom[5] << 16)
                      | ((uint32_t)rom[6] << 8) | rom[7];
    if ((pc & 1) || pc < 8 || pc >= length)
        return false;

    const unsigned padded = (length + 3) & ~3u;
    const unsigned words = length & ~3u;
    const unsigned mapped = (padded + M68K_BANK_SIZE - 1) & ~(M68K_BANK_SIZE - 1);
    memset(cartridge + words, 0xff, mapped + 4 - words);
    if ((uintptr_t)rom & 3) {
        for (unsigned i = 0; i < words; i += 2) {
            cartridge[i] = rom[i+1];
            cartridge[i+1] = rom[i];
        }
    } else {
        const uint32_t *source = __builtin_assume_aligned(rom, 4);
        uint32_t *destination = (uint32_t *)cartridge;
        for (unsigned i = 0; i < words/4; ++i) {
            uint32_t value = source[i];
            destination[i] = ((value & 0x00ff00ff) << 8) | ((value >> 8) & 0x00ff00ff);
        }
    }
    for (unsigned i = words; i < length; ++i)
        cartridge[i ^ 1] = rom[i];
    cartridge[padded] = 0x00;
    cartridge[padded + 1] = 0x60;
    cartridge[padded + 2] = 0xfe;
    cartridge[padded + 3] = 0xff;

    emu_video_mode_change(0, 224, 0, VIDEO_W);
    PicoIn.sndRate = AUDIO_RATE;
    PicoIn.sndOut = samples;
    PicoIn.writeSound = write_sound;
    PicoIn.opt = POPT_EN_PSG | POPT_DIS_IDLE_DET | POPT_DIS_32C_BORDER;
    PicoIn.AHW = PAHW_PICO;  // Select Pico before PicoInit configures audio.
    PicoInit();
    Pico.rom = cartridge;
    Pico.romsize = padded;
    PicoInitPico();
    pico_line_hook = PicoLineHook;
    PicoLineHook = service_scanline;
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

/* On-card ABI for the pinned PicoDrive core. Bump the version if the core's
   state layout or the serialized fields change. Restore only between frames. */
enum { SNAPSHOT_VERSION = 1 };
static struct Snapshot {
    uint32_t version, page, pcm_offset;
    int vdp_size, pcm_size, io_size;
    struct PicoMem memory;
    struct PicoMisc misc;
    struct PicoVideo vdp;
    struct PicoTiming timing;
    struct PicoSound sound;
    picohw_state pico;
    uint32_t psg[28];
    uint32_t cpu[0x60/4], video[512/4], pcm[256/4], io[256/4];
} snapshot;
_Static_assert(sizeof snapshot <= STATE_LIMIT, "snapshot exceeds SD bank");

void emulator_preview(unsigned slot, uint32_t rom_crc, uint32_t rom_size, struct StatePreview *preview)
{
    storage_preview(slot, rom_crc, rom_size, sizeof snapshot, preview);
}

bool emulator_save(unsigned slot, uint32_t rom_crc, uint32_t rom_size, unsigned page,
                   const uint16_t *thumbnail)
{
    snapshot.version = SNAPSHOT_VERSION;
    snapshot.page = page;
    snapshot.memory = PicoMem;
    snapshot.misc = Pico.m;
    snapshot.vdp = Pico.video;
    snapshot.timing = Pico.t;
    snapshot.sound = Pico.snd;
    snapshot.pico = PicoPicohw;
    snapshot.pcm_offset = PicoPicohw.xpcm_ptr - PicoPicohw.xpcm_buffer;
    snapshot.pico.xpcm_ptr = NULL;
    memcpy(snapshot.psg, sn76496_regs, sizeof snapshot.psg);
    SekPackCpu((void *)snapshot.cpu, 0);
    snapshot.vdp_size = PicoVideoSave(snapshot.video);
    snapshot.pcm_size = PicoPicoPCMSave(snapshot.pcm, sizeof snapshot.pcm);
    snapshot.io_size = io_ports_pack(snapshot.io, sizeof snapshot.io);
    return snapshot.pcm_size > 0 &&
           storage_save(slot, rom_crc, rom_size, &snapshot, sizeof snapshot, thumbnail, page);
}

bool emulator_restore(unsigned slot, uint32_t rom_crc, uint32_t rom_size, unsigned *page)
{
    if (!storage_load(slot, rom_crc, rom_size, &snapshot, sizeof snapshot) ||
        snapshot.version != SNAPSHOT_VERSION || snapshot.page >= STORY_PAGES ||
        snapshot.pcm_offset > sizeof snapshot.pico.xpcm_buffer ||
        snapshot.misc.pal != Pico.m.pal || snapshot.sound.len != Pico.snd.len ||
        snapshot.sound.len_use < 0 || (unsigned)snapshot.sound.len_use > sizeof samples/sizeof *samples ||
        snapshot.pcm_size <= 0 || (unsigned)snapshot.pcm_size > sizeof snapshot.pcm ||
        snapshot.io_size <= 0 || (unsigned)snapshot.io_size > sizeof snapshot.io ||
        snapshot.vdp_size <= 0 || (unsigned)snapshot.vdp_size > sizeof snapshot.video)
        return false;

    PicoMem = snapshot.memory;
    Pico.m = snapshot.misc;
    Pico.video = snapshot.vdp;
    Pico.snd = snapshot.sound;
    PicoPicohw = snapshot.pico;
    PicoPicohw.xpcm_ptr = PicoPicohw.xpcm_buffer + snapshot.pcm_offset;
    memcpy(sn76496_regs, snapshot.psg, sizeof snapshot.psg);
    PicoPicoPCMLoad(snapshot.pcm, snapshot.pcm_size);
    PicoPicoPCMRerate();
    io_ports_unpack(snapshot.io, snapshot.io_size);
    PicoLoopPrepare();
    PicoVideoLoad(snapshot.video, snapshot.vdp_size);
    SekUnpackCpu((const void *)snapshot.cpu, 0);
    Pico.t = snapshot.timing;
    *page = snapshot.page;
    return true;
}

/* PicoDrive's shared frame loop references devices exclusive to other consoles.
   Our loader only maps PAHW_PICO and never enables those devices. */
#include <pico/pico_int.h>
#include <pico/sound/vgm.h>

void PicoInitMCD(void) {}
void PicoPowerMCD(void) {}
int PicoResetMCD(void) { return 0; }
void PicoMCDPrepare(void) {}
void PicoFrameMCD(void) {}
void PicoSVPInit(void) {}
void vgm_reset(void) {}
void vgm_frame(void) {}

int (*PicoScan32xBegin)(unsigned);
int (*PicoScan32xEnd)(unsigned);

#include <pico/cd/megasd.h>
#include <pico/memory.h>

mcd_state *Pico_mcd;
/* The shared CPU serializers also reference the Mega CD sub-CPU. */
struct Cyclone PicoCpuCS68k;
unsigned int SekCycleCntS68k, SekCycleAimS68k;
u32 pcd_base_address;
struct megasd Pico_msd;
uptr s68k_read16_map[0x1000000 >> M68K_MEM_SHIFT];

void DmaSlowCell(u32 src, u32 dest, int count, unsigned char inc)
{
    (void)src; (void)dest; (void)count; (void)inc;
}
void pcd_pcm_update(s32 *buffer, int length, int stereo)
{
    (void)buffer; (void)length; (void)stereo;
}
size_t pm_read_audio(void *out, size_t size, pm_file *stream)
{
    (void)out; (void)size; (void)stream;
    return 0;
}
void mp3_update(s32 *buffer, int length, int stereo)
{
    (void)buffer; (void)length; (void)stereo;
}
void ogg_update(s32 *buffer, int length, int stereo)
{
    (void)buffer; (void)length; (void)stereo;
}

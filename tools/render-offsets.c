#include <stddef.h>
#include <pico/pico_int.h>

/* Emit the offsets consumed by PicoDrive's two ARM renderers using the
   target compiler and the same configuration as the C core. */
#define OFFSET(name, type, member) \
    __asm__ volatile("#define " #name " %c0" :: "i"(offsetof(struct type, member)))
#define EST(member) OFFSET(OFS_EST_##member, PicoEState, member)

void render_offsets(void)
{
    EST(Draw2FB);
    EST(Draw2Start);
    EST(DrawLineDest);
    EST(DrawScanline);
    EST(HighCol);
    EST(HighPal);
    EST(HighPreSpr);
    EST(Pico);
    EST(PicoMem_cram);
    EST(PicoMem_vram);
    EST(PicoOpt);
    EST(rendstatus);
    OFFSET(OFS_PMEM_vram, PicoMem, vram);
    OFFSET(OFS_PMEM_vsram, PicoMem, vsram);
    OFFSET(OFS_PicoIn_AHW, PicoInterface, AHW);
    OFFSET(OFS_PicoIn_filter, PicoInterface, filter);
    OFFSET(OFS_PicoIn_opt, PicoInterface, opt);
    OFFSET(OFS_Pico_m_dirtyPal, Pico, m.dirtyPal);
    OFFSET(OFS_Pico_m_hardware, Pico, m.hardware);
    OFFSET(OFS_Pico_video_reg, Pico, video.reg);
}

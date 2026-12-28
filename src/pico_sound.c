/*
 * PicoDrive sample scheduling for the Sega Pico-only build.
 * Derived from pico/sound/sound.c (Dave, 2004; notaz, 2006-2009;
 * irixxxx, 2019-2024), under the MAME license. See COPYING in PicoDrive.
 */
#include <pico/pico_int.h>
#include <pico/sound/sn76496.h>

void PsndInit(void) {}

void PsndRerate(int preserve_state)
{
    int fps = Pico.m.pal ? 50 : 60;
    int lines = Pico.m.pal ? 313 : 262;
    int clock = (Pico.m.pal ? OSC_PAL : OSC_NTSC)/15;
    if (preserve_state)
        SN76496_set_clockrate(clock, PicoIn.sndRate);
    else
        SN76496_init(clock, PicoIn.sndRate);

    Pico.snd.len = PicoIn.sndRate/fps;
    Pico.snd.len_e_add = ((PicoIn.sndRate-Pico.snd.len*fps) << 16)/fps;
    Pico.snd.len_e_cnt = 0;
    Pico.snd.smpl_mult = 65536LL * PicoIn.sndRate/(fps*lines);
    Pico.snd.clkz_mult = 16 * Pico.snd.smpl_mult * 15/7 / 488.5;
    Pico.snd.cdda_mult = 65536LL * 44100/PicoIn.sndRate;
    Pico.snd.cdda_div = 65536LL * PicoIn.sndRate/44100;

    if (PicoIn.sndOut) PsndClear();
    PicoReratePico();
}

void PsndReset(void)
{
    PsndRerate(0);
    /* Retain the legacy snapshot values for the unused FM timer fields. */
    Pico.t.ym2612_busy = Pico.t.ym2612_decay = 0;
    Pico.t.timer_a_next_oflow = Pico.t.timer_b_next_oflow = TIMER_NO_OFLOW;
    Pico.t.timer_a_step = TIMER_A_TICK_ZCYCLES * 1024;
    Pico.t.timer_b_step = TIMER_B_TICK_ZCYCLES * 256;
}

void PsndStartFrame(void)
{
    Pico.snd.len_use = Pico.snd.len;
    Pico.snd.len_e_cnt += Pico.snd.len_e_add;
    if (Pico.snd.len_e_cnt >= 0x10000) {
        Pico.snd.len_e_cnt -= 0x10000;
        ++Pico.snd.len_use;
    }
}

void PsndClear(void)
{
    Pico.snd.dac_pos = Pico.snd.fm_pos = Pico.snd.psg_pos =
        Pico.snd.ym2413_pos = Pico.snd.pcm_pos = 0;
    if (PicoIn.sndOut) {
        unsigned length = Pico.snd.len + !!Pico.snd.len_e_add;
        memset(PicoIn.sndOut, 0, length * sizeof *PicoIn.sndOut);
    }
}

/* Render writes between scanlines with the core's Q20 timing. */
static int sample_span(unsigned *position, int cycles, int *start)
{
    *start = (*position + 0x80000) >> 20;
    /* A 68000 instruction can finish past the frame deadline. Keep the
       write within the current set of samples, and never render it twice. */
    if (cycles <= 0) return 0;
    uint64_t end = (uint64_t)(unsigned)cycles * Pico.snd.clkz_mult;
    const unsigned limit = (unsigned)Pico.snd.len_use << 20;
    if (end > limit) end = limit;
    if (end <= *position) return 0;
    *position = end;
    return ((*position + 0x80000) >> 20) - *start;
}

void PsndDoPSG(int cycles)
{
    if (!PicoIn.sndOut) return;
    int start;
    int length = sample_span(&Pico.snd.psg_pos, cycles, &start);
    if (length > 0 && (PicoIn.opt & POPT_EN_PSG))
        SN76496Update(PicoIn.sndOut+start, length, 0);
}

void PsndDoPCM(int cycles)
{
    if (!PicoIn.sndOut) return;
    int start;
    int length = sample_span(&Pico.snd.pcm_pos, cycles, &start);
    if (length > 0) PicoPicoPCMUpdate(PicoIn.sndOut+start, length, 0);
}

void PsndGetSamples(int line)
{
    (void)line;
    int length = Pico.snd.len_use;
    int psg = (Pico.snd.psg_pos+0x80000) >> 20;
    int pcm = (Pico.snd.pcm_pos+0x80000) >> 20;
    int16_t *out = PicoIn.sndOut;
    if (out && psg < length && (PicoIn.opt & POPT_EN_PSG))
        SN76496Update(out+psg, length-psg, 0);
    /* The ADPCM chip still needs to signal interrupts with no audio output. */
    if (pcm < length) PicoPicoPCMUpdate(out ? out+pcm : NULL, length-pcm, 0);
    if (PicoIn.writeSound && out) PicoIn.writeSound(length * sizeof *out);
    PsndClear();
}

/* Shared Mega Drive memory handlers also link into the Pico memory map. */
void PsndDoDAC(int cycles) { (void)cycles; }
void PsndDoFM(int cycles) { (void)cycles; }

#pragma once
/* Complete upstream's NO_32X/NO_SMS compile-time fallbacks for shared code. */
#include <pico/pico_int.h>
#define PicoPrepareMS() ((void)0)
#define Pico32xPrepare() ((void)0)
#define p32x_sync_sh2s(target) ((void)(target))
#define PicoRead8_32x(a) ((void)(a), 0xffu)
#define PicoRead16_32x(a) ((void)(a), 0xffffu)
#define PicoWrite8_32x(a, d) ((void)(a), (void)(d))
#define PicoWrite16_32x(a, d) ((void)(a), (void)(d))
#define PicoDrawSetOutFormat32x(format, lines) ((void)(format), (void)(lines))
#define PicoDrawSetOutBuf32X(buf, stride) ((void)(buf), (void)(stride))
extern int (*PicoScan32xBegin)(unsigned);
extern int (*PicoScan32xEnd)(unsigned);

#define z80_cyclesLeft 0
#define z80_subCLeft(cycles) ((void)(cycles))
#define z80_pc() 0

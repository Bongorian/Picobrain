.DELETE_ON_ERROR:
.DEFAULT_GOAL := all

CROSS_COMPILE ?= arm-none-eabi-
ARM := $(CROSS_COMPILE)gcc
PICO ?= .deps/picodrive
BRAIN_BOOT ?= ../binar-y/vendor/boot.zip
EMULATE_BOOT ?= $(wildcard $(BRAIN_BOOT))
ARCH := -mcpu=arm926ej-s -marm -mfloat-abi=soft
CFLAGS_ARM := $(ARCH) -O3 -g -std=gnu11 -ffreestanding -fno-common -ffunction-sections -fdata-sections -fno-strict-aliasing
CORE_FLAGS := -DNO_SMS -DNO_32X -DEMU_C68K -DNDEBUG -DPICO_ONLY_BUILD
INCLUDES := -I src -isystem $(PICO) $(if $(NEWLIB_INCLUDE),-isystem $(NEWLIB_INCLUDE))
CORE_CFLAGS := $(CFLAGS_ARM) $(CORE_FLAGS) $(INCLUDES) -include src/core_trim.h -MMD -MP
WARNING := -Wall -Wextra -Werror

CORE := pico/pico.c pico/sek.c pico/memory.c pico/videoport.c pico/draw.c \
        pico/misc.c pico/eeprom.c pico/pico/pico.c pico/pico/memory.c pico/pico/xpcm.c \
        pico/sound/sn76496.c
CORE_ASM := pico/m68kif_cyclone.s cpu/cyclone/tools/idle.s
CORE_RENDER := pico/draw_arm.S
CORE_OBJECTS := $(addprefix build/core/,$(CORE:.c=.o) $(CORE_ASM:.s=.o) $(CORE_RENDER:.S=.o)) build/core/Cyclone.o
PORT_OBJECTS := $(patsubst src/%.c,build/%.o,$(wildcard src/*.c)) build/start.o build/boot-mark.o
MARKS := assets/boot-mark.rle565 assets/menu-mark.rle565

.PHONY: all deps check emulate sd clean
all: build/brain.zImage
deps:
	sh tools/fetch-core.sh "$(PICO)"

build/core/%.o: $(PICO)/%.c Makefile src/core_trim.h
	@mkdir -p $(@D)
	$(ARM) $(CORE_CFLAGS) -c $< -o $@

build/core/pico/draw.o: CORE_CFLAGS += -D_ASM_DRAW_C

build/core/pico/%.c: $(PICO)/pico/%.c patches/pico-only-%.patch
	@mkdir -p $(@D)
	tr -d '\r' < $< > $@
	patch --no-backup-if-mismatch --fuzz=0 $@ $(word 2,$^)

build/core/pico/pico.o build/core/pico/memory.o build/core/pico/videoport.o build/core/pico/draw.o: build/core/pico/%.o: build/core/pico/%.c Makefile src/core_trim.h
	$(ARM) $(CORE_CFLAGS) -iquote $(PICO)/pico -c $< -o $@

build/core/pico/pico.o: build/core/pico/pico_cmn.c

build/core/pico/pico/pico.c: $(PICO)/pico/pico/pico.c patches/pico-adpcm-line.patch
	@mkdir -p $(@D)
	tr -d '\r' < $< > $@
	patch --no-backup-if-mismatch --fuzz=0 $@ $(word 2,$^)

build/core/pico/pico/xpcm.c: $(PICO)/pico/pico/xpcm.c patches/pico-adpcm-rate.patch
	@mkdir -p $(@D)
	tr -d '\r' < $< > $@
	patch --no-backup-if-mismatch --fuzz=0 $@ $(word 2,$^)

build/core/pico/pico/pico.o build/core/pico/pico/xpcm.o: build/core/pico/pico/%.o: build/core/pico/pico/%.c Makefile src/core_trim.h
	$(ARM) $(CORE_CFLAGS) -iquote $(PICO)/pico/pico -c $< -o $@

build/core/pico_int_offs.h: tools/render-offsets.c Makefile
	@mkdir -p $(@D)
	$(ARM) $(CORE_CFLAGS) -S $< -o $@.s -MF build/core/render-offsets.d -MT $@
	sed -n 's/^[[:space:]]*\(#define OFS_.*\)/\1/p' $@.s > $@

build/core/pico/draw_arm.S: $(PICO)/pico/draw_arm.S patches/draw-arm-alignment.patch patches/draw-solid-span.patch patches/draw-tile-scroll.patch
	@mkdir -p $(@D)
	tr -d '\r' < $< > $@
	patch --no-backup-if-mismatch --fuzz=0 $@ patches/draw-arm-alignment.patch
	patch --no-backup-if-mismatch --fuzz=0 $@ patches/draw-solid-span.patch
	patch --no-backup-if-mismatch --fuzz=0 $@ patches/draw-tile-scroll.patch

build/core/pico/sound/sn76496.c: $(PICO)/pico/sound/sn76496.c patches/psg-muted-span.patch
	@mkdir -p $(@D)
	tr -d '\r' < $< > $@
	patch --no-backup-if-mismatch --fuzz=0 $@ patches/psg-muted-span.patch

build/core/pico/sound/sn76496.o: build/core/pico/sound/sn76496.c Makefile src/core_trim.h
	$(ARM) $(CORE_CFLAGS) -iquote $(PICO)/pico/sound -c $< -o $@

build/core/pico/draw_arm.o: build/core/pico/draw_arm.S build/core/pico_int_offs.h
	$(ARM) $(ARCH) -Ibuild/core -c $< -o $@

build/core/pico/%_arm.o: $(PICO)/pico/%_arm.S build/core/pico_int_offs.h
	@mkdir -p $(@D)
	$(ARM) $(ARCH) -Ibuild/core -c $< -o $@

build/core/%.o: $(PICO)/%.s
	@mkdir -p $(@D)
	$(ARM) $(ARCH) -c $< -o $@

build/core/Cyclone.o: $(PICO)/cpu/cyclone/Cyclone.s
	@mkdir -p $(@D)
	$(ARM) $(ARCH) -c $< -o $@

$(PICO)/cpu/cyclone/Cyclone.s: $(wildcard $(PICO)/cpu/cyclone/*.cpp $(PICO)/cpu/cyclone/*.h) $(PICO)/cpu/cyclone_config_armv4.h
	$(MAKE) -C $(PICO)/cpu/cyclone CONFIG_FILE=../cyclone_config_armv4.h HAVE_ARMv4_ARM9=1 HAVE_ARMv5=1 HAVE_ARMv6=0 HAVE_ARMv6T2=0

build/%.o: src/%.c Makefile
	@mkdir -p $(@D)
	$(ARM) $(CFLAGS_ARM) $(CORE_FLAGS) $(INCLUDES) $(WARNING) -MMD -MP -c $< -o $@

build/start.o: src/start.S
	@mkdir -p $(@D)
	$(ARM) $(ARCH) -c $< -o $@

build/boot-mark.o: src/boot-mark.S $(MARKS)
	@mkdir -p $(@D)
	$(ARM) $(ARCH) -c $< -o $@

build/brain.elf: $(PORT_OBJECTS) $(CORE_OBJECTS) src/link.ld
	$(ARM) $(ARCH) -nostdlib -T src/link.ld -Wl,--gc-sections,-Map,build/brain.map -o $@ \
	  $(PORT_OBJECTS) $(CORE_OBJECTS) $(if $(NEWLIB_LIB),-L $(NEWLIB_LIB)) -Wl,--start-group -lm -lc -lgcc -lnosys -Wl,--end-group
	$(CROSS_COMPILE)size $@

build/brain.zImage: build/brain.elf
	$(CROSS_COMPILE)objcopy -O binary $< $@

sd: build/brain.zImage build/PICO-SRC.ZIP
	python3 tools/card.py "$(BRAIN_BOOT)" build/Picobrain-SD.img build/Picobrain-update.zip

build/PICO-SRC.ZIP: Makefile README.md LICENSE NOTICE uEnv.txt $(wildcard .github/ISSUE_TEMPLATE/*.md assets/* docs/* licenses/*.txt patches/* src/* tools/*.* tests/*.* demos/*.txt demos/*.md demos/tools/*.c demos/pico-*/Makefile demos/pico-*/README.md demos/pico-*/src/* demos/pico-*/tools/*.py demos/pico-*/assets/*)
build/PICO-SRC.ZIP: demos/dist/Pico\ Spectrum.BIN demos/dist/Pico\ Spectrum.PBK demos/dist/Pico\ Signal\ Relay.BIN demos/dist/Pico\ Signal\ Relay.PBK
	@mkdir -p $(@D)
	python3 tools/source.py "$(PICO)" $@

build/DEMO.BIN: tools/demo.py tools/pack.py
	@mkdir -p $(@D)
	python3 tools/demo.py $@

check: build/test
	build/test
	python3 tests/pack.py

build/psg-reference.o: $(PICO)/pico/sound/sn76496.c
	@mkdir -p $(@D)
	$(CC) -O2 -Dsn76496_regs=reference_regs -DSN76496_init=reference_init \
	  -DSN76496Write=reference_write -DSN76496Update=reference_update \
	  -DSN76496Config=reference_config -DSN76496_set_clockrate=reference_set_clockrate -c $< -o $@

build/psg-test: tests/psg.c build/core/pico/sound/sn76496.c build/psg-reference.o
	$(CC) -O2 -I$(PICO)/pico/sound $^ -o $@

emulate: build/brain.zImage build/DEMO.BIN build/psg-test
	build/psg-test
	python3 tests/arm.py "$(CROSS_COMPILE)nm" $(if $(EMULATE_BOOT),"$(EMULATE_BOOT)")
	python3 tests/menu_arm.py "$(CROSS_COMPILE)nm" $(if $(EMULATE_BOOT),"$(EMULATE_BOOT)")
	python3 tests/uvc_arm.py "$(CROSS_COMPILE)nm"

build/test: src/story.c src/view.c src/boot-mark.S tests/story.c src/story.h src/view.h src/bootstrap.h $(MARKS)
	@mkdir -p $(@D)
	$(CC) -std=c11 -O2 $(WARNING) -Isrc src/story.c src/view.c src/boot-mark.S tests/story.c -o $@

clean:
	rm -rf build

-include $(PORT_OBJECTS:.o=.d) $(CORE_OBJECTS:.o=.d) build/core/render-offsets.d

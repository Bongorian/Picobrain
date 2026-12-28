# Set GDK to a built SGDK checkout and specify PREFIX for its 68000 tools.
PREFIX ?= m68k-elf-
WAV ?= assets/score.wav
PICO_CORE ?= ../../.deps/picodrive
export GDK PREFIX

empty :=
space := $(empty) $(empty)

.PHONY: all
all: out/audio_data.h
	$(MAKE) -f "$(GDK)/makefile.gen" GDK="$(GDK)" PREFIX="$(PREFIX)"

out/audio_data.h: $(subst $(space),\$(space),$(WAV)) tools/encode_audio.py $(PICO_CORE)/pico/pico/xpcm.c
	mkdir -p out
	python3 tools/encode_audio.py "$(WAV)" "$(PICO_CORE)/pico/pico/xpcm.c" "$@"

#pragma once
#include "story.h"

#define MMIO(address) (*(volatile uint32_t *)(uintptr_t)(address))
#define SET(address) MMIO((address) + 4)
#define CLEAR(address) MMIO((address) + 8)
#define DMA_BUFFER __attribute__((section(".dma"), aligned(64)))

enum {
    PINCTRL = 0x80018000, LCDIF = 0x80030000, LRADC = 0x80050000,
    CLOCKS = 0x80040000, MICROSECONDS = 0x8001c0c0,
};
#define PIN_MUX(bank) (PINCTRL + 0x100 + 16 * (bank))
#define GPIO_OUT(bank) (PINCTRL + 0x700 + 16 * (bank))
#define GPIO_IN(bank) (PINCTRL + 0x900 + 16 * (bank))
#define GPIO_OE(bank) (PINCTRL + 0xb00 + 16 * (bank))

static inline uint32_t now_us(void)
{
    return MMIO(MICROSECONDS);
}

static inline void publish_dma(void)
{
    __asm__ volatile("mcr p15, 0, %0, c7, c10, 4" :: "r"(0) : "memory");
}

void wait_us(unsigned duration);
bool wait_clear(uint32_t address, uint32_t mask, unsigned timeout);
bool model_is_sh5(const void *data, size_t available);
void ram_cache_enable(void);
bool lcd_init(void);
bool lcd_ready(void);
bool lcd_stalled(void);
extern uint16_t lcd_pixels[];
bool lcd_present(const uint16_t *framebuffer, struct Rect region);
bool lcd_present_packed(const uint16_t *pixels, struct Rect region);
void keys_init(void);
KeyMask keys_read(void);
struct Touch touch_read(uint32_t now);
bool audio_start(enum AudioRoute route, unsigned level);
void audio_set_level(unsigned level);
const char *audio_test(enum AudioRoute route, unsigned level);
bool audio_active(void);
bool audio_can_frame(void);
void audio_stop(void);
void audio_service(void);

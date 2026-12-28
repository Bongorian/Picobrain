#include "board.h"
#include "sd.h"

/* The SH5 boot SD uses SSP1. The loader has selected the card in four-bit
   mode and left keyboard column 5 (SD power) configured as a low output. */
enum {
    SSP = 0x80012000, SD_RUN = 1u << 29, SD_CARD = 1u << 29,
    SD_READ = 1u << 25, SD_DATA = 1u << 24, SD_FOUR = 1u << 22,
    SD_WAIT_IRQ = 1u << 21, SD_RESPONSE = 1u << 17, SD_ENABLE = 1u << 16,
    SD_BUSY = 13, SD_FIFO_FULL = 1u << 8, SD_FIFO_EMPTY = 1u << 5,
    SD_ERRORS = 0x1f210, SD_POWER = 1u << 21,
};

static bool available(void)
{
    const unsigned mode = MMIO(SSP + 0x80) & 0x7ff;
    return (MMIO(PIN_MUX(5)) & (3u << 10)) == (3u << 10) &&
           (MMIO(GPIO_OE(2)) & SD_POWER) &&
           !((MMIO(GPIO_OUT(2)) | MMIO(GPIO_IN(2))) & SD_POWER) &&
           (MMIO(SSP) & 0xe0c00000u) == SD_FOUR &&
           (mode == 0x273 || mode == 0x2f3) &&
           (MMIO(SSP + 0x100) & (SD_CARD | SD_BUSY)) == SD_CARD;
}

static bool transfer(uint32_t lba, Sector *read, const Sector *write)
{
    if (!available()) return false;
    MMIO(SSP + 0x70) = 0xffff4000u;
    MMIO(SSP + 0x80) = 0x273;  /* SD/MMC, eight-bit words, polled FIFO. */
    if ((MMIO(SSP + 0x80) & 0x27ff) != 0x273) return false;
    MMIO(SSP + 0x10) = read ? 17 : 24;
    MMIO(SSP + 0x20) = lba;
    MMIO(SSP + 0x30) = sizeof(Sector);
    MMIO(SSP + 0x40) = 9;
    MMIO(SSP) = SD_RUN | SD_DATA | SD_FOUR | SD_WAIT_IRQ | SD_RESPONSE |
                SD_ENABLE | (read ? SD_READ : 0);
    uint32_t start = now_us();
    for (unsigned word = 0;;) {
        unsigned status = MMIO(SSP + 0x100);
        if ((status & SD_ERRORS) || now_us()-start > 750000) return false;
        if (word == sizeof(Sector)/sizeof(uint32_t)) {
            if (!(status & SD_BUSY) && !(MMIO(SSP) & SD_RUN)) break;
        } else if (read && !(status & SD_FIFO_EMPTY)) {
            read->words[word++] = MMIO(SSP + 0x90);
        } else if (write && !(status & SD_FIFO_FULL)) {
            MMIO(SSP + 0x90) = write->words[word++];
        }
    }
    uint32_t r1 = MMIO(SSP + 0xa0);
    return !(r1 & 0xfff9e008u) && (r1 & 0x1e00) == 0x800;
}

bool sd_read(uint32_t lba, Sector *sector) { return transfer(lba, sector, NULL); }
bool sd_write(uint32_t lba, const Sector *sector) { return transfer(lba, NULL, sector); }

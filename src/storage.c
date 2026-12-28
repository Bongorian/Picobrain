#include "storage.h"
#include "sd.h"
#include <string.h>

enum { SAVE_SECTORS = 2048, BANK_SECTORS = 1 + STATE_LIMIT/512 };
enum { JOURNAL_MAGIC = 0x31534250, SPARSE_MAGIC = 0x32534250, CARD_ID = 0x5049434f };
enum { MAP_WORDS = (STATE_LIMIT/512 + 31)/32 };
_Static_assert(5 + STATE_SLOTS*2*BANK_SECTORS <= SAVE_SECTORS, "save partition overflow");

static struct {
    uint32_t root, fat, fat_size, data, clusters, per_cluster, journal;
} fs;
static Sector sector, fat_sector;
static uint32_t cached_fat;
static unsigned rom_buffer;

static uint32_t u16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static uint32_t u32(const uint8_t *p) { return u16(p) | u16(p+2) << 16; }

uint32_t data_crc(const void *data, size_t size)
{
    const uint8_t *p = data;
    static const uint32_t table[] = {
        0x00000000u,0x1db71064u,0x3b6e20c8u,0x26d930acu,
        0x76dc4190u,0x6b6b51f4u,0x4db26158u,0x5005713cu,
        0xedb88320u,0xf00f9344u,0xd6d6a3e8u,0xcb61b38cu,
        0x9b64c2b0u,0x86d3d2d4u,0xa00ae278u,0xbdbdf21cu
    };
    uint32_t crc = ~0u;
    while (size--) {
        crc ^= *p++;
        crc = (crc >> 4) ^ table[crc & 15];
        crc = (crc >> 4) ^ table[crc & 15];
    }
    return ~crc;
}

static bool valid_cluster(uint32_t cluster)
{
    return cluster >= 2 && cluster - 2 < fs.clusters;
}

bool storage_mount(void)
{
    memset(&fs, 0, sizeof fs);
    cached_fat = 0;
    if (!sd_read(0, &sector) || u16(sector.bytes+510) != 0xaa55) return false;
    const uint8_t *mbr = sector.bytes;
    if (mbr[450] != 0x0b && mbr[450] != 0x0c) return false;
    uint32_t first = u32(mbr+454), length = u32(mbr+458);
    uint32_t journal = u32(mbr+470);
    bool journal_candidate = u32(mbr+440) == CARD_ID && mbr[466] == 0xda &&
        u32(mbr+474) == SAVE_SECTORS && journal <= UINT32_MAX - SAVE_SECTORS &&
        !u32(mbr+490) && !u32(mbr+506);
    if (!first || !length || first > UINT32_MAX-length ||
        !sd_read(first, &sector)) return false;
    const uint8_t *bpb = sector.bytes;
    uint32_t total = u32(bpb+32), reserved = u16(bpb+14);
    uint32_t fats = bpb[16], fat_size = u32(bpb+36), cluster_size = bpb[13];
    uint32_t flags = u16(bpb+40), active = flags & 0x80 ? flags & 15 : 0;
    if (u16(bpb+510) != 0xaa55 || u16(bpb+11) != 512 || u16(bpb+17) ||
        u16(bpb+22) || !cluster_size || cluster_size > 128 ||
        (cluster_size & (cluster_size-1)) || total > length || !reserved ||
        total <= reserved || !fats || fats > 2 || active >= fats ||
        !fat_size || fat_size >= (total-reserved)/fats) return false;
    fs.root = u32(bpb+44);
    fs.fat = first + reserved + active*fat_size;
    fs.fat_size = fat_size;
    uint32_t overhead = reserved + fats*fat_size;
    fs.data = first + overhead;
    fs.per_cluster = cluster_size;
    fs.clusters = (total-overhead)/cluster_size;
    if (fs.clusters > 0x0fffffee || (fs.clusters+1)/128 >= fat_size ||
        !valid_cluster(fs.root)) {
        fs.root = 0;
        return false;
    }
    if (journal_candidate && journal >= first+length && sd_read(journal, &sector) &&
        !memcmp(sector.bytes, "PBSTORE1", 8))
        fs.journal = journal;
    return true;
}

static uint32_t read_next(uint32_t cluster)
{
    const uint32_t offset = cluster/128;
    if (!valid_cluster(cluster) || offset >= fs.fat_size) return 0;
    const uint32_t lba = fs.fat + offset;
    if (lba != cached_fat) {
        cached_fat = 0;
        if (!sd_read(lba, &fat_sector)) return 0;
        cached_fat = lba;
    }
    return fat_sector.words[cluster % 128] & 0x0fffffff;
}

static uint32_t cluster_lba(uint32_t cluster)
{
    return fs.data + (cluster-2)*fs.per_cluster;
}

static uint32_t entry_cluster(const uint8_t *entry)
{
    return ((u16(entry+20) << 16) | u16(entry+26)) & 0x0fffffff;
}

static bool directory(uint32_t cluster, struct Library *list, uint32_t *roms,
                      struct RomEntry *demo)
{
    for (unsigned visited = 0; visited < 64 && valid_cluster(cluster); ++visited) {
        for (unsigned i = 0; i < fs.per_cluster; ++i) {
            if (!sd_read(cluster_lba(cluster)+i, &sector)) return false;
            for (unsigned off = 0; off < 512; off += 32) {
                const uint8_t *e = sector.bytes + off;
                if (!e[0]) return true;
                if (e[0] == 0xe5 || e[0] == '.' || (e[11] & 0x0e)) continue;
                if (demo && !(e[11] & 0x10) && !memcmp(e, "DEMO    BIN", 11)) {
                    demo->cluster = entry_cluster(e);
                    demo->size = u32(e+28);
                    return valid_cluster(demo->cluster);
                }
                if (!list) {
                    if (roms && (e[11] & 0x10) && !memcmp(e, "ROMS       ", 11)) {
                        *roms = entry_cluster(e);
                        return valid_cluster(*roms);
                    }
                    continue;
                }
                if (e[11] & 0x10) continue;
                if (memcmp(e+8, "BIN", 3) && memcmp(e+8, "PCO", 3)) continue;
                uint32_t size = u32(e+28), start = entry_cluster(e);
                if (size < 512 || size > STORY_LIMIT || !valid_cluster(start)) continue;
                if (list->count == ROM_COUNT) {
                    list->more = true;
                    return true;
                }
                struct RomEntry *entry = &list->roms[list->count++];
                unsigned n = 0;
                while (n < 8 && e[n] != ' ') {
                    char c = e[n];
                    entry->name[n++] = c >= 32 && c <= 126 ? c : '?';
                }
                entry->name[n++] = '.';
                memcpy(entry->name+n, e+8, 3);
                entry->name[n+3] = 0;
                entry->cluster = start;
                entry->size = size;
            }
        }
        cluster = read_next(cluster);
        if (cluster >= 0x0ffffff8) return true;
    }
    return false;
}

bool storage_library(struct Library *list)
{
    list->count = 0;
    list->more = false;
    uint32_t roms = 0;
    return fs.root && directory(fs.root, NULL, &roms, NULL) &&
           (!roms || directory(roms, list, NULL, NULL));
}

bool storage_rom(const struct RomEntry *entry, struct Story *story)
{
    uint8_t *const buffer = (uint8_t *)(uintptr_t)(0x44000000u + rom_buffer*0x800000u);
    uint32_t cluster = entry->cluster, left = entry->size;
    uint8_t *out = buffer;
    if (!left || left > STORY_LIMIT) return false;
    while (left && valid_cluster(cluster)) {
        for (unsigned i = 0; left && i < fs.per_cluster; ++i) {
            if (!sd_read(cluster_lba(cluster)+i, &sector)) return false;
            unsigned bytes = left < 512 ? left : 512;
            memcpy(out, sector.bytes, bytes);
            out += bytes;
            left -= bytes;
        }
        cluster = read_next(cluster);
    }
    if (left || cluster < 0x0ffffff8) return false;

    struct Story candidate;
    if (!memcmp(buffer, "PCO1", 4)) {
        if (!story_open(&candidate, buffer, entry->size)) return false;
    } else {
        candidate = (struct Story){.rom = buffer, .rom_size = entry->size,
                                   .right = 4095, .top = 4095};
    }
    *story = candidate;
    return true;
}

bool storage_demo(struct Story *story)
{
    struct RomEntry demo = {0};
    return fs.root && directory(fs.root, NULL, NULL, &demo) &&
           demo.size && storage_rom(&demo, story);
}

void storage_keep_rom(void)
{
    rom_buffer ^= 1;
}

struct Record {
    uint32_t magic, generation, rom_crc, rom_size, size, payload_crc, header_crc;
    uint32_t zero_map[MAP_WORDS], map_crc;
};

bool storage_ready(void) { return fs.journal != 0; }

static uint32_t bank_lba(unsigned slot, unsigned bank)
{
    if (!slot) return fs.journal + 1 + 2*bank;
    return fs.journal + 5 + ((slot-1)*2+bank)*BANK_SECTORS;
}

/* Settings and states both use two banks. LBA 0 is the format marker. */
enum RecordStatus { RECORD_IO_ERROR, RECORD_EMPTY, RECORD_VALID };

static enum RecordStatus record_read(unsigned slot, unsigned bank, struct Record *r)
{
    *r = (struct Record){0};
    if (!sd_read(bank_lba(slot, bank), &sector)) return RECORD_IO_ERROR;
    memcpy(r, sector.bytes, sizeof *r);
    if (!r->size || r->size > (slot ? STATE_LIMIT : 512) ||
        r->header_crc != data_crc(r, offsetof(struct Record, header_crc)))
        return RECORD_EMPTY;
    if (r->magic == JOURNAL_MAGIC ||
        (slot && r->magic == SPARSE_MAGIC &&
         r->map_crc == data_crc(r->zero_map, sizeof r->zero_map)))
        return RECORD_VALID;
    return RECORD_EMPTY;
}

static bool record_payload(unsigned slot, unsigned bank, const struct Record *r,
                           void *data)
{
    uint32_t lba = bank_lba(slot, bank) + 1;
    uint8_t *out = data;
    for (unsigned left = r->size, block = 0; left; ++block) {
        unsigned bytes = left < 512 ? left : 512;
        if (r->magic == SPARSE_MAGIC && (r->zero_map[block/32] & (1u << (block%32)))) {
            memset(out, 0, bytes);
        } else {
            if (!sd_read(lba+block, &sector)) return false;
            memcpy(out, sector.bytes, bytes);
        }
        out += bytes;
        left -= bytes;
    }
    return data_crc(data, r->size) == r->payload_crc;
}

static bool newer(uint32_t a, uint32_t b)
{
    return (int32_t)(a-b) > 0;
}

bool storage_load(unsigned slot, uint32_t rom_crc, uint32_t rom_size,
                  void *data, unsigned size)
{
    if (!fs.journal || slot > STATE_SLOTS) return false;
    struct Record r[2];
    bool valid[2];
    for (unsigned i = 0; i < 2; ++i)
        valid[i] = record_read(slot, i, &r[i]) == RECORD_VALID && r[i].rom_crc == rom_crc &&
                   r[i].rom_size == rom_size && r[i].size == size;
    unsigned bank = valid[1] && (!valid[0] || newer(r[1].generation, r[0].generation));
    if (valid[bank] && record_payload(slot, bank, &r[bank], data)) return true;
    bank ^= 1;
    return valid[bank] && record_payload(slot, bank, &r[bank], data);
}

bool storage_save(unsigned slot, uint32_t rom_crc, uint32_t rom_size,
                  const void *data, unsigned size)
{
    if (!fs.journal || slot > STATE_SLOTS || !size ||
        size > (slot ? STATE_LIMIT : 512)) return false;
    struct Record r[2];
    enum RecordStatus a = record_read(slot, 0, &r[0]);
    enum RecordStatus b = record_read(slot, 1, &r[1]);
    if (a == RECORD_IO_ERROR || b == RECORD_IO_ERROR) return false;
    bool first = a == RECORD_VALID, second = b == RECORD_VALID;
    unsigned latest = second && (!first || newer(r[1].generation, r[0].generation));
    unsigned bank = first || second ? latest ^ 1 : 0;
    uint32_t lba = bank_lba(slot, bank);
    struct Record header = {
        .magic = JOURNAL_MAGIC,
        .generation = first || second ? r[latest].generation+1 : 1,
        .rom_crc = rom_crc, .rom_size = rom_size, .size = size
    };
    static const uint8_t zero[512];
    const uint8_t *in = data;
    for (unsigned left = size, block = 0; left; ++block) {
        unsigned bytes = left < 512 ? left : 512;
        if (slot && !memcmp(in, zero, bytes)) {
            header.magic = SPARSE_MAGIC;
            header.zero_map[block/32] |= 1u << (block%32);
        } else {
            if (bytes < 512) memset(sector.bytes+bytes, 0, 512-bytes);
            memcpy(sector.bytes, in, bytes);
            if (!sd_write(lba+1+block, &sector)) return false;
        }
        in += bytes;
        left -= bytes;
    }
    header.payload_crc = data_crc(data, size);
    if (header.magic == SPARSE_MAGIC)
        header.map_crc = data_crc(header.zero_map, sizeof header.zero_map);
    header.header_crc = data_crc(&header, offsetof(struct Record, header_crc));
    memset(&sector, 0, sizeof sector);
    memcpy(sector.bytes, &header, sizeof header);
    return sd_write(lba, &sector);
}

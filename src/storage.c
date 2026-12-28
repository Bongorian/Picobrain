#include "storage.h"
#include "sd.h"
#include <string.h>

enum { SAVE_SECTORS = 2048, BANK_SECTORS = 1 + STATE_LIMIT/512 };
enum { JOURNAL_MAGIC = 0x31534250, SPARSE_MAGIC = 0x32534250, CARD_ID = 0x5049434f };
enum { MAP_WORDS = (STATE_LIMIT/512 + 31)/32 };
enum { THUMB_MAGIC = 0x314d4854, THUMB_BYTES = 2*THUMB_W*THUMB_H,
       THUMB_BASE = 5 + STATE_SLOTS*2*BANK_SECTORS, THUMB_SECTORS = (THUMB_BYTES+511)/512 };
_Static_assert(THUMB_BASE + STATE_SLOTS*2*THUMB_SECTORS <= SAVE_SECTORS, "save partition overflow");

static struct {
    uint32_t root, fat, fat_size, data, clusters, per_cluster, journal, rom_dir;
    uint32_t info[2];
    unsigned fat_copies;
    bool info_invalidated, capture_failed;
} fs;
static Sector sector, fat_sector;
static uint32_t cached_fat;
static unsigned rom_buffer;

static uint32_t u16(const uint8_t *p) { return p[0] | (unsigned)p[1] << 8; }
static uint32_t u32(const uint8_t *p) { return u16(p) | u16(p+2) << 16; }

static void put16(uint8_t *p, uint32_t value)
{
    p[0] = value;
    p[1] = value >> 8;
}

static void put32(uint8_t *p, uint32_t value)
{
    put16(p, value);
    put16(p+2, value >> 16);
}

uint32_t data_crc(const void *data, size_t size)
{
    const uint8_t *p = data;
    /* Reflected CRC-32 (polynomial 0xedb88320), as used by existing saves. */
    static const uint32_t table[256] = {
        0x00000000u, 0x77073096u, 0xee0e612cu, 0x990951bau, 0x076dc419u, 0x706af48fu, 0xe963a535u, 0x9e6495a3u,
        0x0edb8832u, 0x79dcb8a4u, 0xe0d5e91eu, 0x97d2d988u, 0x09b64c2bu, 0x7eb17cbdu, 0xe7b82d07u, 0x90bf1d91u,
        0x1db71064u, 0x6ab020f2u, 0xf3b97148u, 0x84be41deu, 0x1adad47du, 0x6ddde4ebu, 0xf4d4b551u, 0x83d385c7u,
        0x136c9856u, 0x646ba8c0u, 0xfd62f97au, 0x8a65c9ecu, 0x14015c4fu, 0x63066cd9u, 0xfa0f3d63u, 0x8d080df5u,
        0x3b6e20c8u, 0x4c69105eu, 0xd56041e4u, 0xa2677172u, 0x3c03e4d1u, 0x4b04d447u, 0xd20d85fdu, 0xa50ab56bu,
        0x35b5a8fau, 0x42b2986cu, 0xdbbbc9d6u, 0xacbcf940u, 0x32d86ce3u, 0x45df5c75u, 0xdcd60dcfu, 0xabd13d59u,
        0x26d930acu, 0x51de003au, 0xc8d75180u, 0xbfd06116u, 0x21b4f4b5u, 0x56b3c423u, 0xcfba9599u, 0xb8bda50fu,
        0x2802b89eu, 0x5f058808u, 0xc60cd9b2u, 0xb10be924u, 0x2f6f7c87u, 0x58684c11u, 0xc1611dabu, 0xb6662d3du,
        0x76dc4190u, 0x01db7106u, 0x98d220bcu, 0xefd5102au, 0x71b18589u, 0x06b6b51fu, 0x9fbfe4a5u, 0xe8b8d433u,
        0x7807c9a2u, 0x0f00f934u, 0x9609a88eu, 0xe10e9818u, 0x7f6a0dbbu, 0x086d3d2du, 0x91646c97u, 0xe6635c01u,
        0x6b6b51f4u, 0x1c6c6162u, 0x856530d8u, 0xf262004eu, 0x6c0695edu, 0x1b01a57bu, 0x8208f4c1u, 0xf50fc457u,
        0x65b0d9c6u, 0x12b7e950u, 0x8bbeb8eau, 0xfcb9887cu, 0x62dd1ddfu, 0x15da2d49u, 0x8cd37cf3u, 0xfbd44c65u,
        0x4db26158u, 0x3ab551ceu, 0xa3bc0074u, 0xd4bb30e2u, 0x4adfa541u, 0x3dd895d7u, 0xa4d1c46du, 0xd3d6f4fbu,
        0x4369e96au, 0x346ed9fcu, 0xad678846u, 0xda60b8d0u, 0x44042d73u, 0x33031de5u, 0xaa0a4c5fu, 0xdd0d7cc9u,
        0x5005713cu, 0x270241aau, 0xbe0b1010u, 0xc90c2086u, 0x5768b525u, 0x206f85b3u, 0xb966d409u, 0xce61e49fu,
        0x5edef90eu, 0x29d9c998u, 0xb0d09822u, 0xc7d7a8b4u, 0x59b33d17u, 0x2eb40d81u, 0xb7bd5c3bu, 0xc0ba6cadu,
        0xedb88320u, 0x9abfb3b6u, 0x03b6e20cu, 0x74b1d29au, 0xead54739u, 0x9dd277afu, 0x04db2615u, 0x73dc1683u,
        0xe3630b12u, 0x94643b84u, 0x0d6d6a3eu, 0x7a6a5aa8u, 0xe40ecf0bu, 0x9309ff9du, 0x0a00ae27u, 0x7d079eb1u,
        0xf00f9344u, 0x8708a3d2u, 0x1e01f268u, 0x6906c2feu, 0xf762575du, 0x806567cbu, 0x196c3671u, 0x6e6b06e7u,
        0xfed41b76u, 0x89d32be0u, 0x10da7a5au, 0x67dd4accu, 0xf9b9df6fu, 0x8ebeeff9u, 0x17b7be43u, 0x60b08ed5u,
        0xd6d6a3e8u, 0xa1d1937eu, 0x38d8c2c4u, 0x4fdff252u, 0xd1bb67f1u, 0xa6bc5767u, 0x3fb506ddu, 0x48b2364bu,
        0xd80d2bdau, 0xaf0a1b4cu, 0x36034af6u, 0x41047a60u, 0xdf60efc3u, 0xa867df55u, 0x316e8eefu, 0x4669be79u,
        0xcb61b38cu, 0xbc66831au, 0x256fd2a0u, 0x5268e236u, 0xcc0c7795u, 0xbb0b4703u, 0x220216b9u, 0x5505262fu,
        0xc5ba3bbeu, 0xb2bd0b28u, 0x2bb45a92u, 0x5cb36a04u, 0xc2d7ffa7u, 0xb5d0cf31u, 0x2cd99e8bu, 0x5bdeae1du,
        0x9b64c2b0u, 0xec63f226u, 0x756aa39cu, 0x026d930au, 0x9c0906a9u, 0xeb0e363fu, 0x72076785u, 0x05005713u,
        0x95bf4a82u, 0xe2b87a14u, 0x7bb12baeu, 0x0cb61b38u, 0x92d28e9bu, 0xe5d5be0du, 0x7cdcefb7u, 0x0bdbdf21u,
        0x86d3d2d4u, 0xf1d4e242u, 0x68ddb3f8u, 0x1fda836eu, 0x81be16cdu, 0xf6b9265bu, 0x6fb077e1u, 0x18b74777u,
        0x88085ae6u, 0xff0f6a70u, 0x66063bcau, 0x11010b5cu, 0x8f659effu, 0xf862ae69u, 0x616bffd3u, 0x166ccf45u,
        0xa00ae278u, 0xd70dd2eeu, 0x4e048354u, 0x3903b3c2u, 0xa7672661u, 0xd06016f7u, 0x4969474du, 0x3e6e77dbu,
        0xaed16a4au, 0xd9d65adcu, 0x40df0b66u, 0x37d83bf0u, 0xa9bcae53u, 0xdebb9ec5u, 0x47b2cf7fu, 0x30b5ffe9u,
        0xbdbdf21cu, 0xcabac28au, 0x53b39330u, 0x24b4a3a6u, 0xbad03605u, 0xcdd70693u, 0x54de5729u, 0x23d967bfu,
        0xb3667a2eu, 0xc4614ab8u, 0x5d681b02u, 0x2a6f2b94u, 0xb40bbe37u, 0xc30c8ea1u, 0x5a05df1bu, 0x2d02ef8du
    };
    uint32_t crc = ~0u;
    while (size--)
        crc = (crc >> 8) ^ table[(crc ^ *p++) & 255];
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
    fs.fat_copies = flags & 0x80 ? 1 : fats;
    const uint32_t info = u16(bpb+48), backup = u16(bpb+50);
    if (info && info < reserved && info != backup) {
        fs.info[0] = first+info;
        if (backup && backup+info < reserved) fs.info[1] = first+backup+info;
    }
    uint32_t overhead = reserved + fats*fat_size;
    fs.data = first + overhead;
    fs.per_cluster = cluster_size;
    fs.clusters = (total-overhead)/cluster_size;
    if (fs.clusters > 0x0fffffee || (fs.clusters+1)/128 >= fat_size ||
        !valid_cluster(fs.root)) {
        fs.root = 0;
        return false;
    }
    const bool journal_outside = journal >= first+length ||
        (journal && journal < first && SAVE_SECTORS <= first-journal);
    if (journal_candidate && journal_outside && sd_read(journal, &sector) &&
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

struct LongName {
    uint16_t text[260];
    uint8_t next, checksum;
    bool valid;
};

static uint8_t short_name_checksum(const uint8_t *entry)
{
    uint8_t checksum = 0;
    for (unsigned i = 0; i < 11; ++i)
        checksum = ((checksum >> 1) | (checksum << 7)) + entry[i];
    return checksum;
}

static void long_name_part(struct LongName *name, const uint8_t *entry)
{
    static const uint8_t offsets[] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
    unsigned sequence = entry[0] & 31;
    if (entry[0] & 0x40)
        *name = (struct LongName){.next = sequence, .checksum = entry[13], .valid = true};
    if (!name->valid || !sequence || sequence > 20 || sequence != name->next ||
        (entry[0] & 0xa0) || entry[12] || u16(entry+26) || entry[13] != name->checksum) {
        name->valid = false;
        return;
    }
    unsigned start = (sequence-1) * sizeof offsets;
    for (unsigned i = 0; i < sizeof offsets; ++i) {
        unsigned c = u16(entry+offsets[i]);
        if (!c || c == 0xffff) break;
        if (start+i >= FAT_NAME_SIZE-1 || c < 32) {
            name->valid = false;
            return;
        }
        name->text[start+i] = c;
    }
    --name->next;
}

static unsigned short_filename(uint16_t *name, const uint8_t *entry)
{
    unsigned n = 0;
    while (n < 8 && entry[n] != ' ') {
        name[n] = entry[n];
        ++n;
    }
    name[n++] = '.';
    for (unsigned i = 0; i < 3 && entry[8+i] != ' '; ++i)
        name[n++] = entry[8+i];
    name[n] = 0;
    return n;
}

static uint16_t upper_ascii(uint16_t c)
{
    return c >= 'a' && c <= 'z' ? c - ('a'-'A') : c;
}

static bool extension(const uint16_t *ext, const char *expected)
{
    return upper_ascii(ext[0]) == expected[0] && upper_ascii(ext[1]) == expected[1] &&
           upper_ascii(ext[2]) == expected[2];
}

struct DirectoryQuery {
    const char *short_key;
    bool subdirectory, found, strict_type;
    struct CardFile file;
    struct Library *list;
    const struct RomEntry *pair;
};

static bool directory(uint32_t cluster, struct DirectoryQuery *query)
{
    struct LongName name = {0};
    for (unsigned visited = 0; visited < 64 && valid_cluster(cluster); ++visited) {
        for (unsigned i = 0; i < fs.per_cluster; ++i) {
            if (!sd_read(cluster_lba(cluster)+i, &sector)) return false;
            for (unsigned off = 0; off < 512; off += 32) {
                const uint8_t *e = sector.bytes + off;
                if (!e[0]) return true;
                if (e[0] != 0xe5 && e[11] == 0x0f) {
                    if (!query->short_key) long_name_part(&name, e);
                    continue;
                }
                bool use_long = name.valid && !name.next && name.text[0] &&
                                name.checksum == short_name_checksum(e);
                name.valid = false;
                if (e[0] == 0xe5 || e[0] == '.') continue;
                const bool folder = (e[11] & 0x10) != 0;
                if (query->strict_type && !memcmp(e, query->short_key, 11) &&
                    (folder != query->subdirectory || (e[11] & 0x0e))) return false;
                if (e[11] & 0x0e) continue;
                struct CardFile file = {entry_cluster(e), u32(e+28)};
                if (query->short_key) {
                    if (folder == query->subdirectory && !memcmp(e, query->short_key, 11)) {
                        query->file = file;
                        query->found = true;
                        return valid_cluster(file.cluster);
                    }
                    continue;
                }
                if (folder) continue;
                unsigned length = 0;
                if (use_long) {
                    while (name.text[length]) ++length;
                } else {
                    length = short_filename(name.text, e);
                }
                if (length < 5 || name.text[length-4] != '.') continue;
                const unsigned stem_size = length - 4;
                const uint16_t *ext = name.text + stem_size + 1;
                if (query->pair) {
                    if (!extension(ext, "PBK") || query->pair->stem[stem_size]) continue;
                    unsigned n = 0;
                    while (n < stem_size && upper_ascii(name.text[n]) == query->pair->stem[n])
                        ++n;
                    if (n == stem_size) {
                        query->file = file;
                        query->found = true;
                        return true;
                    }
                    continue;
                }
                if (!extension(ext, "BIN") && !extension(ext, "PCO")) continue;
                if (file.size < 512 || file.size > STORY_LIMIT || !valid_cluster(file.cluster)) continue;
                if (query->list->count == ROM_COUNT) {
                    query->list->more = true;
                    return true;
                }
                struct RomEntry *entry = &query->list->roms[query->list->count++];
                memset(entry->stem, 0, sizeof entry->stem);
                bool ascii = true;
                for (unsigned n = 0; n < stem_size; ++n) {
                    entry->stem[n] = upper_ascii(name.text[n]);
                    if (name.text[n] < 32 || name.text[n] > 126) ascii = false;
                }
                if (!ascii) length = short_filename(name.text, e);
                unsigned n = 0;
                for (; n < length && n < sizeof entry->name-1; ++n)
                    entry->name[n] = name.text[n] >= 32 && name.text[n] <= 126 ? name.text[n] : '?';
                entry->name[n] = 0;
                entry->file = file;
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
    list->more = list->legacy = false;
    fs.rom_dir = 0;
    struct DirectoryQuery roms = {.short_key = "ROMS       ", .subdirectory = true};
    if (!fs.root || !directory(fs.root, &roms)) return false;
    if (!roms.found) return true;
    struct DirectoryQuery pico = {.short_key = "PICO       ", .subdirectory = true};
    if (!directory(roms.file.cluster, &pico)) return false;
    list->legacy = !pico.found;
    fs.rom_dir = pico.found ? pico.file.cluster : roms.file.cluster;
    struct DirectoryQuery files = {.list = list};
    return directory(fs.rom_dir, &files);
}

enum { SLOT_SIZE = 0x800000 };
_Static_assert(STORY_LIMIT + BOOK_LIMIT <= SLOT_SIZE, "ROM slot overflow");

static uint8_t *rom_slot(void)
{
    return (uint8_t *)(uintptr_t)(0x44000000u + rom_buffer*SLOT_SIZE);
}

static bool read_file(struct CardFile file, uint8_t *out)
{
    uint32_t cluster = file.cluster, left = file.size;
    if (!left) return false;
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
    return !left && cluster >= 0x0ffffff8;
}

static bool read_rom(struct CardFile file, struct Story *story)
{
    uint8_t *buffer = rom_slot();
    if (file.size < 512 || file.size > STORY_LIMIT || !read_file(file, buffer)) return false;
    if (!memcmp(buffer, "PCO1", 4)) return story_open(story, buffer, file.size);
    if (file.size > ROM_LIMIT) return false;
    *story = (struct Story){.rom = buffer, .rom_size = file.size, .right = 4095, .top = 4095};
    return true;
}

enum RomLoad storage_rom(const struct RomEntry *entry, struct Story *story)
{
    struct Story candidate;
    if (!read_rom(entry->file, &candidate)) return ROM_INVALID;
    struct DirectoryQuery book = {.pair = entry};
    uint8_t *pages = rom_slot() + STORY_LIMIT;
    if (!directory(fs.rom_dir, &book) ||
        (book.found && (book.file.size <= BOOK_HEADER_SIZE || book.file.size > BOOK_LIMIT ||
                       !read_file(book.file, pages) || !story_book(&candidate, pages, book.file.size))))
        return ROM_BOOK_INVALID;
    *story = candidate;
    return ROM_OK;
}

bool storage_demo(struct Story *story)
{
    struct DirectoryQuery demo = {.short_key = "DEMO    BIN"};
    return fs.root && directory(fs.root, &demo) && demo.found && read_rom(demo.file, story);
}

enum { FAT_MASK = 0x0fffffff, FAT_EOC = 0x0ffffff8,
       BMP_HEADER_SIZE = 66, BMP_SIZE = BMP_HEADER_SIZE + 2*LCD_W*LCD_H,
       BMP_SECTORS = (BMP_SIZE+511)/512, CAPTURE_LIMIT = 9999,
       CAPTURE_DIR_LIMIT = 1024 };
static uint32_t shot_clusters[BMP_SECTORS];

static bool capture_fat_page(unsigned page, Sector *out)
{
    if (!sd_read(fs.fat+page, out)) return false;
    if (fs.fat_copies == 1) return true;
    Sector mirror;
    return sd_read(fs.fat+fs.fat_size+page, &mirror) && !memcmp(out, &mirror, sizeof mirror);
}

static uint32_t capture_next(uint32_t cluster)
{
    Sector fat;
    if (!valid_cluster(cluster) || !capture_fat_page(cluster/128, &fat)) return 0;
    return fat.words[cluster%128] & FAT_MASK;
}

static bool capture_free_clusters(uint32_t *out, unsigned count)
{
    Sector fat;
    unsigned page = UINT32_MAX;
    for (uint32_t cluster = 2; valid_cluster(cluster); ++cluster) {
        if (cluster/128 != page) {
            page = cluster/128;
            if (!capture_fat_page(page, &fat)) return false;
        }
        if (!(fat.words[cluster%128] & FAT_MASK)) {
            *out++ = cluster;
            if (!--count) return true;
        }
    }
    return false;
}

static bool capture_invalidate_fsinfo(void)
{
    if (fs.info_invalidated) return true;
    for (unsigned i = 0; i < 2 && fs.info[i]; ++i) {
        if (!sd_read(fs.info[i], &sector)) return false;
        if (u32(sector.bytes) != 0x41615252 || u32(sector.bytes+484) != 0x61417272 ||
            u32(sector.bytes+508) != 0xaa550000) continue;
        if (sector.words[488/4] == UINT32_MAX && sector.words[492/4] == UINT32_MAX) continue;
        /* The host can recalculate both hints after a new allocation. */
        sector.words[488/4] = sector.words[492/4] = UINT32_MAX;
        if (!sd_write(fs.info[i], &sector)) return false;
    }
    fs.info_invalidated = true;
    return true;
}

static bool capture_write_fat(unsigned page, const Sector *before, const Sector *after)
{
    cached_fat = 0;
    for (unsigned copy = 0; copy < fs.fat_copies; ++copy) {
        if (sd_write(fs.fat+page+copy*fs.fat_size, after)) continue;
        /* Include the failing copy, as its write may have reached the card. */
        for (unsigned restore = 0; restore <= copy; ++restore)
            if (!sd_write(fs.fat+page+restore*fs.fat_size, before)) fs.capture_failed = true;
        return false;
    }
    return true;
}

static unsigned capture_write_chain(const uint32_t *clusters, unsigned count, bool clear)
{
    unsigned done = 0;
    while (done < count) {
        const unsigned page = clusters[done]/128;
        Sector before;
        if (!capture_fat_page(page, &before)) break;
        Sector after = before;
        unsigned end = done;
        do {
            uint32_t *entry = &after.words[clusters[end]%128];
            if (!clear && (*entry & FAT_MASK)) return done;
            uint32_t next = end+1 < count ? clusters[end+1] : FAT_MASK;
            *entry = (*entry & ~FAT_MASK) | (clear ? 0 : next);
            ++end;
        } while (end < count && clusters[end]/128 == page);
        if (!capture_write_fat(page, &before, &after)) break;
        done = end;
    }
    return done;
}

static bool capture_link_directory(uint32_t tail, uint32_t next)
{
    Sector before;
    const unsigned page = tail/128;
    if (!capture_fat_page(page, &before) || (before.words[tail%128] & FAT_MASK) < FAT_EOC)
        return false;
    Sector after = before;
    after.words[tail%128] = (after.words[tail%128] & ~FAT_MASK) | next;
    return capture_write_fat(page, &before, &after);
}

struct CaptureSlot {
    uint32_t lba, following;
    unsigned offset;
    uint8_t marker;
};

static unsigned capture_number(const uint8_t *entry)
{
    if (memcmp(entry, "SHOT", 4) || memcmp(entry+8, "BMP", 3)) return 0;
    unsigned number = 0;
    for (unsigned i = 4; i < 8; ++i) {
        if (entry[i] < '0' || entry[i] > '9') return 0;
        number = 10*number + entry[i]-'0';
    }
    return number;
}

static bool capture_slot(uint32_t cluster, struct CaptureSlot *slot, unsigned *latest)
{
    bool long_name = false;
    uint32_t tail = 0;
    for (unsigned visited = 0; valid_cluster(cluster) && visited < CAPTURE_DIR_LIMIT; ++visited) {
        for (unsigned block = 0; block < fs.per_cluster; ++block) {
            const uint32_t lba = cluster_lba(cluster)+block;
            if (!sd_read(lba, &sector)) return false;
            for (unsigned off = 0; off < 512; off += 32) {
                const uint8_t *entry = sector.bytes+off;
                const uint8_t marker = entry[0];
                if (!slot->lba && !long_name && (!marker || marker == 0xe5)) {
                    *slot = (struct CaptureSlot){.lba = lba, .offset = off, .marker = marker};
                    if (!marker && off == 480) {
                        if (block+1 < fs.per_cluster) slot->following = lba+1;
                        else {
                            uint32_t next = capture_next(cluster);
                            if (valid_cluster(next)) slot->following = cluster_lba(next);
                            else if (next < FAT_EOC) return false;
                        }
                    }
                }
                if (!marker) return slot->lba != 0;
                long_name = marker != 0xe5 && entry[11] == 0x0f;
                if (latest && !long_name) {
                    const unsigned number = capture_number(entry);
                    if (number > *latest) *latest = number;
                }
            }
        }
        uint32_t next = capture_next(cluster);
        if (next >= FAT_EOC) {
            tail = cluster;
            break;
        }
        cluster = next;
    }
    if (!tail || (latest && *latest >= CAPTURE_LIMIT)) return false;
    if (slot->lba) return true;

    uint32_t extension;
    if (!capture_free_clusters(&extension, 1) || !capture_invalidate_fsinfo()) return false;
    const uint32_t lba = cluster_lba(extension);
    sector = (Sector){0};
    for (unsigned block = 0; block < fs.per_cluster; ++block)
        if (!sd_write(lba+block, &sector)) return false;
    if (capture_write_chain(&extension, 1, false) != 1) return false;
    if (!capture_link_directory(tail, extension)) {
        if (!fs.capture_failed) capture_write_chain(&extension, 1, true);
        return false;
    }
    *slot = (struct CaptureSlot){.lba = lba};
    return true;
}

static void capture_entry(uint8_t *entry, const char *name, uint8_t attribute,
                          uint32_t start, uint32_t size)
{
    memset(entry, 0, 32);
    memcpy(entry, name, 11);
    entry[11] = attribute;
    put16(entry+16, 33);
    put16(entry+18, 33);
    put16(entry+24, 33);
    put16(entry+20, start >> 16);
    put16(entry+26, start);
    put32(entry+28, size);
}

enum CaptureCommit { CAPTURE_ABORTED, CAPTURE_COMMITTED, CAPTURE_UNCERTAIN };

static enum CaptureCommit capture_publish(const struct CaptureSlot *slot, const char *name,
                                          uint8_t attribute, uint32_t first, uint32_t size)
{
    if (slot->following) {
        if (!sd_read(slot->following, &sector)) return CAPTURE_ABORTED;
        if (sector.bytes[0]) {
            sector.bytes[0] = 0;
            if (!sd_write(slot->following, &sector)) return CAPTURE_ABORTED;
        }
    }
    if (!sd_read(slot->lba, &sector) || sector.bytes[slot->offset] != slot->marker)
        return CAPTURE_ABORTED;
    uint8_t *entry = sector.bytes+slot->offset;
    uint8_t before[32], expected[32];
    memcpy(before, entry, sizeof before);
    capture_entry(expected, name, attribute, first, size);
    if (!slot->marker && slot->offset < 480) entry[32] = 0;
    memcpy(entry, expected, sizeof expected);
    if (sd_write(slot->lba, &sector)) return CAPTURE_COMMITTED;
    if (sd_read(slot->lba, &sector)) {
        if (!memcmp(entry, expected, sizeof expected)) return CAPTURE_COMMITTED;
        if (!memcmp(entry, before, sizeof before)) return CAPTURE_ABORTED;
    }
    /* A timed-out write may have published the entry. Keep any referenced clusters. */
    fs.capture_failed = true;
    return CAPTURE_UNCERTAIN;
}

static uint32_t capture_directory(void)
{
    struct DirectoryQuery app = {.short_key = "PICO5X     ", .subdirectory = true};
    struct DirectoryQuery shots = {.short_key = "SHOTS      ", .subdirectory = true, .strict_type = true};
    if (!directory(fs.root, &app) || !app.found || !directory(app.file.cluster, &shots))
        return 0;
    if (shots.found) return shots.file.cluster;

    struct CaptureSlot slot = {0};
    uint32_t cluster;
    if (!capture_slot(app.file.cluster, &slot, NULL) ||
        !capture_free_clusters(&cluster, 1) || !capture_invalidate_fsinfo())
        return 0;
    const uint32_t lba = cluster_lba(cluster);
    sector = (Sector){0};
    capture_entry(sector.bytes, ".          ", 0x10, cluster, 0);
    capture_entry(sector.bytes+32, "..         ", 0x10, app.file.cluster, 0);
    if (!sd_write(lba, &sector)) return 0;
    sector = (Sector){0};
    for (unsigned i = 1; i < fs.per_cluster; ++i)
        if (!sd_write(lba+i, &sector)) return 0;
    if (capture_write_chain(&cluster, 1, false) != 1) return 0;
    const enum CaptureCommit result = capture_publish(&slot, shots.short_key, 0x10, cluster, 0);
    if (result == CAPTURE_ABORTED) capture_write_chain(&cluster, 1, true);
    return result == CAPTURE_COMMITTED ? cluster : 0;
}

static void capture_bmp_sector(Sector *out, const uint16_t *frame, bool landscape, unsigned offset)
{
    const unsigned width = landscape ? LCD_W : PORTRAIT_W;
    const unsigned height = landscape ? LCD_H : PORTRAIT_H;
    unsigned header = 0;
    if (!offset) {
        *out = (Sector){0};
        memcpy(out->bytes, "BM", 2);
        put32(out->bytes+2, BMP_SIZE);
        put32(out->bytes+10, BMP_HEADER_SIZE);
        put32(out->bytes+14, 40);
        put32(out->bytes+18, width);
        put32(out->bytes+22, -(uint32_t)height);
        put16(out->bytes+26, 1);
        put16(out->bytes+28, 16);
        put32(out->bytes+30, 3);
        put32(out->bytes+34, BMP_SIZE-BMP_HEADER_SIZE);
        put32(out->bytes+54, 0xf800);
        put32(out->bytes+58, 0x07e0);
        put32(out->bytes+62, 0x001f);
        header = BMP_HEADER_SIZE;
    }
    const unsigned bytes = BMP_SIZE-offset < 512 ? BMP_SIZE-offset : 512;
    if (bytes < 512) memset(out->bytes+bytes, 0, 512-bytes);
    unsigned pixel = (offset+header-BMP_HEADER_SIZE)/2;
    unsigned left = (bytes-header)/2;
    if (landscape) {
        memcpy(out->bytes+header, frame+pixel, 2*left);
        return;
    }
    uint8_t *dest = out->bytes+header;
    while (left) {
        const unsigned x = pixel%width, y = pixel/width;
        const unsigned count = left < width-x ? left : width-x;
        const uint16_t *row = frame+landscape_index(x, y);
        for (unsigned i = 0; i < count; ++i) put16(dest+2*i, row[-(int)(i*LCD_W)]);
        dest += 2*count;
        pixel += count;
        left -= count;
    }
}

bool storage_screenshot(const uint16_t *frame, bool landscape)
{
    if (!fs.root || fs.capture_failed) return false;
    const uint32_t dir = capture_directory();
    struct CaptureSlot slot = {0};
    unsigned latest = 0;
    if (!dir || !capture_slot(dir, &slot, &latest) || latest >= CAPTURE_LIMIT) return false;

    const unsigned count = (BMP_SECTORS+fs.per_cluster-1)/fs.per_cluster;
    if (!capture_free_clusters(shot_clusters, count) || !capture_invalidate_fsinfo()) return false;
    for (unsigned block = 0; block < BMP_SECTORS; ++block) {
        const uint32_t lba = cluster_lba(shot_clusters[block/fs.per_cluster]) + block%fs.per_cluster;
        capture_bmp_sector(&sector, frame, landscape, block*512);
        if (!sd_write(lba, &sector)) return false;
    }
    unsigned assigned = capture_write_chain(shot_clusters, count, false);
    if (assigned != count) {
        if (!fs.capture_failed && capture_write_chain(shot_clusters, assigned, true) != assigned)
            fs.capture_failed = true;
        return false;
    }
    char name[] = "SHOT0000BMP";
    for (unsigned digit = 8, n = latest+1; digit > 4; n /= 10) name[--digit] += n%10;
    /* Until the final directory write the incomplete capture is invisible. */
    const enum CaptureCommit result = capture_publish(&slot, name, 0x20, shot_clusters[0], BMP_SIZE);
    if (result == CAPTURE_ABORTED && capture_write_chain(shot_clusters, count, true) != count)
        fs.capture_failed = true;
    return result == CAPTURE_COMMITTED;
}

void storage_keep_rom(void)
{
    rom_buffer ^= 1;
}

struct Record {
    uint32_t magic, generation, rom_crc, rom_size, size, payload_crc, header_crc;
    uint32_t zero_map[MAP_WORDS], map_crc;
    uint32_t thumb_magic, thumb_crc, thumb_page, thumb_header_crc;
};
_Static_assert(sizeof(struct Record) <= sizeof(Sector), "state header exceeds one sector");

bool storage_ready(void) { return fs.journal != 0; }

static uint32_t bank_lba(unsigned slot, unsigned bank)
{
    if (!slot) return fs.journal + 1 + 2*bank;
    return fs.journal + 5 + ((slot-1)*2+bank)*BANK_SECTORS;
}

static uint32_t thumbnail_lba(unsigned slot, unsigned bank)
{
    return fs.journal + THUMB_BASE + ((slot-1)*2+bank)*THUMB_SECTORS;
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

static bool record_matches(const struct Record *r, uint32_t rom_crc, uint32_t rom_size,
                           unsigned size)
{
    return r->rom_crc == rom_crc && r->rom_size == rom_size && r->size == size;
}

void storage_preview(unsigned slot, uint32_t rom_crc, uint32_t rom_size, unsigned state_size,
                     struct StatePreview *preview)
{
    preview->kind = PREVIEW_UNAVAILABLE;
    if (!fs.journal || !slot || slot > STATE_SLOTS) return;
    struct Record records[2];
    bool matches[2];
    bool populated = false, io_error = false;
    for (unsigned i = 0; i < 2; ++i) {
        enum RecordStatus status = record_read(slot, i, &records[i]);
        populated |= status == RECORD_VALID;
        io_error |= status == RECORD_IO_ERROR;
        matches[i] = status == RECORD_VALID && record_matches(&records[i], rom_crc, rom_size,
                                                              state_size);
    }
    if (!matches[0] && !matches[1]) {
        if (!io_error) preview->kind = populated ? PREVIEW_OTHER_ROM : PREVIEW_EMPTY;
        return;
    }
    preview->kind = PREVIEW_SAVED;
    unsigned bank = matches[1] && (!matches[0] || newer(records[1].generation, records[0].generation));
    const struct Record *r = &records[bank];
    if (r->thumb_magic != THUMB_MAGIC || r->thumb_page >= STORY_PAGES ||
        r->thumb_header_crc != data_crc(r, offsetof(struct Record, thumb_header_crc)))
        return;
    uint32_t lba = thumbnail_lba(slot, bank);
    uint8_t *out = (uint8_t *)preview->pixels;
    for (unsigned left = THUMB_BYTES; left; ++lba) {
        unsigned bytes = left < 512 ? left : 512;
        if (!sd_read(lba, &sector)) return;
        memcpy(out, sector.bytes, bytes);
        out += bytes;
        left -= bytes;
    }
    if (data_crc(preview->pixels, THUMB_BYTES) != r->thumb_crc) return;
    preview->page = r->thumb_page;
    preview->kind = PREVIEW_IMAGE;
}

static bool write_thumbnail(unsigned slot, unsigned bank, const uint16_t *pixels)
{
    uint32_t lba = thumbnail_lba(slot, bank);
    const uint8_t *in = (const uint8_t *)pixels;
    for (unsigned left = THUMB_BYTES; left; ++lba) {
        unsigned bytes = left < 512 ? left : 512;
        if (bytes < 512) memset(sector.bytes+bytes, 0, 512-bytes);
        memcpy(sector.bytes, in, bytes);
        if (!sd_write(lba, &sector)) return false;
        in += bytes;
        left -= bytes;
    }
    return true;
}

bool storage_load(unsigned slot, uint32_t rom_crc, uint32_t rom_size,
                  void *data, unsigned size)
{
    if (!fs.journal || slot > STATE_SLOTS) return false;
    struct Record r[2];
    bool valid[2];
    for (unsigned i = 0; i < 2; ++i)
        valid[i] = record_read(slot, i, &r[i]) == RECORD_VALID &&
                   record_matches(&r[i], rom_crc, rom_size, size);
    unsigned bank = valid[1] && (!valid[0] || newer(r[1].generation, r[0].generation));
    if (valid[bank] && record_payload(slot, bank, &r[bank], data)) return true;
    bank ^= 1;
    return valid[bank] && record_payload(slot, bank, &r[bank], data);
}

bool storage_save(unsigned slot, uint32_t rom_crc, uint32_t rom_size,
                  const void *data, unsigned size, const uint16_t *thumbnail, unsigned page)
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
    /* Commit the image and state together using the existing bank header.
       Old records have no image, and image failure can still leave a usable state. */
    if (slot && thumbnail && page < STORY_PAGES && write_thumbnail(slot, bank, thumbnail)) {
        header.thumb_magic = THUMB_MAGIC;
        header.thumb_page = page;
        header.thumb_crc = data_crc(thumbnail, THUMB_BYTES);
        header.thumb_header_crc = data_crc(&header, offsetof(struct Record, thumb_header_crc));
    }
    memset(&sector, 0, sizeof sector);
    memcpy(sector.bytes, &header, sizeof header);
    return sd_write(lba, &sector);
}

#include <genesis.h>
#include "../out/audio_data.h"

enum { SCENES = 5, CHAPTER_SECONDS = MUSIC_SECONDS / SCENES, PARTICLES = 52 };
enum { SKY = TILE_USER_INDEX, GLOW = SKY + 16, METER = GLOW + 4, PROGRESS = METER + 8,
       DARK = PROGRESS + 3 };
enum { ADPCM_PLAY = 0x4080, ADPCM_RESET = 0x8000, PEN_DOWN = 0x80, RED_DOWN = 0x10 };

typedef struct { s16 x, y; } Point;

static u32 music_offset = sizeof soundtrack;
static volatile u16 video_tick;
static const char *const chapters[SCENES] = {
    "01  ACQUISITION", "02  ION HORIZON", "03  SIGNAL ARRAY", "04  ORBITAL CORE", "05  RETURN PATH",
};
static const u16 tones[SCENES][2][8] = {
    {{0x0200, 0x0420, 0x0640, 0x0862, 0x0a82, 0x0ca4, 0x0ec6, 0x0ee8},
     {0, 0x0860, 0x0e84, 0x0ec8, 0x0eee, 0x0068, 0x00ac, 0x08ee}},
    {{0x0002, 0x0204, 0x0226, 0x0248, 0x026a, 0x048c, 0x06ae, 0x08ce},
     {0, 0x0228, 0x004c, 0x00ae, 0x0aee, 0x0a04, 0x0e26, 0x0eae}},
    {{0x0200, 0x0202, 0x0242, 0x0464, 0x0686, 0x08a8, 0x0aca, 0x0cec},
     {0, 0x0440, 0x0882, 0x0ec4, 0x0eee, 0x0028, 0x004e, 0x04ae}},
    {{0x0202, 0x0404, 0x0606, 0x0828, 0x0a4a, 0x0c6c, 0x0e8e, 0x0eae},
     {0, 0x0806, 0x0c28, 0x0e6e, 0x0eee, 0x0660, 0x0ca4, 0x0eea}},
    {{0x0002, 0x0224, 0x0446, 0x0668, 0x088a, 0x0aac, 0x0cce, 0x0eee},
     {0, 0x0646, 0x0c86, 0x0eec, 0x0eee, 0x0066, 0x00aa, 0x02ee}},
};

static u8 pico_byte(unsigned address)
{
    return *(volatile const u8 *)(0x800000UL+address);
}

static u16 pen_coordinate(unsigned high)
{
    return ((u16)pico_byte(high) << 8) | pico_byte(high+2);
}

static void feed_music(void)
{
    volatile u16 *const fifo = (volatile u16 *)0x800010;
    u16 available = (*fifo & 63) >> 1;
    while (available-- && music_offset < sizeof soundtrack) {
        *fifo = ((u16)soundtrack[music_offset] << 8) | soundtrack[music_offset+1];
        music_offset += 2;
    }
}

static void restart_music(void)
{
    volatile u16 *const control = (volatile u16 *)0x800012;
    SYS_setInterruptMaskLevel(3);
    *control = ADPCM_RESET;
    music_offset = 0;
    feed_music();
    *control = ADPCM_PLAY;
    SYS_setInterruptMaskLevel(2);
}

static void on_vblank(void)
{
    ++video_tick;
}

static s16 wave(u16 phase, s16 amplitude)
{
    return ((s32)sinFix16(phase & 1023)*amplitude) >> FIX16_FRAC_BITS;
}

static void load_tiles(void)
{
    u32 tiles[32][8] = {{0}};
    for (u16 t = 0; t < 32; ++t) {
        for (u16 y = 0; y < 8; ++y) {
            u32 word = 0;
            for (u16 x = 0; x < 8; ++x) {
                u16 ink = 0;
                if (t < 16) {
                    u16 shade = t & 7;
                    if (t < 8)
                        ink = x == 0 || y == 0 ? shade+1 : shade/2;
                    else if ((x == (shade*3 & 7) && y == (shade*5 & 7)) ||
                             (shade > 4 && x == 6 && y == 1))
                        ink = shade+1;
                } else if (t < 20) {
                    const s16 dx = 2*x-7, dy = 2*y-7;
                    const u16 radius = dx*dx + dy*dy;
                    const u16 size = t-16;
                    if (radius < 10+size*12)
                        ink = radius < 8 ? 4 : radius < 19+size*4 ? 3 : 2;
                } else if (t < 28) {
                    if (y >= 8-(t-19)) ink = (x == 0 || x == 7) ? 5 : 7;
                } else if (t < 31 && (y == 3 || y == 4)) {
                    ink = t == 28 ? 1 : t == 29 ? 3 : 7;
                }
                word = (word << 4) | ink;
            }
            tiles[t][y] = word;
        }
    }
    VDP_loadTileData(&tiles[0][0], SKY, 32, CPU);
}

static void backdrop(u16 scene)
{
    static const u16 horizon[] = {14, 11, 16, 26, 13};
    u16 random = 8721;
    for (u16 y = 0; y < 32; ++y) {
        u16 row[64];
        for (u16 x = 0; x < 64; ++x) {
            random = ((random >> 1) ^ (-(random & 1u) & 0xb400));
            unsigned tile;
            if (y < 5 || y >= 25)
                tile = DARK;
            else if (scene == 2 && (y & 3) == 2)
                tile = SKY + ((x >> 2) & 7);
            else if (y < horizon[scene])
                tile = SKY + 8 + (random & (scene == 3 ? 3 : 7));
            else
                tile = SKY + (((x ^ (scene == 1 ? y << 1 : y)) + (y >> 1) + (random & 1)) & 7);
            row[x] = TILE_ATTR_FULL(PAL1, FALSE, FALSE, FALSE, tile);
        }
        VDP_setTileMapDataRect(BG_B, row, 0, y, 64, 1, 64, CPU);
    }
}

static void stage_palette(u16 scene)
{
    PAL_setColors(16, tones[scene][0], 8, CPU);
    PAL_setColor(24, tones[scene][0][7]);
    PAL_setColors(32, tones[scene][1], 8, CPU);
    VDP_drawTextBGFill(BG_A, chapters[scene], 2, 3, 26);
    backdrop(scene);
}

static void draw_hud(u16 frame, u16 frames_per_second, const u8 *levels, bool held)
{
    const u16 time = frame / frames_per_second;
    char clock[] = "00:00 / 00:40";
    clock[3] += time / 10;
    clock[4] += time % 10;
    VDP_drawTextBG(BG_A, clock, 24, 2);
    VDP_drawTextBG(BG_A, held ? "PAGE VIEW" : "AUTO SHOW", 24, 3);
    for (u16 band = 0; band < 4; ++band) {
        const u16 height = levels[band];
        for (u16 y = 0; y < 6; ++y) {
            const s16 level = height - y*8;
            u16 tile = level <= 0 ? 0 : METER + min(level-1, 7);
            VDP_setTileMapXY(BG_A, TILE_ATTR_FULL(PAL2, TRUE, FALSE, FALSE, tile),
                             34+band, 23-y);
        }
    }
    const u16 progress = (u32)frame*36 / (frames_per_second*MUSIC_SECONDS);
    for (u16 x = 0; x < 36; ++x) {
        const u16 tile = PROGRESS + (x < progress ? 1 : x == progress ? 2 : 0);
        VDP_setTileMapXY(BG_A, TILE_ATTR_FULL(PAL2, TRUE, FALSE, FALSE, tile), x+2, 25);
    }
}

static void raster(u16 scene, u16 tick, Point center, u16 energy)
{
    s16 shifts[192];
    for (u16 y = 0; y < 192; y += 4) {
        s16 shift;
        if (scene == 1 || scene == 4) {
            const s16 depth = y > 105 ? y-105 : 0;
            shift = wave(tick*4+y*12, 7 + (depth >> 2)) +
                (((center.x-153) * (s16)(depth+4)) >> 7);
        } else if (scene == 2) {
            shift = wave(tick*5+y*21, 19) + wave(y*7-tick*2, energy >> 1);
        } else {
            shift = wave(tick*3+y*6, 9 + (energy >> 2));
        }
        for (u16 i = 0; i < 4; ++i) shifts[y+i] = shift;
    }
    VDP_setHorizontalScrollLine(BG_B, 16, shifts, 192, CPU);
    VDP_setVerticalScroll(BG_B, wave(tick*2, 10));
}

static Point perspective(s16 x, s16 y, s16 z, u16 turn, Point center)
{
    s16 sx = wave(turn+256, x) - wave(turn, z);
    s16 sz = wave(turn, x) + wave(turn+256, z);
    s16 sy = wave(turn/2+256, y) - wave(turn/2, sz);
    s16 depth = 154 + wave(turn/2, y) + wave(turn/2+256, sz);
    return (Point){center.x + (s32)sx*110/depth, center.y + (s32)sy*110/depth};
}

static Point particle(u16 scene, u16 t, Point center, u16 band, u16 i)
{
    if (scene == 0) {
        u16 angle = 81*i+t*(3+(i & 3));
        s16 orbit = 24 + (i & 3)*22 + (band >> 2);
        return (Point){center.x+wave(angle, orbit), center.y+wave(angle+256+t, orbit/2)};
    }
    if (scene == 1) {
        u16 depth = (i*29+t*4) & 127;
        s16 lane = (s16)(i & 7)*23 - 80;
        return (Point){center.x+(lane*(s16)(depth+44) >> 7), center.y-32+(depth >> 1)};
    }
    if (scene == 2) {
        s16 x = (i >> 1)*8 - 100;
        s16 height = wave(t*7+i*17, 28+band/2) + wave(t*2+i*8, 14);
        return (Point){center.x+x, center.y+((i & 1) ? height : -height)};
    }
    u16 angle = (i & 7)*128+t*3;
    s16 radius = (s16)((i/8*23+t*2) & 127);
    return (Point){center.x+wave(angle, radius), center.y+wave(angle+256, radius*5/8)};
}

static void prepare_particles(u16 scene, u16 tick, Point center, const u8 *levels)
{
    Point cube[8];
    if (scene == 3)
        for (u16 v = 0; v < 8; ++v)
            cube[v] = perspective(v & 1 ? 43 : -43, v & 2 ? 43 : -43,
                                   v & 4 ? 43 : -43, tick*3, center);

    for (u16 i = 0; i < PARTICLES; ++i) {
        Point pos;
        if (scene == 3 && i < 48) {
            const u16 edge = i >> 2, axis = edge >> 2, ends = edge & 3;
            const u16 a = ((ends & 1) << ((axis+1)%3)) |
                          ((ends >> 1) << ((axis+2)%3));
            const u16 b = a | (1 << axis);
            const s16 step = i & 3;
            pos = (Point){cube[a].x + ((cube[b].x-cube[a].x)*step >> 2),
                          cube[a].y + ((cube[b].y-cube[a].y)*step >> 2)};
        } else {
            pos = particle(scene, tick, center, levels[i & 3], i);
        }
        if (pos.x < 8 || pos.x > 311 || pos.y < 42 || pos.y > 184)
            pos.y = -24;
        const u16 tile = GLOW + ((i + (levels[i & 3] >> 4)) & 3);
        VDP_setSpriteFull(i, pos.x-4, pos.y-4, SPRITE_SIZE(1, 1),
                         TILE_ATTR_FULL(PAL2, TRUE, FALSE, FALSE, tile),
                         i+1 < PARTICLES ? i+1 : 0);
    }
}

static u16 book_page(void)
{
    u8 bits = pico_byte(0x0d);
    u16 page = 0;
    while (bits & 1) {
        ++page;
        bits >>= 1;
    }
    return page;
}

int main(bool hard_reset)
{
    (void)hard_reset;
    VDP_setEnable(FALSE);
    VDP_setScreenWidth320();
    VDP_setScreenHeight224();
    VDP_setTextPalette(PAL0);
    PAL_setColor(15, 0x0eee);
    VDP_setBackgroundColor(16);
    VDP_setScrollingMode(HSCROLL_LINE, VSCROLL_PLANE);
    load_tiles();
    stage_palette(0);
    VDP_drawTextBG(BG_A, "PICOBRAIN / PICO SIGNAL RELAY", 2, 1);
    VDP_drawTextBG(BG_A, "PEN STEER   RED RESTART   PAGE VIEW", 2, 27);
    SYS_setVIntCallback(on_vblank);
    intCB = feed_music;  // The Pico's ADPCM FIFO calls the level 3 vector.
    VDP_setEnable(TRUE);

    const u16 fps = IS_PAL_SYSTEM ? 50 : 60;
    u16 frame = 0, used_tick = video_tick, previous_page = book_page(), shown = 0;
    u16 override = SCENES, previous_buttons = 0;
    Point center = {153, 111};
    restart_music();

    for (;;) {
        while (used_tick == video_tick)
            __asm__ volatile("stop #0x2200" ::: "memory");
        const u16 elapsed = video_tick - used_tick;
        used_tick += elapsed;
        VDP_updateSprites(PARTICLES, CPU);
        const u16 buttons = ~pico_byte(0x03) & 0xff;
        const u16 page = book_page();
        if (page != previous_page) override = page < SCENES ? page : SCENES;
        previous_page = page;
        frame += elapsed;
        if (frame >= fps*MUSIC_SECONDS || ((buttons & ~previous_buttons) & RED_DOWN)) {
            override = SCENES;
            frame = 0;
            restart_music();
        }
        previous_buttons = buttons;

        if (buttons & PEN_DOWN) {
            const s16 x = pen_coordinate(0x05);
            const s16 y = pen_coordinate(0x09);
            const s16 origin = y >= 0x2f8 ? 0x2f8 : 0x1fc;
            center.x = clamp(34 + (x-0x03c)*244/320, 34, 278);
            center.y = clamp(73 + (y-origin)*81/248, 73, 154);
        } else {
            center.x += (153-center.x)/8;
            center.y += (111-center.y)/8;
        }

        const u16 scene = override < SCENES ? override : frame / (fps*CHAPTER_SECONDS);
        const u16 time = (u32)frame*METER_HZ/fps;
        const u8 *levels = meters + time*4;
        if (scene != shown) {
            stage_palette(scene);
            shown = scene;
        }
        if (!(used_tick & 3)) draw_hud(frame, fps, levels, override < SCENES);
        raster(scene, used_tick, center, levels[0]);
        prepare_particles(scene, used_tick, center, levels);
    }
}

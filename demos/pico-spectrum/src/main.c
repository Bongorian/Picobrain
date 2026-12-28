#include <genesis.h>

enum { PANELS = 3, DOTS = 28, GRIDS = 8, GLOW = 4 };

typedef struct { s16 x, y; } Point;

static const char *const scene_titles[PANELS] = {
    "ORBIT GARDEN", "SIGNAL WAVES", "LANTERN TUNNEL"
};

static const u16 base_palette[16] = {
    0x0200, 0x0400, 0x0402, 0x0600, 0x0602, 0x0622, 0x0822, 0x0844,
    0x0820, 0x0424, 0x0644, 0x0864, 0x0842, 0x0624, 0x0a64, 0x0868
};

static const u16 scene_palette[PANELS][16] = {
    {0, 0x0a84, 0x0ea6, 0x0ec8, 0x0eee, 0x0048, 0x006a, 0x008c, 0x00ce},
    {0, 0x0822, 0x0c64, 0x0ea8, 0x0eee, 0x0228, 0x046a, 0x08ac, 0x0ace},
    {0, 0x0084, 0x00a8, 0x00ec, 0x0eee, 0x0824, 0x0a46, 0x0c68, 0x0eac},
};

enum { PICO_PEN_TOUCH = 0x80, PICO_RED_BUTTON = 0x10 };

static u8 pico_byte(unsigned address)
{
    return *(volatile const u8 *)(0x800000UL+address);
}

static u16 pico_pen(unsigned high)
{
    return ((u16)pico_byte(high) << 8) | pico_byte(high+2);
}

static u16 pico_page(void)
{
    u8 bits = pico_byte(0x0d);
    u16 page = 0;
    while (bits & 1) {
        ++page;
        bits >>= 1;
    }
    return page;
}

static s16 wave(u16 phase, s16 scale)
{
    return ((s32)sinFix16(phase & 1023)*scale) >> FIX16_FRAC_BITS;
}

static void load_tiles(void)
{
    u32 tile[GRIDS + GLOW][8];
    for (u16 t = 0; t < GRIDS + GLOW; ++t) {
        for (u16 y = 0; y < 8; ++y) {
            u32 row = 0;
            for (u16 x = 0; x < 8; ++x) {
                u16 ink;
                if (t < GRIDS) {
                    ink = ((x == 0 || y == 0) ? 3 + (t >> 1) :
                           (x == 4 && y == 4) ? t + 8 : 1 + (t >> 1));
                } else {
                    s16 dx = 2*x - 7, dy = 2*y - 7;
                    u16 d = dx*dx + dy*dy;
                    u16 rim = 18 + (t - GRIDS) * 11;
                    ink = d <= 4 ? 4 : d <= rim/2 ? 3 :
                          d <= rim ? 2 : d <= rim+15 ? 1 : 0;
                }
                row = (row << 4) | ink;
            }
            tile[t][y] = row;
        }
    }
    VDP_loadTileData(&tile[0][0], TILE_USER_INDEX, GRIDS + GLOW, CPU);
}

static bool dot_fits(Point p)
{
    return p.x >= 0 && p.x < 40 && p.y >= 5 && p.y <= 24;
}

static Point dot_position(u16 scene, u16 tick, Point center, u16 i)
{
    const u16 angle = i*366u + tick*3u;
    Point p;
    if (scene == 0) {
        const u16 ring = i % 3;
        p.x = center.x + wave(angle, 6 + 4*ring);
        p.y = center.y + wave(angle + 256 + tick, 3 + 2*ring);
    } else if (scene == 1) {
        p.x = i + 6;
        p.y = center.y + wave(i*41u + tick*7u, 4) + wave(i*69u - tick*3u, 2);
    } else {
        const u16 radius = (i + (tick >> 4)) % 14;
        p.x = center.x + wave(i*137u + tick, radius);
        p.y = center.y + wave(i*137u + tick + 256, (radius*5) >> 3);
    }
    return p;
}

int main(bool hard_reset)
{
    (void)hard_reset;
    VDP_setEnable(FALSE);
    VDP_setScreenWidth320();
    VDP_setScreenHeight224();
    VDP_setTextPalette(PAL0);
    PAL_setColor(15, 0x0eee);
    PAL_setColors(16, base_palette, 16, CPU);
    VDP_setBackgroundColor(16);
    load_tiles();

    for (u16 y = 0; y < 32; ++y)
        for (u16 x = 0; x < 64; ++x) {
            u16 tile = (x ^ ((3*y) + x/4)) & 7;
            VDP_setTileMapXY(BG_B, TILE_ATTR_FULL(PAL1, FALSE, FALSE, FALSE,
                                                TILE_USER_INDEX + tile), x, y);
        }

    VDP_drawTextBG(BG_A, "PICOBRAIN   PICO SPECTRUM", 3, 2);
    VDP_drawTextBG(BG_A, "PEN MOVE   RED / PAGE SCENE", 3, 26);
    Point dots[DOTS] = {{0,0}};
    Point center = {20,15};
    u16 tick = 0, scene = 0, shown = PANELS;
    u8 previous_page = 0xff;
    bool red_held = false;
    const u16 step = IS_PAL_SYSTEM ? 12 : 10;
    VDP_setEnable(TRUE);

    while (TRUE) {
        SYS_doVBlankProcess();
        const u8 buttons = pico_byte(0x03);
        const u16 page = pico_page();
        bool red = !(buttons & PICO_RED_BUTTON);
        if (page != previous_page) scene = page % PANELS;
        else if (red && !red_held) scene = (scene+1) % PANELS;
        previous_page = page;
        red_held = red;

        if (!(buttons & PICO_PEN_TOUCH)) {
            const s16 x = pico_pen(0x05), y = pico_pen(0x09);
            const s16 top = y >= 0x02f8 ? 0x02f8 : 0x01fc;
            center.x = clamp(3 + (s32)(x-0x003c)*34/320, 3, 36);
            center.y = clamp(6 + (s32)(y-top)*18/252, 6, 24);
        }
        if (scene != shown) {
            VDP_drawTextBGFill(BG_A, scene_titles[scene], 3, 3, 20);
            PAL_setColors(32, scene_palette[scene], 16, CPU);
            shown = scene;
        }
        VDP_setHorizontalScroll(BG_B, wave(tick*3u, 46));
        VDP_setVerticalScroll(BG_B, wave(tick*2u, 12));
        PAL_setColor(20, base_palette[4 + ((tick >> 6) & 3)]);

        for (u16 i = 0; i < DOTS; ++i)
            if (dot_fits(dots[i])) VDP_setTileMapXY(BG_A, 0, dots[i].x, dots[i].y);
        for (u16 i = 0; i < DOTS; ++i) {
            dots[i] = dot_position(scene, tick, center, i);
            if (dot_fits(dots[i]))
                VDP_setTileMapXY(BG_A, TILE_ATTR_FULL(PAL2, TRUE, FALSE, FALSE,
                               TILE_USER_INDEX + GRIDS + (i & 3)), dots[i].x, dots[i].y);
        }
        tick += step;
    }
    return 0;
}

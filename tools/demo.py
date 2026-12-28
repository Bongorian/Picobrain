"""Create an original 68000 hardware diagnostic and seven geometric spreads."""
from pathlib import Path
import struct
import sys
from pack import HEIGHT, WIDTH, pack, rgb565


class Cartridge:
    def __init__(self):
        self.data = bytearray(0x200)
        self.labels = {}
        self.branches = []

    def word(self, *words):
        self.data.extend(struct.pack(">" + "H" * len(words), *words))

    def write(self, value, address):
        self.word(0x33fc, value, address >> 16, address & 0xffff)  # MOVE.W #imm, address

    def psg(self, byte):
        self.word(0x13fc, byte, 0xc0, 0x0011)  # MOVE.B #imm, $c00011

    def mark(self, name):
        self.labels[name] = len(self.data)

    def branch(self, op, name):
        self.word(op)
        self.branches.append((len(self.data), name))
        self.word(0)

    def finish(self):
        for offset, target in self.branches:
            struct.pack_into(">h", self.data, offset, self.labels[target] - offset)
        rom = self.data
        rom.extend(bytes(0x4000 - len(rom)))
        for offset in range(0, 0x100, 4):
            struct.pack_into(">I", rom, offset, 0x200)
        struct.pack_into(">I", rom, 0, 0xffff00)
        rom[0x100:0x110] = b"SEGA PICO       "
        title = b"PW-SH5 INPUT DIAGNOSTIC".ljust(48)
        rom[0x120:0x150] = title
        rom[0x150:0x180] = title
        struct.pack_into(">II", rom, 0x1a0, 0, len(rom) - 1)
        rom[0x1f0:0x1f4] = b"J   "
        return rom


def diagnostic():
    cart = Cartridge()
    ctrl, data = 0xc00004, 0xc00000
    cart.word(0x46fc, 0x2700)  # MOVE #$2700, SR. Poll the Pico registers.
    for register in (0x8004, 0x8104, 0x8230, 0x8407, 0x8700, 0x8c81, 0x8f02, 0x9001):
        cart.write(register, ctrl)
    cart.write(0xc002, ctrl)  # CRAM color 1, used by the grid
    cart.write(0, ctrl)
    cart.write(0x0664, data)
    cart.write(0x4020, ctrl)  # VRAM tile 1 at $0020
    cart.write(0, ctrl)
    for row in range(8):
        cart.write(0x1111 if row == 0 else 0x1000, data)
        cart.write(0x1111 if row == 0 else 0, data)
    cart.write(0x4000, ctrl)  # VRAM plane A at $c000
    cart.write(3, ctrl)
    cart.word(0x303c, 2047)
    cart.mark("fill")
    cart.write(1, data)
    cart.branch(0x51c8, "fill")  # DBRA D0
    cart.write(0x8144, ctrl)
    cart.psg(0x8e)
    cart.psg(0x0f)
    cart.psg(0x9f)
    cart.write(0x8000, 0x800012)
    cart.write(0xbf3f, 0x800010)  # 64 ADPCM nibbles at 10 kHz
    for _ in range(16):
        cart.write(0x33bb, 0x800010)
    cart.write(0, 0x800010)

    cart.mark("poll")
    cart.word(0x3039, 0x80, 0x000c)  # MOVE.W page sensor, D0
    cart.word(0x0240, 0x000e, 0x0040, 0x0200)  # ANDI / ORI backdrop color
    cart.word(0x3239, 0x80, 0x0002)  # MOVE.W button register, D1
    cart.word(0x0801, 4)  # Test the active-low red button
    cart.branch(0x6600, "silent")
    cart.psg(0x96)
    cart.branch(0x6000, "pen")
    cart.mark("silent")
    cart.psg(0x9f)
    cart.mark("pen")
    cart.word(0x0801, 7)
    cart.branch(0x6600, "paint")
    cart.word(0x3239, 0x80, 0x0008, 0xe149, 0x8279, 0x80, 0x000a)
    cart.word(0x0c41, 0x02f8)  # Compare Y to the boundary between both pen surfaces
    cart.branch(0x6500, "tablet")
    cart.word(0x303c, 0x026e)
    cart.branch(0x6000, "paint")
    cart.mark("tablet")
    cart.word(0x303c, 0x0ac0)
    cart.mark("paint")
    cart.write(0xc000, ctrl)
    cart.write(0, ctrl)
    cart.word(0x33c0, 0xc0, 0)  # MOVE.W D0, $c00000
    cart.branch(0x6000, "poll")
    return cart.finish()


def spread(page):
    colors = (
        (213, 92, 61), (209, 119, 52), (176, 135, 45), (92, 140, 90),
        (53, 133, 139), (64, 105, 155), (122, 86, 144),
    )

    def scene():
        for y in range(HEIGHT):
            for x in range(WIDTH):
                dx = abs(x - WIDTH // 2)
                # Pale paper, spine shadow and a printed registration frame.
                if dx < 5:
                    yield (169 + dx * 14, 137 + dx * 15, 105 + dx * 15)
                elif x in (12, WIDTH - 13) or y in (12, HEIGHT - 13):
                    yield (194, 167, 123)
                else:
                    px = x % (WIDTH // 2)
                    u, v = px - 112, y - 125
                    if x < WIDTH // 2 and 38 * 38 < u*u + v*v < 66 * 66:
                        yield colors[page]
                    elif x >= WIDTH // 2 and abs(u) + abs(v) < 69:
                        yield colors[page] if (u + v + 190) % 24 < 17 else (246, 218, 161)
                    else:
                        yield (252, 238, 207)
    return rgb565(scene())


if __name__ == "__main__":
    Path(sys.argv[1]).write_bytes(pack(diagnostic(), {n: spread(n) for n in range(7)}))

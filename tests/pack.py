from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from demo import diagnostic
from pack import HEADER, HEIGHT, WIDTH, pack
from ce_icon import install_icon

rom = diagnostic()
page = bytes(2 * WIDTH * HEIGHT)
result = pack(rom, {2: page, 6: page})
magic, size, rom_size, *fields = HEADER.unpack_from(result)
assert (magic, size, rom_size) == (b"PCO1", len(result), len(rom))
start = HEADER.size + len(rom)
assert fields == [0, 0, start, 0, 0, 0, start+len(page), 0, 4095, 0, 4095]
for args in ((b"x", {}), (rom, {7: page}), (rom, {0: b"x"}), (rom, {}, (8, 2, 0, 4095))):
    try:
        pack(*args)
    except ValueError:
        pass
    else:
        raise AssertionError(f"Invalid asset bundle accepted: {len(args[0])} byte ROM")
print("Original diagnostic ROM and asset pack layout: OK")

exe = bytearray(1024)
exe[:2] = b"MZ"
pe = 128
opt = pe + 24
struct.pack_into("<I", exe, 0x3c, pe)
struct.pack_into("<4sHHIIIHH", exe, pe, b"PE\0\0", 0x1c0, 1, 0, 0, 0, 224, 0)
struct.pack_into("<H", exe, opt, 0x10b)
struct.pack_into("<II", exe, opt+32, 4096, 512)
struct.pack_into("<II", exe, opt+56, 8192, 512)
struct.pack_into("<H", exe, opt+68, 9)
exe[512:516] = b"CODE"
icon = (Path(__file__).resolve().parents[1] / "assets/Picobrain.ico").read_bytes()
patched = install_icon(exe, icon)
assert patched[512:1024] == exe[512:1024]
rva, size = struct.unpack_from("<II", patched, opt+112)
assert rva == 8192 and size > len(icon)
icon_type, group_type = struct.unpack_from("<I4xI", patched, 1024+16)
assert (icon_type, group_type) == (3, 14)
assert icon[22:] in patched[1024:]
struct.pack_into("<II", exe, opt+128, 1024, 64)
try:
    install_icon(exe, icon)
except ValueError:
    pass
else:
    raise AssertionError("A signed launcher must retain its original PE resources")
print("Windows CE PE32 icon resource and code section preservation: OK")

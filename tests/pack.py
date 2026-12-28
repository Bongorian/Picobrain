from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from demo import diagnostic
from pack import BOOK_HEADER, HEADER, HEIGHT, WIDTH, pack, pack_book

rom = diagnostic()
page = bytes(2 * WIDTH * HEIGHT)
result = pack(rom, {2: page, 6: page})
magic, size, rom_size, *fields = HEADER.unpack_from(result)
assert (magic, size, rom_size) == (b"PCO1", len(result), len(rom))
start = HEADER.size + len(rom)
assert fields == [0, 0, start, 0, 0, 0, start+len(page), 0, 4095, 0, 4095]
book = pack_book({1: page, 6: page})
assert BOOK_HEADER.unpack_from(book) == (b"PBK1", len(book), 0, BOOK_HEADER.size,
                                        0, 0, 0, 0, BOOK_HEADER.size + len(page))
for pages in ({}, {7: page}, {0: b"x"}):
    try:
        pack_book(pages)
    except ValueError:
        pass
    else:
        raise AssertionError("Invalid book accepted")
for args in ((b"x", {}), (rom, {7: page}), (rom, {0: b"x"}), (rom, {}, (8, 2, 0, 4095))):
    try:
        pack(*args)
    except ValueError:
        pass
    else:
        raise AssertionError(f"Invalid asset bundle accepted: {len(args[0])} byte ROM")
print("Original diagnostic ROM and asset pack layout: OK")

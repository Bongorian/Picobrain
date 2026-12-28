"""Pack a Sega Pico cartridge or companion book for PW-SH5."""
from array import array
from pathlib import Path
import argparse
import struct
import sys

WIDTH, HEIGHT = 452, 250
MAX_ROM = 0x400000
PAGES = 7
HEADER = struct.Struct("<4sII7I4H")
BOOK_HEADER = struct.Struct("<4sI7I")
DEFAULT_CALIBRATION = (0, 4095, 0, 4095)


def append_spreads(content, spreads):
    if any(not 0 <= n < PAGES for n in spreads):
        raise ValueError("Page numbers run from 0 to 6")
    offsets = [0] * PAGES
    for n, pixels in sorted(spreads.items()):
        if len(pixels) != WIDTH * HEIGHT * 2:
            raise ValueError(f"Page {n} has an invalid RGB565 length")
        offsets[n] = len(content)
        content += pixels
    return offsets


def pack_book(spreads):
    if not spreads:
        raise ValueError("A book needs at least one --page")
    content = bytearray(BOOK_HEADER.size)
    offsets = append_spreads(content, spreads)
    BOOK_HEADER.pack_into(content, 0, b"PBK1", len(content), *offsets)
    return bytes(content)


def pack(rom, spreads, calibration=DEFAULT_CALIBRATION):
    if not 0x200 <= len(rom) <= MAX_ROM:
        raise ValueError("Use a raw Pico ROM from 512 bytes to 4 MiB")
    pc = int.from_bytes(rom[4:8], "big")
    if pc < 8 or pc >= len(rom) or pc & 1:
        raise ValueError("Invalid reset vector. Use an uncompressed, big-endian .pco or .bin")
    left, right, bottom, top = calibration
    if not (0 <= left < right <= 4095 and 0 <= bottom < top <= 4095):
        raise ValueError("Touch calibration must be two increasing pairs in 0–4095")
    content = bytearray(HEADER.size)
    content += rom
    content += bytes(-len(content) % 4)
    offsets = append_spreads(content, spreads)
    content[:HEADER.size] = HEADER.pack(b"PCO1", len(content), len(rom), *offsets, *calibration)
    return bytes(content)


def rgb565(pixels):
    words = array("H", ((r >> 3) << 11 | (g >> 2) << 5 | b >> 3 for r, g, b in pixels))
    if sys.byteorder != "little":
        words.byteswap()
    return words.tobytes()


def image_to_spread(path):
    from PIL import Image, ImageOps

    with Image.open(path) as source:
        image = ImageOps.exif_transpose(source).convert("RGB")
        image = ImageOps.contain(image, (WIDTH, HEIGHT), Image.Resampling.LANCZOS)
    spread = Image.new("RGB", (WIDTH, HEIGHT), ("#f5e9c9"))
    spread.paste(image, ((WIDTH - image.width) // 2, (HEIGHT - image.height) // 2))
    return rgb565(spread.getdata())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom", type=Path, nargs="?")
    parser.add_argument("output", type=Path, nargs="?")
    parser.add_argument("--book", type=Path, metavar="NAME.PBK", help="output a separate book without a ROM")
    parser.add_argument("--page", action="append", default=[], metavar="N=IMAGE",
                        help="one complete two-page spread for page sensor position 0–6")
    parser.add_argument("--touch", type=int, nargs=4,
                        metavar=("X_MIN", "X_MAX", "Y_MIN", "Y_MAX"))
    args = parser.parse_args()
    if args.book and (args.rom or args.output or args.touch):
        parser.error("--book takes --page entries only")
    if args.book and args.book.suffix.lower() != ".pbk":
        parser.error("--book output must have a .pbk extension")
    if not args.book and not args.rom:
        parser.error("specify a ROM or --book")
    spreads = {}
    try:
        for entry in args.page:
            page, path = entry.split("=", 1)
            page = int(page)
            if page in spreads or not 0 <= page < PAGES:
                raise ValueError(f"Invalid or repeated page number {page}")
            spreads[page] = image_to_spread(path)
        if args.book:
            args.book.write_bytes(pack_book(spreads))
        else:
            output = pack(args.rom.read_bytes(), spreads, args.touch or DEFAULT_CALIBRATION)
            (args.output or Path("STORY.BIN")).write_bytes(output)
    except ModuleNotFoundError as error:
        if error.name != "PIL":
            raise
        parser.error("Install Python Pillow to attach images")
    except (OSError, ValueError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()

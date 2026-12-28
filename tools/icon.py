"""Generate the firmware logo and Windows CE icon from the Picobrain mark."""
from pathlib import Path
import struct
from itertools import groupby

from PIL import Image

ASSETS = Path(__file__).resolve().parents[1] / "assets"
YELLOW = (255, 207, 0)
NAVY = (32, 42, 120)
BOOT_SIZE = (448, 130)
MENU_SIZE = (224, 65)


def ce_icon(image):
    # Traditional ICO DIB data with a one-bit AND mask for Windows CE.
    size = 32
    icon = Image.new("RGBA", (size, size), NAVY + (255,))
    # Keep the ring and the small ピコ lettering legible on the launcher.
    emblem = image.crop((image.width*241//744, image.height*57//216,
                        image.width*339//744, image.height*155//216))
    icon.alpha_composite(emblem.resize(icon.size, Image.Resampling.LANCZOS))
    pixels = bytearray()
    mask = bytearray()
    for y in range(size-1, -1, -1):
        row_mask = 0
        for x in range(size):
            r, g, b, a = icon.getpixel((x, y))
            pixels += bytes((b, g, r, a))
            if a < 128:
                row_mask |= 1 << (size-1-x)
        mask += row_mask.to_bytes(4, "big")
    dib = struct.pack("<IiiHHIIIIII", 40, size, size*2, 1, 32, 0, len(pixels), 0, 0, 0, 0)
    dib += pixels + mask
    return struct.pack("<HHHBBBBHHII", 0, 1, 1, size, size, 0, 0, 1, 32, len(dib), 22) + dib


def mark_runs(image, size):
    """Encode RGB565 runs in LCD order, with every column independently bounded."""
    bg = Image.new("RGBA", size, YELLOW + (255,))
    bg.alpha_composite(image.resize(size, Image.Resampling.LANCZOS))
    pixels = bg.load()
    runs = bytearray()
    for x in range(size[0]-1, -1, -1):
        column = ((r>>3)<<11 | (g>>2)<<5 | b>>3
                  for r, g, b, _ in (pixels[x, y] for y in range(size[1])))
        for color, group in groupby(column):
            runs.extend(struct.pack("<HH", sum(1 for _ in group), color))
    return runs


if __name__ == "__main__":
    with Image.open(ASSETS / "logo.png") as source:
        icon = source.convert("RGBA")
    (ASSETS / "Picobrain.ico").write_bytes(ce_icon(icon))
    (ASSETS / "boot-mark.rle565").write_bytes(mark_runs(icon, BOOT_SIZE))
    (ASSETS / "menu-mark.rle565").write_bytes(mark_runs(icon, MENU_SIZE))

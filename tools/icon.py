"""Generate the firmware logo and Windows CE icon from the Picobrain mark."""
from pathlib import Path
import struct

from PIL import Image

from pack import rgb565

ASSETS = Path(__file__).resolve().parents[1] / "assets"
BG = (255, 201, 0)
BOOT_SIZE = (448, 130)


def ce_icon(image):
    # Traditional ICO DIB data with a one-bit AND mask for Windows CE.
    size = 32
    icon = Image.new("RGBA", (size, size), BG + (255,))
    image.thumbnail((size, size), Image.Resampling.LANCZOS)
    icon.alpha_composite(image, ((size-image.width)//2, (size-image.height)//2))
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


if __name__ == "__main__":
    with Image.open(ASSETS / "logo.png") as source:
        icon = source.convert("RGBA")
    (ASSETS / "Picobrain.ico").write_bytes(ce_icon(icon.copy()))
    bg = Image.new("RGBA", BOOT_SIZE, BG + (255,))
    bg.alpha_composite(icon.resize(bg.size, Image.Resampling.LANCZOS))
    (ASSETS / "boot-mark.rgb565").write_bytes(rgb565(bg.convert("RGB").getdata()))

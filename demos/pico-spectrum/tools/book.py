"""Build the paper control guide for the original Pico Spectrum cartridge."""
import argparse
from math import cos, pi, sin
from pathlib import Path
import sys

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
from pack import HEIGHT, WIDTH, pack_book, rgb565

fonts = Path("/usr/share/fonts/truetype/dejavu")
small = ImageFont.truetype(fonts / "DejaVuSans.ttf", 12)
label = ImageFont.truetype(fonts / "DejaVuSans-Bold.ttf", 13)
title = ImageFont.truetype(fonts / "DejaVuSans-Bold.ttf", 18)
nameplate = ImageFont.truetype(fonts / "DejaVuSans-Bold.ttf", 20)

ink, paper, navy = "#20256e", "#fff8e5", "#181e64"
lights = ["#ffcc02", "#0aa55a", "#f53516", "#f98b00"]
scenes = [
    ("ORBIT GARDEN", "Move the center", ["Touch the PAD or this", "spread to move the orbit.", "Drag across it to explore", "the changing pattern."]),
    ("SIGNAL WAVES", "Bend the waves", ["Draw a wide arc with", "the pen. The waves", "follow your movement."]),
    ("LANTERN TUNNEL", "Steer the tunnel", ["Move toward a corner.", "The rings follow the", "point you touch."]),
]


def spread(page):
    scene, instruction, lines = scenes[page % len(scenes)]
    image = Image.new("RGB", (WIDTH, HEIGHT), paper)
    draw = ImageDraw.Draw(image)
    draw.line((225, 8, 225, HEIGHT-10), fill="#e5a94d", width=2)
    draw.rounded_rectangle((12, 12, 213, 237), radius=14, fill=navy)
    draw.text((26, 36), "PICO SPECTRUM", font=nameplate, fill=lights[0])
    draw.text((26, 63), scene, font=label, fill=paper)
    draw.line((26, 91, 199, 91), fill="#777aa2")
    if page % 3 == 0:
        for orbit in (34, 46, 58):
            draw.ellipse((112-orbit, 164-orbit, 112+orbit, 164+orbit), outline="#575a93", width=2)
        for i in range(24):
            a = i*pi/12
            orbit = (34, 46, 58)[i % 3]
            x, y = 112+orbit*cos(a), 164+orbit*sin(a)
            draw.ellipse((x-3, y-3, x+3, y+3), fill=lights[i % 4])
    elif page % 3 == 1:
        for i, color in enumerate(lights):
            draw.line([(x, 146+i*12 + 18*sin(x*0.075+i*0.48)) for x in range(27, 195)],
                      fill=color, width=3)
    else:
        for i, radius in enumerate(range(11, 71, 11)):
            x, y = 103+i*2, 160-i
            draw.polygon([(x+radius*cos(a*pi/3), y+radius*0.81*sin(a*pi/3)) for a in range(6)],
                         outline=lights[i % 4], width=2)
    draw.text((244, 34), instruction, font=title, fill=ink)
    draw.multiline_text((244, 72), "\n".join(lines), font=small, fill=ink, spacing=6)
    draw.line((244, 168, 429, 168), fill="#e5a94d")
    draw.text((244, 180), "PAGE KEYS  Change spread", font=small, fill=ink)
    draw.text((244, 201), "RED  Cycle visuals", font=small, fill=ink)
    draw.text((428, 230), str(page+1), font=label, fill=ink, anchor="ra")
    return image


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    pages = {n: rgb565(spread(n).getdata()) for n in range(7)}
    args.output.write_bytes(pack_book(pages))

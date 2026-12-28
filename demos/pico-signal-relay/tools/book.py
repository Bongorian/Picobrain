"""Build the companion book for the original demo."""
import argparse
from pathlib import Path
import sys

from PIL import Image, ImageDraw, ImageFont

sys.path.insert(0, str(Path(__file__).resolve().parents[3] / "tools"))
from pack import HEIGHT, WIDTH, pack_book, rgb565

base = Path(__file__).resolve().parents[1] / "assets"
fonts = Path("/usr/share/fonts/truetype/dejavu")
title = ImageFont.truetype(fonts/"DejaVuSans-Bold.ttf", 18)
label = ImageFont.truetype(fonts/"DejaVuSans-Bold.ttf", 13)
small = ImageFont.truetype(fonts/"DejaVuSans.ttf", 12)
chapters = [
    ("Acquisition", "00-08 SEC", ("An array of light locks", "onto its target.", "Move the pen to displace", "the center of the orbit.")),
    ("Ion Horizon", "08-16 SEC", ("A charged particle front", "travels over the grid.", "Sweep the pen across", "the tablet to shift lanes.")),
    ("Signal Array", "16-24 SEC", ("Paired waveforms bend", "in opposing directions.", "The four bars follow the", "bands of the soundtrack.")),
    ("Orbital Core", "24-32 SEC", ("Twelve edges trace a", "rotating solid in depth.", "The pen moves the", "point of projection.")),
    ("Return Path", "32-40 SEC", ("Light rings pulse toward", "the horizon, then the", "soundtrack starts again.")),
    ("Controls", "AUTO SHOW", ("PEN Move the effect", "RED Restart the show", "PAGE Choose a visual", "SOUND Enable speaker")),
    ("Soundtrack", "AUTO SHOW", ("An original 40-second", "instrumental for this demo.", "Sega Pico ADPCM plays", "while the visuals run.")),
]
navy = "#20256e"
accents = ("#24c3e2", "#ff8837", "#08b479", "#ce83ee", "#ffcd22")

def make_page(i, title_text, stamp, copy):
    image = Image.new("RGB", (WIDTH, HEIGHT), "#fff8e5")
    draw = ImageDraw.Draw(image)
    accent = accents[i % len(accents)]
    draw.line((225, 10, 225, 239), fill="#e1bf89", width=2)
    draw.rounded_rectangle((10, 10, 213, 239), radius=11, fill=navy)
    draw.text((21, 24), "PICO SIGNAL RELAY", font=label, fill=accent)
    draw.text((21, 52), stamp, font=label, fill="white")
    scene = min(i+1, 5)
    with Image.open(base/f"scene-{scene}.png") as screen:
        shot = screen.resize((180, 126), Image.Resampling.NEAREST)
        image.paste(shot, (21, 82))
    draw.text((21, 216), "PICOBRAIN", font=small, fill="white")
    draw.text((243, 32), title_text, font=title, fill=navy)
    draw.line((243, 63, 422, 63), fill=accent, width=2)
    draw.multiline_text((243, 84), "\n".join(copy), font=small, fill=navy, spacing=7)
    draw.text((243, 203), "PAGE SELECTS VISUAL" if i < 5 else "CHAPTERS PLAY IN ORDER",
              font=small, fill=navy)
    draw.text((423, 225), str(i+1), font=label, fill=navy, anchor="ra")
    return image

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    pages = {i: rgb565(make_page(i, *chapter).getdata()) for i, chapter in enumerate(chapters)}
    args.output.write_bytes(pack_book(pages))

"""Draw the 1200 x 630 social card for Margin Check with Pillow."""

import math
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

W, H = 1200, 630
BG = (11, 18, 32)
PANEL = (17, 26, 44)
LINE = (31, 44, 69)
TEXT = (230, 237, 243)
MUTED = (147, 162, 184)
ORANGE = (255, 159, 67)
CREAM = (255, 208, 158)
GREY = (120, 134, 156)

BOLD = "C:/Windows/Fonts/segoeuib.ttf"
REG = "C:/Windows/Fonts/segoeui.ttf"

img = Image.new("RGB", (W, H), BG)
d = ImageDraw.Draw(img)

for r in range(300, 0, -8):
    a = int(12 * (1 - r / 300))
    d.ellipse([420 - r * 1.2, 344 - r * 0.7, 420 + r * 1.2, 344 + r * 0.7],
              fill=(BG[0] + a, BG[1] + a + 2, BG[2] + a + 7))

title_font = ImageFont.truetype(BOLD, 78)
sub_font = ImageFont.truetype(REG, 28)
tag_font = ImageFont.truetype(BOLD, 23)
small_font = ImageFont.truetype(REG, 21)

d.text((64, 58), "Margin ", font=title_font, fill=TEXT)
w1 = d.textlength("Margin ", font=title_font)
d.text((64 + w1, 58), "Check", font=title_font, fill=ORANGE)
d.text((66, 158), "A margin line as a thin STL tube.", font=sub_font, fill=MUTED)

# ---- the margin loop: a preparation seen from above ------------------------
cx, cy = 424, 344
rx, ry = 258, 126          # outer ring
bx, by = 244, 112          # the band's centre line

# The preparation under the loop.
d.ellipse([cx - bx + 16, cy - by + 16, cx + bx - 16, cy + by - 16],
          fill=(26, 37, 56), outline=(44, 60, 86), width=2)

# The tube: one orange band round the loop.
d.arc([cx - bx, cy - by, cx + bx, cy + by], 0, 360, fill=ORANGE, width=15)

# The points it was built from, as beads on the band.
for i in range(48):
    a = 2 * math.pi * i / 48
    x = cx + bx * math.cos(a)
    y = cy + by * math.sin(a)
    r = 3.2
    d.ellipse([x - r, y - r, x + r, y + r], fill=CREAM)

d.text((64, 496), "48 margin points in, one closed tube out.", font=tag_font, fill=TEXT)
d.text((64, 528), "Points sorted · loop closed · thickness of your choice", font=small_font, fill=MUTED)

# ---- the numbers on the right ----------------------------------------------
d.rounded_rectangle([806, 236, 1140, 452], radius=16, fill=PANEL, outline=LINE)
num_font = ImageFont.truetype(BOLD, 50)
d.text((832, 256), "27.31 mm", font=num_font, fill=TEXT)
d.text((832, 316), "margin length", font=small_font, fill=MUTED)
d.text((832, 350), "9,216 triangles", font=tag_font, fill=ORANGE)
d.text((832, 384), "0.40 mm tube", font=small_font, fill=MUTED)
d.text((832, 412), "binary STL out", font=small_font, fill=GREY)

d.text((64, 580), "C++ in WebAssembly · no upload · no account · github.com/IIINouRIII/margin-check",
       font=small_font, fill=(90, 105, 128))

out = Path(__file__).resolve().parent.parent / "docs" / "og.png"
img.save(out, optimize=True)
print("wrote", out, img.size)

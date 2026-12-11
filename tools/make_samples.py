"""Build the demo files: a prepared tooth as STL, and its margin line as .xyz.

The margin file follows the exocad format: an optional first line with the
number of points, then x y z, one point per line.
"""

import math
import struct
from pathlib import Path

SEGMENTS = 48
BASE_R = 6.0
TOP_R = 4.2
HEIGHT = 5.0
MARGIN_R = 4.35
MARGIN_Z = 4.9


def prep_triangles():
    tris = []
    for i in range(SEGMENTS):
        a0 = 2 * math.pi * i / SEGMENTS
        a1 = 2 * math.pi * (i + 1) / SEGMENTS
        b0 = (BASE_R * math.cos(a0), BASE_R * math.sin(a0), 0.0)
        b1 = (BASE_R * math.cos(a1), BASE_R * math.sin(a1), 0.0)
        t0 = (TOP_R * math.cos(a0), TOP_R * math.sin(a0), HEIGHT)
        t1 = (TOP_R * math.cos(a1), TOP_R * math.sin(a1), HEIGHT)
        # The side of the cone, wound outwards.
        tris.append((b0, b1, t1))
        tris.append((b0, t1, t0))
        # The flat top.
        tris.append(((0.0, 0.0, HEIGHT), t0, t1))
    return tris


def write_stl(path, tris):
    data = bytearray(84)
    data[0:80] = b"Margin Check prep".ljust(80, b" ")
    struct.pack_into("<I", data, 80, len(tris))
    for a, b, c in tris:
        data += struct.pack("<3f", 0.0, 0.0, 0.0)
        for v in (a, b, c):
            data += struct.pack("<3f", *v)
        data += b"\0\0"
    Path(path).write_bytes(bytes(data))


def write_margin(path, count=SEGMENTS, radius=MARGIN_R, z=MARGIN_Z):
    lines = [str(count)]
    for i in range(count):
        a = 2 * math.pi * i / count
        lines.append("%.5f %.5f %.5f" % (radius * math.cos(a), radius * math.sin(a), z))
    Path(path).write_text("\n".join(lines) + "\n", encoding="ascii")


out = Path(__file__).resolve().parent.parent / "docs" / "samples"
out.mkdir(parents=True, exist_ok=True)

write_margin(out / "margin-circle.xyz")
write_margin(out / "margin-dense.xyz", count=180, radius=4.35, z=4.9)
print("wrote margin-circle.xyz, margin-dense.xyz to", out)

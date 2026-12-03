#!/usr/bin/env python3
"""Generate the Flight Radar launcher icon as a 256x256 PNG."""

import math
import struct
import zlib

SIZE = 256
SCALE = 2
CANVAS = SIZE * SCALE


def blend(dst, src, alpha):
    return tuple(int(dst[i] * (1 - alpha) + src[i] * alpha) for i in range(4))


def render_pixel(px, py):
    cx = cy = CANVAS / 2.0
    x = px - cx
    y = py - cy
    radius = math.hypot(x, y)

    color = (7, 17, 12, 255)  # background
    for ring_radius in (36, 68, 100):
        rr = ring_radius * SCALE
        if abs(radius - rr) <= 1.5 * SCALE:
            color = blend(color, (42, 107, 67, 255), 0.9)
    if abs(x) <= 1.0 * SCALE or abs(y) <= 1.0 * SCALE:
        color = blend(color, (19, 42, 29, 255), 0.9)
    if radius <= 5 * SCALE:
        color = (184, 255, 208, 255)

    # amber blip at 250 degrees, 0.62 radius
    angle = math.radians(250)
    bx = cx + math.cos(angle) * 68 * SCALE
    by = cy + math.sin(angle) * 68 * SCALE
    if math.hypot(px - bx, py - by) <= 5 * SCALE:
        color = (255, 196, 107, 255)
    return color


def main():
    rows = []
    for y in range(SIZE):
        row = bytearray()
        row.append(0)
        for x in range(SIZE):
            acc = [0, 0, 0, 0]
            for sy in range(SCALE):
                for sx in range(SCALE):
                    pixel = render_pixel(x * SCALE + sx + 0.5, y * SCALE + sy + 0.5)
                    for index in range(4):
                        acc[index] += pixel[index]
            count = SCALE * SCALE
            row.extend(int(value / count) for value in acc)
        rows.append(bytes(row))

    raw = b"".join(rows)

    def chunk(kind, data):
        return (
            struct.pack(">I", len(data))
            + kind
            + data
            + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)
        )

    header = struct.pack(">IIBBBBB", SIZE, SIZE, 8, 6, 0, 0, 0)
    png = (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", header)
        + chunk(b"IDAT", zlib.compress(raw, 9))
        + chunk(b"IEND", b"")
    )
    with open("assets/images/flightradar.png", "wb") as output:
        output.write(png)
    print("wrote assets/images/flightradar.png", len(png), "bytes")


if __name__ == "__main__":
    main()
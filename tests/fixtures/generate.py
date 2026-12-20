"""Generate original synthetic fixtures using the Python standard library."""
from pathlib import Path
import struct
import zlib


def png(path, width, height, pixel):
    def chunk(name, value):
        return (struct.pack(">I", len(value)) + name + value
                + struct.pack(">I", zlib.crc32(name + value)))

    rows = bytearray()
    for y in range(height):
        rows.append(0)
        for x in range(width):
            rows.extend(pixel(x, y))
    header = struct.pack(">2I5B", width, height, 8, 6, 0, 0, 0)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
                     + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def frame(x, y):
    if 100 <= x < 950 and 120 <= y < 540:
        return (0, 0, 0, 0)
    if min(abs(x - 100), abs(x - 949), abs(y - 120), abs(y - 539)) < 5:
        return (214, 251, 255, 255)
    return (19 + (x // 50 % 2) * 20, 83, 117 + (y // 50 % 2) * 20, 255)


def content(x, y):
    if x % 160 < 3 or y % 120 < 3:
        return (236, 250, 249, 255)
    return (51 + x * 100 // 1920, 95 + y * 120 // 1080, 125, 255)


if __name__ == "__main__":
    directory = Path(__file__).parent
    png(directory / "frame-1000x600.png", 1000, 600, frame)
    png(directory / "content-1920x1080.png", 1920, 1080, content)
    png(directory / "solid-640x480.png", 640, 480, lambda x, y: (197, 80, 52, 255))

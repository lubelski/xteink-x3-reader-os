"""Turn plain PBM files into PNGs beside them: pbm_to_png.py FILE.pbm ..."""
import os
import struct
import sys
import zlib


def write_png(path, width, height, rows):
    """rows: bytes per row, one bit to a pixel, a set bit is white."""
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))
    raw = b"".join(b"\0" + r for r in rows)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 1, 0, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def pack(bits):
    bits += "1" * (-len(bits) % 8)
    return bytes(int(bits[i:i + 8], 2) for i in range(0, len(bits), 8))


if __name__ == "__main__":
    for path in sys.argv[1:]:
        with open(path) as f:
            assert f.readline().strip() == "P1"
            w, h = map(int, f.readline().split())
            rows = [pack(line.strip().translate(str.maketrans("01", "10"))) for line in f]
        assert len(rows) == h
        write_png(os.path.splitext(path)[0] + ".png", w, h, rows)
        os.remove(path)

"""Check a screenshot the app saved against the screen it was taken of:
check_screenshot.py SHOT.png SCREEN.pbm. Fails unless every chunk's CRC, the zlib checksum
and every dot match."""
import struct
import sys
import zlib

png, pbm = sys.argv[1:3]
data = open(png, "rb").read()
assert data[:8] == b"\x89PNG\r\n\x1a\n", "not a PNG"
at, idat, ihdr = 8, b"", None
while at < len(data):
    n, kind = struct.unpack(">I4s", data[at:at + 8])
    body = data[at + 8:at + 8 + n]
    assert struct.unpack(">I", data[at + 8 + n:at + 12 + n])[0] == zlib.crc32(kind + body), "bad CRC in %s" % kind
    if kind == b"IHDR":
        ihdr = struct.unpack(">IIBBBBB", body)
    elif kind == b"IDAT":
        idat += body
    at += 12 + n
w, h, depth, color = ihdr[:4]
assert (depth, color) == (1, 0), ihdr
raw = zlib.decompress(idat)  # checks the Adler-32 too
stride = 1 + (w + 7) // 8
assert len(raw) == stride * h
with open(pbm) as f:
    assert f.readline().strip() == "P1"
    assert list(map(int, f.readline().split())) == [w, h]
    for y, line in enumerate(f):
        row = raw[y * stride:(y + 1) * stride]
        assert row[0] == 0
        bits = "".join(format(b, "08b") for b in row[1:])[:w]
        assert bits == line.strip().translate(str.maketrans("01", "10")), "row %d differs" % y
print("%s matches %s" % (png, pbm))

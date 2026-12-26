"""Talk to the reader over USB. Run with the project's .venv/bin/python.

  device.py info                  one command, and what it answers
  device.py "press 3" wait info   several in a row; wait answers when nothing is left to do
  device.py try                   open every book on the card and say how each went
  device.py "try 20"              or one of them
  device.py "sleep 8"             sleep, and wake after 8 seconds without the button
  device.py --put a.epub          copy a file to the top of the card, or to --to /FOLDER, which
                                  has to be there. The Library shows it when it next loads:
                                  on leaving a book, or after a sleep
  device.py --shot build/x.png    save what is on the screen (it may show a book's text:
                                  keep it out of commits and pull requests)
  device.py --watch 20            print what the device says for 20 seconds

Buttons: 0 and 1 the first two on the front, 2 and 3 the right pair, 4 and 5 the sides, 6 power.
"""
import argparse
import base64
import glob
import os
import sys
import time
import zlib

import serial

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
from pbm_to_png import pack, write_png  # noqa: E402

WIDTH, HEIGHT, STRIDE = 528, 792, 99


def open_port(name):
    if not name:
        found = glob.glob("/dev/cu.usbmodem*") + glob.glob("/dev/ttyACM*")
        if len(found) != 1:
            sys.exit("Expected one USB device, found: %s. Give --port." % (found or "none"))
        name = found[0]
    port = serial.Serial()
    port.port, port.baudrate, port.timeout = name, 115200, 0.5
    # The chip starts over when RTS is on while DTR is off. Opening turns both on, so RTS
    # has to go off first.
    port.dtr, port.rts = True, False
    port.open()
    return port


def ask(port, line, wait):
    port.reset_input_buffer()
    port.write((line + "\n").encode())
    out, end = [], time.time() + wait
    while time.time() < end:
        got = port.readline().decode("utf-8", "replace").rstrip()
        if got == "ok":
            return out
        if got:
            out.append(got)
            end = time.time() + wait
    sys.exit("No answer to %r. So far: %s" % (line, out[-5:]))


def put(port, path, folder):
    with open(path, "rb") as f:
        data = f.read()

    def answer(expected):
        end = time.time() + 15
        while time.time() < end:
            got = port.readline().decode("utf-8", "replace").rstrip()
            if got.startswith("put failed") or got == "unknown command":
                sys.exit(got)
            if got.startswith(expected):  # anything else is the log
                return got
        sys.exit("No answer while copying. Expected %r" % expected)

    target = folder.rstrip("/") + "/" + os.path.basename(path)
    port.reset_input_buffer()
    port.write(("put %d %08x %s\n" % (len(data), zlib.crc32(data), target)).encode())
    piece = int(answer("send ").split()[1])
    for at in range(0, len(data), piece):
        port.write(data[at:at + piece])
        answer("got %d" % min(at + piece, len(data)))
    answer("put done")
    print("Copied %s, %d bytes, checked" % (target, len(data)))


def save_shot(lines, path):
    frame = base64.b64decode("".join(l[5:] for l in lines if l.startswith("shot ") and len(l) == 137))
    if len(frame) != STRIDE * WIDTH:
        sys.exit("The screenshot came through incomplete: %d bytes" % len(frame))
    rows = []
    for y in range(HEIGHT):
        rows.append(pack("".join(
            "1" if frame[(WIDTH - 1 - x) * STRIDE + (y >> 3)] & (0x80 >> (y & 7)) else "0" for x in range(WIDTH))))
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    write_png(path, WIDTH, HEIGHT, rows)


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("commands", nargs="*")
    p.add_argument("--port")
    p.add_argument("--put", metavar="FILE")
    p.add_argument("--to", metavar="/FOLDER", default="/")
    p.add_argument("--shot", metavar="FILE.png")
    p.add_argument("--watch", type=float, metavar="SECONDS")
    p.add_argument("--wait", type=float, default=60, help="seconds of silence before giving up")
    a = p.parse_args()
    with open_port(a.port) as port:
        if a.put:
            put(port, a.put, a.to)
        for line in a.commands:
            print("\n".join(["> " + line] + ask(port, line, a.wait)), flush=True)
        if a.shot:
            save_shot(ask(port, "shot", a.wait), a.shot)
        end = time.time() + (a.watch or 0)
        while time.time() < end:
            got = port.readline().decode("utf-8", "replace").rstrip()
            if got:
                print(got, flush=True)


if __name__ == "__main__":
    main()

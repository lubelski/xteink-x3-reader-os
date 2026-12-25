"""Compile the pixel fonts in fonts/ to src/generated/font_data.cpp.

Runs before every build. By hand: python3 tools/build_fonts.py
"""
import os

FAMILIES = ("compact", "classic", "thin", "block")
STYLES = ("standard", "bold")


def load(path):
    meta, kerns, glyphs, rows = {}, [], {}, None
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.rstrip("\n")
            if line.startswith("glyph U+"):
                rows = glyphs.setdefault(int(line.split()[1][2:], 16), [])
            elif rows is not None:
                if line and set(line) <= {"#", "."}:
                    rows.append(line)
            elif line.startswith("kern "):
                _, a, b, d = line.split()[:4]
                kerns.append((int(a[2:], 16), int(b[2:], 16), int(d)))
            elif ":" in line and not line.startswith("#"):
                key, value = line.split(":", 1)
                meta[key] = value.strip()
    for cp, rows in glyphs.items():
        if len(rows) != int(meta["line"]) or len({len(r) for r in rows}) != 1:
            raise SystemExit("%s: glyph U+%04X is not a full grid" % (path, cp))
    return meta, sorted(kerns), glyphs


def c_array(kind, name, values, per_line=20):
    out = ["static const %s %s[] = {" % (kind, name)]
    for i in range(0, len(values), per_line):
        out.append("  " + ",".join(str(v) for v in values[i:i + per_line]) + ",")
    return "\n".join(out + ["};"])


def build(root):
    out = ["// Made by tools/build_fonts.py from fonts/. Do not edit.", '#include "../pixel_font.h"', ""]
    table = []
    for family in FAMILIES:
        for style in STYLES:
            meta, kerns, glyphs = load(os.path.join(root, "fonts", family, style + ".txt"))
            n = "%s_%s" % (family, style)
            cps, widths, offsets, bits = [], [], [], []
            for cp in sorted(glyphs):
                rows = glyphs[cp]
                cps.append(cp)
                widths.append(len(rows[0]))
                offsets.append(len(bits))
                for column in map("".join, zip(*rows)):
                    column += "." * (-len(column) % 8)
                    for i in range(0, len(column), 8):
                        bits.append(int(column[i:i + 8].replace("#", "1").replace(".", "0"), 2))
            out += [c_array("uint16_t", n + "_cp", cps), c_array("uint8_t", n + "_w", widths),
                    c_array("uint16_t", n + "_at", offsets), c_array("uint8_t", n + "_bits", bits)]
            if kerns:
                out.append("static const PixelKern %s_kern[] = {%s};" % (
                    n, ",".join("{%d,%d,%d}" % k for k in kerns)))
            table.append('  {"%s", %s, %s, %d, %s_cp, %s_w, %s_at, %s_bits, %s, %d},' % (
                family.capitalize(), meta["line"], meta["ascent"], len(cps), n, n, n, n,
                n + "_kern" if kerns else "nullptr", len(kerns)))
    out += ["const PixelFont kFonts[] = {"] + table + ["};", ""]
    text = "\n".join(out)
    path = os.path.join(root, "src", "generated", "font_data.cpp")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    if not os.path.exists(path) or open(path, encoding="utf-8").read() != text:
        with open(path, "w", encoding="utf-8") as f:
            f.write(text)


try:
    Import("env")  # noqa: F821, PlatformIO's
    build(env["PROJECT_DIR"])  # noqa: F821
except NameError:
    build(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

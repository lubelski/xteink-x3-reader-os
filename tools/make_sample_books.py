"""Makes a folder of small books to try the app with on a computer: make_sample_books.py FOLDER

The opening of Alice's Adventures in Wonderland (Lewis Carroll, 1865, public domain) fills
every book. The covers are drawn here.
"""
import math
import os
import struct
import sys
import zipfile
import zlib

ALICE = [
    "Alice was beginning to get very tired of sitting by her sister on the bank, and of having nothing to do: once or twice she had peeped into the book her sister was reading, but it had no pictures or conversations in it, “and what is the use of a book,” thought Alice “without pictures or conversations?”",
    "So she was considering in her own mind (as well as she could, for the hot day made her feel very sleepy and stupid), whether the pleasure of making a daisy-chain would be worth the trouble of getting up and picking the daisies, when suddenly a White Rabbit with pink eyes ran close by her.",
    "There was nothing so very remarkable in that; nor did Alice think it so very much out of the way to hear the Rabbit say to itself, “Oh dear! Oh dear! I shall be late!” (when she thought it over afterwards, it occurred to her that she ought to have wondered at this, but at the time it all seemed quite natural); but when the Rabbit actually took a watch out of its waistcoat-pocket, and looked at it, and then hurried on, Alice started to her feet, for it flashed across her mind that she had never before seen a rabbit with either a waistcoat-pocket, or a watch to take out of it, and burning with curiosity, she ran across the field after it, and fortunately was just in time to see it pop down a large rabbit-hole under the hedge.",
    "In another moment down went Alice after it, never once considering how in the world she was to get out again.",
    "The rabbit-hole went straight on like a tunnel for some way, and then dipped suddenly down, so suddenly that Alice had not a moment to think about stopping herself before she found herself falling down a very deep well.",
]

CHAPTERS = ["Down the Rabbit-Hole", "The Pool of Tears", "A Caucus-Race", "The Rabbit Sends a Bill",
            "Advice from a Caterpillar", "Pig and Pepper", "A Mad Tea-Party", "The Queen’s Croquet-Ground",
            "The Mock Turtle’s Story", "The Lobster Quadrille", "Who Stole the Tarts?", "Alice’s Evidence"]
BOOKS = [("Alice’s Adventures in Wonderland", "Lewis Carroll"), ("Dracula", "Bram Stoker"), ("Emma", "Jane Austen"),
         ("Cranford", "Elizabeth Gaskell"), ("Bleak House", "Charles Dickens"), ("Carmilla", "J. Sheridan Le Fanu"),
         ("Frankenstein", "Mary Shelley"), ("Middlemarch", "George Eliot"), ("Dubliners", "James Joyce"),
         ("Walden", "Henry David Thoreau"), ("Persuasion", "Jane Austen"), ("The Time Machine", "H. G. Wells"),
         ("David Copperfield", "Charles Dickens"), ("Moby-Dick; or, The Whale", "Herman Melville"),
         ("Kidnapped", "Robert Louis Stevenson"), ("The Moonstone", "Wilkie Collins"),
         ("The Strange Case of Dr Jekyll and Mr Hyde", "Robert Louis Stevenson")]


def picture(width, height, seed):
    """A gray PNG: a sky, a sun and some hills."""
    rows = bytearray()
    sun_x, sun_y = width * (0.25 + 0.5 * (seed % 3) / 2), height * (0.22 + 0.05 * (seed % 4))
    for y in range(height):
        rows.append(0)
        for x in range(width):
            v = 235 - 110 * y / height
            if (x - sun_x) ** 2 + (y - sun_y) ** 2 < (width * 0.13) ** 2:
                v = 255 if seed % 2 else 40
            for k in range(3):
                hill = height * (0.55 + 0.13 * k) + height * 0.05 * math.sin(x / width * (5 + k) + seed * 1.7 + k)
                if y > hill:
                    v = 150 - 60 * k
            rows.append(int(v))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    head = struct.pack(">IIBBBBB", width, height, 8, 0, 0, 0, 0)
    return b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", head) + chunk(b"IDAT", zlib.compress(bytes(rows))) + chunk(b"IEND", b"")


def page(title, body):
    return ('<?xml version="1.0" encoding="utf-8"?><html xmlns="http://www.w3.org/1999/xhtml"><head><title>%s</title>'
            "</head><body>%s</body></html>" % (title, body))


def book(path, title, author, seed, cover=True):
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("mimetype", "application/epub+zip", zipfile.ZIP_STORED)
        z.writestr("META-INF/container.xml",
                   '<?xml version="1.0"?><container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">'
                   '<rootfiles><rootfile full-path="b/book.opf" media-type="application/oebps-package+xml"/></rootfiles>'
                   "</container>")
        items = ['<item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/>',
                 '<item id="hills" href="hills.png" media-type="image/png"/>']
        if cover:
            items.append('<item id="front" href="front.png" media-type="image/png" properties="cover-image"/>')
            z.writestr("b/front.png", picture(540, 810, seed))
        z.writestr("b/hills.png", picture(400, 240, seed + 1))
        spine, contents = [], []
        for i, name in enumerate(CHAPTERS):
            body = "<h2>%s</h2>" % name
            if i == 1:
                body += '<p><img src="hills.png" alt="Hills"/></p>'
            if i == 3:  # a picture that does not fit under the heading, so it ends the page
                body += '<p><img src="front.png" alt="Hills"/></p>'
            for k in range(6 if i else 3):
                body += "".join("<p>%s</p>" % p for p in ALICE)
                if k == 2 and i == 0:
                    body += '<h3 id="well">The well</h3><ul><li>A cupboard, as she fell past it.</li><li>An empty ' \
                            "jar, labelled <b>ORANGE MARMALADE</b>.</li></ul><p>%s</p>" % ALICE[-1]
            z.writestr("b/c%d.xhtml" % i, page(name, body))
            items.append('<item id="c%d" href="c%d.xhtml" media-type="application/xhtml+xml"/>' % (i, i))
            spine.append('<itemref idref="c%d"/>' % i)
            under = '<ol><li><a href="c0.xhtml#well">The well</a></li></ol>' if i == 0 else ""
            contents.append('<li><a href="c%d.xhtml">%s</a>%s</li>' % (i, name, under))
        z.writestr("b/nav.xhtml", page("Contents", '<nav xmlns:epub="http://www.idpf.org/2007/ops" epub:type="toc"><ol>'
                                       "%s</ol></nav>" % "".join(contents)))
        z.writestr("b/book.opf",
                   '<?xml version="1.0"?><package xmlns="http://www.idpf.org/2007/opf" version="3.0" unique-identifier="i">'
                   '<metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:identifier id="i">sample-%d</dc:identifier>'
                   "<dc:title>%s</dc:title><dc:creator>%s</dc:creator><dc:language>en</dc:language></metadata>"
                   "<manifest>%s</manifest><spine>%s</spine></package>"
                   % (seed, title, author, "".join(items), "".join(spine)))


def main():
    folder = sys.argv[1]
    os.makedirs(folder, exist_ok=True)
    for i, (title, author) in enumerate(BOOKS):
        name = "".join(c for c in title if c.isalnum() or c in " -")
        book(os.path.join(folder, name + ".epub"), title, author, i, cover=title != "Walden")
    with open(os.path.join(folder, "A damaged file.epub"), "wb") as f:
        f.write(b"This is not a book.")


if __name__ == "__main__":
    main()

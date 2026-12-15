#!/usr/bin/env python3
"""Writes the small books mayhem/test.sh opens through Librera's MuPDF glue (mupdf_selftest):
mayhem/test/data/book.pdf, book.epub and book.cbz. The files are committed; this script only
documents how they were made and recreates them byte for byte (python3 make_mupdf_data.py)."""
import os
import struct
import sys
import zipfile
import zlib

DATA = os.path.join(os.path.dirname(os.path.abspath(__file__)), "data")
STAMP = (2026, 12, 16, 0, 0, 0)


def pdf():
    # 2 pages, an /Info title and author, a two-level outline, one /Text annotation with
    # contents, a URI link and a GoTo link on page 1, and known text on both pages
    page1 = b"BT /F1 24 Tf 72 720 Td (Hello Librera page one) Tj ET"
    page2 = b"BT /F1 24 Tf 72 720 Td (Second page text) Tj ET"
    objs = [
        b"<< /Type /Catalog /Pages 2 0 R /Outlines 9 0 R /PageMode /UseOutlines >>",
        b"<< /Type /Pages /Kids [3 0 R 4 0 R] /Count 2 >>",
        b"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Resources << /Font << /F1 7 0 R >> >>"
        b" /Contents 5 0 R /Annots [13 0 R 14 0 R 15 0 R] >>",
        b"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Resources << /Font << /F1 7 0 R >> >>"
        b" /Contents 6 0 R >>",
        b"<< /Length %d >>\nstream\n%s\nendstream" % (len(page1), page1),
        b"<< /Length %d >>\nstream\n%s\nendstream" % (len(page2), page2),
        b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>",
        b"<< /Title (Librera Test Book) /Author (Test Author) >>",
        b"<< /Type /Outlines /First 10 0 R /Last 12 0 R /Count 3 >>",
        b"<< /Title (Chapter One) /Parent 9 0 R /Next 12 0 R /First 11 0 R /Last 11 0 R /Count 1"
        b" /Dest [3 0 R /XYZ 0 792 0] >>",
        b"<< /Title (Section 1.1) /Parent 10 0 R /Dest [3 0 R /XYZ 0 700 0] >>",
        b"<< /Title (Chapter Two) /Parent 9 0 R /Prev 10 0 R /Dest [4 0 R /XYZ 0 792 0] >>",
        b"<< /Type /Annot /Subtype /Text /Rect [400 700 420 720] /Contents (A test note) /Open false >>",
        b"<< /Type /Annot /Subtype /Link /Rect [72 600 272 620] /Border [0 0 0]"
        b" /A << /S /URI /URI (https://example.com/librera) >> >>",
        b"<< /Type /Annot /Subtype /Link /Rect [72 500 272 520] /Border [0 0 0] /Dest [4 0 R /XYZ 0 792 0] >>",
    ]
    out = bytearray(b"%PDF-1.4\n")
    offs = []
    for i, o in enumerate(objs, 1):
        offs.append(len(out))
        out += b"%d 0 obj\n%s\nendobj\n" % (i, o)
    xref = len(out)
    out += b"xref\n0 %d\n0000000000 65535 f \n" % (len(objs) + 1)
    for off in offs:
        out += b"%010d 00000 n \n" % off
    out += b"trailer\n<< /Size %d /Root 1 0 R /Info 8 0 R >>\nstartxref\n%d\n%%%%EOF\n" % (len(objs) + 1, xref)
    return bytes(out)


def zipped(entries):
    path = os.path.join(DATA, ".tmp.zip")
    with zipfile.ZipFile(path, "w") as z:
        for name, data in entries:
            info = zipfile.ZipInfo(name, STAMP)
            info.compress_type = zipfile.ZIP_STORED if name == "mimetype" else zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            z.writestr(info, data)
    with open(path, "rb") as f:
        data = f.read()
    os.unlink(path)
    return data


def epub():
    container = (b'<?xml version="1.0"?>\n<container version="1.0" xmlns="urn:oasis:names:tc:opendocument:xmlns:container">'
                 b'<rootfiles><rootfile full-path="OEBPS/content.opf" media-type="application/oebps-package+xml"/>'
                 b"</rootfiles></container>\n")
    opf = (b'<?xml version="1.0" encoding="UTF-8"?>\n<package xmlns="http://www.idpf.org/2007/opf" version="2.0" unique-identifier="id">'
           b'<metadata xmlns:dc="http://purl.org/dc/elements/1.1/"><dc:title>Tiny EPUB</dc:title>'
           b'<dc:creator>Epub Author</dc:creator><dc:identifier id="id">librera-test-epub</dc:identifier>'
           b"<dc:language>en</dc:language></metadata>"
           b'<manifest><item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/>'
           b'<item id="c1" href="ch1.xhtml" media-type="application/xhtml+xml"/>'
           b'<item id="c2" href="ch2.xhtml" media-type="application/xhtml+xml"/></manifest>'
           b'<spine toc="ncx"><itemref idref="c1"/><itemref idref="c2"/></spine></package>\n')
    ncx = (b'<?xml version="1.0" encoding="UTF-8"?>\n<ncx xmlns="http://www.daisy.org/z3986/2005/ncx/" version="2005-1">'
           b"<head/><docTitle><text>Tiny EPUB</text></docTitle><navMap>"
           b'<navPoint id="n1" playOrder="1"><navLabel><text>First Chapter</text></navLabel><content src="ch1.xhtml"/>'
           b'<navPoint id="n2" playOrder="2"><navLabel><text>Inner Part</text></navLabel><content src="ch1.xhtml#inner"/></navPoint>'
           b"</navPoint>"
           b'<navPoint id="n3" playOrder="3"><navLabel><text>Second Chapter</text></navLabel><content src="ch2.xhtml"/></navPoint>'
           b"</navMap></ncx>\n")

    def chapter(title, body):
        return (b'<?xml version="1.0" encoding="UTF-8"?>\n<html xmlns="http://www.w3.org/1999/xhtml"><head><title>%s</title></head>'
                b"<body>%s</body></html>\n" % (title, body))

    return zipped([
        ("mimetype", b"application/epub+zip"),
        ("META-INF/container.xml", container),
        ("OEBPS/content.opf", opf),
        ("OEBPS/toc.ncx", ncx),
        ("OEBPS/ch1.xhtml", chapter(b"First Chapter", b'<h1>First Chapter</h1><p>Epub words here.</p>'
                                    b'<p id="inner">Go to <a href="ch2.xhtml">the second</a>.</p>')),
        ("OEBPS/ch2.xhtml", chapter(b"Second Chapter", b"<h1>Second Chapter</h1><p>The end.</p>")),
    ])


def png(w, h, rgb):
    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    raw = b"".join(b"\0" + bytes(rgb) * w for _ in range(h))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


def cbz():
    return zipped([
        ("001.png", png(40, 30, (200, 0, 0))),
        ("002.png", png(20, 50, (0, 0, 200))),
    ])


def main():
    for name, make in (("book.pdf", pdf), ("book.epub", epub), ("book.cbz", cbz)):
        with open(os.path.join(DATA, name), "wb") as f:
            f.write(make())
    return 0


if __name__ == "__main__":
    sys.exit(main())

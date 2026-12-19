"""Integration test. Run with Python 3, pypdf and the path to the built xournalpp executable."""

import io
import subprocess
import sys
import tempfile
from pathlib import Path
from xml.etree import ElementTree
from zipfile import ZipFile

from pypdf import PdfReader, PdfWriter
from pypdf.generic import (
    ArrayObject, DecodedStreamObject, DictionaryObject, FloatObject, NameObject, NumberObject, TextStringObject,
)


def numbers(*values):
    return ArrayObject([FloatObject(v) for v in values])


def pdf_dict(**items):
    return DictionaryObject({NameObject("/" + k): v for k, v in items.items()})


def make_pdf(path):
    writer = PdfWriter()
    page = writer.add_blank_page(300, 400)
    page.cropbox.lower_left = (10, 20)
    page.cropbox.upper_right = (290, 380)
    page.rotate(90)

    def annotation(kind, rect, **fields):
        obj = pdf_dict(Type=NameObject("/Annot"), Subtype=NameObject("/" + kind), Rect=numbers(*rect), **fields)
        return writer._add_object(obj)

    image = DecodedStreamObject()
    image.set_data(bytes([255, 0, 0, 0, 255, 0]))
    image.update(pdf_dict(Type=NameObject("/XObject"), Subtype=NameObject("/Image"), Width=NumberObject(2),
                          Height=NumberObject(1), ColorSpace=NameObject("/DeviceRGB"), BitsPerComponent=NumberObject(8)))
    form = DecodedStreamObject()
    form.set_data(b"q 80 0 0 40 0 0 cm /Image1 Do Q")
    form.update(pdf_dict(Type=NameObject("/XObject"), Subtype=NameObject("/Form"), BBox=numbers(0, 0, 80, 40),
                         Resources=pdf_dict(XObject=pdf_dict(Image1=writer._add_object(image)))))
    appearance = pdf_dict(N=writer._add_object(form))
    page[NameObject("/Annots")] = ArrayObject([
        annotation("Ink", (20, 35, 65, 100), InkList=ArrayObject([numbers(30, 40, 60, 90)]),
                   C=numbers(0, 0, 1), BS=pdf_dict(W=NumberObject(2))),
        annotation("Highlight", (40, 50, 80, 60), C=numbers(1, 1, 0), QuadPoints=numbers(40, 60, 80, 60, 40, 50, 80, 50)),
        annotation("Stamp", (100, 100, 180, 140), AP=appearance),
        annotation("Link", (210, 250, 240, 260)),
    ])
    writer.add_blank_page(250, 250)
    text_page = writer.add_blank_page(300, 400)
    # Goodnotes writes Unicode in /Contents, but may split a line across subset fonts,
    # use a different size in /DA and store soft line breaks only in the appearance.
    box_form = DecodedStreamObject()
    box_form.set_data(b"q BT 0 g /F1 10 Tf 1 0 0 1 5 49 Tm <0102> Tj "
                      b"/F2 14 Tf 1 0 0 1 33 49 Tm (AB) Tj "
                      b"/F1 14 Tf 1 0 0 1 5 30 Tm <0304> Tj ET Q")
    fonts = pdf_dict(F1=pdf_dict(Type=NameObject("/Font"), Subtype=NameObject("/TrueType"),
                                 BaseFont=NameObject("/ABCDEF+PingFangSC-Regular")),
                     F2=pdf_dict(Type=NameObject("/Font"), Subtype=NameObject("/Type1"),
                                 BaseFont=NameObject("/Helvetica")))
    box_form.update(pdf_dict(Type=NameObject("/XObject"), Subtype=NameObject("/Form"),
                             BBox=numbers(0, 0, 200, 70), Resources=pdf_dict(Font=fonts)))
    text_page[NameObject("/Annots")] = ArrayObject([
        annotation("FreeText", (30, 300, 260, 375), Contents=TextStringObject("极限与连续\r\nx → 0"),
                   DA=TextStringObject("/Helvetica 16 Tf 0 0 1 rg")),
        annotation("FreeText", (40, 200, 240, 270), Contents=TextStringObject("微分AB方程"),
                   DA=TextStringObject("/Helvetica 9 Tf 1 0 0 rg"), AP=pdf_dict(N=writer._add_object(box_form))),
        annotation("FreeText", (20, 10, 120, 35), Contents=TextStringObject("隐藏"),
                   DA=TextStringObject("/Helvetica 10 Tf 0 g"), F=NumberObject(2)),
        annotation("FreeText", (20, 50, 120, 85), Contents=TextStringObject("")),
    ])
    writer.write(path)


def check(exe, directory):
    source = directory / "课件.pdf"
    destination = directory / "笔记.xopp"
    background = directory / (destination.name + ".bg.pdf")
    make_pdf(source)
    source_bytes = source.read_bytes()
    args = [str(exe), "--import-goodnotes=" + str(destination), str(source)]

    def run(argv):
        return subprocess.run(argv, capture_output=True, timeout=90)

    result = run(args)
    assert result.returncode == 0, result.stderr
    assert source.read_bytes() == source_bytes
    assert not background.exists()
    with ZipFile(destination) as package:
        root = ElementTree.fromstring(package.read("content.xml"))
        embedded = root.find("./page/background")
        assert embedded.get("domain") == "attach"
        pdf = PdfReader(io.BytesIO(package.read(embedded.get("filename"))))
    page, blank, text_page = root.findall("page")
    assert float(page.get("width")) == 360 and float(page.get("height")) == 280
    strokes = {s.get("tool"): s for s in page.findall("./layer/stroke")}
    assert set(strokes) == {"pen", "highlighter"}
    coords = list(map(float, strokes["pen"].text.split()))
    assert coords[:2] == [20, 20] and coords[-2:] == [70, 50], coords
    assert len(page.findall("./layer/image")) == 1 and len(blank.findall("./layer/*")) == 0
    assert [a.get_object()["/Subtype"] for a in pdf.pages[0]["/Annots"]] == ["/Link"]
    boxes = text_page.findall("./layer/text")
    assert len(boxes) == 2 and boxes[0].text == "极限与连续\nx → 0", ElementTree.tostring(text_page)
    assert float(boxes[0].get("size")) == 16
    assert boxes[0].get("color").lower() in ("#0000ffff", "blue")
    assert boxes[1].text == "微分AB\n方程" and float(boxes[1].get("size")) == 14
    assert float(boxes[1].get("x")) == 45 and 130 < float(boxes[1].get("y")) < 151
    assert [a.get_object()["/Contents"] for a in pdf.pages[2]["/Annots"]] == ["隐藏", ""]
    assert b"text boxes: 2" in result.stdout
    exported = directory / "reopened.pdf"
    result = run([str(exe), "--create-pdf=" + str(exported), str(destination)])
    assert result.returncode == 0 and len(PdfReader(exported).pages) == 3, result.stderr

    saved = destination.read_bytes()
    assert run(args).returncode != 0 and destination.read_bytes() == saved
    destination.unlink()
    background.write_bytes(b"unrelated")
    assert run(args).returncode == 0 and destination.exists() and background.read_bytes() == b"unrelated"
    destination.unlink()
    background.unlink()
    source.write_bytes(b"invalid PDF")
    assert run(args).returncode != 0 and not destination.exists() and not background.exists()

    plain = PdfWriter()
    plain.add_blank_page(250, 250)
    plain.write(source)
    assert run(args).returncode == 0
    with ZipFile(destination) as journal:
        assert journal.read("attachments/bg.pdf") == source.read_bytes()


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temp:
        check(Path(sys.argv[1]).resolve(), Path(temp))
    print("Goodnotes import, reopen, coordinates and collision checks passed")

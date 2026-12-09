"""The icon master and the assets derived from it must not drift apart."""
import os
import struct
import unittest
import xml.etree.ElementTree as ET
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SVG = ROOT / "assets" / "icon" / "kirby-bowl-emblem.svg"
PNG = ROOT / "assets" / "icon" / "course-hole.png"
ICO = ROOT / "assets" / "icon" / "course-hole.ico"
DRAWABLE = ROOT / "android" / "app" / "src" / "main" / "res" / "drawable" / "course_hole.xml"
ADAPTIVE = ROOT / "android" / "app" / "src" / "main" / "res" / "mipmap-anydpi-v26" / "game_icon.xml"
ANDROID = "{http://schemas.android.com/apk/res/android}"
SVG_NS = "{http://www.w3.org/2000/svg}"
MASTER_NAME = "kirby-bowl-emblem.svg"
ICO_SIZES = [16, 20, 24, 32, 40, 48, 64, 128, 256]
# Local, generated and version-control directories that hold no repository sources.
SKIP_DIRS = {".git", ".worktrees", ".gradle", ".claude", ".pytest_cache", "__pycache__",
             "build", "local", "saves", "recordings", "courses", "roms", "rom-assets",
             "generated", "extracted"}


def number(value):
    """Format a coordinate the way the drawable conversion writes its ellipse arcs."""
    text = f"{value:.4f}".rstrip("0").rstrip(".")
    return "0" if text in ("", "-0") else text


def decode_png(path):
    """Return (width, height, RGBA bytes) of an 8-bit, non-interlaced RGBA PNG."""
    data = path.read_bytes()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(f"{path} is not a PNG")
    header = None
    compressed = bytearray()
    position = 8
    while position < len(data):
        length = struct.unpack_from(">I", data, position)[0]
        kind = data[position + 4:position + 8]
        body = data[position + 8:position + 8 + length]
        if kind == b"IHDR":
            header = struct.unpack(">IIBBBBB", body)
        elif kind == b"IDAT":
            compressed += body
        position += 12 + length
    width, height, depth, colour, _, _, interlace = header
    if (depth, colour, interlace) != (8, 6, 0):
        raise ValueError(f"expected 8-bit RGBA, got depth {depth}, colour type {colour}, interlace {interlace}")
    raw = zlib.decompress(bytes(compressed))
    stride = width * 4
    pixels = bytearray(stride * height)
    previous = bytearray(stride)
    for y in range(height):
        line = raw[y * (stride + 1):(y + 1) * (stride + 1)]
        current = bytearray(line[1:])
        if line[0] == 1:
            for i in range(4, stride):
                current[i] = (current[i] + current[i - 4]) & 0xFF
        elif line[0] == 2:
            for i in range(stride):
                current[i] = (current[i] + previous[i]) & 0xFF
        elif line[0] == 3:
            for i in range(stride):
                left = current[i - 4] if i >= 4 else 0
                current[i] = (current[i] + ((left + previous[i]) >> 1)) & 0xFF
        elif line[0] == 4:
            for i in range(stride):
                left = current[i - 4] if i >= 4 else 0
                up = previous[i]
                corner = previous[i - 4] if i >= 4 else 0
                estimate = left + up - corner
                da, db, dc = abs(estimate - left), abs(estimate - up), abs(estimate - corner)
                if da <= db and da <= dc:
                    pick = left
                elif db <= dc:
                    pick = up
                else:
                    pick = corner
                current[i] = (current[i] + pick) & 0xFF
        elif line[0] != 0:
            raise ValueError(f"unknown PNG filter {line[0]}")
        pixels[y * stride:(y + 1) * stride] = current
        previous = current
    return width, height, bytes(pixels)


def read_ico(path):
    """Return (file bytes, [(width, height, bits, size, offset), ...]) for an ICO file."""
    data = path.read_bytes()
    reserved, kind, count = struct.unpack_from("<HHH", data, 0)
    if (reserved, kind) != (0, 1):
        raise ValueError(f"{path} is not an ICO")
    entries = []
    for index in range(count):
        width, height, _, _, _, bits, size, offset = struct.unpack_from("<BBBBHHII", data, 6 + 16 * index)
        entries.append((width or 256, height or 256, bits, size, offset))
    return data, entries


def decode_ico_frame(data, entry):
    """Return the RGBA bytes of a 32-bit, bottom-up DIB icon frame."""
    width, height, _, _, offset = entry
    header = struct.unpack_from("<IiiHHIIiiII", data, offset)
    if header[0] != 40 or header[1] != width or header[2] != height * 2 or header[4] != 32 or header[5] != 0:
        raise ValueError("unexpected icon frame header")
    stride = width * 4
    frame = data[offset + 40:offset + 40 + stride * height]
    if len(frame) != stride * height:
        raise ValueError("truncated icon frame")
    pixels = bytearray(stride * height)
    for y in range(height):
        row = frame[(height - 1 - y) * stride:(height - y) * stride]
        base = y * stride
        pixels[base:base + stride:4] = row[2::4]
        pixels[base + 1:base + stride:4] = row[1::4]
        pixels[base + 2:base + stride:4] = row[0::4]
        pixels[base + 3:base + stride:4] = row[3::4]
    return bytes(pixels)


class IconAssetTests(unittest.TestCase):
    def test_only_one_svg_master_and_it_lives_under_assets_icon(self):
        found = []
        for directory, subdirectories, files in os.walk(ROOT):
            subdirectories[:] = [name for name in subdirectories if name not in SKIP_DIRS]
            for name in files:
                if name == MASTER_NAME:
                    found.append(Path(directory, name).relative_to(ROOT).as_posix())
        self.assertEqual(found, ["assets/icon/kirby-bowl-emblem.svg"])

    def test_icon_xml_is_well_formed_and_still_wired(self):
        drawable = ET.parse(DRAWABLE).getroot()
        adaptive = ET.parse(ADAPTIVE).getroot()
        self.assertEqual(drawable.tag, "vector")
        self.assertEqual(adaptive.tag, "adaptive-icon")
        self.assertEqual(
            [drawable.get(ANDROID + name) for name in ("width", "height", "viewportWidth", "viewportHeight")],
            ["108dp", "108dp", "100", "100"])
        group = drawable.find("group")
        self.assertIsNotNone(group)
        self.assertEqual(
            [group.get(ANDROID + name) for name in ("scaleX", "scaleY", "translateX", "translateY")],
            ["0.455", "0.455", "-8.0125", "0.0424"])
        self.assertEqual(adaptive.find("foreground").get(ANDROID + "drawable"), "@drawable/course_hole")
        self.assertEqual(adaptive.find("background").get(ANDROID + "drawable"), "@color/course_sky")

    def test_drawable_paths_match_the_svg_master(self):
        expected = []
        keys = ("fill", "stroke", "stroke-width", "stroke-linejoin", "stroke-linecap")
        for group in ET.parse(SVG).getroot().findall(SVG_NS + "g"):
            inherited = {key: group.get(key) for key in keys}
            for shape in group:
                if shape.tag == SVG_NS + "path":
                    style = {key: shape.get(key) if shape.get(key) is not None else inherited[key] for key in keys}
                    expected.append((shape.get("d"), style))
                elif shape.tag == SVG_NS + "ellipse":
                    cx, cy, rx, ry = (float(shape.get(key)) for key in ("cx", "cy", "rx", "ry"))
                    arcs = (f"M{number(cx - rx)} {number(cy)}a{number(rx)} {number(ry)} 0 1 0 {number(2 * rx)} 0"
                            f"a{number(rx)} {number(ry)} 0 1 0 {number(-2 * rx)} 0Z")
                    expected.append((arcs, {key: shape.get(key) for key in keys}))
        paths = ET.parse(DRAWABLE).getroot().find("group").findall("path")
        self.assertTrue(expected)
        self.assertEqual(len(paths), len(expected))
        for path, (path_data, style) in zip(paths, expected):
            self.assertEqual(path.get(ANDROID + "pathData"), path_data)
            fill = style["fill"]
            if fill == "url(#bowlBlue)":
                fill = "#003973"
            stroke = style["stroke"]
            if fill in (None, "none"):
                self.assertIsNone(path.get(ANDROID + "fillColor"))
            else:
                self.assertEqual(path.get(ANDROID + "fillColor"), fill)
            if stroke in (None, "none"):
                self.assertIsNone(path.get(ANDROID + "strokeColor"))
                self.assertIsNone(path.get(ANDROID + "strokeWidth"))
                continue
            self.assertEqual(path.get(ANDROID + "strokeColor"), stroke)
            self.assertEqual(path.get(ANDROID + "strokeWidth"), style["stroke-width"])
            self.assertEqual(path.get(ANDROID + "strokeLineJoin"), style["stroke-linejoin"])
            self.assertEqual(path.get(ANDROID + "strokeLineCap"), style["stroke-linecap"])

    def test_png_is_a_256_square_rgba_image(self):
        width, height, pixels = decode_png(PNG)
        self.assertEqual((width, height), (256, 256))
        alpha = pixels[3::4]
        self.assertTrue(any(alpha), "the icon has no drawn pixels")
        self.assertFalse(all(alpha), "the icon has no transparent background")

    def test_ico_keeps_its_nine_frames_and_matches_the_png(self):
        data, entries = read_ico(ICO)
        self.assertEqual([(width, height, bits) for width, height, bits, _, _ in entries],
                         [(size, size, 32) for size in ICO_SIZES])
        _, _, pixels = decode_png(PNG)
        largest = [entry for entry in entries if entry[0] == 256]
        self.assertEqual(len(largest), 1)
        self.assertEqual(decode_ico_frame(data, largest[0]), pixels)


if __name__ == "__main__":
    unittest.main()

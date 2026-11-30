"""Reference converter: PNG sprite -> GBA 4bpp tiles + 16-color palette.

This is a small, readable *reference*, not the engine's converter (that is the
C++ core/assets library in M1.2). It exists so that:
  * the hand-written M1.1 sample gets its sprite data from a tool instead of
    being typed by hand, and
  * the C++ converter can later be tested against it byte for byte.

Rules (the C++ converter must follow exactly the same ones):
  1. Pixels with alpha < 128 are transparent and use palette index 0.
  2. Every other color is reduced to 5 bits per channel (value >> 3), the
     GBA's 15-bit "BGR555" format.
  3. Palette indices 1..15 are given out in order of first appearance, reading
     the image left to right, top to bottom. More than 15 colors is an error.
  4. The image is cut into 8x8 tiles in reading order (left to right, then the
     next row of tiles). That is the order the GBA expects in "1D" sprite mode.
  5. 4bpp: each pixel is one 4-bit index; two pixels per byte, the LEFT pixel in
     the LOW 4 bits. Bytes are packed into little-endian 32-bit words.

Only the Python standard library is used (PNG = zlib-compressed rows + filters).

Usage:  python tools/png_to_gba_reference.py path/to/sprite.png name
Prints C++ arrays to standard output.
"""

import struct
import sys
import zlib


def read_png_rgba(path):
    """Returns (width, height, rows) where rows[y][x] = (r, g, b, a)."""
    data = open(path, "rb").read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError(f"{path}: not a PNG file")
    pos, idat, width, height, color_type = 8, b"", 0, 0, 0
    while pos < len(data):
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        pos += 12 + length
        if kind == b"IHDR":
            width, height, depth, color_type, _, _, interlace = struct.unpack(">IIBBBBB", body)
            if depth != 8 or color_type not in (2, 6) or interlace != 0:
                raise ValueError(f"{path}: only 8-bit RGB/RGBA, non-interlaced PNGs are supported")
        elif kind == b"IDAT":
            idat += body
    channels = 4 if color_type == 6 else 3
    raw = zlib.decompress(idat)
    stride = width * channels
    rows, previous = [], bytearray(stride)
    for y in range(height):
        start = y * (stride + 1)
        filter_type, line = raw[start], bytearray(raw[start + 1:start + 1 + stride])
        for i in range(stride):  # undo the PNG row filter
            left = line[i - channels] if i >= channels else 0
            up = previous[i]
            up_left = previous[i - channels] if i >= channels else 0
            if filter_type == 1:
                line[i] = (line[i] + left) & 0xFF
            elif filter_type == 2:
                line[i] = (line[i] + up) & 0xFF
            elif filter_type == 3:
                line[i] = (line[i] + (left + up) // 2) & 0xFF
            elif filter_type == 4:
                p = left + up - up_left
                pa, pb, pc = abs(p - left), abs(p - up), abs(p - up_left)
                predictor = left if pa <= pb and pa <= pc else (up if pb <= pc else up_left)
                line[i] = (line[i] + predictor) & 0xFF
        previous = line
        pixels = []
        for x in range(width):
            px = line[x * channels:(x + 1) * channels]
            pixels.append(tuple(px) if channels == 4 else tuple(px) + (255,))
        rows.append(pixels)
    return width, height, rows


def convert(path):
    width, height, rows = read_png_rgba(path)
    if width % 8 or height % 8:
        raise ValueError(f"{path}: size {width}x{height} is not a multiple of 8")
    palette = [0]  # index 0 = transparent (its color value is never shown)
    index_of = {}
    indices = []
    for row in rows:
        out = []
        for r, g, b, a in row:
            if a < 128:
                out.append(0)
                continue
            color = (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10)
            if color not in index_of:
                if len(palette) == 16:
                    raise ValueError(f"{path}: more than 15 colors; 4bpp sprites allow 15 + transparent")
                index_of[color] = len(palette)
                palette.append(color)
            out.append(index_of[color])
        indices.append(out)
    words = []
    for tile_y in range(0, height, 8):
        for tile_x in range(0, width, 8):
            for y in range(tile_y, tile_y + 8):
                word = 0
                for i in range(8):
                    word |= indices[y][tile_x + i] << (4 * i)  # left pixel = lowest bits
                words.append(word)
    return width, height, palette, words


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        sys.exit(1)
    path, name = sys.argv[1], sys.argv[2]
    width, height, palette, words = convert(path)
    print(f"// {name}: {width}x{height} pixels = {len(words) // 8} tiles, {len(palette) - 1} colors")
    print(f"const gbe::u16 {name}_palette[16] = {{")
    padded = palette + [0] * (16 - len(palette))
    for i in range(0, 16, 8):
        print("    " + ", ".join(f"0x{c:04X}" for c in padded[i:i + 8]) + ",")
    print("};")
    print(f"const gbe::u32 {name}_tiles[{len(words)}] = {{")
    for t in range(0, len(words), 8):
        print("    " + ", ".join(f"0x{w:08X}" for w in words[t:t + 8]) + f",  // tile {t // 8}")
    print("};")


if __name__ == "__main__":
    main()

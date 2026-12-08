"""Shared emulator helpers for tests: run a ROM in mGBA, stop it, read its memory.

How it works:
  1. mGBA is started with its GDB server (-g, port 2345).
  2. arm-none-eabi-gdb connects, sets a breakpoint on gbe::wait_for_vblank and
     lets the game run until the Nth call, i.e. the start of frame N.
     Optionally it also "presses buttons" by changing the argument of
     gbe::input::update (see _run_to_frame_with_buttons).
  3. GDB dumps palette RAM, sprite VRAM, OAM and DISPCNT into files.
  4. mGBA is closed.

compose_sprite_frame() then turns that memory back into a 240x160 picture.
mGBA 0.10.3 has no command-line screenshot option, so this picture is NOT a
screenshot: it is reconstructed from the emulator's memory by our own small
renderer. It only understands what M1.2 games use (mode 0, no backgrounds,
regular 4bpp sprites, 1D mapping) and stops with an error on anything else
instead of guessing.

Only the Python standard library is used. Tool paths can be overridden with the
MGBA and GBA_GDB environment variables.
"""

import os
import re
import struct
import subprocess
import tempfile
import time
import zlib

MGBA = os.environ.get("MGBA", r"C:\Program Files\mGBA\mGBA.exe")
GDB = os.environ.get("GBA_GDB", r"C:\devkitPro\devkitARM\bin\arm-none-eabi-gdb.exe")
GDB_PORT = 2345

SCREEN_W, SCREEN_H = 240, 160

# GBA memory regions we read (start address, size in bytes).
REGIONS = {
    "palette": (0x05000000, 0x400),   # 256 background colors + 256 sprite colors
    "obj_vram": (0x06010000, 0x8000),  # sprite tiles (charblocks 4 and 5)
    "oam": (0x07000000, 0x400),        # 128 sprite entries of 8 bytes
}


class ProbeError(Exception):
    pass


def tools_missing():
    """Returns the list of required tools that are not installed."""
    return [path for path in (MGBA, GDB) if not os.path.exists(path)]


def _wait_for_port(port, seconds):
    # Only look at the port (netstat): mGBA serves a single GDB connection, so a
    # test connection would use it up and leave GDB without an answer.
    pattern = re.compile(rf"TCP\s+\S+:{port}\s+\S+\s+LISTENING")
    deadline = time.time() + seconds
    while time.time() < deadline:
        listing = subprocess.run(["netstat", "-ano", "-p", "TCP"], capture_output=True, text=True).stdout
        if pattern.search(listing):
            return True
        time.sleep(0.25)
    return False


def _port_in_use(port):
    return _wait_for_port(port, 0)


KEYINPUT_NONE = 0x03FF  # all 10 buttons released (the register is active-low)
KEY_BITS = {"A": 0, "B": 1, "Select": 2, "Start": 3, "Right": 4, "Left": 5, "Up": 6, "Down": 7, "R": 8, "L": 9}


def keyinput_with(*buttons):
    """The KEYINPUT value the hardware reports while `buttons` are held."""
    value = KEYINPUT_NONE
    for name in buttons:
        value &= ~(1 << KEY_BITS[name])
    return value


_INPUT_UPDATE = "'gbe::input::update(unsigned short)'"
_WAIT_FOR_VBLANK = "'gbe::wait_for_vblank()'"


def _run_to_frame_with_buttons(frame, schedule):
    # Pressing buttons from a test: mGBA ignores GDB writes to KEYINPUT, so we
    # stop at the start of every gbe::input::update(u16 keyinput) call and put
    # our own value into r0, the register that carries its argument (ARM calling
    # convention). The game reads the hardware normally; the engine has no test
    # code. Calls are counted from 1; calls outside the schedule keep the real
    # value (nothing pressed, since nobody touches the emulator window).
    #
    # "*'name(args)'" breaks on the very first instruction. A plain
    # "break gbe::input::update" lets GDB guess where the function's set-up ends;
    # without debug info it guessed wrong and stopped after r0 was already used.
    # A loop is used instead of breakpoint "commands": GDB ran those only for the
    # first hit when they ended with "continue".
    lines = [
        "set $gbe_input_calls = 0",
        "set $gbe_frames = 0",
        f"break *{_INPUT_UPDATE}",
        f"break *{_WAIT_FOR_VBLANK}",
        f"while $gbe_frames < {frame}",
        "continue",
        f"if $pc == (unsigned)&{_INPUT_UPDATE}",
        "set $gbe_input_calls = $gbe_input_calls + 1",
    ]
    for first, last, keyinput in schedule:
        lines += [f"if $gbe_input_calls >= {first} && $gbe_input_calls <= {last}",
                  f"set $r0 = 0x{keyinput:04x}", "end"]
    lines += ["else", "set $gbe_frames = $gbe_frames + 1", "end", "end",
              'printf "INPUT_CALLS=%d\\n", $gbe_input_calls']
    return lines


def run_and_dump(rom, elf, frame, buttons=None):
    """Runs `rom` until the start of frame `frame` (>= 1) and returns its memory.

    Frame 1 is the first call of gbe::wait_for_vblank, right after the scene
    was loaded. `buttons` is an optional list of (first_call, last_call,
    keyinput) entries: during those calls of gbe::input::update the game sees
    `keyinput` (see keyinput_with). Call k happens just before frame k starts.
    Returns a dict with bytes for each REGIONS key plus "dispcnt" (int).
    Raises ProbeError with the GDB output when something goes wrong.
    """
    if frame < 1:
        raise ProbeError("frame must be 1 or more")
    for path in (rom, elf):
        if not os.path.exists(path):
            raise ProbeError(f"missing {path}")
    if _port_in_use(GDB_PORT):
        raise ProbeError(f"port {GDB_PORT} is already in use (is another mGBA still open?)")

    with tempfile.TemporaryDirectory(prefix="gbe_probe_") as work:
        work_gdb = work.replace("\\", "/")
        lines = [
            "set pagination off",
            "set confirm off",
            f"target remote 127.0.0.1:{GDB_PORT}",
        ]
        if buttons:
            lines += _run_to_frame_with_buttons(frame, buttons)
        else:
            lines.append("break gbe::wait_for_vblank")
            if frame > 1:
                lines.append(f"ignore 1 {frame - 1}")
            lines.append("continue")
        for name, (start, size) in REGIONS.items():
            lines.append(f"dump binary memory {work_gdb}/{name}.bin 0x{start:08x} 0x{start + size:08x}")
        lines += [
            'printf "DISPCNT=0x%04x\\n", *(unsigned short*)0x04000000',
            "disconnect",
        ]
        script = os.path.join(work, "probe.gdb")
        with open(script, "w", encoding="utf-8", newline="\n") as f:
            f.write("\n".join(lines) + "\n")

        emulator = subprocess.Popen([MGBA, "-g", rom])
        try:
            if not _wait_for_port(GDB_PORT, 20):
                raise ProbeError(f"mGBA's GDB server did not start on port {GDB_PORT}")
            result = subprocess.run([GDB, "-batch", "-x", script, elf],
                                    capture_output=True, text=True, timeout=120)
        finally:
            emulator.kill()
            emulator.wait()

        output = result.stdout + result.stderr
        match = re.search(r"DISPCNT=0x([0-9a-fA-F]+)", output)
        dump = {}
        for name in REGIONS:
            path = os.path.join(work, f"{name}.bin")
            if not os.path.exists(path):
                raise ProbeError(f"GDB did not dump {name}\n--- GDB output ---\n{output}")
            with open(path, "rb") as f:
                dump[name] = f.read()
        if not match:
            raise ProbeError(f"GDB did not print DISPCNT\n--- GDB output ---\n{output}")
        dump["dispcnt"] = int(match.group(1), 16)
        if buttons:
            # The game reads the buttons once per frame, so frame N follows call N.
            calls = re.search(r"INPUT_CALLS=(\d+)", output)
            if not calls or int(calls.group(1)) != frame:
                raise ProbeError(f"expected {frame} calls of gbe::input::update before frame {frame}"
                                 f"\n--- GDB output ---\n{output}")
        return dump


def oam_entry(dump, index):
    """Returns (attr0, attr1, attr2) of OAM entry `index`."""
    return struct.unpack_from("<HHH", dump["oam"], index * 8)


def sprite_position(dump, index):
    """Returns the (x, y) screen position stored in OAM entry `index`."""
    attr0, attr1, _ = oam_entry(dump, index)
    x, y = attr1 & 0x1FF, attr0 & 0xFF
    # The hardware wraps: X is 9 bits, Y is 8 bits.
    return (x - 512 if x >= SCREEN_W else x, y - 256 if y >= SCREEN_H else y)


def sprite_tile(dump, index):
    """Returns the first-tile index (attr2 bits 0-9) of OAM entry `index`."""
    return oam_entry(dump, index)[2] & 0x3FF


# Sprite sizes in pixels, indexed by [shape][size] (shape 0 square, 1 wide, 2 tall).
_OBJ_SIZES = (
    ((8, 8), (16, 16), (32, 32), (64, 64)),
    ((16, 8), (32, 8), (32, 16), (64, 32)),
    ((8, 16), (8, 32), (16, 32), (32, 64)),
)


def _rgb(color):
    # BGR555 -> 8 bits per channel; the top bits are repeated so 31 becomes 255.
    def expand(c):
        return (c << 3) | (c >> 2)
    return (expand(color & 31), expand((color >> 5) & 31), expand((color >> 10) & 31))


def compose_sprite_frame(dump):
    """Rebuilds the visible frame from memory. Returns rows of (r, g, b) tuples."""
    dispcnt = dump["dispcnt"]
    if dispcnt & 0x0080:
        raise ProbeError("forced blank is on: the screen would be white")
    if dispcnt & 0x7:
        raise ProbeError(f"video mode {dispcnt & 7} is not supported by the test renderer")
    if dispcnt & 0x0F00:
        raise ProbeError("background layers are on; the test renderer only draws sprites")
    if dispcnt & 0xE000:
        raise ProbeError("windows are on; the test renderer does not support them")

    palette = struct.unpack("<512H", dump["palette"])
    backdrop = _rgb(palette[0])
    frame = [[backdrop] * SCREEN_W for _ in range(SCREEN_H)]
    if not dispcnt & 0x1000:
        return frame  # sprite layer off
    if not dispcnt & 0x0040:
        raise ProbeError("2D sprite tile mapping is not supported by the test renderer")

    # Lower OAM index wins when sprites overlap, so draw from 127 down to 0.
    # (All M1.2 sprites are on the same layer; priority between sprites and
    # backgrounds does not matter because there are no backgrounds.)
    for index in range(127, -1, -1):
        attr0, attr1, attr2 = oam_entry(dump, index)
        affine, hidden = attr0 & 0x0100, attr0 & 0x0200
        if not affine and hidden:
            continue
        if affine:
            raise ProbeError(f"sprite {index}: affine sprites are not supported by the test renderer")
        if attr0 & 0x2000:
            raise ProbeError(f"sprite {index}: 8bpp sprites are not supported by the test renderer")
        if attr0 & 0x1C00:
            raise ProbeError(f"sprite {index}: blend/window/mosaic modes are not supported by the test renderer")
        shape, size = attr0 >> 14, attr1 >> 14
        if shape == 3:
            raise ProbeError(f"sprite {index}: invalid shape 3")
        width, height = _OBJ_SIZES[shape][size]
        x0, y0 = sprite_position(dump, index)
        hflip, vflip = attr1 & 0x1000, attr1 & 0x2000
        first_tile, bank = attr2 & 0x3FF, attr2 >> 12
        tiles_per_row = width // 8
        for sy in range(height):
            y = y0 + sy
            if not 0 <= y < SCREEN_H:
                continue
            ty = height - 1 - sy if vflip else sy
            for sx in range(width):
                x = x0 + sx
                if not 0 <= x < SCREEN_W:
                    continue
                tx = width - 1 - sx if hflip else sx
                tile = first_tile + (ty // 8) * tiles_per_row + tx // 8
                offset = (tile % 1024) * 32 + (ty % 8) * 4 + (tx % 8) // 2
                byte = dump["obj_vram"][offset % len(dump["obj_vram"])]
                pixel = (byte >> 4) if tx & 1 else (byte & 0xF)  # left pixel = low nibble
                if pixel:
                    frame[y][x] = _rgb(palette[256 + bank * 16 + pixel])
    return frame


def write_png(path, rows):
    """Writes rows of (r, g, b) tuples as an 8-bit RGB PNG."""
    height, width = len(rows), len(rows[0])
    raw = b"".join(b"\x00" + bytes(c for px in row for c in px) for row in rows)

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    data = (b"\x89PNG\r\n\x1a\n"
            + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw, 9))
            + chunk(b"IEND", b""))
    with open(path, "wb") as f:
        f.write(data)


def read_png_rgb(path):
    """Reads a PNG as rows of (r, g, b) tuples (alpha, if present, is dropped)."""
    import sys
    tools = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools")
    sys.path.insert(0, os.path.abspath(tools))
    try:
        from png_to_gba_reference import read_png_rgba
    finally:
        sys.path.pop(0)
    _, _, rows = read_png_rgba(path)
    return [[px[:3] for px in row] for row in rows]


def compare_frames(actual, expected):
    """Returns None when equal, else a short description of the first difference."""
    if len(actual) != len(expected) or len(actual[0]) != len(expected[0]):
        return (f"size differs: got {len(actual[0])}x{len(actual)}, "
                f"expected {len(expected[0])}x{len(expected)}")
    different = [(x, y) for y in range(len(actual)) for x in range(len(actual[0]))
                 if actual[y][x] != expected[y][x]]
    if not different:
        return None
    x, y = different[0]
    return (f"{len(different)} pixels differ; first at ({x}, {y}): "
            f"got {actual[y][x]}, expected {expected[y][x]}")

"""Emulator test for hello_sprite: is sprite 0 in the real OAM where the scene says?

Starts mGBA with its GDB server, lets the game run until the scene has loaded
(first call of gbe::wait_for_vblank), reads OAM and DISPCNT through GDB, compares
them with the expected values and closes mGBA. Opens an mGBA window for ~2 s.

Usage (from samples/hello_sprite, after `make`):
    python tests/check_oam.py
Exit code 0 = pass, 1 = fail. Paths can be overridden with MGBA and GBA_GDB.
"""

import os
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
SAMPLE = os.path.dirname(HERE)
MGBA = os.environ.get("MGBA", r"C:\Program Files\mGBA\mGBA.exe")
GDB = os.environ.get("GBA_GDB", r"C:\devkitPro\devkitARM\bin\arm-none-eabi-gdb.exe")
ROM = os.path.join(SAMPLE, "hello_sprite.gba")
ELF = os.path.join(SAMPLE, "build", "hello_sprite.elf")

EXPECTED = {
    "OAM0 attr0": 0x003C,  # Y = 60, shape square, visible
    "OAM0 attr1": 0x4064,  # X = 100, size 1 (16x16)
    "OAM0 attr2": 0x0400,  # tile 0, priority 1, palette bank 0
    "OAM1 attr0": 0x0200,  # unused entries are hidden
    "DISPCNT": 0x1040,     # mode 0, sprites on, 1D tile mapping, forced blank off
}


def wait_for_port(port, seconds):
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


def main():
    for path in (MGBA, GDB, ROM, ELF):
        if not os.path.exists(path):
            print(f"FAIL: missing {path}")
            return 1

    emulator = subprocess.Popen([MGBA, "-g", ROM])
    try:
        if not wait_for_port(2345, 20):
            print("FAIL: mGBA's GDB server did not start on port 2345")
            return 1
        result = subprocess.run(
            [GDB, "-batch", "-x", os.path.join(HERE, "check_oam.gdb"), ELF],
            capture_output=True, text=True, timeout=60)
    finally:
        emulator.kill()

    output = result.stdout + result.stderr
    found = {}
    for name, value in re.findall(r"(OAM\d attr\d|DISPCNT)=0x([0-9a-fA-F]+)", output):
        found[name] = int(value, 16)

    failures = 0
    for name, want in EXPECTED.items():
        got = found.get(name)
        ok = got == want
        failures += not ok
        shown = "missing" if got is None else f"0x{got:04x}"
        print(f"{'ok  ' if ok else 'FAIL'} {name}: expected 0x{want:04x}, got {shown}")
    if failures:
        print("--- GDB output ---\n" + output)
        return 1
    print("PASS: sprite 0 at (100, 60), other sprites hidden, display configured")
    return 0


if __name__ == "__main__":
    sys.exit(main())

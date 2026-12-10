"""End-to-end test of the M1.2 pipeline, using only the `gbe` command line.

Case "new_project" (in a temporary folder outside the repository):
    gbe new -> gbe import robot.png -> gbe add-sprite Player at (100, 60)
    -> gbe generate twice (the second run must not change anything) -> gbe build
    -> run the ROM in mGBA and check the start of frame FRAME.
Case "hello_sprite": builds samples/hello_sprite with plain `make` (no gbe)
    and checks it the same way.
Case "move_sprite": gbe build samples/move_sprite, then presses Right through
    GDB (see gba_probe.run_and_dump) and checks that the PlayerController script
    moved the robot exactly 1.5 px per frame, the same way in two runs.
Case "anim_sprite": gbe build samples/anim_sprite; SpriteAnimator (hold=2) flips the
    sheet; OAM tile index flips 0 <-> 4; two runs match.

The emulator check reads OAM through GDB (sprite 0 must be at (100, 60)) and
rebuilds the frame from palette/VRAM/OAM memory (see tests/emulator/gba_probe.py:
this is a reconstruction from emulator memory, not an mGBA screenshot) and
compares it pixel for pixel with a reference PNG.

Usage (from the repository root, after building the host tools):
    python tests/integration/test_pipeline.py            # run all cases
    python tests/integration/test_pipeline.py --update   # rewrite the reference PNGs
    python tests/integration/test_pipeline.py --keep     # keep the temp project
Exit code 0 = pass, 1 = fail, 2 = a required tool is missing.
Overrides: GBE_EXE, MGBA, GBA_GDB, GBE_DEVKITPRO_ROOT.
"""

import argparse
import hashlib
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(REPO, "tests", "emulator"))
import gba_probe  # noqa: E402

GBE = os.environ.get("GBE_EXE", os.path.join(REPO, "build", "host", "bin", "Release", "gbe.exe"))
DEVKITPRO = os.environ.get("GBE_DEVKITPRO_ROOT", r"C:\devkitPro")
BASH = os.path.join(DEVKITPRO, "msys2", "usr", "bin", "bash.exe")
ROBOT_PNG = os.path.join(REPO, "samples", "hello_sprite", "assets", "robot.png")
SAMPLE = os.path.join(REPO, "samples", "hello_sprite")
MOVE_SAMPLE = os.path.join(REPO, "samples", "move_sprite")
ANIM_SAMPLE = os.path.join(REPO, "samples", "anim_sprite")
SCROLL_SAMPLE = os.path.join(REPO, "samples", "scroll_camera")
BUMP_SAMPLE = os.path.join(REPO, "samples", "bump_walls")
FRAME = 10
EXPECTED_POSITION = (100, 60)


class Failure(Exception):
    pass


def run(cmd, cwd=None):
    result = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
    if result.returncode != 0:
        raise Failure(f"command failed ({result.returncode}): {' '.join(cmd)}\n{result.stdout}{result.stderr}")
    return result.stdout + result.stderr


def tree_hash(folder):
    """SHA-256 over every file name and file content below `folder`."""
    digest = hashlib.sha256()
    for root, dirs, files in os.walk(folder):
        dirs.sort()
        for name in sorted(files):
            path = os.path.join(root, name)
            digest.update(os.path.relpath(path, folder).replace("\\", "/").encode() + b"\0")
            with open(path, "rb") as f:
                digest.update(hashlib.sha256(f.read()).digest())
    return digest.hexdigest()


def file_hash(path):
    with open(path, "rb") as f:
        return hashlib.sha256(f.read()).hexdigest()


def check_emulator(rom, elf, reference, update, log):
    dump = gba_probe.run_and_dump(rom, elf, FRAME)
    position = gba_probe.sprite_position(dump, 0)
    if position != EXPECTED_POSITION:
        raise Failure(f"OAM entry 0 is at {position}, expected {EXPECTED_POSITION}")
    log(f"ok   frame {FRAME}: OAM entry 0 at {position}")
    if gba_probe.oam_entry(dump, 1)[0] & 0x0300 != 0x0200:
        raise Failure("OAM entry 1 should be hidden")
    log("ok   unused OAM entries are hidden")

    frame = gba_probe.compose_sprite_frame(dump)
    if update:
        os.makedirs(os.path.dirname(reference), exist_ok=True)
        gba_probe.write_png(reference, frame)
        log(f"note reference written: {os.path.relpath(reference, REPO)} (look at it before committing!)")
        return
    if not os.path.exists(reference):
        raise Failure(f"reference image missing: {reference} (run with --update once)")
    difference = gba_probe.compare_frames(frame, gba_probe.read_png_rgb(reference))
    if difference:
        actual = os.path.splitext(reference)[0] + ".actual.png"
        gba_probe.write_png(actual, frame)
        raise Failure(f"frame differs from {os.path.relpath(reference, REPO)}: {difference} "
                      f"(actual frame saved as {actual})")
    log(f"ok   reconstructed frame matches {os.path.relpath(reference, REPO)}")


def case_new_project(update, keep, log):
    work = tempfile.mkdtemp(prefix="gbe_pipeline_")
    try:
        project = os.path.join(work, "PipeTest")
        run([GBE, "new", project])
        run([GBE, "import", project, ROBOT_PNG])
        run([GBE, "add-sprite", project, "--name", "Player", "--sprite", "robot",
             "--x", str(EXPECTED_POSITION[0]), "--y", str(EXPECTED_POSITION[1])])
        log("ok   gbe new / import / add-sprite")

        # A user file in scripts/ must survive generation and building untouched.
        user_file = os.path.join(project, "scripts", "notes.txt")
        with open(user_file, "w", encoding="utf-8", newline="\n") as f:
            f.write("my own notes\n")
        user_hash = file_hash(user_file)

        generated = os.path.join(project, "generated")
        run([GBE, "generate", project])
        first = tree_hash(generated)
        run([GBE, "generate", project])
        if tree_hash(generated) != first:
            raise Failure("generating again changed generated/")
        log("ok   generating twice gives identical generated/ (SHA-256)")

        run([GBE, "build", project])
        rom = os.path.join(project, "pipetest.gba")
        elf = os.path.join(project, "build", "pipetest.elf")
        if not os.path.exists(rom):
            raise Failure(f"gbe build did not produce {rom}")
        log(f"ok   gbe build -> pipetest.gba ({os.path.getsize(rom)} bytes)")
        if file_hash(user_file) != user_hash:
            raise Failure("scripts/notes.txt changed")
        log("ok   scripts/notes.txt unchanged")

        check_emulator(rom, elf, os.path.join(HERE, "expected", "new_project_frame10.png"), update, log)
    finally:
        if keep:
            log(f"note project kept in {work}")
        else:
            shutil.rmtree(work, ignore_errors=True)


def case_hello_sprite(update, keep, log):
    sample = SAMPLE.replace("\\", "/")
    msys_path = "/" + sample[0].lower() + sample[2:]
    run([BASH, "-lc", f'cd "{msys_path}" && make'])
    log("ok   plain make in samples/hello_sprite")
    check_emulator(os.path.join(SAMPLE, "hello_sprite.gba"), os.path.join(SAMPLE, "build", "hello_sprite.elf"),
                   os.path.join(SAMPLE, "tests", "expected_frame10.png"), update, log)


def case_move_sprite(update, keep, log):
    # The PlayerController script moves the robot speed = 1.5 px per frame while
    # Right is held. Right is held during input calls 1-30; frame N shows the
    # sprite table prepared by call N-1 (it is copied to OAM in VBlank).
    run([GBE, "build", MOVE_SAMPLE])
    log("ok   gbe build samples/move_sprite")
    rom = os.path.join(MOVE_SAMPLE, "move_sprite.gba")
    elf = os.path.join(MOVE_SAMPLE, "build", "move_sprite.elf")
    right = [(1, 30, gba_probe.keyinput_with("Right"))]

    # 3 frames x 1.5 = 4.5 px; whole pixels are rounded down, so 104.
    early = gba_probe.sprite_position(gba_probe.run_and_dump(rom, elf, 4, right), 0)
    if early != (104, 60):
        raise Failure(f"frame 4: OAM entry 0 is at {early}, expected (104, 60)")
    log(f"ok   frame 4 (3 frames of Right at 1.5): OAM entry 0 at {early}")

    oams = []
    for attempt in (1, 2):
        dump = gba_probe.run_and_dump(rom, elf, 40, right)
        position = gba_probe.sprite_position(dump, 0)
        if position != (145, 60):
            raise Failure(f"run {attempt}, frame 40: OAM entry 0 is at {position}, expected (145, 60)")
        oams.append(dump["oam"])
    log("ok   frame 40 (30 frames of Right at 1.5, then released): OAM entry 0 at (145, 60)")
    if oams[0] != oams[1]:
        raise Failure("two runs with the same buttons gave different OAM contents")
    log("ok   two runs with the same buttons give identical OAM (1 KiB)")


def case_scroll_camera(update, keep, log):
    # CameraFollow centers the player (~112, 72 on screen). After 30 frames of
    # Right at speed 1.5, world x is 145 but OAM stays at 112 because the camera
    # moved with the player.
    run([GBE, "build", SCROLL_SAMPLE])
    log("ok   gbe build samples/scroll_camera")
    rom = os.path.join(SCROLL_SAMPLE, "scroll_camera.gba")
    elf = os.path.join(SCROLL_SAMPLE, "build", "scroll_camera.elf")
    right = [(1, 40, gba_probe.keyinput_with("Right"))]

    early = gba_probe.sprite_position(gba_probe.run_and_dump(rom, elf, 2, right), 0)
    if early != (112, 72):
        raise Failure(f"frame 2: OAM entry 0 is at {early}, expected (112, 72) (camera centered)")
    log(f"ok   frame 2: OAM entry 0 at {early} (camera already following)")

    oams = []
    for attempt in (1, 2):
        dump = gba_probe.run_and_dump(rom, elf, 40, right)
        position = gba_probe.sprite_position(dump, 0)
        if position != (112, 72):
            raise Failure(f"run {attempt}, frame 40: OAM entry 0 is at {position}, expected (112, 72)")
        oams.append(dump["oam"])
    log("ok   frame 40 (30 frames of Right): OAM entry 0 still at (112, 72) — camera scrolled")
    if oams[0] != oams[1]:
        raise Failure("two scroll_camera runs gave different OAM contents")
    log("ok   two runs give identical OAM (1 KiB)")


def case_export_source(update, keep, log):
    # Self-contained export of move_sprite: no monorepo runtime path; make works
    # with only DEVKITARM; ROM OAM matches the in-repo sample after Right held.
    export_dir = tempfile.mkdtemp(prefix="gbe_export_")
    try:
        run([GBE, "export", MOVE_SAMPLE, export_dir])
        log("ok   gbe export samples/move_sprite -> temp folder")
        makefile = open(os.path.join(export_dir, "Makefile"), encoding="utf-8").read()
        if "GBE_RUNTIME ?= runtime" not in makefile:
            raise Failure("exported Makefile does not use local runtime/")
        if "../../runtime" in makefile:
            raise Failure("exported Makefile still points at ../../runtime")
        if not os.path.isfile(os.path.join(export_dir, "runtime", "include", "gbe", "core.hpp")):
            raise Failure("exported runtime/include/gbe/core.hpp missing")
        if not os.path.isfile(os.path.join(export_dir, "scripts", "player_controller.cpp")):
            raise Failure("exported scripts/player_controller.cpp missing")

        # Build with make only (no gbe) — the export already has generated/.
        msys_dir = export_dir
        if len(msys_dir) >= 2 and msys_dir[1] == ":":
            msys_dir = "/" + msys_dir[0].lower() + msys_dir[2:].replace("\\", "/")
        completed = subprocess.run(
            [BASH, "-lc", f"cd '{msys_dir}' && make"],
            capture_output=True, text=True, encoding="utf-8", errors="replace")
        if completed.returncode != 0:
            raise Failure(f"make in export folder failed:\n{completed.stdout}\n{completed.stderr}")
        log("ok   make in export folder (DEVKITARM only)")

        rom = os.path.join(export_dir, "move_sprite.gba")
        elf = os.path.join(export_dir, "build", "move_sprite.elf")
        if not os.path.isfile(rom):
            raise Failure("exported make did not produce move_sprite.gba")
        # Same schedule as case_move_sprite: Right on input calls 1-30.
        right = [(1, 30, gba_probe.keyinput_with("Right"))]
        position = gba_probe.sprite_position(gba_probe.run_and_dump(rom, elf, 40, right), 0)
        if position != (145, 60):
            raise Failure(f"exported ROM frame 40: OAM at {position}, expected (145, 60)")
        log("ok   exported ROM: frame 40 OAM (145, 60) after Right — matches move_sprite")
    finally:
        if not keep:
            shutil.rmtree(export_dir, ignore_errors=True)
        else:
            log(f"kept export folder: {export_dir}")


def case_bump_walls(update, keep, log):
    # Player at (40, 72) walks Right into a static wall column at x=100.
    # Both are 16×16; exclusive edges stop the player at x=84. Wall OAM stays put.
    run([GBE, "build", BUMP_SAMPLE])
    log("ok   gbe build samples/bump_walls")
    rom = os.path.join(BUMP_SAMPLE, "bump_walls.gba")
    elf = os.path.join(BUMP_SAMPLE, "build", "bump_walls.elf")
    right = [(1, 80, gba_probe.keyinput_with("Right"))]

    oams = []
    for attempt in (1, 2):
        dump = gba_probe.run_and_dump(rom, elf, 50, right)
        player = gba_probe.sprite_position(dump, 0)
        wall = gba_probe.sprite_position(dump, 1)
        if player != (84, 72):
            raise Failure(f"run {attempt}, frame 50: Player OAM at {player}, expected (84, 72) (stopped by wall)")
        if wall != (100, 48):
            raise Failure(f"run {attempt}, frame 50: WallA OAM at {wall}, expected (100, 48) (static)")
        oams.append(dump["oam"])
    log("ok   frame 50: Player at (84, 72), WallA still at (100, 48)")
    if oams[0] != oams[1]:
        raise Failure("two bump_walls runs gave different OAM contents")
    log("ok   two runs give identical OAM (1 KiB)")


def case_anim_sprite(update, keep, log):
    # SpriteAnimator with hold=2 flips the 16x16 sheet (tile 0 <-> tile 4). Use the
    # input-breakpoint path (same as move_sprite) so timing matches the documented
    # "call k before frame k" probe; a plain wait_for_vblank break is not reliable
    # here for OAM contents.
    run([GBE, "build", ANIM_SAMPLE])
    log("ok   gbe build samples/anim_sprite")
    rom = os.path.join(ANIM_SAMPLE, "anim_sprite.gba")
    elf = os.path.join(ANIM_SAMPLE, "build", "anim_sprite.elf")
    none = [(1, 200, gba_probe.keyinput_with())]

    early = gba_probe.sprite_tile(gba_probe.run_and_dump(rom, elf, 2, none), 0)
    if early != 0:
        raise Failure(f"frame 2: OAM entry 0 tile is {early}, expected 0 (sheet frame 0)")
    log(f"ok   frame 2: OAM tile {early} (sheet frame 0)")

    mid = gba_probe.sprite_tile(gba_probe.run_and_dump(rom, elf, 3, none), 0)
    if mid != 4:
        raise Failure(f"frame 3: OAM entry 0 tile is {mid}, expected 4 (sheet frame 1)")
    log(f"ok   frame 3: OAM tile {mid} (sheet frame 1 after hold=2)")

    oams = []
    for attempt in (1, 2):
        dump = gba_probe.run_and_dump(rom, elf, 5, none)
        tile = gba_probe.sprite_tile(dump, 0)
        if tile != 0:
            raise Failure(f"run {attempt}, frame 5: OAM tile is {tile}, expected 0 (flipped back)")
        oams.append(dump["oam"])
    log("ok   frame 5: OAM tile 0 again (flipped back to sheet frame 0)")
    if oams[0] != oams[1]:
        raise Failure("two anim_sprite runs gave different OAM contents")
    log("ok   two runs give identical OAM (1 KiB)")


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--update", action="store_true", help="rewrite the reference PNGs")
    parser.add_argument("--keep", action="store_true", help="keep the temporary project folder")
    options = parser.parse_args()

    missing = [p for p in (GBE, BASH, ROBOT_PNG) if not os.path.exists(p)] + gba_probe.tools_missing()
    if missing:
        print("SKIP: missing " + ", ".join(missing))
        return 2

    failed = 0
    cases = (("new_project", case_new_project), ("hello_sprite", case_hello_sprite),
             ("move_sprite", case_move_sprite), ("anim_sprite", case_anim_sprite),
             ("scroll_camera", case_scroll_camera), ("bump_walls", case_bump_walls),
             ("export_source", case_export_source))
    for name, case in cases:
        print(f"--- {name}")
        try:
            case(options.update, options.keep, print)
            print(f"PASS {name}")
        except (Failure, gba_probe.ProbeError) as error:
            print(f"FAIL {name}: {error}")
            failed += 1
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())

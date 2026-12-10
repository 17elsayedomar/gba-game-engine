# Testing

## Status labels (use these exact words everywhere)
| Label | Meaning |
|---|---|
| Implemented, untested | Code exists; nothing has checked it |
| Automatically tested | Passing automated tests exist and were run |
| Manually tested | A person followed written steps and saw the expected result |
| Emulator verified | Verified running as a ROM in mGBA (automated or manual) |
| Real-hardware verified | Verified on a physical GBA (flash cart) |

Never report a result that was not actually observed.

## Test layers (planned)
| Layer | What | Tool | Runs where |
|---|---|---|---|
| Unit | model, serialization, math, collision, sorting | doctest | host (PC) |
| Runtime-on-host | pure-logic runtime modules compiled for PC | doctest | host |
| Asset conversion | PNG → exact expected tile/palette bytes | doctest + fixture PNGs | host |
| Golden codegen | generated files vs checked-in expected files | doctest; diff on failure | host |
| Determinism | generate twice / in two folders → identical hashes | CLI test | host |
| Build | sample projects build with devkitARM; IWRAM/EWRAM/ROM sizes from map file | CLI + make | host |
| Emulator | run ROM N frames; read OAM/VRAM/RAM; compare frames rebuilt from memory | mGBA GDB server + `tests/emulator/gba_probe.py` | host |
| Editor | command layer (undo/redo, edits) headless; UI smoke tests manually | doctest + manual checklist | host |
| Performance | cycles per system per frame via hardware timers | runtime profiler module + mGBA | emulator |
| Multiplayer | two/four linked mGBA instances; state-hash comparison | mGBA local link | emulator |
| Hardware | sample ROMs on a real GBA | flash cart (if Omar has one) | GBA |

Every sample project in `samples/` doubles as a regression test.

## Commands

```powershell
# Editor-framework prototypes: shared core tests (doctest)
cmake --build build/prototypes --config Release --target proto_core_tests
build\prototypes\proto_core\Release\proto_core_tests.exe

# Editor-framework prototypes: performance measurements (about 5 minutes)
powershell -ExecutionPolicy Bypass -File prototypes\tools\measure.ps1

# M1.0: build the devkitPro GBA template (copy it somewhere first)
C:\devkitPro\msys2\usr\bin\bash.exe -lc 'cd "/c/path/to/copy" && make'

# M1.1: build the hello_sprite sample, then read its OAM from a running mGBA
C:\devkitPro\msys2\usr\bin\bash.exe -lc 'cd "/c/Users/13135/Documents/gba-game-engine/samples/hello_sprite" && make'
python samples\hello_sprite\tests\check_oam.py

# M1.2/M1.3: build the host tools (gbe.exe, gbe_editor.exe) and all tests. Use the full
# CMake path: devkitPro's MSYS2 is first on PATH and its cmake cannot build MSVC projects.
# The -DCMAKE_PREFIX_PATH=... part belongs to the first command (it is not a command by
# itself): it tells CMake where Qt is. Without it the editor is skipped (CLI still builds).
# Only needed once per build folder; CMake remembers it.
& "C:\Program Files\CMake\bin\cmake.exe" -S . -B build/host -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64
& "C:\Program Files\CMake\bin\cmake.exe" --build build/host --config Release
# Start the editor (optionally with a project file; otherwise it reopens the last one)
build\host\bin\Release\gbe_editor.exe
build\host\bin\Release\gbe_editor.exe C:\path\to\MyGame\MyGame.gbeproj --log editor.log
# Run everything (unit tests + emulator pipeline test; mGBA windows open briefly)
& "C:\Program Files\CMake\bin\ctest.exe" --test-dir build/host -C Release --output-on-failure
# Or separately
build\host\bin\Release\gbe_tests.exe                  # unit, golden, determinism
python tests\integration\test_pipeline.py             # CLI end to end + emulator
python tests\integration\test_pipeline.py --update    # rewrite reference PNGs (inspect them!)
```

### Golden files (M1.2 / M2.1 / M2.2 / M2.3 / M2.4 / M3.1)
`samples/hello_sprite/generated/`, `samples/move_sprite/generated/`,
`samples/anim_sprite/generated/`, `samples/scroll_camera/generated/`,
`samples/bump_walls/generated/`, and `samples/tile_bg/generated/` are golden
outputs: unit tests regenerate each sample in a temporary copy and compare every
file byte for byte. After an intentional generator or template change, run
`gbe generate` on each sample, review the diffs in Git, and commit them together
with the change.

### Emulator test method (chosen at M1.1)
mGBA 0.10.3 has no command-line scripting, but `mGBA.exe -g` starts a GDB server on
port 2345 (`mgba-sdl.exe` ignores `-g`). devkitARM's `arm-none-eabi-gdb` connects,
stops at a function (here the first `gbe::wait_for_vblank`), and prints memory.
mGBA accepts only one GDB connection, so the test waits for the port with `netstat`
instead of test-connecting.

Since M1.2 (`tests/emulator/gba_probe.py`): GDB stops at the **Nth** call of
`gbe::wait_for_vblank` (`ignore` count), i.e. the start of frame N, and dumps palette
RAM, sprite VRAM, OAM and DISPCNT to files. A small Python renderer rebuilds the
240×160 frame from that memory and compares it pixel for pixel with a reference PNG.
**This is not an mGBA screenshot** (mGBA 0.10.3 cannot take one from the command
line); it shows what the hardware *would* draw from that memory. The renderer only
supports what M1.2 games use (mode 0, no backgrounds, regular 4bpp sprites, 1D
mapping) and stops with an error otherwise. The reference PNGs were checked
independently: every pixel equals `robot.png` reduced to GBA colors at (100, 60) on
the scene's backdrop.

## Manual test procedures
- **Editor prototypes (D-003):** checklist in `prototypes/README.md`, done in both prototypes.
- **hello_sprite (M1.1), mGBA sprite viewer and real GBA:** `samples/hello_sprite/README.md`.
- **M1.2 CLI by hand** (PowerShell, repository root, after the host build):
  1. `$gbe = "$PWD\build\host\bin\Release\gbe.exe"`
  2. `& $gbe new C:\Users\13135\Documents\MyGame` → prints `Created project in ...`; the folder
     has `MyGame.gbeproj`, `scenes\Main.scene`, `scripts\`, `generated\`, `Makefile`, `main.cpp`.
  3. `& $gbe import C:\Users\13135\Documents\MyGame samples\hello_sprite\assets\robot.png`
     → `assets\robot.png` and `assets\robot.png.meta` exist.
  4. `& $gbe add-sprite C:\Users\13135\Documents\MyGame --name Player --sprite robot --x 100 --y 60`
  5. `& $gbe build C:\Users\13135\Documents\MyGame` → make output, then `mygame.gba`.
  6. Open `mygame.gba` in mGBA: black screen, robot at (100, 60) (sprite viewer: sprite 0).
  7. Optional: run it on the EZ-Flash IV; expect the same picture.
  8. Try an error: `& $gbe add-sprite C:\Users\13135\Documents\MyGame --name X --sprite nope --x 0 --y 0`
     → a clear error naming the missing sprite, exit code 1.
- **M1.3 editor by hand** (start `build\host\bin\Release\gbe_editor.exe`; mGBA must be at
  `C:\Program Files\mGBA\mGBA.exe` or set the `MGBA` environment variable):
  1. File > New Project: name `EdGame`, pick `C:\Users\13135\Documents` → the title shows
     `EdGame - scenes/Main.scene - GBA Game Engine`; the viewport shows a black 240×160
     screen with a yellow frame inside a larger grey canvas.
  2. Click "Import PNG..." in the Assets panel (or File > Import PNG) → pick `samples\hello_sprite\assets\robot.png` → the list shows
     the robot with "16x16, 5 colors, 4 tiles".
  3. Select the robot, click "Add to Scene" → an object "robot" appears in the Hierarchy and
     in the middle of the screen; Resources shows Sprites 1/128, tiles 4/1024, banks 1/16.
  4. Drag the robot with the mouse → the Inspector X/Y change in whole numbers while you drag;
     the title gets a `*`.
  5. Press G (Snap to 8 px Grid), drag again → X and Y stay multiples of 8 (grid lines visible).
  6. Ctrl+Z → the robot jumps back to where the whole drag started (one undo per drag);
     Ctrl+Y → forward again. Edit menu text names the step ("Undo Move robot").
  7. Type X = 150, Y = 90 in the Inspector, press F5 (Play) → Console shows "generated/: ...",
     make lines (tick "Show full build output" to see all), then "Play: mGBA started ...
     after T s"; mGBA shows the robot at (150, 90) on black. Note T.
  8. Press F5 again without changes → T should be smaller (warm build); the old mGBA closes.
  9. Ctrl+S → `*` disappears, status bar says "Saved scenes/Main.scene".
  10. Double-click the object in the Hierarchy, type `Hero`, Enter → name changes everywhere.
  11. Edit > Create GameObject (Ctrl+Shift+N), Inspector > Add Component > SpriteRenderer →
      a second robot appears; Resources still shows 4 tiles (shared) but 2 sprites.
  12. Select it, press Delete → it disappears; Ctrl+Z brings it back.
  13. Mouse wheel over the viewport → zoom changes one step per notch (status bar "Zoom Nx");
      H (Hand Tool) then drag, or middle-button drag → the view pans; scrollbars move.
  14. Close the window with unsaved changes → a Save / Discard / Cancel question. Pick Save;
      reopen the editor → same project, same objects and positions.
  15. Build errors (acceptance 7). This makes a C++ file with a deliberate typo, so the
      build fails on purpose:
      1. Open Notepad and type exactly this one line (the `;` after `return 1` is missing):
         `int f() { return 1 }`
      2. File > Save As. Go to the project's `scripts` folder
         (`C:\Users\13135\Documents\EdGame\scripts` if you followed step 1). Set "Save as type" to "All files (\*.\*)"
         and the name to `broken.cpp`. Without "All files", Notepad saves `broken.cpp.txt`,
         which the build ignores.
      3. In the editor press F5 → the Console shows a red line starting with
         `scripts/broken.cpp:1:` and ending with `error: expected ';' before '}' token`, then
         "Play stopped: make failed ...". mGBA does not start.
      4. Double-click the red line → `broken.cpp` opens in your default program for `.cpp`
         files (Windows may ask which one to use).
      5. Delete `broken.cpp` (in Explorer), press F5 again → the build works again and mGBA starts.
- **M2.1 scripts in the editor by hand** (acceptance 3; start `build\host\bin\Release\gbe_editor.exe`):
  1. File > New Project: name `ScriptGame`, pick `C:\Users\13135\Documents`.
  2. File > Import PNG → `samples\hello_sprite\assets\robot.png`; select it, "Add to Scene".
     Select the robot object in the Hierarchy.
  3. Inspector > Add Component > Script > New Script..., type `PlayerController`, OK →
     Console has no error; `scripts\player_controller.hpp` and `.cpp` exist in the project
     folder; the Inspector shows a Script group with a row `speed` = `1.5`. Hovering the field
     shows "Pixels moved per frame while a direction is held".
  4. Type `2.25` in `speed` and press Enter → the field shows `2.25`; the title gets a `*`;
     Edit menu shows "Undo" with the name of the change (it names `speed`).
  5. Ctrl+Z → `speed` shows `1.5`. Ctrl+Y → `speed` shows `2.25` again.
  6. Type `0.1` in `speed` and press Enter → Console shows an error with the two closest
     values (`0.09765625` and `0.1015625`), and the scene is not changed (no new undo step).
     Write down what `speed` shows afterwards.
  7. Set `speed` back to `2.25`, Ctrl+S, close the editor, reopen the project → `speed` is `2.25`.
  8. Outside the editor, rename `scripts\player_controller.hpp` to `player_controller_old.hpp`,
     select the robot → a red line "Script file missing: scripts/player_controller.hpp".
     Rename it back and select the robot again → the red line is gone.
  Result to report: which step failed and what you saw instead (exact text if possible).
- **M2.1 Play / movement by hand** (acceptance 7 and 9; open `samples\move_sprite` or the
  ScriptGame from the previous checklist):
  1. Select the object with `PlayerController`, set `speed` to `1.5` if needed, press F5.
     In mGBA, hold Right: the robot should move smoothly; diagonals work; at 1.5 it
     advances in half-pixel steps (1 px, then 2 px, alternating).
  2. Script compile error: in Notepad, open the project's
     `scripts\player_controller.cpp` and delete one `;` on a line that has one, save.
     Press F5 → Console shows a red `scripts/player_controller.cpp:...: error: ...` and
     "Play stopped: make failed ..."; mGBA does not start. Put the `;` back, F5 again → OK.
  3. Optional CLI check (PowerShell, repo root). The name is only a label — the starter
     files are the same D-pad movement stub as `PlayerController`, just named differently:
     `$gbe = "$PWD\build\host\bin\Release\gbe.exe"`
     `& $gbe new-script C:\Users\13135\Documents\ScriptGame ExtraMover` → creates
     `scripts\extra_mover.hpp` / `.cpp` without touching `player_controller.*`.
- **M2.2 animation + unpack by hand** (acceptance 6; start
  `build\host\bin\Release\gbe_editor.exe`):
  1. File → Open Project → `samples\anim_sprite\anim_sprite.gbeproj`. Viewport shows
     one 16×16 walker at about (112, 72). Inspector: Frame `0`, Script `FrameCycle`
     with `hold` = `2`.
  2. Press F5. In mGBA the sprite should flip between two poses about 15 times a
     second (every 2 frames). Change `hold` to `8`, F5 again → slower flip.
  3. Unpack: File → Open or create any project that has a sheet (or import
     `samples\anim_sprite\assets\walk.png` into a scratch project and set its
     `.meta` frame size if needed). In Assets, select the sheet → Unpack… → cell
     width/height `16` / `16`. New PNGs appear for non-empty cells; the original
     sheet stays. Drag one new sprite onto the scene (or Add Sprite), F5 → that
     single cell draws alone.
  4. Assets tidy-up: right-click → New Folder… (e.g. `enemies`), Move to Folder…,
     Rename…, Delete (refuses if the scene still uses the sprite). Delete key also
     deletes the selection.      Ctrl/Shift-click several sprites → batch Move or Delete.
     Filter dropdown: Sheets shows oversized/multi-frame sheets only.
     Drag selection onto a folder, the Scene viewport, or the Inspector (with an
     object selected) to move / place / assign the sprite.
  Result to report: which step failed and what you saw instead.
- **M2.3 camera by hand** (use a freshly built `gbe_editor.exe`; open
  `samples\scroll_camera\scroll_camera.gbeproj`):
  1. Viewport: Player = robot near (100, 60); Landmark = cyan square near (200, 80).
  2. F5: robot stays near the middle of mGBA while you hold the D-pad; the cyan
     square slides the other way (that is the camera scrolling, not inverted keys).
     Inspector world X/Y on Player still change when you move.
  Result to report: which step failed and what you saw instead.
- **M2.4 collision by hand** (fresh `gbe_editor.exe`; open
  `samples\bump_walls\bump_walls.gbeproj`):
  1. Viewport: robot at left; gray wall column mid-screen; gray floor stubs below.
     Select Player → green dashed BoxCollider outline matches the sprite.
  2. F5: hold Right — robot stops against the wall (does not walk through). Hold
     Down — stops on the floor stubs. Slide along a wall with Up/Down while
     pressing into it.
  Result to report: which step failed and what you saw instead.
- **M2.5 export by hand** (see also `samples/EXPORT.md`):
  1. CLI: `gbe export samples/move_sprite <empty-folder>` (use a path outside the
     repo). Or editor: open move_sprite → File → Export Source…
  2. In that folder (MSYS2 / DEVKITARM set): `make` → `move_sprite.gba`.
  3. Open the ROM in mGBA; D-pad should move the robot like Play in the editor.
  Result to report: which step failed and what you saw instead.

## Recent results
| Date | What | Result | Label |
|---|---|---|---|
| 2026-11-24 | Environment inventory (tools present/absent) | See PROJECT.md table | Observed via shell |
| 2026-11-24 | **M1.0** devkitPro GBA template (`C:\devkitPro\examples\gba\template`, copied) | `make` exit 0 in 5.3 s; ROM 55,600 bytes; mGBA 0.10.3 shows "Hello World!" at 59.9 fps (re-checked 2026-11-25) | **Emulator verified** (screenshot inspected by the assistant) |
| 2026-11-25 | `proto_core` tests: commands/undo/merge, components, PNG import + GBA colors, byte-identical save/load, garbage input, deterministic codegen, iso projection/picking, viewport picking, node graph | 13/13 cases, 199/199 assertions pass | **Automatically tested** |
| 2026-11-25 | Both prototypes start, load `sample_scene.json`, render it | Screenshots inspected: panels docked, GBA frame, sprites in GBA colors | Automatically smoke-tested (not a full manual test) |
| 2026-11-25 | Scripted drag, 60 moves/s through the real command path (`--benchmark-drag`) | No errors; ImGui holds 57 fps (VSync) | Automatically smoke-tested |
| 2026-11-25 | Startup, idle/drag CPU, memory, build times, sizes, lines of code | See `docs/EDITOR_FRAMEWORKS.md` section 2 | Measured on Omar's laptop |
| 2026-11-28 | The 20-step checklist, both prototypes, by Omar | All steps work in both, except: step 8 (typing a value into X) not performed, instructions unclear; Ctrl+S saves silently to the file opened at startup (looked broken; overwrote `sample_scene.json`); node-graph edits not undoable (known). Details and UX notes: `docs/EDITOR_FRAMEWORKS.md` section 9 | **Manually tested** |
| 2026-11-29 | **M1.1** `samples/hello_sprite` build (devkitARM GCC, `-Wall -Wextra`) | Clean build exit 0 in 3.3 s, no warnings; ROM 1,348 bytes; map: tiles/palette in ROM (`0x08000490`), shadow OAM 1 KB in IWRAM (`0x03000020`) | Observed via shell |
| 2026-11-29 | **M1.1** picture in mGBA 0.10.3 | Sky-blue screen, one robot with correct colors; top-left corner at about (100, 60) measured from the window; nothing at (0, 0) | **Emulator verified** (screenshot inspected by the assistant) |
| 2026-11-29 | **M1.1** OAM/DISPCNT read via mGBA GDB server (`tests/check_oam.py`) | attr0 `0x003C` (Y=60), attr1 `0x4064` (X=100, 16×16), attr2 `0x0400`, sprite 1 hidden `0x0200`, DISPCNT `0x1040`: all match | **Emulator verified** (automated) |
| 2026-11-30 | **M1.1** by Omar: `check_oam.py` on his side, mGBA sprite viewer | Test prints PASS; viewer: sprite 0 at 100, 60, 16×16, tile 0, palette 0, priority 1, enabled; other entries tiny/disabled | **Manually tested**, **Emulator verified** |
| 2026-11-30 | **M1.1** on a real GBA (EZ-Flash IV), first try | White screen (display stayed in forced blank). ROM header valid (logo, complement checked) | Real hardware: failed once, cause unknown |
| 2026-11-30 | **M1.1** on a real GBA (EZ-Flash IV), retest with fresh power-on per ROM | All four work: unchanged hello_sprite (byte-identical to the first try), devkitPro template, hello_sprite padded to 64 KB, hello_sprite with game code. So the first failure came from how it was loaded, not from the ROM contents | **Real-hardware verified** |
| 2026-11-30 | **M1.2** host build (MSVC 2022, `/W4 /permissive-`) of `gbe.exe`, core libraries, tests | Clean build about 56 s, no warnings | Observed via shell |
| 2026-11-30 | **M1.2** unit tests `gbe_tests` (acceptance 1–6, 9, 10 + strict loading, IDs, wrapping, templates, multi-object/parent/bank lowering, stale-file removal, scaffold = templates) | 26/26 cases, 281/281 assertions pass. Negative check: changing one character in a golden file makes the golden test fail | **Automatically tested** |
| 2026-11-30 | **M1.2** acceptance 7: plain `make` in `samples/hello_sprite` with the new scaffold Makefile + `gen_build.mk` | Exit 0, no warnings; ROM 1,348 bytes; `check_oam.py` still passes | **Emulator verified** (automated) |
| 2026-11-30 | **M1.2** `tests/integration/test_pipeline.py`, case new_project: `gbe new` → `import robot.png` → `add-sprite Player 100 60` → generate twice (identical SHA-256) → `gbe build` (1,344-byte ROM) → mGBA frame 10 | OAM entry 0 at (100, 60), others hidden; `scripts/notes.txt` unchanged; reconstructed frame equals reference | **Emulator verified** (automated; frame reconstructed from memory) |
| 2026-11-30 | **M1.2** same test, case hello_sprite (plain `make`) | OAM entry 0 at (100, 60); reconstructed frame equals reference. Negative check: one changed reference pixel makes it fail | **Emulator verified** (automated; frame reconstructed from memory) |
| 2026-11-30 | **M1.2** `ctest` (both tests) | 2/2 pass | **Automatically tested** |
| 2026-11-30 | **M1.2** "CLI by hand" steps 1–6 and 8, by Omar (project in `Documents\MyGame`) | Every step printed the expected message; build 3.9 s; mGBA shows the robot at about (100, 60) on black; the missing-sprite error names the scene and the sprite. Step 7 (real GBA) not done | **Manually tested**, **Emulator verified** |

| 2026-11-30 | **M1.3** unit tests `gbe_tests` (new `test_editor.cpp`, `test_build.cpp`): editor document create/import/add-component without the UI (acceptance 1 core part), undo/redo of create/move/add-component incl. one undo per drag and skipped no-op edits (3), save → reopen identical (4), move to (150, 90) changes exactly 3 lines of `gen_scene_main.cpp` (the comment, `.x`, `.y`) (6), compiler-output parser with file/line/column (7), resource counts 1 sprite / 4 tiles / 1 bank, shared tiles for a second copy (9), editor preview colors equal GBA colors | 37/37 cases, 1,070 assertions pass | **Automatically tested** |
| 2026-11-30 | **M1.3** `ctest` after the editor work (unit + emulator pipeline test, the latter now through the new `CreateProcess`-based make runner) | 2/2 pass | **Automatically tested**, **Emulator verified** |
| 2026-11-30 | **M1.3** editor driven by the assistant (screen control) on a CLI-made project with one robot at (100, 60) | Clicking the robot selects it (Inspector 100/60, Hierarchy highlight, frame); typing 150/90 moves it, title gets `*`, Undo text "Change position of Player"; F5 from the unsaved state → mGBA shows the robot at about (150, 90); Ctrl+Z twice → back to (100, 60) and `*` gone; wheel: two notches 2× → 4× around the mouse; double-click rename to "Hero" updates Hierarchy, Inspector and viewport label; Ctrl+S → `*` gone, status "Saved scenes/Main.scene", file contains "Hero" at [100, 60]; closing without changes asks nothing | **Manually tested** (by the assistant; screenshots inspected), **Emulator verified** (by eye) |
| 2026-11-30 | **M1.3** acceptance 7 in the editor: `scripts/broken.cpp` with a missing `;`, F5 | Console shows in red `scripts/broken.cpp:3:13: error: expected ';' before '}' token` and "Play stopped: make failed (exit code 2, 1 compiler error)" | **Manually tested** (by the assistant) |
| 2026-11-30 | **M1.3** acceptance 8, Play-to-mGBA time (from pressing F5 to mGBA started, logged by the editor) | First build of the project 1.91 s; warm (one changed generated file) 1.30 s, of which make 1.28 s. Target < 10 s met | **Measured on Omar's laptop** (one run each) |
| 2026-11-30 | Git: `core/build/` was missing from commit `2d0e64e` (`.gitignore` rule `build/` matched it) | Fixed with `!/core/**/build/`; checked by building and testing a fresh clone (see next row) | Observed via shell |
| 2026-11-30 | **M1.3** editor start fixes (after Omar's report): start without an argument while the remembered project was deleted; start with a `.gbeproj` file path | Console shows "The last project (...) no longer exists. Open or create one in the File menu." (no red error) and the GBA screen is centered (screenshot inspected); the `.gbeproj` path opens the project | **Manually tested** (by the assistant, screenshot + log) |
| 2026-12-03 | **M1.3** "M1.3 editor by hand" steps 1–14, by Omar (incl. dragging, 8 px snap, one undo per drag, Play from the unsaved scene, Delete + undo, zoom/hand, save prompt and reopen) | All worked as described. Step 15 (build error) skipped: instructions unclear, now rewritten | **Manually tested**, **Emulator verified** (by eye) |
| 2026-12-03 | **M2.1** risk check: can GDB inject buttons in mGBA 0.10.3? (`hello_sprite`, stopped at frame 3) | Write to `KEYINPUT` 0x04000130 ignored (still `0x03ff`); `set $r0 = 0x1234` reads back `0x00001234`; RAM write at `0x03007000` reads back `0xcafef00d` | Observed via shell (emulator) |
| 2026-12-03 | **M2.1** injecting Right at `gbe::input::update` on every call (`tests/integration/test_pipeline.py`, case move_sprite) | Frame 4 (3 frames of Right): OAM x = 104; frame 40 (30 frames, then released): x = 145; two runs identical. My earlier spike used a raw breakpoint address and failed for that reason (RESEARCH §3b) | **Emulator verified** (automated) |
| 2026-12-03 | **M2.1** unit tests `gbe_tests` after adding `fixed`, `input`, `GBE_PROPERTY` parsing, scanner (`core/scripts`) and the `Script` component in the generator | 48/48 cases, 1,244 assertions pass | **Automatically tested** |
| 2026-12-03 | **M2.1** `samples/move_sprite`, clean `make` (devkitARM GCC, `-Wall -Wextra`) | Exit 0, no warnings; ROM built (1,644 bytes) | Observed via shell |
| 2026-12-03 | **M2.1** `ctest` (unit + emulator pipeline test) | 2/2 pass | **Automatically tested**, **Emulator verified** (`hello_sprite` pipeline) |
| 2026-12-03 | **M2.1** editor script support in `core/editor` (`availableScripts`, `createScript`, `addScript`, `setScriptValue` with undo) and new `tests/unit/test_editor_scripts.cpp` (7 cases: undo, bad value rejected, no overwrite, missing file, int/bool, one-line diff in the generated scene) | `gbe_tests` 54/54 cases, 1,335 assertions pass | **Automatically tested** |
| 2026-12-03 | **M2.1** editor build with the Inspector Script UI (`editor/inspector_panel.*`: Add Component > Script, New Script..., value fields, missing-file label) | `gbe_editor` and `gbe_tests` build in Release with no errors or warnings shown; the UI itself has **not** been clicked through yet | Observed via shell (build only) |
| 2026-12-06 | **M2.1** "scripts in the editor by hand" (Omar): New Script `PlayerController`, `speed` 2.25 with undo/redo, reject `0.1` (Console names closest values), save/reopen, missing-file red label | Steps 1–8 pass. After rejecting `0.1`, the field can still show `0.1` until focus leaves (scene not changed; Console error correct) | **Manually tested** |
| 2026-12-06 | **M2.1** `Document::previewGenerated` matches on-disk `generate` (new unit case); `gbe_tests` after Generated code panel | 55/55 cases, 1,353 assertions pass | **Automatically tested** |
| 2026-12-06 | **M2.1** golden `move_sprite`, CLI ops `createScript`/`addScriptComponent`, stale-property warning (acceptance 4 + 7 warning half); `gbe_tests` | 59/59 cases, 1,396 assertions pass | **Automatically tested** |
| 2026-12-06 | **M2.1** CLI smoke: `gbe new` → `import` → `add-sprite` → `new-script` → `add-script` → `generate` | Exit 0 | Observed via shell |
| 2026-12-06 | **M2.1** Play / movement by hand (Omar): `samples/move_sprite`, F5; remove `;` in `player_controller.cpp` then fix | Broken build: Console red `scripts/player_controller.cpp:11:58: error: expected ';'…` and "Play stopped: make failed…"; after fix, mGBA starts (~1.14 s warm). Arrow-key movement confirmed | **Manually tested**, **Emulator verified** (by eye) |
| 2026-12-06 | **M2.2** first slice: sheet convert + `.meta` frame grid + generate Frame→tile (`test_assets`, `test_model`, `test_codegen`) | `gbe_tests` 62/62 cases, 1,433 assertions pass | **Automatically tested** |
| 2026-12-06 | **M2.2** Inspector Frame (undo + reject out of range) + `toImage(frame)` | `gbe_tests` 63/63 cases, 1,448 assertions pass; `gbe_editor` builds | **Automatically tested** |
| 2026-12-07 | **M2.2** runtime `set_frame` / `set_tile` + golden regen (hello_sprite, move_sprite) | `gbe_tests` 64/64 cases, 1,459 assertions pass; `samples/move_sprite` `make` OK | **Automatically tested** |
| 2026-12-07 | **M2.2** grid unpack (`unpackGrid`, `unpackSpriteSheet`, empty cells skipped) | `gbe_tests` 66/66 cases, 1,476 assertions pass; `gbe_editor` builds | **Automatically tested** |
| 2026-12-07 | **M2.2** `samples/anim_sprite` golden + emulator OAM tile 0↔4 (hold=2) | `gbe_tests` 67/67 cases, 1,495 assertions pass; `test_pipeline.py` anim_sprite PASS (frames 2/3/5 tiles 0/4/0; two runs identical) | **Automatically tested**, **Emulator verified** |
| 2026-12-08 | Assets delete / rename / move / folders (`test_project_ops`) | `gbe_tests` 68/68 cases, 1,517 assertions pass; `gbe_editor` builds | **Automatically tested** |
| 2026-12-08 | Unpack corner-key punch + oversized sheet import | `gbe_tests` 70/70 cases, 1,532 assertions pass; `gbe_editor` builds | **Automatically tested** |
| 2026-12-08 | Assets multi-select + All/Sprites/Sheets filter | `gbe_editor` builds; unit tests still 70/70 | **Automatically tested** (build) |
| 2026-12-08 | **M2.2** hand-test (Omar): Play anim, unpack, any-size import, folders, multi-select, drag | Works as described | **Manually tested** |
| 2026-12-08 | **M2.3** camera + `scroll_camera` (follow keeps OAM at 112,72) | `gbe_tests` 72/72; `move_sprite` + `scroll_camera` pipeline PASS | **Automatically tested**, **Emulator verified** |
| 2026-12-09 | **M2.3** Play by hand (Omar): camera follow; cyan Landmark slides opposite | Works; earlier confusion was two identical robots | **Manually tested**, **Emulator verified** (by eye) |
| 2026-12-09 | **M2.4** AABB + `bump_walls` (player stops at x=84 vs wall at 100) | `gbe_tests` 76/76; full `test_pipeline.py` incl. bump_walls PASS | **Automatically tested**, **Emulator verified** |
| 2026-12-09 | **M2.4** Play by hand (Omar): walls block; Inspector width edit bumps earlier | Works as described | **Manually tested**, **Emulator verified** (by eye) |
| 2026-12-09 | **M2.5** `gbe export` + make in export folder; ROM OAM matches move_sprite | `gbe_tests` 77/77; full pipeline incl. export_source PASS | **Automatically tested**, **Emulator verified** |
| 2026-12-09 | **M3.1** tilemap editor + generate + `tile_bg` ROM; unit goldens | `gbe_tests` 80/80; editor screenshot shows checkerboard BG + robot; `make` builds `tile_bg.gba` | **Automatically tested**; editor UI **Manually tested** (assistant screenshot); Omar Play pending |
| 2026-12-09 | **M3.2** Play by hand (Omar): anim_sprite SpriteAnimator flips sheet | Works as described | **Manually tested**, **Emulator verified** (by eye) |
| 2026-12-09 | **M3.1** Play by hand (Omar): checkerboard BG + robot; after priority fix both visible | Works as described | **Manually tested**, **Emulator verified** (by eye) |
| 2026-12-09 | **M2.5** by hand (Omar): export source, build in Programmer's Notepad, ROM runs | Works as described | **Manually tested**, **Emulator verified** (by eye) |
| 2026-11-30 | Fresh `git clone` of commit `be83adf` into a temp folder: configure (with Qt path), clean Release build, `ctest` | `gbe.exe`, `gbe_editor.exe`, `gbe_tests.exe` built with no errors or warnings in 175 s (configure + build); `ctest` 2/2 pass | **Automatically tested** |



- **M3.1 tilemap in the editor** (acceptance; start `build\host\bin\Release\gbe_editor.exe`):
  1. File > Open Project → `samples\tile_bg` (or pass that folder on the command line).
  2. Scene View: red/blue checkerboard fills the 240×160 screen; robot sits on top.
  3. Click empty space so nothing is selected → Inspector shows Scene → Background tilemap = `bg_checker`.
  4. Set Background tilemap to (none) → checkerboard disappears (flat backdrop color); Ctrl+Z restores it.
  5. F5 (Play) → mGBA shows the same checkerboard behind the robot.

## Known limitations
- No automatic UI tests: prototype UIs and the M1.3 editor are checked by screenshots and
  by hand (Omar's run, 2026-12-03). A UI change can break something without a test failing.
- Measurements come from one machine and one run per configuration (startup: median of 5).
  The drag CPU numbers varied by about ±3 percentage points between runs.
- Avast scans every newly built `.exe` on its first launch, so first-run timings are discarded.
- Emulator tests open visible mGBA windows and need port 2345 free. The frame image is
  reconstructed from memory by our renderer, not captured from mGBA, so mGBA's own
  drawing is not compared. A real captured screenshot is still an open research item.
- Not run on another machine or OS yet; the "different folder" determinism test runs
  on this machine only.
- `tools/png_to_gba_reference.py` has no tests of its own; the C++ converter is tested
  byte for byte against the same `robot.png` results.
- The 2nd and later sprites, parents and several palette banks are checked by unit tests
  on the generated code only, not yet in the emulator.
- One unexplained white screen on the EZ-Flash IV (same ROM worked on retest). Watch
  for it; if it returns, note exactly how the ROM was copied and started.
- Real hardware: Omar has a GBA and an EZ-Flash IV.
  Procedure: `samples/hello_sprite/README.md`.

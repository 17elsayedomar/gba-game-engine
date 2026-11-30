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
| Emulator | run ROM N frames; read OAM/VRAM/RAM; compare screenshots | mGBA (method TBD, see RESEARCH §4) | host |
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
```

### Emulator test method (chosen at M1.1)
mGBA 0.10.3 has no command-line scripting, but `mGBA.exe -g` starts a GDB server on
port 2345 (`mgba-sdl.exe` ignores `-g`). devkitARM's `arm-none-eabi-gdb` connects,
stops at a function (here the first `gbe::wait_for_vblank`), and prints memory.
mGBA accepts only one GDB connection, so the test waits for the port with `netstat`
instead of test-connecting. Screenshot comparison is not automated yet.

## Manual test procedures
- **Editor prototypes (D-003):** checklist in `prototypes/README.md`, done in both prototypes.
- **hello_sprite (M1.1), mGBA sprite viewer and real GBA:** `samples/hello_sprite/README.md`.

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

## Known limitations
- No automatic UI tests: prototype UIs are checked by screenshots and by hand.
- Measurements come from one machine and one run per configuration (startup: median of 5).
  The drag CPU numbers varied by about ±3 percentage points between runs.
- Avast scans every newly built `.exe` on its first launch, so first-run timings are discarded.
- Emulator tests read memory at one moment through GDB; frame-count control and
  screenshot comparison (M1.2 acceptance 8) are not automated yet. The test opens a
  visible mGBA window.
- `tools/png_to_gba_reference.py` has only been checked with `robot.png` (through the
  ROM); it has no tests of its own. The real converter (M1.2) gets byte-exact tests.
- One unexplained white screen on the EZ-Flash IV (same ROM worked on retest). Watch
  for it; if it returns, note exactly how the ROM was copied and started.
- Real hardware: Omar has a GBA and an EZ-Flash IV.
  Procedure: `samples/hello_sprite/README.md`.

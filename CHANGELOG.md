# Changelog

All meaningful changes are recorded here. Newest first.

## [Unreleased]

### 2026-12-09 — M3.2 SpriteAnimator done (Omar verified Play)
- Component `SpriteAnimator`: hold, mode (`loop` / `pingpong` / `once`), playing.
- Runtime `gbe/animation.hpp` advances frames each update; Inspector edits the fields.
- `samples/anim_sprite` uses the component instead of the FrameCycle script loop.
- Inspector: clearer Loop/Ping-pong tooltips; **Open script…** on Script components.
- Omar verified Play.

### 2026-12-09 — M3.1 background tilemap done (Omar verified Play)
- Runtime `gbe/bg.hpp`: load BG palette/tiles/map, `setup_bg0`; `VideoConfig::bg0`.
- Host tilemap converter (PNG → unique 8×8 4bpp tiles + 32×32 map) + editor rasterize.
- Scene field `backgroundTilemap`; generate emits BG data/load and links the `bg` module.
- Editor: Inspector Scene → Background tilemap (empty selection); Scene View draws BG
  behind sprites. Sample `samples/tile_bg` is an openable `.gbeproj`.
- Fix: BG0CNT priority 3 so wallpaper sits behind sprites (priority 1). Without that,
  Play showed only the checkerboard and hid the robot.
- Omar verified: Scene View + Play show checkerboard behind the robot.

### 2026-12-09 — M2.5 done (Omar exported + Programmer's Notepad build)
- `gbe export <project> <folder>` and File → Export Source… copy scripts, generated/,
  a local `runtime/`, Makefile (`GBE_RUNTIME ?= runtime`), README, licenses.
- Builds with only DEVKITARM (no editor / no monorepo). See `samples/EXPORT.md`.
- Phase 2 (M2.1–M2.5) complete.

### 2026-12-09 — M2.4 done (Omar verified Play + Inspector)
- Runtime `gbe/collision.hpp`: `overlaps`, `push_out`, `resolve_solids` (exclusive edges).
- `Object` collider fields; component `BoxCollider` in lowering/codegen/editor.
- Loop: scripts → `resolve_solids` → `place_sprites`. Sample `samples/bump_walls`.
- Inspector edits size/offset/solid/static; Scene View dashed collider outline.

### 2026-12-09 — M2.3 done (Omar verified Play)
- Camera follow sample clarified: Landmark is a cyan square (not a second robot).

### 2026-12-08 — M2.3: camera (world − screen)
- `gbe::camera::{x,y}` (`fixed`); `place_sprites` writes OAM as world − camera.
- Scene `load()` calls `camera::reset()`. Sample `scroll_camera`: D-pad move + follow;
  second robot (Landmark) stays on-screen at a world offset so follow is obvious.

### 2026-12-08 — Assets drag-and-drop
- Drag the Assets selection to a folder (move), onto the Scene (create objects at
  the drop point), or onto the Inspector (set/add SpriteRenderer on the selection).
  Sheets that are not yet convertible are skipped with a Console message.

### 2026-12-08 — Assets multi-select + Sheets filter
- Shift/Ctrl multi-select in Assets: batch Move to Folder and Delete; Add to Scene
  places each convertible sprite. Unpack/Rename stay one-at-a-time.
- Filter dropdown: All / Sprites / Sheets (sheets = multi-frame or not a lone GBA
  sprite yet).

### 2026-12-08 — Import oversized sheets
- PNGs that are not a GBA sprite size still import (with a warning). Use Unpack or
  set `frameWidth`/`frameHeight` before placing them in a scene; they stay out of
  the ROM until then. Assets panel labels them “(sheet — Unpack or set frame size)”.

### 2026-12-08 — Unpack: punch sheet background to transparent
- If all four corners share the same opaque RGB (typical magenta/black sheets),
  that color is punched to alpha 0 before grid cut. `detectBackgroundKey` /
  `applyBackgroundKey` are shared for later auto-unpack.

### 2026-12-08 — Assets: delete, rename, folders
- Assets panel is a folder tree. Context menu / Delete key: rename, move to folder,
  delete sprite (refuses if a scene still uses it), new/delete empty folders.
- Core ops: `deleteAsset`, `renameAsset`, `moveAsset`, `createAssetFolder`,
  `deleteAssetFolder`, `listAssetFolders`. Unpack writes cells next to the sheet.
- Import into the selected folder when one is selected.

### 2026-12-07 — M2.2: samples/anim_sprite
- Two-frame `walk.png` sheet + `FrameCycle` script (`hold` frames between flips).
- Golden codegen test; emulator checks OAM tile 0↔4 and identical repeat runs.

### 2026-12-07 — M2.2: grid spritesheet unpack
- Assets panel “Unpack…” and `gbe unpack <project> <sprite> --width --height`.
- One PNG+.meta per non-empty cell (`name_0.png`…); original sheet kept.
- Empty (fully transparent) cells skipped; existing destinations refuse overwrite.

### 2026-12-07 — M2.2: runtime frame / script animation hook
- `gbe::Object`: sprite binding fields, `set_frame` (clamps), `tile_index()`.
- `gbe::sprites::set_tile`; generated `place_sprites` updates position and tile.
- Scripts: `self.set_frame(n)` or `self.frame = n`. Goldens regenerated.

### 2026-12-06 — M2.2: Inspector Frame + viewport frame
- SpriteRenderer Frame spin box (range from the asset); out-of-range rejected with a
  Console message (not clamped). Changing Sprite resets Frame to 0 if needed.
- Viewport/`toImage` draw the selected frame. Assets panel still thumbs frame 0.

### 2026-12-06 — M2.2 first slice: sheet convert + Frame in generate
- Sprite `.meta` may set `frameWidth`/`frameHeight` (both or neither). Converter cuts
  the PNG into row-major frames with one shared palette; `ConvertedSprite.frameCount`.
- Lowering/emit: SpriteRenderer `frame` must be in range; OAM tile = first tile of
  that frame. Single-frame assets unchanged.
- Still open in M2.2: runtime/script frame changes, grid unpack, sample + emulator.

### 2026-12-06 — M2.2 planned
- ROADMAP: M2.2 = simple animation (multi-frame sheets + Frame) and grid spritesheet
  unpack into individual assets (Alfred-style). Connected-region unpack stays Phase 3.
  Sprite asset refs / object links deferred. Omar: start with this scope; faster pace later.

### 2026-12-06 — M2.1 done
- Omar confirmed Play on `move_sprite` (mGBA ~1.14 s warm) and a script compile error
  in the Console (`scripts/player_controller.cpp:…: error`). Acceptances 1–9 met.
- ROADMAP: M2.1 marked ✅. Next milestone to plan: M2.2.

### 2026-12-06 — M2.1: golden move_sprite, CLI script commands verified
- Unit tests: golden `samples/move_sprite/generated/`; `createScript` /
  `addScriptComponent` (CLI ops); stale script property → warning, generate still OK.
- CLI smoke: `new-script` / `add-script` through `gbe.exe`. `gbe_tests` 59/59.
- Still needs Omar: Play/mGBA movement (acceptance 9) and a script compile error in
  the Console (acceptance 7).

### 2026-12-06 — M2.1: Generated code panel
- Read-only "Generated code" dock (tabbed with Console): file picker for each `gen_*`
  file, simple C++ highlighting, refresh at most ~10/s from the unsaved scene.
- `Document::previewGenerated`: same texts as a generate, without writing disk.
- Omar verified Script Inspector steps (acceptance 3). `gbe_tests` 55 cases / 1,353
  assertions.

### 2026-12-03 — M2.1 (part 2): editor support for scripts
- `core/editor` Document: `availableScripts`, `createScript`, `addScript` and
  `setScriptValue` (parses the value like the generator and checks it; one undo step).
- Inspector: Add Component > Script (existing scripts or New Script...), value fields
  for `fixed`, `int` and `bool`, and a red label when the script file is missing.
- Tests: `tests/unit/test_editor_scripts.cpp` (7 cases); `gbe_tests` 54 cases, 1,335
  assertions pass.
- Not yet: GUI check of the Inspector fields, CLI commands, golden files for the sample.

### 2026-12-03 — M2.1 (part 1): buttons, fixed-point, scripts in the generator
- Runtime: `gbe::fixed` (24.8, D-016), `gbe::input` (held/pressed/released from
  KEYINPUT, read once per frame), `gbe/script.hpp` with `GBE_PROPERTY` (D-017),
  `gbe/object.hpp`.
- `core/scripts`: strict scanner for `GBE_PROPERTY` lines (file and line errors) and
  shared property-text parsing used by editor, generator and GBA compiler.
- Generator: `Script` component; generated `gen::update()` reads the buttons, runs the
  scripts and moves sprites.
- `samples/move_sprite`: a robot moved by the D-pad through `PlayerController`.
- Tests: 48 unit cases; emulator case `move_sprite` (buttons injected through GDB,
  positions checked at frames 4 and 40, repeat run identical).
- Not yet: editor UI for scripts, CLI commands, golden check of the sample.
- Docs: ROADMAP (M2.1 progress; Phase 2 outline), TESTING, RESEARCH §3b (GDB input
  injection and the Thumb-address lesson).

### 2026-12-03 — M1.3 done
- Recorded Omar's manual editor test (steps 1–14 pass); M1.3 marked done in ROADMAP.
- TESTING: rewrote step 15 (build error in the Console) as exact sub-steps.
- Planned M2.1 (buttons, movement, first user script) in ROADMAP, with a rough order
  for the rest of Phase 2; proposed D-016 (24.8 fixed-point) and D-017
  (`GBE_PROPERTY` scanner).

### 2026-11-30 — M1.3 fixes after Omar's first start
- Editor: a remembered last project that no longer exists gives a short note instead
  of an error, and is forgotten. The viewport centers the GBA screen even when no
  project is open. The command-line argument may be the project folder or its
  `.gbeproj` file.
- D-015 (snapshot undo) accepted by Omar.
- TESTING: the CMake configure command is spelled out as one line.

### 2026-11-30 — M1.3: minimal Qt editor
- Added `editor/` (`gbe_editor.exe`, Qt 6 Widgets), built when CMake finds Qt
  (`-DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64`):
  - panels: Scene viewport (GBA screen framed on a larger canvas, wheel zoom, hand
    tool, 8 px snap grid, drag to move), Hierarchy (nesting, double-click rename),
    Inspector (Name, Transform X/Y, SpriteRenderer sprite/priority, Add/Remove
    Component), Assets (import PNG, thumbnails, Add to Scene), Console (compiler errors
    with file and line; double-click opens the file), Resources (sprites, OBJ tiles,
    palette banks);
  - menus, toolbar, undo/redo and Play (F5): generates from the unsaved scene, builds
    on a worker thread, starts mGBA;
  - title with the file name and `*`, a "Saved" message, a save prompt on close.
- Added `core/editor` (`gbe::editor::Document`): an undoable editing API without Qt,
  using whole-scene snapshots (proposed D-015).
- `core/build`:
  - new `build_log` (parses compiler and linker output) and `locations` (finds the
    engine runtime and mGBA; shared by CLI and editor);
  - `runMake` now uses `CreateProcessW` on Windows (no console window, no `_popen`).
- `core/codegen`: `generateProject` works from an in-memory project.
- `core/assets`: `toImage` decodes converted tiles back to RGBA for previews.
- Tests: `test_editor.cpp`, `test_build.cpp` (37 cases in total).
- Fixed `.gitignore`: `build/` also hid `core/build/`, so that library was missing from
  the M1.2 commit.
- Docs: TESTING (commands, manual M1.3 procedure, results), ROADMAP, ARCHITECTURE,
  DECISIONS D-015, LEARNING §4c, EDITOR_FRAMEWORKS section 9.

### 2026-11-30 — M1.2: headless pipeline (`gbe` command line)
- Added the host build (`CMakeLists.txt`, `cmake/embed_templates.cmake`; MSVC, C++20,
  `/W4`) and vendored `third_party/` doctest 2.5.3, nlohmann/json 3.12.0, stb_image 2.34
  (licenses included, recorded in RESEARCH §1).
- Added UI-independent libraries in `core/`: `common` (diagnostics, canonical JSON,
  file writing, IDs, comment wrapping), `model` (strict `.gbeproj`/`.scene`/`.meta`
  load/save), `assets` (PNG → 4bpp tiles + BGR555 palette), `codegen` (lowering to a
  Build IR, template emitter, `generated/` writer, new/import/add-sprite operations),
  `build` (finds devkitPro, runs `make`).
- Added `cli/` (`gbe new | import | add-sprite | generate | build`) and
  `templates/codegen`, `templates/scaffold` (embedded at build time).
- `samples/hello_sprite` is now generator output: added `hello_sprite.gbeproj`,
  `assets/robot.png.meta`, `generated/gen_build.mk`; regenerated `generated/`
  (formatting-only changes); Makefile replaced by the scaffold template (reads
  `gen_build.mk`, compiles only the used runtime modules).
- Added tests: `tests/unit` (26 doctest cases incl. golden, determinism, scripts
  untouched), `tests/integration/test_pipeline.py` and `tests/emulator/gba_probe.py`
  (run N frames in mGBA, read OAM, rebuild the frame from memory, compare with a
  reference PNG); both registered with `ctest`.
- Docs: TESTING (commands, method, results), ROADMAP M1.2 result, ARCHITECTURE
  ("as implemented" notes, repo layout), LEARNING §4b, sample README.

### 2026-11-30 — M1.1 review
- Recorded Omar's results: emulator checks pass; on a real GBA (EZ-Flash IV) the first
  try showed a white screen, the retest of the identical ROM works → M1.1 real-hardware verified.
- Recorded ideas: adjustable isometric projection with whole-pixel snapping and
  configurable tile size, sloped terrain, procedural generation (Phase 5 / ARCHITECTURE
  section 9); embedded mGBA panel (Deferred).

### 2026-11-29 — M1.1: first runtime and hand-written "Hello Sprite"
- Added the first engine runtime: `runtime/include/gbe/` (`types`, `hw`, `core`,
  `sprites`) and `runtime/src/core`, `runtime/src/sprites`. Shadow OAM with all
  128 sprites hidden at startup; busy-wait VBlank (documented limitation).
- Added `samples/hello_sprite`: the exact `generated/gen_*` files the M1.2 generator
  must produce, its input `scenes/Main.scene`, scaffolding `main.cpp` and `Makefile`,
  and an automated emulator test (`tests/check_oam.py` + `check_oam.gdb`) that reads
  OAM through mGBA's GDB server.
- Added `tools/png_to_gba_reference.py` (PNG → 4bpp tiles + BGR555 palette arrays).
- Renamed identifier prefix `gbs` → `gbe` (namespace, macros, header folder, CLI,
  project file extension); recorded in D-013.
- Added LEARNING §2c (shadow OAM, VBlank, OAM attributes, 4bpp layout, exercises).

### 2026-11-28 — D-003 decided: Qt 6 Widgets
- Omar tested both prototypes by hand (results in `docs/TESTING.md`; feedback in
  `docs/EDITOR_FRAMEWORKS.md` section 9) and chose Qt. D-003 Accepted.
- Added D-014: each scene has one rendering profile (2D or isometric); the Scene
  panel adapts to it; only that profile's data is saved and generated.
- Clarified checklist step 8 in `prototypes/README.md`.

### 2026-11-25 — Editor framework prototypes (D-003 still open)
- Added `prototypes/`: shared UI-independent `proto_core` (model, components,
  undoable commands, PNG import with GBA color preview, deterministic JSON
  save/load, `gen_` C++ source preview, isometric and node-graph geometry) with
  13 doctest cases; a Dear ImGui + SDL3 prototype; a Qt 6 Widgets prototype; both
  implement the same 14 features.
- Added `prototypes/tools/measure.ps1` and `count_lines.py`; measured both
  prototypes on Omar's laptop (`docs/EDITOR_FRAMEWORKS.md` section 2).
- Rewrote `docs/EDITOR_FRAMEWORKS.md` as an ImGui-vs-Qt comparison with measured
  results and a Qt facility analysis.
- Recorded M1.0 (devkitPro template ROM, emulator verified) in TESTING and ROADMAP.
- Installed (outside the repo): devkitPro to `C:\devkitPro`; Qt 6.8.3 MSVC 2022 to
  `C:\Qt` (aqtinstall). Git identity "Gamebot Advance"; repo pushed to GitHub.

### 2026-11-24 — Decisions and research follow-up
- Accepted D-002 (runtime "middle path"), D-004 (C/C++ family), D-012 (`gen_` prefix
  for generated files), D-013 (working name "GBA Game Engine").
- Added `docs/EDITOR_FRAMEWORKS.md`; LEARNING §2b (palette mix-ups, hidden OAM
  entries); RESEARCH §3b (Omar's prior resources).

### 2026-11-24 — Phase 0 kickoff
- Added: initial documentation set (`PROJECT.md`, `README.md`, `AGENTS.md`,
  `docs/ARCHITECTURE.md`, `DECISIONS.md`, `ROADMAP.md`, `RESEARCH.md`, `TESTING.md`,
  `LEARNING.md`, `BRIEF.md`).
- Added: Git repository, `.gitignore`, `.gitattributes` (LF line endings).
- No engine code yet.

# Changelog

All meaningful changes are recorded here. Newest first.

## [Unreleased]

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

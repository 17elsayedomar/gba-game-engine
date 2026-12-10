# GBA Game Engine — Project Overview

> **Read this first.** This is the continuity document for humans and AI assistants.
> It is kept short on purpose; details live in `docs/`. Update it at the end of every
> meaningful session (see `AGENTS.md`).

"GBA Game Engine" is a temporary working name (D-013); the final name will be chosen
later. Earlier notes may say "GBA Studio" — same project.

## Vision

A desktop, visual game-development environment (inspired by Unity / Godot / GB Studio)
that produces **native Game Boy Advance ROMs** and **readable, buildable C++ source
projects** with deterministic, auto-generated comments. Designed around real GBA
hardware limits, with long-term priorities on an **isometric platformer engine**,
**easy link-cable multiplayer**, and **teaching the developer how it all works**.

A condensed, section-by-section record of the original requirements is in
`docs/BRIEF.md`; treat it as the requirements baseline.

## Architectural direction (summary)

devkitARM toolchain + our own lightweight modular GBA runtime (C++ subset) that
deliberately borrows proven pieces (agbabi, Maxmod, gba-link-connection, selected
Butano techniques with attribution) + desktop editor + UI-independent core libraries
(project model, asset pipeline, deterministic code generator, build driver) + a
headless CLI. See `docs/ARCHITECTURE.md` and `docs/DECISIONS.md`.

## Current status

| Item | Value |
|---|---|
| Phase | **Phase 2 complete** (M2.1–M2.5 ✅). **Phase 3** in progress |
| Milestone | M3.3 ⬜ pixel / palette editors (order TBD) |
| State | M3.2 ✅ done (Omar Play). Next: pick M3.3 with Omar; backlog: open scripts from more panels |
| Code written | Runtime (`runtime/`: `core`, `sprites`, `bg`); host libraries `core/` + `gbe` CLI (`cli/`) + Qt editor (`editor/`) + templates; tests (`tests/`); samples including `tile_bg`; throwaway editor prototypes (`prototypes/`) |
| Git | `main` on GitHub `17elsayedomar/gba-game-engine`; author "Gamebot Advance"; pushes approved after each milestone. Repo-local `http.sslBackend=schannel` (Avast HTTPS scanning breaks Git's default certificate check) |

### Decisions
- Accepted: D-001 devkitARM, D-002 runtime "middle path", D-004 C/C++ family for
  runtime/generated code/scripts, D-005 JSON project format, D-012 `gen_` file-name
  prefix for generated files, D-013 working name, D-014 one rendering profile per scene,
  **D-003 editor UI = Qt 6 Widgets** (chosen by Omar after testing both prototypes).
- Accepted: D-015 editor undo by whole-scene snapshots in `core/editor` (Omar, 2026-11-30).
- Accepted for M2.1 (Omar, 2026-12-03): D-016 24.8 fixed-point, D-017 `GBE_PROPERTY` + strict scanner.
- Open: D-009 engine license (not urgent).

### About Omar (to tailor explanations)
Has built devkitPro C demos (Mode 4, DMA, 8.8 fixed-point, mGBA logging) with
Programmer's Notepad; has C++ experience outside GBA; got stuck on sprites (vague
tutorials; scrambled colors from palette mismatches). Has a real GBA + flash cartridge.
Details: `docs/RESEARCH.md` §3b. Redistribution of third-party code/IP is not a goal:
examples are for learning; released samples will use generic original assets.

## Environment (verified 2026-11-24 on Omar's Windows 10 laptop, i5-7300U, 8 GB RAM)

| Tool | Status |
|---|---|
| devkitPro / devkitARM | Installed at `C:\devkitPro` (GCC 16.1.0, make, gbafix, grit). Build via `C:\devkitPro\msys2\usr\bin\bash.exe -lc '...'` |
| Qt | 6.8.3 MSVC 2022 at `C:\Qt\6.8.3\msvc2022_64` (qtbase only, 1.96 GB, via aqtinstall). Used by `editor/` (pass `-DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64` to CMake) and `prototypes/qt_editor` |
| Avast antivirus | Scans each new `.exe` on first launch (slows first run); intercepts HTTPS (Python downloads need a CA bundle that includes the Avast root) |
| mGBA | 0.10.3 at `C:\Program Files\mGBA` (not on PATH). Upstream latest 0.10.5. `mGBA.exe -g` starts a GDB server (port 2345); `mgba-sdl.exe` ignores `-g`. |
| Arm GNU Toolchain 15.2 (standalone) | On PATH. Not devkitARM; must not be picked up by our builds. |
| Git 2.46, CMake 4.3, Python 3.14 | Installed. `gh` (GitHub CLI) not installed. **PATH issue:** the devkitPro installer put `c:\devkitPro\msys2\usr\bin` at the *front* of the system PATH, so plain `git` runs devkitPro's MSYS2 Git 2.49, which can't push here (no `schannel` support), and plain `cmake` runs MSYS2's CMake, which cannot configure MSVC builds. Until fixed, use full paths: `& "C:\Program Files\Git\cmd\git.exe"`, `& "C:\Program Files\CMake\bin\cmake.exe"`. |
| MSVC (VS 2022 Build Tools) | Installed (C++ x86/x64 tools). |
| MSYS2 (`C:\msys64`, mingw64 gcc) | Installed, no `make` package. |
| .NET | Runtime 7.0.8 only, no SDK. |
| Node.js, Rust | Not installed. |

## Implemented features

Engine runtime (`runtime/`, namespace `gbe`):
- `core`: `rgb15`, backdrop color, `configure_video` (mode, sprites, 1D mapping, ends
  forced blank), busy-wait `wait_for_vblank` (IRQ-based wait comes later).
- `sprites`: shadow OAM (128 entries, all hidden at `init`), `set`/`hide`/`commit`,
  `load_tiles`, `load_palette`.
- Used by `samples/hello_sprite` (M1.1 target output for the generator).
  **Emulator verified** (picture + automated OAM read).

Host pipeline (M1.2; build: `docs/TESTING.md` "Commands"):
- `gbe` CLI: `new`, `import`, `add-sprite`, `generate`, `build`
  (`build\host\bin\Release\gbe.exe`). Exit codes 0 ok, 1 failed, 2 usage.
- `core/`: strict project model, PNG → 4bpp converter (≤15 colors + transparency,
  the 12 OBJ sizes), lowering (Transform with parents, SpriteRenderer; one OAM entry
  per object, tiles and palette banks per asset), template-based emitter,
  `generated/` writer (write if changed, remove stale `gen_*`), `make` runner.
- Scope limits: one scene profile (`tiled2d`), video mode 0, sprites + optional
  Mode 0 BG0 tilemap (M3.1). Input, scripts, multi-frame sheets, and grid unpack
  are in (M2.1 / M2.2).
- **Automatically tested** (67 unit cases) and **Emulator verified** (pipeline
  cases including `anim_sprite` OAM tile flip).

Editor (M1.3, `build\host\bin\Release\gbe_editor.exe`, Qt 6 Widgets):
- Docked panels: Scene viewport, Hierarchy, Inspector, Assets, Console and Resources.
- Viewport: drag to move, 8 px snap, wheel zoom, hand tool.
- Undo/redo and save with a `*` marker.
- Play (F5): generate from memory, build on a worker thread, start mGBA. About 1.3 s warm.
- Build errors in the Console with file and line.
- Edits go through `core/editor` (`Document`, no Qt; snapshot undo, D-015).
- **Automatically tested** (editor core); the window was **manually tested** by the
  assistant and by Omar (all steps of the M1.3 procedure except the build-error step).

Tools: `tools/png_to_gba_reference.py` (PNG → 4bpp tile/palette C++ arrays; the C++
converter matches it byte for byte on `robot.png`).

Prototypes (throwaway, for D-003), in `prototypes/`:
- `proto_core`: model, components, undoable commands, PNG import with GBA color
  preview, JSON save/load, `gen_` source preview, iso/node geometry. **Automatically tested** (13 cases).
- `imgui_editor` and `qt_editor`: the same 14 features. Smoke-tested automatically;
  full feature check **Implemented, untested** until Omar's checklist.

## Next tasks
1. Plan M3.3 with Omar (pixel/palette editors vs connected-region unpack).
2. Backlog: open scripts from Assets/Hierarchy wherever scripts appear;
   Assets Ctrl+wheel thumbs; folder icons; map painter; collider handles.

## Known limitations / risks (top items)

- Scope is very large; strict milestone discipline is required.
- Final name not chosen; "GBA Studio" collides with GB Studio and other repos.
- Full risk list: `docs/ARCHITECTURE.md`, section 11 "Risks".

## Known bugs

- One unexplained white screen of hello_sprite on the EZ-Flash IV (first try only; the
  byte-identical ROM worked on retest). Watch for recurrence.
- Prototypes: node-graph edits are not undoable (both, by design for now).

## Testing status

M1.0–M1.3 as before. M2.1 closed (Omar hand-tested). M2.2 automated: `gbe_tests`
67/67 (1,495 assertions); `test_pipeline.py` includes `anim_sprite` (OAM tile flip).
Omar hand-test of Play + Unpack still open. Details: `docs/TESTING.md`.

## Documentation map

- `docs/ARCHITECTURE.md` — modules, data flow, data model, codegen, profiles, risks
- `docs/DECISIONS.md` — decision records (with status)
- `docs/EDITOR_FRAMEWORKS.md` — detailed UI framework comparison (D-003)
- `docs/ROADMAP.md` — milestones, acceptance criteria
- `docs/RESEARCH.md` — technologies studied, licenses, Omar's prior resources
- `docs/TESTING.md` — test strategy, commands, recent results
- `docs/LEARNING.md` — beginner-friendly explanations
- `docs/BRIEF.md` — condensed original requirements (baseline)
- `prototypes/README.md` — D-003 prototypes: build, run, Omar's test checklist
- `AGENTS.md` — rules for AI assistants
- `CHANGELOG.md`

## Session log

- **2026-11-24** — Session 1. Inspected workspace and toolchain, researched libraries
  and licenses, wrote architecture proposal and all initial docs, initialized Git.
  Nothing implemented or tested.
- **2026-11-24 (later)** — Session 2. Recorded Omar's answers (runtime middle path,
  C/C++ family, `gen_` prefix, working name). Studied Omar's prior tutorials (Luke
  Walter gravity demo source, Kyle Halladay part 2, Tonc-based sprite video transcript);
  added LEARNING §2b on palette mix-ups; wrote `docs/EDITOR_FRAMEWORKS.md`. Omar removed
  the devkitPro source-installer zip from the workspace. Nothing implemented or tested.
- **2026-11-24/25** — Session 3. Omar installed devkitPro and shared the GitHub repo;
  Git configured and Phase 0 docs pushed. M1.0 passed (emulator verified). Omar
  narrowed D-003 to ImGui vs Qt and asked for equivalent prototypes: built
  `prototypes/` (shared core + both editors), installed Qt 6.8.3 via aqtinstall,
  measured both on this laptop, rewrote `docs/EDITOR_FRAMEWORKS.md`. Waiting for
  Omar's hands-on test before deciding D-003.
- **2026-11-28** — Omar tested both prototypes (all checklist steps work; Ctrl+S
  saves silently; detailed UX notes in `docs/EDITOR_FRAMEWORKS.md` section 9). His
  notes favor Qt's built-in widget behavior (docking, spin boxes, double-click
  rename, scrollbars). Accepted D-014 (one rendering profile per scene). **D-003
  Accepted: Qt 6 Widgets** (Omar: Qt felt better; game scripts will be written in an
  external editor). Restored `sample_scene.json` after Ctrl+S overwrote it.
- **2026-11-29** — M1.1. Renamed identifier prefix `gbs` → `gbe` in docs (recorded in
  D-013). Wrote the first runtime (`runtime/include/gbe/{types,hw,core,sprites}.hpp`,
  `runtime/src/{core,sprites}`), `tools/png_to_gba_reference.py`, and
  `samples/hello_sprite` (hand-written `generated/gen_*` files, scene JSON, Makefile,
  `tests/check_oam.py`). Built (3.3 s, 1,348-byte ROM, no warnings); robot visible in
  mGBA; OAM read through mGBA's GDB server matches (Y=60, X=100). Added LEARNING §2c.
  Not yet done: Omar's sprite-viewer check, real-GBA run.
- **2026-11-30** — Omar: `check_oam.py` passes on his side; mGBA sprite viewer shows
  the expected values; **real GBA (EZ-Flash IV) shows a white screen**. Headers checked
  (valid); built four test ROMs (original, devkitPro template, padded to 64 KB, with a
  game code) to separate cart/loader causes from code causes. Recorded Omar's ideas:
  adjustable iso projection + tile size (ROADMAP Phase 5, ARCHITECTURE section 9),
  embedded mGBA panel (ROADMAP Deferred). Retest with fresh power-on: all four test
  ROMs work on the EZ-Flash IV, including the unchanged one → **M1.1 real-hardware
  verified**; first white screen unexplained. Recorded sloped iso terrain (Kirby's
  Dream Course look) and procedural generation (build-time vs run-time).
- **2026-11-30 (later)** — M1.2 (Omar: "Yes, start M1.2"). Built the host side:
  root CMake build, vendored doctest/nlohmann/stb into `third_party/`, `core/`
  (common, model, assets, codegen, build), `cli/` (`gbe`), `templates/`. The
  generator reproduces `samples/hello_sprite/generated/` (formatting-only diffs vs the
  hand-written M1.1 files, now golden) plus new `gen_build.mk`; sample got a
  `.gbeproj`, a `.meta` and the scaffold Makefile. Tests: 26 doctest cases;
  `tests/integration/test_pipeline.py` (new → import → add-sprite → build → mGBA
  frame 10: OAM (100, 60) + frame rebuilt from memory equals reference PNG, which was
  checked pixel by pixel against `robot.png`). All 10 acceptance criteria pass.
  Not done: real screenshot capture, run on another machine, real-GBA run of a
  `gbe build` ROM.
- **2026-11-30 (evening)** — Omar's CLI test passes (steps 1–6, 8). M1.3, after Omar
  confirmed; he chose built-in Qt docks and feedback items A–D.
  - Built `core/editor` (undoable `Document`, D-015 proposed), `build_log`, `locations`,
    a `CreateProcess` make runner, and `editor/` (Qt).
  - Tests: 37 unit cases; `ctest` 2/2.
  - The assistant drove the real window: select, Inspector move, Play (mGBA shows the
    new position), undo, wheel zoom, rename, save, and a compiler error shown with
    file:line.
  - Play time: 1.91 s first build, 1.30 s warm.
  - Found and fixed: `core/build/` had never been committed (`.gitignore`).
  - Not done: mouse drag and snap in the viewport (needs Omar), the New Project and
    Import dialogs, the close prompt with unsaved changes.
  - Later: Omar approved D-015. His first start of the editor showed a red "is not
    a folder" error, because the remembered project (the assistant's deleted temp
    test) was gone, and the GBA screen was not centered. Fixed both, and the editor
    now also accepts a `.gbeproj` file as its argument.
- **2026-12-03** — Omar ran "M1.3 editor by hand" steps 1–14: everything worked,
  including dragging, snapping and the save prompt. He skipped step 15 (build error)
  because its instructions were unclear; rewrote it step by step. M1.3 marked done.
  Omar chose Phase 2 starting with buttons, movement and a user script. Wrote the
  M2.1 plan (ROADMAP) and proposed D-016 and D-017; Omar confirmed the plan and
  accepted both.
- **2026-12-06** — M2.1 closed (Omar Play/mGBA + Console). M2.2 planned (animation +
  grid unpack). First slice: `frameWidth`/`frameHeight` on `.meta`, sheet converter,
  generate Frame→tile. Second: Inspector Frame (reject out of range) + viewport shows
  that frame.
- **2026-12-07** — M2.2 runtime frame: `Object::set_frame` / `tile_index`,
  `sprites::set_tile`, generated `place_sprites` applies both. Goldens updated.
  Grid unpack: Assets “Unpack…”, `gbe unpack`. Sample `anim_sprite` + emulator
  OAM tile flip. Ready for Omar: Play anim_sprite; Unpack a sheet in the editor.
- **2026-12-08** — Omar polish (3→1→2): Assets folder tree (rename/move/delete);
  unpack punches shared corner background; oversized PNGs import as sheets for
  Unpack. Then multi-select + Sheets filter + drag to folder/Scene/Inspector.
  Omar verified; M2.2 ✅. Backlog noted: Ctrl+wheel asset thumbs, folder icons.
  M2.3 camera + `scroll_camera`; Omar Play verified; M2.3 ✅. Pushed to GitHub.
- **2026-12-09** — M2.4 AABB ✅ (Omar Play). M2.5 `gbe export` / File → Export Source ✅
  (Omar built export in Programmer's Notepad). Phase 2 complete. Next: M3.1 tilemap.
  Backlog: circle/3D colliders, Scene collider handles, step-offset; Assets UI polish.
- **2026-12-09 (later)** — Started M3.1: gbe::bg, tilemap converter, samples/tile_bg ROM builds.
- **2026-12-09 (evening)** — M3.1 wired through the engine, not just a hand ROM:
  scene field `backgroundTilemap`, generate/load BG0, Inspector Scene dropdown when
  nothing is selected, Scene View tilemap preview. Sample `tile_bg` is a real
  `.gbeproj`. Unit tests 80/80; ROM builds; editor screenshot shows checkerboard + robot.
- **2026-12-09 (later)** — Omar Play verified M3.1 (checkerboard + robot). Fixed BG0
  priority 3 so wallpaper sits behind sprites. M3.1 ✅. Moving to M3.2.
- **2026-12-09 (M3.2)** — SpriteAnimator component + `gbe::animation::advance_all`;
  `anim_sprite` uses hold=2 loop (no FrameCycle). Unit 84/80+; awaiting Omar Play.
- **2026-12-09 (night)** — Omar verified M3.2 Play (SpriteAnimator). Clarified
  loop vs ping-pong; Inspector Open script… on Script components. Timeline is
  **not** M3.2 (ROADMAP). M3.2 ✅.

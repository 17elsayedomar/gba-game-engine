# Architectural Decision Records

Status values: **Accepted** (approved by Omar), **Proposed** (recommended, awaiting
approval), **Open** (no recommendation yet), **Superseded** (replaced; link to new one).

Never silently contradict an Accepted decision. To change one, add a new record that
supersedes it and explain why.

---

## D-001 — Toolchain: devkitPro / devkitARM
- **Date:** 2026-11-24 — **Status:** Accepted (given in project brief)
- **Problem:** Which compiler/linker toolchain builds GBA ROMs.
- **Options:** devkitARM; Wonderful Toolchain; stock Arm GNU Toolchain + own crt0/linker script.
- **Selected:** devkitARM (GCC, newlib, `gba_crt0.s`, linker specs, `gbafix`, `make`-based templates).
- **Reasoning:** Community standard, Omar already knows it, Butano/Tonc examples use it.
- **Tradeoffs:** Windows install brings its own MSYS2; `make` dislikes paths with spaces.
- **Revisit if:** devkitARM drops GBA support or Wonderful becomes clearly better for our needs.
  The stock Arm GNU Toolchain already on this machine is **not** used (no GBA crt0/specs).

## D-002 — Runtime: custom lightweight runtime; Butano as reference, not foundation
- **Date:** 2026-11-24 — **Status:** Accepted (Omar, 2026-11-24) as the "middle path":
  our own runtime, deliberately borrowing specific Butano techniques/code (zlib, with
  attribution) wherever Butano's solution is better than what we'd write.
- **Problem:** Build the GBA-side engine ourselves or on top of Butano.
- **Options:**
  1. *Butano as foundation.* Mature, zlib, very feature-rich (sprites, BGs, affine,
     bitmap BGs, audio, link via gba-link-connection, profiler), active (v21.10.1, Nov 2026).
     But: resources (VRAM tiles, palettes) are allocated **at runtime** behind RAII
     handles, which conflicts with our goal of **build-time** resource planning and
     exact editor budgets; generated code would teach Butano's API rather than the
     hardware; own Python/grit asset pipeline and frequent major versions mean tight
     coupling to upstream; custom profiles (isometric occlusion, software 3D) would
     often fight its display managers.
  2. *Custom runtime* reusing small permissive libraries (agbabi zlib, Maxmod ISC,
     gba-link-connection MIT), with Tonc/libtonc (MIT) and Butano as references.
  3. *Fully from scratch* including audio and link — reinvents reliable code.
- **Selected (proposed):** Option 2.
- **Reasoning:** Fits build-time resolution, static allocation, readable generated
  code, and per-profile low-level control. Butano stays the main study reference and
  a possible source of attributed zlib code for specific algorithms.
- **Tradeoffs:** More up-front work; we must earn the reliability Butano already has.
- **Butano as optional backend later:** the generator lowers to a backend-neutral
  Build IR, so a "Butano emitter" can be added later if justified. We will **not**
  design runtime APIs around Butano now.
- **Revisit if:** the custom runtime falls far behind in stability after M2, or
  Omar prefers shipping games quickly over owning the runtime.

## D-003 — Editor UI framework
- **Date:** 2026-11-24 — **Status:** **Accepted (Omar, 2026-11-28): Qt 6 Widgets.**
  Narrowed to A (ImGui) vs C (Qt) by Omar; equivalent prototypes built and measured
  2026-11-25 (`prototypes/`, `docs/EDITOR_FRAMEWORKS.md`); Omar tested both by hand
  and chose Qt.
- **Constraint (Omar, any option):** the desktop UI stays separate from the project
  model, code generator, asset pipeline, build system and GBA runtime; no Qt or
  ImGui types in shared libraries.
- **Problem:** Which desktop UI technology for the editor.
- **Options:**

  | Option | Pros | Cons |
  |---|---|---|
  | **A. C++20 + Dear ImGui (docking) + SDL3** | One language across editor, tools and runtime; can compile runtime logic into the editor for previews/tests; MIT; tiny and fast on this 8 GB laptop; widely used for custom engine editors; docking, tables, drag-drop built in | Less polished "native" look; we write our own property-grid widgets; immediate-mode UI needs discipline for complex state; text editing is basic (use external code editor) |
  | B. C# + Avalonia (+ Dock) | Retained UI with data binding, quick forms/inspectors, MIT, cross-platform | Second language; cannot share runtime C++ code directly; needs .NET SDK install |
  | C. C++ + Qt 6 | Most complete desktop toolkit, docking, native look | Multi-GB install, LGPL obligations, `moc` build complexity, steep for a learner |
  | D. Electron/Tauri + TypeScript (GB Studio's path) | Fastest UI development, huge ecosystem, GB Studio precedent | Three languages (TS + C++ + Rust/Node); Electron is memory-heavy; Node/Rust not installed |
  | E. Build the editor inside Godot | Docking, inspector, undo already exist | We'd be fighting Godot's own scene model; heavy coupling |

- **Selected:** **C. C++20 + Qt 6 Widgets (6.8 LTS)**, decided by Omar on 2026-11-28
  after testing both prototypes. (The earlier proposal was A, ImGui.)
- **Reasoning:**
  - In hands-on use Qt felt better: docking was easier to understand, and spin boxes,
    double-click rename, scrollbars and mouse-wheel support come built in. In ImGui
    each of these is custom code.
  - Still C++, so the editor can link the same core and runtime math as before.
  - `QUndoStack`/`QUndoView`, model/view trees, `QProcess` (build + mGBA) and text
    widgets cover long-term needs.
  - Omar will write game scripts in his usual editor, so Qt's text editing is a bonus,
    not a requirement.
- **Tradeoffs (measured, `docs/EDITOR_FRAMEWORKS.md` section 2):**
  - More memory: 40 vs 27 MB.
  - More CPU while dragging: 28–30 % vs 16–20 % of one core.
  - Bigger download for users: 41 MB vs 3.6 MB (about 23 MB trimmed).
  - Slower clean build: 76 vs 58 s.
  - A 2 GB SDK.
  - About 35 % more UI code, because widgets must be kept in sync with the model.
- **Consequences:**
  - Qt is installed with aqtinstall (`C:\Qt\6.8.3\msvc2022_64`).
  - LGPLv3: link Qt dynamically, ship its license texts, let users replace the Qt DLLs.
    Avoid GPL-only Qt modules (e.g. Qt Charts).
  - Custom canvases use `QGraphicsView` without OpenGL (measured slower on this GPU).
  - Panels must update from the model through change signals, with the source panel
    refreshing at a limited rate.
  - Make the central panels dockable (docks or Qt Advanced Docking System) with
    tabs on top, as Omar asked.
  - The ImGui prototype stays in `prototypes/` as reference only; no ImGui in `editor/`.
- **Revisit if:** custom tools (pixel/tile painters, timelines, emulator view) become
  painful in `QGraphicsView`/`QPainter`, or Qt's licensing or size becomes a problem.

## D-004 — Programming languages
- **Date:** 2026-11-24 — **Status:** Accepted for runtime, generated code and scripts
  (Omar: C/C++ family; has C++ experience outside GBA). Editor language depends on D-003.
- **Selected:**
  - Runtime: **C++20 subset** (`-fno-exceptions -fno-rtti`, no heap in hot paths,
    Thumb in ROM by default, ARM in IWRAM for hot loops, C-compatible where cheap).
  - Generated code and user scripts: **C++** in a simple, readable style.
  - Editor, core libraries, CLI: **C++20** (MSVC on Windows; GCC/Clang later).
  - Tests: doctest (MIT) on host; emulator tests via mGBA.
  - Python: allowed for optional dev scripts only; **never required** to build an exported game.
- **Alternatives:** C runtime (simpler, but no constexpr/templates for fixed-point types);
  Rust (no mature GBA editor ecosystem; Omar doesn't know it).
- **Revisit if:** C++ code size or compile times become a real problem (measure first).

## D-005 — Project file format
- **Date:** 2026-11-24 — **Status:** Accepted (Omar, 2026-11-24)
- **Selected:** JSON text files, sorted keys, LF, stable random 64-bit IDs, `.meta`
  sidecars for asset import settings, `formatVersion` + migrations, no binary floats.
- **Alternatives:** binary format (fast, undiffable); YAML (ambiguous parsing);
  SQLite (great queries, poor Git diffs).
- **Revisit if:** very large tilemaps make JSON too slow — then store map cell data in
  a binary sidecar referenced from JSON.

## D-006 — Build-time resolution and static allocation
- **Date:** 2026-11-24 — **Status:** Proposed
- **Selected:** Prefabs, references, VRAM tile slots, palette banks and component pool
  sizes are resolved when building. Runtime uses fixed-capacity pools and simple slot
  allocators for spawned objects. No general heap in normal operation.
- **Tradeoffs:** Truly dynamic content (e.g. unbounded spawning) needs declared capacities.

## D-007 — Own image converter instead of linking grit
- **Date:** 2026-11-24 — **Status:** Proposed
- **Reasoning:** grit is GPL-2.0; linking it into the editor would impose GPL on the
  editor. Our own converter is also needed for exact budgets, caching and tests.
  grit may still be run externally as a cross-check in tests.

## D-008 — Deterministic simulation from day one
- **Date:** 2026-11-24 — **Status:** Proposed
- **Reasoning:** Lockstep multiplayer, replays and emulator regression tests all need
  the same inputs to produce the same game state. Rules: fixed-point math, fixed system
  order, seeded RNG, input as the only external source, no uninitialized memory.

## D-009 — License for GBA Studio itself
- **Date:** 2026-11-24 — **Status:** Open (Omar's decision)
- **Considerations:** The runtime is linked into every game, so it should be
  permissive (zlib or MIT) so developers can sell ROMs without obligations beyond
  notices. The editor could share that license or use another. Not urgent until
  the repo is published.

## D-010 — AI instruction files
- **Date:** 2026-11-24 — **Status:** Proposed
- **Selected:** `AGENTS.md` as the single repo-level instruction file (Cursor reads it
  automatically, as do other assistants). Add small, file-scoped `.cursor/rules/*.mdc`
  rules later only where they add value (e.g. `runtime/**`: no heap/exceptions;
  `generated/**`: never hand-edit). Avoid duplicating the brief across files.

## D-011 — Exported project build system
- **Date:** 2026-11-24 — **Status:** Proposed
- **Selected:** Exported games build with a plain `make` Makefile based on the
  devkitARM GBA template (familiar to GBA developers). The editor/CLI themselves use CMake.
- **Revisit if:** devkitPro's CMake support proves simpler for multi-module builds.

## D-012 — Generated files are marked in their file name
- **Date:** 2026-11-24 — **Status:** Accepted (Omar's request)
- **Problem:** Folder location alone (`generated/`) is easy to miss when a file is open
  in an editor tab, in search results or in a compiler error.
- **Selected:** Every generated file name starts with `gen_` (the extension stays
  normal: `.cpp`, `.hpp`, `.s`, `.bin`). Examples: `gen_scene_main.cpp`,
  `gen_assets.hpp`, `gen_sprite_player.bin`. Files also begin with a "GENERATED — do
  not edit" banner. User scripts and runtime files never use the `gen_` prefix, and
  the generator refuses to *overwrite* a file whose name lacks it. (One-time
  scaffolding — the `Makefile` and new script stubs — is only created when the file
  does not exist yet; it is not "generated" output and belongs to the user.)
- **Alternatives:** suffix (`scene_main.gen.cpp`) — rejected because it reads like a
  different file type; banner only — too easy to miss.

## D-014 — Each scene chooses one rendering profile (2D or isometric)
- **Date:** 2026-11-28 — **Status:** Accepted (Omar suggested the direction and
  delegated the details)
- **Problem:** The prototypes showed the isometric grid as an extra panel beside the
  2D scene, so a scene effectively had both. Omar: the user should choose one, like a
  GBA video mode or Unity's 2D/3D choice.
- **Selected:**
  - Every scene has exactly one **rendering profile** (`tiled2d`, later `isometric`,
    `bitmap`), plus a GBA video mode (ARCHITECTURE section 8).
  - The **Scene panel** draws and edits the scene according to its profile; there is no
    separate isometric panel.
  - Only the chosen profile's data is saved in the scene file and passed to the code
    generator.
  - A new project picks a **default** profile (like a Unity project template); each new
    scene starts with it but can choose another. One game may mix them: for example,
    a 2D title screen with isometric levels.
  - Changing the profile of an existing scene is an explicit, undoable conversion with
    a warning about data that can't be carried over (not automatic).
- **Alternatives:** profile per project (simpler, but forbids a 2D menu in an isometric
  game); separate panels per profile (what the prototype did; confusing, and
  unclear which one gets exported).
- **Revisit if:** one scene genuinely needs two projections at once (for example, a 2D
  HUD over an isometric world; that is better modeled as a UI layer than a second profile).

## D-015 — Editor undo stores whole-scene snapshots, in the UI-independent core
- **Date:** 2026-11-30 — **Status:** Accepted (Omar, 2026-11-30; implemented in M1.3)
- **Problem:** Undo/redo for editor edits. ARCHITECTURE section 2 proposed one
  `Command` class per kind of edit, each with `apply()` and `revert()`. D-003 listed
  Qt's `QUndoStack` as a benefit.
- **Options:**
  1. `QUndoStack` in `editor/`. Ready-made, but the history would live in Qt code, so
     undo could not be tested without a window. The D-003 constraint also keeps Qt types
     out of `core/`.
  2. A hand-written `Command` class per edit (move, rename, add component, ...), each
     with its own `revert()`. Small memory use, but every new edit needs correct undo
     code, and a buggy `revert()` silently corrupts the scene.
  3. **Snapshots:** before each edit, the core copies the whole scene. Undo restores the
     copy. A drag is one "session", so its many small moves merge into one undo step.
     Edits that change nothing are skipped (the saved scene text is compared).
- **Selected:** 3, in `core/editor` (`gbe::editor::Document`).
- **Reasoning:**
  - Every edit is undoable automatically, with no per-edit undo code to get wrong.
  - Tested without a UI (`tests/unit/test_editor.cpp`).
  - "Unsaved changes" (`*`) is exact: compare the scene text with the saved text.
  - Phase 1 scenes are a few KB, so copying them per edit is cheap.
- **Tradeoffs:**
  - Memory grows with scene size × number of steps. There is no step limit yet.
  - Undo covers the scene only. Project-level changes (importing an asset) are not undone.
- **Revisit if:** scenes reach hundreds of KB (tile maps, large levels) or undo feels
  slow. Then store only the changed parts (diffs), or switch to option 2 for large
  data such as tile painting.

## D-016 — Fixed-point format for game values: 24.8
- **Date:** 2026-12-03 — **Status:** Accepted (Omar, 2026-12-03; for M2.1)
- **Problem:** D-008 requires fixed-point math (no floats) for positions and speeds.
  Which format?
- **Options:**
  1. **24.8 in a 32-bit integer.** Steps of 1/256 pixel; range about ±8 million.
  2. 20.12 (Butano's choice). Finer steps (1/4096), range about ±500,000. Multiplying
     two values overflows sooner (the product needs 64 bits more often).
  3. 16.16. Very fine, but the whole part is only ±32,767, and multiplication almost
     always needs 64-bit math, which is slow on the GBA's CPU.
- **Selected:** 1. `gbe::fixed` is a small struct around an `s32`, with
  `+ - * /` and comparisons, plus `to_int()` for whole pixels (rounding down).
- **Reasoning:**
  - 1/256 px is far finer than the screen can show.
  - Multiplication fits 32 bits for normal game values.
  - Omar already knows 8.8 from his demos, and LEARNING §5 teaches 24.8.
- **Saved values:** exact decimal text (`"1.5"`). Text that is not an exact multiple of
  1/256 (`"0.1"`) is an error that names the closest values (`0.09765625`,
  `0.1015625`), so the game never differs from what the editor shows.
- **Revisit if:** a feature needs finer steps (very slow movement, 3D math). Then add
  a second type for that feature instead of changing this one.

## D-017 — Script values the editor can see: `GBE_PROPERTY` + a strict scanner
- **Date:** 2026-12-03 — **Status:** Accepted (Omar, 2026-12-03; for M2.1)
- **Problem:** A script's settings (`speed`) should appear in the Inspector, and the
  values typed there should end up in the game. The editor must learn which values a
  C++ script has, without compiling it and without an LLM.
- **Options:**
  1. **A macro in the script, read by a small scanner.** `GBE_PROPERTY(type, name,
     default, help)` compiles to a normal member variable. The scanner reads only
     these lines with a strict grammar. Simple and deterministic; everything lives in
     one file. But it is not a real C++ parser: tricks like building the line from
     other macros are not supported, and that limit is documented.
  2. A sidecar file (`player_controller.script.json`) listing the values. Easy to read,
     but every value is written twice (JSON and C++), and the two can drift apart.
  3. libclang, a real C++ parser. Fully accurate, but a very large dependency (part of
     the LLVM toolchain), and parsing every script is slow. Too heavy for this laptop and this stage.
- **Selected:** 1. Like a public field in a Unity script: only `GBE_PROPERTY` members
  appear in the Inspector, and other members stay hidden from the editor.
  - One script per header in `scripts/`. The struct name matches the file name
    (`PlayerController` ↔ `player_controller.hpp`).
  - It has a `void update(gbe::Object& self)`.
  - M2.1 types: `gbe::fixed`, `int`, `bool`.
  - Errors give file and line.
- **Reasoning:** Matches ARCHITECTURE section 5. Users write plain C++; the editor
  only needs a small, testable reader.
- **Revisit if:** users need computed defaults, inheritance between scripts, or types the
  grammar can't express. Then consider option 3 as an optional extra.

## D-013 — Working name
- **Date:** 2026-11-24 — **Status:** Accepted (temporary)
- **Selected:** "GBA Game Engine" until a final name is chosen. Code identifiers are
  kept short so a later rename is a simple search-and-replace.
  **Picked at M1.1 (2026-11-28):**
  - C++ namespace `gbe`, macro prefix `GBE_`.
  - Runtime headers in `runtime/include/gbe/`.
  - CLI `gbe`, project file `*.gbeproj`, editor cache `.gbe/`.
  - Generated code uses namespace `gen` (its files already start with `gen_`, D-012).

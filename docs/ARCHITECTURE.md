# Architecture

Status: **PROPOSAL (Phase 0)** — nothing here is implemented yet. Items marked
*(proposed)* depend on decisions in `DECISIONS.md` that Omar has not yet approved.

## 1. The big picture

The engine is split into a part that runs **on your PC** (editor, tools) and a part
that runs **on the GBA** (runtime + your game). They only talk through **files**:
the PC side writes C++ source, asset data and a Makefile; devkitARM compiles them
into a ROM. That file boundary is what makes exported projects buildable without
the editor.

```mermaid
flowchart LR
  subgraph PC["Desktop (host)"]
    ED["Editor UI<br/>(windows, tools, viewport)"]
    CMD["Command layer<br/>(undo/redo)"]
    MODEL["Project model<br/>(scenes, objects, components, assets)"]
    META["Component & property<br/>metadata (descriptors)"]
    ASSET["Asset pipeline<br/>(PNG → tiles/palettes)"]
    LOWER["Lowering / validation<br/>(resolve prefabs, refs, VRAM plan)"]
    GEN["Deterministic code generator<br/>(templates + comments)"]
    BUILD["Build driver<br/>(make + devkitARM)"]
    EMU["Emulator bridge<br/>(launch mGBA, later GDB/Lua)"]
    CLI["CLI: gbe build/export"]
  end
  subgraph OUT["Exported project folder"]
    SRC["generated/*.cpp/.hpp<br/>scripts/*.cpp (user)<br/>Makefile"]
  end
  subgraph GBA["GBA"]
    RT["Runtime modules<br/>(core, video, sprites, input, ...)"]
    ROM[".gba ROM"]
  end
  ED --> CMD --> MODEL
  META --> ED
  META --> LOWER
  MODEL --> LOWER
  ASSET --> LOWER
  LOWER --> GEN --> SRC
  CLI --> LOWER
  SRC --> BUILD --> ROM
  RT --> BUILD
  ROM --> EMU
```

## 2. Modules and responsibilities

| # | Module | Runs on | Responsibility | Must NOT |
|---|---|---|---|---|
| 1 | `editor/` | PC | Windows, viewport, tools, input handling | contain build/codegen logic |
| 2 | `core/model` | PC | Project/scene/prefab/asset data, load/save, schema versions & migration | depend on UI |
| 3 | `core/meta` | PC | Component & property descriptors (built-in and custom) | — |
| 4 | `core/assets` | PC | Import PNG, quantize, tile, dedupe, emit binary data + reports | depend on UI |
| 5 | `core/codegen` | PC | Lowered model → source text + comments, deterministically | read clocks, env, absolute paths |
| 6 | `core/build` | PC | Invoke `make`, capture & parse logs, map files for memory use | — |
| 7 | `runtime/` | GBA (and PC for tests) | Boot, IRQ, video, sprites, input, math, scene loader, modules | know about the editor or JSON |
| 8 | Rendering profiles | both | Per-profile editor tools + lowering rules + runtime module | — |
| 9 | `core/emu` | PC | Launch mGBA; later GDB stub / Lua scripting / libmgba | — |
| 10 | `tests/`, `samples/` | both | Unit, golden, ROM and emulator tests; demo projects | — |

The **command layer** sits between the UI and the model: every edit (move object,
add component) goes through one place that records undo/redo, so editor behaviour can be
tested without a window.

*As implemented in M1.3* (`core/editor`, D-015):
- `gbe::editor::Document` owns the open project and its start scene. All edits are
  methods (`createObject`, `moveObject`, `addComponent`, `setComponentField`, ...). Each
  one stores a whole-scene snapshot instead of a per-command `revert()`.
- Drags and spin-box typing use an edit *session*, so one drag = one undo step.
- The Qt editor (`editor/`) only calls `Document` and redraws on a `documentChanged`
  signal. It holds no scene data of its own besides caches (sprite pixmaps).
- **Play** generates from the in-memory project, not from the saved files. So Play
  needs no save, and the code built is exactly what is on screen. `make` runs on a
  worker thread, so the window stays responsive. On Windows it is started with
  `CreateProcess` and no console window (`_popen` hangs in GUI programs). mGBA is
  started with `QProcess`, and the previous instance is closed first.

The **CLI** uses exactly the same core libraries as the editor. If the CLI can build
a project, the editor can too — and CI can test everything headlessly.

## 3. Editor/runtime boundary

- The editor can be rich and object-oriented (inheritance, strings, dynamic arrays).
- The runtime is small, static and data-oriented. It never parses JSON, never sees
  names it doesn't need, and uses no heap in normal operation.
- Everything "editor-only" (names, hierarchy for organization, prefab inheritance,
  editor gizmos, original PNGs) is **resolved at build time** in the lowering step.
- The runtime can be used without the editor: it is a normal C++ library with headers
  in `runtime/include/gbe/`. A hand-written game can use it directly.

## 4. Project and scene data model *(proposed, D-005)*

### Project folder

```
MyGame/
  MyGame.gbeproj          project settings (JSON)
  assets/                 ORIGINAL assets (PNG, WAV, ...) + .meta sidecar per asset
  scenes/Main.scene       scene (JSON)
  prefabs/*.prefab        prefabs (JSON)
  data/*.asset            ScriptableObject-style data assets (JSON)
  scripts/                USER-OWNED C++ — the generator never overwrites these
  generated/              ALWAYS regenerated, files named gen_* — do not edit by hand
  build/                  compiler output (ignored by Git)
  .gbe/                   editor cache, autosave, recovery (ignored by Git)
  Makefile                scaffolding: created once if missing, then user-owned
```

### Rules

1. **Text, not binary.** JSON with sorted keys, 2-space indent, LF endings, so Git
   diffs are readable and merges are possible.
2. **Stable IDs.** Every object, component, asset and prefab has a random 64-bit ID
   (`"id": "obj_7f3a91c2d4e5b610"`). Renaming never breaks references.
3. **Names are for humans.** Generated C++ identifiers come from names (sanitized,
   deterministic collision suffixes), but references always use IDs.
4. **No binary floats in saved data.** Positions are integers (pixels) or fixed-point
   values stored as exact decimal strings (`"speed": "1.5"`), converted exactly at
   build time. Floats behave differently across machines and break determinism.
5. **Versioned.** Every file has `"format"` and `"formatVersion"`; old files are
   upgraded by explicit migration functions with tests.
6. **`.meta` sidecars** hold import settings (palette mode, bpp, frame size, pivot)
   so the original PNG is never modified.

### Example scene (illustrative)

```json
{
  "format": "gbe.scene",
  "formatVersion": 1,
  "id": "scn_1a2b3c4d5e6f7081",
  "name": "Main",
  "profile": "tiled2d",
  "videoMode": 0,
  "objects": [
    {
      "id": "obj_7f3a91c2d4e5b610",
      "name": "Player",
      "parent": null,
      "components": [
        { "type": "Transform", "id": "cmp_01", "position": [100, 60] },
        { "type": "SpriteRenderer", "id": "cmp_02",
          "sprite": "ast_9e8d7c6b5a493827", "frame": 0, "priority": 1 }
      ]
    }
  ]
}
```

### As implemented in M1.2
- `gbe new` creates `<Name>.gbeproj`, `assets/`, `scenes/Main.scene`, `scripts/`
  (with a README), `generated/`, `Makefile`, `main.cpp`, `.gitignore`. `prefabs/` and
  `data/` come with the features that use them.
- `.gbeproj` keys: `name`, `romTitle` (1–12 characters `A-Z 0-9 _`, written into the
  ROM header by `gbafix`), `startScene` (scene ID).
- Scene keys: as in the example plus `backgroundColor` (`"#RRGGBB"`, the backdrop).
  Only `profile: "tiled2d"` and `videoMode: 0` are accepted so far.
- Components: `Transform` (`position` `[x, y]` or `[x, y, z]`, relative to the parent)
  and `SpriteRenderer` (`sprite` asset ID, `frame` ≥ 0 within the asset's frame
  count, `priority` 0–3, default 1).
- Sprite `.meta`: `id`, `type: "sprite"`, `bpp: 4`; optional `frameWidth` +
  `frameHeight` for a sheet (equal cells, row-major). Omit both for one frame.
  The PNG is the file next to the `.meta`.
- Loading is strict: unknown keys, floats, malformed IDs, duplicate IDs and a missing
  start scene are errors that name the file. Saving uses canonical JSON (sorted keys,
  2-space indent, short number arrays on one line, LF, final newline).

## 5. Component and property metadata *(proposed)*

A **component descriptor** is data describing one component type. Built-in and
custom components use the same mechanism (the engine "eats its own cooking").

```json
{
  "type": "SpriteRenderer",
  "runtimeModule": "sprites",
  "requires": ["Transform"],
  "profiles": ["tiled2d", "isometric", "*"],
  "videoModes": [0, 1, 2, 3, 4, 5],
  "properties": [
    { "name": "sprite",   "kind": "assetRef", "assetType": "sprite", "required": true,
      "doc": "Which imported sprite sheet to draw." },
    { "name": "frame",    "kind": "u16", "default": 0, "doc": "Starting frame index." },
    { "name": "priority", "kind": "u8",  "default": 1, "min": 0, "max": 3,
      "doc": "Draw order relative to backgrounds (0 = in front of everything)." }
  ],
  "comments": {
    "init": "Show sprite '{{sprite.name}}' (frame {{frame}}) on '{{object.name}}'."
  }
}
```

The editor builds the Inspector from `properties`; the validator uses `requires`,
`videoModes`, `min/max`; the generator uses `runtimeModule` and `comments`.

### Script-exposed properties

User scripts are normal C++. Exposed properties are declared with a macro that
compiles to a plain member, and that a small **deterministic scanner** (not a full
C++ parser, not an LLM) can read:

```cpp
// scripts/player_controller.hpp  (user-owned)
struct PlayerController {
    GBE_PROPERTY(gbe::fixed, move_speed, "1.5", "Pixels moved per frame")
    GBE_PROPERTY(gbe::SpriteRef, hurt_sprite, {}, "Shown when damaged")
    void update(gbe::Entity self);
};
```

The scanner only accepts `GBE_PROPERTY(...)` lines with a strict grammar and reports
clear errors otherwise. Alternative (sidecar `.script.json`) and heavyweight option
(libclang) are recorded in `DECISIONS.md` (D-017).

### Runtime representation (no runtime reflection)

- **Entity** = a small integer index (+ generation counter for spawned objects).
- **Component pools** = fixed-capacity static arrays, one per component type,
  sized by the generator from scene contents and declared spawn capacities.
- **Systems** = plain functions called in a fixed order each frame
  (`input → scripts → physics → animation → camera → sprites → commit at VBlank`).
- **Only used modules are compiled.** The generator emits `gbe_config.hpp` with
  `#define GBE_MODULE_SPRITES 1` etc.; unused modules are never built, and
  `-ffunction-sections -Wl,--gc-sections` removes anything unreferenced.
- **Scripts** are dispatched through generated tables/switches, not RTTI.

## 6. Deterministic source and comment generation *(proposed)*

```mermaid
flowchart LR
  A["Project model<br/>(JSON)"] --> V["Validate<br/>(errors, warnings)"]
  V --> L["Lower to Build IR<br/>prefabs flattened, refs → indices,<br/>VRAM/palette slots assigned,<br/>decimals → fixed-point ints"]
  AS["Asset pipeline output<br/>(tiles, palettes, maps)"] --> L
  L --> E["Emitters + templates"]
  E --> F["generated/ files<br/>+ build manifest (hashes)"]
```

- **Build IR** ("intermediate representation") is a plain, fully-resolved data
  structure. Emitters only *print* it; all decisions happen in lowering. This keeps
  templates simple and makes a future alternate backend (e.g. Butano) possible.
- **Templates** describe file shapes (header banner, includes, functions). Small
  logic-less templates (Mustache-style `{{name}}`) for skeletons; a `CodeWriter`
  helper (indentation, comment blocks, array formatting) for large tables.
- **Comments** come from descriptor/template text filled with model data, e.g.:

  ```cpp
  // --- GameObject "Player" (scene "Main") ---------------------------------
  // Starts at pixel (100, 60). The GBA screen is 240x160 pixels, with (0, 0)
  // in the top-left corner.
  ```

- **Determinism rules:** iterate in defined order (scene hierarchy order, then ID);
  no timestamps, usernames, absolute paths or hash-map iteration order in output;
  fixed number formatting; LF endings; the output for the same inputs and engine
  version is byte-identical. Golden-file tests enforce this.
- **Ownership:**
  - `generated/` — wiped and rewritten each build. Every file name starts with
    `gen_` (D-012), e.g. `gen_scene_main.cpp`, and the file starts with a banner:
    "GENERATED by GBA Game Engine from scene 'Main'. Do not edit; changes are lost."
  - `scripts/` — user-owned. The generator may create a *stub* only if the file
    does not exist. Never modified afterwards.
  - `Makefile`, `main.cpp` hook — scaffolding created once if missing; afterwards
    user-owned. If the engine's template changes, the editor offers an update only
    when the stored hash shows the file was never edited; otherwise it shows a warning.
- **Export modes:** ROM-only; source export referencing an installed engine SDK;
  self-contained export (runtime copied in, plus `THIRD_PARTY_LICENSES.txt`).

### As implemented in M1.2
- Pipeline (`core/codegen`): `loadProject` → `lowerProject` (Build IR: OAM entry, tile
  and palette-bank slots, world positions, used runtime modules) → `emitProject`
  (templates) → write `generated/`. Files are written only when their content changes;
  outdated `gen_*` files are deleted; other files in `generated/` cause a warning and
  are left alone.
- Output: `gen_assets.{hpp,cpp}`, `gen_scene_<name>.{hpp,cpp}`, `gen_game.{hpp,cpp}`,
  and `gen_build.mk` (ROM title and `GBE_RUNTIME_MODULES`; the Makefile compiles only
  those runtime modules, instead of the `gbe_config.hpp` idea above).
- Templates: `templates/codegen/*.tmpl` and `templates/scaffold/*.tmpl`, embedded into
  the tools at build time. Rules are in `templates/README.md` (`{{name}}` placeholders,
  an unknown name is an error, `//~ ` lines become a comment paragraph wrapped at 80
  columns).
- Limits checked in lowering: 128 sprites, 16 palette banks, 1024 sprite tiles; sprites
  outside the screen produce a warning.

## 7. Asset pipeline *(proposed)*

PNG → decode (lodepng/stb, permissive) → palette extraction or quantization → tile
slicing (8×8) → 4bpp/8bpp packing → deduplication (incl. flipped tiles for BGs) →
optional compression (BIOS LZ77) → binary blobs + C++ declarations + a **report**
(colors used, tiles, bytes, warnings). Results are cached in `.gbe/` keyed by
content hash + import settings + converter version.

We write our own converter rather than linking grit (GPL-2.0, see `RESEARCH.md`).
grit stays useful as a reference and as an external cross-check in tests.

## 8. Rendering Profiles *(proposed)*

A Rendering Profile is a **bundle** with four parts:

| Part | Example for "Isometric platformer" |
|---|---|
| Descriptor (data) | allowed video modes `[0,1]`, required modules, budgets, coordinate system `iso3d` |
| Editor plugin (PC) | iso grid, elevation brush, height gizmos, depth-order debug view |
| Lowering rules (PC) | bake terrain into BG layers by priority, build collision grid |
| Runtime module (GBA) | world↔screen projection, depth sorting, 3D AABB collision |

A scene picks one profile and one hardware video mode (D-014: the Scene panel adapts to
the profile; only that profile's data is saved and generated); the validator checks the pair
and explains incompatibilities ("Mode 3 has no tile backgrounds; TilemapRenderer
needs Mode 0/1/2 — switch to Mode 0 or use BitmapRenderer").

Phase 1 implements only **`tiled2d`** (Mode 0, sprites). The interface is designed
with isometric and bitmap profiles in mind but they are not built yet.

## 9. How the architecture accommodates long-term features

- **Isometric (architectural priority).** World positions are logical 3D fixed-point
  `(x, y, z)` from the start in the Transform data model (z unused in 2D). Static
  terrain is pre-rendered at build time into tile backgrounds split across BG
  priority layers by height band; dynamic objects are sprites. Depth ordering uses
  **bounding-box topological sorting** (object A is drawn before B if A's 3D box is
  behind B's), not plain screen-Y; sprite-vs-terrain occlusion uses BG priority
  layers and, where needed, generated occluder sprites/window masks. *Hypothesis —
  to be validated by an early prototype spike (ROADMAP S1) with measurements.*
  - *Projection settings (proposed, Omar 2026-11-30).* The projection is data in the
    scene, not a hard-coded "isometric": three **screen-pixel step vectors**, one per
    world axis (e.g. +x = (16, 8), +y = (−16, 8), +z = (0, −8) for 2:1 pixel-art
    isometric; (16, 4) gives a flatter dimetric look). The editor offers a slider
    ("analog" feel) plus presets, but the values snap to **whole pixels**: GBA graphics
    are pixel art on an 8×8 tile grid, and fractional steps would make tile edges
    jagged and objects shimmer as they move. Integer steps also keep the runtime's
    world→screen math exact and deterministic. Tile/metatile size is a multiple of 8
    pixels; the pixel editor draws the matching diamond grid.
  - *Sloped terrain (proposed, Omar 2026-11-30; reference look: Kirby's Dream Course).*
    Terrain is a grid of cells, each with a **height** and a **shape** from a fixed set
    (flat, ramp in 4 directions, outer/inner corners, half-step, ...). The shape defines
    the surface height inside the cell, used by collision ("how high is the ground
    here?") and by depth sorting. Graphics come from a tileset with one tile group per
    shape (imported or drawn), baked into BG layers at build time like flat terrain.
    The S1 spike should include at least one ramp so slopes are tested early.
  - *Procedural generation (proposed).* Two different things, both planned for every
    profile: (1) **build-time** generators, user code run on the PC that writes normal
    scene data (cheap: the result is baked like hand-made scenes); (2) **run-time**
    generation on the GBA (e.g. random levels each play), which needs runtime modules
    that build tilemaps and collision at run time, within VRAM/CPU budgets and with the
    seeded RNG (determinism). (2) comes later and gets its own design record.
- **Software 3D.** A separate runtime module (Mode 4/5 framebuffer or tile-based
  framebuffer), ARM code in IWRAM for inner loops, fixed-point math shared with core.
- **Physics.** Separate optional modules (`aabb2d`, `iso25d`), fixed-point, fixed
  timestep (one step per frame).
- **Lighting.** Palette-based techniques first (palette fades/swaps, BLDCNT/BLDY
  brightness and alpha blending), precomputed at build time where possible.
- **Multiplayer.** Lockstep input synchronization over the link cable fits the GBA
  well (inputs are 2 bytes/player/frame). This requires the **simulation to be
  deterministic from day one**: fixed-point math, fixed update order, seeded RNG,
  input as the only external source. Low-level transport: gba-link-connection (MIT).
- **Audio.** Maxmod (ISC) as a module; others (AAS, MIT) possible.

## 10. Repository structure *(proposed)*

```
gba-game-engine/
  PROJECT.md  README.md  AGENTS.md  CHANGELOG.md  LICENSE (TBD)
  docs/                      documentation (this file, decisions, ...)
  CMakeLists.txt  cmake/     host build (tools + tests; GBA builds use make)
  core/                      UI-independent C++ libraries
    common/ model/ meta/ assets/ codegen/ build/ emu/ editor/   (M1.3 has common,
                             model, assets, codegen, build, editor; each has include/
                             and src/. core/editor = undoable document, no Qt)
  cli/                       gbe command-line tool
  editor/                    desktop app, Qt 6 Widgets (UI only; gbe_editor.exe)
  runtime/                   GBA runtime (C++ subset)
    include/gbe/             public headers
    src/                     implementation, one folder per module
  profiles/                  rendering profile descriptors + plugins
  templates/                 code-generation templates
  third_party/               vendored deps, each with its LICENSE file
  tests/
    unit/ integration/ emulator/   (golden files = samples/*/generated/)
  samples/                   demo projects (also regression tests)
  tools/                     helper scripts
```

## 11. Risks

| Risk | Impact | Mitigation |
|---|---|---|
| Scope far larger than one person + AI can finish quickly | High | Milestones with acceptance criteria; vertical slices; defer aggressively |
| Editor preview diverges from real hardware | High | Preview renders *converted* GBA data; emulator tests compare screenshots; label preview "approximate" |
| Isometric occlusion is harder than expected | High | Early hand-written prototype spike with measurements before committing the design |
| VRAM/palette allocation complexity (static vs spawned objects) | Med | Build-time allocation for static content + simple slot allocators for spawns; reports in editor |
| Readable generated code vs fast generated code | Med | Readable tables + calls into optimized runtime; hot loops live in runtime, not generated code |
| C++ abstractions too slow on ARM7TDMI | Med | Benchmarks in emulator (cycle counters via timers); Thumb in ROM, ARM in IWRAM for hot code |
| Editor UI framework choice proves wrong | Med | All logic in UI-independent `core/`; UI layer is replaceable |
| Toolchain install / PATH conflicts on Windows | Med | Build driver locates devkitARM explicitly via `DEVKITPRO`, never relies on PATH order |
| Determinism breaks (floats, map ordering, paths) | Med | Golden tests, double-generation hash test, no floats in model |
| Licensing mistakes | Med | License inventory in RESEARCH.md; third_party/ keeps license files; export generates notices |
| Limited laptop resources (8 GB RAM) | Low-Med | Prefer lightweight tools (avoid Electron/Qt-sized installs) |
| Naming / trademark collision | Low now | Rename before any public release |

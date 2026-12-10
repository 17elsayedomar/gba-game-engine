# Roadmap

Status legend: ⬜ not started · 🟨 in progress · ✅ done (with test evidence in TESTING.md) · ⏸ deferred

Refinements vs the original brief's phases:
- Phase 1 is split into four small, separately testable steps (M1.0–M1.3).
- Two **research spikes** run early (hand-written prototype ROMs, not engine code)
  because isometric and multiplayer constrain foundational decisions.
- Determinism (needed for lockstep multiplayer) is a rule from Phase 1, not Phase 6.

## Phase 0 — Research and architecture  🟨
- ✅ Workspace and toolchain inventory
- ✅ Library/license research (first pass)
- ✅ Architecture proposal, decision records, documentation set
- ⬜ Omar approves or changes D-002, D-003, D-004, D-005 (and later D-009)
- ⬜ devkitPro installed with GBA Development packages

## Phase 1 — Minimal editor-to-ROM pipeline ("Hello Sprite")

### M1.0 — Toolchain sanity  ✅ (2026-11-24, emulator verified)
Build the devkitPro GBA template and run it in mGBA.
- **Accept:** `make` in a copy of the template exits 0; the `.gba` opens in mGBA; result recorded.
- **Result:** exit 0 in 5.3 s, 55,600-byte ROM, "Hello World!" in mGBA 0.10.3 (`docs/TESTING.md`).

### M1.1 — Hand-written "target output"  ✅ (2026-11-29 emulator verified; 2026-11-30 real-hardware verified)
Write by hand the exact C++ we *want* the generator to produce for one sprite, using a
first tiny runtime (`core`: boot, VBlank wait; `sprites`: OAM shadow + commit).
- **Accept:** sprite visible in mGBA at (100, 60); OAM entry 0 holds Y=60, X=100
  (checked in mGBA's OAM viewer, then automatically once M1.2 tests exist).
- **Why first:** we design the generator's output before writing the generator.
- **Result:** `samples/hello_sprite` (1,348-byte ROM). Picture checked by screenshot;
  OAM read automatically through mGBA's GDB server (`tests/check_oam.py`), earlier
  than planned. Omar confirmed in the sprite viewer and on a real GBA (EZ-Flash IV)
  on 2026-11-30, after one unexplained white screen on the first try.

### M1.2 — Headless pipeline (CLI)  ✅ (2026-11-30 automatically tested + emulator verified; manually tested and reviewed by Omar)
`core/model`, `core/assets` (PNG → 4bpp tiles + palette), `core/codegen`, `core/build`, `cli/`.
- **Accept:**
  1. `gbe new MyGame` creates the documented folder layout.
  2. Importing a ≤15-color + transparent PNG creates an asset and a `.meta` sidecar.
  3. Load → save of a scene is byte-identical (round-trip test).
  4. Generating twice produces byte-identical `generated/` trees (SHA-256 equal), also from a different folder path.
  5. Golden tests: generated files match checked-in expected output.
  6. Asset tests: a known PNG produces exactly the expected tile and palette bytes.
  7. `make` inside the generated project folder, **without the editor**, produces a ROM.
  8. Emulator test: after N frames, OAM entry 0 = (100, 60) and a screenshot matches the reference image.
  9. A PNG with too many colors produces a clear error naming the file and the color count — no crash.
  10. A file in `scripts/` is byte-identical before and after regeneration.
- **Result (2026-11-30, waiting for Omar's review):** all 10 criteria pass in automated
  tests: 1–6, 9, 10 in `gbe_tests` (doctest); 7 and 8 in
  `tests/integration/test_pipeline.py`. For 8, the "screenshot" is a frame rebuilt from
  mGBA's memory by our test renderer (mGBA 0.10.3 cannot capture one from the command
  line), see `docs/TESTING.md`. The generator reproduces `samples/hello_sprite/generated/`,
  which is now the golden output; it differs from the hand-written M1.1 files only in
  formatting (80-column comments, one field per line).

### M1.3 — Minimal editor  ✅ (2026-11-30 automatically tested; 2026-12-03 manually tested by Omar)
Window with Scene viewport, Hierarchy, Inspector, Asset list, Console; Play button.
Also includes Omar's prototype feedback A–D: file name and `*` in the title plus a
"Saved" message; double-click rename; a canvas larger than the GBA screen; wheel zoom in
whole steps, hand tool and scrollbars. Asset deletion and drag-to-create come later.
- **Accept:**
  1. Create project, import PNG, create GameObject, add SpriteRenderer — no code typed.
  2. Drag the sprite in the viewport; Inspector shows integer pixel position; grid snapping works.
  3. Undo/redo of create/move/add-component (automated command-layer tests + manual check).
  4. Save, close, reopen: scene identical.
  5. Play: validate → convert → generate → build → launch mGBA; sprite at the shown position.
  6. Move to (150, 90), Play again: only the position line in the generated scene file changes.
  7. Build errors appear in the Console with file and line.
  8. Measured Play-to-mGBA time on this laptop is recorded (target < 10 s warm).
  9. Resource panel shows OBJ tiles and palette banks used (estimated).
- **Result (2026-11-30, waiting for Omar's review):**
  - 3, 4, 6, 9 and the non-UI part of 1 pass in `gbe_tests` (editor document library
    `core/editor`), 7 in a parser unit test.
  - In the real editor window, driven by the assistant:
    - 5: Play shows the robot where the Inspector said;
    - 7: a broken script shows `file:line: error` in red;
    - Inspector moves, undo, rename and save work.
  - 8: Play-to-mGBA takes 1.91 s on the first build and 1.30 s warm.
  - 2026-12-03: Omar ran "M1.3 editor by hand" steps 1–14 (`docs/TESTING.md`), and
    everything worked. That covers 1 and 2 (dragging and snapping), and the dialogs.
    He skipped step 15 (the build error, 7), which was unclear and has been rewritten;
    7 was already checked in the editor by the assistant.

## Research spikes (hand-written prototypes; can overlap Phase 2)
- **S1 Isometric depth & occlusion** ⬜ — a few blocks at different heights, one
  jumping sprite passing behind/in front; compare screen-Y sort vs bounding-box
  topological sort; measure CPU per frame for 16/32/64 objects.
- **S2 Link-cable lockstep** ⬜ — two mGBA instances via local link; exchange inputs
  with gba-link-connection; verify identical state hashes on both after 10,000 frames.

## Phase 2 — Basic gameplay ⬜
User scripts + `GBE_PROPERTY` scanner, input, movement, Inspector-exposed properties,
basic camera, AABB collision, sample scripts, independent source export.

Split into small milestones like Phase 1. Plan one milestone in detail before starting it.
- **M2.1** ✅ buttons, movement and the first user script;
- **M2.2** ✅ simple animation (multi-frame sheets) + grid spritesheet unpack;
- **M2.3** ✅ camera and a world larger than the screen;
- **M2.4** ✅ box collision (AABB) between objects;
- **M2.5** ✅ exporting a project as plain source code that builds without the engine
  installed, plus sample scripts.
- Later (was listed under M2.2 earlier): sprite *asset* references and object links in
  `GBE_PROPERTY` (int/bool already shipped in M2.1) — candidate for an early Phase 3
  slice or a small M2.6 if needed for samples.

### M2.1 — Buttons, movement, first user script  ✅ (2026-12-06; Omar Play/mGBA + compile-error Console)
**Result:** Acceptances 1–9 met. Runtime (`fixed`, `input`), scanner, Script component,
generator, sample `move_sprite`, editor Script UI + Generated code panel, CLI
`new-script`/`add-script`, golden files, emulator movement test, and Omar's manual
checks (Inspector scripts; Play moves the robot; broken `;` shows
`scripts/player_controller.cpp:…: error` in the Console; warm Play ~1.1 s).
**Goal.** In the editor, attach a `PlayerController` script to the robot and press Play;
in mGBA the D-pad moves the robot. The script's `speed` value appears in the Inspector,
and changing it there changes the speed in the game, without editing code.

**What the user writes** (a stub the editor creates; the file then belongs to the user):
```cpp
// scripts/player_controller.hpp
struct PlayerController {
    GBE_PROPERTY(gbe::fixed, speed, "1.5", "Pixels moved per frame while a direction is held")
    void update(gbe::Object& self);
};
// scripts/player_controller.cpp
void PlayerController::update(gbe::Object& self) {
    if (gbe::input::held(gbe::Key::Right)) self.x += speed;
    // ... Left, Up, Down the same way
}
```

**Parts:**
- *Runtime:*
  - `gbe/fixed.hpp`: 24.8 fixed-point (proposed D-016).
  - `gbe/input.hpp`: buttons read once per frame; `held`, `pressed` (this frame
    only) and `released`.
  - Object positions live in RAM. Each frame the game runs, in a fixed order:
    input, then scripts in scene order, then sprite positions, then copy at VBlank.
- *Core:*
  - A strict scanner reads `GBE_PROPERTY` lines from `scripts/*.hpp` (proposed D-017).
    M2.1 supports `gbe::fixed`, `int` and `bool`.
  - A new component type `Script`, with the script name and its saved values.
    Values are stored as exact text, like `"2.25"`, never as floats.
  - The generator creates one script instance per object, filled with the saved
    values, and an update list.
- *Editor:*
  - In the Inspector: Add Component > Script, then pick a script or create a new one.
    The new-script stub is created only if the file does not exist.
  - The script's values are shown as fields (spin box or checkbox) with the help text
    as a tooltip.
  - Changes are undoable. Scripts are re-scanned when the editor regains focus.
- *CLI:* `gbe new-script <project> <Name>` and `gbe add-script <project> <object> <Name>`.
- *Main loop:* new projects' `main.cpp` calls `gen::update()` every frame. `main.cpp`
  belongs to the user, so for older projects the generator never edits it. Instead, the
  build stops with a clear message showing the one line to add. `samples/hello_sprite`
  (our own file) is updated by hand.
- New sample `samples/move_sprite`: also the golden test and the emulator regression
  test.

**Accept:**
1. Host unit tests for `gbe::fixed`: add, subtract, multiply, compare, and exact
   conversion from decimal text (`"1.5"` → 384). Text that 24.8 can't store exactly is
   an error naming the value (for example `"0.1"`), never silently rounded.
2. The scanner reads properties: type, name, default and help text. A malformed
   `GBE_PROPERTY` line is an error with file and line, shown in the Console. Lines
   without `GBE_PROPERTY` are ignored. Unit tests include bad lines.
3. Without typing code: create the script from the editor, attach it, set `speed` to
   2.25, and undo/redo that change. Save and reopen give the same result.
4. The generated code is deterministic, has template comments that name the script,
   object and values, and matches the `samples/move_sprite` golden files.
5. Emulator test with Right held for 30 frames and `speed` 1.5: the sprite moves
   exactly 45 px. Same test twice gives the same OAM (determinism). The button presses
   are injected through the GDB stub; nothing test-specific is added to the engine.
6. A changed value only changes the generated value line (like M1.3 acceptance 6).
7. A compile error in the user's script shows in the Console with file and line.
   Removing a property that a scene still sets gives a clear warning, not a crash.
8. Runtime rules (D-008): no heap, exceptions or floats. The ROM builds without
   warnings, and the warm Play time stays under 10 s.
9. Manual (Omar): in mGBA the arrow keys move the robot smoothly. Diagonals work, and
   speed 1.5 moves visibly in half-pixel steps (1 px, then 2 px, alternating).
- **Not in M2.1:** screen edges and collision (the script may clamp `x`/`y`
  itself), animation, camera, other property types, creating objects at runtime.
- **Risk resolved (2026-12-03):** buttons are injected through GDB at
  `gbe::input::update` on every call, by symbol name (RESEARCH §3b). The emulator test
  `move_sprite` passes: 3 frames of Right → x 104; 30 frames → x 145; two runs identical.
  Writing the hardware register is ignored by mGBA, so the engine has no test code.

### M2.2 — Simple animation + grid spritesheet unpack  ✅ (2026-12-08; Omar hand-test)
**Result:** Sheets + Frame + runtime `set_frame` + grid unpack + `anim_sprite` (golden +
emulator OAM tile flip). Omar verified Play animation, unpack, any-size sheet import,
asset folders/rename/delete, multi-select, and drag to folder/Scene/Inspector. Post-milestone
polish (key-color punch, Sheets filter) shipped with it.
**Decision:** Inspector rejects out-of-range Frame (does not clamp); changing Sprite
resets Frame to 0 when the old index no longer fits. At runtime, `set_frame` and
`tile_index()` clamp so scripts never point at random VRAM tiles.
**Goal.** Import a sheet of same-size frames; show them in order (or set the frame from
a script / the Inspector). Optionally **unpack** a sheet into separate sprite assets
(like Alfred's Spritesheet Unpacker), so each cell can be used on its own. Pace: start
here; later milestones may be larger when Omar asks to speed up.

**Parts:**
- *Assets:*
  - A sprite `.meta` can store frame size (e.g. 16×16) and frame count for a sheet, or
    stay a single-frame sprite (today's behavior).
  - Converter: cut the PNG into frames of that size; each frame must be a legal GBA
    OBJ size. Shared palette across frames of one sheet.
  - **Unpack (grid):** given cell width/height (and optional padding/margin later if
    needed), write one PNG + `.meta` per non-empty cell into `assets/`. The original
    sheet stays unless the user deletes it. Connected-region / auto-detect unpack
    stays in Phase 3.
- *Runtime / generated:*
  - Each object with a sprite has a current frame index (whole number). Changing it
    picks the matching tile block in OAM for that sprite.
  - Scripts can already expose `int` (M2.1); a tiny sample script or the SpriteRenderer
    field drives the frame.
- *Editor:*
  - SpriteRenderer: Frame field (and clear feedback when out of range).
  - Assets: action to unpack the selected sheet (dialog: cell size).
  - Viewport / Play show the current frame.
- *Sample + tests:* e.g. `samples/anim_sprite` (or extend `move_sprite`) with a short
  cycle; unit tests for convert/unpack; emulator check that the OAM tile index changes
  across frames.

**Accept (draft):**
1. Single-frame sprites still import and build exactly as in M2.1 (no regression).
2. A sheet with N equal cells imports; Frame 0..N-1 draws the right picture; illegal
   cell sizes are errors with a clear message.
3. Unpack with a chosen cell size creates N (or fewer, if skipping empty) individual
   sprites; each builds alone; original sheet unchanged.
4. Inspector Frame is undoable; out-of-range values are rejected or clamped with a
   clear message (decide in implementation, document the choice).
5. Sample + golden/emulator: after K frames of “advance frame”, OAM uses the expected
   tile index; two runs match.
6. Manual (Omar): see animation in mGBA; unpack a sheet in the editor and place one
   of the new sprites.

**Not in M2.2:** object links, sprite asset refs in scripts, animation *clips*
(fps / ping-pong as a built-in), connected-region unpack, camera, collision.

### M2.3 — Camera and a world larger than the screen  ✅ (2026-12-09; Omar Play)
**Result:** `gbe::camera`, `place_sprites` = world − camera, `samples/scroll_camera`
(CameraFollow + distinct Landmark). Unit + emulator PASS; Omar verified Play.
**Goal.** Objects can live outside the 240×160 screen. A **camera** (scroll offset)
chooses which part of the world is shown. Scripts can move the camera (follow the
player, or pan with buttons). Play in mGBA matches that scroll.

**Idea (beginner).** The GBA only draws a 240×160 window. Object `x`/`y` stay **world**
positions (where things really are). The camera is “where the window is looking.”
Each frame, OAM gets `screen = world − camera`. Same as sliding a paper under a
fixed cardboard cutout.

**Parts:**
- *Runtime:*
  - `gbe::camera` (or fields on a small module): `x`, `y` as `gbe::fixed` (D-016).
  - `place_sprites` / sprite commit: OAM X/Y = object world position minus camera
    (integer pixels after fixed→int). Sprites fully off-screen are hidden (or left to
    hardware clip — pick one and document).
  - Scripts can read/write camera (e.g. `gbe::camera::x = self.x - 120`).
  - Loop order stays: input → scripts → … → sprites (camera applied when writing OAM).
- *Core / generate:* no scene “camera object” required for M2.3 — camera is runtime
  state. Optional later: a Camera component. Generated comments explain world vs screen.
- *Editor:* viewport already has a canvas larger than the GBA screen (M1.3). M2.3 does
  **not** add a separate camera gizmo unless it stays tiny; Play is the acceptance.
  Document that object positions in the Inspector are world pixels.
- *Sample:* e.g. `samples/scroll_camera` — player moves with D-pad; camera follows
  (or a second script pans). World markers or extra sprites off the starting screen
  so scrolling is obvious.
- *Tests:* unit test for screen = world − camera; emulator: after N frames of movement,
  OAM positions match expected scrolled values; two runs identical.

**Accept (draft):**
1. With camera at (0,0), behavior matches M2.2 (no regression on `move_sprite` /
   `anim_sprite` OAM when camera is unset/zero).
2. Setting camera to (40, 20) moves every sprite 40 left / 20 up on screen; world
   positions in RAM unchanged.
3. Sample + emulator: camera follows (or pans); OAM reflects scroll; deterministic.
4. Manual (Omar): Play sample; walk/pan so sprites enter from off-screen; Inspector
   still shows world coordinates.

**Not in M2.3:** parallax backgrounds, multiple cameras, camera shake helpers,
tilemaps, collision, locking camera to bounds (script may clamp itself).

**Editor backlog (not M2.3):** Assets Ctrl+wheel icon size; folder icons in the tree.

### M2.4 — AABB collision between objects  ✅ (2026-12-09; Omar Play + Inspector)
**Result:** Acceptances met. `gbe/collision.hpp`, BoxCollider, `bump_walls`, unit +
emulator PASS; Omar verified Play and Inspector size edits.
**Goal.** Objects can have a rectangular **BoxCollider**. Solid colliders block each
other (player cannot walk through a wall). Scripts can ask “do these two overlap?”
for triggers (coins, doors). Play in mGBA matches that behavior.

**Idea (beginner).** Each collider is an invisible rectangle in the world (axis-aligned
bounding box = AABB). Two boxes overlap if they share any area — like two sticky notes
on a desk. After scripts move objects, the engine pushes **solid** movers out of
**static** solids so they no longer overlap. Non-solid colliders never push; they are
only for `gbe::collision::overlaps` checks in scripts.

**Parts:**
- *Runtime (`gbe/collision.hpp`, header-only like camera):*
  - `Rect` + `overlaps(Rect, Rect)` / `overlaps(Object, Object)` using each object's
    `col_w`/`col_h`/`col_ox`/`col_oy` and its `x`/`y` as world (roots; see limit below).
  - Object fields: size, optional pixel offset, `col_solid`, `col_static`.
  - `resolve_solids(objects, n)`: pairwise; static never moves; solid+solid separates
    on the shallowest axis. A few iterations so corners settle.
- *Component `BoxCollider`:* fields `size` `[w,h]`, optional `offset` `[ox,oy]`,
  `solid` (default true), `static` (default false). Needs Transform. Lowering fills
  Object collider fields; scenes with any collider emit `resolve_solids` after scripts
  and before `place_sprites` (loop: input → scripts → physics → camera/sprites).
- *Editor:* Add Component → BoxCollider; Inspector edits size/offset/solid/static;
  Scene View draws a collider outline on the selected object.
- *Sample `samples/bump_walls`:* D-pad player (solid, not static) vs static wall boxes;
  optional non-solid coin that the script detects with `overlaps` and “collects”
  (hide / move off-screen).
- *Tests:* unit tests for overlap + resolve; codegen/golden for sample; emulator:
  walk into a wall and OAM X/Y stops advancing into the wall; two runs identical.

**Accept (draft):**
1. Two AABBs that share area → `overlaps` true; touching edges only → false (or document
   half-open rule and stick to it).
2. Moving solid vs static solid: after `resolve_solids`, they no longer overlap; static
   position unchanged.
3. Sample + emulator: player slides along / stops at walls; coin collect works if present.
4. Manual (Omar): Play `bump_walls`; cannot walk through walls; Inspector/outline match.

**Not in M2.4:** circle/slope collision, velocity/mass, continuous sweep, tilemap
collision, Hierarchy drag of colliders, parented collider world-space resolve (M2.4
uses object `x`/`y` as world — sample objects are roots). Collider gizmos beyond a
simple selection outline.

**Backlog after M2.4 (Omar, 2026-12-09):**
- Other collider shapes (circles; later 3D: boxes, spheres, planes, prisms).
- Scene View: drag handles on the collider outline (Unity-style), not only Inspector.
- Step offset / curb assistance (script example and/or optional component) so a
  slightly wider ledge does not fully block sliding along a wall.
- Editor (carried): Assets Ctrl+wheel icon size; folder icons in the tree.

### M2.5 — Export plain source (build without the editor)  ✅ (2026-12-09; Omar Programmer's Notepad build)
**Result:** `gbe export` / File → Export Source…; unit + pipeline export ROM PASS;
Omar exported, built with Programmer's Notepad, ROM worked.
**Goal.** From a project, produce a **self-contained source folder** someone can zip
and build with only **devkitARM** (no Qt editor, no `gbe` CLI, no engine git checkout).
The exported tree is readable C++: `main.cpp`, `scripts/`, `generated/`, a local
`runtime/` copy, Makefile, short README, and license notices.

**Idea (beginner).** Playing a game in the editor always uses the engine on your PC
(`../../runtime`). Export is “pack a lunchbox”: copy the recipes you wrote (`scripts/`),
the oven’s output (`generated/`), and a slice of the kitchen (`runtime/`) into one
folder so a friend with only the GBA compiler can run `make`.

**Parts:**
- *Core:* `exportSource(project, outDir)` — run generate → copy `main.cpp`, `Makefile`
  (with `GBE_RUNTIME := runtime`), `scripts/`, `generated/`, used runtime modules’
  sources + all `runtime/include/`, write `README.md` + `THIRD_PARTY_LICENSES.txt`.
  Refuse to export into the project root or a non-empty dirty path (or require empty /
  `--force`). Deterministic file set (sorted copy).
- *CLI:* `gbe export <project> <folder>`.
- *Editor (thin):* File → Export source… (pick folder); Console reports success/path.
- *Makefile:* exported Makefile must not rely on `../../runtime` from the monorepo.
- *Sample scripts:* ensure at least one sample’s scripts (e.g. `PlayerController`) ship
  in the export and remain clearly “yours”; optional tiny `EXPORT.md` in samples
  pointing at the command.
- *Tests:* unit — export of `move_sprite` or `bump_walls` to a temp dir contains
  expected paths and a Makefile with local runtime; integration — `make` in the
  export dir (DEVKITARM set) produces a `.gba`; optional emulator smoke (same OAM
  as in-repo build). Two exports of the same project → identical trees (or identical
  file hashes).

**Accept (draft):**
1. `gbe export samples/move_sprite <tmp>` creates a buildable tree; no `.gbeproj`
   required to build.
2. From that folder, `make` with only DEVKITARM succeeds; ROM runs (emulator or
   Omar Play of the exported ROM).
3. `scripts/` in the export match the project (user-owned; not regenerated).
4. README explains: need devkitPro, `make`, open the `.gba` in mGBA.
5. Manual (Omar): Export from CLI or editor; build the folder; see the game in mGBA.

**Not in M2.5:** SDK-referencing export (engine installed elsewhere) as a second mode
(can add a flag later); ROM-only zip; stripping comments; publishing to itch.io;
re-importing an export back into the editor.

## Phase 3 — Graphics and level tools ⬜
Connected-region spritesheet detection with manual correction (grid unpack moved up
to M2.2), pixel editor, palette editor, richer animation clips, tilesets, tilemaps,
asset optimization.

Split like Phase 2. Plan one milestone before starting it.
- **M3.1** ✅ first background tilemap (PNG → tiles+map; editor + Play) — Omar verified 2026-12-09;
- **M3.2** ✅ richer animation clips (SpriteAnimator hold/mode) — Omar verified 2026-12-09;
- **M3.3** ⬜ pixel / palette editors (or connected-region unpack) — order TBD with Omar.
- Also candidate early: `GBE_PROPERTY` object links + sprite asset refs (Phase 2 leftover).

### M3.1 — Background tilemap (first slice)  ✅
**Goal.** A scene can show a **tiled background** behind sprites. First slice: import
a background PNG → build tiles + map at generate time → Play shows BG0 under sprites.

**Idea (beginner).** Sprites are stickers; a tilemap is wallpaper made of repeating
8×8 stamps. The GBA draws backgrounds from tile VRAM + a map of which stamp goes
where. We fill that from the project instead of leaving a flat backdrop color only.

**Hardware (Mode 0, regular BG0, 4bpp) — decided for M3.1:**
- Charblock **0** at `0x06000000` for BG tiles (sprites stay in OBJ VRAM `0x06010000`).
- Screenblock **28** (near end of BG VRAM) for a 32×32 map (2 KiB); scroll (0,0).
- BG palette: first 16 colors of BG palette RAM (entry 0 = backdrop still via
  `set_backdrop_color`, or tileset color 0).
- DISPCNT: Mode 0 + BG0 + OBJ (1D). BG0CNT: 4bpp, size 256×256, charbase 0, screenbase 28.
- Priority: BG0 behind sprites (sprite priority 1 as today).

**Parts:**
1. *Runtime `gbe/bg.hpp` (+ `.cpp` if needed):* `load_tiles`, `load_palette`,
   `load_map` (32×32 u16 entries), `enable_bg0` / wire into `configure_video`.
2. *Converter:* PNG (w,h multiples of 8) → unique 8×8 4bpp tiles + 32×32 (or clipped)
   map with dedupe; ≤1024 unique tiles for charblock 0 (prefer << that for demos).
3. *Project:* asset type or scene field pointing at a BG image / tileset; lowering
   emits `gen` data + load calls in scene `load()`.
4. *Sample `samples/tile_bg`:* static BG + existing robot sprite; emulator checks
   a BG VRAM / palette fingerprint or visible compose later.
5. *Editor (thin for M3.1):* import BG image / assign on scene; painting deferred.

**Accept (draft):**
1. Sample ROM: patterned BG visible behind the robot in mGBA.
2. Unit: converter dedupes identical tiles; map indexes are stable.
3. Omar Play: sees the background under the sprite.

**Not in M3.1:** affine BG, multiple layers, animated tiles, map painter UI, scroll
camera on BG, iso tilemaps (Phase 5), collision from tiles.


### M3.2 — Richer animation clips  ✅
**Goal.** Multi-frame sprites can play at a chosen speed and direction **without** a
script loop calling `set_frame` every frame. Clip data (fps, ping-pong / loop) lives
on the asset or a small component; the runtime advances the frame.

**Idea (beginner).** M2.2 already stores several frames in one PNG. Today a script
must flip frames by hand. M3.2 is a wind-up toy: set the speed once, and it keeps
walking through the frames (and can bounce back for ping-pong).

**Parts (draft):**
1. *Data:* clip fields — frame rate (or delay), play mode (once / loop / ping-pong),
   optional start/end frame. Prefer asset `.meta` or a tiny `SpriteAnimator` component.
2. *Runtime:* advance frame from `update` (or generated scene update) using `fixed` time
   or frame counters; call existing `set_frame` / `tile_index`.
3. *Editor:* Inspector fields + Scene View scrub or play preview (thin for first slice).
4. *Sample:* extend `anim_sprite` (or a new sample) so idle walk uses clip data, not a
   script `set_frame` loop.

**Accept (draft):**
1. Play: sheet animates at the chosen fps with loop or ping-pong.
2. Unit: frame index sequence for a known fps/mode is stable.
3. Omar Play verifies.

**Not in M3.2:** full timeline editor, multiple named clips per sheet, blend trees.

## Phase 4 — Reusable authoring ⬜
Prefabs (nested, variants, overrides), custom components, data assets, state machines, events.

## Phase 5 — Isometric engine ⬜ (architectural priority; informed by S1)
Requested by Omar (2026-11-30), details in `docs/ARCHITECTURE.md` section 9:
- Per-scene/project tile size for iso tiles (and for `tiled2d` metatiles), in whole 8-pixel hardware tiles.
- Import iso tile graphics, or draw them in the pixel editor (Phase 3) with an iso grid overlay.
- Adjustable axonometric projection (isometric, dimetric, ...) with a slider that snaps
  to whole-pixel steps, plus presets (2:1 "pixel-art isometric" default).
- Sloped terrain (ramps, corners, half-steps) for a smooth, *Kirby's Dream Course*-like
  look instead of plain blocks; collision and depth sorting must understand slopes.
- Procedural scene generation for advanced users, in every profile (see ARCHITECTURE section 9).

## Phase 6 — Multiplayer ⬜ (informed by S2)

## Phase 7 — Advanced rendering and physics ⬜
Other video modes, affine/Mode 7 profile, bitmap profile, software 3D, lighting.

## Phase 8 — Advanced tools ⬜
Visual scripting, debugger integration, profiler, importers, more backends.

## Deferred
- Wireless Adapter, single-cartridge MultiBoot (after Phase 6).
- Embedded emulator inside the editor (after external-mGBA workflow is solid). Omar
  asked for this (2026-11-30): an mGBA panel docked in the editor that Play builds into.
  Likely route: link libmgba (MPL-2.0; license review first) and draw its frames in a Qt
  widget; this also lets the editor show live OAM/VRAM. M1.3's Play launches external mGBA.
- Two-way sync of hand-edited generated code (not promised).

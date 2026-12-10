# Learning Guide

Plain-language explanations of the ideas behind GBA Studio. Each chapter follows the
same pattern: the problem → the idea → an analogy → a tiny example → how our engine
uses it → the proper terms → where to find it in our code.

Chapters are added as the features they explain are built.

---

## 1. What is a game engine, an editor and a runtime?

**Problem.** Every GBA game needs the same boring jobs: turn pictures into numbers
the GBA understands, put sprites on screen, read buttons, wait for the screen to
finish drawing. Writing those again for every game is slow and error-prone.

**Idea.** Split the work into two programs:
- The **editor** runs on your PC. It's where you *design* the game: drag a character
  onto the screen, pick its picture, set its speed.
- The **runtime** runs on the GBA. It's the small set of code that *does* the boring
  jobs while the game plays.

**Analogy.** The editor is an architect's drawing table; the runtime is the
construction crew. The architect never goes to the building site — the drawings
(files) carry all the instructions.

**In our engine.** The "drawings" are generated C++ files plus converted picture
data. devkitARM compiles them together with the runtime into a `.gba` ROM.

**Terms.** *Host* = your PC. *Target* = the GBA. *Toolchain* = compiler + linker +
helpers (devkitARM). *Build* = turning source files into a ROM.

**Where.** `editor/` (editor), `runtime/` (runtime), `core/` (the code that turns the
drawings into files). Nothing is written yet — see `docs/ARCHITECTURE.md`.

---

## 2. How the GBA draws pictures (tiles, sprites, palettes)

**Problem.** The GBA has very little memory. A full-screen picture with real colors
is 240 × 160 × 2 bytes = 76,800 bytes — most of the video memory.

**Idea: reuse small pieces.** Most game graphics are built from **tiles**: tiny
8 × 8 pixel squares. A grass tile used 200 times is stored once.

**Idea: paint-by-numbers.** Instead of storing a full color for every pixel, each
pixel stores a small **number** that points into a **palette** (a list of colors).
With 16-color palettes, a pixel needs only 4 bits (half a byte) — this is called
**4bpp** ("4 bits per pixel"). Color number 0 means "see-through".

**Analogy.** A paint-by-numbers kit: the picture says "1, 1, 3, 2", and the lid of
the box says 1 = green, 2 = brown, 3 = blue. Change the lid and the whole picture
changes color — that's how palette tricks (like flashing when hurt) work for free.

**Tiny example.** One 8 × 8 tile at 4bpp = 64 pixels × 4 bits = 32 bytes.

**Two kinds of things on screen:**
- **Backgrounds**: big grids of tiles (levels, scenery). Up to 4 layers in Mode 0.
- **Sprites** ("objects", OBJ): small movable pictures made of tiles (characters,
  enemies). Up to 128 at once. Their settings live in **OAM** (Object Attribute
  Memory): position, size, which tiles, which palette.

**In our engine.** When you import a PNG, the asset pipeline finds its colors, builds
a palette, cuts it into 8 × 8 tiles and packs them as 4bpp. The editor shows you the
*converted* result so you see what the GBA will really show.

**Terms.** *Tile*, *palette*, *palette bank* (one of 16 groups of 16 colors),
*4bpp/8bpp*, *VRAM* (video memory), *OAM*, *OBJ*.

---

## 2b. Why sprite colors get "mixed up" (and why the engine plans palettes for you)

**The symptom** (Omar hit this): a downloaded sprite demo looks right, but after adding
your own sprites the colors are wrong — and changing the code scrambles them a
*different* way each time.

**Why it happens.** Remember paint-by-numbers: a tile only stores *numbers*; the
palette says what color each number is. A converter tool turns each PNG into tiles
**plus its own palette**, and it numbers that image's colors starting from 0 in its own
order. Two PNGs converted separately might both say "color 3" — one means *red*, the
other means *blue*.

The GBA has only one set of sprite palettes (at address `0x05000200`). If the program
loads only one image's palette — or loads each image's palette to the *same* place so
the last one wins — then every other sprite is painted with the wrong "lid".
Change which palette gets loaded last, and the colors scramble a different way.

**Tiny example.**

| | Image A's palette | Image B's palette |
|---|---|---|
| index 1 | skin | green |
| index 2 | brown | yellow |
| index 3 | red | blue |

If only A's palette is loaded, B's green shirt (index 1) appears skin-colored.

**The three standard fixes:**
1. **One palette bank per sprite (4bpp).** The sprite palette area holds 16 banks of
   16 colors. Copy A's palette to bank 0 and B's to bank 1 (bank *n* starts at
   `0x05000200 + n × 32` bytes), then set each sprite's palette-bank number in OAM
   attribute 2 (bits 12–15).
2. **One shared palette.** Convert all sprites *together* so they agree on numbering
   (grit, gfx2gba and bmp2gbtile can merge palettes).
3. **Hand-arranged palette** — what the Tonc-based sprite video does: plan in advance
   which colors live at which index for every sprite.

Other common causes worth checking: copying the palette to the **background** palette
(`0x05000000`) instead of the sprite one; a 4bpp/8bpp mismatch between the converter
and OAM attribute 0 bit 13 (this usually garbles the shapes too); the converter
reordering colors so that index 0 (always transparent) is no longer the background color.

**In our engine.** The asset pipeline decides palette banks at build time for every
sprite in the scene, rewrites each image's tile numbers to match, and the generated
code sets the bank in OAM for you. The editor shows how many of the 16 banks are used
and warns when two sprites can't share. You never have to line up palettes by hand —
but the generated code comments show exactly which bank each sprite got, so you can
see how it works.

### Related: the mysterious sprite in the top-left corner
Kyle Halladay's tutorial mentions "weird artifacts in the top-left corner" when using
tile slot 0. The cause: OAM starts out as all zeros, and an all-zero OAM entry is a
*visible* 8×8 sprite at (0, 0) that uses tile 0. All 127 unused sprites stack there.
The fix is to **hide every sprite at startup** (set attribute 0 bit 9, the "disable"
bit), then show only the ones you use. Our runtime does this in `gbe::sprites::init()`
(`runtime/src/sprites/sprites.cpp`).

---

## 2c. Your first sprite, step by step (M1.1, `samples/hello_sprite`)

**Problem.** Showing one picture on the GBA needs four things to agree: the tiles,
the palette, the sprite table (OAM) and the display settings. Miss one and you see
nothing, white, or wrong colors.

**The recipe** (this is what `gen_scene_main.cpp` does, in this order):
1. **Screen still blank.** After the boot logo the GBA shows white ("forced blank").
   While it is blank, video memory can be written at any time.
2. **Copy the tiles** to sprite VRAM (`0x06010000`) → `sprites::load_tiles`.
3. **Copy the palette** to a sprite palette bank (`0x05000200 + bank × 32`) →
   `sprites::load_palette`. Tiles and palette must come from the *same* conversion.
4. **Fill the sprite's OAM entry**: position, size, first tile, palette bank →
   `sprites::set` + `sprites::commit`.
5. **Switch the display on**: mode 0, sprite layer on, 1D tile layout →
   `configure_video`. This also ends the white screen.

**Shadow OAM — why the game doesn't write OAM directly.** The display reads OAM
while it draws each line. Changing it mid-picture can show a sprite half at the old
place, half at the new. **Analogy:** a stage manager writes changes on a notepad
during the scene and swaps the actors' marks only while the curtain is closed. The
notepad is the *shadow OAM* (1 KB in fast RAM); the closed curtain is **VBlank**,
the short pause after each frame (lines 160–227 of `VCOUNT`). `main.cpp` does
`wait_for_vblank()` then `gen::vblank()` (which calls `commit()`) every frame.

**One OAM entry = three 16-bit numbers.** Our robot's entry, as the automatic test
reads it from the emulator:

| Attribute | Value | Bits that matter |
|---|---|---|
| attr0 | `0x003C` | bits 0–7 = Y = 60; bits 14–15 = shape 0 (square); bit 9 = 0 (visible) |
| attr1 | `0x4064` | bits 0–8 = X = 100 (`0x64`); bits 14–15 = size 1 → `0x4000` |
| attr2 | `0x0400` | bits 0–9 = tile 0; bits 10–11 = priority 1 → `0x0400`; bits 12–15 = bank 0 |

A hidden entry is `attr0 = 0x0200` (bit 9 set).

**How a tile row is stored (4bpp).** One row of 8 pixels = 8 palette numbers of 4
bits = one 32-bit word. The **leftmost pixel is the lowest 4 bits**, so in hex the
row reads *backwards*. The robot's top-left tile, row 0, is `0x10000000`: only the
last digit is non-zero → only the **rightmost** pixel (pixel 7) has color 1 (red,
the antenna). The tile to its right starts with `0x00000001`: its **leftmost** pixel
is red. Together they make the 2-pixel antenna in the middle of the 16-pixel sprite.

**1D tile layout.** A 16×16 sprite is 2×2 tiles. In 1D mode the hardware expects
them one after another in reading order: top-left (0), top-right (1), bottom-left
(2), bottom-right (3). The converter (`tools/png_to_gba_reference.py`) writes them
in that order.

**Colors.** The GBA has 5 bits per channel, so a PNG color (0–255) is divided by 8:
red 220 → 27. `rgb15(r, g, b)` packs them as `0bbbbbgggggrrrrr`.

**Exercises.**
1. In `gen_scene_main.cpp`, change `.x = 100` to `.x = 200`, rebuild, and predict
   attr1 before checking it in mGBA's sprite viewer.
2. Change `.palette_bank = 0` to `1` (without loading a palette into bank 1). What
   do you see, and why? (Hint: §2b.)
3. Comment out the `sprites::init()` call in `gen_game.cpp`. What appears in the
   top-left corner? Count how many sprites are stacked there.
Undo your changes afterwards (or `git checkout samples/hello_sprite`).

**Terms.** *Forced blank*, *VBlank*, *shadow OAM*, *OAM attribute*, *1D mapping*,
*BGR555*, *nibble* (4 bits).

---

## 3. The GBA's memory, in one picture

| Area | Size | Think of it as |
|---|---|---|
| ROM (cartridge) | up to 32 MB | A big library you can read but not write |
| EWRAM | 256 KB | A large but slow desk |
| IWRAM | 32 KB | A tiny, very fast desk — put the hottest work here |
| VRAM | 96 KB | The painter's canvas and tile storage |
| OAM | 1 KB | The list of where each sprite is |
| Palette RAM | 1 KB | The paint-by-numbers color lids |

**Why it matters for us.** The engine decides at **build time** which tiles go where
in VRAM and which palette bank each sprite uses, so the editor can show you exactly
how full each memory area is *before* you run the game.

---

## 4. What is code generation, and why "deterministic"?

**Problem.** Converting art to C arrays, writing declarations, setting up sprites —
by hand, every time something changes.

**Idea.** A program (the **generator**) reads your project and *writes the C++ for you*.

**Analogy.** A mail-merge letter: one template ("Dear {{name}}") + a list of names =
many finished letters. Our templates say things like "place {{object}} at ({{x}}, {{y}})".

**Tiny example.** The project says: Player at (100, 60). The generator writes:

```cpp
// GameObject "Player" (scene "Main") starts at pixel (100, 60).
// (0, 0) is the top-left corner of the 240x160 screen.
{ .x = 100, .y = 60, .sprite = &asset_player_png },
```

**Deterministic** means: same project in → *exactly* the same files out, every time,
on every computer. No randomness, no dates, no AI. That lets us test the generator
by comparing its output with a saved "correct answer" file (a **golden file**).

**Where.** `core/codegen/` and `templates/` (since M1.2, see section 4b).

---

## 4b. The pipeline from scene file to ROM (M1.2)

**Problem.** "Read the project, write C++" is too big to do in one step. If the
same function both *decides* things (which tile number does the robot get?) and
*prints* text, it becomes hard to read and hard to test.

**Idea.** Split the work into stations, like an assembly line. Each station does
one job and hands a simple result to the next one:

```
.gbeproj + .scene + .meta + PNG
   │ 1. load       core/model      text → C++ structs (strict: typos are errors)
   │ 2. convert    core/assets     PNG → 4bpp tiles + 16-color palette
   │ 3. lower      core/codegen    decide everything: OAM entry 0, tiles 0–3,
   │                               palette bank 0, world position (100, 60)
   │ 4. emit       core/codegen    print the decisions through templates
   ▼ 5. write      generated/gen_*  only files whose text changed
make → ROM
```

**Analogy.** A restaurant: the waiter takes the order (load), the prep cook cuts
the vegetables (convert), the chef decides what goes on which plate (lower), and
the plating station only arranges what it is given (emit). The plating station
never decides the recipe.

**Proper terms.**
- **Build IR** (intermediate representation): the chef's finished plan, the result
  of step 3. A plain struct where every number is already decided
  (`core/codegen/include/gbe/codegen/build_ir.hpp`).
- **Lowering**: turning the friendly project ("Player uses robot.png") into that
  low-level plan ("OAM entry 0, first tile 0, bank 0") (`lowering.cpp`).
- **Emitter + template**: the printer. `templates/codegen/scene_object.tmpl`
  contains text with holes such as `{{x}}`; the emitter fills the holes.
- **Canonical JSON**: a single fixed way to write a file (sorted keys, same
  spacing, LF line ends). Load then save gives the same bytes, so Git diffs show
  only real changes.
- **Golden file**: a saved, checked "correct answer". The test regenerates
  `samples/hello_sprite` and compares every byte with `generated/`. If you change a
  template on purpose, you regenerate and review the diff, like updating an answer key.

**How it is tested in the emulator.** The test runs the ROM in mGBA until frame 10,
reads palette, sprite tiles and OAM out of the emulator's memory, and redraws the
picture in Python the way the GBA would. That picture is compared pixel by pixel
with a reference image (`tests/emulator/gba_probe.py`).

**Exercises.**
1. Open `samples/hello_sprite/scenes/Main.scene`, change `[100, 60]` to `[150, 90]`,
   run `gbe generate samples\hello_sprite`, and use `git diff` to see which lines
   in `generated/` changed. (Undo it afterwards with `git checkout -- samples/hello_sprite`.)
2. Add a word to a `//~` line in `templates/codegen/scene_object.tmpl`, rebuild
   `gbe`, run `gbe_tests.exe`, and read how the golden test reports the difference.
   Then undo your change.
3. Make a PNG with 16 colors and import it with `gbe import`. Read the error.

---

## 4c. How the editor works inside (M1.3)

### Undo with snapshots

**Problem.** Every edit (move, rename, add component) must be undoable. If each
kind of edit needs its own hand-written "undo" code, one small mistake there
quietly breaks the scene.

**Idea.** Before changing the scene, keep a full copy of it. Undo means "put the
copy back".

**Analogy.** Saving a copy of a drawing before each brush stroke, instead of
trying to un-paint the stroke.

**Small example.** The robot is at (100, 60). You drag it. Before the first
mouse move the editor stores "scene with robot at (100, 60)". During the drag
there are about 60 tiny moves, but they belong to one *session* (one drag), so
they become **one** undo step. Ctrl+Z restores the stored copy, and the robot
jumps back to (100, 60).

**Proper terms.**
- **Undo stack / redo stack**: two lists of stored copies.
- **Snapshot**: one stored copy.
- **Merging**: folding the small moves of one drag into one step.
- The classic alternative is the **Command pattern**: each edit is an object with
  `apply()` and `revert()`. See D-015 for why snapshots were chosen for now.

**Where in the code.** `core/editor/src/document.cpp`, function `Document::edit`.
"Unsaved changes" (`*` in the title) compares the scene's text with the text that
was last saved (`isModified`).

### Panels and signals

Every panel (Hierarchy, Inspector, viewport) reads from the same `Document`. When
something changes, `EditorState` sends a Qt **signal** `documentChanged`, and each
panel redraws itself. The panels never talk to each other directly. That is why
renaming in the Hierarchy also updates the Inspector and the label in the viewport.
Analogy: a school loudspeaker announcement instead of passing notes to every class.
(`editor/editor_state.hpp`.)

### Play without saving, and why `make` runs on a thread

- Play generates code from the scene **in memory**, so you can try a change without
  saving it. It is also undoable afterwards.
- `make` takes about a second. If the window waited for it, it would freeze. So
  `make` runs on a second **thread** (a worker that runs at the same time). The
  worker passes each output line back to the window's thread, which adds it to the
  Console (`editor/play_controller.cpp`).
- The compiler's error lines look like `scripts/broken.cpp:3:13: error: ...`, which
  means file, line, column, message. `core/build/src/build_log.cpp` splits them into
  those four parts, so the Console can show them in red and open the file.

**Exercises.**
1. Drag the robot, then press Ctrl+Z once. Count how many undo steps one drag made.
2. Type a new X in the Inspector and press Play without saving. Does mGBA show the
   new position? Now close the editor: it asks whether to save. Why?
3. Put a typo in a file in `scripts/` and press Play. Double-click the red line.

---

## 5. Fixed-point numbers (preview — used from Phase 2)

**Problem.** The GBA has no hardware for decimal numbers like 1.5. Software decimal
math ("floating point") is very slow there.

**Idea.** Store numbers as whole numbers that secretly count *fractions*. If we agree
"1 unit = 1/256 of a pixel", then 1.5 pixels is stored as 384 (1.5 × 256).
Adding is normal integer adding. Multiplying needs one extra step: multiply, then
divide by 256 (a fast bit-shift `>> 8`).

**Analogy.** Counting money in cents instead of dollars: $1.50 is just 150 cents,
and you never need a decimal point.

**Terms.** This format is called **24.8 fixed-point** (24 bits for the whole part,
8 bits for the fraction).

---

## 6. Sprite sheets (several pictures in one PNG)

**Problem.** A walk cycle is many similar pictures. Importing each as its own file
is tedious, and each file would get its own 16-color palette bank on the GBA
(we only have 16 banks).

**Idea.** Put the pictures in a grid in one PNG — a **sprite sheet**. Tell the
engine the size of one cell (`frameWidth` × `frameHeight` in the `.meta`). The
converter cuts the sheet into **frames**, builds **one shared palette**, and
stores every frame's tiles one after another. The SpriteRenderer's `frame` picks
which block of tiles the hardware shows.

**Analogy.** A flip-book: one stack of pages (the sheet), and a page number (the
frame index) that says which drawing you see right now.

**Tiny example.** A 32×16 PNG with `frameWidth`/`frameHeight` 16 → two 16×16
frames. Frame 0 uses tiles 0–3; frame 1 uses tiles 4–7 (each 16×16 needs four
8×8 tiles).

**In our engine.** Omit the frame keys for a normal one-picture sprite. Set both
for a sheet. The Inspector's **Frame** field picks the starting cell (undoable;
out of range is rejected, not clamped). The viewport shows that frame. In a
script, call `self.set_frame(n)` (or assign `self.frame`) — `place_sprites()`
updates the OAM tile each frame. Out-of-range values are **clamped** at runtime
so the game never shows random tiles. To split a sheet into separate sprite files
(Assets → **Unpack…**), pick a cell size; empty cells are skipped and the original
sheet stays.

**Tiny script** (see `samples/anim_sprite/scripts/frame_cycle.cpp`):
```cpp
void FrameCycle::update(gbe::Object& self) {
    if (++tick_ < hold) return;
    tick_ = 0;
    self.frame = static_cast<gbe::u16>(self.frame == 0 ? 1 : 0);
}
```
`hold` is a `GBE_PROPERTY` so you can change the speed in the Inspector.

**Terms.** *Frame* = one cell. *Sprite sheet* / *atlas* = the whole grid PNG.
*OAM tile index* = which 8×8 tile block that sprite entry starts at.

**Where.** `.meta` in `core/model`; cutting in `core/assets/sprite_converter`;
`frame` → tile in `core/codegen`; `gbe::Object::set_frame` in `runtime/include/gbe/object.hpp`;
Inspector/viewport in `editor/`.

---

## 7. Camera (looking at a bigger world)

**Problem.** The GBA screen is only 240×160 pixels. A level is often larger. If
object positions meant “pixels on the screen,” nothing could exist off the edges.

**Idea.** Keep two ideas separate:
- **World** position — where the object really is (`self.x` / `self.y`).
- **Camera** — the top-left corner of the window looking at the world
  (`gbe::camera::x` / `y`).

Each frame: **screen = world − camera**. That number goes into OAM.

**Analogy.** The screen is a cardboard cutout. Sliding the paper (the world)
underneath is the same as moving the camera the other way.

**Tiny example.** Player at world (145, 60), camera at (33, −12) → drawn at
(112, 72) — near the middle of the screen.

**In our engine.** `place_sprites()` subtracts the camera. Scripts assign
`gbe::camera::x` / `y` (see `samples/scroll_camera`). Scene load calls
`gbe::camera::reset()` so each Play starts at (0, 0). The Inspector still shows
**world** coordinates.

**Terms.** *World space* vs *screen space*. *Camera* / *scroll offset*.

**Where.** `runtime/include/gbe/camera.hpp`; generated `place_sprites` in
`core/codegen/src/emit.cpp`.

---

## 8. Box collision (AABB)

**Problem.** Moving sprites can walk straight through walls unless something stops them.

**Idea.** Give objects an invisible **axis-aligned box** (AABB = rectangle with sides
parallel to the screen). After scripts move things, the engine checks pairs of
**solid** boxes. If they overlap, it pushes the moving one out along the shortest
direction. Boxes marked **static** (walls) never move. Boxes with `solid = false` are
**triggers**: they do not push, but a script can still ask `gbe::collision::overlaps(a, b)`.

**Analogy.** Two sticky notes on a desk. If they cover the same spot, they collide.
Touching only along an edge does not count (our edges are exclusive).

**Tiny example.** Player box 16×16 at x=90; wall 16×16 at x=100 → overlap 6 px →
player pushed to x=84. See `samples/bump_walls`.

**In our engine.** Add Component → **BoxCollider**. Loop order: input → scripts →
`resolve_solids` → place sprites. M2.4 uses each object's `x`/`y` as world (root
objects; parented colliders come later).

**Terms.** *AABB*, *solid*, *static*, *trigger*, *penetration*.

**Where.** `runtime/include/gbe/collision.hpp`; `BoxCollider` in lowering + Inspector;
generated `resolve_solids` call in `core/codegen/src/emit.cpp`.

---

## 9. Background vs sprite priority (who is in front?)

**Problem.** You turn on a tilemap background and suddenly your sprite vanishes in
Play, even though the editor still shows it.

**Idea.** The GBA draws layers by a **priority** number from 0 to 3. **Lower number =
drawn in front.** Backgrounds and sprites each have their own priority. If they tie,
the sprite wins.

**Analogy.** Stacking clear plastic sheets on a desk. Sheet “0” is on top of the pile;
sheet “3” is at the bottom. Wallpaper should be sheet 3; the character sticker should
be a lower number so it sits on top.

**Tiny example.** BG0 at priority 0 + sprite at priority 1 → wallpaper covers the
robot (what broke `tile_bg` at first). BG0 at priority 3 + sprite at priority 1 →
robot on top of the checkerboard.

**In our engine.** `setup_bg0()` writes BG0CNT with priority **3**. SpriteRenderer
still defaults to priority **1**. Change a sprite’s priority in the Inspector if you
want something behind another sprite (not behind the wallpaper by accident).

**Terms.** *Layer priority*, *BG0CNT*, *OAM attr2 priority*.

**Where.** `runtime/include/gbe/hw.hpp` (`kBg0cntPriority`); SpriteRenderer `priority`
field; `runtime/include/gbe/sprites.hpp`.

---

## 10. SpriteAnimator (flip-book without a script loop)

**Problem.** A sheet has several pictures, but making them play meant writing a script
that counts frames and calls `set_frame` (like the old FrameCycle sample).

**Idea.** Attach a **SpriteAnimator**: set how long each picture stays (**hold**),
whether it **loops**, **ping-pongs**, or plays **once**, and whether it is **playing**.
The engine advances the frame for you every update.

**Analogy.** Winding a music-box drum instead of turning each peg by hand.

**Tiny example.** Two-frame sheet, hold = 2 → show frame 0 for two game frames, then
frame 1 for two, then back (loop). At ~60 Hz that is about 15 picture changes/sec.

**In our engine.** Add Component → SpriteAnimator. Sample: `samples/anim_sprite`.
Scripts can still set `self.frame` or clear `self.anim_playing` to pause.

**Terms.** *Hold*, *ping-pong*, *clip*.

**Where.** `runtime/include/gbe/animation.hpp`; Object `anim_*` fields; codegen emits
`advance_all` when any object has the component.

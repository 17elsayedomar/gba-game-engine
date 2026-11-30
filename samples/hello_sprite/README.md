# hello_sprite — milestone M1.1 "target output"

One 16×16 robot sprite at pixel (100, 60) on a sky-blue background.

This sample is the **answer key for the code generator**. Everything in
`generated/` was written by hand in exactly the form the generator must produce
in M1.2 (same file names, banners, comments and order). `scenes/Main.scene` is the
scene that the generator will read to produce them. Until M1.2 exists, edit both
together. After M1.2, `generated/` becomes real generator output and must not be
edited by hand.

| Path | Role |
|---|---|
| `scenes/Main.scene` | The scene (input to the generator), draft format from `docs/ARCHITECTURE.md` |
| `assets/robot.png` | Original image (5 colors + transparent) |
| `generated/gen_assets.*` | Converted tiles and palette (from `tools/png_to_gba_reference.py`) |
| `generated/gen_scene_main.*` | Loads the scene: graphics, sprite 0, display on |
| `generated/gen_game.*` | Starts engine modules, loads the start scene, per-frame VBlank work |
| `main.cpp`, `Makefile` | Scaffolding: created once, then owned by the user |
| `tests/check_oam.py` | Emulator test: reads the real OAM through mGBA's GDB server |

The engine code it uses is in `runtime/` (`gbe/core.hpp`, `gbe/sprites.hpp`).

## Build

```powershell
C:\devkitPro\msys2\usr\bin\bash.exe -lc 'cd "/c/Users/13135/Documents/gba-game-engine/samples/hello_sprite" && make'
```

Produces `hello_sprite.gba` (and `build/hello_sprite.elf`, `build/hello_sprite.map`).

## Automatic emulator test

```powershell
python samples\hello_sprite\tests\check_oam.py
```

Opens mGBA for about 2 seconds, stops the game right after the scene loaded, and
checks: sprite 0 at Y=60, X=100, 16×16, tile 0, priority 1, palette bank 0; sprite 1
hidden; display in mode 0 with sprites on. Prints `PASS` and exits with 0.

## Manual check in mGBA

1. Open `hello_sprite.gba` in mGBA (`C:\Program Files\mGBA\mGBA.exe`, File > Load ROM).
2. Expected picture: a sky-blue screen with one small grey robot (red antenna, cyan
   eye) a little left of the middle and above center. Nothing in the top-left corner.
3. Menu **Tools > Game state views > View sprites...** (called *Sprites* / *OBJ* in
   some versions). Select sprite **0**.
4. Expected: position **(100, 60)**, size **16×16**, tile **0**, palette **0**,
   priority **1**. Sprite 1 and later are disabled/hidden.

## Manual check on a real GBA

1. Copy `hello_sprite.gba` to the flash cartridge (as for any ROM on that cart).
2. Start the GBA. Expected: the Nintendo logo, then the same picture as in step 2
   above. Nothing flickers; the robot does not move.
3. Note the flash cartridge model in `docs/TESTING.md` with the result.

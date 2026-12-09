# tile_bg — M3.1 background tilemap sample

Open this folder in the GBA Game Engine editor to see a Mode 0 BG0 checkerboard
behind the robot sprite.

- **Scene View:** the tilemap fills the 240×160 screen behind the Player.
- **Inspector (nothing selected):** Scene → Background tilemap picks the PNG.
- **Play (F5):** builds the ROM and opens mGBA with the same look.

The background PNG (`assets/bg_checker.png`) is 240×160 — not a legal sprite
size — so it is only used as a tilemap. The robot is a normal sprite on top.

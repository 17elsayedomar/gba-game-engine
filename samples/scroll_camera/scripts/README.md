# scripts/

Your own C++ code goes here. Every `.cpp` file in this folder is compiled into
the game. The engine never changes, overwrites or deletes files in this folder.

## This sample

- **Player** (robot sprite) has `CameraFollow`: D-pad moves it in the *world*, and
  the camera stays locked on it so it stays near the middle of mGBA.
- **Landmark** (cyan square) has no script. When you walk, it slides the other
  way on screen — that is the camera moving, not inverted controls.

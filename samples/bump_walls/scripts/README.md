# scripts/

Your gameplay code lives here. Each script is a small C++ struct with an
`update` function. The engine never overwrites these files.

This sample's `PlayerController` moves the player with the D-pad. Walls use a
**BoxCollider** (solid + static); after the script runs, the engine pushes the
player out of any overlapping solid walls.

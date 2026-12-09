# Exporting a sample as plain source (M2.5)

From the repository root, after building `gbe.exe`:

```text
gbe export samples/move_sprite C:/Users/You/Desktop/move_sprite-source
```

That folder builds with **only** devkitARM (`make` in the MSYS2 shell). It contains
`main.cpp`, `scripts/`, `generated/`, a local `runtime/`, `Makefile`, `README.md`,
and `THIRD_PARTY_LICENSES.txt` — no editor and no engine git checkout required.

In the editor: **File → Export Source…** with a project open.

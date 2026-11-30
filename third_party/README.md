# Third-party code

Vendored (copied in) so the engine builds without downloads. Each folder keeps its
license file. Only PC-side tools use these; nothing here is linked into GBA games.
Recorded in `docs/RESEARCH.md`.

| Folder | Library | Version | License | Used by |
|---|---|---|---|---|
| `doctest/` | doctest (single header) | 2.5.3 | MIT | host unit tests |
| `nlohmann/` | nlohmann/json (single header) | 3.12.0 | MIT | `core/model` (reading JSON) |
| `stb/` | stb_image | 2.34 | MIT or public domain | `core/assets` (decoding PNG) |

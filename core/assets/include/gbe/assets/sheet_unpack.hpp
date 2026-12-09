#pragma once
// =============================================================================
// Grid unpack: cut an RGBA image into equal cells (Alfred-style grid split).
// Before cutting, a solid background key (four corners agree on opaque RGB) is
// punched to transparent so magenta/black sheets unpack cleanly. Empty cells
// (every pixel transparent afterward) are skipped. Connected-region detect and
// manual join/cut stay in Phase 3 — that path should reuse detectBackgroundKey.
// =============================================================================

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "gbe/assets/sprite_converter.hpp"
#include "gbe/common/diagnostics.hpp"

namespace gbe::assets {

struct UnpackedCell {
    int index = 0;   // row-major index among all cells (including skipped empty ones)
    int column = 0;
    int row = 0;
    Image image;     // cellW x cellH RGBA
};

struct BackgroundKey {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
};

// Background key when all four corners are opaque and share the same RGB
// (typical magenta/black sheets). Empty if any corner is transparent or they
// disagree — so a sprite that touches one corner is not punched away. Shared
// entry point for grid unpack and, later, auto-unpack.
std::optional<BackgroundKey> detectBackgroundKey(const Image& image);

// Sets alpha to 0 on every pixel whose RGB matches the key exactly.
void applyBackgroundKey(Image& image, BackgroundKey key);

// Cuts `image` into cellWidth x cellHeight cells. Applies detectBackgroundKey
// first. Cell size must be a legal GBA sprite size; the image must divide evenly.
std::optional<std::vector<UnpackedCell>> unpackGrid(const Image& image, int cellWidth, int cellHeight,
                                                    const std::string& displayPath, Diagnostics& diags);

// True if every pixel has alpha < 128.
bool cellIsEmpty(const Image& cell);

}  // namespace gbe::assets

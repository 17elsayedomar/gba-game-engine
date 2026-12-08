#pragma once
// =============================================================================
// Grid unpack: cut an RGBA image into equal cells (Alfred-style grid split).
// Empty cells (every pixel transparent) are skipped. Connected-region detect
// and manual join/cut stay in Phase 3.
// =============================================================================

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

// Cuts `image` into cellWidth x cellHeight cells. cell size must be a legal GBA
// sprite size; the image must divide evenly. Returns nothing on error.
std::optional<std::vector<UnpackedCell>> unpackGrid(const Image& image, int cellWidth, int cellHeight,
                                                    const std::string& displayPath, Diagnostics& diags);

// True if every pixel has alpha < 128.
bool cellIsEmpty(const Image& cell);

}  // namespace gbe::assets

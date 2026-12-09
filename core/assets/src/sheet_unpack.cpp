#include "gbe/assets/sheet_unpack.hpp"

#include <algorithm>

namespace gbe::assets {

bool cellIsEmpty(const Image& cell) {
    for (size_t i = 3; i < cell.rgba.size(); i += 4) {
        if (cell.rgba[i] >= 128) return false;
    }
    return true;
}

std::optional<BackgroundKey> detectBackgroundKey(const Image& image) {
    if (image.width <= 0 || image.height <= 0) return std::nullopt;
    const size_t need = static_cast<size_t>(image.width) * static_cast<size_t>(image.height) * 4;
    if (image.rgba.size() < need) return std::nullopt;

    auto at = [&](int x, int y) -> const std::uint8_t* {
        return &image.rgba[(static_cast<size_t>(y) * static_cast<size_t>(image.width) + static_cast<size_t>(x)) * 4];
    };
    const std::uint8_t* corners[4] = {
        at(0, 0),
        at(image.width - 1, 0),
        at(0, image.height - 1),
        at(image.width - 1, image.height - 1),
    };
    for (const std::uint8_t* c : corners) {
        if (c[3] < 128) return std::nullopt;
    }
    for (int i = 1; i < 4; ++i) {
        if (corners[i][0] != corners[0][0] || corners[i][1] != corners[0][1] || corners[i][2] != corners[0][2]) {
            return std::nullopt;
        }
    }
    return BackgroundKey{corners[0][0], corners[0][1], corners[0][2]};
}

void applyBackgroundKey(Image& image, BackgroundKey key) {
    for (size_t i = 0; i + 3 < image.rgba.size(); i += 4) {
        if (image.rgba[i] == key.r && image.rgba[i + 1] == key.g && image.rgba[i + 2] == key.b) {
            image.rgba[i + 3] = 0;
        }
    }
}

std::optional<std::vector<UnpackedCell>> unpackGrid(const Image& image, int cellWidth, int cellHeight,
                                                    const std::string& displayPath, Diagnostics& diags) {
    if (cellWidth <= 0 || cellHeight <= 0) {
        diags.error(displayPath, "cell width and height must be positive");
        return std::nullopt;
    }
    if (!objSizeFor(cellWidth, cellHeight)) {
        diags.error(displayPath, "cell size " + std::to_string(cellWidth) + "x" + std::to_string(cellHeight) +
                                     " is not a GBA sprite size. Use one of: 8x8, 16x16, 32x32, 64x64, "
                                     "16x8, 32x8, 32x16, 64x32, 8x16, 8x32, 16x32, 32x64");
        return std::nullopt;
    }
    if (image.width % cellWidth != 0 || image.height % cellHeight != 0) {
        diags.error(displayPath, std::to_string(image.width) + "x" + std::to_string(image.height) +
                                     " pixels does not divide evenly into " + std::to_string(cellWidth) + "x" +
                                     std::to_string(cellHeight) + " cells");
        return std::nullopt;
    }

    // Punch the sheet background (corner color) so solid-magenta/black sheets
    // unpack like alpha sheets. Auto-unpack later should call the same helpers.
    Image keyed = image;
    if (auto key = detectBackgroundKey(keyed)) applyBackgroundKey(keyed, *key);

    const int columns = keyed.width / cellWidth;
    const int rows = keyed.height / cellHeight;
    std::vector<UnpackedCell> cells;
    cells.reserve(static_cast<size_t>(columns * rows));
    int index = 0;
    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns; ++column, ++index) {
            UnpackedCell cell;
            cell.index = index;
            cell.column = column;
            cell.row = row;
            cell.image.width = cellWidth;
            cell.image.height = cellHeight;
            cell.image.rgba.resize(static_cast<size_t>(cellWidth) * static_cast<size_t>(cellHeight) * 4);
            for (int y = 0; y < cellHeight; ++y) {
                const size_t src = (static_cast<size_t>(row * cellHeight + y) * static_cast<size_t>(keyed.width) +
                                    static_cast<size_t>(column * cellWidth)) *
                                   4;
                const size_t dst = static_cast<size_t>(y) * static_cast<size_t>(cellWidth) * 4;
                std::copy_n(keyed.rgba.begin() + static_cast<std::ptrdiff_t>(src),
                            static_cast<size_t>(cellWidth) * 4, cell.image.rgba.begin() + static_cast<std::ptrdiff_t>(dst));
            }
            if (cellIsEmpty(cell.image)) continue;
            cells.push_back(std::move(cell));
        }
    }
    if (cells.empty()) {
        diags.error(displayPath, "every cell is empty (fully transparent); nothing to unpack");
        return std::nullopt;
    }
    return cells;
}

}  // namespace gbe::assets

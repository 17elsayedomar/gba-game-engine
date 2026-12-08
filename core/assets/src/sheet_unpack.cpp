#include "gbe/assets/sheet_unpack.hpp"

#include <algorithm>

namespace gbe::assets {

bool cellIsEmpty(const Image& cell) {
    for (size_t i = 3; i < cell.rgba.size(); i += 4) {
        if (cell.rgba[i] >= 128) return false;
    }
    return true;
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

    const int columns = image.width / cellWidth;
    const int rows = image.height / cellHeight;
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
                const size_t src = (static_cast<size_t>(row * cellHeight + y) * static_cast<size_t>(image.width) +
                                    static_cast<size_t>(column * cellWidth)) *
                                   4;
                const size_t dst = static_cast<size_t>(y) * static_cast<size_t>(cellWidth) * 4;
                std::copy_n(image.rgba.begin() + static_cast<std::ptrdiff_t>(src),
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

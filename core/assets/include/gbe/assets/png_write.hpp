#pragma once
// =============================================================================
// Writes an RGBA image as a PNG file (8-bit, uncompressed deflate blocks).
// Used when unpacking a sprite sheet into individual cell images.
// =============================================================================

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace gbe::assets {

// Writes width*height pixels (4 bytes each, RGBA, top row first) to `path`.
// Returns an empty string on success, or an error message.
std::string writePng(const std::filesystem::path& path, int width, int height,
                     const std::vector<std::uint8_t>& rgba);

}  // namespace gbe::assets

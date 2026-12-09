#pragma once
// Shared helpers for the unit tests: temporary folders, tiny PNG files, file trees.

#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace test {

fs::path sourceDir();                  // the repository root
fs::path sampleDir();                  // samples/hello_sprite
fs::path moveSampleDir();              // samples/move_sprite (M2.1)
fs::path animSampleDir();              // samples/anim_sprite (M2.2)
fs::path scrollSampleDir();            // samples/scroll_camera (M2.3)
fs::path bumpSampleDir();              // samples/bump_walls (M2.4)
fs::path tileSampleDir();              // samples/tile_bg (M3.1)
fs::path engineRuntime();              // runtime/

// A fresh empty folder, deleted again when the object goes away.
class TempDir {
public:
    TempDir();
    ~TempDir();
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
    const fs::path& path() const { return path_; }

private:
    fs::path path_;
};

std::string read(const fs::path& path);
void write(const fs::path& path, const std::string& content);

// Copies a sample project, without build output (build/, *.gba, *.sav).
void copyProject(const fs::path& from, const fs::path& to);

// Every file below `root` (relative path -> content).
std::map<std::string, std::string> readTree(const fs::path& root);

// Writes an 8-bit RGBA PNG (uncompressed deflate blocks; valid for any decoder).
void writePng(const fs::path& path, int width, int height, const std::vector<std::uint8_t>& rgba);

}  // namespace test

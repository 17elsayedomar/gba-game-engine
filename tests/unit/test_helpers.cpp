#include "test_helpers.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <random>
#include <sstream>
#include <stdexcept>

namespace test {

fs::path sourceDir() { return fs::path(GBE_SOURCE_DIR); }
fs::path sampleDir() { return sourceDir() / "samples" / "hello_sprite"; }
fs::path moveSampleDir() { return sourceDir() / "samples" / "move_sprite"; }
fs::path animSampleDir() { return sourceDir() / "samples" / "anim_sprite"; }
fs::path scrollSampleDir() { return sourceDir() / "samples" / "scroll_camera"; }
fs::path bumpSampleDir() { return sourceDir() / "samples" / "bump_walls"; }
fs::path tileSampleDir() { return sourceDir() / "samples" / "tile_bg"; }
fs::path engineRuntime() { return sourceDir() / "runtime"; }

TempDir::TempDir() {
    std::random_device device;
    path_ = fs::temp_directory_path() / ("gbe_test_" + std::to_string(device()) + std::to_string(device()));
    fs::create_directories(path_);
}

TempDir::~TempDir() {
    std::error_code ec;
    fs::remove_all(path_, ec);
}

std::string read(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("cannot read " + path.string());
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

void write(const fs::path& path, const std::string& content) {
    if (path.has_parent_path()) fs::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    file << content;
}

void copyProject(const fs::path& from, const fs::path& to) {
    for (auto it = fs::recursive_directory_iterator(from); it != fs::recursive_directory_iterator(); ++it) {
        fs::path rel = fs::relative(it->path(), from);
        std::string first = rel.begin()->generic_string();
        std::string ext = it->path().extension().generic_string();
        if (first == "build") {
            if (it->is_directory()) it.disable_recursion_pending();
            continue;
        }
        if (ext == ".gba" || ext == ".sav") continue;
        if (it->is_directory()) {
            fs::create_directories(to / rel);
        } else {
            fs::create_directories((to / rel).parent_path());
            fs::copy_file(it->path(), to / rel);
        }
    }
}

std::map<std::string, std::string> readTree(const fs::path& root) {
    std::map<std::string, std::string> tree;
    for (const auto& entry : fs::recursive_directory_iterator(root)) {
        if (entry.is_regular_file()) tree[fs::relative(entry.path(), root).generic_string()] = read(entry.path());
    }
    return tree;
}

namespace {

std::uint32_t crc32(const std::string& data) {
    static std::array<std::uint32_t, 256> table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t n = 0; n < 256; ++n) {
            std::uint32_t c = n;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[n] = c;
        }
        return t;
    }();
    std::uint32_t c = 0xFFFFFFFFu;
    for (unsigned char byte : data) c = table[(c ^ byte) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

void put32(std::string& out, std::uint32_t v) {
    for (int shift = 24; shift >= 0; shift -= 8) out += static_cast<char>((v >> shift) & 0xFF);
}

void chunk(std::string& out, const char* type, const std::string& data) {
    put32(out, static_cast<std::uint32_t>(data.size()));
    std::string body = std::string(type, 4) + data;
    out += body;
    put32(out, crc32(body));
}

}  // namespace

void writePng(const fs::path& path, int width, int height, const std::vector<std::uint8_t>& rgba) {
    std::string raw;  // filter byte 0 + row bytes, per row
    for (int y = 0; y < height; ++y) {
        raw += '\0';
        raw.append(reinterpret_cast<const char*>(&rgba[static_cast<size_t>(y) * width * 4]),
                   static_cast<size_t>(width) * 4);
    }
    std::string zlib = "\x78\x01";  // zlib header, no compression
    for (size_t pos = 0; pos < raw.size() || pos == 0;) {
        size_t n = std::min<size_t>(65535, raw.size() - pos);
        bool last = pos + n >= raw.size();
        zlib += static_cast<char>(last ? 1 : 0);
        zlib += static_cast<char>(n & 0xFF);
        zlib += static_cast<char>(n >> 8);
        zlib += static_cast<char>(~n & 0xFF);
        zlib += static_cast<char>((~n >> 8) & 0xFF);
        zlib += raw.substr(pos, n);
        pos += n;
        if (last) break;
    }
    std::uint32_t a = 1, b = 0;
    for (unsigned char byte : raw) {
        a = (a + byte) % 65521;
        b = (b + a) % 65521;
    }
    put32(zlib, (b << 16) | a);

    std::string ihdr;
    put32(ihdr, static_cast<std::uint32_t>(width));
    put32(ihdr, static_cast<std::uint32_t>(height));
    ihdr += std::string("\x08\x06\x00\x00\x00", 5);  // 8-bit, RGBA, deflate, no filter, no interlace

    std::string png = "\x89PNG\r\n\x1a\n";
    chunk(png, "IHDR", ihdr);
    chunk(png, "IDAT", zlib);
    chunk(png, "IEND", "");
    write(path, png);
}

}  // namespace test

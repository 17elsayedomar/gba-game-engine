#include "gbe/common/ids.hpp"

#include <cstdint>
#include <random>

namespace gbe {

std::string newId(std::string_view prefix) {
    // Seeded once per program run from the operating system's random source.
    static std::mt19937_64 generator{[] {
        std::random_device device;
        return (static_cast<std::uint64_t>(device()) << 32) ^ device();
    }()};
    std::uint64_t value = generator();

    static constexpr char kDigits[] = "0123456789abcdef";
    std::string id(prefix);
    id += '_';
    for (int shift = 60; shift >= 0; shift -= 4) id += kDigits[(value >> shift) & 0xF];
    return id;
}

bool isValidId(std::string_view id, std::string_view prefix) {
    if (id.size() != prefix.size() + 1 + 16) return false;
    if (id.substr(0, prefix.size()) != prefix || id[prefix.size()] != '_') return false;
    for (char c : id.substr(prefix.size() + 1)) {
        bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        if (!hex) return false;
    }
    return true;
}

}  // namespace gbe

#include "gbe/common/text.hpp"

#include <algorithm>
#include <array>
#include <vector>

namespace gbe {

std::string wrapComment(std::string_view indent, std::string_view text, size_t width) {
    std::vector<std::string_view> words;
    size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && text[i] == ' ') ++i;
        size_t start = i;
        while (i < text.size() && text[i] != ' ') ++i;
        if (i > start) words.push_back(text.substr(start, i - start));
    }

    const std::string prefix = std::string(indent) + "//";
    std::string out;
    std::string line = prefix;
    bool lineHasWords = false;
    for (std::string_view word : words) {
        if (lineHasWords && line.size() + 1 + word.size() > width) {
            out += line + "\n";
            line = prefix;
            lineHasWords = false;
        }
        line += " ";
        line += word;
        lineHasWords = true;
    }
    out += line + "\n";
    return out;
}

std::string ruleComment(std::string_view indent, std::string_view title, size_t width) {
    std::string line = std::string(indent) + "// --- " + std::string(title) + " ";
    size_t dashes = line.size() + 3 <= width ? width - line.size() : 3;
    line.append(dashes, '-');
    return line;
}

std::string commentSafe(std::string_view text) {
    std::string out(text);
    for (char& c : out) {
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F) c = ' ';
    }
    return out;
}

std::string toIdentifier(std::string_view name) {
    std::string out;
    for (char c : name) {
        bool lower = c >= 'a' && c <= 'z';
        bool upper = c >= 'A' && c <= 'Z';
        bool digit = c >= '0' && c <= '9';
        if (lower || digit) {
            out += c;
        } else if (upper) {
            out += static_cast<char>(c - 'A' + 'a');
        } else if (!out.empty() && out.back() != '_') {
            out += '_';  // spaces, dashes, dots, non-ASCII letters...
        }
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    if (out.empty()) return "unnamed";
    if (out[0] >= '0' && out[0] <= '9') out = "n" + out;

    // C++ keywords cannot be used as names.
    static constexpr std::array<std::string_view, 33> kKeywords = {
        "auto",   "bool",     "break",  "case",   "char",     "class",  "const",
        "continue", "default", "delete", "do",     "double",   "else",   "enum",
        "extern", "false",    "float",  "for",    "goto",     "if",     "inline",
        "int",    "long",     "new",    "return", "short",    "signed", "static",
        "struct", "switch",   "true",   "void",   "while"};
    if (std::find(kKeywords.begin(), kKeywords.end(), out) != kKeywords.end()) out += '_';
    return out;
}

std::string toPascalCase(std::string_view identifier) {
    std::string out;
    bool upperNext = true;
    for (char c : identifier) {
        if (c == '_') {
            upperNext = true;
            continue;
        }
        out += (upperNext && c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
        upperNext = false;
    }
    return out;
}

static std::string hexDigits(std::uint32_t value, int digits) {
    static constexpr char kDigits[] = "0123456789ABCDEF";
    std::string out = "0x";
    for (int shift = (digits - 1) * 4; shift >= 0; shift -= 4) out += kDigits[(value >> shift) & 0xF];
    return out;
}

std::string hex4(std::uint16_t value) { return hexDigits(value, 4); }
std::string hex8(std::uint32_t value) { return hexDigits(value, 8); }

std::string plural(long long count, std::string_view singular, std::string_view pluralForm) {
    return std::to_string(count) + " " + std::string(count == 1 ? singular : pluralForm);
}

}  // namespace gbe

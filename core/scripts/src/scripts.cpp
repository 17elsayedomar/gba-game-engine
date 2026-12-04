#include "gbe/scripts/scripts.hpp"

#include <algorithm>
#include <cctype>
#include <regex>
#include <set>

#include "gbe/common/files.hpp"
#include "gbe/common/text.hpp"
#include "gbe/property_text.hpp"

namespace fs = std::filesystem;

namespace gbe::scripts {
namespace {

namespace pt = gbe::property_text;

// Replaces comments with spaces, keeping line breaks and string literals, so
// line numbers stay right and "//" inside a help text is not mistaken for a
// comment. Character literals are kept too ('"' must not start a string).
std::string withoutComments(std::string_view text) {
    enum class State { Code, LineComment, BlockComment, String, Char };
    State state = State::Code;
    std::string out(text);
    for (size_t i = 0; i < text.size(); ++i) {
        char c = text[i];
        char next = i + 1 < text.size() ? text[i + 1] : '\0';
        switch (state) {
            case State::Code:
                if (c == '/' && next == '/') {
                    state = State::LineComment;
                    out[i] = ' ';
                } else if (c == '/' && next == '*') {
                    state = State::BlockComment;
                    out[i] = out[i + 1] = ' ';
                    ++i;
                } else if (c == '"') {
                    state = State::String;
                } else if (c == '\'') {
                    state = State::Char;
                }
                break;
            case State::LineComment:
                if (c == '\n') {
                    state = State::Code;
                } else {
                    out[i] = ' ';
                }
                break;
            case State::BlockComment:
                if (c == '*' && next == '/') {
                    state = State::Code;
                    out[i] = out[i + 1] = ' ';
                    ++i;
                } else if (c != '\n') {
                    out[i] = ' ';
                }
                break;
            case State::String:
            case State::Char:
                if (c == '\\') {
                    ++i;  // skip the escaped character
                } else if ((state == State::String && c == '"') || (state == State::Char && c == '\'') || c == '\n') {
                    state = State::Code;
                }
                break;
        }
    }
    return out;
}

std::vector<std::string_view> splitLines(std::string_view text) {
    std::vector<std::string_view> lines;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string_view::npos) end = text.size();
        std::string_view line = text.substr(start, end - start);
        if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
        lines.push_back(line);
        start = end + 1;
    }
    return lines;
}

bool parseType(const std::string& text, PropertyType& type) {
    if (text == "gbe::fixed") {
        type = PropertyType::Fixed;
    } else if (text == "int") {
        type = PropertyType::Int;
    } else if (text == "bool") {
        type = PropertyType::Bool;
    } else {
        return false;
    }
    return true;
}

// Checks a default (or scene) text for a type; returns a problem description or "".
std::string checkText(PropertyType type, const std::string& text) {
    switch (type) {
        case PropertyType::Fixed: {
            std::string problem;
            parseFixedText(text, problem);
            return problem;
        }
        case PropertyType::Int: {
            s32 value = 0;
            switch (pt::parse_int(text.c_str(), value)) {
                case pt::Result::Ok: return "";
                case pt::Result::OutOfRange: return "\"" + text + "\" does not fit an int";
                default: return "\"" + text + "\" is not a whole number";
            }
        }
        case PropertyType::Bool: {
            bool value = false;
            return pt::parse_bool(text.c_str(), value) == pt::Result::Ok ? "" : "\"" + text + "\" must be true or false";
        }
    }
    return "";
}

}  // namespace

std::string_view typeName(PropertyType type) {
    switch (type) {
        case PropertyType::Fixed: return "gbe::fixed";
        case PropertyType::Int: return "int";
        case PropertyType::Bool: return "bool";
    }
    return "";
}

const Property* ScriptInfo::findProperty(std::string_view propertyName) const {
    for (const Property& p : properties) {
        if (p.name == propertyName) return &p;
    }
    return nullptr;
}

std::string fileStemFor(std::string_view name) {
    std::string out;
    for (size_t i = 0; i < name.size(); ++i) {
        char c = name[i];
        bool upper = std::isupper(static_cast<unsigned char>(c)) != 0;
        if (upper && i > 0) {
            char before = name[i - 1];
            bool afterLowerOrDigit = std::islower(static_cast<unsigned char>(before)) || std::isdigit(static_cast<unsigned char>(before));
            bool endsAcronym = std::isupper(static_cast<unsigned char>(before)) && i + 1 < name.size() &&
                               std::islower(static_cast<unsigned char>(name[i + 1]));
            if (afterLowerOrDigit || endsAcronym) out += '_';
        }
        out += static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

bool isValidScriptName(std::string_view name) {
    if (name.empty() || name.size() > 48 || !std::isupper(static_cast<unsigned char>(name[0]))) return false;
    return std::all_of(name.begin(), name.end(), [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0; });
}

std::optional<ScriptInfo> scanHeader(std::string_view text, const std::string& file, Diagnostics& diags) {
    const std::string stem = fs::path(file).stem().generic_string();
    const std::string code = withoutComments(text);

    // The struct (or class) whose name matches the file name.
    static const std::regex structPattern(R"(\b(?:struct|class)\s+([A-Za-z_]\w*)\s*(?:final\s*)?\{)");
    std::string scriptName;
    for (auto it = std::sregex_iterator(code.begin(), code.end(), structPattern); it != std::sregex_iterator(); ++it) {
        std::string name = (*it)[1].str();
        if (fileStemFor(name) == stem) {
            scriptName = name;
            break;
        }
    }

    static const std::regex propertyPattern(
        R"re(^\s*GBE_PROPERTY\s*\(\s*([A-Za-z_][\w:]*)\s*,\s*([A-Za-z_]\w*)\s*,\s*"([^"\\]*)"\s*,\s*"([^"\\]*)"\s*\)\s*;?\s*$)re");
    ScriptInfo info;
    info.name = scriptName;
    info.header = file;
    bool ok = true;
    std::set<std::string> names;
    std::vector<std::string_view> lines = splitLines(code);
    for (size_t i = 0; i < lines.size(); ++i) {
        const int lineNumber = static_cast<int>(i) + 1;
        std::string line(lines[i]);
        if (line.find("GBE_PROPERTY") == std::string::npos) continue;
        std::smatch m;
        if (!std::regex_match(line, m, propertyPattern)) {
            diags.error(file, lineNumber,
                        "could not read this GBE_PROPERTY. Write it on one line as GBE_PROPERTY(type, name, "
                        "\"default\", \"help text\"), with plain text in the quotes");
            ok = false;
            continue;
        }
        Property p;
        p.name = m[2].str();
        p.defaultText = m[3].str();
        p.help = m[4].str();
        p.line = lineNumber;
        if (!parseType(m[1].str(), p.type)) {
            diags.error(file, lineNumber,
                        "GBE_PROPERTY type \"" + m[1].str() + "\" is not supported; use gbe::fixed, int or bool");
            ok = false;
            continue;
        }
        if (std::string problem = checkText(p.type, p.defaultText); !problem.empty()) {
            diags.error(file, lineNumber, "default of \"" + p.name + "\": " + problem);
            ok = false;
            continue;
        }
        if (!names.insert(p.name).second) {
            diags.error(file, lineNumber, "\"" + p.name + "\" is declared twice");
            ok = false;
            continue;
        }
        info.properties.push_back(std::move(p));
    }

    if (scriptName.empty()) {
        if (!info.properties.empty() || !ok) {
            diags.error(file, "has GBE_PROPERTY lines but no struct named after the file: " + stem +
                                  ".hpp needs \"struct " + toPascalCase(stem) + "\"");
        }
        return std::nullopt;
    }
    if (!ok) return std::nullopt;
    return info;
}

std::vector<ScriptInfo> scanProject(const fs::path& projectRoot, Diagnostics& diags) {
    std::vector<ScriptInfo> found;
    std::error_code ec;
    const fs::path folder = projectRoot / "scripts";
    if (!fs::is_directory(folder, ec)) return found;
    std::vector<fs::path> headers;
    for (const auto& entry : fs::directory_iterator(folder, ec)) {
        if (entry.is_regular_file(ec) && entry.path().extension() == ".hpp") headers.push_back(entry.path());
    }
    std::sort(headers.begin(), headers.end());
    for (const fs::path& path : headers) {
        const std::string rel = relativeGenericPath(path, projectRoot);
        std::string error;
        auto text = readFile(path, error);
        if (!text) {
            diags.error(rel, error);
            continue;
        }
        if (auto info = scanHeader(*text, rel, diags)) found.push_back(std::move(*info));
    }
    std::sort(found.begin(), found.end(), [](const ScriptInfo& a, const ScriptInfo& b) { return a.name < b.name; });
    return found;
}

nlohmann::json defaultValue(const Property& property) {
    switch (property.type) {
        case PropertyType::Fixed: return property.defaultText;
        case PropertyType::Int: return std::stoll(property.defaultText);
        case PropertyType::Bool: return property.defaultText == "true";
    }
    return nullptr;
}

std::optional<std::string> valueExpression(const Property& property, const nlohmann::json& value,
                                           const std::string& file, const std::string& where, std::string& text,
                                           Diagnostics& diags) {
    switch (property.type) {
        case PropertyType::Fixed: {
            if (!value.is_string()) {
                diags.error(file, "\"" + property.name + "\" of " + where +
                                      " must be a decimal number written as text, e.g. \"1.5\"");
                return std::nullopt;
            }
            std::string problem;
            auto raw = parseFixedText(value.get<std::string>(), problem);
            if (!raw) {
                diags.error(file, "\"" + property.name + "\" of " + where + ": " + problem);
                return std::nullopt;
            }
            text = fixedText(*raw);
            return "gbe::fixed::from_raw(" + std::to_string(*raw) + ")";
        }
        case PropertyType::Int: {
            if (!value.is_number_integer() || value.get<long long>() < -2147483648LL ||
                value.get<long long>() > 2147483647LL) {
                diags.error(file, "\"" + property.name + "\" of " + where + " must be a whole number that fits an int");
                return std::nullopt;
            }
            text = std::to_string(value.get<long long>());
            return text;
        }
        case PropertyType::Bool: {
            if (!value.is_boolean()) {
                diags.error(file, "\"" + property.name + "\" of " + where + " must be true or false");
                return std::nullopt;
            }
            text = value.get<bool>() ? "true" : "false";
            return text;
        }
    }
    return std::nullopt;
}

std::string fixedText(long long raw) {
    const bool negative = raw < 0;
    const unsigned long long a = negative ? static_cast<unsigned long long>(-raw) : static_cast<unsigned long long>(raw);
    std::string out = (negative ? "-" : "") + std::to_string(a >> 8);
    unsigned long long fraction = (a & 0xFF) * 390625;  // 1/256 = 0.00390625 = 390625 / 10^8
    if (fraction != 0) {
        std::string digits = std::to_string(fraction);
        digits.insert(0, 8 - digits.size(), '0');
        while (digits.back() == '0') digits.pop_back();
        out += "." + digits;
    }
    return out;
}

std::optional<long long> parseFixedText(const std::string& text, std::string& problem) {
    s32 raw = 0;
    switch (pt::parse_fixed(text.c_str(), raw)) {
        case pt::Result::Ok: return raw;
        case pt::Result::NotExact:
            problem = text + " is not a multiple of 1/256, so it cannot be stored exactly; the closest values are " +
                      fixedText(raw) + " and " + fixedText(static_cast<long long>(raw) + 1);
            return std::nullopt;
        case pt::Result::OutOfRange:
            problem = text + " is outside the range of gbe::fixed (-8388608 to 8388607.99609375)";
            return std::nullopt;
        case pt::Result::Invalid: break;
    }
    problem = "\"" + text + "\" is not a decimal number such as 1.5 or -2";
    return std::nullopt;
}

}  // namespace gbe::scripts

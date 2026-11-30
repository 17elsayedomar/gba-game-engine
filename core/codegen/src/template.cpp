#include "gbe/codegen/template.hpp"

#include <stdexcept>
#include <vector>

#include "gbe/common/text.hpp"

namespace gbe::codegen {
namespace {

std::vector<std::string> splitLines(std::string_view text) {
    std::vector<std::string> lines;
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string_view::npos) end = text.size();
        lines.emplace_back(text.substr(start, end - start));
        start = end + 1;
    }
    return lines;
}

// If the whole line (ignoring spaces) is one placeholder, returns its name.
std::optional<std::string> solePlaceholder(std::string_view line) {
    size_t first = line.find_first_not_of(' ');
    if (first == std::string_view::npos) return std::nullopt;
    std::string_view rest = line.substr(first);
    if (rest.size() < 5 || rest.substr(0, 2) != "{{" || rest.substr(rest.size() - 2) != "}}") return std::nullopt;
    std::string_view name = rest.substr(2, rest.size() - 4);
    if (name.find("{{") != std::string_view::npos || name.find("}}") != std::string_view::npos) return std::nullopt;
    return std::string(name);
}

std::string substitute(std::string_view line, const TemplateVars& vars, std::string_view templateName) {
    std::string out;
    size_t pos = 0;
    while (true) {
        size_t open = line.find("{{", pos);
        if (open == std::string_view::npos) break;
        size_t close = line.find("}}", open + 2);
        if (close == std::string_view::npos) break;
        out += line.substr(pos, open - pos);
        std::string name(line.substr(open + 2, close - open - 2));
        auto it = vars.find(name);
        if (it == vars.end()) {
            throw std::logic_error("template " + std::string(templateName) + " uses unknown {{" + name + "}}");
        }
        out += it->second;  // values are inserted as-is, never scanned for {{ }} again
        pos = close + 2;
    }
    out += line.substr(pos);
    return out;
}

// "    //~ text" -> indent "    ", text "text". Returns false for other lines.
bool splitWrapLine(std::string_view line, std::string& indent, std::string& text) {
    size_t first = line.find_first_not_of(' ');
    if (first == std::string_view::npos) return false;
    std::string_view rest = line.substr(first);
    if (rest == "//~") {
        indent = std::string(line.substr(0, first));
        text.clear();
        return true;
    }
    if (rest.substr(0, 4) != "//~ ") return false;
    indent = std::string(line.substr(0, first));
    text = std::string(rest.substr(4));
    return true;
}

}  // namespace

std::string renderTemplateText(std::string_view text, const TemplateVars& vars, std::string_view nameForErrors) {
    // Pass 1: drop lines that are a single empty placeholder, substitute the rest.
    std::string substituted;
    for (const std::string& line : splitLines(text)) {
        if (auto name = solePlaceholder(line)) {
            auto it = vars.find(*name);
            if (it == vars.end()) {
                throw std::logic_error("template " + std::string(nameForErrors) + " uses unknown {{" + *name + "}}");
            }
            if (it->second.empty()) continue;
        }
        substituted += substitute(line, vars, nameForErrors) + "\n";
    }

    // Pass 2: join and wrap "//~" comment paragraphs.
    std::string out;
    std::vector<std::string> lines = splitLines(substituted);
    for (size_t i = 0; i < lines.size();) {
        std::string indent, paragraph;
        if (!splitWrapLine(lines[i], indent, paragraph)) {
            out += lines[i] + "\n";
            ++i;
            continue;
        }
        ++i;
        std::string nextIndent, nextText;
        while (i < lines.size() && splitWrapLine(lines[i], nextIndent, nextText) && nextIndent == indent) {
            paragraph += " " + nextText;
            ++i;
        }
        out += wrapComment(indent, paragraph);
    }
    return out;
}

std::string renderTemplate(std::string_view name, const TemplateVars& vars) {
    auto text = findTemplate(name);
    if (!text) throw std::logic_error("missing template " + std::string(name));
    return renderTemplateText(*text, vars, name);
}

std::string renderBlock(std::string_view name, const TemplateVars& vars) {
    std::string text = renderTemplate(name, vars);
    if (!text.empty() && text.back() == '\n') text.pop_back();
    return text;
}

}  // namespace gbe::codegen

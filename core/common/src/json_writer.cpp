#include "gbe/common/json_writer.hpp"

namespace gbe {
namespace {

using nlohmann::json;

bool isContainer(const json& value) { return value.is_object() || value.is_array(); }

void write(const json& value, int indent, std::string& out) {
    const std::string pad(static_cast<size_t>(indent), ' ');
    const std::string inner(static_cast<size_t>(indent + 2), ' ');

    if (value.is_object()) {
        if (value.empty()) {
            out += "{}";
            return;
        }
        out += "{\n";
        bool first = true;
        for (auto it = value.begin(); it != value.end(); ++it) {
            if (!first) out += ",\n";
            first = false;
            out += inner + json(it.key()).dump() + ": ";
            write(it.value(), indent + 2, out);
        }
        out += "\n" + pad + "}";
        return;
    }

    if (value.is_array()) {
        if (value.empty()) {
            out += "[]";
            return;
        }
        bool flat = true;
        for (const json& element : value) flat = flat && !isContainer(element);
        if (flat) {
            out += "[";
            for (size_t i = 0; i < value.size(); ++i) {
                if (i > 0) out += ", ";
                out += value[i].dump();
            }
            out += "]";
            return;
        }
        out += "[\n";
        for (size_t i = 0; i < value.size(); ++i) {
            if (i > 0) out += ",\n";
            out += inner;
            write(value[i], indent + 2, out);
        }
        out += "\n" + pad + "]";
        return;
    }

    out += value.dump();  // strings (escaped), integers, true/false/null
}

}  // namespace

std::string writeCanonicalJson(const nlohmann::json& value) {
    std::string out;
    write(value, 0, out);
    out += "\n";
    return out;
}

}  // namespace gbe

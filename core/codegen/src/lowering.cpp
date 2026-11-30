#include <initializer_list>
#include <map>
#include <set>

#include "gbe/codegen/build_ir.hpp"
#include "gbe/common/text.hpp"

namespace gbe::codegen {
namespace {

using nlohmann::json;

// Hardware limits that apply to every scene (video modes 0-2).
constexpr int kMaxSprites = 128;     // OAM entries
constexpr int kMaxPaletteBanks = 16;  // 16-color sprite palette banks
constexpr int kMaxSpriteTiles = 1024;  // 32 KB of sprite VRAM / 32 bytes per 4bpp tile

std::string uniqueName(const std::string& base, std::set<std::string>& taken) {
    std::string name = base;
    for (int suffix = 2; taken.count(name); ++suffix) name = base + "_" + std::to_string(suffix);
    taken.insert(name);
    return name;
}

int hexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return c - 'A' + 10;
}

struct Position {
    int x = 0;
    int y = 0;
};

// Everything known about one object after checking its components.
struct CheckedObject {
    std::optional<Position> local;  // from Transform
    const model::Component* spriteRenderer = nullptr;
    std::string spriteAsset;
    int priority = 1;
};

class SceneLowering {
public:
    SceneLowering(const model::Scene& scene, const BuildIR& ir, const std::map<std::string, int>& assetIndex,
                  Diagnostics& diags)
        : scene_(scene), ir_(ir), assetIndex_(assetIndex), diags_(diags) {}

    std::optional<SceneIR> run(const std::string& ident) {
        SceneIR out;
        out.id = scene_.id;
        out.name = scene_.name;
        out.ident = ident;
        out.videoMode = scene_.videoMode;
        out.backgroundHex = scene_.backgroundColor;
        const std::string& hex = scene_.backgroundColor;  // "#RRGGBB", checked when loading
        out.red5 = (hexValue(hex[1]) * 16 + hexValue(hex[2])) >> 3;
        out.green5 = (hexValue(hex[3]) * 16 + hexValue(hex[4])) >> 3;
        out.blue5 = (hexValue(hex[5]) * 16 + hexValue(hex[6])) >> 3;

        if (scene_.profile != "tiled2d") {
            error("rendering profile \"" + scene_.profile +
                  "\" is not supported yet; only \"tiled2d\" (isometric comes in Phase 5)");
        }
        if (scene_.videoMode != 0) {
            error("video mode " + std::to_string(scene_.videoMode) +
                  " is not supported yet; use 0 (other modes come in Phase 7)");
        }

        checked_.resize(scene_.objects.size());
        for (size_t i = 0; i < scene_.objects.size(); ++i) {
            byId_[scene_.objects[i].id] = static_cast<int>(i);
            checkComponents(scene_.objects[i], checked_[i]);
        }
        world_.assign(scene_.objects.size(), Position{});
        state_.assign(scene_.objects.size(), 0);
        for (size_t i = 0; i < scene_.objects.size(); ++i) resolveWorld(static_cast<int>(i));

        int nextOam = 0;
        int nextTile = 0;
        std::map<int, int> placementOfAsset;  // asset index -> index into out.placements
        for (size_t i = 0; i < scene_.objects.size(); ++i) {
            const model::GameObject& object = scene_.objects[i];
            ObjectIR o;
            o.name = object.name;
            o.x = world_[i].x;
            o.y = world_[i].y;
            if (object.parent) {
                if (auto p = byId_.find(*object.parent); p != byId_.end()) {
                    o.parentName = scene_.objects[static_cast<size_t>(p->second)].name;
                }
            }
            const CheckedObject& c = checked_[i];
            if (c.spriteRenderer && assetIndex_.count(c.spriteAsset)) {
                int asset = assetIndex_.at(c.spriteAsset);
                auto [it, isNew] = placementOfAsset.emplace(asset, static_cast<int>(out.placements.size()));
                if (isNew) {
                    out.placements.push_back({asset, nextTile, static_cast<int>(out.placements.size())});
                    nextTile += ir_.assets[static_cast<size_t>(asset)].data.tileCount();
                }
                o.sprite = SpriteIR{nextOam++, it->second, c.priority};

                const assets::ConvertedSprite& data = ir_.assets[static_cast<size_t>(asset)].data;
                bool offScreen = o.x >= 240 || o.y >= 160 || o.x + data.width <= 0 || o.y + data.height <= 0;
                if (offScreen) {
                    diags_.warning(scene_.path, "object \"" + object.name + "\" at (" + std::to_string(o.x) + ", " +
                                                    std::to_string(o.y) +
                                                    ") is completely outside the 240x160 screen");
                }
            }
            out.objects.push_back(std::move(o));
        }

        if (nextOam > kMaxSprites) {
            error(std::to_string(nextOam) + " sprites, but the GBA can show at most " + std::to_string(kMaxSprites));
        }
        if (static_cast<int>(out.placements.size()) > kMaxPaletteBanks) {
            error(std::to_string(out.placements.size()) + " different sprite images, but there are only " +
                  std::to_string(kMaxPaletteBanks) +
                  " sprite palette banks (one per image for now; sharing palettes comes later)");
        }
        if (nextTile > kMaxSpriteTiles) {
            error("the sprites need " + std::to_string(nextTile) + " tiles of sprite video memory, but there is room for " +
                  std::to_string(kMaxSpriteTiles));
        }
        if (failed_) return std::nullopt;
        return out;
    }

private:
    void error(const std::string& message) {
        diags_.error(scene_.path, message);
        failed_ = true;
    }

    std::optional<int> intField(const json& fields, const char* key, int fallback, const std::string& where) {
        auto it = fields.find(key);
        if (it == fields.end()) return fallback;
        if (!it->is_number_integer()) {
            error(std::string("\"") + key + "\" of " + where + " must be a whole number");
            return std::nullopt;
        }
        return it->get<int>();
    }

    bool checkFieldNames(const model::Component& c, std::initializer_list<const char*> allowed, const std::string& where) {
        bool ok = true;
        for (auto it = c.fields.begin(); it != c.fields.end(); ++it) {
            bool known = false;
            for (const char* a : allowed) known = known || it.key() == a;
            if (!known) {
                error("unknown field \"" + it.key() + "\" in " + where);
                ok = false;
            }
        }
        return ok;
    }

    void checkComponents(const model::GameObject& object, CheckedObject& out) {
        const std::string objectWhere = "object \"" + object.name + "\"";
        std::set<std::string> seenTypes;
        for (const model::Component& c : object.components) {
            const std::string where = c.type + " of " + objectWhere;
            if (!seenTypes.insert(c.type).second) {
                error(objectWhere + " has more than one " + c.type);
                continue;
            }
            if (c.type == "Transform") {
                checkFieldNames(c, {"position"}, where);
                auto position = c.fields.find("position");
                bool valid = position != c.fields.end() && position->is_array() &&
                             (position->size() == 2 || position->size() == 3);
                for (size_t i = 0; valid && i < position->size(); ++i) {
                    valid = (*position)[i].is_number_integer() && (*position)[i].get<long long>() >= -32768 &&
                            (*position)[i].get<long long>() <= 32767;
                }
                if (!valid) {
                    error("\"position\" of " + where + " must be [x, y] or [x, y, z] in whole pixels (-32768..32767)");
                    continue;
                }
                if (position->size() == 3 && (*position)[2].get<int>() != 0) {
                    diags_.warning(scene_.path, "z of " + where + " is ignored in a tiled2d scene");
                }
                out.local = Position{(*position)[0].get<int>(), (*position)[1].get<int>()};
            } else if (c.type == "SpriteRenderer") {
                out.spriteRenderer = &c;
                checkFieldNames(c, {"frame", "priority", "sprite"}, where);
                auto sprite = c.fields.find("sprite");
                if (sprite == c.fields.end() || !sprite->is_string()) {
                    error("\"sprite\" of " + where + " must be the ID of an imported sprite");
                } else if (!assetIndex_.count(sprite->get<std::string>())) {
                    error(where + " uses sprite " + sprite->get<std::string>() +
                          ", which is not an imported asset of this project");
                } else {
                    out.spriteAsset = sprite->get<std::string>();
                }
                if (auto frame = intField(c.fields, "frame", 0, where); frame && *frame != 0) {
                    error("\"frame\" of " + where + " is " + std::to_string(*frame) +
                          "; sprite sheets with several frames come in Phase 3, use 0");
                }
                if (auto priority = intField(c.fields, "priority", 1, where)) {
                    if (*priority < 0 || *priority > 3) {
                        error("\"priority\" of " + where + " must be 0-3 (0 = in front of all backgrounds)");
                    } else {
                        out.priority = *priority;
                    }
                }
            } else {
                error("unknown component type \"" + c.type + "\" on " + objectWhere +
                      " (known so far: Transform, SpriteRenderer)");
            }
        }
        if (out.spriteRenderer && !out.local) {
            error("SpriteRenderer of " + objectWhere + " needs a Transform on the same object");
            out.spriteRenderer = nullptr;
        }
    }

    // World position = own Transform position + the parent's world position.
    // state_: 0 = not visited, 1 = being computed (a cycle if seen again), 2 = done.
    Position resolveWorld(int index) {
        size_t i = static_cast<size_t>(index);
        if (state_[i] == 2) return world_[i];
        const model::GameObject& object = scene_.objects[i];
        if (state_[i] == 1) {
            error("object \"" + object.name + "\" is its own ancestor (the parent links form a loop)");
            return {};
        }
        state_[i] = 1;
        Position position = checked_[i].local.value_or(Position{});
        if (object.parent) {
            auto parent = byId_.find(*object.parent);
            if (parent == byId_.end()) {
                error("object \"" + object.name + "\" has parent " + *object.parent +
                      ", which is not an object in this scene");
            } else {
                Position base = resolveWorld(parent->second);
                position.x += base.x;
                position.y += base.y;
            }
        }
        world_[i] = position;
        state_[i] = 2;
        return position;
    }

    const model::Scene& scene_;
    const BuildIR& ir_;
    const std::map<std::string, int>& assetIndex_;
    Diagnostics& diags_;
    bool failed_ = false;
    std::map<std::string, int> byId_;
    std::vector<CheckedObject> checked_;
    std::vector<Position> world_;
    std::vector<int> state_;
};

}  // namespace

std::optional<BuildIR> lowerProject(const model::Project& project, Diagnostics& diags) {
    BuildIR ir;
    ir.projectName = project.settings.name;
    ir.romTitle = project.settings.romTitle;
    bool ok = true;

    // Convert every imported image (sorted by path, so names and order are stable).
    std::map<std::string, int> assetIndex;
    std::set<std::string> assetNames;
    for (const model::AssetMeta& meta : project.assets) {
        auto data = assets::convertSpriteFile(project.root / meta.path, meta.path, diags);
        if (!data) {
            ok = false;
            continue;
        }
        SpriteAssetIR asset;
        asset.id = meta.id;
        asset.path = meta.path;
        asset.name = std::filesystem::path(meta.path).stem().generic_string();
        asset.ident = uniqueName(toIdentifier(asset.name), assetNames);
        asset.tileCountName = "k" + toPascalCase(asset.ident) + "TileCount";
        asset.data = std::move(*data);
        assetIndex[meta.id] = static_cast<int>(ir.assets.size());
        ir.assets.push_back(std::move(asset));
    }
    if (!ok) return std::nullopt;

    std::set<std::string> sceneNames;
    for (const model::Scene& scene : project.scenes) {
        std::string ident = uniqueName(toIdentifier(scene.name), sceneNames);
        SceneLowering lowering(scene, ir, assetIndex, diags);
        if (auto lowered = lowering.run(ident)) {
            if (scene.id == project.settings.startScene) ir.startScene = static_cast<int>(ir.scenes.size());
            ir.scenes.push_back(std::move(*lowered));
        } else {
            ok = false;
        }
    }
    if (!ok) return std::nullopt;

    ir.modules.push_back("core");
    for (const SceneIR& scene : ir.scenes) {
        if (scene.usesSprites()) {
            ir.modules.push_back("sprites");
            break;
        }
    }
    return ir;
}

}  // namespace gbe::codegen

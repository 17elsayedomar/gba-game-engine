#include <filesystem>
#include <initializer_list>
#include <map>
#include <set>

#include "gbe/assets/tilemap_converter.hpp"
#include "gbe/codegen/build_ir.hpp"
#include "gbe/common/text.hpp"
#include "gbe/scripts/scripts.hpp"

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
    int frame = 0;
    std::optional<ColliderIR> collider;
    std::optional<AnimatorIR> animator;
    std::vector<ScriptUseIR> scripts;  // `script` = index into the scanned scripts
};

class SceneLowering {
public:
    SceneLowering(const model::Project& project, const model::Scene& scene, const BuildIR& ir,
                  const std::map<std::string, int>& assetIndex, const std::vector<scripts::ScriptInfo>& scripts,
                  Diagnostics& diags)
        : project_(project), scene_(scene), ir_(ir), assetIndex_(assetIndex), scripts_(scripts), diags_(diags) {}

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

        if (scene_.backgroundTilemap) {
            const model::AssetMeta* meta = project_.findAsset(*scene_.backgroundTilemap);
            if (!meta) {
                error("backgroundTilemap " + *scene_.backgroundTilemap + " is not an imported asset");
            } else {
                auto data = assets::convertTilemapFile(project_.root / meta->path, meta->path, diags_);
                if (!data) {
                    failed_ = true;
                } else {
                    TilemapIR tm;
                    tm.assetName = std::filesystem::path(meta->path).stem().generic_string();
                    tm.ident = toIdentifier(tm.assetName);
                    tm.data = std::move(*data);
                    out.tilemap = std::move(tm);
                }
            }
        }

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
        std::set<std::string> instanceNames;
        std::set<int> scriptsUsed;
        for (size_t i = 0; i < scene_.objects.size(); ++i) {
            const model::GameObject& object = scene_.objects[i];
            ObjectIR o;
            o.name = object.name;
            o.index = static_cast<int>(i);
            o.x = world_[i].x;
            o.y = world_[i].y;
            Position local = checked_[i].local.value_or(Position{});
            o.localX = local.x;
            o.localY = local.y;
            if (object.parent) {
                if (auto p = byId_.find(*object.parent); p != byId_.end()) {
                    o.parentName = scene_.objects[static_cast<size_t>(p->second)].name;
                }
            }
            // The parent chain, nearest first (the loop check in resolveWorld guarantees it ends).
            for (std::optional<std::string> up = object.parent; up && !failed_;) {
                auto p = byId_.find(*up);
                if (p == byId_.end()) break;
                o.ancestors.push_back(p->second);
                up = scene_.objects[static_cast<size_t>(p->second)].parent;
            }
            const CheckedObject& c = checked_[i];
            for (ScriptUseIR use : c.scripts) {
                const scripts::ScriptInfo& script = scripts_[static_cast<size_t>(use.script)];
                use.instance =
                    uniqueName(toIdentifier(object.name) + "_" + scripts::fileStemFor(script.name), instanceNames);
                scriptsUsed.insert(use.script);
                o.scripts.push_back(std::move(use));
            }
            if (c.spriteRenderer && assetIndex_.count(c.spriteAsset)) {
                int asset = assetIndex_.at(c.spriteAsset);
                auto [it, isNew] = placementOfAsset.emplace(asset, static_cast<int>(out.placements.size()));
                if (isNew) {
                    out.placements.push_back({asset, nextTile, static_cast<int>(out.placements.size())});
                    nextTile += ir_.assets[static_cast<size_t>(asset)].data.tileCount();
                }
                o.sprite = SpriteIR{nextOam++, it->second, c.priority, c.frame};

                const assets::ConvertedSprite& data = ir_.assets[static_cast<size_t>(asset)].data;
                bool offScreen = o.x >= 240 || o.y >= 160 || o.x + data.width <= 0 || o.y + data.height <= 0;
                if (offScreen) {
                    // World coordinates — a camera (M2.3) can still bring this into view.
                    diags_.warning(scene_.path, "object \"" + object.name + "\" at (" + std::to_string(o.x) + ", " +
                                                    std::to_string(o.y) +
                                                    ") starts outside the 240x160 view (camera may still show it)");
                }
            }
            if (c.collider) o.collider = c.collider;
            if (c.animator) o.animator = c.animator;
            out.objects.push_back(std::move(o));
        }
        out.scriptsUsed.assign(scriptsUsed.begin(), scriptsUsed.end());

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
            if (c.type == "Script") {
                checkScript(c, objectWhere, seenTypes, out);
                continue;
            }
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
                int asset = -1;
                auto sprite = c.fields.find("sprite");
                if (sprite == c.fields.end() || !sprite->is_string()) {
                    error("\"sprite\" of " + where + " must be the ID of an imported sprite");
                } else if (!assetIndex_.count(sprite->get<std::string>())) {
                    error(where + " uses sprite " + sprite->get<std::string>() +
                          ", which is not an imported asset of this project");
                } else {
                    out.spriteAsset = sprite->get<std::string>();
                    asset = assetIndex_.at(out.spriteAsset);
                }
                if (auto frame = intField(c.fields, "frame", 0, where)) {
                    if (*frame < 0) {
                        error("\"frame\" of " + where + " must be 0 or higher");
                    } else if (asset >= 0) {
                        const int frameCount = ir_.assets[static_cast<size_t>(asset)].data.frameCount;
                        if (*frame >= frameCount) {
                            error("\"frame\" of " + where + " is " + std::to_string(*frame) + ", but " +
                                  ir_.assets[static_cast<size_t>(asset)].path + " has only " +
                                  std::to_string(frameCount) + (frameCount == 1 ? " frame" : " frames") +
                                  " (indexes 0-" + std::to_string(frameCount - 1) + ")");
                        } else {
                            out.frame = *frame;
                        }
                    }
                }
                if (auto priority = intField(c.fields, "priority", 1, where)) {
                    if (*priority < 0 || *priority > 3) {
                        error("\"priority\" of " + where + " must be 0-3 (0 = in front of all backgrounds)");
                    } else {
                        out.priority = *priority;
                    }
                }
            } else if (c.type == "BoxCollider") {
                checkFieldNames(c, {"offset", "size", "solid", "static"}, where);
                ColliderIR col;
                auto size = c.fields.find("size");
                bool sizeOk = size != c.fields.end() && size->is_array() && size->size() == 2 &&
                              (*size)[0].is_number_integer() && (*size)[1].is_number_integer();
                if (!sizeOk) {
                    error("\"size\" of " + where + " must be [width, height] in whole pixels");
                } else {
                    col.width = (*size)[0].get<int>();
                    col.height = (*size)[1].get<int>();
                    if (col.width <= 0 || col.height <= 0) {
                        error("\"size\" of " + where + " must be positive (width and height > 0)");
                    } else if (col.width > 32767 || col.height > 32767) {
                        error("\"size\" of " + where + " is too large (max 32767 per side)");
                    }
                }
                auto offset = c.fields.find("offset");
                if (offset != c.fields.end()) {
                    bool offOk = offset->is_array() && offset->size() == 2 && (*offset)[0].is_number_integer() &&
                                 (*offset)[1].is_number_integer();
                    if (!offOk) {
                        error("\"offset\" of " + where + " must be [x, y] in whole pixels");
                    } else {
                        col.offsetX = (*offset)[0].get<int>();
                        col.offsetY = (*offset)[1].get<int>();
                        if (col.offsetX < -32768 || col.offsetX > 32767 || col.offsetY < -32768 ||
                            col.offsetY > 32767) {
                            error("\"offset\" of " + where + " must be in -32768..32767");
                        }
                    }
                }
                auto solid = c.fields.find("solid");
                if (solid != c.fields.end()) {
                    if (!solid->is_boolean()) {
                        error("\"solid\" of " + where + " must be true or false");
                    } else {
                        col.solid = solid->get<bool>();
                    }
                }
                auto isStatic = c.fields.find("static");
                if (isStatic != c.fields.end()) {
                    if (!isStatic->is_boolean()) {
                        error("\"static\" of " + where + " must be true or false");
                    } else {
                        col.isStatic = isStatic->get<bool>();
                    }
                }
                out.collider = col;
            } else if (c.type == "SpriteAnimator") {
                checkFieldNames(c, {"hold", "mode", "playing"}, where);
                AnimatorIR anim;
                if (auto hold = intField(c.fields, "hold", 4, where)) {
                    if (*hold < 1 || *hold > 65535) {
                        error("\"hold\" of " + where + " must be 1-65535 (game frames per picture)");
                    } else {
                        anim.hold = *hold;
                    }
                }
                auto mode = c.fields.find("mode");
                if (mode != c.fields.end()) {
                    if (!mode->is_string()) {
                        error("\"mode\" of " + where + " must be \"loop\", \"pingpong\", or \"once\"");
                    } else {
                        const std::string m = mode->get<std::string>();
                        if (m == "loop") {
                            anim.mode = 0;
                        } else if (m == "pingpong") {
                            anim.mode = 1;
                        } else if (m == "once") {
                            anim.mode = 2;
                        } else {
                            error("\"mode\" of " + where + " must be \"loop\", \"pingpong\", or \"once\"");
                        }
                    }
                }
                auto playing = c.fields.find("playing");
                if (playing != c.fields.end()) {
                    if (!playing->is_boolean()) {
                        error("\"playing\" of " + where + " must be true or false");
                    } else {
                        anim.playing = playing->get<bool>();
                    }
                }
                out.animator = anim;
            } else {
                error("unknown component type \"" + c.type + "\" on " + objectWhere +
                      " (known so far: Transform, SpriteRenderer, BoxCollider, SpriteAnimator, Script)");
            }
        }
        if (out.spriteRenderer && !out.local) {
            error("SpriteRenderer of " + objectWhere + " needs a Transform on the same object");
            out.spriteRenderer = nullptr;
        }
        if (out.collider && !out.local) {
            error("BoxCollider of " + objectWhere + " needs a Transform on the same object");
            out.collider.reset();
        }
        if (out.animator && !out.spriteRenderer) {
            error("SpriteAnimator of " + objectWhere + " needs a SpriteRenderer on the same object");
            out.animator.reset();
        }
    }

    // A Script component: {"script": "PlayerController", "properties": {"speed": "2.25"}}.
    // Several scripts per object are fine, but not the same one twice.
    void checkScript(const model::Component& c, const std::string& objectWhere, std::set<std::string>& seen,
                     CheckedObject& out) {
        checkFieldNames(c, {"properties", "script"}, "Script of " + objectWhere);
        auto name = c.fields.find("script");
        if (name == c.fields.end() || !name->is_string()) {
            error("Script of " + objectWhere + " needs \"script\": the name of a script in scripts/");
            return;
        }
        const std::string scriptName = name->get<std::string>();
        const std::string where = "script " + scriptName + " of " + objectWhere;
        if (!seen.insert("Script " + scriptName).second) {
            error(objectWhere + " has the script " + scriptName + " twice");
            return;
        }
        int found = -1;
        for (size_t i = 0; i < scripts_.size(); ++i) {
            if (scripts_[i].name == scriptName) found = static_cast<int>(i);
        }
        if (found < 0) {
            error(objectWhere + " uses the script " + scriptName + ", but scripts/" +
                  scripts::fileStemFor(scriptName) + ".hpp with \"struct " + scriptName + "\" was not found");
            return;
        }
        const scripts::ScriptInfo& script = scripts_[static_cast<size_t>(found)];

        const json empty = json::object();
        auto stored = c.fields.find("properties");
        const json& values = stored == c.fields.end() ? empty : *stored;
        if (!values.is_object()) {
            error("\"properties\" of " + where + " must be an object such as {\"speed\": \"1.5\"}");
            return;
        }
        // A value for a property the script no longer has: not fatal, the user may
        // have renamed it in the script a moment ago. The value is simply not used.
        for (auto it = values.begin(); it != values.end(); ++it) {
            if (!script.findProperty(it.key())) {
                diags_.warning(scene_.path, where + " sets \"" + it.key() + "\", but " + script.header +
                                                " has no GBE_PROPERTY with that name; the value is ignored");
            }
        }
        ScriptUseIR use;
        use.script = found;
        for (const scripts::Property& p : script.properties) {
            PropertyValueIR v;
            v.name = p.name;
            auto value = values.find(p.name);
            v.isDefault = value == values.end();
            auto expression = scripts::valueExpression(p, v.isDefault ? scripts::defaultValue(p) : *value,
                                                       scene_.path, where, v.text, diags_);
            if (!expression) {
                failed_ = true;
                continue;
            }
            v.expression = *expression;
            use.values.push_back(std::move(v));
        }
        out.scripts.push_back(std::move(use));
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

    const model::Project& project_;
    const model::Scene& scene_;
    const BuildIR& ir_;
    const std::map<std::string, int>& assetIndex_;
    const std::vector<scripts::ScriptInfo>& scripts_;
    Diagnostics& diags_;
    bool failed_ = false;
    std::map<std::string, int> byId_;
    std::vector<CheckedObject> checked_;
    std::vector<Position> world_;
    std::vector<int> state_;
};

bool assetUsedAsSprite(const model::Project& project, const std::string& assetId) {
    for (const model::Scene& scene : project.scenes) {
        for (const model::GameObject& object : scene.objects) {
            for (const model::Component& c : object.components) {
                if (c.type != "SpriteRenderer") continue;
                auto sprite = c.fields.find("sprite");
                if (sprite != c.fields.end() && sprite->is_string() && sprite->get<std::string>() == assetId) {
                    return true;
                }
            }
        }
    }
    return false;
}

}  // namespace

std::optional<BuildIR> lowerProject(const model::Project& project, Diagnostics& diags) {
    BuildIR ir;
    ir.projectName = project.settings.name;
    ir.romTitle = project.settings.romTitle;
    bool ok = true;

    // Convert every imported image that is a legal sprite (sorted by path).
    // Images used only as background tilemaps may be any multiple of 8×8.
    std::map<std::string, int> assetIndex;
    std::set<std::string> assetNames;
    for (const model::AssetMeta& meta : project.assets) {
        Diagnostics spriteDiags;
        auto data = assets::convertSpriteFile(project.root / meta.path, meta.path, spriteDiags, meta.frameWidth,
                                              meta.frameHeight);
        if (!data) {
            if (assetUsedAsSprite(project, meta.id)) {
                for (const Diagnostic& d : spriteDiags.items()) diags.error(d.file, d.line, d.message);
                ok = false;
            } else {
                diags.warning(meta.path, "not a GBA sprite size; it can still be used as a background tilemap");
            }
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

    // The user's scripts. A broken header stops the build here, with its line,
    // instead of later as a less readable compiler error.
    Diagnostics scanDiags;
    const std::vector<scripts::ScriptInfo> available = scripts::scanProject(project.root, scanDiags);
    for (const Diagnostic& d : scanDiags.items()) {
        if (d.severity == Severity::Error) {
            diags.error(d.file, d.line, d.message);
        } else {
            diags.warning(d.file, d.line, d.message);
        }
    }
    if (scanDiags.hasErrors()) return std::nullopt;

    std::set<std::string> sceneNames;
    for (const model::Scene& scene : project.scenes) {
        std::string ident = uniqueName(toIdentifier(scene.name), sceneNames);
        SceneLowering lowering(project, scene, ir, assetIndex, available, diags);
        if (auto lowered = lowering.run(ident)) {
            if (scene.id == project.settings.startScene) ir.startScene = static_cast<int>(ir.scenes.size());
            ir.scenes.push_back(std::move(*lowered));
        } else {
            ok = false;
        }
    }
    if (!ok) return std::nullopt;

    // Keep only the scripts some scene uses (still sorted by name), and renumber.
    std::set<int> used;
    for (const SceneIR& scene : ir.scenes) used.insert(scene.scriptsUsed.begin(), scene.scriptsUsed.end());
    std::map<int, int> renumber;
    for (int index : used) {
        renumber[index] = static_cast<int>(ir.scripts.size());
        const scripts::ScriptInfo& s = available[static_cast<size_t>(index)];
        ir.scripts.push_back({s.name, s.header});
    }
    for (SceneIR& scene : ir.scenes) {
        for (int& index : scene.scriptsUsed) index = renumber.at(index);
        for (ObjectIR& object : scene.objects) {
            for (ScriptUseIR& use : object.scripts) use.script = renumber.at(use.script);
        }
    }

    ir.modules.push_back("core");
    if (ir.usesScripts()) ir.modules.push_back("input");  // scripts read the buttons
    for (const SceneIR& scene : ir.scenes) {
        if (scene.usesSprites()) {
            ir.modules.push_back("sprites");
            break;
        }
    }
    for (const SceneIR& scene : ir.scenes) {
        if (scene.usesTilemap()) {
            ir.modules.push_back("bg");
            break;
        }
    }
    return ir;
}

}  // namespace gbe::codegen

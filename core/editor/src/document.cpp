#include "gbe/editor/document.hpp"

#include <algorithm>
#include <set>
#include <stdexcept>

#include "gbe/codegen/build_ir.hpp"
#include "gbe/codegen/project_ops.hpp"
#include "gbe/common/files.hpp"
#include "gbe/common/ids.hpp"
#include "gbe/common/text.hpp"
#include "gbe/property_text.hpp"

namespace fs = std::filesystem;

namespace gbe::editor {

// =============================================================================
// Reading objects
// =============================================================================

const model::Component* findComponent(const model::GameObject& object, std::string_view type) {
    for (const model::Component& c : object.components) {
        if (c.type == type) return &c;
    }
    return nullptr;
}

const model::GameObject* findObject(const model::Scene& scene, std::string_view id) {
    for (const model::GameObject& o : scene.objects) {
        if (o.id == id) return &o;
    }
    return nullptr;
}

std::optional<Point> localPosition(const model::GameObject& object) {
    const model::Component* transform = findComponent(object, "Transform");
    if (!transform) return std::nullopt;
    auto position = transform->fields.find("position");
    if (position == transform->fields.end() || !position->is_array() || position->size() < 2 ||
        !(*position)[0].is_number_integer() || !(*position)[1].is_number_integer()) {
        return std::nullopt;
    }
    return Point{(*position)[0].get<int>(), (*position)[1].get<int>()};
}

Point worldPosition(const model::Scene& scene, const model::GameObject& object) {
    Point world;
    // Walk up the parents. The depth limit stops a (broken) parent loop from
    // hanging the editor; the code generator reports such loops as errors.
    const model::GameObject* current = &object;
    for (size_t depth = 0; current && depth <= scene.objects.size(); ++depth) {
        Point local = localPosition(*current).value_or(Point{});
        world.x += local.x;
        world.y += local.y;
        current = current->parent ? findObject(scene, *current->parent) : nullptr;
    }
    return world;
}

std::string spriteOf(const model::GameObject& object) {
    const model::Component* renderer = findComponent(object, "SpriteRenderer");
    if (!renderer) return "";
    auto sprite = renderer->fields.find("sprite");
    return sprite != renderer->fields.end() && sprite->is_string() ? sprite->get<std::string>() : "";
}

int frameOf(const model::GameObject& object) {
    const model::Component* renderer = findComponent(object, "SpriteRenderer");
    if (!renderer) return 0;
    auto frame = renderer->fields.find("frame");
    return frame != renderer->fields.end() && frame->is_number_integer() ? frame->get<int>() : 0;
}

namespace {

model::GameObject* findMutable(model::Scene& scene, std::string_view id) {
    for (model::GameObject& o : scene.objects) {
        if (o.id == id) return &o;
    }
    return nullptr;
}

model::Component* findMutableComponent(model::GameObject& object, std::string_view componentId) {
    for (model::Component& c : object.components) {
        if (c.id == componentId) return &c;
    }
    return nullptr;
}

}  // namespace

// =============================================================================
// Opening, saving, importing
// =============================================================================

std::optional<Document> Document::open(const fs::path& root, Diagnostics& diags) {
    auto project = model::loadProject(root, diags);
    if (!project) return std::nullopt;
    Document doc;
    doc.project_ = std::move(*project);
    for (size_t i = 0; i < doc.project_.scenes.size(); ++i) {
        if (doc.project_.scenes[i].id == doc.project_.settings.startScene) doc.sceneIndex_ = i;
    }
    doc.savedText_ = model::serializeScene(doc.scene());
    return doc;
}

bool Document::isModified() const { return model::serializeScene(scene()) != savedText_; }

bool Document::save(Diagnostics& diags) {
    const std::string text = model::serializeScene(scene());
    std::string error;
    if (writeFileIfChanged(project_.root / scene().path, text, error) == WriteOutcome::Failed) {
        diags.error(scene().path, error);
        return false;
    }
    savedText_ = text;
    return true;
}

std::optional<model::AssetMeta> Document::importSprite(const fs::path& image, Diagnostics& diags) {
    auto meta = codegen::importSprite(project_.root, image, diags);
    if (!meta) return std::nullopt;
    auto& assets = project_.assets;
    auto at = std::lower_bound(assets.begin(), assets.end(), *meta,
                               [](const model::AssetMeta& a, const model::AssetMeta& b) { return a.path < b.path; });
    assets.insert(at, *meta);
    ++revision_;
    return meta;
}

std::optional<std::vector<model::AssetMeta>> Document::unpackSprite(const std::string& assetId, int cellWidth,
                                                                    int cellHeight, Diagnostics& diags) {
    auto created = codegen::unpackSpriteSheet(project_.root, assetId, cellWidth, cellHeight, diags);
    if (!created) return std::nullopt;
    auto& assets = project_.assets;
    for (const model::AssetMeta& meta : *created) {
        auto at = std::lower_bound(assets.begin(), assets.end(), meta,
                                   [](const model::AssetMeta& a, const model::AssetMeta& b) { return a.path < b.path; });
        assets.insert(at, meta);
    }
    ++revision_;
    return created;
}

bool Document::deleteAsset(const std::string& assetId, Diagnostics& diags) {
    if (!codegen::deleteAsset(project_.root, assetId, diags)) return false;
    auto& assets = project_.assets;
    assets.erase(std::remove_if(assets.begin(), assets.end(),
                                [&](const model::AssetMeta& a) { return a.id == assetId; }),
                 assets.end());
    spriteCache_.erase(assetId);
    tilemapCache_.erase(assetId);
    ++revision_;
    return true;
}

std::optional<model::AssetMeta> Document::renameAsset(const std::string& assetId, const std::string& newStem,
                                                      Diagnostics& diags) {
    auto updated = codegen::renameAsset(project_.root, assetId, newStem, diags);
    if (!updated) return std::nullopt;
    for (model::AssetMeta& asset : project_.assets) {
        if (asset.id == updated->id) {
            asset.path = updated->path;
            break;
        }
    }
    std::sort(project_.assets.begin(), project_.assets.end(),
              [](const model::AssetMeta& a, const model::AssetMeta& b) { return a.path < b.path; });
    spriteCache_.erase(updated->id);  // path changed; reload next thumb
    tilemapCache_.erase(updated->id);
    ++revision_;
    return updated;
}

std::optional<model::AssetMeta> Document::moveAsset(const std::string& assetId, const std::string& folder,
                                                    Diagnostics& diags) {
    auto updated = codegen::moveAsset(project_.root, assetId, folder, diags);
    if (!updated) return std::nullopt;
    for (model::AssetMeta& asset : project_.assets) {
        if (asset.id == updated->id) {
            asset.path = updated->path;
            break;
        }
    }
    std::sort(project_.assets.begin(), project_.assets.end(),
              [](const model::AssetMeta& a, const model::AssetMeta& b) { return a.path < b.path; });
    spriteCache_.erase(updated->id);
    tilemapCache_.erase(updated->id);
    ++revision_;
    return updated;
}

bool Document::createAssetFolder(const std::string& folder, Diagnostics& diags) {
    if (!codegen::createAssetFolder(project_.root, folder, diags)) return false;
    ++revision_;
    return true;
}

bool Document::deleteAssetFolder(const std::string& folder, Diagnostics& diags) {
    if (!codegen::deleteAssetFolder(project_.root, folder, diags)) return false;
    ++revision_;
    return true;
}

std::string Document::assetName(const model::AssetMeta& asset) {
    return fs::path(asset.path).stem().generic_string();
}

const assets::ConvertedSprite* Document::sprite(const std::string& assetId) const {
    auto cached = spriteCache_.find(assetId);
    if (cached == spriteCache_.end()) {
        std::optional<assets::ConvertedSprite> converted;
        if (const model::AssetMeta* asset = project_.findAsset(assetId)) {
            Diagnostics ignored;  // problems are reported when building
            converted = assets::convertSpriteFile(project_.root / asset->path, asset->path, ignored,
                                                  asset->frameWidth, asset->frameHeight);
        }
        cached = spriteCache_.emplace(assetId, std::move(converted)).first;
    }
    return cached->second ? &*cached->second : nullptr;
}

const assets::ConvertedTilemap* Document::tilemap(const std::string& assetId) const {
    auto cached = tilemapCache_.find(assetId);
    if (cached == tilemapCache_.end()) {
        std::optional<assets::ConvertedTilemap> converted;
        if (const model::AssetMeta* asset = project_.findAsset(assetId)) {
            Diagnostics ignored;
            converted = assets::convertTilemapFile(project_.root / asset->path, asset->path, ignored);
        }
        cached = tilemapCache_.emplace(assetId, std::move(converted)).first;
    }
    return cached->second ? &*cached->second : nullptr;
}

// =============================================================================
// Undo / redo
// =============================================================================

template <typename Change>
bool Document::edit(const std::string& text, const std::string& mergeTag, int session, Change&& change) {
    model::Scene next = scene();
    if (!change(next)) return false;
    // An edit that changes nothing (e.g. a drag that ends where it started)
    // should not create an undo step.
    if (model::serializeScene(next) == model::serializeScene(scene())) return false;

    const bool merge = session != 0 && redo_.empty() && !undo_.empty() && undo_.back().session == session &&
                       undo_.back().mergeTag == mergeTag;
    if (merge) {
        undo_.back().after = next;
    } else {
        undo_.push_back({text, mergeTag, session, scene(), next});
    }
    redo_.clear();
    mutableScene() = std::move(next);
    ++revision_;
    return true;
}

bool Document::undo() {
    if (undo_.empty()) return false;
    mutableScene() = undo_.back().before;
    redo_.push_back(std::move(undo_.back()));
    undo_.pop_back();
    ++revision_;
    return true;
}

bool Document::redo() {
    if (redo_.empty()) return false;
    mutableScene() = redo_.back().after;
    undo_.push_back(std::move(redo_.back()));
    redo_.pop_back();
    ++revision_;
    return true;
}

std::string Document::undoText() const { return undo_.empty() ? "" : undo_.back().text; }
std::string Document::redoText() const { return redo_.empty() ? "" : redo_.back().text; }

// =============================================================================
// Edits
// =============================================================================

std::string Document::uniqueObjectName(const std::string& base) const {
    std::set<std::string> taken;
    for (const model::GameObject& o : scene().objects) taken.insert(o.name);
    if (!taken.count(base)) return base;
    for (int n = 2;; ++n) {
        std::string candidate = base + " " + std::to_string(n);
        if (!taken.count(candidate)) return candidate;
    }
}

std::string Document::createObject(const std::string& name, int x, int y) {
    model::GameObject object;
    object.id = newId("obj");
    object.name = name.empty() ? uniqueObjectName("GameObject") : name;
    object.components.push_back({"Transform", newId("cmp"), {{"position", {x, y}}}});
    edit("Create " + object.name, "", 0, [&](model::Scene& s) {
        s.objects.push_back(object);
        return true;
    });
    return object.id;
}

bool Document::deleteObject(const std::string& objectId) {
    const model::GameObject* object = findObject(scene(), objectId);
    if (!object) return false;
    return edit("Delete " + object->name, "", 0, [&](model::Scene& s) {
        // Collect the object and everything below it in the hierarchy.
        std::set<std::string> doomed{objectId};
        for (bool grew = true; grew;) {
            grew = false;
            for (const model::GameObject& o : s.objects) {
                if (o.parent && doomed.count(*o.parent) && doomed.insert(o.id).second) grew = true;
            }
        }
        std::erase_if(s.objects, [&](const model::GameObject& o) { return doomed.count(o.id) > 0; });
        return true;
    });
}

bool Document::renameObject(const std::string& objectId, const std::string& name, Diagnostics& diags) {
    if (name.empty()) {
        diags.error(scene().path, "an object needs a name");
        return false;
    }
    return edit("Rename to " + name, "", 0, [&](model::Scene& s) {
        model::GameObject* o = findMutable(s, objectId);
        if (!o) return false;
        o->name = name;
        return true;
    });
}

bool Document::moveObject(const std::string& objectId, Point screen, int session) {
    const model::GameObject* object = findObject(scene(), objectId);
    if (!object || !localPosition(*object)) return false;
    Point parentWorld;
    if (object->parent) {
        if (const model::GameObject* parent = findObject(scene(), *object->parent)) {
            parentWorld = worldPosition(scene(), *parent);
        }
    }
    return edit("Move " + object->name, "move " + objectId, session, [&](model::Scene& s) {
        model::GameObject* o = findMutable(s, objectId);
        for (model::Component& c : o->components) {
            if (c.type != "Transform") continue;
            nlohmann::json& position = c.fields["position"];
            position[0] = screen.x - parentWorld.x;
            position[1] = screen.y - parentWorld.y;
            return true;
        }
        return false;
    });
}

bool Document::addComponent(const std::string& objectId, const std::string& type, const std::string& spriteAsset,
                            Diagnostics& diags) {
    const model::GameObject* object = findObject(scene(), objectId);
    if (!object) return false;
    const std::string where = "object \"" + object->name + "\"";
    if (findComponent(*object, type)) {
        diags.error(scene().path, where + " already has a " + type);
        return false;
    }
    model::Component component{type, newId("cmp"), nlohmann::json::object()};
    if (type == "Transform") {
        component.fields["position"] = {0, 0};
    } else if (type == "SpriteRenderer") {
        if (!findComponent(*object, "Transform")) {
            diags.error(scene().path, "a SpriteRenderer needs a Transform on " + where + " (it says where to draw)");
            return false;
        }
        if (!project_.findAsset(spriteAsset)) {
            diags.error(scene().path, "import a sprite first (Assets panel), then add a SpriteRenderer");
            return false;
        }
        component.fields = {{"frame", 0}, {"priority", 1}, {"sprite", spriteAsset}};
    } else if (type == "BoxCollider") {
        if (!findComponent(*object, "Transform")) {
            diags.error(scene().path, "a BoxCollider needs a Transform on " + where + " (it says where the box is)");
            return false;
        }
        // Default 16×16 matches a common GBA sprite size; solid mover (not static).
        component.fields = {{"size", {16, 16}}, {"offset", {0, 0}}, {"solid", true}, {"static", false}};
    } else if (type == "SpriteAnimator") {
        if (!findComponent(*object, "SpriteRenderer")) {
            diags.error(scene().path,
                        "a SpriteAnimator needs a SpriteRenderer on " + where + " (it flips the sheet)");
            return false;
        }
        component.fields = {{"hold", 4}, {"mode", "loop"}, {"playing", true}};
    } else {
        diags.error(scene().path,
                    "unknown component type \"" + type +
                        "\" (known so far: Transform, SpriteRenderer, BoxCollider, SpriteAnimator)");
        return false;
    }
    return edit("Add " + type + " to " + object->name, "", 0, [&](model::Scene& s) {
        findMutable(s, objectId)->components.push_back(component);
        return true;
    });
}

bool Document::removeComponent(const std::string& objectId, const std::string& componentId, Diagnostics& diags) {
    const model::GameObject* object = findObject(scene(), objectId);
    if (!object) return false;
    const model::Component* component = nullptr;
    for (const model::Component& c : object->components) {
        if (c.id == componentId) component = &c;
    }
    if (!component) return false;
    if (component->type == "Transform" && findComponent(*object, "SpriteRenderer")) {
        diags.error(scene().path, "remove the SpriteRenderer of \"" + object->name +
                                      "\" first: it needs the Transform to know where to draw");
        return false;
    }
    if (component->type == "Transform" && findComponent(*object, "BoxCollider")) {
        diags.error(scene().path, "remove the BoxCollider of \"" + object->name +
                                      "\" first: it needs the Transform to know where the box is");
        return false;
    }
    return edit("Remove " + component->type + " from " + object->name, "", 0, [&](model::Scene& s) {
        std::erase_if(findMutable(s, objectId)->components,
                      [&](const model::Component& c) { return c.id == componentId; });
        return true;
    });
}

bool Document::setBackgroundTilemap(const std::string& assetId, Diagnostics& diags) {
    if (!assetId.empty() && !project_.findAsset(assetId)) {
        diags.error(scene().path, "background tilemap asset \"" + assetId + "\" is not an imported image");
        return false;
    }
    const std::optional<std::string> next = assetId.empty() ? std::nullopt : std::optional<std::string>(assetId);
    if (scene().backgroundTilemap == next) return false;
    return edit(assetId.empty() ? "Clear background tilemap" : "Set background tilemap", "", 0,
                [&](model::Scene& s) {
                    s.backgroundTilemap = next;
                    return true;
                });
}

bool Document::setComponentField(const std::string& objectId, const std::string& componentId, const std::string& key,
                                 const nlohmann::json& value, int session, Diagnostics& diags) {
    const model::GameObject* object = findObject(scene(), objectId);
    if (!object) return false;
    const model::Component* existing = nullptr;
    for (const model::Component& c : object->components) {
        if (c.id == componentId) existing = &c;
    }
    if (!existing) return false;

    if (existing->type == "SpriteRenderer" && key == "frame") {
        if (!value.is_number_integer()) {
            diags.error(scene().path, "\"frame\" of SpriteRenderer of \"" + object->name +
                                          "\" must be a whole number");
            return false;
        }
        const int frame = value.get<int>();
        if (frame < 0) {
            diags.error(scene().path, "\"frame\" of SpriteRenderer of \"" + object->name +
                                          "\" must be 0 or higher");
            return false;
        }
        const assets::ConvertedSprite* data = sprite(spriteOf(*object));
        const int frameCount = data ? data->frameCount : 1;
        if (frame >= frameCount) {
            diags.error(scene().path, "\"frame\" of SpriteRenderer of \"" + object->name + "\" is " +
                                          std::to_string(frame) + ", but the sprite has only " +
                                          std::to_string(frameCount) + (frameCount == 1 ? " frame" : " frames") +
                                          " (indexes 0-" + std::to_string(frameCount - 1) + ")");
            return false;
        }
    }
    if (existing->type == "BoxCollider") {
        const std::string where = "BoxCollider of \"" + object->name + "\"";
        if (key == "size") {
            if (!value.is_array() || value.size() != 2 || !value[0].is_number_integer() ||
                !value[1].is_number_integer()) {
                diags.error(scene().path, "\"size\" of " + where + " must be [width, height] in whole pixels");
                return false;
            }
            if (value[0].get<int>() <= 0 || value[1].get<int>() <= 0) {
                diags.error(scene().path, "\"size\" of " + where + " must be positive");
                return false;
            }
        } else if (key == "offset") {
            if (!value.is_array() || value.size() != 2 || !value[0].is_number_integer() ||
                !value[1].is_number_integer()) {
                diags.error(scene().path, "\"offset\" of " + where + " must be [x, y] in whole pixels");
                return false;
            }
        } else if (key == "solid" || key == "static") {
            if (!value.is_boolean()) {
                diags.error(scene().path, "\"" + key + "\" of " + where + " must be true or false");
                return false;
            }
        }
    }
    if (existing->type == "SpriteAnimator") {
        const std::string where = "SpriteAnimator of \"" + object->name + "\"";
        if (key == "hold") {
            if (!value.is_number_integer() || value.get<int>() < 1 || value.get<int>() > 65535) {
                diags.error(scene().path, "\"hold\" of " + where + " must be 1-65535 (game frames per picture)");
                return false;
            }
        } else if (key == "mode") {
            if (!value.is_string() ||
                (value.get<std::string>() != "loop" && value.get<std::string>() != "pingpong" &&
                 value.get<std::string>() != "once")) {
                diags.error(scene().path, "\"mode\" of " + where + " must be \"loop\", \"pingpong\", or \"once\"");
                return false;
            }
        } else if (key == "playing") {
            if (!value.is_boolean()) {
                diags.error(scene().path, "\"playing\" of " + where + " must be true or false");
                return false;
            }
        }
    }

    return edit("Change " + key + " of " + object->name, "field " + componentId + " " + key, session,
                [&](model::Scene& s) {
                    model::Component* c = findMutableComponent(*findMutable(s, objectId), componentId);
                    if (!c) return false;
                    c->fields[key] = value;
                    // Switching to a shorter sheet: keep Frame in range so Play still works.
                    if (c->type == "SpriteRenderer" && key == "sprite" && value.is_string()) {
                        const assets::ConvertedSprite* data = sprite(value.get<std::string>());
                        const int frameCount = data ? data->frameCount : 1;
                        auto frame = c->fields.find("frame");
                        if (frame != c->fields.end() && frame->is_number_integer() && frame->get<int>() >= frameCount) {
                            c->fields["frame"] = 0;
                        }
                    }
                    return true;
                });
}

// =============================================================================
// Build
// =============================================================================

std::optional<ResourceUsage> Document::resources(Diagnostics& diags) const {
    auto ir = codegen::lowerProject(project_, diags);
    if (!ir) return std::nullopt;
    for (const codegen::SceneIR& s : ir->scenes) {
        if (s.id != scene().id) continue;
        ResourceUsage usage;
        for (const codegen::ObjectIR& o : s.objects) usage.sprites += o.sprite ? 1 : 0;
        for (const codegen::AssetPlacement& p : s.placements) {
            usage.tiles += ir->assets[static_cast<size_t>(p.asset)].data.tileCount();
            usage.banks = std::max(usage.banks, p.bank + 1);
        }
        return usage;
    }
    return std::nullopt;
}

std::optional<std::vector<codegen::GeneratedFile>> Document::previewGenerated(Diagnostics& diags) const {
    auto ir = codegen::lowerProject(project_, diags);
    if (!ir) return std::nullopt;
    try {
        return codegen::emitProject(*ir);
    } catch (const std::logic_error& e) {
        diags.error("", std::string("internal error in the code generator (please report it): ") + e.what());
        return std::nullopt;
    }
}

std::optional<codegen::GenerateResult> Document::generate(Diagnostics& diags) const {
    return codegen::generateProject(project_, diags);
}

std::optional<fs::path> Document::romPath() const {
    std::error_code ec;
    fs::path expected = project_.root / (toIdentifier(project_.settings.name) + ".gba");
    if (fs::is_regular_file(expected, ec)) return expected;
    std::vector<fs::path> roms;
    for (const auto& entry : fs::directory_iterator(project_.root, ec)) {
        if (entry.path().extension() == ".gba") roms.push_back(entry.path());
    }
    if (roms.size() == 1) return roms[0];
    return std::nullopt;
}

// =============================================================================
// Scripts (D-017)
// =============================================================================

std::vector<scripts::ScriptInfo> Document::availableScripts(Diagnostics& diags) const {
    return scripts::scanProject(project_.root, diags);
}

bool Document::createScript(const std::string& name, Diagnostics& diags) {
    return codegen::createScript(project_.root, name, diags);
}

bool Document::addScript(const std::string& objectId, const std::string& script, Diagnostics& diags) {
    const model::GameObject* object = findObject(scene(), objectId);
    if (!object) return false;
    const std::string where = "object \"" + object->name + "\"";
    Diagnostics scan;
    bool known = false;
    for (const scripts::ScriptInfo& info : availableScripts(scan)) known = known || info.name == script;
    if (!known) {
        diags.error("scripts", "no script \"" + script + "\" in scripts/ (create it first)");
        return false;
    }
    for (const model::Component& c : object->components) {
        if (c.type == "Script" && c.fields.value("script", "") == script) {
            diags.error(scene().path, where + " already runs " + script);
            return false;
        }
    }
    model::Component component{"Script", newId("cmp"), nlohmann::json::object()};
    component.fields = {{"script", script}, {"properties", nlohmann::json::object()}};
    return edit("Add " + script + " to " + object->name, "", 0, [&](model::Scene& s) {
        findMutable(s, objectId)->components.push_back(component);
        return true;
    });
}

bool Document::setScriptValue(const std::string& objectId, const std::string& componentId, const std::string& property,
                              const std::string& text, int session, Diagnostics& diags) {
    const model::GameObject* object = findObject(scene(), objectId);
    if (!object) return false;
    const model::Component* component = nullptr;
    for (const model::Component& c : object->components) {
        if (c.id == componentId) component = &c;
    }
    if (!component || component->type != "Script") return false;

    const std::string scriptName = component->fields.value("script", "");
    const std::string where = "\"" + property + "\" of " + scriptName + " on " + object->name;
    Diagnostics scan;
    const scripts::ScriptInfo* info = nullptr;
    std::vector<scripts::ScriptInfo> all = availableScripts(scan);
    for (const scripts::ScriptInfo& s : all) {
        if (s.name == scriptName) info = &s;
    }
    if (!info) {
        diags.error("scripts", "the script file for " + scriptName + " is missing (scripts/" +
                                   scripts::fileStemFor(scriptName) + ".hpp)");
        return false;
    }
    const scripts::Property* prop = info->findProperty(property);
    if (!prop) {
        diags.error(info->header, "no GBE_PROPERTY named \"" + property + "\"");
        return false;
    }

    // Turn the typed text into the value stored in the scene, exactly as the file
    // format writes it (fixed = exact decimal text, int = number, bool = true/false).
    nlohmann::json value;
    if (prop->type == scripts::PropertyType::Fixed) {
        std::string problem;
        auto raw = scripts::parseFixedText(text, problem);
        if (!raw) {
            diags.error(where, problem);
            return false;
        }
        value = scripts::fixedText(*raw);
    } else if (prop->type == scripts::PropertyType::Int) {
        s32 number = 0;
        if (property_text::parse_int(text.c_str(), number) != property_text::Result::Ok) {
            diags.error(where, "\"" + text + "\" is not a whole number");
            return false;
        }
        value = number;
    } else {
        bool flag = false;
        if (property_text::parse_bool(text.c_str(), flag) != property_text::Result::Ok) {
            diags.error(where, "\"" + text + "\" is not true or false");
            return false;
        }
        value = flag;
    }
    // The same check the generator makes (range, and that it can be written as code).
    std::string shown;
    if (!scripts::valueExpression(*prop, value, info->header, where, shown, diags)) return false;

    return edit("Change " + property + " of " + object->name, "script " + componentId + " " + property, session,
                [&](model::Scene& s) {
                    model::Component* c = findMutableComponent(*findMutable(s, objectId), componentId);
                    if (!c) return false;
                    c->fields["properties"][property] = value;
                    return true;
                });
}

}  // namespace gbe::editor


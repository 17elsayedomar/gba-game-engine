#include <algorithm>

#include "gbe/codegen/generate.hpp"
#include "gbe/codegen/template.hpp"
#include "gbe/common/text.hpp"

namespace gbe::codegen {
namespace {

std::string join(const std::vector<std::string>& parts, std::string_view separator) {
    std::string out;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) out += separator;
        out += parts[i];
    }
    return out;
}

std::string quoteName(std::string_view name) { return "\"" + commentSafe(name) + "\""; }

std::string banner(const std::string& file, const std::string& source, const std::string& subject) {
    return renderBlock("codegen/banner_cpp.tmpl", {{"file", file}, {"source", source}, {"subject", subject}});
}

std::string sceneHeaderName(const SceneIR& scene) { return "gen_scene_" + scene.ident + ".hpp"; }
std::string sceneNamespace(const SceneIR& scene) { return "scene_" + scene.ident; }

// --- gen_assets.hpp / gen_assets.cpp ----------------------------------------------

std::string assetRule(const SpriteAssetIR& asset) {
    return ruleComment("", "Sprite " + quoteName(asset.name) + " (" + commentSafe(asset.path) + ")");
}

TemplateVars assetVars(const SpriteAssetIR& asset) {
    const assets::ConvertedSprite& d = asset.data;
    TemplateVars vars;
    vars["rule"] = assetRule(asset);
    vars["ident"] = asset.ident;
    vars["tile_count_name"] = asset.tileCountName;
    vars["tile_count"] = std::to_string(d.tileCount());
    vars["word_count"] = std::to_string(d.tiles.size());
    vars["width"] = std::to_string(d.width);
    vars["height"] = std::to_string(d.height);
    vars["tile_text"] = plural(d.tileCount(), "tile", "tiles");
    vars["color_text"] =
        d.colorCount == 0 ? "only transparent pixels" : plural(d.colorCount, "color", "colors") + " + transparent";
    if (d.colorCount == 0) {
        vars["palette_note"] = "this image has no other colors.";
    } else if (d.colorCount == 1) {
        vars["palette_note"] = "index 1 is the image's only color.";
    } else {
        vars["palette_note"] = "indices 1-" + std::to_string(d.colorCount) +
                               " are the image's colors in order of first appearance.";
    }

    std::vector<std::string> paletteRows;
    for (size_t row = 0; row < 2; ++row) {
        std::vector<std::string> cells;
        for (size_t i = 0; i < 8; ++i) cells.push_back(hex4(d.palette[row * 8 + i]) + ",");
        paletteRows.push_back("    " + join(cells, " "));
    }
    vars["palette_rows"] = join(paletteRows, "\n");

    std::vector<std::string> tileRows;
    for (size_t tile = 0; tile < d.tiles.size() / 8; ++tile) {
        std::vector<std::string> cells;
        for (size_t i = 0; i < 8; ++i) cells.push_back(hex8(d.tiles[tile * 8 + i]) + ",");
        tileRows.push_back("    " + join(cells, " ") + "  // tile " + std::to_string(tile));
    }
    vars["tile_rows"] = join(tileRows, "\n");
    return vars;
}

GeneratedFile emitAssetsHeader(const BuildIR& ir) {
    std::vector<std::string> blocks;
    for (const SpriteAssetIR& asset : ir.assets) blocks.push_back(renderTemplate("codegen/asset_sprite_decl.tmpl", assetVars(asset)));
    const std::string name = "gen_assets.hpp";
    return {name, renderTemplate("codegen/assets_hpp.tmpl",
                                 {{"banner", banner(name, "the project's assets", "the assets")},
                                  {"declarations", join(blocks, "\n")}})};
}

GeneratedFile emitAssetsSource(const BuildIR& ir) {
    std::vector<std::string> blocks;
    for (const SpriteAssetIR& asset : ir.assets) blocks.push_back(renderTemplate("codegen/asset_sprite_data.tmpl", assetVars(asset)));
    const std::string name = "gen_assets.cpp";
    return {name, renderTemplate("codegen/assets_cpp.tmpl",
                                 {{"banner", banner(name, "the project's assets", "the assets")},
                                  {"definitions", join(blocks, "\n")}})};
}

// --- gen_scene_<name>.hpp / .cpp ----------------------------------------------------

std::string sceneBanner(const SceneIR& scene, const std::string& file) {
    return banner(file, "scene " + quoteName(scene.name), "the scene");
}

std::string vramPlan(const BuildIR& ir, const SceneIR& scene) {
    if (!scene.usesSprites()) return "";
    std::vector<std::pair<std::string, std::string>> rows;  // label, asset name
    for (const AssetPlacement& p : scene.placements) {
        const SpriteAssetIR& asset = ir.assets[static_cast<size_t>(p.asset)];
        int last = p.firstTile + asset.data.tileCount() - 1;
        std::string tiles = asset.data.tileCount() == 1
                                ? "sprite tile " + std::to_string(p.firstTile)
                                : "sprite tiles " + std::to_string(p.firstTile) + "-" + std::to_string(last);
        rows.push_back({tiles, commentSafe(asset.name)});
        rows.push_back({"sprite palette bank " + std::to_string(p.bank), commentSafe(asset.name)});
    }
    size_t width = 0;
    for (const auto& row : rows) width = std::max(width, row.first.size());
    std::vector<std::string> lines;
    for (const auto& row : rows) {
        lines.push_back("//   " + row.first + std::string(width + 3 - row.first.size(), ' ') + row.second);
    }
    return renderTemplate("codegen/scene_vram_plan.tmpl",
                          {{"rule", ruleComment("", "Video memory plan for this scene")}, {"lines", join(lines, "\n")}});
}

std::string spriteLoads(const BuildIR& ir, const SceneIR& scene) {
    std::vector<std::string> blocks;
    for (const AssetPlacement& p : scene.placements) {
        const SpriteAssetIR& asset = ir.assets[static_cast<size_t>(p.asset)];
        blocks.push_back(renderBlock("codegen/scene_sprite_load.tmpl",
                                     {{"asset_name", commentSafe(asset.name)},
                                      {"first_tile", std::to_string(p.firstTile)},
                                      {"ident", asset.ident},
                                      {"tile_count_name", asset.tileCountName},
                                      {"bank", std::to_string(p.bank)}}));
    }
    return join(blocks, "\n");
}

// Sets one object's script values in load(): one line per GBE_PROPERTY.
std::string scriptValues(const BuildIR& ir, const ScriptUseIR& use) {
    const ScriptIR& script = ir.scripts[static_cast<size_t>(use.script)];
    std::vector<std::string> lines;
    for (const PropertyValueIR& v : use.values) {
        std::string note;
        bool showText = v.text != v.expression;  // gbe::fixed::from_raw(576) -> also show "2.25"
        if (showText && v.isDefault) {
            note = "  // " + v.text + ", the script's default";
        } else if (showText) {
            note = "  // " + v.text;
        } else if (v.isDefault) {
            note = "  // the script's default";
        }
        lines.push_back("    " + use.instance + "." + v.name + " = " + v.expression + ";" + note);
    }
    // The heading must not depend on which values were changed, so that changing
    // one value in the Inspector changes exactly one line of generated code.
    std::string valuesText = use.values.empty()
                                 ? "it has no GBE_PROPERTY values to set."
                                 : "its GBE_PROPERTY values, as set in the editor's Inspector.";
    return renderBlock("codegen/scene_object_script.tmpl", {{"script", script.name},
                                                            {"values_text", valuesText},
                                                            {"assignments", join(lines, "\n")}});
}

std::string objectBlocks(const BuildIR& ir, const SceneIR& scene) {
    static constexpr const char* kShapeNames[3] = {"Square", "Wide", "Tall"};
    std::vector<std::string> blocks;
    for (const ObjectIR& o : scene.objects) {
        std::vector<std::string> parts;
        std::string spriteInit;
        if (o.sprite) {
            const AssetPlacement& p = scene.placements[static_cast<size_t>(o.sprite->placement)];
            const SpriteAssetIR& asset = ir.assets[static_cast<size_t>(p.asset)];
            const int tilesPerFrame = asset.data.tilesPerFrame();
            const int tile = p.firstTile + o.sprite->frame * tilesPerFrame;
            spriteInit = renderBlock("codegen/scene_object_sprite_init.tmpl",
                                     {{"oam", std::to_string(o.sprite->oamIndex)},
                                      {"frame", std::to_string(o.sprite->frame)},
                                      {"frame_count", std::to_string(asset.data.frameCount)},
                                      {"first_tile", std::to_string(p.firstTile)},
                                      {"tiles_per_frame", std::to_string(tilesPerFrame)}});
            parts.push_back(renderBlock("codegen/scene_object_sprite.tmpl",
                                        {{"asset_name", commentSafe(asset.name)},
                                         {"width", std::to_string(asset.data.width)},
                                         {"height", std::to_string(asset.data.height)},
                                         {"oam", std::to_string(o.sprite->oamIndex)},
                                         {"priority", std::to_string(o.sprite->priority)},
                                         {"tile", std::to_string(tile)},
                                         {"bank", std::to_string(p.bank)},
                                         {"shape", kShapeNames[asset.data.objSize.shape]},
                                         {"size", std::to_string(asset.data.objSize.size)}}));
        }
        for (const ScriptUseIR& use : o.scripts) parts.push_back(scriptValues(ir, use));
        std::string body = parts.empty() ? renderBlock("codegen/scene_object_empty.tmpl", {}) : join(parts, "\n");
        std::string parentNote;
        if (o.parentName) {
            parentNote = " Its Transform position is relative to its parent " + quoteName(*o.parentName) +
                         "; this is the resulting screen position.";
        }
        std::string memberInits = spriteInit;
        if (o.collider) {
            const ColliderIR& col = *o.collider;
            std::string colliderInit = renderBlock(
                "codegen/scene_object_collider_init.tmpl",
                {{"width", std::to_string(col.width)},
                 {"height", std::to_string(col.height)},
                 {"offset_x", std::to_string(col.offsetX)},
                 {"offset_y", std::to_string(col.offsetY)},
                 {"solid", col.solid ? "true" : "false"},
                 {"is_static", col.isStatic ? "true" : "false"}});
            if (!memberInits.empty() && memberInits.back() != '\n') memberInits.push_back('\n');
            memberInits += colliderInit;
        }
        if (o.animator) {
            const AnimatorIR& anim = *o.animator;
            std::string animatorInit = renderBlock(
                "codegen/scene_object_animator_init.tmpl",
                {{"hold", std::to_string(anim.hold)},
                 {"mode", std::to_string(anim.mode)},
                 {"playing", anim.playing ? "true" : "false"}});
            if (!memberInits.empty() && memberInits.back() != '\n') memberInits.push_back('\n');
            memberInits += animatorInit;
        }
        blocks.push_back(renderBlock(
            "codegen/scene_object.tmpl",
            {{"rule", ruleComment("    ", "GameObject " + quoteName(o.name) + " (scene " + quoteName(scene.name) + ")")},
             {"x", std::to_string(o.x)},
             {"y", std::to_string(o.y)},
             {"index", std::to_string(o.index)},
             {"local_x", std::to_string(o.localX)},
             {"local_y", std::to_string(o.localY)},
             {"parent_note", parentNote},
             {"member_inits", memberInits},
             {"body", body}}));
    }
    return join(blocks, "\n");
}

// "objects[1].x" or, for a child, "(objects[1].x + objects[0].x)": world position.
std::string worldCoordinate(const ObjectIR& o, const char* axis) {
    std::string sum = "objects[" + std::to_string(o.index) + "]." + axis;
    if (o.ancestors.empty()) return sum;
    for (int a : o.ancestors) sum += " + objects[" + std::to_string(a) + "]." + axis;
    return "(" + sum + ")";
}

std::string placeSprites(const SceneIR& scene) {
    std::vector<std::string> lines;
    for (const ObjectIR& o : scene.objects) {
        if (!o.sprite) continue;
        const std::string obj = "objects[" + std::to_string(o.index) + "]";
        const std::string oam = std::to_string(o.sprite->oamIndex);
        // Screen = world − camera (fixed-point subtract, then whole pixels).
        lines.push_back("    gbe::sprites::set_position(" + oam + ",  // " + quoteName(o.name) + "\n        (" +
                        worldCoordinate(o, "x") + " - gbe::camera::x).to_int(),\n        (" +
                        worldCoordinate(o, "y") + " - gbe::camera::y).to_int());");
        lines.push_back("    gbe::sprites::set_tile(" + oam + ", " + obj + ".tile_index());");
    }
    if (lines.empty()) return "";
    return renderBlock("codegen/scene_place_sprites.tmpl", {{"lines", join(lines, "\n")}});
}

// The scene's variables: the objects table, one copy of each attached script, place_sprites().
std::string sceneState(const BuildIR& ir, const SceneIR& scene) {
    if (scene.objects.empty()) return "";
    std::vector<std::string> instances;
    for (const ObjectIR& o : scene.objects) {
        for (const ScriptUseIR& use : o.scripts) {
            const ScriptIR& script = ir.scripts[static_cast<size_t>(use.script)];
            instances.push_back(renderBlock("codegen/scene_script_instance.tmpl", {{"script", script.name},
                                                                                  {"object_name", commentSafe(o.name)},
                                                                                  {"header", script.header},
                                                                                  {"instance", use.instance}}));
        }
    }
    return renderTemplate("codegen/scene_state.tmpl",
                          {{"rule", ruleComment("", "Objects and scripts")},
                           {"object_count", std::to_string(scene.objects.size())},
                           {"instances", join(instances, "\n")},
                           {"place_sprites", placeSprites(scene)}});
}

std::string scriptIncludes(const BuildIR& ir, const SceneIR& scene) {
    if (!scene.usesScripts()) return "";
    std::string out = "\n// Scripts used in this scene (yours, in scripts/).";
    for (int index : scene.scriptsUsed) out += "\n#include \"../" + ir.scripts[static_cast<size_t>(index)].header + "\"";
    return out;
}

std::string updateBody(const SceneIR& scene) {
    if (!scene.usesScripts() && !scene.usesColliders() && !scene.usesAnimators()) {
        return renderBlock("codegen/scene_update_static.tmpl", {});
    }
    std::vector<std::string> calls;
    for (const ObjectIR& o : scene.objects) {
        for (const ScriptUseIR& use : o.scripts) {
            calls.push_back("    " + use.instance + ".update(objects[" + std::to_string(o.index) + "]);  // " +
                            quoteName(o.name));
        }
    }
    // Clips after scripts (scripts may pause with anim_playing), before physics.
    // Leading '\n' so unused scenes keep the same generated spacing.
    std::string animation;
    if (scene.usesAnimators()) {
        animation = "\n    // SpriteAnimator clips: step sheet frames (hold / loop / ping-pong / once).\n"
                    "    gbe::animation::advance_all(objects, " +
                    std::to_string(scene.objects.size()) + ");";
    }
    // Physics after scripts, before place_sprites (ARCHITECTURE loop order).
    std::string physics;
    if (scene.usesColliders()) {
        physics = "    // Solid BoxColliders: push movers out of static solids (AABB).\n"
                  "    gbe::collision::resolve_solids(objects, " +
                  std::to_string(scene.objects.size()) + ");";
    }
    const std::string place = scene.usesSprites() ? "    place_sprites();" : "";
    if (!scene.usesScripts()) {
        // Animator and/or colliders without scripts still need a per-frame update.
        return renderBlock("codegen/scene_update_scripts.tmpl",
                           {{"calls", "    // No scripts in this scene."},
                            {"animation", animation},
                            {"physics", physics},
                            {"place", place}});
    }
    return renderBlock("codegen/scene_update_scripts.tmpl",
                       {{"calls", join(calls, "\n")},
                        {"animation", animation},
                        {"physics", physics},
                        {"place", place}});
}

GeneratedFile emitSceneHeader(const SceneIR& scene) {
    const std::string name = sceneHeaderName(scene);
    return {name, renderTemplate("codegen/scene_hpp.tmpl", {{"banner", sceneBanner(scene, name)},
                                                            {"namespace", sceneNamespace(scene)},
                                                            {"scene_name", commentSafe(scene.name)}})};
}

std::string tilemapData(const SceneIR& scene) {
    if (!scene.tilemap) return "";
    const TilemapIR& tm = *scene.tilemap;
    const assets::ConvertedTilemap& d = tm.data;
    TemplateVars vars;
    vars["asset_name"] = commentSafe(tm.assetName);
    vars["ident"] = tm.ident;
    vars["word_count"] = std::to_string(d.tiles.size());

    std::vector<std::string> paletteRows;
    for (size_t row = 0; row < 2; ++row) {
        std::vector<std::string> cells;
        for (size_t i = 0; i < 8; ++i) cells.push_back(hex4(d.palette[row * 8 + i]) + ",");
        paletteRows.push_back("    " + join(cells, " "));
    }
    vars["palette_rows"] = join(paletteRows, "\n");

    std::vector<std::string> tileRows;
    for (size_t tile = 0; tile < d.tiles.size() / 8; ++tile) {
        std::vector<std::string> cells;
        for (size_t i = 0; i < 8; ++i) cells.push_back(hex8(d.tiles[tile * 8 + i]) + ",");
        tileRows.push_back("    " + join(cells, " ") + "  // tile " + std::to_string(tile));
    }
    vars["tile_rows"] = join(tileRows, "\n");

    std::vector<std::string> mapRows;
    for (size_t row = 0; row < d.map.size(); row += 16) {
        std::vector<std::string> cells;
        for (size_t i = 0; i < 16 && row + i < d.map.size(); ++i) {
            cells.push_back(std::to_string(d.map[row + i]) + ",");
        }
        mapRows.push_back("    " + join(cells, " "));
    }
    vars["map_rows"] = join(mapRows, "\n");
    return renderTemplate("codegen/scene_tilemap_data.tmpl", vars);
}

std::string tilemapLoad(const SceneIR& scene) {
    if (!scene.tilemap) return "";
    const TilemapIR& tm = *scene.tilemap;
    return renderBlock("codegen/scene_tilemap_load.tmpl",
                       {{"asset_name", commentSafe(tm.assetName)},
                        {"ident", tm.ident},
                        {"tile_count", std::to_string(tm.data.uniqueTileCount())},
                        {"word_count", std::to_string(tm.data.tiles.size())}});
}

GeneratedFile emitSceneSource(const BuildIR& ir, const SceneIR& scene) {
    const std::string name = "gen_scene_" + scene.ident + ".cpp";
    TemplateVars vars;
    vars["banner"] = sceneBanner(scene, name);
    vars["header"] = sceneHeaderName(scene);
    vars["namespace"] = sceneNamespace(scene);
    vars["vram_plan"] = vramPlan(ir, scene);
    vars["background_hex"] = scene.backgroundHex;
    vars["r"] = std::to_string(scene.red5);
    vars["g"] = std::to_string(scene.green5);
    vars["b"] = std::to_string(scene.blue5);
    vars["script_includes"] = scriptIncludes(ir, scene);
    vars["state"] = sceneState(ir, scene);
    vars["tilemap_data"] = tilemapData(scene);
    vars["tilemap_load"] = tilemapLoad(scene);
    vars["sprite_loads"] = spriteLoads(ir, scene);
    vars["objects"] = objectBlocks(ir, scene);
    vars["place_call"] = scene.usesSprites() ? renderBlock("codegen/scene_place_call.tmpl", {}) : "";
    vars["update_body"] = updateBody(scene);
    vars["commit"] = scene.usesSprites() ? renderBlock("codegen/scene_commit.tmpl", {}) : "";
    vars["video_mode"] = std::to_string(scene.videoMode);
    std::string layers;
    if (scene.usesTilemap() && scene.usesSprites()) layers = "with BG0 tilemap and sprites";
    else if (scene.usesTilemap()) layers = "with BG0 tilemap";
    else if (scene.usesSprites()) layers = "with the sprite layer on";
    else layers = "with no layers in use yet";
    vars["video_text"] = layers;
    vars["sprites_on"] = scene.usesSprites() ? "true" : "false";
    // Omit .bg0 when false so scenes without a tilemap keep the same generated text.
    vars["bg0_field"] = scene.usesTilemap() ? ", .bg0 = true" : "";
    vars["bg_include"] = scene.usesTilemap() ? "#include \"gbe/bg.hpp\"\n" : "";
    vars["animation_include"] = scene.usesAnimators() ? "#include \"gbe/animation.hpp\"\n" : "";
    return {name, renderTemplate("codegen/scene_cpp.tmpl", vars)};
}

// --- gen_game.hpp / gen_game.cpp / gen_build.mk ----------------------------------------

bool usesModule(const BuildIR& ir, std::string_view module) {
    return std::find(ir.modules.begin(), ir.modules.end(), module) != ir.modules.end();
}

GeneratedFile emitGameHeader(const BuildIR& ir) {
    const std::string name = "gen_game.hpp";
    const SceneIR& start = ir.scenes[static_cast<size_t>(ir.startScene)];
    return {name, renderTemplate("codegen/game_hpp.tmpl",
                                 {{"banner", banner(name, "the project settings", "the project")},
                                  {"start_scene", commentSafe(start.name)}})};
}

GeneratedFile emitGameSource(const BuildIR& ir) {
    const std::string name = "gen_game.cpp";
    const SceneIR& start = ir.scenes[static_cast<size_t>(ir.startScene)];
    std::vector<std::string> optionalModules(ir.modules.begin(), ir.modules.end());
    optionalModules.erase(std::remove(optionalModules.begin(), optionalModules.end(), "core"), optionalModules.end());
    bool sprites = usesModule(ir, "sprites");
    bool input = usesModule(ir, "input");
    std::vector<std::string> includes;
    if (input) includes.push_back("#include \"gbe/hw.hpp\"\n#include \"gbe/input.hpp\"");
    if (sprites) includes.push_back("#include \"gbe/sprites.hpp\"");
    return {name, renderTemplate("codegen/game_cpp.tmpl",
                                 {{"banner", banner(name, "the project settings", "the project")},
                                  {"start_header", sceneHeaderName(start)},
                                  {"start_namespace", sceneNamespace(start)},
                                  {"start_scene", commentSafe(start.name)},
                                  {"runtime_includes", includes.empty() ? "" : "\n" + join(includes, "\n")},
                                  {"module_list", optionalModules.empty() ? "none besides core" : join(optionalModules, ", ")},
                                  {"module_inits", sprites ? "    gbe::sprites::init();" : ""},
                                  {"input_update", input ? renderBlock("codegen/game_input_update.tmpl", {}) : ""},
                                  {"vblank_body", sprites ? "    gbe::sprites::commit();" : ""}})};
}

GeneratedFile emitBuildMakefile(const BuildIR& ir) {
    return {"gen_build.mk",
            renderTemplate("codegen/build_mk.tmpl", {{"rom_title", ir.romTitle}, {"modules", join(ir.modules, " ")}})};
}

}  // namespace

std::vector<GeneratedFile> emitProject(const BuildIR& ir) {
    std::vector<GeneratedFile> files;
    files.push_back(emitAssetsHeader(ir));
    files.push_back(emitAssetsSource(ir));
    files.push_back(emitBuildMakefile(ir));
    files.push_back(emitGameHeader(ir));
    files.push_back(emitGameSource(ir));
    for (const SceneIR& scene : ir.scenes) {
        files.push_back(emitSceneHeader(scene));
        files.push_back(emitSceneSource(ir, scene));
    }
    std::sort(files.begin(), files.end(),
              [](const GeneratedFile& a, const GeneratedFile& b) { return a.name < b.name; });
    return files;
}

}  // namespace gbe::codegen

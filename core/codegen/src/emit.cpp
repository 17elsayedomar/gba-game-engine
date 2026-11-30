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

std::string objectBlocks(const BuildIR& ir, const SceneIR& scene) {
    static constexpr const char* kShapeNames[3] = {"Square", "Wide", "Tall"};
    std::vector<std::string> blocks;
    for (const ObjectIR& o : scene.objects) {
        std::string body;
        if (o.sprite) {
            const AssetPlacement& p = scene.placements[static_cast<size_t>(o.sprite->placement)];
            const SpriteAssetIR& asset = ir.assets[static_cast<size_t>(p.asset)];
            body = renderBlock("codegen/scene_object_sprite.tmpl",
                               {{"asset_name", commentSafe(asset.name)},
                                {"width", std::to_string(asset.data.width)},
                                {"height", std::to_string(asset.data.height)},
                                {"oam", std::to_string(o.sprite->oamIndex)},
                                {"priority", std::to_string(o.sprite->priority)},
                                {"x", std::to_string(o.x)},
                                {"y", std::to_string(o.y)},
                                {"tile", std::to_string(p.firstTile)},
                                {"bank", std::to_string(p.bank)},
                                {"shape", kShapeNames[asset.data.objSize.shape]},
                                {"size", std::to_string(asset.data.objSize.size)}});
        } else {
            body = renderBlock("codegen/scene_object_empty.tmpl", {});
        }
        std::string parentNote;
        if (o.parentName) {
            parentNote = " Its Transform position is relative to its parent " + quoteName(*o.parentName) +
                         "; this is the resulting screen position.";
        }
        blocks.push_back(renderBlock(
            "codegen/scene_object.tmpl",
            {{"rule", ruleComment("    ", "GameObject " + quoteName(o.name) + " (scene " + quoteName(scene.name) + ")")},
             {"x", std::to_string(o.x)},
             {"y", std::to_string(o.y)},
             {"parent_note", parentNote},
             {"body", body}}));
    }
    return join(blocks, "\n");
}

GeneratedFile emitSceneHeader(const SceneIR& scene) {
    const std::string name = sceneHeaderName(scene);
    return {name, renderTemplate("codegen/scene_hpp.tmpl", {{"banner", sceneBanner(scene, name)},
                                                            {"namespace", sceneNamespace(scene)},
                                                            {"scene_name", commentSafe(scene.name)}})};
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
    vars["sprite_loads"] = spriteLoads(ir, scene);
    vars["objects"] = objectBlocks(ir, scene);
    vars["commit"] = scene.usesSprites() ? renderBlock("codegen/scene_commit.tmpl", {}) : "";
    vars["video_mode"] = std::to_string(scene.videoMode);
    vars["video_text"] = scene.usesSprites() ? "with the sprite layer on" : "with no layers in use yet";
    vars["sprites_on"] = scene.usesSprites() ? "true" : "false";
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
    return {name, renderTemplate("codegen/game_cpp.tmpl",
                                 {{"banner", banner(name, "the project settings", "the project")},
                                  {"start_header", sceneHeaderName(start)},
                                  {"start_namespace", sceneNamespace(start)},
                                  {"module_list", optionalModules.empty() ? "none besides core" : join(optionalModules, ", ")},
                                  {"module_inits", sprites ? "    gbe::sprites::init();" : ""},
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

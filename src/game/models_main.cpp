// aeternum_models: writes the project's army miniatures and the scenery of the sieges as glTF binary files
// (docs/miniatures.md) and reads each one back with the game's own loader.
//
//   aeternum_models [--out DIR]     (default assets/armies/models)
//
// Exit codes: 0 written and verified, 1 a model failed, 2 usage.

#include <cstdio>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "game/miniatures.hpp"

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    fs::path out = "assets/armies/models";
    const std::vector<std::string> args(argv + 1, argv + argc);
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--out" && i + 1 < args.size()) out = args[++i];
        else {
            std::cerr << "usage: aeternum_models [--out DIR]\n";
            return 2;
        }
    }
    std::error_code ec;
    fs::create_directories(out, ec);
    int failed = 0;
    // The figures, then the scenery of the sieges.
    std::vector<std::string> categories = aeternum::game::generated_categories();
    for (const std::string& s : aeternum::game::generated_structures()) categories.push_back(s);
    for (const std::string& category : categories) {
        const auto model = aeternum::game::generate_model(category);
        std::string error;
        const fs::path file = out / (category + ".glb");
        if (!model || !aeternum::game::write_glb(*model, file, error)) {
            std::cerr << category << ": " << (error.empty() ? "not generated" : error) << "\n";
            ++failed;
            continue;
        }
        // Read back as the game does: what was written is what will be drawn.
        const auto back = aeternum::game::read_gltf(file, 0, 0, error);
        if (!back || back->lod.size() != model->lod.size()) {
            std::cerr << category << ": written but not readable: " << error << "\n";
            ++failed;
            continue;
        }
        std::printf("%-16s %s  %zu bytes, levels:", category.c_str(), file.generic_string().c_str(), static_cast<std::size_t>(fs::file_size(file)));
        for (const auto& lod : model->lod) std::printf(" %zu", lod.triangles());
        std::printf(" triangles, %zu materials\n", model->lod.front().materials.size());
    }
    return failed == 0 ? 0 : 1;
}

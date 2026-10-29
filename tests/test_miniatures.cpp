// 3D miniatures of the armies (docs/miniatures.md): the generated models are
// sound meshes in metres, they survive the GLB round trip through cgltf with
// their materials and banner, damaged or missing files fail with a reason, the
// manifest names every model with its licence, and an army becomes a small
// formation that follows its regiments, its march and the zoom.

#include <gtest/gtest.h>

#include <cmath>
#include <fstream>
#include <numbers>

#include "game/miniatures.hpp"
#include "test_support.hpp"

using namespace aeternum;
namespace fs = std::filesystem;

namespace {

fs::path fresh(const std::string& name) {
    const auto dir = test::temp_dir(name);
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir);
    return dir;
}

game::ArmyFigures figures(int infantry, int cavalry) {
    game::ArmyFigures f;
    if (infantry >= cavalry && infantry > 0) f.units.push_back("infantry"), f.counts.push_back(infantry);
    if (cavalry > 0) f.units.push_back("cavalry"), f.counts.push_back(cavalry);
    if (infantry < cavalry && infantry > 0) f.units.push_back("infantry"), f.counts.push_back(infantry);
    f.men = (infantry + cavalry) * 1000;
    return f;
}

int count(const game::Formation& f, const std::string& category) {
    int n = 0;
    for (const auto& s : f.figures) n += s.category == category ? 1 : 0;
    return n;
}

}  // namespace

TEST(Miniatures, GeneratedModelsAreSoundMeshesInMetres) {
    for (const std::string& category : game::generated_categories()) {
        SCOPED_TRACE(category);
        const auto m = game::generate_model(category);
        ASSERT_TRUE(m.has_value());
        ASSERT_EQ(m->lod.size(), 2u);
        EXPECT_GT(m->lod[0].triangles(), m->lod[1].triangles()) << "the far level is lighter";
        EXPECT_GT(m->lod[1].triangles(), 500u);
        for (const game::MiniMesh& mesh : m->lod)
            for (const game::MiniPrimitive& p : mesh.primitives) {
                ASSERT_EQ(p.positions.size(), p.normals.size());
                const std::size_t vertices = p.positions.size() / 3;
                for (const std::uint32_t i : p.indices) ASSERT_LT(i, vertices);
                for (std::size_t v = 0; v < p.normals.size(); v += 3) {
                    const float l = std::sqrt(p.normals[v] * p.normals[v] + p.normals[v + 1] * p.normals[v + 1] + p.normals[v + 2] * p.normals[v + 2]);
                    ASSERT_NEAR(l, 1.0f, 1e-3f);
                }
                ASSERT_LT(static_cast<std::size_t>(p.material), mesh.materials.size());
            }
        const auto b = m->lod[0].bounds();
        EXPECT_NEAR(b[1], 0.0f, 0.02f) << "standing on the ground";
        EXPECT_LT(b[3] - b[0], 3.0f);
    }
    // Human proportions: a foot soldier's head at about 1.7 m, a man on horseback near 2.5 m.
    const auto inf = game::generate_model("infantry");
    const auto cav = game::generate_model("cavalry");
    EXPECT_GT(inf->lod[0].bounds()[4], 2.6f) << "the spear rises above the man";
    EXPECT_GT(cav->lod[0].bounds()[5] - cav->lod[0].bounds()[2], 2.2f) << "a horse is about 2.4 m long";
    // Dyed cloth takes the nation's colour; metal is metal.
    bool tint = false, steel = false;
    for (const auto& mat : inf->lod[0].materials) {
        tint = tint || mat.tint;
        steel = steel || (mat.metallic > 0.9f && mat.name == "acciaio");
    }
    EXPECT_TRUE(tint);
    EXPECT_TRUE(steel);
    EXPECT_TRUE(game::generate_model("standard_bearer")->has_banner);
    EXPECT_FALSE(game::generate_model("war_elephant").has_value()) << "no model for what the game does not have";
}

TEST(Miniatures, GlbRoundTripKeepsLevelsMaterialsAndBanner) {
    const auto dir = fresh("miniatures_glb");
    const auto m = game::generate_model("standard_bearer");
    std::string error;
    ASSERT_TRUE(game::write_glb(*m, dir / "b.glb", error)) << error;
    std::ifstream in(dir / "b.glb", std::ios::binary);
    char magic[4];
    in.read(magic, 4);
    EXPECT_EQ(std::string(magic, 4), "glTF");
    const auto back = game::read_gltf(dir / "b.glb", 0, 0, error);
    ASSERT_TRUE(back.has_value()) << error;
    ASSERT_EQ(back->lod.size(), m->lod.size());
    for (std::size_t l = 0; l < m->lod.size(); ++l) EXPECT_EQ(back->lod[l].triangles(), m->lod[l].triangles());
    EXPECT_EQ(back->category, "standard_bearer");
    EXPECT_TRUE(back->has_banner);
    EXPECT_NEAR(back->banner_size[0], m->banner_size[0], 1e-4f) << "no scaling at height 0";
    bool tint = false;
    for (const auto& mat : back->lod[0].materials) tint = tint || mat.tint;
    EXPECT_TRUE(tint) << "the tint flag travels in the material's extras";
    // Asked for another height: scaled, on the ground, centred.
    const auto big = game::read_gltf(dir / "b.glb", 6.0f, 90.0f, error);
    ASSERT_TRUE(big.has_value()) << error;
    const auto b = big->lod[0].bounds();
    EXPECT_NEAR(b[4] - b[1], 6.0f, 1e-3f);
    EXPECT_NEAR(b[1], 0.0f, 1e-4f);
    EXPECT_NEAR((b[0] + b[3]) * 0.5f, 0.0f, 1e-3f);
}

TEST(Miniatures, DamagedOrMissingFilesFailWithAReason) {
    const auto dir = fresh("miniatures_bad");
    std::string error;
    EXPECT_FALSE(game::read_gltf(dir / "missing.glb", 0, 0, error).has_value());
    EXPECT_FALSE(error.empty());
    std::ofstream(dir / "text.glb") << "not a model";
    error.clear();
    EXPECT_FALSE(game::read_gltf(dir / "text.glb", 0, 0, error).has_value());
    EXPECT_FALSE(error.empty());
    // A real GLB cut in half: its binary chunk is gone.
    const auto m = game::generate_model("infantry");
    ASSERT_TRUE(game::write_glb(*m, dir / "whole.glb", error));
    std::ifstream whole(dir / "whole.glb", std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(whole)), std::istreambuf_iterator<char>());
    std::ofstream(dir / "half.glb", std::ios::binary) << bytes.substr(0, bytes.size() / 2);
    error.clear();
    EXPECT_FALSE(game::read_gltf(dir / "half.glb", 0, 0, error).has_value());
    EXPECT_FALSE(error.empty());
}

TEST(Miniatures, ManifestListsEveryModelWithItsLicence) {
    std::string error;
    const fs::path dir = test::source_dir() / "assets/armies/models";
    const auto m = game::load_model_manifest(dir / "manifest.json", error);
    ASSERT_TRUE(m.has_value()) << error;
    for (const char* c : {"infantry", "cavalry", "standard_bearer", "artillery"}) {
        const game::ModelEntry* e = m->find(c);
        ASSERT_NE(e, nullptr) << c;
        EXPECT_FALSE(e->license.empty());
        const auto model = game::read_gltf(dir / e->file, e->height, e->yaw_degrees, error);
        ASSERT_TRUE(model.has_value()) << c << ": " << error;
    }
    EXPECT_FALSE(m->find("artillery")->playable) << "no army has artillery: the unit is not available";
    EXPECT_GT(m->formation.figure_pixels_max, m->formation.figure_pixels_min);
    // A model without a licence is refused.
    const auto tmp = fresh("miniatures_manifest");
    std::ofstream(tmp / "m.json") << R"({"models":[{"category":"infantry","file":"x.glb"}]})";
    EXPECT_FALSE(game::load_model_manifest(tmp / "m.json", error).has_value());
    EXPECT_NE(error.find("licenza"), std::string::npos);
}

TEST(Miniatures, FormationFollowsTheRegimentsAndTheZoom) {
    const game::FormationRules r;
    // Far: the standard and one figure of the main kind.
    auto f = game::army_formation(figures(5, 2), game::MiniDetail::Far, r);
    ASSERT_EQ(f.figures.size(), 2u);
    EXPECT_EQ(f.figures[0].category, "standard_bearer");
    EXPECT_EQ(f.figures[1].category, "infantry");
    // Near: proportional, each kind present.
    f = game::army_formation(figures(5, 2), game::MiniDetail::Near, r);
    EXPECT_EQ(count(f, "standard_bearer"), 1);
    EXPECT_EQ(count(f, "infantry") + count(f, "cavalry"), r.near_figures);
    EXPECT_GE(count(f, "cavalry"), 1);
    EXPECT_GT(count(f, "infantry"), count(f, "cavalry"));
    // A small army: no more figures than regiments; only infantry: no horse drawn.
    f = game::army_formation(figures(2, 0), game::MiniDetail::Near, r);
    EXPECT_EQ(count(f, "infantry"), 2);
    EXPECT_EQ(count(f, "cavalry"), 0);
    // Cavalry only: horses, and the standard.
    f = game::army_formation(figures(0, 3), game::MiniDetail::Mid, r);
    EXPECT_EQ(count(f, "cavalry"), 3);
    // Kinds without a figure are not drawn as something else.
    game::ArmyFigures odd;
    odd.unknown = 4;
    EXPECT_EQ(game::army_formation(odd, game::MiniDetail::Near, r).figures.size(), 1u);
    // Places: the standard on the anchor, infantry in front, horses behind, nobody on top of another.
    f = game::army_formation(figures(4, 2), game::MiniDetail::Near, r);
    EXPECT_FLOAT_EQ(f.figures[0].x, 0);
    EXPECT_FLOAT_EQ(f.figures[0].z, 0);
    for (const auto& s : f.figures) {
        if (s.category == "infantry") EXPECT_GT(s.z, 0);
        if (s.category == "cavalry") EXPECT_LT(s.z, 0);
    }
    for (std::size_t i = 0; i < f.figures.size(); ++i)
        for (std::size_t k = i + 1; k < f.figures.size(); ++k) {
            const float d = std::hypot(f.figures[i].x - f.figures[k].x, f.figures[i].z - f.figures[k].z);
            EXPECT_GE(d, r.infantry_spacing * 0.9f) << i << " " << k;
        }
    EXPECT_GT(f.half_width, 0);
    EXPECT_GT(f.back, 1.0f) << "the horses' length is in the box";
}

TEST(Miniatures, MarchSizeAndDetailFollowTheMap) {
    const float pi = std::numbers::pi_v<float>;
    EXPECT_NEAR(game::march_yaw(0, 10, true), 0, 1e-6) << "marching down the screen: facing the viewer";
    EXPECT_NEAR(game::march_yaw(10, 0, true), pi / 2, 1e-6);
    EXPECT_NEAR(std::abs(game::march_yaw(0, -10, true)), pi, 1e-6);
    EXPECT_NEAR(game::march_yaw(5, 5, false), 0.45f, 1e-6) << "standing: a little turned";
    EXPECT_FLOAT_EQ(game::leg_progress(3, 6), 0.5f);
    EXPECT_FLOAT_EQ(game::leg_progress(9, 6), 1.0f);
    EXPECT_FLOAT_EQ(game::leg_progress(2, 0), 0.0f);
    const game::FormationRules r;
    EXPECT_FLOAT_EQ(game::figure_pixels(1, r), r.figure_pixels_min);
    EXPECT_FLOAT_EQ(game::figure_pixels(1e6, r), r.figure_pixels_max);
    float last = 0;
    for (double ppd = 2; ppd < 400; ppd *= 1.3) {
        const float px = game::figure_pixels(ppd, r);
        EXPECT_GE(px, last) << "grows with the zoom, never jumps back";
        last = px;
    }
    EXPECT_EQ(game::mini_detail(4), game::MiniDetail::Far);
    EXPECT_EQ(game::mini_detail(20), game::MiniDetail::Mid);
    EXPECT_EQ(game::mini_detail(80), game::MiniDetail::Near);
}

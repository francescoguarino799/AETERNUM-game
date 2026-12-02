#pragma once
// Three-dimensional miniatures over the 2D map (docs/miniatures.md). The map
// keeps its orthographic camera; each figure is drawn in a small 3D frame
// anchored at a screen point: x right, y up, z towards the viewer, seen from a
// fixed elevation, scaled in pixels per metre. A depth buffer orders figures and
// formations (lower on the screen = nearer). One instanced draw call per mesh
// part for all the armies; the banner cloth is a small waving grid textured
// with the state's symbol.

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "render/gl.hpp"
#include "render/map_renderer.hpp"

namespace aeternum::render {

// A mesh as the game hands it over (no ownership kept: copied to the GPU).
struct MiniMeshInput {
    struct Part {
        const float* positions = nullptr;  // xyz
        const float* normals = nullptr;    // xyz
        const float* uvs = nullptr;        // uv or null
        std::size_t vertices = 0;
        const std::uint32_t* indices = nullptr;
        std::size_t index_count = 0;
        std::array<float, 4> color{1, 1, 1, 1};
        float metallic = 0, roughness = 1;
        bool tint = false;
        int texture_width = 0, texture_height = 0;
        const std::uint8_t* texture = nullptr;  // RGBA8 or null
    };
    std::vector<Part> parts;
};

struct MiniInstance {
    float x = 0, y = 0;  // anchor on the screen (drawable pixels): the figure's feet
    float scale = 1;     // pixels per metre
    float yaw = 0;       // radians, 0 = facing the viewer
    Rgba tint{255, 255, 255, 255};  // the nation's colour; alpha fades a retreating army
    // Pose of a rigid figure (docs/military.md, battles on the map): leaning forward (radians,
    // the top towards its front), lying on its side (radians about its front axis), lifted (metres).
    float lean = 0, roll = 0, lift = 0;
};

class MiniatureRenderer {
public:
    MiniatureRenderer() = default;
    MiniatureRenderer(const MiniatureRenderer&) = delete;
    MiniatureRenderer& operator=(const MiniatureRenderer&) = delete;
    ~MiniatureRenderer();

    // Compiles the shaders; "" on success.
    [[nodiscard]] std::string init();
    [[nodiscard]] bool ready() const { return program_ != 0; }
    // Uploads a mesh; returns its handle (>= 0) or -1.
    int add_mesh(const MiniMeshInput& mesh);
    [[nodiscard]] std::size_t mesh_count() const { return meshes_.size(); }

    // A pass over the map: depth cleared, depth test on until end().
    void begin(int width, int height, float elevation_degrees);
    void draw(int mesh, const std::vector<MiniInstance>& instances);
    // The banner: a rectangle of the model (origin = top-left at the pole, size in metres)
    // with the symbol's texture (0 = plain cloth in the tint colour), waving with `time`.
    void draw_banner(const MiniInstance& at, std::array<float, 3> origin, std::array<float, 2> size, gl::GLuint texture, float time);
    void end();

    // Releases every GL object (also done by the destructor while the context exists).
    void release();

private:
    struct GpuPart {
        gl::GLuint vao = 0, vbo = 0, ebo = 0, texture = 0;
        gl::GLsizei count = 0;
        std::array<float, 4> color{};
        float metallic = 0, roughness = 1;
        bool tint = false;
    };
    struct GpuMesh {
        std::vector<GpuPart> parts;
    };
    std::vector<GpuMesh> meshes_;
    gl::GLuint program_ = 0, instance_vbo_ = 0, banner_vao_ = 0, banner_vbo_ = 0, banner_ebo_ = 0;
    gl::GLint u_screen_ = -1, u_elev_ = -1, u_color_ = -1, u_metal_ = -1, u_rough_ = -1, u_tint_ = -1, u_has_tex_ = -1, u_tex_ = -1;
    int width_ = 1, height_ = 1;
    float cos_e_ = 0.6f, sin_e_ = 0.8f;
};

}  // namespace aeternum::render

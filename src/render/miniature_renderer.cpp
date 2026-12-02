#include "render/miniature_renderer.hpp"

#include <cmath>
#include <numbers>

namespace aeternum::render {

namespace {

// Vertex: the figure turns by the instance's yaw, then the fixed camera looks at it
// from `elevation` degrees: screen up = y cos e - z sin e (z towards the viewer goes
// down the screen), nearness = z cos e + y sin e. Nearness also grows with the anchor's
// screen y, so a formation lower on the screen covers the ones above it.
constexpr const char* kVertex = R"(#version 330 core
layout(location = 0) in vec3 a_pos;
layout(location = 1) in vec3 a_nrm;
layout(location = 2) in vec2 a_uv;
layout(location = 3) in vec4 i_place;   // anchor x, y (px), px per metre, yaw
layout(location = 4) in vec4 i_tint;    // nation colour, alpha
layout(location = 5) in vec4 i_pose;    // lean, roll (radians), lift (metres), unused
uniform vec2 u_screen;
uniform vec2 u_elev;                    // cos, sin of the camera's elevation
out vec3 v_n;
out vec2 v_uv;
out vec4 v_tint;
out float v_h;
void main() {
    v_h = a_pos.y;
    // The pose of a rigid figure: lying on its side (about z), leaning forward (about x), lifted.
    float cr = cos(i_pose.y), sr = sin(i_pose.y), cl = cos(i_pose.x), sl = sin(i_pose.x);
    vec3 q = vec3(cr * a_pos.x - sr * a_pos.y, sr * a_pos.x + cr * a_pos.y, a_pos.z);
    vec3 qn = vec3(cr * a_nrm.x - sr * a_nrm.y, sr * a_nrm.x + cr * a_nrm.y, a_nrm.z);
    q = vec3(q.x, cl * q.y - sl * q.z, sl * q.y + cl * q.z);
    qn = vec3(qn.x, cl * qn.y - sl * qn.z, sl * qn.y + cl * qn.z);
    q.y += i_pose.z;
    float c = cos(i_place.w), s = sin(i_place.w);
    vec3 p = vec3(c * q.x + s * q.z, q.y, -s * q.x + c * q.z);
    v_n = vec3(c * qn.x + s * qn.z, qn.y, -s * qn.x + c * qn.z);
    float up = p.y * u_elev.x - p.z * u_elev.y;
    float near_m = p.z * u_elev.x + p.y * u_elev.y;
    vec2 px = i_place.xy + vec2(p.x, -up) * i_place.z;
    float nearness = i_place.y * (u_elev.x / max(u_elev.y, 0.1)) + near_m * i_place.z;
    float range = u_screen.y * (u_elev.x / max(u_elev.y, 0.1)) + 4000.0;
    gl_Position = vec4(px.x / u_screen.x * 2.0 - 1.0, 1.0 - px.y / u_screen.y * 2.0, 0.95 - clamp(nearness / range, -0.4, 1.0) * 1.8, 1.0);
    v_uv = a_uv;
    v_tint = i_tint;
}
)";

// Fragment: a key light from the upper left, a weak fill, a sky-over-earth
// reflection for metals, Blinn highlights by roughness, dyed cloth from the
// nation's colour, and a darker contour as on a painted miniature.
constexpr const char* kFragment = R"(#version 330 core
in vec3 v_n;
in vec2 v_uv;
in vec4 v_tint;
in float v_h;
uniform vec4 u_color;
uniform float u_metal;
uniform float u_rough;
uniform int u_tint;
uniform int u_has_tex;
uniform sampler2D u_tex;
uniform vec2 u_elev;
out vec4 frag;
void main() {
    vec3 base = u_color.rgb;
    float alpha = u_color.a;
    if (u_has_tex == 1) {
        vec4 t = texture(u_tex, v_uv);
        base *= t.rgb;
        alpha *= t.a;
        if (alpha < 0.05) discard;
    }
    if (u_tint == 1) base = mix(base, v_tint.rgb * 0.9, 0.86);
    vec3 n = normalize(v_n);
    if (!gl_FrontFacing) n = -n;
    vec3 L = normalize(vec3(-0.45, 0.85, 0.40));
    vec3 V = normalize(vec3(0.0, u_elev.y, u_elev.x));
    float diff = max(dot(n, L), 0.0);
    float fill = max(dot(n, normalize(vec3(0.7, 0.25, 0.55))), 0.0) * 0.22;
    vec3 H = normalize(L + V);
    float shininess = mix(90.0, 6.0, u_rough);
    float spec = pow(max(dot(n, H), 0.0), shininess) * mix(0.05, 1.0, u_metal) * (1.0 - u_rough * 0.65);
    vec3 env = mix(vec3(0.22, 0.17, 0.12), vec3(0.78, 0.80, 0.84), n.y * 0.5 + 0.5);
    vec3 col = base * (0.30 + 0.78 * diff + fill) * (1.0 - u_metal * 0.5) + base * env * u_metal * 0.75 + vec3(spec);
    float rim = pow(1.0 - max(dot(n, V), 0.0), 3.0);
    col *= 1.0 - rim * 0.4;
    // Occlusion near the ground: legs and the horse's belly darker, as under a real figure.
    col *= mix(0.62, 1.0, smoothstep(0.0, 1.1, v_h));
    frag = vec4(col, alpha * v_tint.a);
}
)";

gl::GLuint compile(gl::GLenum type, const char* source, std::string& error) {
    const gl::GLuint s = gl::CreateShader(type);
    gl::ShaderSource(s, 1, &source, nullptr);
    gl::CompileShader(s);
    gl::GLint ok = 0;
    gl::GetShaderiv(s, gl::kCompileStatus, &ok);
    if (!ok) {
        char log[2048];
        gl::GLsizei n = 0;
        gl::GetShaderInfoLog(s, sizeof log, &n, log);
        error = std::string("miniature shader: ") + std::string(log, static_cast<std::size_t>(std::max(0, n)));
        gl::DeleteShader(s);
        return 0;
    }
    return s;
}

constexpr int kBannerCols = 10, kBannerRows = 6;
constexpr int kInstanceFloats = 12;  // place (4), tint (4), pose (4)

// The per-instance attributes of the bound vertex array, from the bound instance buffer.
void instance_attributes() {
    for (int k = 0; k < 3; ++k) {
        const auto location = static_cast<gl::GLuint>(3 + k);
        gl::EnableVertexAttribArray(location);
        gl::VertexAttribPointer(location, 4, gl::kFloat, 0, kInstanceFloats * sizeof(float), reinterpret_cast<const void*>(static_cast<std::size_t>(4 * k) * sizeof(float)));
        gl::VertexAttribDivisor(location, 1);
    }
}

void push_instance(std::vector<float>& data, const MiniInstance& i) {
    data.insert(data.end(), {i.x, i.y, i.scale, i.yaw, i.tint.r / 255.0f, i.tint.g / 255.0f, i.tint.b / 255.0f, i.tint.a / 255.0f, i.lean, i.roll, i.lift, 0.0f});
}

}  // namespace

MiniatureRenderer::~MiniatureRenderer() { release(); }

void MiniatureRenderer::release() {
    if (gl::DeleteBuffers == nullptr) return;
    for (GpuMesh& m : meshes_)
        for (GpuPart& p : m.parts) {
            gl::DeleteVertexArrays(1, &p.vao);
            gl::DeleteBuffers(1, &p.vbo);
            gl::DeleteBuffers(1, &p.ebo);
            if (p.texture) gl::DeleteTextures(1, &p.texture);
        }
    meshes_.clear();
    for (gl::GLuint* b : {&instance_vbo_, &banner_vbo_, &banner_ebo_})
        if (*b) gl::DeleteBuffers(1, b), *b = 0;
    if (banner_vao_) gl::DeleteVertexArrays(1, &banner_vao_), banner_vao_ = 0;
    if (program_) gl::DeleteProgram(program_), program_ = 0;
}

std::string MiniatureRenderer::init() {
    std::string error;
    const gl::GLuint vs = compile(gl::kVertexShader, kVertex, error);
    if (!vs) return error;
    const gl::GLuint fs = compile(gl::kFragmentShader, kFragment, error);
    if (!fs) {
        gl::DeleteShader(vs);
        return error;
    }
    program_ = gl::CreateProgram();
    gl::AttachShader(program_, vs);
    gl::AttachShader(program_, fs);
    gl::LinkProgram(program_);
    gl::DeleteShader(vs);
    gl::DeleteShader(fs);
    gl::GLint ok = 0;
    gl::GetProgramiv(program_, gl::kLinkStatus, &ok);
    if (!ok) {
        gl::DeleteProgram(program_);
        program_ = 0;
        return "miniature shader: link failed";
    }
    u_screen_ = gl::GetUniformLocation(program_, "u_screen");
    u_elev_ = gl::GetUniformLocation(program_, "u_elev");
    u_color_ = gl::GetUniformLocation(program_, "u_color");
    u_metal_ = gl::GetUniformLocation(program_, "u_metal");
    u_rough_ = gl::GetUniformLocation(program_, "u_rough");
    u_tint_ = gl::GetUniformLocation(program_, "u_tint");
    u_has_tex_ = gl::GetUniformLocation(program_, "u_has_tex");
    u_tex_ = gl::GetUniformLocation(program_, "u_tex");
    gl::GenBuffers(1, &instance_vbo_);
    // The banner: a grid rebuilt each draw (it waves), with its own instance attributes.
    gl::GenVertexArrays(1, &banner_vao_);
    gl::GenBuffers(1, &banner_vbo_);
    gl::GenBuffers(1, &banner_ebo_);
    std::vector<std::uint32_t> idx;
    for (int r = 0; r < kBannerRows; ++r)
        for (int c = 0; c < kBannerCols; ++c) {
            const auto a = static_cast<std::uint32_t>(r * (kBannerCols + 1) + c), b = a + 1, d = a + kBannerCols + 1, e = d + 1;
            idx.insert(idx.end(), {a, d, b, b, d, e});
        }
    gl::BindVertexArray(banner_vao_);
    gl::BindBuffer(gl::kArrayBuffer, banner_vbo_);
    gl::BufferData(gl::kArrayBuffer, static_cast<gl::GLsizeiptr>((kBannerCols + 1) * (kBannerRows + 1) * 8 * sizeof(float)), nullptr, gl::kDynamicDraw);
    gl::EnableVertexAttribArray(0);
    gl::VertexAttribPointer(0, 3, gl::kFloat, 0, 8 * sizeof(float), nullptr);
    gl::EnableVertexAttribArray(1);
    gl::VertexAttribPointer(1, 3, gl::kFloat, 0, 8 * sizeof(float), reinterpret_cast<const void*>(3 * sizeof(float)));
    gl::EnableVertexAttribArray(2);
    gl::VertexAttribPointer(2, 2, gl::kFloat, 0, 8 * sizeof(float), reinterpret_cast<const void*>(6 * sizeof(float)));
    gl::BindBuffer(gl::kElementArrayBuffer, banner_ebo_);
    gl::BufferData(gl::kElementArrayBuffer, static_cast<gl::GLsizeiptr>(idx.size() * sizeof(std::uint32_t)), idx.data(), gl::kStaticDraw);
    gl::BindBuffer(gl::kArrayBuffer, instance_vbo_);
    instance_attributes();
    gl::BindVertexArray(0);
    return {};
}

int MiniatureRenderer::add_mesh(const MiniMeshInput& mesh) {
    if (!program_) return -1;
    GpuMesh g;
    for (const MiniMeshInput::Part& p : mesh.parts) {
        if (!p.positions || !p.normals || !p.indices || p.vertices == 0 || p.index_count == 0) continue;
        GpuPart part;
        std::vector<float> interleaved;
        interleaved.reserve(p.vertices * 8);
        for (std::size_t v = 0; v < p.vertices; ++v) {
            interleaved.insert(interleaved.end(), {p.positions[v * 3], p.positions[v * 3 + 1], p.positions[v * 3 + 2], p.normals[v * 3], p.normals[v * 3 + 1],
                                                   p.normals[v * 3 + 2], p.uvs ? p.uvs[v * 2] : 0.0f, p.uvs ? p.uvs[v * 2 + 1] : 0.0f});
        }
        gl::GenVertexArrays(1, &part.vao);
        gl::GenBuffers(1, &part.vbo);
        gl::GenBuffers(1, &part.ebo);
        gl::BindVertexArray(part.vao);
        gl::BindBuffer(gl::kArrayBuffer, part.vbo);
        gl::BufferData(gl::kArrayBuffer, static_cast<gl::GLsizeiptr>(interleaved.size() * sizeof(float)), interleaved.data(), gl::kStaticDraw);
        gl::EnableVertexAttribArray(0);
        gl::VertexAttribPointer(0, 3, gl::kFloat, 0, 8 * sizeof(float), nullptr);
        gl::EnableVertexAttribArray(1);
        gl::VertexAttribPointer(1, 3, gl::kFloat, 0, 8 * sizeof(float), reinterpret_cast<const void*>(3 * sizeof(float)));
        gl::EnableVertexAttribArray(2);
        gl::VertexAttribPointer(2, 2, gl::kFloat, 0, 8 * sizeof(float), reinterpret_cast<const void*>(6 * sizeof(float)));
        gl::BindBuffer(gl::kElementArrayBuffer, part.ebo);
        gl::BufferData(gl::kElementArrayBuffer, static_cast<gl::GLsizeiptr>(p.index_count * sizeof(std::uint32_t)), p.indices, gl::kStaticDraw);
        gl::BindBuffer(gl::kArrayBuffer, instance_vbo_);
        instance_attributes();
        gl::BindVertexArray(0);
        if (p.texture && p.texture_width > 0 && p.texture_height > 0)
            part.texture = MapRenderer::create_image_texture(p.texture_width, p.texture_height, p.texture);
        part.count = static_cast<gl::GLsizei>(p.index_count);
        part.color = p.color;
        part.metallic = p.metallic;
        part.roughness = p.roughness;
        part.tint = p.tint;
        g.parts.push_back(part);
    }
    if (g.parts.empty()) return -1;
    meshes_.push_back(std::move(g));
    return static_cast<int>(meshes_.size() - 1);
}

void MiniatureRenderer::begin(int width, int height, float elevation_degrees) {
    width_ = std::max(1, width);
    height_ = std::max(1, height);
    const float e = elevation_degrees * std::numbers::pi_v<float> / 180.0f;
    cos_e_ = std::cos(e);
    sin_e_ = std::sin(e);
    gl::Viewport(0, 0, width_, height_);
    gl::ClearDepth(1.0);
    gl::Clear(gl::kDepthBufferBit);
    gl::Enable(gl::kDepthTest);
    gl::DepthFunc(gl::kLequal);
    gl::DepthMask(1);
    gl::Enable(gl::kBlend);
    gl::BlendFunc(gl::kSrcAlpha, gl::kOneMinusSrcAlpha);
    gl::UseProgram(program_);
    gl::Uniform2f(u_screen_, static_cast<float>(width_), static_cast<float>(height_));
    gl::Uniform2f(u_elev_, cos_e_, sin_e_);
    gl::Uniform1i(u_tex_, 0);
}

void MiniatureRenderer::draw(int mesh, const std::vector<MiniInstance>& instances) {
    if (!program_ || mesh < 0 || mesh >= static_cast<int>(meshes_.size()) || instances.empty()) return;
    std::vector<float> data;
    data.reserve(instances.size() * kInstanceFloats);
    for (const MiniInstance& i : instances) push_instance(data, i);
    gl::BindBuffer(gl::kArrayBuffer, instance_vbo_);
    gl::BufferData(gl::kArrayBuffer, static_cast<gl::GLsizeiptr>(data.size() * sizeof(float)), data.data(), gl::kDynamicDraw);
    gl::ActiveTexture(gl::kTexture0);
    for (const GpuPart& p : meshes_[static_cast<std::size_t>(mesh)].parts) {
        gl::Uniform4f(u_color_, p.color[0], p.color[1], p.color[2], p.color[3]);
        gl::Uniform1f(u_metal_, p.metallic);
        gl::Uniform1f(u_rough_, p.roughness);
        gl::Uniform1i(u_tint_, p.tint ? 1 : 0);
        gl::Uniform1i(u_has_tex_, p.texture ? 1 : 0);
        if (p.texture) gl::BindTexture(gl::kTexture2D, p.texture);
        gl::BindVertexArray(p.vao);
        gl::DrawElementsInstanced(gl::kTriangles, p.count, gl::kUnsignedInt, nullptr, static_cast<gl::GLsizei>(instances.size()));
    }
    gl::BindVertexArray(0);
}

void MiniatureRenderer::draw_banner(const MiniInstance& at, std::array<float, 3> origin, std::array<float, 2> size, gl::GLuint texture, float time) {
    if (!program_) return;
    // Cloth hanging from the crossbar: it waves along its width, more at the free edge.
    std::vector<float> v;
    v.reserve((kBannerCols + 1) * (kBannerRows + 1) * 8);
    for (int r = 0; r <= kBannerRows; ++r)
        for (int c = 0; c <= kBannerCols; ++c) {
            const float u = static_cast<float>(c) / kBannerCols, w = static_cast<float>(r) / kBannerRows;
            const float wave = std::sin(u * 5.0f - time * 2.4f + w * 1.3f) * 0.045f * u;
            const float dz = std::cos(u * 5.0f - time * 2.4f + w * 1.3f) * 0.045f * 5.0f * u / size[0];
            v.insert(v.end(), {origin[0] + u * size[0], origin[1] - w * size[1] - u * w * 0.03f, origin[2] + wave, -dz, 0.0f, 1.0f, u, w});
        }
    gl::BindBuffer(gl::kArrayBuffer, banner_vbo_);
    gl::BufferData(gl::kArrayBuffer, static_cast<gl::GLsizeiptr>(v.size() * sizeof(float)), v.data(), gl::kDynamicDraw);
    std::vector<float> inst;
    push_instance(inst, at);
    gl::BindBuffer(gl::kArrayBuffer, instance_vbo_);
    gl::BufferData(gl::kArrayBuffer, static_cast<gl::GLsizeiptr>(inst.size() * sizeof(float)), inst.data(), gl::kDynamicDraw);
    gl::Uniform4f(u_color_, 1, 1, 1, 1);
    gl::Uniform1f(u_metal_, 0);
    gl::Uniform1f(u_rough_, 0.9f);
    gl::Uniform1i(u_tint_, texture ? 0 : 1);  // without a symbol: plain cloth in the state's colour
    gl::Uniform1i(u_has_tex_, texture ? 1 : 0);
    gl::ActiveTexture(gl::kTexture0);
    if (texture) gl::BindTexture(gl::kTexture2D, texture);
    gl::BindVertexArray(banner_vao_);
    gl::DrawElementsInstanced(gl::kTriangles, kBannerCols * kBannerRows * 6, gl::kUnsignedInt, nullptr, 1);
    gl::BindVertexArray(0);
}

void MiniatureRenderer::end() {
    gl::Disable(gl::kDepthTest);
    gl::UseProgram(0);
}

}  // namespace aeternum::render

#include "render/map_renderer.hpp"

#include <algorithm>
#include <cmath>
#include <stb_easy_font.h>

namespace aeternum::render {

namespace {

// Atlas palette (docs/images/reference): deep petrol water, parchment land,
// ink lines. Province colours come from the palette texture.
constexpr Rgba kOcean{19, 46, 58, 255};
constexpr Rgba kLand{222, 205, 166, 255};
constexpr Rgba kLake{36, 70, 84, 255};
constexpr Rgba kRiver{52, 84, 98, 200};
constexpr Rgba kCoast{28, 26, 24, 235};
constexpr Rgba kCoastHalo{196, 214, 206, 44};  // pale shore line on both sides of the coast
constexpr Rgba kProvinceBorder{54, 38, 26, 120};
constexpr Rgba kGroupBorder{84, 22, 16, 235};      // international border (political map): heavier than coasts
constexpr Rgba kTerritoryLine{252, 244, 214, 110};  // provinces of the selected state
constexpr Rgba kTerritoryBorder{214, 172, 82, 235}; // land boundary of the selected state
constexpr Rgba kGraticuleColor{214, 200, 160, 40};
constexpr Rgba kRelief{92, 64, 40, 255};
constexpr Rgba kModernBorder{176, 74, 58, 170};
constexpr Rgba kSeaBorder{150, 190, 196, 46};  // between sea zones: present but quiet

// Styles of the map shader.
constexpr int kStylePlain = 0;
constexpr int kStylePaper = 1;   // parchment grain over the colour
constexpr int kStyleOcean = 2;   // petrol water with slow variation
constexpr int kStyleHatch = 3;   // diagonal engraving for mountain ranges
constexpr Rgba kSelectionLine{255, 252, 240, 255};
constexpr Rgba kSelectionFill{255, 250, 232, 70};
constexpr Rgba kHoverFill{255, 250, 232, 60};

constexpr const char* kMapVertex = R"(#version 330 core
layout(location = 0) in vec2 a_position;
layout(location = 1) in uint a_feature;
uniform vec4 u_view;      // centre.xy, scale.xy (map units -> NDC)
uniform float u_offset;   // horizontal world copy offset
uniform vec2 u_shift;     // NDC shift (multi-pass thick lines)
flat out uint v_feature;
out vec2 v_world;
void main() {
    vec2 p = (a_position + vec2(u_offset, 0.0) - u_view.xy) * u_view.zw + u_shift;
    gl_Position = vec4(p, 0.0, 1.0);
    v_feature = a_feature;
    v_world = a_position;
}
)";

constexpr const char* kMapFragment = R"(#version 330 core
flat in uint v_feature;
uniform sampler2D u_palette;
uniform int u_palette_width;
uniform int u_use_palette;
uniform vec4 u_color;
uniform int u_style;
// Occupation (docs/military.md): one texel per province, the occupier's colour,
// alpha 0 = not occupied. Diagonal lines of that colour over the owner's fill,
// drawn only on the province's own triangles: they never cross its border.
uniform sampler2D u_occupier;
uniform int u_occupier_width;
uniform int u_occupation;
uniform float u_hatch;  // spacing of the lines, in pixels
// Natural Earth terrain (docs/cartography.md): land = colours + shaded relief in
// alpha, sea = ocean bottom shading, distance from the coast (pixels), water mask.
uniform sampler2D u_terrain;
uniform sampler2D u_sea;
uniform int u_has_terrain;
uniform float u_lon_scale;
uniform float u_landcover;   // 0..1
uniform float u_relief;      // 0..1
uniform float u_sea_detail;  // 0..1
in vec2 v_world;
out vec4 o_color;
vec2 terrain_uv() {
    float lon = v_world.x / u_lon_scale;
    lon -= 360.0 * floor((lon + 180.0) / 360.0);
    return vec2((lon + 180.0) / 360.0, clamp((90.0 - v_world.y) / 180.0, 0.0, 1.0));
}
float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float noise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash(i), hash(i + vec2(1.0, 0.0)), u.x), mix(hash(i + vec2(0.0, 1.0)), hash(i + vec2(1.0, 1.0)), u.x), u.y);
}
float fbm(vec2 p) {
    float v = 0.0, a = 0.5;
    for (int k = 0; k < 5; ++k) { v += a * noise(p); p = p * 2.03 + vec2(17.0, 9.0); a *= 0.5; }
    return v;
}
void main() {
    vec4 color = u_color;
    if (u_use_palette == 1) {
        int index = int(v_feature);
        color = texelFetch(u_palette, ivec2(index % u_palette_width, index / u_palette_width), 0);
        if (u_occupation == 1 && color.a > 0.0) {
            vec4 occupier = texelFetch(u_occupier, ivec2(index % u_occupier_width, index / u_occupier_width), 0);
            // Lines from bottom left to top right, the other way from the mountain engraving.
            float t = fract((gl_FragCoord.x - gl_FragCoord.y) / u_hatch);
            if (occupier.a > 0.0 && t < 0.36) color.rgb = mix(color.rgb, occupier.rgb, occupier.a);
        }
    }
    if (color.a <= 0.0) discard;
    if (u_style == 1) {
        float fibre = noise(gl_FragCoord.xy * vec2(0.9, 0.22)) * 0.5 + noise(gl_FragCoord.xy * 0.5) * 0.5;
        if (u_has_terrain == 1) {
            // Land colours of the raster toned to the parchment, then the shaded relief:
            // flat ground is the raster's 206, slopes away from the light are darker.
            vec4 t = texture(u_terrain, terrain_uv());
            vec3 ground = t.rgb * vec3(0.98, 0.93, 0.80) + vec3(0.02, 0.02, 0.0);
            color.rgb = mix(color.rgb, ground, u_landcover);
            float shade = clamp((t.a - 0.808) / 0.19, -1.0, 0.6);
            color.rgb *= 1.0 + u_relief * (shade < 0.0 ? 0.62 : 0.28) * shade;
            float stain = fbm(v_world * 0.35);
            color.rgb *= mix(0.93, 1.03, stain) * (0.97 + 0.04 * fibre);
        } else {
            // Parchment: broad stains in map space, fine fibres in screen space.
            float stain = fbm(v_world * 0.35);
            color.rgb *= mix(0.84, 1.05, stain) * (0.95 + 0.06 * fibre);
        }
    } else if (u_style == 2) {
        float slow = fbm(v_world * 0.08);
        float grain = noise(gl_FragCoord.xy * 0.6);
        if (u_has_terrain == 1) {
            // Basins a little darker where the ocean bottom raster shades them (its
            // flat tint, 171, is shelves and enclosed seas: no change there), and a
            // band of lighter water along the coast that fades out in ~12 pixels.
            vec3 sea = texture(u_sea, terrain_uv()).rgb;
            float basin = clamp((0.670 - sea.r) / 0.10, 0.0, 1.0);
            float coast = exp(-sea.g * 255.0 / 5.0) * sea.b;
            color.rgb *= (0.90 + 0.14 * slow + 0.03 * grain) * (1.0 - 0.16 * u_sea_detail * basin);
            color.rgb = mix(color.rgb, color.rgb * 1.55 + vec3(0.03, 0.06, 0.06), 0.42 * u_sea_detail * coast);
        } else {
            color.rgb *= 0.82 + 0.32 * slow + 0.04 * grain;
        }
    } else if (u_style == 3) {
        float stripe = fract((gl_FragCoord.x + gl_FragCoord.y) / 5.0);
        float rough = fbm(v_world * 3.0);
        color.a *= (stripe < 0.32 ? 0.30 : 0.06) * (0.6 + 0.6 * rough);
    }
    o_color = color;
}
)";

constexpr const char* kOverlayVertex = R"(#version 330 core
layout(location = 0) in vec2 a_position;
layout(location = 1) in vec4 a_color;
uniform vec2 u_screen;
out vec4 v_color;
void main() {
    vec2 ndc = vec2(a_position.x / u_screen.x * 2.0 - 1.0, 1.0 - a_position.y / u_screen.y * 2.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
    v_color = a_color;
}
)";

constexpr const char* kOverlayFragment = R"(#version 330 core
in vec4 v_color;
out vec4 o_color;
void main() { o_color = v_color; }
)";

constexpr const char* kTextVertex = R"(#version 330 core
layout(location = 0) in vec2 a_position;
layout(location = 1) in vec2 a_uv;
layout(location = 2) in vec4 a_color;
uniform vec2 u_screen;
out vec2 v_uv;
out vec4 v_color;
void main() {
    vec2 ndc = vec2(a_position.x / u_screen.x * 2.0 - 1.0, 1.0 - a_position.y / u_screen.y * 2.0);
    gl_Position = vec4(ndc, 0.0, 1.0);
    v_uv = a_uv;
    v_color = a_color;
}
)";

constexpr const char* kTextFragment = R"(#version 330 core
in vec2 v_uv;
in vec4 v_color;
uniform sampler2D u_atlas;
uniform int u_rgba;
out vec4 o_color;
void main() {
    if (u_rgba == 1) {
        vec4 t = texture(u_atlas, v_uv);
        if (t.a <= 0.01) discard;
        o_color = vec4(t.rgb * v_color.rgb, t.a * v_color.a);  // white = the image as it is; a colour tints it
        return;
    }
    float a = texture(u_atlas, v_uv).r;
    if (a <= 0.01) discard;
    o_color = vec4(v_color.rgb, v_color.a * a);
}
)";

struct Vertex {
    float x;
    float y;
    std::uint32_t feature;
};

std::string compile(gl::GLuint& program, const char* vertex_source, const char* fragment_source) {
    auto stage = [](gl::GLenum type, const char* source, std::string& error) -> gl::GLuint {
        const gl::GLuint shader = gl::CreateShader(type);
        gl::ShaderSource(shader, 1, &source, nullptr);
        gl::CompileShader(shader);
        gl::GLint ok = 0;
        gl::GetShaderiv(shader, gl::kCompileStatus, &ok);
        if (ok == 0) {
            gl::GLint length = 0;
            gl::GetShaderiv(shader, gl::kInfoLogLength, &length);
            std::string log(static_cast<std::size_t>(std::max(length, 1)), '\0');
            gl::GetShaderInfoLog(shader, length, nullptr, log.data());
            error = "shader compilation failed: " + log;
            gl::DeleteShader(shader);
            return 0;
        }
        return shader;
    };
    std::string error;
    const gl::GLuint vs = stage(gl::kVertexShader, vertex_source, error);
    if (vs == 0) return error;
    const gl::GLuint fs = stage(gl::kFragmentShader, fragment_source, error);
    if (fs == 0) {
        gl::DeleteShader(vs);
        return error;
    }
    program = gl::CreateProgram();
    gl::AttachShader(program, vs);
    gl::AttachShader(program, fs);
    gl::LinkProgram(program);
    gl::DeleteShader(vs);
    gl::DeleteShader(fs);
    gl::GLint ok = 0;
    gl::GetProgramiv(program, gl::kLinkStatus, &ok);
    if (ok == 0) {
        gl::GLint length = 0;
        gl::GetProgramiv(program, gl::kInfoLogLength, &length);
        std::string log(static_cast<std::size_t>(std::max(length, 1)), '\0');
        gl::GetProgramInfoLog(program, length, nullptr, log.data());
        return "shader link failed: " + log;
    }
    return {};
}

void* byte_offset(std::size_t bytes) { return reinterpret_cast<void*>(bytes); }

float unit(std::uint8_t v) { return static_cast<float>(v) / 255.0f; }

}  // namespace

MapRenderer::~MapRenderer() {
    if (gl::DeleteBuffers == nullptr) return;  // GL never loaded
    for (GpuLayer& layer : layers_) {
        const gl::GLuint buffers[3] = {layer.vertices, layer.fill, layer.lines};
        gl::DeleteBuffers(3, buffers);
        gl::DeleteVertexArrays(1, &layer.vao);
    }
    gl::DeleteBuffers(1, &overlay_vbo_);
    gl::DeleteVertexArrays(1, &overlay_vao_);
    for (const gl::GLuint b : {ocean_vbo_, borders_vbo_, highlight_vbo_, text_vbo_}) gl::DeleteBuffers(1, &b);
    for (const gl::GLuint a : {ocean_vao_, borders_vao_, highlight_vao_, text_vao_}) gl::DeleteVertexArrays(1, &a);
    gl::DeleteProgram(text_program_);
    gl::DeleteTextures(1, &palette_);
    gl::DeleteTextures(1, &sea_palette_);
    gl::DeleteTextures(1, &occupier_palette_);
    if (terrain_) gl::DeleteTextures(1, &terrain_);
    if (sea_) gl::DeleteTextures(1, &sea_);
    gl::DeleteProgram(map_program_);
    gl::DeleteProgram(overlay_program_);
}

std::string MapRenderer::upload(const world::WorldMap& map, const geo::Projection& projection) {
    if (std::string error = compile(map_program_, kMapVertex, kMapFragment); !error.empty()) return error;
    if (std::string error = compile(overlay_program_, kOverlayVertex, kOverlayFragment); !error.empty()) return error;
    if (std::string error = compile(text_program_, kTextVertex, kTextFragment); !error.empty()) return error;
    u_text_screen_ = gl::GetUniformLocation(text_program_, "u_screen");
    u_text_atlas_ = gl::GetUniformLocation(text_program_, "u_atlas");
    u_text_rgba_ = gl::GetUniformLocation(text_program_, "u_rgba");
    u_style_ = gl::GetUniformLocation(map_program_, "u_style");
    u_shift_ = gl::GetUniformLocation(map_program_, "u_shift");
    u_view_ = gl::GetUniformLocation(map_program_, "u_view");
    u_offset_ = gl::GetUniformLocation(map_program_, "u_offset");
    u_color_ = gl::GetUniformLocation(map_program_, "u_color");
    u_use_palette_ = gl::GetUniformLocation(map_program_, "u_use_palette");
    u_palette_ = gl::GetUniformLocation(map_program_, "u_palette");
    u_palette_width_ = gl::GetUniformLocation(map_program_, "u_palette_width");
    u_occupier_ = gl::GetUniformLocation(map_program_, "u_occupier");
    u_occupier_width_ = gl::GetUniformLocation(map_program_, "u_occupier_width");
    u_occupation_ = gl::GetUniformLocation(map_program_, "u_occupation");
    u_hatch_ = gl::GetUniformLocation(map_program_, "u_hatch");
    u_screen_ = gl::GetUniformLocation(overlay_program_, "u_screen");
    u_terrain_ = gl::GetUniformLocation(map_program_, "u_terrain");
    u_sea_ = gl::GetUniformLocation(map_program_, "u_sea");
    u_has_terrain_ = gl::GetUniformLocation(map_program_, "u_has_terrain");
    u_lon_scale_ = gl::GetUniformLocation(map_program_, "u_lon_scale");
    u_landcover_ = gl::GetUniformLocation(map_program_, "u_landcover");
    u_relief_ = gl::GetUniformLocation(map_program_, "u_relief");
    u_sea_detail_ = gl::GetUniformLocation(map_program_, "u_sea_detail");

    for (const geo::MapLayer& source : map.layers) {
        // Feature index per vertex, projected positions.
        std::vector<Vertex> vertices(source.vertex_count());
        for (std::uint32_t f = 0; f < source.features.size(); ++f) {
            const geo::MapFeature& feature = source.features[f];
            for (std::uint32_t r = feature.ring_first; r < feature.ring_first + feature.ring_count; ++r) {
                const geo::RingRange& ring = source.rings[r];
                for (std::uint32_t v = ring.first; v < ring.first + ring.count; ++v) {
                    const geo::Vec2 p = projection.forward(source.vertex(v));
                    vertices[v] = Vertex{static_cast<float>(p.x), static_cast<float>(p.y), f};
                }
            }
        }
        GpuLayer layer;
        layer.id = source.id;
        layer.source = &source;
        gl::GenVertexArrays(1, &layer.vao);
        gl::BindVertexArray(layer.vao);
        gl::GenBuffers(1, &layer.vertices);
        gl::BindBuffer(gl::kArrayBuffer, layer.vertices);
        gl::BufferData(gl::kArrayBuffer, static_cast<gl::GLsizeiptr>(vertices.size() * sizeof(Vertex)), vertices.data(),
                       gl::kStaticDraw);
        gl::EnableVertexAttribArray(0);
        gl::VertexAttribPointer(0, 2, gl::kFloat, 0, sizeof(Vertex), byte_offset(0));
        gl::EnableVertexAttribArray(1);
        gl::VertexAttribIPointer(1, 1, gl::kUnsignedInt, sizeof(Vertex), byte_offset(offsetof(Vertex, feature)));
        auto index_buffer = [](const std::vector<std::uint32_t>& indices, gl::GLuint& buffer) {
            gl::GenBuffers(1, &buffer);
            gl::BindBuffer(gl::kElementArrayBuffer, buffer);
            gl::BufferData(gl::kElementArrayBuffer, static_cast<gl::GLsizeiptr>(indices.size() * sizeof(std::uint32_t)),
                           indices.data(), gl::kStaticDraw);
        };
        index_buffer(source.outline_indices, layer.lines);
        index_buffer(source.fill_indices, layer.fill);  // stays bound to the VAO
        layer.fill_count = static_cast<gl::GLsizei>(source.fill_indices.size());
        layer.line_count = static_cast<gl::GLsizei>(source.outline_indices.size());
        gl::BindVertexArray(0);
        layers_.push_back(layer);
    }

    gl::GenVertexArrays(1, &overlay_vao_);
    gl::BindVertexArray(overlay_vao_);
    gl::GenBuffers(1, &overlay_vbo_);
    gl::BindBuffer(gl::kArrayBuffer, overlay_vbo_);
    gl::EnableVertexAttribArray(0);
    gl::VertexAttribPointer(0, 2, gl::kFloat, 0, 6 * sizeof(float), byte_offset(0));
    gl::EnableVertexAttribArray(1);
    gl::VertexAttribPointer(1, 4, gl::kFloat, 0, 6 * sizeof(float), byte_offset(2 * sizeof(float)));
    gl::BindVertexArray(0);

    // Ocean: one quad over the whole world, drawn under the land.
    {
        const geo::Vec2 a = projection.forward({-180.0, -90.0}), b = projection.forward({180.0, 90.0});
        const Vertex quad[6] = {{static_cast<float>(a.x), static_cast<float>(a.y), 0}, {static_cast<float>(b.x), static_cast<float>(a.y), 0},
                                {static_cast<float>(b.x), static_cast<float>(b.y), 0}, {static_cast<float>(a.x), static_cast<float>(a.y), 0},
                                {static_cast<float>(b.x), static_cast<float>(b.y), 0}, {static_cast<float>(a.x), static_cast<float>(b.y), 0}};
        gl::GenVertexArrays(1, &ocean_vao_);
        gl::BindVertexArray(ocean_vao_);
        gl::GenBuffers(1, &ocean_vbo_);
        gl::BindBuffer(gl::kArrayBuffer, ocean_vbo_);
        gl::BufferData(gl::kArrayBuffer, sizeof quad, quad, gl::kStaticDraw);
        gl::EnableVertexAttribArray(0);
        gl::VertexAttribPointer(0, 2, gl::kFloat, 0, sizeof(Vertex), byte_offset(0));
        gl::EnableVertexAttribArray(1);
        gl::VertexAttribIPointer(1, 1, gl::kUnsignedInt, sizeof(Vertex), byte_offset(offsetof(Vertex, feature)));
    }
    for (auto [vao, vbo] : {std::pair{&borders_vao_, &borders_vbo_}, std::pair{&highlight_vao_, &highlight_vbo_}}) {
        gl::GenVertexArrays(1, vao);
        gl::BindVertexArray(*vao);
        gl::GenBuffers(1, vbo);
        gl::BindBuffer(gl::kArrayBuffer, *vbo);
        gl::EnableVertexAttribArray(0);
        gl::VertexAttribPointer(0, 2, gl::kFloat, 0, sizeof(Vertex), byte_offset(0));
        gl::EnableVertexAttribArray(1);
        gl::VertexAttribIPointer(1, 1, gl::kUnsignedInt, sizeof(Vertex), byte_offset(offsetof(Vertex, feature)));
    }
    gl::GenVertexArrays(1, &text_vao_);
    gl::BindVertexArray(text_vao_);
    gl::GenBuffers(1, &text_vbo_);
    gl::BindBuffer(gl::kArrayBuffer, text_vbo_);
    gl::EnableVertexAttribArray(0);
    gl::VertexAttribPointer(0, 2, gl::kFloat, 0, 8 * sizeof(float), byte_offset(0));
    gl::EnableVertexAttribArray(1);
    gl::VertexAttribPointer(1, 2, gl::kFloat, 0, 8 * sizeof(float), byte_offset(2 * sizeof(float)));
    gl::EnableVertexAttribArray(2);
    gl::VertexAttribPointer(2, 4, gl::kFloat, 0, 8 * sizeof(float), byte_offset(4 * sizeof(float)));
    gl::BindVertexArray(0);

    gl::GenTextures(1, &palette_);
    gl::GenTextures(1, &sea_palette_);
    gl::GenTextures(1, &occupier_palette_);
    occupier_width_ = upload_palette_texture(occupier_palette_, {});  // nothing occupied yet
    const gl::GLenum error = gl::GetError();
    if (error != gl::kNoError) return "OpenGL error " + std::to_string(error) + " while uploading the map";
    return {};
}

const MapRenderer::GpuLayer* MapRenderer::find(std::string_view id) const {
    for (const GpuLayer& layer : layers_) {
        if (layer.id == id) return &layer;
    }
    return nullptr;
}

void MapRenderer::upload_palette(const std::vector<Rgba>& colors) { palette_width_ = upload_palette_texture(palette_, colors); }

void MapRenderer::set_sea_colors(const std::vector<Rgba>& colors) {
    has_sea_colors_ = !colors.empty();
    if (has_sea_colors_) sea_palette_width_ = upload_palette_texture(sea_palette_, colors);
}

int MapRenderer::upload_palette_texture(gl::GLuint texture, const std::vector<Rgba>& colors) {
    gl::GLint max_size = 4096;
    gl::GetIntegerv(gl::kMaxTextureSize, &max_size);
    const int width = std::clamp(static_cast<int>(colors.size()), 1, std::min(max_size, 4096));
    const int rows = std::max(1, (static_cast<int>(colors.size()) + width - 1) / width);
    std::vector<Rgba> texels(static_cast<std::size_t>(width * rows), Rgba{0, 0, 0, 0});
    std::copy(colors.begin(), colors.end(), texels.begin());
    gl::BindTexture(gl::kTexture2D, texture);
    gl::TexParameteri(gl::kTexture2D, gl::kTextureMinFilter, static_cast<gl::GLint>(gl::kNearest));
    gl::TexParameteri(gl::kTexture2D, gl::kTextureMagFilter, static_cast<gl::GLint>(gl::kNearest));
    gl::TexParameteri(gl::kTexture2D, gl::kTextureWrapS, static_cast<gl::GLint>(gl::kClampToEdge));
    gl::TexParameteri(gl::kTexture2D, gl::kTextureWrapT, static_cast<gl::GLint>(gl::kClampToEdge));
    gl::PixelStorei(gl::kUnpackAlignment, 1);
    gl::TexImage2D(gl::kTexture2D, 0, static_cast<gl::GLint>(gl::kRgba8), width, rows, 0, gl::kRgba, gl::kUnsignedByte,
                   texels.data());
    return width;
}

bool MapRenderer::set_terrain(int width, int height, const std::uint8_t* land_rgba, const std::uint8_t* sea_rgb, double lon_scale) {
    gl::GLint max_size = 0;
    gl::GetIntegerv(gl::kMaxTextureSize, &max_size);
    if (width <= 0 || height <= 0 || width > max_size || height > max_size || !land_rgba || !sea_rgb || lon_scale <= 0) return false;
    auto upload = [&](gl::GLuint& texture, gl::GLenum format, const std::uint8_t* pixels) {
        if (texture == 0) gl::GenTextures(1, &texture);
        gl::BindTexture(gl::kTexture2D, texture);
        gl::PixelStorei(gl::kUnpackAlignment, 1);
        gl::TexImage2D(gl::kTexture2D, 0, static_cast<gl::GLint>(format == gl::kRgba ? gl::kRgba8 : gl::kRgb8), width, height, 0, format,
                       gl::kUnsignedByte, pixels);
        gl::GenerateMipmap(gl::kTexture2D);  // the whole world on screen samples it far smaller
        gl::TexParameteri(gl::kTexture2D, gl::kTextureMinFilter, static_cast<gl::GLint>(gl::kLinearMipmapLinear));
        gl::TexParameteri(gl::kTexture2D, gl::kTextureMagFilter, static_cast<gl::GLint>(gl::kLinear));
        gl::TexParameteri(gl::kTexture2D, gl::kTextureWrapS, static_cast<gl::GLint>(gl::kRepeat));  // east-west wrap
        gl::TexParameteri(gl::kTexture2D, gl::kTextureWrapT, static_cast<gl::GLint>(gl::kClampToEdge));
    };
    upload(terrain_, gl::kRgba, land_rgba);
    upload(sea_, gl::kRgb, sea_rgb);
    lon_scale_ = static_cast<float>(lon_scale);
    if (gl::GetError() != gl::kNoError) {
        gl::DeleteTextures(1, &terrain_);
        gl::DeleteTextures(1, &sea_);
        terrain_ = sea_ = 0;
        return false;
    }
    return true;
}

void MapRenderer::set_province_occupiers(const std::vector<Rgba>& colors) {
    occupied_count_ = static_cast<std::size_t>(std::count_if(colors.begin(), colors.end(), [](const Rgba& c) { return c.a > 0; }));
    occupier_width_ = upload_palette_texture(occupier_palette_, colors);
}

void MapRenderer::set_province_colors(MapMode mode, const std::vector<Rgba>& colors) {
    province_colors_ = colors;
    palette_mode_ = mode;
    upload_palette(colors);
}

void MapRenderer::set_group_borders(const std::vector<geo::LonLat>& segments, const geo::Projection& projection) {
    std::vector<Vertex> vertices;
    vertices.reserve(segments.size());
    for (const geo::LonLat& p : segments) {
        const geo::Vec2 q = projection.forward(p);
        vertices.push_back(Vertex{static_cast<float>(q.x), static_cast<float>(q.y), 0});
    }
    gl::BindBuffer(gl::kArrayBuffer, borders_vbo_);
    gl::BufferData(gl::kArrayBuffer, static_cast<gl::GLsizeiptr>(vertices.size() * sizeof(Vertex)), vertices.data(), gl::kStaticDraw);
    borders_count_ = static_cast<gl::GLsizei>(vertices.size());
}

void MapRenderer::draw_group_borders(float px_x, float px_y) const {
    if (borders_count_ == 0) return;
    gl::Uniform1i(u_use_palette_, 0);
    gl::Uniform1i(u_style_, kStylePlain);
    gl::Uniform4f(u_color_, unit(kGroupBorder.r), unit(kGroupBorder.g), unit(kGroupBorder.b), unit(kGroupBorder.a));
    gl::BindVertexArray(borders_vao_);
    // Core OpenGL lines are one pixel wide: four shifted passes give a solid
    // ~2 px line, clearly heavier than the 1 px province and coast lines.
    const float shifts[4][2] = {{0.0f, 0.0f}, {0.9f, 0.0f}, {0.0f, 0.9f}, {0.9f, 0.9f}};
    for (const auto& s : shifts) {
        gl::Uniform2f(u_shift_, s[0] * px_x, s[1] * px_y);
        gl::DrawArrays(gl::kLines, 0, borders_count_);
    }
    gl::Uniform2f(u_shift_, 0.0f, 0.0f);
}

void MapRenderer::set_province_color(std::uint32_t feature, Rgba color) {
    if (feature >= province_colors_.size() || palette_width_ <= 0) return;
    province_colors_[feature] = color;
    gl::BindTexture(gl::kTexture2D, palette_);
    gl::PixelStorei(gl::kUnpackAlignment, 1);
    const auto x = static_cast<gl::GLint>(feature % static_cast<std::uint32_t>(palette_width_));
    const auto y = static_cast<gl::GLint>(feature / static_cast<std::uint32_t>(palette_width_));
    gl::TexSubImage2D(gl::kTexture2D, 0, x, y, 1, 1, gl::kRgba, gl::kUnsignedByte, &color);
}

void MapRenderer::set_territory_highlight(const std::vector<std::uint32_t>& features, const std::vector<geo::LonLat>& boundary,
                                          const geo::Projection& projection) {
    highlight_features_ = features;
    std::vector<Vertex> vertices;
    vertices.reserve(boundary.size());
    for (const geo::LonLat& p : boundary) {
        const geo::Vec2 q = projection.forward(p);
        vertices.push_back(Vertex{static_cast<float>(q.x), static_cast<float>(q.y), 0});
    }
    gl::BindBuffer(gl::kArrayBuffer, highlight_vbo_);
    gl::BufferData(gl::kArrayBuffer, static_cast<gl::GLsizeiptr>(vertices.size() * sizeof(Vertex)), vertices.data(), gl::kDynamicDraw);
    highlight_count_ = static_cast<gl::GLsizei>(vertices.size());
}

void MapRenderer::draw_territory_highlight(float px_x, float px_y) const {
    const GpuLayer* provinces = find(world::layer_id::kProvinces);
    if (provinces != nullptr) {
        for (const std::uint32_t f : highlight_features_) {
            if (f < provinces->source->features.size()) draw_feature_outline(*provinces, f, kTerritoryLine);
        }
    }
    if (highlight_count_ == 0) return;
    gl::Uniform1i(u_use_palette_, 0);
    gl::Uniform1i(u_style_, kStylePlain);
    gl::Uniform4f(u_color_, unit(kTerritoryBorder.r), unit(kTerritoryBorder.g), unit(kTerritoryBorder.b), unit(kTerritoryBorder.a));
    gl::BindVertexArray(highlight_vao_);
    const float shifts[5][2] = {{0.0f, 0.0f}, {1.2f, 0.0f}, {0.0f, 1.2f}, {-1.2f, 0.0f}, {0.0f, -1.2f}};
    for (const auto& s : shifts) {
        gl::Uniform2f(u_shift_, s[0] * px_x, s[1] * px_y);
        gl::DrawArrays(gl::kLines, 0, highlight_count_);
    }
    gl::Uniform2f(u_shift_, 0.0f, 0.0f);
}

void MapRenderer::draw_fill(const GpuLayer& layer, Rgba color, bool palette) const {
    gl::Uniform1i(u_use_palette_, palette ? 1 : 0);
    gl::Uniform4f(u_color_, unit(color.r), unit(color.g), unit(color.b), unit(color.a));
    gl::BindVertexArray(layer.vao);
    gl::DrawElements(gl::kTriangles, layer.fill_count, gl::kUnsignedInt, nullptr);
}

void MapRenderer::draw_lines(const GpuLayer& layer, Rgba color) const {
    gl::Uniform1i(u_use_palette_, 0);
    gl::Uniform4f(u_color_, unit(color.r), unit(color.g), unit(color.b), unit(color.a));
    gl::BindVertexArray(layer.vao);
    gl::BindBuffer(gl::kElementArrayBuffer, layer.lines);
    gl::DrawElements(gl::kLines, layer.line_count, gl::kUnsignedInt, nullptr);
    gl::BindBuffer(gl::kElementArrayBuffer, layer.fill);  // restore the VAO's element buffer
}

void MapRenderer::draw_feature_fill(const GpuLayer& layer, std::uint32_t feature, Rgba color) const {
    const geo::MapFeature& f = layer.source->features[feature];
    if (f.fill_count == 0) return;
    gl::Uniform1i(u_use_palette_, 0);
    gl::Uniform4f(u_color_, unit(color.r), unit(color.g), unit(color.b), unit(color.a));
    gl::BindVertexArray(layer.vao);
    gl::DrawElements(gl::kTriangles, static_cast<gl::GLsizei>(f.fill_count), gl::kUnsignedInt,
                     byte_offset(f.fill_first * sizeof(std::uint32_t)));
}

void MapRenderer::draw_feature_outline(const GpuLayer& layer, std::uint32_t feature, Rgba color) const {
    const geo::MapFeature& f = layer.source->features[feature];
    if (f.outline_count == 0) return;
    gl::Uniform1i(u_use_palette_, 0);
    gl::Uniform4f(u_color_, unit(color.r), unit(color.g), unit(color.b), unit(color.a));
    gl::BindVertexArray(layer.vao);
    gl::BindBuffer(gl::kElementArrayBuffer, layer.lines);
    gl::DrawElements(gl::kLines, static_cast<gl::GLsizei>(f.outline_count), gl::kUnsignedInt,
                     byte_offset(f.outline_first * sizeof(std::uint32_t)));
    gl::BindBuffer(gl::kElementArrayBuffer, layer.fill);
}

void MapRenderer::render(const map::Camera& camera, const FrameOptions& options) {
    gl::Viewport(0, 0, camera.viewport_width(), camera.viewport_height());
    gl::ClearColor(unit(kOcean.r) * 0.8f, unit(kOcean.g) * 0.8f, unit(kOcean.b) * 0.8f, 1.0f);
    gl::Clear(gl::kColorBufferBit);
    gl::Enable(gl::kBlend);
    gl::BlendFunc(gl::kSrcAlpha, gl::kOneMinusSrcAlpha);
    gl::Enable(gl::kMultisample);

    gl::UseProgram(map_program_);
    gl::ActiveTexture(gl::kTexture0);
    gl::BindTexture(gl::kTexture2D, palette_);
    gl::Uniform1i(u_palette_, 0);
    gl::Uniform1i(u_palette_width_, palette_width_);
    const double ppu = camera.pixels_per_unit();
    gl::Uniform4f(u_view_, static_cast<float>(camera.center().x), static_cast<float>(camera.center().y),
                  static_cast<float>(2.0 * ppu / camera.viewport_width()),
                  static_cast<float>(2.0 * ppu / camera.viewport_height()));

    const bool fine = options.detail == map::DetailLevel::Fine10m;
    const bool coarse = options.detail == map::DetailLevel::Coarse110m;
    const GpuLayer* land = find(fine ? world::layer_id::kLand10m
                                     : (coarse ? world::layer_id::kLand110m : world::layer_id::kLand50m));
    const GpuLayer* lakes = find(fine ? world::layer_id::kLakes10m : world::layer_id::kLakes50m);
    const GpuLayer* rivers = find(fine ? world::layer_id::kRivers10m : world::layer_id::kRivers50m);
    const GpuLayer* provinces = find(world::layer_id::kProvinces);
    const GpuLayer* borders = find(world::layer_id::kModernBorders);
    const GpuLayer* relief = find(world::layer_id::kRelief);
    const GpuLayer* graticule = find(world::layer_id::kGraticule);
    const GpuLayer* seas = find(world::layer_id::kSeaZones);
    const float px_x = static_cast<float>(2.0 / camera.viewport_width());
    const float px_y = static_cast<float>(2.0 / camera.viewport_height());
    gl::Uniform2f(u_shift_, 0.0f, 0.0f);
    auto style = [&](int s) { gl::Uniform1i(u_style_, s); };
    // Terrain of the mode (render/terrain_style.hpp) on units 2 and 3; nothing changes without it.
    const TerrainStyle look = terrain_style(options.mode, options.show_relief);
    gl::Uniform1i(u_has_terrain_, terrain_ != 0 ? 1 : 0);
    if (terrain_ != 0) {
        gl::ActiveTexture(gl::kTexture0 + 2);
        gl::BindTexture(gl::kTexture2D, terrain_);
        gl::ActiveTexture(gl::kTexture0 + 3);
        gl::BindTexture(gl::kTexture2D, sea_);
        gl::ActiveTexture(gl::kTexture0);
        gl::Uniform1i(u_terrain_, 2);
        gl::Uniform1i(u_sea_, 3);
        gl::Uniform1f(u_lon_scale_, lon_scale_);
        gl::Uniform1f(u_landcover_, look.landcover);
        gl::Uniform1f(u_relief_, look.relief);
        gl::Uniform1f(u_sea_detail_, look.sea);
    }
    const Rgba relief_ink{kRelief.r, kRelief.g, kRelief.b, static_cast<std::uint8_t>(terrain_ != 0 ? 255.0f * look.hatch_alpha : 255.0f)};

    // Horizontal copies of the world that intersect the view.
    const double width = camera.world_width();
    const auto first = static_cast<int>(std::ceil((camera.left() - width * 0.5) / width));
    const auto last = static_cast<int>(std::floor((camera.right() + width * 0.5) / width));

    for (int copy = first; copy <= last; ++copy) {
        gl::Uniform1f(u_offset_, static_cast<float>(copy * width));
        style(kStyleOcean);
        gl::Uniform1i(u_use_palette_, 0);
        gl::Uniform4f(u_color_, unit(kOcean.r), unit(kOcean.g), unit(kOcean.b), 1.0f);
        gl::BindVertexArray(ocean_vao_);
        gl::DrawArrays(gl::kTriangles, 0, 6);
        if (seas != nullptr && has_sea_colors_) {
            // Sea zones in the water style, each with its tone; the land drawn
            // next covers their coastal edges, so only boundaries at sea remain.
            gl::BindTexture(gl::kTexture2D, sea_palette_);
            gl::Uniform1i(u_palette_width_, sea_palette_width_);
            draw_fill(*seas, kOcean, true);
            gl::BindTexture(gl::kTexture2D, palette_);
            gl::Uniform1i(u_palette_width_, palette_width_);
        }
        if (seas != nullptr && options.show_sea_zones) {
            style(kStylePlain);
            draw_lines(*seas, kSeaBorder);
        }
        style(kStylePaper);
        if (land != nullptr) draw_fill(*land, kLand, false);
        if (provinces != nullptr && options.mode != MapMode::Physical) {
            // Occupied provinces: hatched in the political map only (the owner's colour stays).
            const bool hatch = occupied_count_ > 0 && options.mode == MapMode::Political && options.show_occupation;
            if (hatch) {
                gl::ActiveTexture(gl::kTexture0 + 1);
                gl::BindTexture(gl::kTexture2D, occupier_palette_);
                gl::Uniform1i(u_occupier_, 1);
                gl::Uniform1i(u_occupier_width_, occupier_width_);
                gl::Uniform1f(u_hatch_, options.hatch_spacing);
                gl::Uniform1i(u_occupation_, 1);
                gl::ActiveTexture(gl::kTexture0);
            }
            draw_fill(*provinces, kLand, true);
            gl::Uniform1i(u_occupation_, 0);
        }
        if (relief != nullptr && options.show_relief && relief_ink.a > 0) {
            style(kStyleHatch);
            draw_fill(*relief, relief_ink, false);
        }
        style(kStyleOcean);
        if (lakes != nullptr) draw_fill(*lakes, kLake, false);
        style(kStylePlain);
        if (graticule != nullptr && options.show_graticule) draw_lines(*graticule, kGraticuleColor);
        if (rivers != nullptr && options.show_rivers && !coarse) draw_lines(*rivers, kRiver);
        if (provinces != nullptr && options.mode != MapMode::Physical) draw_lines(*provinces, kProvinceBorder);
        if (options.mode != MapMode::Physical) draw_group_borders(px_x, px_y);
        style(kStylePlain);
        if (land != nullptr) {
            // A pale line on each side of the coast under the dark one: the shore
            // stands out from both water and land without a thicker outline.
            const float shifts[2][2] = {{0.9f, 0.9f}, {-0.9f, -0.9f}};  // two passes: both sides of any direction but one
            for (const auto& s : shifts) {
                gl::Uniform2f(u_shift_, s[0] * px_x, s[1] * px_y);
                draw_lines(*land, kCoastHalo);
            }
            gl::Uniform2f(u_shift_, 0.0f, 0.0f);
            draw_lines(*land, kCoast);
        }
        if (borders != nullptr && options.show_modern_borders) draw_lines(*borders, kModernBorder);
        if (options.mode == MapMode::Political) draw_territory_highlight(px_x, px_y);

        if (!options.hover.layer.empty()) {
            if (const GpuLayer* layer = find(options.hover.layer)) {
                draw_feature_fill(*layer, options.hover.feature, kHoverFill);
            }
        }
        if (!options.selection.layer.empty()) {
            if (const GpuLayer* layer = find(options.selection.layer)) {
                draw_feature_fill(*layer, options.selection.feature, kSelectionFill);
                draw_feature_outline(*layer, options.selection.feature, kSelectionLine);
            }
        }
    }
    gl::BindVertexArray(0);
}

void MapRenderer::begin_overlay(int width, int height) {
    overlay_vertices_.clear();
    text_batches_.clear();
    overlay_width_ = std::max(1, width);
    overlay_height_ = std::max(1, height);
}

void MapRenderer::overlay_rect(float x, float y, float w, float h, Rgba color) {
    const float c[4] = {unit(color.r), unit(color.g), unit(color.b), unit(color.a)};
    const float corners[6][2] = {{x, y}, {x + w, y}, {x + w, y + h}, {x, y}, {x + w, y + h}, {x, y + h}};
    for (const auto& p : corners) {
        overlay_vertices_.insert(overlay_vertices_.end(), {p[0], p[1], c[0], c[1], c[2], c[3]});
    }
}

void MapRenderer::overlay_gradient(float x, float y, float w, float h, Rgba tl, Rgba tr, Rgba br, Rgba bl) {
    const Rgba corners_c[4] = {tl, tr, br, bl};
    const float corners[4][2] = {{x, y}, {x + w, y}, {x + w, y + h}, {x, y + h}};
    for (const int k : {0, 1, 2, 0, 2, 3}) {
        const Rgba& c = corners_c[k];
        overlay_vertices_.insert(overlay_vertices_.end(), {corners[k][0], corners[k][1], unit(c.r), unit(c.g), unit(c.b), unit(c.a)});
    }
}

void MapRenderer::overlay_triangle(float x0, float y0, float x1, float y1, float x2, float y2, Rgba color) {
    const float c[4] = {unit(color.r), unit(color.g), unit(color.b), unit(color.a)};
    for (const auto& p : {std::array<float, 2>{x0, y0}, std::array<float, 2>{x1, y1}, std::array<float, 2>{x2, y2}}) {
        overlay_vertices_.insert(overlay_vertices_.end(), {p[0], p[1], c[0], c[1], c[2], c[3]});
    }
}

void MapRenderer::overlay_font_text(const FontAtlas& font, const std::string& text, float x, float baseline, float size,
                                    float tracking, Rgba color, Rgba halo) {
    if (!font.loaded() || text.empty()) return;
    std::vector<GlyphQuad> quads;
    font.layout(text, x, baseline, size, tracking, quads);
    if (text_batches_.empty() || text_batches_.back().texture != font.texture()) text_batches_.push_back({font.texture(), false, {}});
    std::vector<float>& v = text_batches_.back().vertices;
    auto emit = [&](float dx, float dy, Rgba c) {
        const float rgba[4] = {unit(c.r), unit(c.g), unit(c.b), unit(c.a)};
        for (const GlyphQuad& q : quads) {
            const float corners[6][4] = {{q.x0, q.y0, q.s0, q.t0}, {q.x1, q.y0, q.s1, q.t0}, {q.x1, q.y1, q.s1, q.t1},
                                         {q.x0, q.y0, q.s0, q.t0}, {q.x1, q.y1, q.s1, q.t1}, {q.x0, q.y1, q.s0, q.t1}};
            for (const auto& p : corners) v.insert(v.end(), {p[0] + dx, p[1] + dy, p[2], p[3], rgba[0], rgba[1], rgba[2], rgba[3]});
        }
    };
    if (halo.a > 0) {
        const float o = std::max(1.0f, size / 22.0f);
        for (const auto& d : {std::array<float, 2>{-o, 0}, std::array<float, 2>{o, 0}, std::array<float, 2>{0, -o},
                              std::array<float, 2>{0, o}}) {
            emit(d[0], d[1], halo);
        }
    }
    emit(0, 0, color);
}

gl::GLuint MapRenderer::create_image_texture(int width, int height, const std::uint8_t* rgba, bool pixel_art) {
    if (width <= 0 || height <= 0 || !rgba) return 0;
    gl::GLuint texture = 0;
    gl::GenTextures(1, &texture);
    gl::BindTexture(gl::kTexture2D, texture);
    gl::PixelStorei(gl::kUnpackAlignment, 1);
    gl::TexImage2D(gl::kTexture2D, 0, static_cast<gl::GLint>(gl::kRgba8), width, height, 0, gl::kRgba, gl::kUnsignedByte, rgba);
    if (pixel_art) {
        // Sprites drawn at whole multiples of their size: every texel a crisp square.
        gl::TexParameteri(gl::kTexture2D, gl::kTextureMinFilter, static_cast<gl::GLint>(gl::kNearest));
        gl::TexParameteri(gl::kTexture2D, gl::kTextureMagFilter, static_cast<gl::GLint>(gl::kNearest));
    } else {
        gl::GenerateMipmap(gl::kTexture2D);  // emblems are drawn far smaller than the file
        gl::TexParameteri(gl::kTexture2D, gl::kTextureMinFilter, static_cast<gl::GLint>(gl::kLinearMipmapLinear));
        gl::TexParameteri(gl::kTexture2D, gl::kTextureMagFilter, static_cast<gl::GLint>(gl::kLinear));
    }
    gl::TexParameteri(gl::kTexture2D, gl::kTextureWrapS, static_cast<gl::GLint>(gl::kClampToEdge));
    gl::TexParameteri(gl::kTexture2D, gl::kTextureWrapT, static_cast<gl::GLint>(gl::kClampToEdge));
    return texture;
}

void MapRenderer::destroy_texture(gl::GLuint texture) {
    if (texture) gl::DeleteTextures(1, &texture);
}

void MapRenderer::overlay_image(gl::GLuint texture, float x, float y, float w, float h, float alpha, Rgba tint) {
    overlay_image_part(texture, x, y, w, h, 0.0f, 0.0f, 1.0f, 1.0f, alpha, tint);
}

void MapRenderer::overlay_image_part(gl::GLuint texture, float x, float y, float w, float h, float u0, float v0, float u1, float v1, float alpha,
                                     Rgba tint) {
    if (!texture || w <= 0 || h <= 0) return;
    // Consecutive images of the same texture share one batch (one draw call).
    if (text_batches_.empty() || text_batches_.back().texture != texture) text_batches_.push_back({texture, true, {}});
    std::vector<float>& v = text_batches_.back().vertices;
    const float corners[6][4] = {{x, y, u0, v0}, {x + w, y, u1, v0}, {x + w, y + h, u1, v1}, {x, y, u0, v0}, {x + w, y + h, u1, v1}, {x, y + h, u0, v1}};
    for (const auto& p : corners) v.insert(v.end(), {p[0], p[1], p[2], p[3], unit(tint.r), unit(tint.g), unit(tint.b), alpha});
}

void MapRenderer::flush_overlay() {
    gl::Viewport(0, 0, overlay_width_, overlay_height_);
    if (!overlay_vertices_.empty()) {
        gl::UseProgram(overlay_program_);
        gl::Uniform2f(u_screen_, static_cast<float>(overlay_width_), static_cast<float>(overlay_height_));
        gl::BindVertexArray(overlay_vao_);
        gl::BindBuffer(gl::kArrayBuffer, overlay_vbo_);
        gl::BufferData(gl::kArrayBuffer, static_cast<gl::GLsizeiptr>(overlay_vertices_.size() * sizeof(float)),
                       overlay_vertices_.data(), gl::kDynamicDraw);
        gl::DrawArrays(gl::kTriangles, 0, static_cast<gl::GLsizei>(overlay_vertices_.size() / 6));
        overlay_vertices_.clear();
    }
    if (!text_batches_.empty()) {
        gl::UseProgram(text_program_);
        gl::Uniform2f(u_text_screen_, static_cast<float>(overlay_width_), static_cast<float>(overlay_height_));
        gl::Uniform1i(u_text_atlas_, 0);
        gl::ActiveTexture(gl::kTexture0);
        gl::BindVertexArray(text_vao_);
        gl::BindBuffer(gl::kArrayBuffer, text_vbo_);
        for (const TextBatch& batch : text_batches_) {
            if (batch.vertices.empty()) continue;
            gl::BindTexture(gl::kTexture2D, batch.texture);
            gl::Uniform1i(u_text_rgba_, batch.rgba ? 1 : 0);
            gl::BufferData(gl::kArrayBuffer, static_cast<gl::GLsizeiptr>(batch.vertices.size() * sizeof(float)),
                           batch.vertices.data(), gl::kDynamicDraw);
            gl::DrawArrays(gl::kTriangles, 0, static_cast<gl::GLsizei>(batch.vertices.size() / 8));
        }
        text_batches_.clear();
    }
    gl::BindVertexArray(0);
}

void MapRenderer::overlay_line(float x0, float y0, float x1, float y1, float width, Rgba color) {
    const float dx = x1 - x0, dy = y1 - y0;
    const float length = std::sqrt(dx * dx + dy * dy);
    if (length <= 0.0f) return;
    const float nx = -dy / length * width * 0.5f, ny = dx / length * width * 0.5f;
    const float c[4] = {unit(color.r), unit(color.g), unit(color.b), unit(color.a)};
    const float corners[6][2] = {{x0 + nx, y0 + ny}, {x1 + nx, y1 + ny}, {x1 - nx, y1 - ny},
                                 {x0 + nx, y0 + ny}, {x1 - nx, y1 - ny}, {x0 - nx, y0 - ny}};
    for (const auto& p : corners) {
        overlay_vertices_.insert(overlay_vertices_.end(), {p[0], p[1], c[0], c[1], c[2], c[3]});
    }
}

std::array<float, 2> MapRenderer::measure_text(const std::vector<std::string>& lines, float scale) {
    float width = 0.0f;
    for (const std::string& line : lines) {
        std::string copy = line;
        width = std::max(width, static_cast<float>(stb_easy_font_width(copy.data())) * scale);
    }
    return {width, static_cast<float>(lines.size()) * 12.0f * scale};
}

std::array<float, 2> MapRenderer::overlay_text(float x, float y, const std::vector<std::string>& lines, float scale,
                                               Rgba color) {
    // stb_easy_font emits quads of 4 vertices (x, y, z, rgba8) = 16 bytes each.
    static char buffer[64 * 1024];
    const float c[4] = {unit(color.r), unit(color.g), unit(color.b), unit(color.a)};
    for (std::size_t line = 0; line < lines.size(); ++line) {
        std::string text = lines[line];
        const int quads = stb_easy_font_print(0.0f, 0.0f, text.data(), nullptr, buffer, sizeof buffer);
        const auto* v = reinterpret_cast<const float*>(buffer);
        const float base_y = y + static_cast<float>(line) * 12.0f * scale;
        for (int q = 0; q < quads; ++q) {
            const float* quad = v + q * 16;  // 4 vertices * 4 floats
            const int order[6] = {0, 1, 2, 0, 2, 3};
            for (const int k : order) {
                overlay_vertices_.insert(overlay_vertices_.end(),
                                         {x + quad[k * 4] * scale, base_y + quad[k * 4 + 1] * scale, c[0], c[1], c[2], c[3]});
            }
        }
    }
    return measure_text(lines, scale);
}

void MapRenderer::end_overlay() { flush_overlay(); }

}  // namespace aeternum::render

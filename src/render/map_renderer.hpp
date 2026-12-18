#pragma once
// OpenGL 3.3 map renderer.
//
// Every layer is uploaded once (vertex buffer with the feature index per
// vertex, triangle and line index buffers). Per-feature colours come from a
// palette texture, so recolouring provinces (ownership, selection) updates a
// few texels and never touches geometry. The world is drawn up to three times
// with a horizontal offset for seamless east-west wrapping.

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "geo/projection.hpp"
#include "map/camera.hpp"
#include "map/lod.hpp"
#include "render/clip.hpp"
#include "render/font.hpp"
#include "render/gl.hpp"
#include "render/terrain_style.hpp"
#include "world/world_map.hpp"

namespace aeternum::render {

struct Rgba {
    std::uint8_t r = 0, g = 0, b = 0, a = 255;
};

struct Selection {
    std::string_view layer;  // layer id, empty = nothing selected
    std::uint32_t feature = 0;
};

struct FrameOptions {
    MapMode mode = MapMode::Political;
    map::DetailLevel detail = map::DetailLevel::Coarse110m;
    bool show_rivers = true;
    bool show_modern_borders = false;
    bool show_graticule = true;
    bool show_relief = true;
    bool show_sea_zones = true;  // faint boundaries between sea zones
    Selection selection;
    Selection hover;
    bool show_occupation = true;  // hatch occupied provinces (political map)
    float hatch_spacing = 10.0f;  // pixels between the lines of the hatch
    // Framebuffer pixels per logical pixel (the display density): wide lines keep the same width on screen (phase 2.4).
    float line_scale = 1.0f;
    bool wide_lines = true;  // off: the wide lines drawn one pixel thin (script "widelines", for measurements only)
    // Phase 2.6: the features of the selected province's neighbours (outlined lightly), a selection that belongs to the
    // state played (gold instead of ivory), and the borders between provinces (a layer the player can hide).
    const std::vector<std::uint32_t>* neighbours = nullptr;
    bool selection_own = false;
    bool show_province_borders = true;
    // Phase 4.7 (start screen): a faint wash over the provinces of the highlighted state, and a short widening of its
    // boundary right after it is chosen (0 = none, 1 = widest), the feedback of a selection. Off in the game.
    bool territory_wash = false;
    float territory_pulse = 0.0f;
};

class MapRenderer {
public:
    MapRenderer() = default;
    MapRenderer(const MapRenderer&) = delete;
    MapRenderer& operator=(const MapRenderer&) = delete;
    ~MapRenderer();

    // Uploads every layer. Returns "" on success, otherwise the error.
    [[nodiscard]] std::string upload(const world::WorldMap& map, const geo::Projection& projection);

    // One colour per province feature (index = feature in the provinces layer).
    void set_province_colors(MapMode mode, const std::vector<Rgba>& colors);
    // One colour per sea zone feature (index = feature in the sea_zones layer),
    // drawn with the water style; empty = plain ocean.
    void set_sea_colors(const std::vector<Rgba>& colors);
    // Borders between groups of provinces (owners or regions), drawn thicker
    // than province borders: pairs of points, one segment each.
    void set_group_borders(const std::vector<geo::LonLat>& segments, const geo::Projection& projection);
    // Changes the colour of one province feature in place (the palette is not rebuilt).
    void set_province_color(std::uint32_t feature, Rgba color);
    // Occupier of each province feature (index = feature): its colour, alpha 0 =
    // not occupied. The political map hatches occupied provinces with it; the
    // simulation decides who controls what, the renderer only shows it.
    void set_province_occupiers(const std::vector<Rgba>& colors);
    [[nodiscard]] std::size_t occupied_count() const { return occupied_count_; }
    // Segments of the borders between states and of the selected state's boundary drawn wide (phase 2.4, "bench").
    [[nodiscard]] std::size_t group_border_segments(std::size_t level = 0) const { return static_cast<std::size_t>(border_lods_[level].count / 6); }
    [[nodiscard]] std::size_t highlight_segments() const { return static_cast<std::size_t>(highlight_quads_.count / 6); }
    // Territory of the selected state: every held feature outlined lightly and
    // its land boundary (pairs of points) in gold. Fill colours are untouched.
    // Empty lists clear the highlight.
    void set_territory_highlight(const std::vector<std::uint32_t>& features, const std::vector<geo::LonLat>& boundary,
                                 const geo::Projection& projection);

    // Natural Earth terrain (docs/cartography.md), both images covering the world in
    // geographic coordinates: `land` RGBA (land colours, alpha = shaded relief),
    // `sea` RGB (ocean bottom shading, distance from the coast, water mask).
    // `lon_scale` turns projected x into longitude (equirectangular: x = lon * lon_scale).
    // False (and the map drawn as before) when the GPU cannot hold the images.
    bool set_terrain(int width, int height, const std::uint8_t* land_rgba, const std::uint8_t* sea_rgb, double lon_scale);
    // A finer shaded relief, one channel, in place of the land image's alpha. Optional.
    bool set_fine_relief(int width, int height, const std::uint8_t* relief);
    [[nodiscard]] bool has_terrain() const { return terrain_ != 0; }

    void render(const map::Camera& camera, const FrameOptions& options);

    // Screen-space text overlay (stb_easy_font). Coordinates in pixels, origin
    // top-left. Text must be ASCII (see ascii_fold).
    void begin_overlay(int width, int height);
    void overlay_rect(float x, float y, float w, float h, Rgba color);
    // Rectangle whose colour is interpolated between its corners (top left, top right,
    // bottom right, bottom left): smooth shading without bands.
    void overlay_gradient(float x, float y, float w, float h, Rgba tl, Rgba tr, Rgba br, Rgba bl);
    // Screen-space segment of the given width in pixels (editor outlines).
    void overlay_line(float x0, float y0, float x1, float y1, float width, Rgba color);
    void overlay_triangle(float x0, float y0, float x1, float y1, float x2, float y2, Rgba color);
    // Rectangle with rounded corners (the radii of the design tokens), in the same batch as the other shapes. A
    // radius of 0 is overlay_rect; it is limited to half the shorter side.
    void overlay_rounded_rect(float x, float y, float w, float h, float radius, Rgba color);
    // The outline of that rectangle, `width` pixels thick and inside it.
    void overlay_rounded_frame(float x, float y, float w, float h, float radius, float width, Rgba color);
    // Clipping (phase 2.2b): what is queued after a push is drawn only inside the rectangle, intersected with the
    // clips already pushed, until the matching pop. Coordinates as the overlay's (framebuffer pixels). Each push or
    // pop draws what was queued before it (as flush_overlay). begin_overlay and end_overlay leave no clip set and
    // the scissor test as they found it.
    void push_overlay_clip(const ClipRect& rect);
    void pop_overlay_clip();
    // The current clip, or the whole overlay: the area where a click can reach what is being drawn.
    [[nodiscard]] ClipRect overlay_clip() const;
    [[nodiscard]] std::size_t overlay_clip_depth() const { return clips_.size(); }
    // TrueType text; baseline is the y of the baseline. A non-transparent
    // halo draws a soft outline behind the letters (map labels on varied ground).
    void overlay_font_text(const FontAtlas& font, const std::string& text, float x, float baseline, float size,
                           float tracking, Rgba color, Rgba halo = Rgba{0, 0, 0, 0}, bool tabular = false);
    // RGBA image (8 bits per channel, rows top to bottom) as a mipmapped
    // texture for overlay_image; 0 on bad input. The caller owns the texture.
    // pixel_art: no mipmaps and nearest sampling (sprites drawn at whole multiples).
    [[nodiscard]] static gl::GLuint create_image_texture(int width, int height, const std::uint8_t* rgba, bool pixel_art = false);
    static void destroy_texture(gl::GLuint texture);
    // Image stretched to the rectangle (keep the proportions with heraldry::fit_image);
    // drawn with the text, in the order queued.
    // tint multiplies the colours (white = unchanged): the mask of a sprite in a nation's colour.
    void overlay_image(gl::GLuint texture, float x, float y, float w, float h, float alpha = 1.0f, Rgba tint = Rgba{255, 255, 255, 255});
    // The part u0..u1, v0..v1 of a texture (an atlas): images of one atlas drawn one after the other share a batch.
    void overlay_image_part(gl::GLuint texture, float x, float y, float w, float h, float u0, float v0, float u1, float v1, float alpha = 1.0f,
                            Rgba tint = Rgba{255, 255, 255, 255});
    // Draws what was queued so far (shapes, then text) and keeps the overlay
    // open: later shapes cover earlier text (panels over map labels).
    void flush_overlay();
    // Draws lines of text; returns the block size in pixels.
    std::array<float, 2> overlay_text(float x, float y, const std::vector<std::string>& lines, float scale, Rgba color);
    [[nodiscard]] static std::array<float, 2> measure_text(const std::vector<std::string>& lines, float scale);
    void end_overlay();

private:
    struct GpuLayer {
        std::string id;
        const geo::MapLayer* source = nullptr;
        gl::GLuint vao = 0, vertices = 0, fill = 0, lines = 0;
        gl::GLsizei fill_count = 0, line_count = 0;
    };

    [[nodiscard]] const GpuLayer* find(std::string_view id) const;
    void draw_fill(const GpuLayer& layer, Rgba color, bool palette) const;
    void draw_lines(const GpuLayer& layer, Rgba color) const;
    void draw_feature_fill(const GpuLayer& layer, std::uint32_t feature, Rgba color) const;
    void draw_feature_outline(const GpuLayer& layer, std::uint32_t feature, Rgba color) const;
    void upload_palette(const std::vector<Rgba>& colors);
    static int upload_palette_texture(gl::GLuint texture, const std::vector<Rgba>& colors);  // returns the width

    // Wide lines (phase 2.4, line_program_ in use): a geometry shader widens GL_LINES to `half` × 2 pixels.
    void wide_color(Rgba color, float half) const;
    void draw_wide_layer(const GpuLayer& layer, Rgba color, float half) const;
    void draw_wide_feature(const GpuLayer& layer, std::uint32_t feature, Rgba color, float half) const;
    void draw_territory_outlines() const;  // the provinces of the selected state, thin
    gl::GLuint line_program_ = 0;
    gl::GLint u_line_view_ = -1, u_line_offset_ = -1, u_line_viewport_ = -1, u_line_half_ = -1, u_line_color_ = -1;
    // The same wide lines for the long static lists (borders between states, the selected state's boundary): quads
    // built once on the CPU and widened in the vertex shader (quad_program_ in use), far cheaper than the geometry
    // shader on integrated GPUs.
    struct QuadLines {
        gl::GLuint vao = 0, vbo = 0;
        gl::GLsizei count = 0;  // vertices
    };
    void upload_quads(QuadLines& q, const std::vector<geo::Vec2>& pairs);  // pairs of projected points, one segment each
    void draw_quads(const QuadLines& q, Rgba color, float half) const;
    std::array<QuadLines, 4> border_lods_;  // one per level of map/line_lod.hpp
    QuadLines highlight_quads_;
    gl::GLuint quad_program_ = 0;
    gl::GLint u_quad_view_ = -1, u_quad_offset_ = -1, u_quad_viewport_ = -1, u_quad_half_ = -1, u_quad_color_ = -1;
    std::vector<GpuLayer> layers_;
    gl::GLuint ocean_vao_ = 0, ocean_vbo_ = 0;
    gl::GLuint borders_vao_ = 0, borders_vbo_ = 0;
    gl::GLsizei borders_count_ = 0;
    gl::GLuint highlight_vao_ = 0, highlight_vbo_ = 0;
    gl::GLsizei highlight_count_ = 0;
    std::vector<std::uint32_t> highlight_features_;
    gl::GLuint text_program_ = 0, text_vao_ = 0, text_vbo_ = 0;
    gl::GLint u_text_screen_ = -1, u_text_atlas_ = -1, u_text_rgba_ = -1;
    gl::GLint u_style_ = -1, u_shift_ = -1;
    struct TextBatch {
        gl::GLuint texture = 0;
        bool rgba = false;            // an image (overlay_image), not a glyph atlas
        std::vector<float> vertices;  // x, y, s, t, r, g, b, a
    };
    std::vector<TextBatch> text_batches_;
    gl::GLuint map_program_ = 0;
    gl::GLuint overlay_program_ = 0;
    gl::GLuint overlay_vao_ = 0, overlay_vbo_ = 0;
    gl::GLuint palette_ = 0;
    int palette_width_ = 1;
    gl::GLuint sea_palette_ = 0;
    int sea_palette_width_ = 1;
    gl::GLuint occupier_palette_ = 0;
    int occupier_width_ = 1;
    std::size_t occupied_count_ = 0;
    gl::GLint u_occupier_ = -1, u_occupier_width_ = -1, u_occupation_ = -1, u_hatch_ = -1;
    bool has_sea_colors_ = false;
    gl::GLint u_view_ = -1, u_offset_ = -1, u_color_ = -1, u_use_palette_ = -1, u_palette_ = -1, u_palette_width_ = -1;
    gl::GLint u_screen_ = -1;
    std::vector<float> overlay_vertices_;  // x, y, r, g, b, a
    int overlay_width_ = 1, overlay_height_ = 1;
    std::vector<ClipRect> clips_;      // pushed clips, each already intersected with the one below
    bool scissor_was_enabled_ = false;  // at begin_overlay, restored at end_overlay
    void apply_clip();
    std::vector<Rgba> province_colors_;
    MapMode palette_mode_ = MapMode::Political;
    gl::GLuint terrain_ = 0, sea_ = 0, fine_relief_ = 0;
    float lon_scale_ = 1.0f;
    gl::GLint u_terrain_ = -1, u_sea_ = -1, u_has_terrain_ = -1, u_fine_relief_ = -1, u_has_fine_relief_ = -1, u_lon_scale_ = -1, u_landcover_ = -1, u_relief_ = -1, u_sea_detail_ = -1;
};

}  // namespace aeternum::render

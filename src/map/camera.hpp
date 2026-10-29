#pragma once
// 2D map camera: pure math, no graphics API. Screen space has y pointing down
// (pixels); map space is the projected space with y pointing north.

#include "geo/types.hpp"

namespace aeternum::map {

using geo::Vec2;

class Camera {
public:
    // `world_width` enables east-west wrapping; `min_y`/`max_y` bound the view.
    Camera(double world_width, double min_y, double max_y);

    void set_viewport(int width, int height);
    void set_center(Vec2 center);
    void set_pixels_per_unit(double pixels_per_unit);

    [[nodiscard]] Vec2 center() const { return center_; }
    [[nodiscard]] double pixels_per_unit() const { return pixels_per_unit_; }
    [[nodiscard]] int viewport_width() const { return width_; }
    [[nodiscard]] int viewport_height() const { return height_; }
    [[nodiscard]] double world_width() const { return world_width_; }

    [[nodiscard]] Vec2 screen_to_world(Vec2 screen) const;
    [[nodiscard]] Vec2 world_to_screen(Vec2 world) const;

    // Moves the view by a screen-space drag of (dx, dy) pixels.
    void pan_pixels(double dx, double dy);
    // Zooms by `factor`, keeping the map point under `screen` fixed.
    void zoom_at(Vec2 screen, double factor);
    // Fits the whole world height into the viewport.
    void fit_world();

    [[nodiscard]] double min_pixels_per_unit() const;
    [[nodiscard]] double max_pixels_per_unit() const { return 2000.0; }

    // Visible map-space rectangle (x may exceed the world range when wrapped).
    [[nodiscard]] double left() const;
    [[nodiscard]] double right() const;
    [[nodiscard]] double top() const;
    [[nodiscard]] double bottom() const;

private:
    void normalize();

    double world_width_;
    double min_y_;
    double max_y_;
    Vec2 center_{0.0, 20.0};
    double pixels_per_unit_ = 4.0;
    int width_ = 1280;
    int height_ = 720;
};

}  // namespace aeternum::map

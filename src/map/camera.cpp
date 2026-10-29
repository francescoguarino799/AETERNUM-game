#include "map/camera.hpp"

#include <algorithm>
#include <cmath>

namespace aeternum::map {

Camera::Camera(double world_width, double min_y, double max_y)
    : world_width_(world_width), min_y_(min_y), max_y_(max_y) {
    normalize();
}

void Camera::set_viewport(int width, int height) {
    width_ = std::max(1, width);
    height_ = std::max(1, height);
    normalize();
}

void Camera::set_center(Vec2 center) {
    center_ = center;
    normalize();
}

void Camera::set_pixels_per_unit(double pixels_per_unit) {
    pixels_per_unit_ = pixels_per_unit;
    normalize();
}

Vec2 Camera::screen_to_world(Vec2 screen) const {
    return Vec2{center_.x + (screen.x - width_ * 0.5) / pixels_per_unit_,
                center_.y - (screen.y - height_ * 0.5) / pixels_per_unit_};
}

Vec2 Camera::world_to_screen(Vec2 world) const {
    return Vec2{(world.x - center_.x) * pixels_per_unit_ + width_ * 0.5,
                (center_.y - world.y) * pixels_per_unit_ + height_ * 0.5};
}

void Camera::pan_pixels(double dx, double dy) {
    center_.x -= dx / pixels_per_unit_;
    center_.y += dy / pixels_per_unit_;
    normalize();
}

void Camera::zoom_at(Vec2 screen, double factor) {
    const Vec2 anchor = screen_to_world(screen);
    pixels_per_unit_ *= factor;
    normalize();
    // Re-centre so `anchor` stays under the cursor (unless zoom was clamped
    // so hard that the vertical limits take over).
    center_.x = anchor.x - (screen.x - width_ * 0.5) / pixels_per_unit_;
    center_.y = anchor.y + (screen.y - height_ * 0.5) / pixels_per_unit_;
    normalize();
}

void Camera::fit_world() {
    pixels_per_unit_ = min_pixels_per_unit();
    center_ = Vec2{0.0, (min_y_ + max_y_) * 0.5};
    normalize();
}

double Camera::min_pixels_per_unit() const {
    // Never show more than the full map height; horizontally the map repeats.
    return static_cast<double>(height_) / (max_y_ - min_y_);
}

double Camera::left() const { return center_.x - width_ * 0.5 / pixels_per_unit_; }
double Camera::right() const { return center_.x + width_ * 0.5 / pixels_per_unit_; }
double Camera::top() const { return center_.y + height_ * 0.5 / pixels_per_unit_; }
double Camera::bottom() const { return center_.y - height_ * 0.5 / pixels_per_unit_; }

void Camera::normalize() {
    pixels_per_unit_ = std::clamp(pixels_per_unit_, min_pixels_per_unit(), max_pixels_per_unit());
    // East-west wrap: keep the centre inside one copy of the world.
    if (world_width_ > 0.0) {
        const double half = world_width_ * 0.5;
        center_.x = std::fmod(center_.x + half, world_width_);
        if (center_.x < 0.0) center_.x += world_width_;
        center_.x -= half;
    }
    // North-south: the view never shows beyond the poles.
    const double half_height = height_ * 0.5 / pixels_per_unit_;
    const double lo = min_y_ + half_height;
    const double hi = max_y_ - half_height;
    center_.y = lo <= hi ? std::clamp(center_.y, lo, hi) : (min_y_ + max_y_) * 0.5;
}

}  // namespace aeternum::map

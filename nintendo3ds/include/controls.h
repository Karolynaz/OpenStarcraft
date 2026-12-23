#pragma once
#include <algorithm>
#include <cmath>
#include "hud_layout.h"

namespace port3ds {
enum class ZoomMode : unsigned { x100 = 0, x80 = 1, x75 = 2, slider = 3 };
class Controls {
    float width_ = 1024, height_ = 1024, zoom_ = 1.0f;
    void clamp_camera() {
        camera_x = std::max(0.0f, std::min(camera_x, std::max(0.0f, width_ - view_width())));
        camera_y = std::max(0.0f, std::min(camera_y, std::max(0.0f, height_ - view_height())));
    }
public:
    float cursor_x = 200, cursor_y = 120;
    float camera_x = 0, camera_y = 0;
    // Camera touch bounds match the supplied bottom-screen HUD.
    static constexpr int minimap_x = 206, minimap_y = 130, minimap_w = 96, minimap_h = 96;
    static float zoom_scale_for(unsigned mode, float slider, float current_scale = 1.0f) {
        if (mode == 0) return 1.0f;
        if (mode == 1) return 0.80f;
        if (mode == 2) return 0.75f;
        if (current_scale > 0.90f) return slider >= 0.72f ? 0.75f : slider >= 0.35f ? 0.80f : 1.0f;
        if (current_scale > 0.775f) return slider <= 0.25f ? 1.0f : slider >= 0.72f ? 0.75f : 0.80f;
        return slider <= 0.25f ? 1.0f : slider <= 0.62f ? 0.80f : 0.75f;
    }
    float zoom() const { return zoom_; }
    float view_width() const { return 400.0f / zoom_; }
    float view_height() const { return 240.0f / zoom_; }
    int screen_origin_x() const { return zoom_ == 1.0f ? static_cast<int>(camera_x) : static_cast<int>(std::floor(static_cast<int>(camera_x) * zoom_ + 0.5f)); }
    int screen_origin_y() const { return zoom_ == 1.0f ? static_cast<int>(camera_y) : static_cast<int>(std::floor(static_cast<int>(camera_y) * zoom_ + 0.5f)); }
    void set_zoom(float z) {
        z = std::max(0.75f, std::min(1.0f, z));
        if (std::abs(z - zoom_) < 0.001f) return;
        const float cx = camera_x + view_width() * 0.5f;
        const float cy = camera_y + view_height() * 0.5f;
        zoom_ = z;
        camera_x = cx - view_width() * 0.5f;
        camera_y = cy - view_height() * 0.5f;
        clamp_camera();
    }
    void map_size(unsigned tile_width, unsigned tile_height) {
        width_ = std::max(400.0f, tile_width * 32.0f);
        height_ = std::max(240.0f, tile_height * 32.0f);
        clamp_camera();
    }
    void focus(int world_x, int world_y) {
        camera_x = world_x - view_width() * 0.5f;
        camera_y = world_y - view_height() * 0.5f;
        clamp_camera();
        cursor_x = std::max(0.0f, std::min(399.0f, (world_x - camera_x) * zoom_));
        cursor_y = std::max(0.0f, std::min(239.0f, (world_y - camera_y) * zoom_));
    }
    void center_camera(int world_x,int world_y) {
        camera_x=world_x-view_width()*0.5f; camera_y=world_y-view_height()*0.5f; clamp_camera();
    }
    void follow(int world_x,int world_y,float seconds) {
        const float amount=std::min(1.0f,seconds*3);
        camera_x+=(world_x-view_width()*0.5f-camera_x)*amount;
        camera_y+=(world_y-view_height()*0.5f-camera_y)*amount;
        clamp_camera();
    }
    void stick(int dx, int dy, float seconds, float cursor_scale = 1.0f, float scroll_scale = 1.0f) {
        auto axis = [](int value) {
            const int magnitude = std::abs(value);
            if (magnitude <= 20) return 0.0f;
            return (value < 0 ? -1.0f : 1.0f) * std::min(1.0f, (magnitude - 20) / 136.0f);
        };
        const float x = axis(dx), y = -axis(dy);
        const float cur_speed = 220.0f * cursor_scale;
        cursor_x = std::max(0.0f, std::min(399.0f, cursor_x + x * cur_speed * seconds));
        cursor_y = std::max(0.0f, std::min(239.0f, cursor_y + y * cur_speed * seconds));
        const float pan = (180.0f / zoom_) * scroll_scale;
        if ((cursor_x < 16 && x < 0) || (cursor_x > 383 && x > 0)) camera_x += x * pan * seconds;
        if ((cursor_y < 16 && y < 0) || (cursor_y > 223 && y > 0)) camera_y += y * pan * seconds;
        clamp_camera();
    }
    struct MapRect{float x,y,w,h;};
    MapRect minimap_bounds()const{float scale=std::min(minimap_w/width_,minimap_h/height_);float w=width_*scale,h=height_*scale;return {minimap_x+(minimap_w-w)/2,minimap_y+(minimap_h-h)/2,w,h};}
    bool minimap_touch(int x,int y){const auto m=minimap_bounds();if(x<m.x || x>=m.x+m.w || y<m.y || y>=m.y+m.h)return false;camera_x=(x-m.x)*width_/m.w-view_width()*0.5f;camera_y=(y-m.y)*height_/m.h-view_height()*0.5f;clamp_camera();return true;}
    int world_x() const { return zoom_ == 1.0f ? static_cast<int>(camera_x + cursor_x) : static_cast<int>(std::floor((screen_origin_x() + cursor_x) / zoom_)); }
    int world_y() const { return zoom_ == 1.0f ? static_cast<int>(camera_y + cursor_y) : static_cast<int>(std::floor((screen_origin_y() + cursor_y) / zoom_)); }
    float map_width() const { return width_; }
    float map_height() const { return height_; }
};
}

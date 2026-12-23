#include "controls.h"
#include <cassert>
#include <cstdio>
int main() {
    port3ds::Controls c;
    c.map_size(32, 32);
    c.stick(20, -20, 1);
    assert(c.cursor_x == 200 && c.cursor_y == 120);
    c.stick(156, 0, 1);
    assert(c.cursor_x == 399 && c.camera_x > 0);
    const auto x = c.cursor_x, y = c.cursor_y;
    const auto camera = c.camera_x;
    assert(!c.minimap_touch(200, 40));
    assert(c.camera_x == camera && c.cursor_x == x && c.cursor_y == y);
    assert(c.minimap_touch(301, 225));
    assert(c.camera_x == 624 && c.camera_y == 784);
    assert(c.cursor_x == x && c.cursor_y == y); // Touch never controls the cursor.
    assert(c.minimap_touch(206, 130));
    assert(c.camera_x == 0 && c.camera_y == 0);
    assert(!c.minimap_touch(302, 226));
    auto square=c.minimap_bounds();assert(square.x==206 && square.y==130 && square.w==96 && square.h==96);
    c.map_size(64,32);auto wide=c.minimap_bounds();assert(wide.w==96 && wide.h==48 && wide.y==154);c.map_size(32,32);
    c.focus(128, 128);
    assert(c.world_x() == 128 && c.world_y() == 128);
    assert(c.camera_x == 0 && c.camera_y == 8);
    c.focus(800, 800);
    assert(c.cursor_x == 200 && c.cursor_y == 120);
    assert(c.world_x() == 800 && c.world_y() == 800);
    c.cursor_x=73;c.cursor_y=82;
    c.center_camera(128,128);
    assert(c.camera_x==0 && c.camera_y==8 && c.cursor_x==73 && c.cursor_y==82);
    c.follow(800,800,1);
    assert(c.camera_x==600 && c.camera_y==680 && c.cursor_x==73 && c.cursor_y==82);
    // Zoom modes, 3D slider hysteresis, screen center preservation, and world mapping.
    assert(port3ds::Controls::zoom_scale_for(0, 1.0f, 0.75f) == 1.0f);
    assert(port3ds::Controls::zoom_scale_for(1, 0.0f, 1.0f) == 0.80f);
    assert(port3ds::Controls::zoom_scale_for(2, 0.0f, 1.0f) == 0.75f);
    assert(port3ds::Controls::zoom_scale_for(3, 0.30f, 1.0f) == 1.0f);
    assert(port3ds::Controls::zoom_scale_for(3, 0.36f, 1.0f) == 0.80f);
    assert(port3ds::Controls::zoom_scale_for(3, 0.30f, 0.80f) == 0.80f);
    assert(port3ds::Controls::zoom_scale_for(3, 0.24f, 0.80f) == 1.0f);
    assert(port3ds::Controls::zoom_scale_for(3, 0.75f, 0.80f) == 0.75f);
    assert(port3ds::Controls::zoom_scale_for(3, 0.65f, 0.75f) == 0.75f);
    assert(port3ds::Controls::zoom_scale_for(3, 0.60f, 0.75f) == 0.80f);
    c.focus(512, 512);
    c.set_zoom(0.75f);
    assert(std::abs((c.camera_x + c.view_width() * 0.5f) - 512.0f) < 1.0f);
    assert(std::abs((c.camera_y + c.view_height() * 0.5f) - 512.0f) < 1.0f);
    c.cursor_x = 0; c.cursor_y = 0;
    assert(std::abs(c.world_x() - int(c.camera_x)) <= 1);
    c.cursor_x = 300; c.cursor_y = 180;
    assert(std::abs(c.world_x() - int(c.camera_x + 400)) <= 2);
    assert(std::abs(c.world_y() - int(c.camera_y + 240)) <= 2);
    assert(c.minimap_touch(301, 225));
    assert(std::abs(c.camera_x - (1024.0f - c.view_width())) < 0.01f);
    assert(std::abs(c.camera_y - (1024.0f - c.view_height())) < 0.01f);
    c.set_zoom(1.0f);
    c.map_size(64, 64);
    c.focus(512, 512);
    c.stick(156, 0, 0.25f, 2.0f, 1.0f);
    assert(std::abs(c.cursor_x - 310.0f) < 0.01f);
    c.cursor_x = 0; c.camera_x = 300.0f;
    c.stick(-156, 0, 0.5f, 1.0f, 1.5f);
    assert(std::abs(c.camera_x - 165.0f) < 0.01f);
    std::puts("Stick cursor / edge scroll / minimap-only touch / zoom / speeds PASS");
}

#pragma once
#include <cstdint>
namespace port3ds {
// The world changes 24 times a second while the display refreshes 60 times.
// Skip frames that would repeat the previous picture, and redraw the bottom
// screen (its framebuffer stays on the display) only as often as it changes.
class RedrawGate {
public:
    struct View {
        std::uint64_t revision=0;          // simulation and player actions
        float camera_x=0,camera_y=0,zoom=1,cursor_x=0,cursor_y=0;
        std::uint32_t panel=0;             // menu, focus and page state
        bool operator==(const View& o)const{
            return revision==o.revision && camera_x==o.camera_x && camera_y==o.camera_y && zoom==o.zoom &&
                cursor_x==o.cursor_x && cursor_y==o.cursor_y && panel==o.panel;
        }
    };
    // Pointer animation and blinking alerts still advance while idle.
    static constexpr std::uint64_t idle_us=45000,panel_us=38000,panel_idle_us=160000;
    bool frame(const View& v,bool active,std::uint64_t now)const{
        return active || !started_ || !(v==top_) || now-top_time_>=idle_us;
    }
    bool panel(const View& v,bool active,std::uint64_t now)const{
        if(active || !started_ || v.panel!=bottom_.panel)return true;
        const auto age=now-bottom_time_;
        if(age>=panel_idle_us)return true;
        return age>=panel_us && (v.revision!=bottom_.revision || v.camera_x!=bottom_.camera_x ||
                                 v.camera_y!=bottom_.camera_y || v.zoom!=bottom_.zoom);
    }
    void drawn(const View& v,bool panel,std::uint64_t now){
        started_=true;top_=v;top_time_=now;
        if(panel){bottom_=v;bottom_time_=now;}
    }
    void reset(){started_=false;}
private:
    View top_,bottom_;
    std::uint64_t top_time_=0,bottom_time_=0;
    bool started_=false;
};
}

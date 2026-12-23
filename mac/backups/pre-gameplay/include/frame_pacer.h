#pragma once
#include <cstdint>
namespace port3ds {
// Limit submission to the display cadence without waiting an extra refresh
// when simulation/render preparation has already crossed both VBlanks.
// An interval of 2 presents at most every second refresh (even 30 FPS).
class FramePacer {
    std::uint32_t top_=0,bottom_=0;
    bool started_=false;
public:
    bool needs_sync(std::uint32_t top,std::uint32_t bottom,unsigned interval=1) const {
        return !started_ || top-top_<interval || bottom-bottom_<interval;
    }
    // True while the previous frame is still too recent. Never true before
    // the first frame, so a wait loop on it always ends.
    bool too_soon(std::uint32_t top,std::uint32_t bottom,unsigned interval=1) const {
        return started_ && (top-top_<interval || bottom-bottom_<interval);
    }
    void began(std::uint32_t top,std::uint32_t bottom) {
        top_=top;bottom_=bottom;started_=true;
    }
};
}

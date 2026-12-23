#pragma once
#include <citro2d.h>
#include <algorithm>
#include <cstring>
#include "frontend.h"
#include "ui_sprites_data.h"

namespace port3ds {

class UiSprites {
    C3D_Tex tex_{};
    bool ready_ = false;

    bool draw_part(unsigned id, unsigned ox, unsigned oy, unsigned sw, unsigned sh, float dx, float dy, float sx, float sy, float brightness) const {
        if (!ready_ || id >= ui_sprite_count || !sw || !sh) return false;
        const auto& e = ui_sprite_defs[id];
        const float w = float(ui_sprite_atlas_w), h = float(ui_sprite_atlas_h);
        Tex3DS_SubTexture sub = {
            static_cast<u16>(sw),
            static_cast<u16>(sh),
            (e.x + ox) / w,
            1.0f - (e.y + oy) / h,
            (e.x + ox + sw) / w,
            1.0f - (e.y + oy + sh) / h
        };
        C2D_ImageTint tint;
        C2D_PlainImageTint(&tint, C2D_Color32(0, 0, 0, 255), 1.0f - brightness);
        return C2D_DrawImageAt({const_cast<C3D_Tex*>(&tex_), &sub}, dx, dy, 0, brightness < 0.999f ? &tint : nullptr, sx, sy);
    }

public:
    ~UiSprites() { clear(); }

    void clear() {
        if (ready_ && tex_.data) {
            C3D_FrameSync();
            C3D_TexDelete(&tex_);
            tex_ = {};
        }
        ready_ = false;
    }

    bool load() {
        clear();
        if (!C3D_TexInit(&tex_, ui_sprite_atlas_w, ui_sprite_atlas_h, GPU_RGBA4)) return false;
        auto* dst = static_cast<std::uint16_t*>(tex_.data);
        const std::size_t total = std::size_t(ui_sprite_atlas_w) * ui_sprite_atlas_h;
        std::size_t pos = 0;
        for (unsigned i = 0; i + 1 < ui_sprite_rle_words && pos < total; i += 2) {
            const std::size_t cnt = std::min<std::size_t>(ui_sprite_rle[i], total - pos);
            const std::uint16_t val = ui_sprite_rle[i + 1];
            for (std::size_t k = 0; k < cnt; ++k) dst[pos++] = val;
        }
        C3D_TexSetFilter(&tex_, GPU_NEAREST, GPU_NEAREST);
        C3D_TexSetWrap(&tex_, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
        C3D_TexFlush(&tex_);
        ready_ = (pos == total);
        if (!ready_) clear();
        return ready_;
    }

    bool ready() const { return ready_; }

    static UiRect text_box(unsigned id, int x, int y) {
        const auto& e = ui_sprite_defs[std::min(id, ui_sprite_count - 1u)];
        return {x + e.tx, y + e.ty, e.tw, e.th};
    }

    bool draw(unsigned id, float x, float y, float brightness = 1.0f) const {
        if (!ready_ || id >= ui_sprite_count) return false;
        const auto& e = ui_sprite_defs[id];
        return draw_part(id, 0, 0, e.w, e.h, x, y, 1.0f, 1.0f, brightness);
    }

    bool draw_9slice(unsigned id, UiRect r, unsigned border_x = 8, unsigned border_y = 5, float brightness = 1.0f) const {
        if (!ready_ || id >= ui_sprite_count || r.w <= 0 || r.h <= 0) return false;
        const auto& e = ui_sprite_defs[id];
        const unsigned rw = unsigned(r.w), rh = unsigned(r.h);
        const unsigned bx = std::min(border_x, std::min(e.w / 3, rw / 3));
        const unsigned by = std::min(border_y, std::min(e.h / 3, rh / 3));
        if (!bx || !by || e.w <= bx * 2 || e.h <= by * 2 || rw <= bx * 2 || rh <= by * 2) {
            return draw_part(id, 0, 0, e.w, e.h, float(r.x), float(r.y), rw / float(e.w), rh / float(e.h), brightness);
        }
        const unsigned src_ox[3] = {0, bx, e.w - bx};
        const unsigned src_sw[3] = {bx, e.w - bx * 2, bx};
        const float dst_dx[3] = {float(r.x), float(r.x + int(bx)), float(r.x + r.w - int(bx))};
        const float dst_sx[3] = {1.0f, (rw - bx * 2) / float(e.w - bx * 2), 1.0f};

        const unsigned src_oy[3] = {0, by, e.h - by};
        const unsigned src_sh[3] = {by, e.h - by * 2, by};
        const float dst_dy[3] = {float(r.y), float(r.y + int(by)), float(r.y + r.h - int(by))};
        const float dst_sy[3] = {1.0f, (rh - by * 2) / float(e.h - by * 2), 1.0f};

        bool ok = true;
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 3; ++col)
                ok &= draw_part(id, src_ox[col], src_oy[row], src_sw[col], src_sh[row], dst_dx[col], dst_dy[row], dst_sx[col], dst_sy[row], brightness);
        return ok;
    }
};

}

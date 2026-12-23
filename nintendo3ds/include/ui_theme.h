#pragma once
#include "frontend.h"
#include "ui_art.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <citro2d.h>

namespace port3ds {

struct UiPt {
    float x, y;
};

inline void ui_quad(UiPt a, unsigned ca, UiPt b, unsigned cb, UiPt c, unsigned cc, UiPt d, unsigned cd) {
    C2D_DrawTriangle(a.x, a.y, ca, b.x, b.y, cb, c.x, c.y, cc, 0);
    C2D_DrawTriangle(a.x, a.y, ca, c.x, c.y, cc, d.x, d.y, cd, 0);
}

inline int ui_button_width(C2D_TextBuf buf, const char* label, float font_size, int min_w = 72, int pad_x = 24) {
    C2D_TextBuf tmp = buf ? nullptr : C2D_TextBufNew(128);
    C2D_TextBuf measure = buf ? buf : tmp;
    int width = min_w;
    if (measure) {
        C2D_Text t;
        C2D_TextParse(&t, measure, label);
        float w = 0.0f, h = 0.0f;
        C2D_TextGetDimensions(&t, font_size, font_size, &w, &h);
        width = std::max(min_w, int(std::ceil(w)) + pad_x);
        if (!buf) C2D_TextBufDelete(tmp);
    }
    return width;
}

inline void draw_sc_1px_box(UiRect r, unsigned color, bool clip_corners = false) {
    const float x = float(r.x), y = float(r.y), w = float(r.w), h = float(r.h);
    if (w < 4 || h < 4) return;
    const float c = clip_corners ? 1.0f : 0.0f;
    C2D_DrawRectSolid(x + c, y, 0, w - c * 2.0f, 1.0f, color);
    C2D_DrawRectSolid(x + c, y + h - 1.0f, 0, w - c * 2.0f, 1.0f, color);
    C2D_DrawRectSolid(x, y + c, 0, 1.0f, h - c * 2.0f, color);
    C2D_DrawRectSolid(x + w - 1.0f, y + c, 0, 1.0f, h - c * 2.0f, color);
}

inline size_t sc_first_utf8_len(const char* s) {
    if (!s || !s[0]) return 0;
    const auto b = static_cast<unsigned char>(s[0]);
    size_t len = 1;
    if ((b & 0xE0) == 0xC0) len = 2;
    else if ((b & 0xF0) == 0xE0) len = 3;
    else if ((b & 0xF8) == 0xF0) len = 4;
    for (size_t i = 1; i < len; ++i) {
        if (!s[i]) return i;
    }
    return len;
}

inline void draw_sc_label(C2D_TextBuf text_buf, const char* label, UiRect r, float font_size, bool highlighted, bool enabled = true) {
    if (!label || !label[0]) return;
    const unsigned bright = C2D_Color32(196, 255, 132, 255);
    const unsigned green = C2D_Color32(72, 180, 52, 255);
    const unsigned dim = C2D_Color32(78, 86, 74, 255);
    C2D_Text full{};
    C2D_TextParse(&full, text_buf, label);
    C2D_TextOptimize(&full);
    float tw = 0.0f, th = 0.0f;
    C2D_TextGetDimensions(&full, font_size, font_size, &tw, &th);
    const float tx = std::floor(r.x + (r.w - tw) * 0.5f);
    const float ty = std::floor(r.y + (r.h - th) * 0.5f + 1.0f);
    if (!enabled) {
        C2D_DrawText(&full, C2D_WithColor, tx, ty, 0, font_size, font_size, dim);
        return;
    }
    const size_t first_len = sc_first_utf8_len(label);
    if (highlighted || first_len == 0 || !label[first_len]) {
        C2D_DrawText(&full, C2D_WithColor, tx, ty, 0, font_size, font_size, bright);
        return;
    }
    char first[5]{};
    std::memcpy(first, label, first_len);
    C2D_Text t0{}, t1{};
    C2D_TextParse(&t0, text_buf, first);
    C2D_TextOptimize(&t0);
    C2D_TextParse(&t1, text_buf, label + first_len);
    C2D_TextOptimize(&t1);
    float w1 = 0.0f, h1 = 0.0f;
    C2D_TextGetDimensions(&t1, font_size, font_size, &w1, &h1);
    C2D_DrawText(&t0, C2D_WithColor, tx, ty, 0, font_size, font_size, bright);
    C2D_DrawText(&t1, C2D_WithColor, std::floor(tx + (tw - w1)), ty, 0, font_size, font_size, green);
}

inline void draw_sc_label_left(C2D_TextBuf text_buf, const char* label, float x, float y, float font_size, bool highlighted, bool enabled = true) {
    if (!label || !label[0]) return;
    const unsigned bright = C2D_Color32(196, 255, 132, 255);
    const unsigned green = C2D_Color32(72, 180, 52, 255);
    const unsigned dim = C2D_Color32(78, 86, 74, 255);
    const float tx = std::floor(x);
    const float ty = std::floor(y);
    C2D_Text full{};
    C2D_TextParse(&full, text_buf, label);
    C2D_TextOptimize(&full);
    if (!enabled) {
        C2D_DrawText(&full, C2D_WithColor, tx, ty, 0, font_size, font_size, dim);
        return;
    }
    const size_t first_len = sc_first_utf8_len(label);
    if (highlighted || first_len == 0 || !label[first_len]) {
        C2D_DrawText(&full, C2D_WithColor, tx, ty, 0, font_size, font_size, bright);
        return;
    }
    float tw = 0.0f, th = 0.0f;
    C2D_TextGetDimensions(&full, font_size, font_size, &tw, &th);
    char first[5]{};
    std::memcpy(first, label, first_len);
    C2D_Text t0{}, t1{};
    C2D_TextParse(&t0, text_buf, first);
    C2D_TextOptimize(&t0);
    C2D_TextParse(&t1, text_buf, label + first_len);
    C2D_TextOptimize(&t1);
    float w1 = 0.0f, h1 = 0.0f;
    C2D_TextGetDimensions(&t1, font_size, font_size, &w1, &h1);
    C2D_DrawText(&t0, C2D_WithColor, tx, ty, 0, font_size, font_size, bright);
    C2D_DrawText(&t1, C2D_WithColor, std::floor(tx + (tw - w1)), ty, 0, font_size, font_size, green);
}

inline void draw_scifi_button(C2D_TextBuf text_buf, UiRect r, const char* label, float font_size, bool highlighted, float time_sec = 0.0f, bool enabled = true) {
    (void)time_sec;
    C2D_DrawRectSolid(float(r.x), float(r.y), 0, float(r.w), float(r.h), C2D_Color32(6, 5, 8, 225));
    const unsigned border = C2D_Color32(220, 44, 38, !enabled ? 75 : highlighted ? 255 : 145);
    draw_sc_1px_box(r, border, false);
    if (label && label[0]) draw_sc_label(text_buf, label, r, font_size, highlighted, enabled);
}

inline void draw_scifi_dialog(UiRect r, float time_sec = 0.0f) {
    (void)time_sec;
    C2D_DrawRectSolid(float(r.x), float(r.y), 0, float(r.w), float(r.h), C2D_Color32(6, 5, 8, 228));
    draw_sc_1px_box(r, C2D_Color32(205, 42, 38, 255), false);
}

inline void draw_scroll_chevron(float cx, float cy, bool right, float time_sec = 0.0f) {
    const int bw = 16, bh = 28;
    const int bx = int(std::floor(cx - bw * 0.5f));
    const int by = int(std::floor(cy - bh * 0.5f));
    const UiRect r{bx, by, bw, bh};
    const float pulse = 0.5f + 0.5f * std::sin(time_sec * 3.5f);

    C2D_DrawRectSolid(float(r.x), float(r.y), 0, float(r.w), float(r.h), C2D_Color32(6, 5, 8, 225));
    const unsigned border_a = unsigned(165.0f + 90.0f * pulse);
    draw_sc_1px_box(r, C2D_Color32(220, 44, 38, border_a), false);

    const unsigned arrow_col = C2D_Color32(
        unsigned(110.0f + 86.0f * pulse),
        unsigned(195.0f + 60.0f * pulse),
        unsigned(70.0f + 62.0f * pulse),
        255
    );
    const float dir = right ? 1.0f : -1.0f;
    const float mx = float(bx) + bw * 0.5f;
    const float my = float(by) + bh * 0.5f;
    const float x_back = mx - dir * 2.5f;
    const float x_tip = mx + dir * 2.5f;
    C2D_DrawLine(x_back, my - 5.0f, arrow_col, x_tip, my, arrow_col, 1.5f, 0);
    C2D_DrawLine(x_tip, my, arrow_col, x_back, my + 5.0f, arrow_col, 1.5f, 0);
}

inline void draw_rounded_rect_fill(UiRect r, float rad, unsigned color) {
    const float x = float(r.x), y = float(r.y), w = float(r.w), h = float(r.h);
    if (w <= 0.0f || h <= 0.0f) return;
    rad = std::max(0.0f, std::min(rad, std::min(w, h) * 0.5f));
    if (rad <= 0.5f) {
        C2D_DrawRectSolid(x, y, 0, w, h, color);
        return;
    }
    if (h > 2.0f * rad) C2D_DrawRectSolid(x, y + rad, 0, w, h - 2.0f * rad, color);
    if (w > 2.0f * rad) {
        C2D_DrawRectSolid(x + rad, y, 0, w - 2.0f * rad, rad, color);
        C2D_DrawRectSolid(x + rad, y + h - rad, 0, w - 2.0f * rad, rad, color);
    }
    constexpr float half_pi = 1.57079632679f;
    for (unsigned corner = 0; corner < 4; ++corner) {
        const float cx = (corner == 0 || corner == 3) ? (x + rad) : (x + w - rad);
        const float cy = (corner < 2) ? (y + rad) : (y + h - rad);
        const float begin = float(corner + 2) * half_pi;
        for (unsigned s = 0; s < 6; ++s) {
            const float a = begin + float(s) * half_pi / 6.0f;
            const float b = begin + float(s + 1) * half_pi / 6.0f;
            C2D_DrawTriangle(
                cx, cy, color,
                cx + rad * std::cos(a), cy + rad * std::sin(a), color,
                cx + rad * std::cos(b), cy + rad * std::sin(b), color,
                0
            );
        }
    }
}

inline void draw_rounded_rect_outline(float x, float y, float w, float h, float rad, unsigned color, float thickness = 1.0f) {
    if (w <= 0.0f || h <= 0.0f) return;
    rad = std::max(0.0f, std::min(rad, std::min(w, h) * 0.5f));
    if (w > 2.0f * rad) {
        C2D_DrawLine(x + rad, y, color, x + w - rad, y, color, thickness, 0);
        C2D_DrawLine(x + rad, y + h, color, x + w - rad, y + h, color, thickness, 0);
    }
    if (h > 2.0f * rad) {
        C2D_DrawLine(x, y + rad, color, x, y + h - rad, color, thickness, 0);
        C2D_DrawLine(x + w, y + rad, color, x + w, y + h - rad, color, thickness, 0);
    }
    if (rad <= 0.0f) return;
    constexpr float half_pi = 1.57079632679f;
    for (unsigned corner = 0; corner < 4; ++corner) {
        const float cx = (corner == 0 || corner == 3) ? (x + rad) : (x + w - rad);
        const float cy = (corner < 2) ? (y + rad) : (y + h - rad);
        const float begin = float(corner + 2) * half_pi;
        for (unsigned s = 0; s < 6; ++s) {
            const float a = begin + float(s) * half_pi / 6.0f;
            const float b = begin + float(s + 1) * half_pi / 6.0f;
            C2D_DrawLine(
                cx + rad * std::cos(a), cy + rad * std::sin(a), color,
                cx + rad * std::cos(b), cy + rad * std::sin(b), color,
                thickness, 0
            );
        }
    }
}

inline void draw_pause_panel_rounded(UiRect r, float rad = 8.0f) {
    draw_rounded_rect_fill(r, rad, C2D_Color32(14, 18, 56, 205));
}

inline void draw_pause_label(C2D_TextBuf text_buf, const char* label, UiRect r, float font_size, bool highlighted, bool enabled = true) {
    if (!label || !label[0]) return;
    const unsigned white = C2D_Color32(242, 245, 255, 255);
    const unsigned yellow = C2D_Color32(236, 222, 86, 255);
    const unsigned dim = C2D_Color32(94, 104, 152, 255);
    C2D_Text full{};
    C2D_TextParse(&full, text_buf, label);
    C2D_TextOptimize(&full);
    float tw = 0.0f, th = 0.0f;
    C2D_TextGetDimensions(&full, font_size, font_size, &tw, &th);
    const float tx = std::floor(r.x + (r.w - tw) * 0.5f);
    const float ty = std::floor(r.y + (r.h - th) * 0.5f + 1.0f);
    if (!enabled) {
        C2D_DrawText(&full, C2D_WithColor, tx, ty, 0, font_size, font_size, dim);
        return;
    }
    if (highlighted) {
        C2D_DrawText(&full, C2D_WithColor, tx, ty, 0, font_size, font_size, white);
        return;
    }
    const char* b_pos = std::strstr(label, "(B)");
    if (b_pos) {
        const size_t prefix_len = size_t(b_pos - label) + 1;
        char prefix[64]{};
        const size_t copy_len = std::min(prefix_len, sizeof(prefix) - 1);
        std::memcpy(prefix, label, copy_len);
        const char* hot_suf = b_pos + 1; // "B)"
        const char* suf = b_pos + 2;     // ")"

        C2D_Text t_pref{}, t_hot_suf{}, t_b{}, t_suf{};
        C2D_TextParse(&t_pref, text_buf, prefix);
        C2D_TextOptimize(&t_pref);
        C2D_TextParse(&t_hot_suf, text_buf, hot_suf);
        C2D_TextOptimize(&t_hot_suf);
        C2D_TextParse(&t_b, text_buf, "B");
        C2D_TextOptimize(&t_b);
        float w_hot_suf = 0.0f, h_hot_suf = 0.0f, w_suf = 0.0f, h_suf = 0.0f;
        C2D_TextGetDimensions(&t_hot_suf, font_size, font_size, &w_hot_suf, &h_hot_suf);
        if (suf[0]) {
            C2D_TextParse(&t_suf, text_buf, suf);
            C2D_TextOptimize(&t_suf);
            C2D_TextGetDimensions(&t_suf, font_size, font_size, &w_suf, &h_suf);
        }
        C2D_DrawText(&t_pref, C2D_WithColor, tx, ty, 0, font_size, font_size, yellow);
        C2D_DrawText(&t_b, C2D_WithColor, std::floor(tx + (tw - w_hot_suf)), ty, 0, font_size, font_size, white);
        if (suf[0]) C2D_DrawText(&t_suf, C2D_WithColor, std::floor(tx + (tw - w_suf)), ty, 0, font_size, font_size, yellow);
        return;
    }
    const size_t first_len = sc_first_utf8_len(label);
    if (first_len == 0 || !label[first_len]) {
        C2D_DrawText(&full, C2D_WithColor, tx, ty, 0, font_size, font_size, white);
        return;
    }
    char first[5]{};
    std::memcpy(first, label, first_len);
    C2D_Text t0{}, t1{};
    C2D_TextParse(&t0, text_buf, first);
    C2D_TextOptimize(&t0);
    C2D_TextParse(&t1, text_buf, label + first_len);
    C2D_TextOptimize(&t1);
    float w1 = 0.0f, h1 = 0.0f;
    C2D_TextGetDimensions(&t1, font_size, font_size, &w1, &h1);
    C2D_DrawText(&t0, C2D_WithColor, tx, ty, 0, font_size, font_size, white);
    C2D_DrawText(&t1, C2D_WithColor, std::floor(tx + (tw - w1)), ty, 0, font_size, font_size, yellow);
}

inline void draw_pause_button(C2D_TextBuf text_buf, UiRect r, const char* label, float font_size, bool highlighted, bool enabled = true) {
    draw_rounded_rect_fill(r, 2.0f, C2D_Color32(10, 12, 40, 210));
    const unsigned outer_col = !enabled ? C2D_Color32(36, 48, 118, 150) : highlighted ? C2D_Color32(82, 126, 255, 255) : C2D_Color32(44, 72, 208, 220);
    const unsigned inner_col = !enabled ? C2D_Color32(28, 38, 96, 130) : highlighted ? C2D_Color32(58, 94, 232, 245) : C2D_Color32(32, 54, 174, 200);
    draw_rounded_rect_outline(float(r.x) + 0.5f, float(r.y) + 0.5f, float(r.w) - 1.0f, float(r.h) - 1.0f, 2.0f, outer_col, 1.0f);
    const float r_in = std::min(5.5f, float(r.h - 5) * 0.44f);
    draw_rounded_rect_outline(float(r.x) + 2.5f, float(r.y) + 2.5f, float(r.w) - 5.0f, float(r.h) - 5.0f, r_in, inner_col, 1.0f);
    if (label && label[0]) draw_pause_label(text_buf, label, r, font_size, highlighted, enabled);
}

}

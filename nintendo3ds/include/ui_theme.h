#pragma once
#include "frontend.h"
#include <algorithm>
#include <cmath>
#include <citro2d.h>

namespace port3ds {

struct UiPt {
    float x, y;
};

inline unsigned ui_lerp_color(unsigned a, unsigned b, float t) {
    t = std::max(0.0f, std::min(1.0f, t));
    auto mix = [&](unsigned shift) -> unsigned {
        const float va = float((a >> shift) & 0xffu);
        const float vb = float((b >> shift) & 0xffu);
        return unsigned(va + (vb - va) * t + 0.5f) & 0xffu;
    };
    return C2D_Color32(mix(0), mix(8), mix(16), mix(24));
}

inline void ui_quad(UiPt a, unsigned ca, UiPt b, unsigned cb, UiPt c, unsigned cc, UiPt d, unsigned cd) {
    C2D_DrawTriangle(a.x, a.y, ca, b.x, b.y, cb, c.x, c.y, cc, 0);
    C2D_DrawTriangle(a.x, a.y, ca, c.x, c.y, cc, d.x, d.y, cd, 0);
}

inline void ui_ring(const UiPt* outer, const UiPt* inner, unsigned n, unsigned c_outer, unsigned c_inner) {
    for (unsigned i = 0; i < n; ++i) {
        const unsigned j = (i + 1) % n;
        ui_quad(outer[i], c_outer, outer[j], c_outer, inner[j], c_inner, inner[i], c_inner);
    }
}

inline void ui_chamfer_poly(float x0, float y0, float x1, float y1, float tl, float tr, float br, float bl, float inset, UiPt out[8]) {
    const float lx = x0 + inset, rx = x1 - inset;
    const float ty = y0 + inset, by = y1 - inset;
    const float k = inset * 0.58578644f;
    const float ctl = std::max(0.5f, tl - k), ctr = std::max(0.5f, tr - k);
    const float cbr = std::max(0.5f, br - k), cbl = std::max(0.5f, bl - k);
    out[0] = {lx + ctl, ty};
    out[1] = {rx - ctr, ty};
    out[2] = {rx, ty + ctr};
    out[3] = {rx, by - cbr};
    out[4] = {rx - cbr, by};
    out[5] = {lx + cbl, by};
    out[6] = {lx, by - cbl};
    out[7] = {lx, ty + ctl};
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

inline void draw_scifi_button(C2D_TextBuf text_buf, UiRect r, const char* label, float font_size, bool highlighted, float time_sec = 0.0f) {
    const float x0 = std::floor(float(r.x)), y0 = std::floor(float(r.y));
    const float w = std::floor(float(r.w)), h = std::floor(float(r.h));
    const float x1 = x0 + w, y1 = y0 + h;
    const float c = 3.0f;
    const float pulse = 0.5f + 0.5f * std::sin(time_sec * 4.0f);

    UiPt p0[8], p1[8], p2[8], p3[8], pglow[8];
    ui_chamfer_poly(x0, y0, x1, y1, c, c, c, c, 0.0f, p0);
    ui_chamfer_poly(x0, y0, x1, y1, c, c, c, c, 1.0f, p1);
    ui_chamfer_poly(x0, y0, x1, y1, c, c, c, c, 2.0f, p2);
    ui_chamfer_poly(x0, y0, x1, y1, c, c, c, c, 3.0f, p3);

    if (highlighted) {
        ui_chamfer_poly(x0, y0, x1, y1, c, c, c, c, -3.0f, pglow);
        const unsigned glow_edge = C2D_Color32(210, 46, 40, 0);
        const unsigned glow_core = C2D_Color32(210, 46, 40, 46 + unsigned(18 * pulse));
        ui_ring(pglow, p0, 8, glow_edge, glow_core);
    }

    // Smooth hardware-interpolated red-tinted interior fill inside inset 3.0f.
    const unsigned col_top = highlighted ? C2D_Color32(46, 10, 10, 252) : C2D_Color32(16, 6, 7, 250);
    const unsigned col_bot = highlighted
        ? C2D_Color32(148 + unsigned(24 * pulse), 24, 22, 252)
        : C2D_Color32(44, 11, 11, 250);
    const float fy0 = y0 + 3.0f, fy1 = y1 - 3.0f, span = std::max(1.0f, fy1 - fy0);
    auto y_col = [&](float y) { return ui_lerp_color(col_top, col_bot, (y - fy0) / span); };

    const float y_top_cut = p3[2].y, y_bot_cut = p3[3].y;
    const float lx = p3[6].x, rx = p3[2].x;
    ui_quad(p3[0], y_col(fy0), p3[1], y_col(fy0), p3[2], y_col(y_top_cut), p3[7], y_col(y_top_cut));
    if (y_bot_cut > y_top_cut)
        C2D_DrawRectangle(lx, y_top_cut, 0, rx - lx, y_bot_cut - y_top_cut, y_col(y_top_cut), y_col(y_top_cut), y_col(y_bot_cut), y_col(y_bot_cut));
    ui_quad(p3[6], y_col(y_bot_cut), p3[3], y_col(y_bot_cut), p3[4], y_col(fy1), p3[5], y_col(fy1));

    // Crisp 1px bright red bottom catchlight when highlighted.
    if (highlighted) {
        const unsigned sheen = C2D_Color32(255, 116, 98, 175);
        C2D_DrawRectSolid(p3[5].x, y1 - 4.0f, 0, std::max(1.0f, p3[4].x - p3[5].x), 1.0f, sheen);
    }

    // Crisp 2px metallic grey outer bezel + 1px red inner border.
    const unsigned grey_outer = highlighted ? C2D_Color32(118, 126, 138, 255) : C2D_Color32(72, 78, 88, 255);
    const unsigned grey_inner = highlighted ? C2D_Color32(168, 176, 188, 255) : C2D_Color32(116, 124, 136, 255);
    const unsigned red_border = highlighted
        ? C2D_Color32(240 + unsigned(15 * pulse), 54 + unsigned(12 * pulse), 44, 255)
        : C2D_Color32(184, 32, 28, 255);
    ui_ring(p0, p1, 8, grey_outer, grey_outer);
    ui_ring(p1, p2, 8, grey_inner, grey_inner);
    ui_ring(p2, p3, 8, red_border, red_border);

    // Label text in classic StarCraft green.
    const unsigned text_col = highlighted
        ? C2D_Color32(204, 255, 156, 255)
        : C2D_Color32(104, 206, 72, 255);
    C2D_Text t;
    C2D_TextParse(&t, text_buf, label);
    C2D_TextOptimize(&t);
    float tw = 0.0f, th = 0.0f;
    C2D_TextGetDimensions(&t, font_size, font_size, &tw, &th);
    const float tx = std::floor(x0 + (w - tw) * 0.5f);
    const float ty = std::floor(y0 + (h - th) * 0.5f + 1.0f);
    C2D_DrawText(&t, C2D_WithColor, tx, ty, 0, font_size, font_size, text_col);
}

inline void draw_pincer_bar(int y_center, int gap_left, int gap_right, bool top_bar) {
    const unsigned main_grey = C2D_Color32(142, 154, 166, 245);
    const unsigned cap_grey = C2D_Color32(180, 192, 204, 255);
    const unsigned sub_grey = C2D_Color32(70, 80, 90, 220);
    const float dir = top_bar ? 1.0f : -1.0f;
    const float yc = std::floor(float(y_center));
    const float y_outer = yc - dir * 5.0f;
    const float y_sub = yc + dir * 3.0f;

    auto draw_arm = [&](float start_x, float outer_x, float sign) {
        const float sx = std::floor(start_x);
        const float elbow1 = sx + sign * 8.0f;
        const float elbow2 = elbow1 + sign * 5.0f;
        if (sign < 0 ? (elbow2 > outer_x) : (elbow2 < outer_x)) {
            const float x_a = std::min(sx, elbow1), w_a = std::abs(elbow1 - sx);
            const float x_b = std::min(elbow2, outer_x), w_b = std::abs(outer_x - elbow2);
            C2D_DrawRectSolid(x_a, yc, 0, w_a, 1.0f, main_grey);
            ui_quad(
                {elbow1, yc}, main_grey,
                {elbow1, yc + 1.0f}, main_grey,
                {elbow2, y_outer + 1.0f}, main_grey,
                {elbow2, y_outer}, main_grey
            );
            C2D_DrawRectSolid(x_b, y_outer, 0, w_b, 1.0f, main_grey);
            const float sx2 = sx + sign * 2.0f, ex1 = elbow1 + sign * 1.0f, ex2 = elbow2 + sign * 3.0f, end2 = outer_x - sign * 8.0f;
            C2D_DrawRectSolid(std::min(sx2, ex1), y_sub, 0, std::abs(ex1 - sx2), 1.0f, sub_grey);
            ui_quad(
                {ex1, y_sub}, sub_grey,
                {ex1, y_sub + 1.0f}, sub_grey,
                {ex2, yc + 1.0f}, sub_grey,
                {ex2, yc}, sub_grey
            );
            C2D_DrawRectSolid(std::min(ex2, end2), yc, 0, std::abs(end2 - ex2), 1.0f, sub_grey);
            C2D_DrawRectSolid(outer_x - (sign < 0 ? 0.0f : 3.0f), y_outer - 1.0f, 0, 3.0f, 3.0f, cap_grey);
        }
    };
    draw_arm(float(gap_left - 6), 8.0f, -1.0f);
    draw_arm(float(gap_right + 6), 312.0f, 1.0f);
}

inline void draw_scifi_dialog(UiRect r, float time_sec = 0.0f) {
    (void)time_sec;
    const float x0 = std::floor(float(r.x)), y0 = std::floor(float(r.y));
    const float w = std::floor(float(r.w)), h = std::floor(float(r.h));
    const float x1 = x0 + w, y1 = y0 + h;
    const float c = 6.0f;

    UiPt p0[8], p1[8], p2[8], p3[8], pglow[8];
    ui_chamfer_poly(x0, y0, x1, y1, c, c, c, c, 0.0f, p0);
    ui_chamfer_poly(x0, y0, x1, y1, c, c, c, c, 1.0f, p1);
    ui_chamfer_poly(x0, y0, x1, y1, c, c, c, c, 2.0f, p2);
    ui_chamfer_poly(x0, y0, x1, y1, c, c, c, c, 3.0f, p3);
    ui_chamfer_poly(x0, y0, x1, y1, c, c, c, c, -4.0f, pglow);

    // Subtle soft grey outer glow ring.
    const unsigned glow_edge = C2D_Color32(130, 138, 150, 0);
    const unsigned glow_core = C2D_Color32(130, 138, 150, 52);
    ui_ring(pglow, p0, 8, glow_edge, glow_core);

    // Clean dark interior fill inside inset 3.0f.
    const unsigned fill_top = C2D_Color32(8, 8, 10, 248);
    const unsigned fill_bot = C2D_Color32(20, 9, 10, 248);
    const float fy0 = y0 + 3.0f, fy1 = y1 - 3.0f, span = std::max(1.0f, fy1 - fy0);
    auto dcol = [&](float y) { return ui_lerp_color(fill_top, fill_bot, (y - fy0) / span); };

    const float y_top_cut = p3[2].y, y_bot_cut = p3[3].y;
    const float lx = p3[6].x, rx = p3[2].x;
    ui_quad(p3[0], dcol(fy0), p3[1], dcol(fy0), p3[2], dcol(y_top_cut), p3[7], dcol(y_top_cut));
    if (y_bot_cut > y_top_cut)
        C2D_DrawRectangle(lx, y_top_cut, 0, rx - lx, y_bot_cut - y_top_cut, dcol(y_top_cut), dcol(y_top_cut), dcol(y_bot_cut), dcol(y_bot_cut));
    ui_quad(p3[6], dcol(y_bot_cut), p3[3], dcol(y_bot_cut), p3[4], dcol(fy1), p3[5], dcol(fy1));

    // Crisp 2px metallic grey outer bezel + 1px red inner border.
    ui_ring(p0, p1, 8, C2D_Color32(86, 94, 106, 255), C2D_Color32(86, 94, 106, 255));
    ui_ring(p1, p2, 8, C2D_Color32(136, 146, 160, 255), C2D_Color32(136, 146, 160, 255));
    ui_ring(p2, p3, 8, C2D_Color32(204, 38, 34, 255), C2D_Color32(204, 38, 34, 255));

    // Subtle 1px grey header divider.
    C2D_DrawRectSolid(x0 + 16.0f, y0 + 27.0f, 0, w - 32.0f, 1.0f, C2D_Color32(96, 104, 114, 150));
}

inline void draw_scroll_chevron(float cx, float cy, bool right, float time_sec = 0.0f) {
    const float dir = right ? 1.0f : -1.0f;
    const float breathe = std::floor(std::sin(time_sec * 4.2f) * 2.0f) * dir;
    const float px = std::floor(cx) + breathe;
    const float py = std::floor(cy);

    auto draw_arm = [&](float x_tip, float thickness, unsigned col) {
        const UiPt t_out{x_tip - dir * 6.0f, py - 11.0f};
        const UiPt m_out{x_tip + dir * 4.0f, py};
        const UiPt b_out{x_tip - dir * 6.0f, py + 11.0f};
        const UiPt t_in{t_out.x - dir * thickness, py - 11.0f};
        const UiPt m_in{m_out.x - dir * thickness, py};
        const UiPt b_in{b_out.x - dir * thickness, py + 11.0f};
        ui_quad(t_in, col, t_out, col, m_out, col, m_in, col);
        ui_quad(m_in, col, m_out, col, b_out, col, b_in, col);
    };

    draw_arm(px + dir * 0.5f, 4.5f, C2D_Color32(120, 128, 138, 120));
    draw_arm(px, 2.2f, C2D_Color32(236, 56, 48, 255));
}

}

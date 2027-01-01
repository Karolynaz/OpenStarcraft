// Small anti-aliased vector drawing for the menus: lines, filled polygons,
// ellipse rings and glows on an ARGB buffer of any size, so layouts can be
// laid out for any width instead of being baked into pictures.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>
#include "sharp.h"

namespace pc {

struct Pt { float x, y; };

inline uint32_t rgb(int r, int g, int b) { return 0xff000000u | uint32_t(r & 255) << 16 | uint32_t(g & 255) << 8 | uint32_t(b & 255); }
inline uint32_t mix(uint32_t a, uint32_t b, float t) {
	t = std::max(0.f, std::min(1.f, t));
	auto ch = [&](int s) { return uint32_t(float(a >> s & 255) * (1 - t) + float(b >> s & 255) * t + 0.5f) << s; };
	return 0xff000000u | ch(16) | ch(8) | ch(0);
}
inline uint32_t scale_rgb(uint32_t c, float k) {
	auto ch = [&](int s) { return uint32_t(std::min(255.f, float(c >> s & 255) * k)) << s; };
	return 0xff000000u | ch(16) | ch(8) | ch(0);
}

struct Canvas {
	uint32_t* px; int w, h;
	void blend(int x, int y, uint32_t c, float a) {
		if (x < 0 || y < 0 || x >= w || y >= h || a <= 0) return;
		a = std::min(1.f, a);
		uint32_t& p = px[y * w + x];
		const uint32_t before = p;
		p = Sharp::mix(p, c, a);
		if (sharp().cover && sharp().on(w, h)) sharp().draw(sharp().store(px), y * w + x, before, p, c, a);
	}
	// Additive light, for glows.
	void add(int x, int y, uint32_t c, float a) {
		if (x < 0 || y < 0 || x >= w || y >= h || a <= 0) return;
		uint32_t& p = px[y * w + x];
		auto ch = [&](int s) { return std::min(255u, (p >> s & 255) + uint32_t(float(c >> s & 255) * a)) << s; };
		p = 0xff000000u | ch(16) | ch(8) | ch(0);
	}
	void clear(uint32_t c) { std::fill(px, px + w * h, c); }
	void fill_rect(int x0, int y0, int x1, int y1, uint32_t c, float a = 1) {
		for (int y = std::max(0, y0); y < std::min(h, y1); ++y) for (int x = std::max(0, x0); x < std::min(w, x1); ++x) blend(x, y, c, a);
	}
	// Anti-aliased line of the given width (round caps).
	void line(float x0, float y0, float x1, float y1, uint32_t c, float width = 1, float a = 1, bool additive = false) {
		line_if(x0,y0,x1,y1,c,width,a,additive,[](int,int){return true;});
	}
	template<class Mask>
	void line_if(float x0,float y0,float x1,float y1,uint32_t c,float width,float a,bool additive,Mask visible) {
		const float r = width / 2 + 1;
		const int bx0 = int(std::floor(std::min(x0, x1) - r)), bx1 = int(std::ceil(std::max(x0, x1) + r));
		const int by0 = int(std::floor(std::min(y0, y1) - r)), by1 = int(std::ceil(std::max(y0, y1) + r));
		const float dx = x1 - x0, dy = y1 - y0, len2 = std::max(1e-6f, dx * dx + dy * dy);
		for (int y = std::max(0, by0); y <= std::min(h - 1, by1); ++y) for (int x = std::max(0, bx0); x <= std::min(w - 1, bx1); ++x) {
			auto distance = [&](float px_, float py_) {
				const float t = std::max(0.f, std::min(1.f, ((px_ - x0) * dx + (py_ - y0) * dy) / len2));
				const float ex = px_ - (x0 + t * dx), ey = py_ - (y0 + t * dy);
				return std::sqrt(ex * ex + ey * ey);
			};
			float cov = std::max(0.f, std::min(1.f, width / 2 + 0.5f - distance(x + 0.5f, y + 0.5f)));
			auto& s = sharp();
			if (!additive && s.on(w, h)) {
				float fine[16], any = 0;
				for (int n = 0; n < s.k * s.k; ++n)
					any = std::max(any, fine[n] = std::max(0.f, std::min(1.f, (width / 2 - distance(x + (n % s.k + .5f) / s.k, y + (n / s.k + .5f) / s.k)) * s.k + .5f)));
				if (any <= 0 && cov <= 0) continue;
				if (!visible(x, y)) continue;
				s.cover = fine; s.whole = cov = std::max(cov, 1 / 255.f);
				blend(x, y, c, cov * a);
				s.cover = nullptr;
				continue;
			}
			if (cov > 0 && visible(x,y)) additive ? add(x, y, c, cov * a) : blend(x, y, c, cov * a);
		}
	}
	void polyline(const std::vector<Pt>& p, uint32_t c, float width = 1, float a = 1, bool closed = false) {
		for (size_t i = 0; i + 1 < p.size(); ++i) line(p[i].x, p[i].y, p[i + 1].x, p[i + 1].y, c, width, a);
		if (closed && p.size() > 2) line(p.back().x, p.back().y, p[0].x, p[0].y, c, width, a);
	}
	// Filled polygon (even-odd, 4 sub-rows per pixel); colour by row.
	void fill_poly(const std::vector<Pt>& p, const std::function<uint32_t(int)>& color, float a = 1) {
		if (p.size() < 3) return;
		float miny = p[0].y, maxy = p[0].y;
		for (auto& q : p) { miny = std::min(miny, q.y); maxy = std::max(maxy, q.y); }
		std::vector<float> cover(static_cast<size_t>(w), 0.f);
		for (int y = std::max(0, int(std::floor(miny))); y <= std::min(h - 1, int(std::ceil(maxy))); ++y) {
			std::fill(cover.begin(), cover.end(), 0.f);
			int lo = w, hi = -1;
			for (int s = 0; s < 4; ++s) {
				const float sy = y + (s + 0.5f) / 4;
				std::vector<float> xs;
				for (size_t i = 0; i < p.size(); ++i) {
					const Pt& a0 = p[i]; const Pt& a1 = p[(i + 1) % p.size()];
					if ((a0.y <= sy) != (a1.y <= sy)) xs.push_back(a0.x + (sy - a0.y) / (a1.y - a0.y) * (a1.x - a0.x));
				}
				std::sort(xs.begin(), xs.end());
				for (size_t k = 0; k + 1 < xs.size(); k += 2) {
					const float l = std::max(0.f, xs[k]), r = std::min(float(w), xs[k + 1]);
					for (int x = int(l); x < int(std::ceil(r)) && x < w; ++x) {
						const float c0 = std::max(l, float(x)), c1 = std::min(r, float(x + 1));
						if (c1 > c0) { cover[size_t(x)] += (c1 - c0) / 4; lo = std::min(lo, x); hi = std::max(hi, x); }
					}
				}
			}
			const uint32_t c = color(y);
			for (int x = lo; x <= hi; ++x) if (cover[size_t(x)] > 0) blend(x, y, c, cover[size_t(x)] * a);
		}
	}
	void fill_poly(const std::vector<Pt>& p, uint32_t c, float a = 1) { fill_poly(p, [c](int) { return c; }, a); }
	// Ellipse ring centred on (cx, cy); `keep(angle)` (radians, 0 = right,
	// clockwise on screen) can cut it into segments.
	void ring(float cx, float cy, float rx, float ry, float width, uint32_t c, float a = 1, const std::function<bool(float)>& keep = {}, bool additive = false) {
		const float pad = width + 2;
		for (int y = std::max(0, int(cy - ry - pad)); y <= std::min(h - 1, int(cy + ry + pad)); ++y)
			for (int x = std::max(0, int(cx - rx - pad)); x <= std::min(w - 1, int(cx + rx + pad)); ++x) {
				const float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
				const float r = std::sqrt(dx * dx / (rx * rx) + dy * dy / (ry * ry));
				if (r < 1e-4f) continue;
				const float gx = dx / (rx * rx) / r, gy = dy / (ry * ry) / r;
				const float d = (r - 1) / std::max(1e-5f, std::sqrt(gx * gx + gy * gy));
				const float cov = std::max(0.f, std::min(1.f, width / 2 + 0.5f - std::abs(d)));
				if (cov <= 0) continue;
				if (keep && !keep(std::atan2(dy * rx / ry, dx))) continue;
				additive ? add(x, y, c, cov * a) : blend(x, y, c, cov * a);
			}
	}
	// Soft light around a polygon outline: several widening faint strokes.
	void glow(const std::vector<Pt>& p, uint32_t c, float strength = 1, float spread = 8) {
		for (int i = int(spread); i >= 1; i -= 2) polyline(p, c, float(i) * 2, strength * 0.05f, true);
	}
};

// A rectangle with two opposite corners cut off (top-left, bottom-right),
// the shape of the menu buttons.
inline std::vector<Pt> chamfer_rect(float x0, float y0, float x1, float y1, float cut) {
	return {{x0 + cut, y0}, {x1, y0}, {x1, y1 - cut}, {x1 - cut, y1}, {x0, y1}, {x0, y0 + cut}};
}

}

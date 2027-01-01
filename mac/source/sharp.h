// Text, lines and panels at the resolution of the display. The interface is
// laid out and drawn in 480 lines as before; next to each drawn pixel this
// keeps the same spot in k x k finer ones. A spot counts only while the pixel
// still has the value that was drawn with it, so anything painted over it later
// (the pointer, a shade, another panel) simply shows in the coarse picture.
#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace pc {
struct SharpStore {
	int k = 1;
	std::vector<uint32_t> fine, after;
	std::vector<uint8_t> used;
	void begin(size_t pixels, int scale) {
		if (k != scale || after.size() != pixels) { k = scale; fine.assign(pixels * k * k, 0); after.assign(pixels, 0); used.assign(pixels, 0); }
		else std::fill(used.begin(), used.end(), 0);
	}
	uint32_t* spot(int i) { return &fine[size_t(i) * k * k]; }
	// The finer pixels to draw over the value `before`.
	uint32_t* open(int i, uint32_t before) {
		auto* p = spot(i);
		if (!used[i] || after[i] != before) { std::fill(p, p + k * k, before); used[i] = 1; }
		return p;
	}
	bool valid(int i, uint32_t value) const { return used[i] && after[i] == value; }
	void move_up(int rows, int w, int h) {
		const size_t by = size_t(rows) * w, n = size_t(h) * w;
		if (!rows || used.size() != n) return;
		std::move(used.begin() + by, used.end(), used.begin()); std::fill(used.end() - by, used.end(), 0);
		std::move(after.begin() + by, after.end(), after.begin());
		std::move(fine.begin() + by * k * k, fine.end(), fine.begin());
	}
};
struct Sharp {
	int k = 1, w = 0, h = 0;
	uint32_t* base = nullptr;      // the picture that goes to the screen
	SharpStore screen, layer;      // that picture, and panels drawn apart before they are laid on it
	const float* cover = nullptr;  // k x k coverage of the pixel being drawn
	float whole = 1;               // the coverage the coarse pixel gets
	void begin(uint32_t* out, int width, int height) {
		base = out; w = width; h = height; cover = nullptr;
		if (k > 1) { screen.begin(size_t(w) * h, k); layer.begin(size_t(w) * h, k); }
	}
	bool on(int width, int height) const { return k > 1 && width == w && height == h; }
	SharpStore& store(const uint32_t* px) { return px == base ? screen : layer; }
	static uint32_t mix(uint32_t p, uint32_t c, float a) {
		if (a <= 0) return p;
		a = std::min(1.f, a);
		auto ch = [&](int s) { return uint32_t(float(p >> s & 255) * (1 - a) + float(c >> s & 255) * a + .5f) << s; };
		return 0xff000000u | ch(16) | ch(8) | ch(0);
	}
	void draw(SharpStore& s, int i, uint32_t before, uint32_t after, uint32_t color, float alpha) {
		auto* p = s.open(i, before);
		const float fade = alpha / whole;
		for (int n = 0; n < k * k; ++n) p[n] = mix(p[n], color, cover[n] * fade);
		s.after[i] = after;
	}
};
inline Sharp& sharp() { static Sharp s; return s; }

// A panel picture in k times the resolution; `detail` marks the pixels where
// that shows anything the coarse picture does not.
struct FineArt {
	int k = 0;
	std::vector<uint32_t> px;     // spot by spot
	std::vector<uint8_t> detail;
};
// Premultiplied source over an opaque or layered pixel.
inline uint32_t over(uint32_t dst, uint32_t src) {
	if (!src) return dst;
	const unsigned a = 255 - (src >> 24);
	uint32_t c = src | 0xff000000u;
	for (int s = 0; s < 24; s += 8) c += (((dst >> s) & 255) * a / 255) << s;
	return c;
}
}

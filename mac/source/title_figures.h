// Episode figurines for the title menu: the original animated race figures
// of the campaign screens (SMK videos on the player's discs). They come from
// ui/figures.bin, made at full size by tools/export_figures.py; without it the
// smaller 3DS copies in ui/animations.bin are used. Each figure is scaled so
// all six stand the same height.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <zlib.h>

namespace pc {

struct TitleFigures {
	struct Anim {
		std::string name;
		int w = 0, h = 0, fps = 8;
		std::vector<std::vector<uint8_t>> frames; // zlib RGBA, or raw RGBA5551
		bool packed = true;
		int top = -1, bottom = 0, left = 0, right = 0; // drawn area over all frames
		int decoded = -1; std::vector<uint32_t> px;    // last decoded frame (ARGB)
	};
	std::vector<Anim> anims;
	bool tried = false;

	static std::string figure_name(unsigned episode, bool on) {
		static const char* n[6] = {"v0_Terr", "v0_Zerg", "v0_Prot", "v1_Prot", "v1_Terr", "v1_Zerg"};
		return std::string(n[episode % 6]) + (on ? "On" : "");
	}
	static uint32_t u32(const uint8_t* p) { return uint32_t(p[0] | p[1] << 8 | p[2] << 16 | uint32_t(p[3]) << 24); }
	static bool read_file(const std::string& path, std::vector<uint8_t>& out) {
		FILE* f = std::fopen(path.c_str(), "rb");
		if (!f) return false;
		std::fseek(f, 0, SEEK_END); const long n = std::ftell(f); std::fseek(f, 0, SEEK_SET);
		out.resize(n > 0 ? size_t(n) : 0);
		const bool ok = n > 0 && std::fread(out.data(), 1, out.size(), f) == out.size();
		std::fclose(f);
		return ok;
	}
	bool load_full(const std::string& path) {
		std::vector<uint8_t> d;
		if (!read_file(path, d) || d.size() < 12 || std::memcmp(d.data(), "OBFIG001", 8)) return false;
		const uint32_t n = u32(&d[8]);
		if (!n || n > 64 || d.size() < 12 + size_t(n) * 48) return false;
		size_t at = 12 + size_t(n) * 48;
		std::vector<Anim> out(n);
		for (uint32_t i = 0; i < n; ++i) {
			const uint8_t* e = &d[12 + i * 48];
			auto& a = out[i];
			a.name.assign(reinterpret_cast<const char*>(e), strnlen(reinterpret_cast<const char*>(e), 32));
			a.w = int(u32(e + 32)); a.h = int(u32(e + 36)); a.fps = int(std::max(1u, u32(e + 44)));
			const uint32_t count = u32(e + 40);
			if (a.w <= 0 || a.h <= 0 || a.w > 1024 || a.h > 1024 || !count || count > 1000) return false;
			a.frames.resize(count);
		}
		for (auto& a : out) for (auto& fr : a.frames) {
			if (at + 4 > d.size()) return false;
			const uint32_t size = u32(&d[at]); at += 4;
			if (size > d.size() - at) return false;
			fr.assign(d.begin() + long(at), d.begin() + long(at + size)); at += size;
		}
		anims = std::move(out);
		return true;
	}
	bool load_3ds(const std::string& path, bool disk_only = false) {
		std::vector<uint8_t> d;
		if (!read_file(path, d) || d.size() < 12 || std::memcmp(d.data(), "OB3AN001", 8)) return false;
		const uint32_t n = u32(&d[8]);
		if (!n || n > 32 || d.size() < 12 + size_t(n) * 56) return false;
		std::vector<Anim> out;
		for (uint32_t i = 0; i < n; ++i) {
			const uint8_t* e = &d[12 + i * 56];
			Anim a;
			a.name.assign(reinterpret_cast<const char*>(e), strnlen(reinterpret_cast<const char*>(e), 40));
			if (disk_only && a.name != "disk") continue;
			a.w = int(u32(e + 40)); a.h = int(u32(e + 44)); a.packed = false;
			const uint32_t count = u32(e + 48), offset = u32(e + 52);
			const size_t bytes = size_t(a.w) * a.h * 2;
			if (!count || count > 256 || offset + bytes * count > d.size()) return false;
			for (uint32_t f = 0; f < count; ++f) a.frames.emplace_back(d.begin() + long(offset + f * bytes), d.begin() + long(offset + (f + 1) * bytes));
			out.push_back(std::move(a));
		}
		for (auto& a : out) anims.push_back(std::move(a));
		return true;
	}
	void init(const std::string& root) {
		if (tried) return;
		tried = true;
		const bool full = load_full(root + "/ui/figures.bin");
		load_3ds(root + "/ui/animations.bin", full);
	}
	Anim* find(const std::string& name) {
		for (auto& a : anims) if (a.name == name) return &a;
		return nullptr;
	}
	// Decode frame `f` into a.px (0 = clear).
	bool decode(Anim& a, int f) {
		f = int(unsigned(f) % a.frames.size());
		if (a.decoded == f) return true;
		const size_t n = size_t(a.w) * a.h;
		a.px.assign(n, 0);
		const auto& src = a.frames[size_t(f)];
		if (a.packed) {
			std::vector<uint8_t> rgba(n * 4);
			uLongf len = uLongf(rgba.size());
			if (uncompress(rgba.data(), &len, src.data(), uLong(src.size())) != Z_OK || len != rgba.size()) return false;
			for (size_t i = 0; i < n; ++i) if (rgba[i * 4 + 3]) a.px[i] = 0xff000000u | uint32_t(rgba[i * 4]) << 16 | uint32_t(rgba[i * 4 + 1]) << 8 | rgba[i * 4 + 2];
		} else {
			for (size_t i = 0; i < n; ++i) {
				const uint16_t p = uint16_t(src[i * 2] | src[i * 2 + 1] << 8);
				if (p & 1) a.px[i] = 0xff000000u | ((p >> 11 & 31) * 255 / 31) << 16 | ((p >> 6 & 31) * 255 / 31) << 8 | ((p >> 1 & 31) * 255 / 31);
			}
		}
		a.decoded = f;
		return true;
	}
	void measure(Anim& a) {
		if (a.top >= 0) return;
		int top = a.h, bottom = 0, left = a.w, right = 0;
		for (size_t f = 0; f < a.frames.size(); ++f) {
			if (!decode(a, int(f))) continue;
			for (int y = 0; y < a.h; ++y) for (int x = 0; x < a.w; ++x) if (a.px[size_t(y) * a.w + x]) {
				top = std::min(top, y); bottom = std::max(bottom, y + 1); left = std::min(left, x); right = std::max(right, x + 1);
			}
		}
		if (bottom <= top) { top = 0; bottom = a.h; left = 0; right = a.w; }
		a.top = top; a.bottom = bottom; a.left = left; a.right = right;
	}
	// Draw `episode`'s figure (and its hover cycle) standing on (cx, foot),
	// `height` pixels tall. put(x, y, argb, coverage 0..1).
	template<typename Put>
	bool draw(const std::string& root, unsigned episode, bool hover, uint32_t ms, float cx, float foot, float height, float brightness, Put&& put) {
		init(root);
		Anim* base = find(figure_name(episode, false));
		if (!base || base->frames.empty()) return false;
		measure(*base);
		const float s = height / float(base->bottom - base->top);
		// Anchor: the bottom centre of the video frame, as on the original screen.
		const float ax = cx - (float(base->left + base->right) / 2 - base->w / 2.f) * s;
		const float ay = foot + float(base->h - base->bottom) * s;
		auto blit = [&](Anim& a, float bright) {
			if (!decode(a, int(uint64_t(ms) * uint32_t(a.fps) / 1000))) return;
			// The Terran silhouette extends well to the left of the boots.
			const float offset = episode==0 ? (&a==base?-36.f:14.f)*s : 0.f;
			const float x0 = ax + offset - a.w * s / 2, y0 = ay - a.h * s;
			const int dx0 = int(std::floor(x0)), dy0 = int(std::floor(y0)), dx1 = int(std::ceil(x0 + a.w * s)), dy1 = int(std::ceil(y0 + a.h * s));
			for (int y = dy0; y < dy1; ++y) for (int x = dx0; x < dx1; ++x) {
				// Bilinear, weighting colour by coverage.
				const float fx = (x + 0.5f - x0) / s - 0.5f, fy = (y + 0.5f - y0) / s - 0.5f;
				const int ix = int(std::floor(fx)), iy = int(std::floor(fy));
				const float tx = fx - float(ix), ty = fy - float(iy);
				float r = 0, g = 0, b = 0, wsum = 0;
				auto tap = [&](int px, int py, float wt) {
					if (px < 0 || py < 0 || px >= a.w || py >= a.h || wt <= 0) return;
					const uint32_t c = a.px[size_t(py) * a.w + px];
					if (!c) return;
					r += float(c >> 16 & 255) * wt; g += float(c >> 8 & 255) * wt; b += float(c & 255) * wt; wsum += wt;
				};
				tap(ix, iy, (1 - tx) * (1 - ty)); tap(ix + 1, iy, tx * (1 - ty)); tap(ix, iy + 1, (1 - tx) * ty); tap(ix + 1, iy + 1, tx * ty);
				if (wsum < 0.02f) continue;
				const float k = bright / wsum;
				// The transparent band separates the upper scan from the pulse graph.
				const bool scan=episode==2 && &a!=base && fy<a.h*.36f;
				put(x+(scan?42:0), y+(scan?80:0), 0xff000000u | uint32_t(std::min(255.f, r * k)) << 16 | uint32_t(std::min(255.f, g * k)) << 8 | uint32_t(std::min(255.f, b * k)), std::min(1.f, wsum));
			}
		};
		blit(*base, brightness);
		if (hover) if (Anim* on = find(figure_name(episode, true))) if (!on->frames.empty()) blit(*on, 1.f);
		return true;
	}
};

}

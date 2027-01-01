// Original-game UI assets for the desktop client: PCX images with palettes,
// GRP sprites and FNT bitmap fonts, all read from the player's own MPQs.
#pragma once
#include "ui.h"
#include <array>
#include <cstdint>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
#include <cmath>
#include <unordered_map>
#include "lithuanian.h"
#include "sharp.h"
#include <CoreText/CoreText.h>
#include <CoreGraphics/CoreGraphics.h>

namespace pc {
using bwgame::a_string;
using bwgame::a_vector;
using Loader = std::function<void(a_vector<uint8_t>&, a_string)>;

struct Rgb { uint8_t r = 0, g = 0, b = 0; };

struct Pcx {
	int width = 0, height = 0;
	std::vector<uint8_t> pixels;
	std::array<Rgb, 256> palette{};
	bool valid() const { return width > 0 && height > 0; }
	uint8_t at(int x, int y) const { return pixels[size_t(y) * width + x]; }
};

inline bool try_load(const Loader& load, a_vector<uint8_t>& data, const char* name) {
	try { load(data, name); return !data.empty(); } catch (...) { data.clear(); return false; }
}

inline Pcx load_pcx(const Loader& load, const char* name) {
	Pcx out;
	a_vector<uint8_t> data;
	if (!try_load(load, data, name) || data.size() < 128 || data[0] != 0x0a) return out;
	auto u16 = [&](size_t o) { return int(data[o] | data[o + 1] << 8); };
	const int w = u16(8) - u16(4) + 1, h = u16(10) - u16(6) + 1, bpl = u16(66), planes = data[65];
	if (w <= 0 || h <= 0 || planes != 1) return out;
	out.width = w; out.height = h; out.pixels.assign(size_t(w) * h, 0);
	size_t p = 128;
	std::vector<uint8_t> line(bpl);
	for (int y = 0; y < h; ++y) {
		int x = 0;
		while (x < bpl && p < data.size()) {
			uint8_t b = data[p++];
			int count = 1;
			if ((b & 0xc0) == 0xc0) { count = b & 0x3f; if (p >= data.size()) break; b = data[p++]; }
			while (count-- && x < bpl) line[x++] = b;
		}
		std::memcpy(&out.pixels[size_t(y) * w], line.data(), std::min(w, bpl));
	}
	if (data.size() >= 769 && data[data.size() - 769] == 0x0c) {
		const uint8_t* pal = data.data() + data.size() - 768;
		for (int i = 0; i < 256; ++i) out.palette[i] = {pal[i * 3], pal[i * 3 + 1], pal[i * 3 + 2]};
	}
	return out;
}

inline bool load_grp(const Loader& load, const char* name, bwgame::grp_t& out) {
	a_vector<uint8_t> data;
	if (!try_load(load, data, name)) return false;
	try {
		out = bwgame::read_grp(bwgame::data_loading::data_reader_le(data.data(), data.data() + data.size()));
	} catch (...) { return false; }
	return !out.frames.empty();
}

// Draw a GRP frame into an 8-bit buffer; `map` turns a source index into a
// destination index (0 = skip).
template<typename Map>
void blit_grp(const bwgame::grp_t& grp, size_t frame, int x, int y, uint8_t* dst, int pitch, int w, int h, Map&& map, bool flip = false) {
	if (frame >= grp.frames.size()) return;
	const auto& f = grp.frames[frame];
	const int fx = x + int(flip ? grp.width - f.offset.x - f.size.x : f.offset.x), fy = y + int(f.offset.y);
	for (size_t row = 0; row < f.size.y; ++row) {
		const int dy = fy + int(row);
		if (dy < 0 || dy >= h) continue;
		const uint8_t* p = f.data_container.data() + f.line_data_offset[row];
		size_t col = 0;
		while (col < f.size.x) {
			uint8_t v = *p++;
			if (v & 0x80) { col += v & 0x7f; continue; }
			if (v & 0x40) {
				const size_t n = v & 0x3f; const uint8_t c = *p++;
				for (size_t i = 0; i < n; ++i, ++col) {
					const int dx = fx + int(flip ? f.size.x - 1 - col : col);
					if (dx >= 0 && dx < w) if (uint8_t m = map(c)) dst[dy * pitch + dx] = m;
				}
				continue;
			}
			for (size_t i = 0; i < v; ++i, ++col) {
				const uint8_t c = *p++;
				const int dx = fx + int(flip ? f.size.x - 1 - col : col);
				if (dx >= 0 && dx < w) if (uint8_t m = map(c)) dst[dy * pitch + dx] = m;
			}
		}
	}
}

// Text rendering through macOS CoreText (the original FNT fonts in these
// MPQs use an obfuscated format). Rasterised strings are cached.
struct Font {
	float size = 10; bool bold = false;
	const char* face = nullptr; // PostScript name; default Helvetica
	bool smooth = false;        // anti-aliased (title screen) instead of hard pixels
	float tracking = 0;         // extra pixels between letters
	struct Raster { int w = 0, h = 0, ascent = 0; std::vector<uint8_t> alpha; int fine_k = 0; std::vector<uint8_t> fine; };
	mutable std::unordered_map<std::string, Raster> cache;
	Font() = default;
	Font(float s, bool b) : size(s), bold(b) {}
	Font(float s, const char* f, bool aa, float track = 0) : size(s), face(f), smooth(aa), tracking(track) {}
	// UTF-8 when the bytes form valid sequences (menu translations), otherwise
	// Windows-1252 as in the game's own strings.
	static std::vector<UniChar> decode(const std::string& text) {
		std::vector<UniChar> out;
		for (size_t i = 0; i < text.size(); ++i) {
			const unsigned char c = (unsigned char)text[i];
			if (c >= 0xc2 && c < 0xe0 && i + 1 < text.size() && ((unsigned char)text[i + 1] & 0xc0) == 0x80) { out.push_back(UniChar((c & 0x1f) << 6 | ((unsigned char)text[i + 1] & 0x3f))); ++i; continue; }
			if (c >= 0xe0 && c < 0xf0 && i + 2 < text.size() && ((unsigned char)text[i + 1] & 0xc0) == 0x80 && ((unsigned char)text[i + 2] & 0xc0) == 0x80) { out.push_back(UniChar((c & 0x0f) << 12 | ((unsigned char)text[i + 1] & 0x3f) << 6 | ((unsigned char)text[i + 2] & 0x3f))); i += 2; continue; }
			UniChar u = c;
			if (c >= 0x80 && c < 0xa0) { CFStringRef one = CFStringCreateWithBytes(nullptr, &c, 1, kCFStringEncodingWindowsLatin1, false); if (one) { u = CFStringGetCharacterAtIndex(one, 0); CFRelease(one); } }
			out.push_back(u);
		}
		return out;
	}
	// Replaces a Lithuanian letter by its plain one; returns the mark.
	static char plain_letter(UniChar& c) {
		static const struct { UniChar from; char to, mark; } letters[] = {
			{0x104,'A','o'},{0x105,'a','o'},{0x10c,'C','v'},{0x10d,'c','v'},{0x118,'E','o'},{0x119,'e','o'},{0x116,'E','.'},{0x117,'e','.'},
			{0x12e,'I','o'},{0x12f,'i','o'},{0x160,'S','v'},{0x161,'s','v'},{0x172,'U','o'},{0x173,'u','o'},{0x16a,'U','-'},{0x16b,'u','-'},{0x17d,'Z','v'},{0x17e,'z','v'}};
		for (auto& l : letters) if (c == l.from) { c = UniChar(l.to); return l.mark; }
		return 0;
	}
	void draw_mark(CGContextRef ctx, char mark, double mid, double top, double right) const {
		const double w = size * .17, gap = size * .12, line = std::max(1., size * .1);
		CGContextSetGrayStrokeColor(ctx, 1, 1);
		CGContextSetLineWidth(ctx, line);
		CGContextBeginPath(ctx);
		if (mark == 'v') { CGContextMoveToPoint(ctx, mid - w, top + gap + w); CGContextAddLineToPoint(ctx, mid, top + gap); CGContextAddLineToPoint(ctx, mid + w, top + gap + w); }
		else if (mark == '-') { CGContextMoveToPoint(ctx, mid - w * 1.2, top + gap + line / 2); CGContextAddLineToPoint(ctx, mid + w * 1.2, top + gap + line / 2); }
		else if (mark == '.') { CGContextFillRect(ctx, CGRectMake(mid - line * .7, top + gap, line * 1.4, line * 1.4)); return; }
		else { CGContextMoveToPoint(ctx, right - size * .12, 0); CGContextAddLineToPoint(ctx, right - size * .22, -size * .13); CGContextAddLineToPoint(ctx, right - size * .02, -size * .17); }
		CGContextStrokePath(ctx);
	}
	mutable int cache_language = 0;
	const Raster& raster(const std::string& english) const {
		if (cache_language != lang::current()) { cache.clear(); cache_language = lang::current(); }
		auto it = cache.find(english);
		if (it != cache.end() && (sharp().k == 1 || it->second.fine_k == sharp().k)) return it->second;
		if (it != cache.end()) cache.erase(it);
		lang::log_text(english);
		const std::string text = lang::tr(english);
		if (cache.size() > 4000) cache.clear();
		Raster r;
		// Glyph by glyph on whole-pixel advances, as a bitmap font would be.
		CFStringRef name = face ? CFStringCreateWithCString(nullptr, face, kCFStringEncodingUTF8) : nullptr;
		CTFontRef font = CTFontCreateWithName(name ? name : bold ? CFSTR("Helvetica-Bold") : CFSTR("Helvetica"), size, nullptr);
		if (name && CFEqual(name, CFSTR("Orbitron-Regular"))) {
			// The bundled variable font exposes its bold face through the weight axis.
			int axis = 0x77676874; // wght
			auto key = CFNumberCreate(nullptr, kCFNumberIntType, &axis);
			auto base = CTFontCopyFontDescriptor(font);
			auto descriptor = CTFontDescriptorCreateCopyWithVariation(base, key, 700);
			CFRelease(font);
			font = CTFontCreateWithFontDescriptor(descriptor, size, nullptr);
			CFRelease(descriptor);
			CFRelease(base);
			CFRelease(key);
		}
		if (name) CFRelease(name);
		std::vector<UniChar> chars = decode(text);
		// Orbitron has no Lithuanian letters: take the plain letter and add the mark.
		const bool orbitron = face && std::strcmp(face, "Orbitron-Regular") == 0;
		std::vector<char> marks(chars.size(), 0);
		if (orbitron) for (size_t i = 0; i < chars.size(); ++i) marks[i] = plain_letter(chars[i]);
		std::vector<CGGlyph> glyphs(chars.size());
		// Single characters a face lacks come from another one.
		CTFontRef spare = nullptr;
		std::vector<char> borrowed(chars.size(), 0);
		if (!CTFontGetGlyphsForCharacters(font, chars.data(), glyphs.data(), CFIndex(chars.size())) && orbitron) {
			spare = CTFontCreateWithName(CFSTR("AvenirNext-DemiBold"), size, nullptr);
			for (size_t i = 0; i < chars.size(); ++i)
				if (!glyphs[i] && CTFontGetGlyphsForCharacters(spare, &chars[i], &glyphs[i], 1)) borrowed[i] = 1;
		}
		std::vector<CGSize> adv(glyphs.size());
		CTFontGetAdvancesForGlyphs(font, kCTFontOrientationHorizontal, glyphs.data(), adv.data(), CFIndex(glyphs.size()));
		for (size_t i = 0; i < glyphs.size(); ++i) if (borrowed[i]) CTFontGetAdvancesForGlyphs(spare, kCTFontOrientationHorizontal, &glyphs[i], &adv[i], 1);
		std::vector<CGPoint> pos(glyphs.size());
		int pen = 0;
		for (size_t i = 0; i < glyphs.size(); ++i) { pos[i] = CGPointMake(pen, 0); pen += std::max(1, int(std::lround(adv[i].width + tracking))); }
		const double ascent = CTFontGetAscent(font), descent = CTFontGetDescent(font);
		r.w = std::max(1, pen + 1);
		r.h = std::max(1, int(std::ceil(ascent + descent)) + 1);
		r.ascent = int(std::ceil(ascent));
		CGColorSpaceRef gray = CGColorSpaceCreateDeviceGray();
		auto paint = [&](std::vector<uint8_t>& out, int k) {
			out.assign(size_t(r.w) * k * r.h * k, 0);
			CGContextRef ctx = CGBitmapContextCreate(out.data(), size_t(r.w) * k, size_t(r.h) * k, 8, size_t(r.w) * k, gray, kCGImageAlphaNone);
			if (!ctx) return;
			CGContextSetGrayFillColor(ctx, 1, 1);
			CGContextSetShouldSmoothFonts(ctx, false);
			// Hard pixel edges, like the original bitmap fonts, unless there are finer pixels.
			CGContextSetShouldAntialias(ctx, smooth || k > 1);
			CGContextScaleCTM(ctx, k, k);
			CGContextTranslateCTM(ctx, 0, std::ceil(descent));
			if (!spare) CTFontDrawGlyphs(font, glyphs.data(), pos.data(), glyphs.size(), ctx);
			else for (size_t i = 0; i < glyphs.size(); ++i) CTFontDrawGlyphs(borrowed[i] ? spare : font, &glyphs[i], &pos[i], 1, ctx);
			for (size_t i = 0; i < glyphs.size(); ++i) if (marks[i]) {
				CGRect box;
				CTFontGetBoundingRectsForGlyphs(font, kCTFontOrientationHorizontal, &glyphs[i], &box, 1);
				draw_mark(ctx, marks[i], pos[i].x + CGRectGetMidX(box), CGRectGetMaxY(box), pos[i].x + CGRectGetMaxX(box));
			}
			CGContextRelease(ctx);
		};
		paint(r.alpha, 1);
		if (sharp().k > 1) paint(r.fine, r.fine_k = sharp().k);
		CGColorSpaceRelease(gray);
		CFRelease(font);
		if (spare) CFRelease(spare);
		return cache.emplace(english, std::move(r)).first->second;
	}
	int width(const std::string& s) const { return s.empty() ? 0 : raster(s).w - 1; }
	int height() const { return int(size * 1.25f); }
	// put(x, y, alpha 0..255); y is the top of the line.
	template<typename Put>
	void draw(const std::string& s, int x, int y, Put&& put) const {
		if (s.empty()) return;
		const auto& r = raster(s);
		const int top = y + int(size) - r.ascent;
		each(r, [&](int xx, int yy, uint8_t a) { put(x + xx, top + yy, a); });
	}
	// Calls draw(x, y, alpha) for the covered pixels, with their finer coverage at hand.
	template<typename Draw>
	static void each(const Raster& r, Draw&& draw) {
		auto& s = sharp();
		const int k = s.k > 1 && r.fine_k == s.k ? s.k : 1;
		float cover[16];
		for (int yy = 0; yy < r.h; ++yy) for (int xx = 0; xx < r.w; ++xx) {
			uint8_t a = r.alpha[size_t(yy) * r.w + xx];
			if (k > 1) {
				unsigned any = 0;
				for (int n = 0; n < k * k; ++n) {
					const unsigned v = r.fine[(size_t(yy) * k + n / k) * r.w * k + size_t(xx) * k + n % k];
					any |= v; cover[n] = v / 255.f;
				}
				if (!any && !a) continue;
				a = std::max<uint8_t>(a, 1);
				s.cover = cover; s.whole = a / 255.f;
			} else if (!a) continue;
			draw(xx, yy, a);
			s.cover = nullptr;
		}
	}
};

// Blend a text colour into an ARGB pixel.
inline void blend(uint32_t& p, uint32_t color, uint8_t a) {
	const uint32_t inv = 255 - a;
	const uint32_t r = ((p >> 16 & 255) * inv + (color >> 16 & 255) * a) / 255;
	const uint32_t g = ((p >> 8 & 255) * inv + (color >> 8 & 255) * a) / 255;
	const uint32_t b = ((p & 255) * inv + (color & 255) * a) / 255;
	const uint32_t before = p;
	p = 0xff000000u | r << 16 | g << 8 | b;
	auto& s = sharp();
	if (s.cover && s.k > 1 && s.base && &p >= s.base && &p < s.base + size_t(s.w) * s.h) s.draw(s.screen, int(&p - s.base), before, p, color, a / 255.f);
}

// Original-style text: a dark drop shadow and the colour shaded from bright
// at the top of the letters to darker at the baseline, as in the shaded
// palette ramps of the game's tFont tables.
inline void draw_text(uint32_t* out, int w, int h, const Font& f, const std::string& s, int x, int y, uint32_t color) {
	if (s.empty()) return;
	const auto& r = f.raster(s);
	const int top = y + int(f.size) - r.ascent;
	auto shade = [&](int row) {
		const float t = std::min(1.f, std::max(0.f, float(row) / float(std::max(1, r.ascent))));
		const float k = 1.08f - 0.38f * t;
		auto ch = [&](int sh) { return uint32_t(std::min(255.f, float(color >> sh & 255) * k)) << sh; };
		return 0xff000000u | ch(16) | ch(8) | ch(0);
	};
	for (int pass = 0; pass < 2; ++pass)
		Font::each(r, [&](int xx, int yy, uint8_t a) {
			const int px = x + xx + (pass ? 0 : 1), py = top + yy + (pass ? 0 : 1);
			if (px >= 0 && py >= 0 && px < w && py < h) blend(out[py * w + px], pass ? shade(yy) : 0xff000000u, pass ? a : uint8_t(a * 3 / 4));
		});
}

}

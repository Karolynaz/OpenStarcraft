// Bake each 4x6 sheet into 5:3 BGRA cards. The painted row boundaries
// vary slightly. Inset each crop to exclude the seams between paintings.
#include <CoreGraphics/CoreGraphics.h>
#include <algorithm>
#include <fstream>
#include <string>

struct Sheet {
	const char* path;
	int rows[7];
	const char* keys[24];
};
static const Sheet sheets[] = {
	{"art/missions0.png", {0,206,393,590,777,976,1182}, {
		nullptr, "terran02", "terran03", "terran04",
		"terran06", "terran08", "terran11", "terran12",
		"zerg02", "zerg04", "zerg05", "zerg06",
		"zerg07", "zerg08", "zerg10", "protoss02",
		"protoss03", "protoss05", "protoss06", "protoss08",
		"protoss09", "protoss10", "expprotoss01", "expprotoss05",
	}},
	{"art/missions1.png", {0,194,390,588,782,981,1182}, {
		"expprotoss06", "expprotoss07", "expprotoss08", "expterran01",
		"expterran03", "expterran05b", "expterran06", "expterran07",
		"expterran08", "expzerg02", "expzerg03", "expzerg04",
		"expzerg05", "expzerg06", "expzerg07", "expzerg09",
		"expbonus", "expzerg10",
	}},
};

int main() {
	auto space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
	auto ctx = CGBitmapContextCreate(nullptr,250,150,8,1000,space,
		uint32_t(kCGBitmapByteOrder32Little) | uint32_t(kCGImageAlphaPremultipliedFirst));
	if (!ctx) return 1;
	CGContextSetInterpolationQuality(ctx,kCGInterpolationHigh);
	auto write_card = [&](CGImageRef image, const char* key, CGRect rect) {
		auto crop=CGImageCreateWithImageInRect(image,rect);
		if (!crop) return false;
		CGContextDrawImage(ctx,CGRectMake(0,0,250,150),crop);
		CGImageRelease(crop);
		std::ofstream out(std::string("build/menu-art/")+key+".bgra",std::ios::binary);
		out.write(static_cast<const char*>(CGBitmapContextGetData(ctx)),250*150*4);
		out.close();
		if (!out) return false;
		return true;
	};
	// Keep the face in the upper part of the portrait, above the shoulders.
	auto portrait = CGDataProviderCreateWithFilename("art/bootcamp.png");
	if (!portrait) return 1;
	auto boot = CGImageCreateWithPNGDataProvider(portrait,nullptr,false,kCGRenderingIntentDefault);
	if (!boot || !write_card(boot,"tutorial",CGRectMake(0,22,705,423))) return 1;
	CGImageRelease(boot);
	CGDataProviderRelease(portrait);

	for (const auto& sheet : sheets) {
		auto src = CGDataProviderCreateWithFilename(sheet.path);
		if (!src) return 1;
		auto image = CGImageCreateWithPNGDataProvider(src,nullptr,false,kCGRenderingIntentDefault);
		if (!image || CGImageGetWidth(image)!=1330 || CGImageGetHeight(image)!=1182) return 1;
		for (int i=0; i<24; ++i) {
			if (!sheet.keys[i]) continue;
			int row=i/4;
			auto box=CGRectInset(CGRectMake(i%4*1330/4,sheet.rows[row],332,
				sheet.rows[row+1]-sheet.rows[row]),4,4);
			double scale=std::max(250/box.size.width,150/box.size.height);
			if (!write_card(image,sheet.keys[i],CGRectMake(CGRectGetMidX(box)-125/scale,
				CGRectGetMidY(box)-75/scale,250/scale,150/scale))) return 1;
		}
		CGImageRelease(image);
		CGDataProviderRelease(src);
	}
	CGContextRelease(ctx);
	CGColorSpaceRelease(space);
}

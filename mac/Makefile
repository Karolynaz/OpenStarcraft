# OpenBW for macOS. Run `make` here; `make app` builds OpenBW.app.
CXX ?= clang++
ROOT := ..
PORT := $(ROOT)/nintendo3ds
SDL_CFLAGS := $(shell sdl2-config --cflags 2>/dev/null || echo -I/opt/homebrew/include/SDL2)
SDL_LIBS := $(shell sdl2-config --libs 2>/dev/null || echo -L/opt/homebrew/lib -lSDL2)
CXXFLAGS := -std=gnu++14 -O2 -g -fno-strict-aliasing -Wno-deprecated-declarations \
	-I$(PORT)/include -I$(PORT)/build -I$(ROOT) -I$(ROOT)/ui -Isource $(SDL_CFLAGS) \
	-DOPENBW_NO_SDL_IMAGE -DOPENBW_NO_SDL_MIXER -DOPENBW_ENABLE_UI
OBJ := build/main.o build/engine.o build/sdl2.o
HEADERS := $(wildcard source/*.h) $(ROOT)/ui/ui.h $(wildcard $(PORT)/include/*.h) $(ROOT)/bwgame.h

.PHONY: all app clean run icon
all: build/openbw-mac

build:
	mkdir -p build

build/engine.o: $(PORT)/source/engine.cpp $(wildcard $(PORT)/include/*.h) $(ROOT)/bwgame.h | build
	$(CXX) $(CXXFLAGS) -c $< -o $@
build/main.o: source/main.cpp $(HEADERS) | build
	$(CXX) $(CXXFLAGS) -c $< -o $@
build/sdl2.o: $(ROOT)/ui/sdl2.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@
build/openbw-mac: $(OBJ)
	$(CXX) $(OBJ) $(SDL_LIBS) -framework CoreText -framework CoreGraphics -framework CoreFoundation -o $@

clean:
	rm -rf build

# OpenBW.app: self-contained except for the game data. BUNDLE_DATA=1 also
# copies the prepared data folder (MPQs, campaign, audio, portraits, maps)
# into the app. Without it the app looks next to itself (openbw/) and in
# ~/Library/Application Support/OpenBW/OpenBW/data.
APP := build/OpenBW.app
DATA ?= $(PORT)/local-data/3ds/openbw
SDL2_DYLIB := $(shell otool -L build/openbw-mac 2>/dev/null | awk '/libSDL2/{print $$1}')
SDL3_DYLIB := $(firstword $(wildcard /opt/homebrew/lib/libSDL3.0.dylib /usr/local/lib/libSDL3.0.dylib))
app: build/openbw-mac icon
	rm -rf $(APP)
	mkdir -p $(APP)/Contents/MacOS $(APP)/Contents/Frameworks $(APP)/Contents/Resources
	cp build/openbw-mac $(APP)/Contents/MacOS/OpenBW
	cp -L $(SDL2_DYLIB) $(APP)/Contents/Frameworks/libSDL2-2.0.0.dylib
	if [ -n "$(SDL3_DYLIB)" ]; then cp -L $(SDL3_DYLIB) $(APP)/Contents/Frameworks/libSDL3.dylib; fi
	chmod u+w $(APP)/Contents/Frameworks/*.dylib
	install_name_tool -id @rpath/libSDL2-2.0.0.dylib $(APP)/Contents/Frameworks/libSDL2-2.0.0.dylib
	install_name_tool -change $(SDL2_DYLIB) @rpath/libSDL2-2.0.0.dylib $(APP)/Contents/MacOS/OpenBW
	install_name_tool -add_rpath @executable_path/../Frameworks $(APP)/Contents/MacOS/OpenBW
	if [ -f $(APP)/Contents/Frameworks/libSDL3.dylib ]; then install_name_tool -id @rpath/libSDL3.dylib $(APP)/Contents/Frameworks/libSDL3.dylib; install_name_tool -add_rpath @loader_path $(APP)/Contents/Frameworks/libSDL2-2.0.0.dylib || true; fi
	cp Info.plist $(APP)/Contents/Info.plist
	if [ -f build/OpenBW.icns ]; then cp build/OpenBW.icns $(APP)/Contents/Resources/OpenBW.icns; fi
	if [ "$(BUNDLE_DATA)" = "1" ]; then mkdir -p $(APP)/Contents/Resources/openbw && \
		for f in StarDat.mpq BrooDat.mpq Patch_rt.mpq; do cp "$(DATA)/$$f" $(APP)/Contents/Resources/openbw/; done && \
		for d in campaign audio portraits maps ui; do if [ -d "$(DATA)/$$d" ]; then cp -R "$(DATA)/$$d" $(APP)/Contents/Resources/openbw/; fi; done; fi
	xattr -cr $(APP)
	codesign --force --deep --sign - $(APP)
	@echo "Built $(APP)"

# App icon cut from the title art in the player's own data (not committed).
build/export-pcx: tools/export_pcx.cpp build/engine.o build/sdl2.o
	$(CXX) $(CXXFLAGS) $< build/engine.o build/sdl2.o $(SDL_LIBS) -framework CoreText -framework CoreGraphics -framework CoreFoundation -o $@
icon: build/export-pcx
	build/export-pcx "$(DATA)" 'glue\title\title.pcx' 205 105 270 build/icon.bmp
	rm -rf build/OpenBW.iconset && mkdir -p build/OpenBW.iconset
	for s in 16 32 64 128 256 512 1024; do sips -s format png -z $$s $$s build/icon.bmp --out build/OpenBW.iconset/s$$s.png >/dev/null; done
	cd build/OpenBW.iconset && mv s16.png icon_16x16.png && cp s32.png icon_16x16@2x.png && mv s32.png icon_32x32.png && cp s64.png icon_32x32@2x.png && rm s64.png && \
		mv s128.png icon_128x128.png && cp s256.png icon_128x128@2x.png && mv s256.png icon_256x256.png && cp s512.png icon_256x256@2x.png && mv s512.png icon_512x512.png && mv s1024.png icon_512x512@2x.png
	iconutil -c icns build/OpenBW.iconset -o build/OpenBW.icns

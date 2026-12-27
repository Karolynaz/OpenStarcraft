# OpenBW for macOS. Run `make` here; `make app` builds OpenBW.app.
CXX ?= clang++
ROOT := ..
PORT := $(ROOT)/nintendo3ds
SDL_CFLAGS := $(shell sdl2-config --cflags 2>/dev/null || echo -I/opt/homebrew/include/SDL2)
SDL_LIBS := $(shell sdl2-config --libs 2>/dev/null || echo -L/opt/homebrew/lib -lSDL2)
CXXFLAGS := -std=gnu++14 -O2 -g -fno-strict-aliasing -Wno-deprecated-declarations \
	-I$(PORT)/include -I$(PORT)/build -I$(ROOT) -I$(ROOT)/ui -Isource $(SDL_CFLAGS) \
	-DOPENBW_NO_SDL_IMAGE -DOPENBW_NO_SDL_MIXER -DOPENBW_ENABLE_UI -DOPENBW_MAC_LOBBY
OBJ := build/main.o build/engine.o build/sdl2.o build/mac_menu.o
HEADERS := $(wildcard source/*.h) $(ROOT)/ui/ui.h $(wildcard $(PORT)/include/*.h) $(ROOT)/bwgame.h

.PHONY: all app clean run icon universal test 3ds-sounds figures
all: build/openbw-mac

build:
	mkdir -p build

build/engine.o: $(PORT)/source/engine.cpp $(wildcard $(PORT)/include/*.h) $(ROOT)/bwgame.h | build
	$(CXX) $(CXXFLAGS) -c $< -o $@
build/main.o: source/main.cpp $(HEADERS) | build
	$(CXX) $(CXXFLAGS) -c $< -o $@
build/mac_menu.o: source/mac_menu.mm source/mac_menu.h | build
	$(CXX) $(CXXFLAGS) -fobjc-arc -c $< -o $@
build/sdl2.o: $(ROOT)/ui/sdl2.cpp | build
	$(CXX) $(CXXFLAGS) -c $< -o $@
.PHONY: menu-art
build/menu-art/.cards: art/bootcamp.png art/missions0.png art/missions1.png tools/mission_cards.cpp | build
	mkdir -p build/menu-art
	$(CXX) -std=c++14 tools/mission_cards.cpp -framework CoreGraphics -o build/mission_cards
	build/mission_cards
	touch $@

LOAD_ART := art/HD-Effects.chk art/Movement-Test.chk $(foreach mode,classic wide,$(foreach part,base buttons rim,art/load-$(mode)-$(part).png))
LOAD_ART += $(foreach mode,classic wide,$(foreach part,radio dialog options lobby browser missions title profile game-pause game-controls game-save game-end game-objectives game-footer game-loading brief-t brief-p brief-z,art/menu-$(mode)-$(part).png))
LOAD_ART += $(foreach id,tv td zv zd pv pd,art/result-$(id).png)
build/face-variants: tools/face_variants.cpp $(PORT)/tools/original_archive.h ../data_loading.h | build
	$(CXX) -std=c++14 -O2 -Wno-deprecated-declarations -I.. -I$(PORT)/tools $< -o $@

build/variants/.ready: build/face-variants
	@mkdir -p build/variants
	@if test -f "$(DISCS)/StarCraft.mpq" && test -f "$(DISCS)/BroodWar.mpq"; then $< "$(DISCS)" build/variants && touch $@; fi

menu-art: build/variants/.ready build/menu-art/.cards art/startup.png $(LOAD_ART) | build
	@if command -v ffmpeg >/dev/null && command -v ffprobe >/dev/null; then python3 tools/desktop_clips.py $(PORT)/local-data/campaign-presentation/raw build/menu-art; fi
	mkdir -p build/menu-art
	cp -p art/startup.png $(LOAD_ART) build/menu-art/
	for f in $(PORT)/local-data/frontend/glue_create_*.pcx $(PORT)/local-data/frontend/glue_PalCs_backgnd.pcx $(PORT)/local-data/campaign-presentation/raw/glue_ready*.pcx $(PORT)/local-data/campaign-presentation/raw/glue_palr*.pcx $(PORT)/local-data/campaign-presentation/raw/glue_pal[tpz]*.pcx $(PORT)/local-data/campaign-presentation/raw/rez_est*.txt; do if test -f "$$f"; then cp -p "$$f" build/menu-art/; fi; done

# Keep the private soundtrack outside distributable builds.
.PHONY: music
DISCS ?= ../data files
build/export-music: tools/export_music.cpp $(PORT)/tools/original_archive.h ../data_loading.h | build
	$(CXX) -std=c++14 -O2 -Wno-deprecated-declarations -I.. -I$(PORT)/tools $< -o $@

music: build/export-music
	@if test -f "$(DISCS)/StarCraft.mpq" && test -f "$(DISCS)/BroodWar.mpq"; then \
		if test build/export-music -nt build/music/.ready || test "$(DISCS)/StarCraft.mpq" -nt build/music/.ready || test "$(DISCS)/BroodWar.mpq" -nt build/music/.ready || test "$$(find build/music -name '*.pcm' 2>/dev/null | wc -l)" -ne 23; then \
			mkdir -p build/music && build/export-music "$(DISCS)/StarCraft.mpq" "$(DISCS)/BroodWar.mpq" && touch build/music/.ready; \
		fi; \
	else echo "No disc pair in $(DISCS), using available prepared music"; fi

build/openbw-mac: $(OBJ) | menu-art music
	$(CXX) $(OBJ) $(SDL_LIBS) -framework Cocoa -framework CoreText -framework CoreGraphics -framework CoreFoundation -lz -o $@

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
# File Provider may immediately restore FinderInfo inside iCloud Drive.
# Sign and verify a metadata-free copy, then copy its signed contents back.
define sign_app
	stage=$$(mktemp -d /tmp/openbw-sign.XXXXXXXX) && \
	ditto --noextattr --norsrc "$(1)" "$$stage/OpenBW.app" && \
	codesign --force --deep --sign - "$$stage/OpenBW.app" && \
	codesign --verify --deep --strict "$$stage/OpenBW.app" && \
	ditto --noextattr --norsrc "$$stage/OpenBW.app" "$(1)" && \
	codesign --verify --deep "$(1)" && \
	rm -rf "$$stage"
endef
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
	cp source/Orbitron-OFL.txt $(APP)/Contents/Resources/
	cp -R build/menu-art $(APP)/Contents/Resources/
	if [ "$(BUNDLE_DATA)" = "1" ] && [ -d build/music ]; then cp -R build/music $(APP)/Contents/Resources/; fi
	cp Info.plist $(APP)/Contents/Info.plist
	if [ -f build/OpenBW.icns ]; then cp build/OpenBW.icns $(APP)/Contents/Resources/OpenBW.icns; fi
	if [ "$(BUNDLE_DATA)" = "1" ]; then mkdir -p $(APP)/Contents/Resources/openbw && \
		for f in StarDat.mpq BrooDat.mpq Patch_rt.mpq; do cp "$(DATA)/$$f" $(APP)/Contents/Resources/openbw/; done && \
		for d in campaign audio portraits maps ui; do if [ -d "$(DATA)/$$d" ]; then cp -R "$(DATA)/$$d" $(APP)/Contents/Resources/openbw/; fi; done; fi
	$(call sign_app,$(APP))
	@echo "Built $(APP)"

# App icon cut from the title art in the player's own data (not committed).
build/export-pcx: tools/export_pcx.cpp build/engine.o build/sdl2.o
	$(CXX) $(CXXFLAGS) $< build/engine.o build/sdl2.o $(SDL_LIBS) -framework CoreText -framework CoreGraphics -framework CoreFoundation -lz -o $@
# 3DS: add the voices this client plays (advisor, ready/annoyed lines) to the
# prepared shared bank, from your own MPQs. Keeps effects-all.bin.orig.
build/extend-bank: tools/extend_bank.cpp build/engine.o build/sdl2.o
	$(CXX) $(CXXFLAGS) $< build/engine.o build/sdl2.o $(SDL_LIBS) -framework CoreText -framework CoreGraphics -framework CoreFoundation -lz -o $@
build/menu-sounds: ../nintendo3ds/tools/menu_sounds.cpp build/engine.o build/sdl2.o
	$(CXX) $(CXXFLAGS) $< build/engine.o build/sdl2.o $(SDL_LIBS) -framework CoreText -framework CoreGraphics -framework CoreFoundation -lz -o $@
# Title menu figurines at full size, from the SMK videos on your discs
# (the folder with StarCraft.mpq / BroodWar.mpq). Needs ffmpeg.
DISCS ?= ../data files
figures:
	$(MAKE) -C $(PORT) build/frontend-export
	rm -rf build/frontend-art && $(PORT)/build/frontend-export "$(DISCS)" build/frontend-art
	python3 tools/export_figures.py build/frontend-art "$(DATA)/ui/figures.bin"
3ds-sounds: build/extend-bank
	if [ ! -f "$(DATA)/audio/effects-all.bin.orig" ]; then cp "$(DATA)/audio/effects-all.bin" "$(DATA)/audio/effects-all.bin.orig"; fi
	build/extend-bank "$(DATA)" "$(DATA)/audio/effects-all.bin.orig" "$(DATA)/audio/effects-all.bin"
	python3 -c 'import hashlib,json,struct,sys;p=sys.argv[1];b=open(p+".bin","rb").read();m=json.load(open(p+".json"));m.update(effects=struct.unpack_from("<I",b,8)[0],pcm_bytes=struct.unpack_from("<I",b,12)[0],bytes=len(b),sha256=hashlib.sha256(b).hexdigest());json.dump(m,open(p+".json","w"),indent=2);open(p+".json","a").write("\n")' "$(DATA)/audio/effects-all"
icon: build/export-pcx
	build/export-pcx "$(DATA)" 'glue\title\title.pcx' 205 105 270 build/icon.bmp
	rm -rf build/OpenBW.iconset && mkdir -p build/OpenBW.iconset
	for s in 16 32 64 128 256 512 1024; do sips -s format png -z $$s $$s build/icon.bmp --out build/OpenBW.iconset/s$$s.png >/dev/null; done
	cd build/OpenBW.iconset && mv s16.png icon_16x16.png && cp s32.png icon_16x16@2x.png && mv s32.png icon_32x32.png && cp s64.png icon_32x32@2x.png && rm s64.png && \
		mv s128.png icon_128x128.png && cp s256.png icon_128x128@2x.png && mv s256.png icon_256x256.png && cp s512.png icon_256x256@2x.png && mv s512.png icon_512x512.png && mv s1024.png icon_512x512@2x.png
	iconutil -c icns build/OpenBW.iconset -o build/OpenBW.icns

# Universal (Apple Silicon + Intel) app. Homebrew's SDL2 is arm64 only, so
# this needs the official universal SDL2.framework from the SDL2 release
# disk image (libsdl-org/SDL, SDL2-2.x.y.dmg):
#   make universal SDL2_FRAMEWORK=/path/to/SDL2.framework
UNI := build/universal
UNI_APP := build/OpenBW-universal.app
UNI_FLAGS := -arch arm64 -arch x86_64 -mmacosx-version-min=11.0
UNI_CXXFLAGS = -std=gnu++14 -O2 -fno-strict-aliasing -Wno-deprecated-declarations \
	-I$(PORT)/include -I$(PORT)/build -I$(ROOT) -I$(ROOT)/ui -Isource -I$(SDL2_FRAMEWORK)/Headers -F$(dir $(SDL2_FRAMEWORK)) \
	-DOPENBW_NO_SDL_IMAGE -DOPENBW_NO_SDL_MIXER -DOPENBW_ENABLE_UI -DOPENBW_MAC_LOBBY $(UNI_FLAGS)
universal: menu-art music
	@if [ ! -d "$(SDL2_FRAMEWORK)" ]; then echo "Set SDL2_FRAMEWORK to a universal SDL2.framework"; exit 1; fi
	mkdir -p $(UNI)
	$(CXX) $(UNI_CXXFLAGS) -c source/main.cpp -o $(UNI)/main.o
	$(CXX) $(UNI_CXXFLAGS) -c $(PORT)/source/engine.cpp -o $(UNI)/engine.o
	$(CXX) $(UNI_CXXFLAGS) -c $(ROOT)/ui/sdl2.cpp -o $(UNI)/sdl2.o
	$(CXX) $(UNI_CXXFLAGS) -fobjc-arc -c source/mac_menu.mm -o $(UNI)/mac_menu.o
	$(CXX) $(UNI_FLAGS) $(UNI)/*.o -F$(dir $(SDL2_FRAMEWORK)) -framework SDL2 -Wl,-rpath,@executable_path/../Frameworks \
		-framework Cocoa -framework CoreText -framework CoreGraphics -framework CoreFoundation -lz -o $(UNI)/OpenBW
	rm -rf $(UNI_APP)
	mkdir -p $(UNI_APP)/Contents/MacOS $(UNI_APP)/Contents/Frameworks $(UNI_APP)/Contents/Resources
	cp $(UNI)/OpenBW $(UNI_APP)/Contents/MacOS/OpenBW
	cp -R "$(SDL2_FRAMEWORK)" $(UNI_APP)/Contents/Frameworks/
	cp source/Orbitron-OFL.txt $(UNI_APP)/Contents/Resources/
	cp -R build/menu-art $(UNI_APP)/Contents/Resources/
	if [ "$(BUNDLE_DATA)" = "1" ] && [ -d build/music ]; then cp -R build/music $(UNI_APP)/Contents/Resources/; fi
	cp Info.plist $(UNI_APP)/Contents/Info.plist
	if [ -f build/OpenBW.icns ]; then cp build/OpenBW.icns $(UNI_APP)/Contents/Resources/OpenBW.icns; fi
	$(call sign_app,$(UNI_APP))
	lipo -info $(UNI_APP)/Contents/MacOS/OpenBW

# Headless gameplay checks (needs the game data, see tests/run_tests.py).
test: build/openbw-mac
	python3 tests/run_tests.py

build/main.o: source/Orbitron.ttf ../nintendo3ds/art/orbit.h ../nintendo3ds/art/orbit.rgba5551

.PHONY: gameplay-test
build/gameplay-test: tests/gameplay.cpp build/engine.o
	$(CXX) $(CXXFLAGS) $^ -lz -o $@
gameplay-test: build/gameplay-test
	@tmp=$$(mktemp -d) && trap 'rm -rf "$$tmp"' EXIT && build/gameplay-test "$(DATA)" "$$tmp"

.PHONY: tactics-test
build/tactics-test: $(PORT)/tests/ai_tactics.cpp $(HEADERS) | build
	$(CXX) $(CXXFLAGS) $< -lz -o $@
tactics-test: build/tactics-test
	@set -e; maps="$(DATA)/maps"; \
	for mode in "" economy crowd response; do \
		map="$$maps/probe.scx"; \
		case "$$mode" in crowd|response) map="$$maps/Original/StarCraft/(4)Lost Temple.scm";; esac; \
		build/tactics-test "$(DATA)" "$$map" "$$maps/AI/islands.scm" $$mode; \
	done

.PHONY: orders-test
build/orders-test: tests/orders.cpp build/engine.o
	$(CXX) $(CXXFLAGS) $^ -lz -o $@
orders-test: build/orders-test
	build/orders-test "$(DATA)"

.PHONY: campaign-test
build/campaign-test: tests/campaign_life.cpp build/engine.o
	$(CXX) $(CXXFLAGS) $^ -lz -o $@
campaign-test: build/campaign-test
	build/campaign-test "$(DATA)"

# Classic, Improved and Modern movement on the same yards.
.PHONY: movement-test
art/Movement-Test.chk: tools/movement_map.py art/HD-Effects.chk
	python3 tools/movement_map.py
build/movement-test: tests/movement.cpp build/engine.o
	$(CXX) $(CXXFLAGS) $^ -lz -o $@
movement-test: build/movement-test art/Movement-Test.chk
	@printf '%s\n' save army cross march ramp surround wall fire fire+auto fleet drop builder scv probe drone | \
		xargs -P 5 -I{} build/movement-test "$(DATA)" art/Movement-Test.chk {} $(MODES) | sort -s -k1,1

// macOS menu bar (mac_menu.mm).
#pragma once
#include <SDL.h>

namespace pc {
enum class MenuCommand : int {
	game_menu = 1, pause, save, load, replays, faster, slower, options, end_mission,
	fullscreen, scale_smooth, scale_sharp, scale_integer, mute
};
Uint32 menu_event_type();
void install_menu_bar();
void set_menu_language(int language);
void set_menu_checks(int scale_mode, bool muted);
}

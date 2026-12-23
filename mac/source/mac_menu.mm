// macOS menu bar: Game and View menus next to the application menu SDL
// creates. Each item posts an SDL user event that App::menu_command handles.
#import <Cocoa/Cocoa.h>
#include <SDL.h>
#include "mac_menu.h"

@interface OpenBWMenuTarget : NSObject
@end
@implementation OpenBWMenuTarget
- (void)fire:(NSMenuItem*)item {
	SDL_Event e;
	SDL_zero(e);
	e.type = pc::menu_event_type();
	e.user.code = int(item.tag);
	SDL_PushEvent(&e);
}
@end

namespace pc {
static OpenBWMenuTarget* target = nil;
static Uint32 event_type = 0;

Uint32 menu_event_type() {
	if (!event_type) event_type = SDL_RegisterEvents(1);
	return event_type;
}

static NSMenuItem* add(NSMenu* menu, NSString* title, MenuCommand cmd, NSString* key, NSEventModifierFlags mods) {
	NSMenuItem* item = [[NSMenuItem alloc] initWithTitle:title action:@selector(fire:) keyEquivalent:key ? key : @""];
	item.target = target;
	item.tag = NSInteger(cmd);
	if (key) item.keyEquivalentModifierMask = mods;
	[menu addItem:item];
	return item;
}

void install_menu_bar() {
	menu_event_type();
	target = [[OpenBWMenuTarget alloc] init];
	NSMenu* bar = [NSApp mainMenu];
	if (!bar) { bar = [[NSMenu alloc] init]; [NSApp setMainMenu:bar]; }
	const auto cmd = NSEventModifierFlagCommand;

	NSMenu* game = [[NSMenu alloc] initWithTitle:@"Game"];
	add(game, @"Game Menu", MenuCommand::game_menu, @"g", cmd);
	add(game, @"Pause / Resume", MenuCommand::pause, @"p", cmd);
	[game addItem:[NSMenuItem separatorItem]];
	add(game, @"Save Game…", MenuCommand::save, @"s", cmd);
	add(game, @"Load Game…", MenuCommand::load, @"o", cmd);
	add(game, @"Watch Replays…", MenuCommand::replays, @"r", cmd | NSEventModifierFlagShift);
	[game addItem:[NSMenuItem separatorItem]];
	add(game, @"Faster", MenuCommand::faster, @"+", cmd);
	add(game, @"Slower", MenuCommand::slower, @"-", cmd);
	[game addItem:[NSMenuItem separatorItem]];
	add(game, @"Options…", MenuCommand::options, @",", cmd);
	add(game, @"End Mission…", MenuCommand::end_mission, nil, 0);
	NSMenuItem* game_item = [[NSMenuItem alloc] initWithTitle:@"Game" action:nil keyEquivalent:@""];
	game_item.submenu = game;
	[bar insertItem:game_item atIndex:MIN(1, bar.numberOfItems)];

	NSMenu* view = [[NSMenu alloc] initWithTitle:@"View"];
	add(view, @"Smooth Scaling", MenuCommand::scale_smooth, @"1", cmd);
	add(view, @"Sharp Pixels", MenuCommand::scale_sharp, @"2", cmd);
	add(view, @"Sharp Pixels, Whole Multiples", MenuCommand::scale_integer, @"3", cmd);
	[view addItem:[NSMenuItem separatorItem]];
	add(view, @"Mute Sound", MenuCommand::mute, nil, 0);
	NSMenuItem* view_item = [[NSMenuItem alloc] initWithTitle:@"View" action:nil keyEquivalent:@""];
	view_item.submenu = view;
	[bar insertItem:view_item atIndex:MIN(2, bar.numberOfItems)];
	if (getenv("OPENBW_MENU_DUMP"))
		for (NSMenuItem* top in bar.itemArray) {
			printf("menu %s:", top.submenu.title.UTF8String);
			for (NSMenuItem* item in top.submenu.itemArray) if (!item.isSeparatorItem) printf(" [%s]", item.title.UTF8String);
			printf("\n");
		}
}

void set_menu_checks(int scale_mode, bool muted) {
	NSMenu* bar = [NSApp mainMenu];
	for (NSMenuItem* top in bar.itemArray) for (NSMenuItem* item in top.submenu.itemArray) {
		if (item.target != target) continue;
		const auto c = MenuCommand(item.tag);
		if (c == MenuCommand::scale_smooth) item.state = scale_mode == 0 ? NSControlStateValueOn : NSControlStateValueOff;
		if (c == MenuCommand::scale_sharp) item.state = scale_mode == 1 ? NSControlStateValueOn : NSControlStateValueOff;
		if (c == MenuCommand::scale_integer) item.state = scale_mode == 2 ? NSControlStateValueOn : NSControlStateValueOff;
		if (c == MenuCommand::mute) item.state = muted ? NSControlStateValueOn : NSControlStateValueOff;
	}
}
}

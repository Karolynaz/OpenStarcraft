// Live skirmish overlay. Relations apply immediately, including to the replay journal.
int alliance_hover=-1;
MenuItem alliance_done() const {
	int cx=screen_w/2;
	return {"OK",true,"",cx-92,365,cx+92,397};
}
int alliance_hit(int count) const {
	int cx=screen_w/2;
	if(std::abs(mouse_x-cx)<=92 && mouse_y>=365 && mouse_y<397)return count;
	int dy=mouse_y-129;
	if(std::abs(mouse_x-cx)<=196 && dy>=0 && dy<count*31 && dy%31<27)return dy/31;
	return -1;
}
bool alliance_event(const SDL_Event& e) {
	bool click=e.type==SDL_MOUSEBUTTONDOWN && e.button.button==SDL_BUTTON_LEFT;
	if(!game->alliances_open) {
		if(!click || !game->alliance_box().contains(mouse_x,mouse_y))return false;
		if(!game->alliance_players().empty()) {
			game->alliances_open=true;
			game->minimap_drag=false;
			alliance_hover=-1;
			cue(click_sound);
		}
		return true;
	}
	if(e.type==SDL_WINDOWEVENT)return false;
	if(e.type==SDL_KEYDOWN) {
		auto k=assets.hotkeys_mac.translate(e.key.keysym.sym);
		if(k==SDLK_ESCAPE || k==SDLK_RETURN || k==SDLK_F10)game->alliances_open=false;
		return true;
	}
	if(e.type!=SDL_MOUSEMOTION && e.type!=SDL_MOUSEBUTTONDOWN)return true;
	auto players=game->alliance_players();
	int hit=alliance_hit(int(players.size()));
	if(e.type==SDL_MOUSEMOTION) {
		if(hit>=0 && hit!=alliance_hover)cue(hover_sound);
		alliance_hover=hit;
		return true;
	}
	if(!click || hit==int(players.size()) || std::abs(mouse_x-screen_w/2)>248 || mouse_y<65 || mouse_y>413) {
		game->alliances_open=false;
		cue(click_sound);
		return !(click && (game->terrain_box().contains(mouse_x,mouse_y) || game->menu_box().contains(mouse_x,mouse_y)));
	}
	if(hit>=0 && overlay_time>=1) {
		unsigned p=players[hit];
		cue(click_sound);
		if(!engine->set_alliance(p,!game->st().alliances[0][p]))game->say("Alliance unavailable");
	}
	return true;
}
void draw_alliance_menu() {
	overlay=menu_scene("game-objectives");
	Canvas cv{overlay.data(),screen_w,screen_h};
	int cx=screen_w/2;
	plain_center(cv,title_race,"Alliances",cx,80,0xffecefff);
	plain_center(cv,field_font,"Click a player to switch sides. Changes apply immediately.",cx,104,0xffadbdec);
	auto players=game->alliance_players();
	for(int i=0;i<int(players.size());++i) {
		int y=129+31*i;
		unsigned p=players[i];
		bool ally=game->st().alliances[0][p]!=0;
		bool hot=i==alliance_hover;
		plain_text(cv,field_font,"Computer "+std::to_string(p),cx-184,y+5,hot?0xffecefff:0xffadbdec);
		card_edge(cv,cx+44,y,cx+184,y+26,false,hot);
		draw_classic_label(cv,{ally?"Ally":"Enemy",true,"",cx+44,y,cx+184,y+26},hot);
	}
	draw_classic_label(cv,alliance_done(),alliance_hover==int(players.size()));
}

// The render contains no text, saves, minimap or scroll controls.
Font load_heading{13,"Orbitron-Regular",true,.25f};
int footer_offset() const {
	if(screen==Screen::load) return 0;
	const int center=screen==Screen::result?414:screen==Screen::main?414-title_lift:420;
	return center-load_y(inset()?411:429);
}
MenuItem load_button(std::string label,int l,int r,bool moving=true) const {
	const int dx=moving?(l<340?-panel_shift():panel_shift()):0;
	const int dy=inset()?0:18;
	return {std::move(label),true,"",load_x(l)+dx,load_y(394+dy)+footer_offset(),load_x(r)+dx,load_y(428+dy)+footer_offset()};
}
MenuItem action_button(std::string label,bool right,bool moving=true) const {
	return load_button(std::move(label),right?557:348,right?713:534,moving);
}
MenuItem picker_left_button() const { return load_button(saving_list?"New Save":"Watch Replays",141,325); }

struct LoadArt {
	int width=0;
	std::vector<uint32_t> buttons,rim;
	std::map<std::string,std::vector<uint32_t>> scenes;
	std::string folder;
};
LoadArt load_art;
void read_load_layer(std::vector<uint32_t>& pixels,const std::string& path,int width=screen_w,int height=screen_h) {
	pixels.assign(width*height,0);
	auto source=CGDataProviderCreateWithFilename(path.c_str());
	if(!source) { SDL_Log("Missing load artwork: %s",path.c_str()); return; }
	auto image=CGImageCreateWithPNGDataProvider(source,nullptr,false,kCGRenderingIntentDefault);
	CGDataProviderRelease(source);
	if(!image) return;
	auto space=CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
	auto ctx=CGBitmapContextCreate(pixels.data(),width,height,8,width*4,space,
		uint32_t(kCGBitmapByteOrder32Little)|uint32_t(kCGImageAlphaPremultipliedFirst));
	CGColorSpaceRelease(space);
	if(ctx) {
		CGContextSetInterpolationQuality(ctx,kCGInterpolationHigh);
		CGContextDrawImage(ctx,CGRectMake(0,0,width,height),image);
		CGContextRelease(ctx);
	}
	CGImageRelease(image);
}
const std::vector<uint32_t>& menu_scene(const std::string& kind) {
	const std::string format=inset()?"wide-":"classic-";
	if(load_art.width!=screen_w) {
		char* base=SDL_GetBasePath();
		load_art.folder=std::string(base?base:"")+"menu-art/";
		SDL_free(base);
		auto path=load_art.folder+"load-"+format;
		read_load_layer(load_art.buttons,path+"buttons.png");
		read_load_layer(load_art.rim,path+"rim.png");
		load_art.scenes.clear();
		load_art.width=screen_w;
	}
	auto& scene=load_art.scenes[kind];
	if(scene.empty()) {
		auto name=kind=="load"?"load-"+format+"base":"menu-"+format+kind;
		read_load_layer(scene,load_art.folder+name+".png");
		if(kind=="browser" || kind=="missions" || kind=="dialog" || kind=="title") for(auto& c:scene) c|=0xff000000u;
	}
	return scene;
}
void draw_menu_art(uint32_t* out,const std::string& kind) {
	const auto& scene=menu_scene(kind);
	const int shift=panel_shift();
	const int slide=kind=="title"?std::min(screen_w,shift):0;
	for(int y=0;y<screen_h;++y) {
		auto row=out+y*screen_w;
		const int src_y=y+(kind=="title"?title_lift:0);
		if(src_y>=screen_h) { std::fill_n(row,screen_w,0xff000000u); continue; }
		std::copy_n(scene.data()+src_y*screen_w+slide,screen_w-slide,row);
		std::fill(row+screen_w-slide,row+screen_w,0xff000000u);
	}
	if(kind=="title") draw_footer(out,false);
}
// Move the panel and all its content together before drawing the independent footer.
void finish_dialog(uint32_t* out,bool left_button=false) {
	const int lift=dialog_lift();
	if(lift) {
		std::memmove(out,out+lift*screen_w,(screen_h-lift)*screen_w*sizeof(*out));
		std::fill(out+(screen_h-lift)*screen_w,out+screen_h*screen_w,screen==Screen::result || game?0u:0xff000000u);
	}
	draw_footer(out,left_button);
}
void draw_footer(uint32_t* out,bool left_button) {
	const int shift=panel_shift(), split=load_x(337), dy=footer_offset();
	// Reflect only the metal assembly about the result button centres.
	const bool flip=screen==Screen::result;
	for(int y=flip?0:load_y(335)+dy;y<screen_h;++y) {
		const int source=(flip?2*414-y:y)-dy;
		if(source<load_y(335) || source>=screen_h) continue;
		auto row=out+y*screen_w;
		auto buttons=load_art.buttons.data()+source*screen_w;
		for(int x=left_button?0:split;x<screen_w;++x) {
			int dest=x+(x<split?-shift:shift);
			if(dest>=0 && dest<screen_w && buttons[x]) row[dest]=buttons[x]|0xff000000u;
		}
	}
}
static void blend_layer_pixel(uint32_t& dst,uint32_t src) {
	if(!src)return;
	const unsigned a=255-(src>>24);
	uint32_t c=src|0xff000000u;
	for(int k=0;k<24;k+=8)c+=(((dst>>k)&255)*a/255)<<k;
	dst=c;
}
void overlay_radio(uint32_t* out,int dx) {
	const auto& layer=menu_scene("radio");
	// The arm enters from the left. Clip each row independently at the viewport edge.
	for(int y=0;y<80;++y)for(int x=std::max(0,-dx);x<102;++x){
		int i=y*screen_w+x;
		blend_layer_pixel(out[i+dx],layer[i]);
	}
}
void overlay_art(uint32_t* out,const std::vector<uint32_t>& layer,int dy=0) {
	// CoreGraphics supplies premultiplied ARGB.
	const int offset=dy*screen_w;
	const int end=int(layer.size())-std::max(0,offset);
	for(int i=std::max(0,-offset);i<end;++i) {
		const uint32_t src=layer[i];
		blend_layer_pixel(out[i+offset],src);
	}
}
std::map<int,port3ds::MapPreview> slot_maps;

void draw_saved_detail(Canvas& cv,int id) {
	const int center=load_x(588), side=load_y(247)-load_y(144);
	const int left=center-side/2, top=load_y(144), width=load_x(698)-load_x(479);
	const auto blue=0xffaec2efu, white=0xfff0f3ffu;
	const auto& info=save_info[id];
	const auto& thumb=thumbnails[id];
	cv.fill_rect(left,top,left+side,top+side,0xff000000u);
	card_edge(cv,left-1,top-1,left+side,top+side,false,false);
	if(thumb.stamp) {
		for(int y=0;y<side;++y) for(int x=0;x<side;++x)
			cv.px[(top+y)*screen_w+left+x]=thumb.pixels[(y*128/side)*128+x*128/side]|0xff000000u;
	} else plain_center(cv,field_font,"No preview",center,top+side/2-9,blue);

	auto it=slot_maps.find(id);
	if(it==slot_maps.end()) {
		it=slot_maps.emplace(id,port3ds::MapPreview{}).first;
		if(!port3ds::Engine::saved_map_info(slot_path(id).c_str(),it->second)) it->second={};
	}
	const auto& map=it->second;
	auto mission=port3ds::campaign::index(info.scenario);
	std::string name=mission<port3ds::campaign::count?port3ds::campaign::missions[mission].title:map.title;
	if(name.empty()) name=port3ds::SaveSlots::mission(info);
	const Font& caption=inset()?field_font:title_note;
	plain_center(cv,caption,fit_text(caption,name,width),center,top+side+2,white);
	std::string description=map.description;
	if(description.empty() && mission<port3ds::campaign::count) description=orbit::synopsis(mission);
	// Some maps prefix their prose with a recommended player count.
	if(description.find("Suggested Players:")==0) {
		auto start=description.find_first_not_of(" 0123456789-+",18);
		description=start==std::string::npos?"":description.substr(start);
	}
	std::istringstream words(description);
	std::string word,line;
	const int step=inset()?13:12;
	int y=top+side+step+4;
	const int time_y=load_y(310);
	while(words>>word) {
		auto next=line.empty()?word:line+" "+word;
		if(title_note.width(next)>width && !line.empty()) {
			if(y+2*step>time_y || y>=top+side+3*step+4) {line=fit_text(title_note,next,width);break;}
			plain_center(cv,title_note,line,center,y,blue);
			y+=step; line.clear();
		}
		line=fit_text(title_note,line.empty()?word:line+" "+word,width);
	}
	plain_center(cv,title_note,line,center,y,blue);
	char played[32];
	unsigned sec=uint64_t(info.frame)*42/1000;
	std::snprintf(played,sizeof played,"%u:%02u:%02u",sec/3600,sec/60%60,sec%60);
	plain_center(cv,caption,std::string("Played:  ")+played,center,time_y,white);
}
void draw_picker(uint32_t* out) {
	Canvas cv{out,screen_w,screen_h};
	const auto& panels=menu_scene("load");
	if(game) std::copy(panels.begin(),panels.end(),out);
	else {
		cv.clear(0xff000000u);
		overlay_art(out,panels);
	}
	plain_center(cv,title_race,saving_list?"Save Game":"Saved Games",screen_w/2,load_y(60)-title_race.height()/2,0xffb5ccf7u);
	const int left=load_x(166);
	const Font& heading=inset()?classic:load_heading;
	const Font& detail=inset()?field_font:title_note;
	const auto blue=0xffb5ccf7u;
	const int count=card_count(), x=bar_x();
	if(!count) {
		plain_center(cv,title_episode,"No saved games",(left+x)/2,load_y(226),blue);
	} else {
		for(int j=scroll;j<std::min(count,scroll+slot_rows);++j) {
			int id=occupied[j], y=list_top()+(j-scroll)*slot_height();
			bool active=j==cards.first;
			bool hot=mouse_y>=y && mouse_y<y+slot_height() && mouse_x>=load_x(158) && mouse_x<x-6;
			auto upper=active?0xff32b52bu:hot?0xffd5e5ffu:blue;
			auto lower=active?0xffbaff67u:0xfff0f4ffu;
			const auto& info=save_info[id];
			plain_text(cv,heading,fit_text(heading,saves[id],x-left-10),left,y,upper);
			char date[32]{};
			const std::time_t stamp=std::time_t(info.saved_at);
			if(stamp>0) if(auto local=std::localtime(&stamp)) std::strftime(date,sizeof date,"%Y-%m-%d %H:%M",local);
			const int date_x=x-10-detail.width(date);
			plain_text(cv,detail,date,date_x,y+slot_height()/2,lower);
			plain_text(cv,detail,fit_text(detail,port3ds::SaveSlots::mission(info),date_x-left-8),left,y+slot_height()/2,lower);
		}
		draw_scroll(cv,load_bar(),scroll);
		draw_saved_detail(cv,occupied[cards.first]);
	}
	finish_dialog(out,true);
	for(const auto& b:{picker_left_button(),picker_button(false),picker_button(true)}) {
		if(!count && (b.label=="Load" || b.label=="Overwrite"))
			plain_center(cv,classic,b.label,(b.x0+b.x1)/2,(b.y0+b.y1-classic.height())/2,0xff59604eu);
		else draw_classic_label(cv,b,over_button(b));
	}
	if(!game)overlay_art(out,load_art.rim);
}

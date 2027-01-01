// Included inside App. Statistics come from the frozen simulation at match end.
string_table_data faction_names;
// Samples belong to this session. A loaded game starts a new series.
struct ChartPoint{
	unsigned frame;
	std::array<std::array<unsigned,4>,8> values{};
};
std::vector<ChartPoint> history;
bool show_chart=false;
void record_scores(bool final=false){
	if(!game || game->watching)return;
	const unsigned frame=engine->frame();
	if(!history.empty() && (history.back().frame==frame || (!final && frame<history.back().frame+120)))return;
	const auto& st=game->st();
	ChartPoint point{frame};
	for(unsigned i=0;i<8;i++){
		auto combat=engine->combat_score(i);
		auto resources=unsigned(std::max(0,st.total_minerals_gathered[i])+std::max(0,st.total_gas_gathered[i]));
		unsigned total=resources+combat.unit_points+combat.building_points+std::max(0,st.unit_score[i])+std::max(0,st.building_score[i]);
		point.values[i]={total,unsigned(st.completed_non_building_counts[i]),unsigned(st.completed_building_counts[i]),resources};
	}
	history.push_back(point);
}
int result_tab=0;
float bar_progress=0;
void select_score_tab(int tab) {
	result_tab=tab;
	bar_progress=0;
}
unsigned result_actions=0;
bool replay_failed=false;
std::string result_picture() const {
	return std::string("result-")+"ztp"[game->race]+(victory?'v':'d');
}
void save_replay() {
	if(!items[0].enabled) return;
	const auto dir=user_dir+"replays/";
	mkdir(dir.c_str(),0755);
	auto now=std::time(nullptr);
	char date[40]{};
	std::strftime(date,sizeof date,"%Y-%m-%d %H-%M-%S",std::localtime(&now));
	std::string name=current_mission<port3ds::campaign::count?
		port3ds::campaign::missions[current_mission].title:race_label(game->race)+" custom";
	std::replace(name.begin(),name.end(),'/','-');
	const auto base=dir+date+"  "+name+(victory?"  Victory":"  Defeat");
	std::string path=base+".ob3";
	struct stat info{};
	for(int n=2;stat(path.c_str(),&info)==0;++n) path=base+" ("+std::to_string(n)+").ob3";
	replay_failed=!engine->save_game(path.c_str(),{},now);
	if(!replay_failed) {
		items[0].label="Replay Saved";
		items[0].enabled=false;
	}
	selected=1;
}
int score_top=0,score_count=0;
static constexpr int score_visible=7;
ScrollBar score_bar() const {
	return {screen_w-53,89,354,score_visible,std::max(0,score_count-score_visible)};
}
MenuItem score_tab(int i) const {
	static const char* names[]={"Overview","Units","Structures","Resources"};
	return top_tab(names[i],i,4,176,58,19);
}
struct ScoreRow {
	unsigned race,color,apm,player;
	std::string name,force;
	std::array<unsigned,4> values;
};
std::vector<ScoreRow> score_rows() const {
	const auto& st=game->st();
	std::vector<ScoreRow> rows;
	for(unsigned i=0;i<8;++i) {
		const auto& p=st.players[i];
		const auto& stats=final_snapshot.players[i];
		if(i && !stats.ai && !stats.live && !st.total_non_buildings_ever_completed[i] &&
		   !st.total_buildings_ever_completed[i] && !st.unit_score[i] && !st.building_score[i]) continue;
		ScoreRow row{};
		row.player=i;row.race=std::min(2u,unsigned(p.race));
		row.color=unsigned(p.color)%12;
		row.name=i?"Computer "+std::to_string(i):username;
		row.force=race_label(row.race);
		if(current_mission<port3ds::campaign::count) {
			// network.tbl groups campaign names by edition, race and player colour.
			static const unsigned first[]={37,29,45};
			const unsigned id=first[row.race]+row.color+(port3ds::campaign::missions[current_mission].brood?116:0);
			const auto& table=faction_names.data;
			if(i && row.color<8 && table.size()>2 && id<=unsigned(table[0]|table[1]<<8))
				row.name=faction_names[id].c_str();
			if(p.force>0 && p.force<=4) {
				std::string name=st.game->forces[p.force-1].name.c_str();
				name.erase(std::remove_if(name.begin(),name.end(),[](unsigned char c){return c<32;}),name.end());
				if(i && (name=="unused" || name=="Unused")) continue;
				if(!name.empty()) row.force=name;
			}
		}
		if(!i && final_snapshot.frame) row.apm=unsigned(result_actions*60000ull/(42ull*final_snapshot.frame));
		const auto combat=engine->combat_score(i);
		unsigned units=std::max(0,st.unit_score[i])+combat.unit_points;
		unsigned buildings=std::max(0,st.building_score[i])+combat.building_points;
		unsigned minerals=std::max(0,st.total_minerals_gathered[i]),gas=std::max(0,st.total_gas_gathered[i]);
		unsigned resources=minerals+gas;
		switch(result_tab) {
		case 1: row.values={unsigned(st.total_non_buildings_ever_completed[i]),combat.kills,unsigned(st.completed_non_building_counts[i]),units}; break;
		case 2: row.values={unsigned(st.total_buildings_ever_completed[i]),combat.razed,unsigned(st.completed_building_counts[i]),buildings}; break;
		case 3: row.values={minerals,gas,unsigned(std::max(0,stats.minerals+stats.gas)),resources}; break;
		default: row.values={units,buildings,resources,units+buildings+resources}; break;
		}
		rows.push_back(row);
	}
	return rows;
}
void draw_results(uint32_t* out) {
	Canvas cv{out,screen_w,screen_h};
	cv.clear(0);
	const int right=screen_w-26, start=211+inset()/2, col=(right-start)/4;
	const auto pale=0xffbbc9f5u,white=0xfff0f3ffu;
	auto shade=[&](int x,int y,int r,int b,uint32_t alpha) {
		for(int j=y;j<b;++j) std::fill(out+j*screen_w+x,out+j*screen_w+r,alpha<<24);
	};
	auto letters=[&](const MenuItem& b,const Font& font,bool hot) {
		const int x=(b.x0+b.x1-font.width(b.label))/2, y=(b.y0+b.y1-font.height())/2;
		const auto green=0xffb7f36bu;
		plain_text(cv,font,b.label,x,y,!b.enabled?pale:hot?green:0xff62ac30u);
		if(b.enabled && !hot) plain_text(cv,font,lang::initial(b.label),x,y,green);
	};
	const int edge=screen_w-19, step=load_x(348)-18;
	shade(19,58,edge,369,140);
	shade(19,369,step,447,140);
	plain_center(cv,title_race,title,97,30,white);
	for(int i=0;i<4;++i) {
		const auto tab=score_tab(i);
		if(i!=result_tab) shade(tab.x0,tab.y0,tab.x1,tab.y1,140);
		else draw_tab_face(cv,tab,true);
		letters(tab,title_episode,i==result_tab || over_button(tab));
	}
	const auto rows=score_rows();
	static const uint32_t colors[]={0xffed3627,0xff2866fa,0xff21bba7,0xffab52cd,0xffff871c,0xffac7153,
		0xffdedede,0xffe9cf26,0xff319738,0xffefb8b8,0xff88a2df,0xff84e674};
	if(history.size()>1)plain_text(cv,field_font,show_chart?"G   Show table":"G   Show graph",40,416,0xffb7f36bu);
	if(show_chart && history.size()>1){
		static const char* titles[]={"Total score","Active units","Standing structures","Resources collected"};
		plain_text(cv,title_episode,titles[result_tab],40,75,white);
		const int l=192,r=edge-26,base=334,h=211;
		unsigned top=1;
		for(auto& point:history)for(auto& row:rows)top=std::max(top,point.values[row.player][result_tab]);
		for(int j=0;j<=4;j++){
			int y=base-j*h/4;
			cv.line(l,y,r,y,0xff384354u);
			plain_text(cv,field_font,std::to_string(top*j/4),l,y-17,pale);
		}
		int y=106;
		for(const auto& row:rows){
			const auto color=colors[row.color];
			cv.fill_rect(39,y+6,47,y+14,color);
			plain_text(cv,field_font,fit_text(field_font,row.name,130),53,y,white);y+=29;
			int x0=l,y0=base;
			for(auto& point:history){
				int x=l+int(uint64_t(point.frame-history.front().frame)*(r-l)/(history.back().frame-history.front().frame));
				int v=base-int(uint64_t(point.values[row.player][result_tab])*h/top);
				if(&point!=&history.front())cv.line(x0,y0,x,v,color,2);
				x0=x;y0=v;
			}
		}
		for(unsigned i=0;i<=4;++i){
			unsigned t=(history.front().frame+i*(history.back().frame-history.front().frame)/4)*42/1000;
			char stamp[24];std::snprintf(stamp,sizeof stamp,"%u:%02u",t/60,t%60);
			plain_center(cv,field_font,stamp,l+i*(r-l)/4,341,pale);
		}
	}else{
	static const char* headers[][4]={
		{"Units","Structures","Resources","Total Score"},
		{"Produced","Kills","Remaining","Unit Score"},
		{"Built","Razed","Remaining","Build Score"},
		{"Minerals","Gas","Unspent","Res. Score"}};
	plain_text(cv,field_font,"APM",start-38,64,pale);
	for(int c=0;c<3;++c)
		plain_center(cv,field_font,headers[result_tab][c],start+col*c+col/2,64,pale);
	const int total_x=start+3*col+5;
	plain_text(cv,field_font,headers[result_tab][3],total_x,64,white);
	unsigned peak[3]={1,1,1};
	for(auto& row:rows) for(int c=0;c<3;++c) peak[c]=std::max(peak[c],row.values[c]);
	const float fill=bar_progress*(2-bar_progress);
	const auto bar=score_bar();
	if(bar.limit) draw_scroll(cv,bar,score_top);
	int y=86;
	for(int i=score_top;i<std::min(score_count,score_top+score_visible);++i) {
		const auto& row=rows[i];
		const auto color=colors[row.color];
		plain_text(cv,title_episode,fit_text(title_episode,row.name,start-(i!=0?48:80)),36,y,white);
		if(i==0) plain_center(cv,field_font,std::to_string(row.apm),start-22,y+9,pale);
		static const UnitTypes icons[]={UnitTypes::Zerg_Hydralisk,UnitTypes::Terran_Marine,UnitTypes::Protoss_Zealot};
		const auto& px=portrait_pixels(game->st().game->unit_types.vec[unsigned(icons[row.race])].portrait);
		if(!px.empty()) for(int v=0;v<14;v++) for(int u=0;u<26;u++)
			out[(y+20+v)*screen_w+33+u]=pixel555(px[(12+v*2)*60+4+u*2]);
		cv.fill_rect(29,y+4,31,y+34,color);
		plain_text(cv,title_note,fit_text(title_note,row.force,start-(i!=0?68:102)),63,y+18,pale);
		for(int c=0;c<3;++c) {
			const int x=start+c*col+4,r=x+col-9;
			const unsigned value=row.values[c];
			const int end=x+int(std::round((r-x)*fill*value/peak[c]));
			for(int j=0;j<18;++j)
				cv.fill_rect(x,y+9+j,end,y+10+j,scale_rgb(color,.85f-.52f*j/17));
			cv.polyline(chamfer_rect(x-1,y+8,r+1,y+28,3),color,1,1,true);
			plain_center(cv,field_font,std::to_string(value),(x+r)/2,y+9,white);
		}
		const auto total=std::to_string(row.values[3]);
		const int room=(bar.limit?bar.x:edge)-total_x-3;
		plain_text(cv,title_episode.width(total)<=room?title_episode:field_font,total,total_x,y+7,white);
		y+=39;
	}
	}
	unsigned secs=final_snapshot.frame*42/1000;
	char clock[48];
	std::snprintf(clock,sizeof clock,"Elapsed Time: %02u:%02u:%02u",secs/3600,secs/60%60,secs%60);
	plain_center(cv,field_font,clock,(24+step)/2,393,pale);
	overlay_art(out,menu_scene("game-footer"));
	if(replay_failed) plain_center(cv,field_font,"Replay save failed", (24+step)/2,419,0xffffafa5u);
	finish_dialog(out);
	for(int i=0;i<int(items.size());++i) {
		auto b=items[i];
		b.x0+=panel_shift(); b.x1+=panel_shift();
		letters(b,classic,(keyboard_focus?selected:hover)==i);
	}
}

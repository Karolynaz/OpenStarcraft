// Desktop-only presentation pass. Never touch simulation state or its RNG.
std::vector<uint8_t> hd_ground, hd_surface;
// Local coverage separates pools from isolated cliff pixels. Both liquids
// fade into their original banks using the same two sampling radii.
std::vector<int> surface_sum;
float surface_fraction(int x,int y,int radius) const {
	int l=std::max(0,x-radius),r=std::min(screen_w,x+radius+1);
	int top=std::max(0,y-radius),bottom=std::min(screen_h,y+radius+1);
	const auto* a=surface_sum.data()+top*(screen_w+1);
	const auto* b=surface_sum.data()+bottom*(screen_w+1);
	return float(b[r]-b[l]-a[r]+a[l])/((r-l)*(bottom-top));
}
static float surface_fade(float f){
	f=std::min(1.f,std::max(0.f,f));
	return f*f*(3-2*f);
}
struct Ruin { int x,y; unsigned id,start; };
std::vector<Ruin> ruins;

static float swell(int phase) {
	static const auto table=[] {
		std::array<float,256> v{};
		for(int i=0;i<256;++i)v[i]=std::sin(i*.0245436926f);
		return v;
	}();
	return table[phase&255];
}
bool hd_visible(int x,int y) const {
	if(!map_pixel(x,y))return false;
	int wx=x+cam_x,wy=y+cam_y;
	if(wx<0 || wy<0 || wx>=map_w() || wy>=map_h())return false;
	return view->fog_player<0 || !(st().tiles[wy/32*st().game->map_tile_width+wx/32].visible & (1<<view->fog_player));
}
// World-space noise keeps the crust anchored while molten material slides below it.
static unsigned lava_hash(unsigned u,unsigned v){
	unsigned h=u*374761393u+v*668265263u;
	return (h^(h>>13))*1274126177u;
}
static float rock(float x,float y,float step){
	auto sample=[](int u,int v){return (lava_hash(u,v)>>24)/255.f-.5f;};
	x/=step; y/=step;
	int u=int(std::floor(x)),v=int(std::floor(y));
	float a=surface_fade(x-u),b=surface_fade(y-v);
	return (1-b)*((1-a)*sample(u,v)+a*sample(u+1,v))+b*((1-a)*sample(u,v+1)+a*sample(u+1,v+1));
}
uint32_t lava_pixel(int u,int v,float edge,uint32_t original) const {
	float time=anim_ms*.001f;
	float grain=rock(u,v,1),ridge=rock(u,v,6);
	float warp=rock(u,v,17);
	float stream=rock(u+warp*9-time*3.2f,v-time*1.65f,10);
	float channel=rock(.8f*u+.6f*v+ridge*6,.8f*v-.6f*u+warp*8,26)+.39f*ridge+.19f*stream;
	float distance=std::abs(channel);
	float heat=surface_fade(1-distance*9);
	float rim=surface_fade(1-distance*4.4f);
	auto stone=mix(0xff211d21,0xff625d61,.39f+.55f*ridge+.28f*grain+.32f*warp);
	auto bed=mix(stone,0xff862208,rim);
	auto molten=mix(0xffe44508,0xffffbf46,surface_fade(.46f+stream*1.4f+grain*.11f));
	auto color=mix(bed,molten,heat);
	// Stagger little blisters in the hot seams. A widening rim breaks and fades.
	int cell=40;
	unsigned seed=lava_hash(u/cell,v/cell);
	unsigned age=(anim_ms+seed%6107)%6107;
	if(age<690 && heat>.12f){
		float dx=u%cell-int(6+seed%28),dy=(v%cell-int(6+(seed>>10)%28))*1.28f;
		float life=age/690.f,radius=1+life*3.6f;
		float d=std::sqrt(dx*dx+dy*dy);
		float fade=surface_fade(life*6)*surface_fade((1-life)*3);
		float lip=surface_fade(1-std::abs(d-radius)*.75f);
		color=mix(color,0xff611809,heat*fade*surface_fade(radius-d));
		color=mix(color,0xffffe697,heat*fade*lip);
	}
	return mix(original,color,edge);
}
void hd_terrain(const uint32_t* pal,int t) {
	enum { dry, water, magma, organic, bank_detail };
	auto& game=*st().game;
	int set=game.tileset_index;
	bool demo=showcase(),has_liquid=false;
	hd_surface.assign(frame8.size(),dry);
	// Classify the original terrain before sprites, fog and the console.
	for(int y=0;y<screen_h && y+cam_y<map_h();++y){
		int wy=y+cam_y;
		for(int x=0;x<screen_w && x+cam_x<map_w();){
			int wx=x+cam_x, end=std::min(screen_w,x+32-wx%32);
			int tile=wy/32*game.map_tile_width+wx/32;
			auto group=game.gfx_tiles[tile].group_index();
			bool creep=st().tiles[tile].flags & tile_t::flag_has_creep;
			bool coast=set==0 || set==4 || set==7;
			if(!creep && !coast && set!=3){x=end;continue;}
			for(;x<end;++x){
				int i=y*screen_w+x,k=hd_ground[i];
				auto c=pal[k];
				int r=c>>16&255,g=c>>8&255,b=c&255;
				if(creep && b>=g && r>g)hd_surface[i]=organic;
				else if(set==3 && !creep){
					// Ashworld groups 14/15 are open lava. On boundary tiles
					// keep the cliff face and its baked reflections intact.
					bool bank=group>=48 && group<116;
					if(group==14 || group==15 || (bank && ((r<35 && g<29 && b<36) ||
						(r>60 && r>g*2 && r>b*2)))){
						hd_surface[i]=magma;
						has_liquid=true;
					}else if(bank)hd_surface[i]=bank_detail;
				}
				else if(coast && (group==6 || group==7 || (b>r+10 &&
					((k>=1 && k<=5) || k==119 || (k>=203 && k<=205) || k==232 ||
					(set==4 && (k==231 || k==233)) || (set==7 && (k<=13 || k==192 || k==201 || k==217))))))
					{
					hd_surface[i]=(demo && wx>=512)?magma:water;
					has_liquid=true;
				}
			}
		}
	}
	if(set==3 && !has_liquid)return;
	if(has_liquid){
		int stride=screen_w+1;
		surface_sum.resize(stride*(screen_h+1));
		std::fill_n(surface_sum.begin(),stride,0);
		for(int y=0;y<screen_h;++y){
			int* row=surface_sum.data()+(y+1)*stride;
			row[0]=0;
			int count=0;
			for(int x=0;x<screen_w;++x){
				auto kind=hd_surface[y*screen_w+x];
				count+=kind==water || kind==magma;
				row[x+1]=row[x+1-stride]+count;
			}
		}
	}
	for(int y=0;y<screen_h;++y)for(int x=0;x<screen_w;++x){
		int i=y*screen_w+x,kind=hd_surface[i];
		if(!kind || frame8[i]!=hd_ground[i] || !hd_visible(x,y))continue;
		auto& c=rgba[i];
		int u=x+cam_x,v=y+cam_y;
		float a=swell(4*u+7*v+t), b=swell(3*u-11*v-t/2);
		if(kind==organic){
			float pulse=swell(2*u+3*v+t/3+int(16*b));
			if(x>0 && pulse>.74f && hd_surface[i-1]==organic)c=mix(c,pal[hd_ground[i-1]],(pulse-.74f)*1.6f);
			c=scale_rgb(c,1+.065f*pulse);
		}else if(kind==magma || kind==bank_detail){
			float edge=surface_fade((surface_fraction(x,y,3)-.35f)*1.9f)
			          *surface_fade((surface_fraction(x,y,11)-.32f)*1.65f);
			// Fill holes from individual ash flecks inside otherwise continuous lava.
			if(kind==bank_detail)edge*=surface_fade((surface_fraction(x,y,2)-.42f)*2.6f);
			if(edge>0)c=lava_pixel(u,v,edge,c);
		}else{
			float edge=surface_fade((surface_fraction(x,y,3)-.45f)*2);
			if(edge==0)continue;
			float depth=surface_fade((surface_fraction(x,y,11)-.42f)*1.75f);
			float weight=edge*surface_fade(depth*3);
			// Fractional offsets keep individual texels from jumping as waves turn.
			float drift=swell(2*u+5*v+t/2);
			float ripple=swell(u+13*v+t+int(21*drift));
			float cross=swell(3*u-8*v-t/2+int(17*drift));
			float dx=(.54f*ripple+.32f*cross)*weight*depth;
			float dy=(.26f*drift-.17f*ripple)*weight*depth;
			int sx=dx<0?-1:1,sy=dy<0?-1:1;
			auto sample=[&](int ox,int oy){
				int q=i+oy*screen_w+ox;
				return x+ox>=0 && x+ox<screen_w && y+oy>=0 && y+oy<screen_h &&
					hd_surface[q]==water ? pal[hd_ground[q]] : c;
			};
			c=mix(mix(c,sample(sx,0),std::abs(dx)),
			      mix(sample(0,sy),sample(sx,sy),std::abs(dx)),std::abs(dy));
			c=scale_rgb(c,1+weight*(.045f*ripple+.035f*cross));
			float crest=surface_fade((ripple+.55f*cross-1.09f)*2.2f);
			float wash=swell(int(102*depth)-t+int(27*drift));
			float foam=(1-depth)*(.095f+.085f*wash+.03f*ripple);
			c=mix(c,0xffa4cfe5,weight*(foam+.085f*depth*crest));
		}
	}
}

void draw_hd(const uint32_t* pal) {
	int t=int(anim_ms/15);
	hd_terrain(pal,t);
	Canvas cv{rgba,screen_w,screen_h};
	auto glow=[&](int x,int y,int r,uint32_t color,float opacity,bool ground=false){
		for(int j=-r;j<=r;++j)for(int k=-r;k<=r;++k){
			int d=k*k+j*j;
			if(d>=r*r || !hd_visible(x+k,y+j))continue;
			int i=(y+j)*screen_w+x+k;
			if(ground && frame8[i]!=hd_ground[i])continue;
			float w=1-float(d)/(r*r);
			cv.blend(x+k,y+j,color,w*w*opacity);
		}
	};
	auto smoke=[&](int x,int y,float amount){
		for(int j=0;j<7;++j){
			float p=((t+19*j+cam_x+x)%133)/133.f;
			glow(x+int(p*(9+4*swell(t+32*j))),y-int(30*p),4+int(10*p),0xffbbc1bd,amount*p*(1-p));
		}
	};
	unsigned now=engine.frame();
	for(auto* u:ptr(st().dead_units)){
		if(!u->sprite || !view->ut_building(u) || !view->u_grounded_building(u))continue;
		auto pos=u->sprite->position;
		if(!hd_visible(pos.x-cam_x,pos.y-cam_y))continue;
		auto id=view->get_unit_id_32(u).raw_value;
		if(std::none_of(ruins.begin(),ruins.end(),[&](const Ruin& r){return r.id==id;})){
			if(ruins.size()>=96)ruins.erase(ruins.begin());
			ruins.push_back({pos.x,pos.y,id,now});
		}
	}
	ruins.erase(std::remove_if(ruins.begin(),ruins.end(),[&](const Ruin& r){return now-r.start>=1100;}),ruins.end());
	for(auto r:ruins){
		int x=r.x-cam_x,y=r.y-cam_y;
		if(!hd_visible(x,y) || (st().tiles[r.y/32*st().game->map_tile_width+r.x/32].flags & tile_t::flag_occupied))continue;
		float age=(now-r.start)*.042f,fade=std::min(1.f,(1100-(now-r.start))/180.f);
		for(int j=0;j<37;++j){
			int dx=(j*31%49)-24,dy=(j*19%29)-14;
			glow(x+dx,y+dy,13,0xff100c0b,.48f*fade,true);
		}
		for(int j=0;j<41;++j){
			int px=x+(j*31%51)-25,py=y+(j*19%27)-13;
			glow(px,py,3+j%5,0xff151418,fade,true);
			glow(px-1,py-2,2+j%3,0xff827161,.76f*fade,true);
		}
		float fire=std::max(0.f,1-age/16);
		if(fire>0){
			for(int j=0;j<7;++j){
				int px=x+j*13%39-17+j,py=y+j*7%15-7;
				glow(px,py,11,0xfff34708,.75f*fire,true);
				for(int h=0;h<10+5*swell(t*4+j*72);++h)
					glow(px+int(2*swell(t*4+h*7+j*46)),py-h,5-h/4,h<5?0xffffc047:0xffff580e,fire*.76f,true);
			}
			smoke(x,y-8,fire);
		}
	}
	for(auto* u:ptr(st().visible_units)){
		if(!u->sprite || view->unit_dying(u) || !view->u_completed(u))continue;
		bool mineral=view->unit_is_mineral_field(u);
		if(!mineral && !view->u_grounded_building(u))continue;
		int x=u->sprite->position.x-cam_x,y=u->sprite->position.y-cam_y;
		if(!hd_visible(x,y) || (view->fog_player>=0 && !(u->sprite->visibility_flags&(1<<view->fog_player))))continue;
		int seed=(x+cam_x)*7+(y+cam_y)*11;
		if(mineral){
			int tick=t+seed;
			float alpha=std::max(0.f,1-std::abs(tick%165-24)/24.f);
			if(alpha<=0)continue;
			int px=x+(tick/165*19+seed)%35-17;
			for(int py=y-22;py<y+10;++py){
				if(!hd_visible(px,py))continue;
				auto c=rgba[py*screen_w+px];
				if(int(c&255)<100 || int(c&255)<int(c>>16&255)+45)continue;
				glow(px,py,9,0xff75eaff,alpha*.6f);
				for(int j=-5;j<=5;++j){
					float f=alpha*(1-std::abs(j)/6.f);
					glow(px+j,py,1,0xffffffff,f);
					glow(px,py+j,1,0xffffffff,f);
				}
				break;
			}
		}else if(view->unit_race(u)==race_t::protoss){
			float power=.5f+.5f*swell(t+seed);
			int w=u->unit_type->placement_size.x/2,h=u->unit_type->placement_size.y/2;
			for(int j=y-h-12;j<y+h;++j)for(int k=x-w;k<x+w;++k){
				if(!hd_visible(k,j))continue;
				int i=j*screen_w+k;
				auto& c=rgba[i];
				if(frame8[i]!=hd_ground[i] && (c&255)>90 && (c&255)>(c>>16&255)+40)
					c=mix(c,0xffacffff,power*.68f);
			}
			glow(x,y-h/2,18,0xff46dcff,.35f*power);
		}else if(view->unit_race(u)==race_t::terran){
			auto id=u->unit_type->id;
			bool factory=id==UnitTypes::Terran_Factory;
			if(factory || id==UnitTypes::Terran_Supply_Depot){
				int fx=x-(factory?4:0),fy=y-(factory?24:20);
				glow(fx,fy,8,0xff040609,1);
				for(int blade=0;blade<4;++blade)for(int d=1;d<=5;++d){
					int angle=t*3+blade*64+d*2;
					glow(fx+int(d*swell(angle)),fy+int(d*.7f*swell(angle+64)),2,0xff90969c,.78f);
				}
				smoke(x+(factory?18:-20),y-(factory?46:17),.8f);
			}
			int lx=x+u->unit_type->placement_size.x/4;
			float a=.24f+.76f*std::max(0.f,swell(t*2+seed));
			glow(lx,y,6,0xffff320c,a*.52f);
			glow(lx,y,2,0xffffad46,a);
		}
	}
}

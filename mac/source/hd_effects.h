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
// The demo has only Badlands terrain. Sample paired Ashworld tiles for its
// second inlet so the same embers and dark crust appear in both maps.
std::vector<uint8_t> ash_tiles;
uint8_t ash_indices[16]{};
void prepare_ash(){
	a_vector<uint8_t> cv5;
	assets.load(cv5,"Tileset/AshWorld.cv5");
	for(int variant=0;variant<16;++variant){
		unsigned pair[2];
		for(int side=0;side<2;++side){
			size_t at=(14+side)*52+20+2*variant;
			pair[side]=cv5.at(at)+256u*cv5.at(at+1);
		}
		if(!pair[0] || !pair[1])continue;
		size_t start=ash_tiles.size();
		ash_tiles.resize(start+64*32);
		for(int side=0;side<2;++side)
			draw_tile(assets.tilesets[3],pair[side],ash_tiles.data()+start+side*32,64,0,0,32,32);
	}
}
uint32_t ash_pixel(int u,int v) const {
	unsigned tile=(unsigned(u/64)*374761393u+unsigned(v/32)*668265263u);
	tile=(tile^(tile>>13))*1274126177u;
	size_t pos=(tile%(ash_tiles.size()/2048))*2048+(v%32)*64+u%64;
	int k=ash_tiles[pos];
	auto* p=&assets.tilesets[3].wpe[(k<16?ash_indices[k]:k)*4];
	return rgb(p[0],p[1],p[2]);
}
static bool water_color(int set,size_t group,int k,int red,int blue){
	// Use the same palette on open water and on mixed shore tiles. Some
	// Twilight shades differ by only eight levels between red and blue.
	if(set==7)return (k>=1 && k<=13) || k==192 || k==200 || k==201 || k==216 || k==217 || k==220;
	// Ice has both frozen flats (6/7) and two levels of open water.
	if(set==6){
		bool lake=group==12 || group==13 || group==22 || group==23 || (group>=360 && group<416);
		return lake && ((k>=1 && k<=13) || k==66 || k==119 || k==223 || k==227);
	}
	// Preserve the existing Badlands and Jungle mask.
	return group==6 || group==7 || (blue>red+10 && ((k>=1 && k<=5) || k==119 ||
	       (k>=203 && k<=205) || k==232 || (set==4 && (k==231 || k==233))));
}
void hd_terrain(const uint32_t* pal,int t) {
	enum { dry, water, magma, crust };
	auto& game=*st().game;
	int set=game.tileset_index;
	bool demo=showcase(),has_liquid=false;
	if(demo && ash_tiles.empty())prepare_ash();
	hd_surface.assign(frame8.size(),dry);
	// Classify the original terrain before sprites, fog and the console.
	for(int y=0;y<screen_h && y+cam_y<map_h();++y){
		int wy=y+cam_y;
		for(int x=0;x<screen_w && x+cam_x<map_w();){
			int wx=x+cam_x, end=std::min(screen_w,x+32-wx%32);
			int tile=wy/32*game.map_tile_width+wx/32;
			bool creep=st().tiles[tile].flags & tile_t::flag_has_creep;
			bool coast=set==0 || set==4 || set==6 || set==7;
			auto group=game.gfx_tiles[tile].group_index();
			if(creep || (!coast && set!=3)){x=end;continue;}
			for(;x<end;++x){
				int i=y*screen_w+x,k=hd_ground[i];
				bool liquid=coast && water_color(set,group,k,pal[k]>>16&255,pal[k]&255);
				bool inlet=demo && x+cam_x>=512 && liquid && !ash_tiles.empty();
				if(!hd_effects){
					// Keep the showcase lava visible for a like-for-like comparison.
					if(inlet && frame8[i]==k && hd_visible(x,y))rgba[i]=ash_pixel(x+cam_x,wy);
					continue;
				}
				auto c=inlet?ash_pixel(x+cam_x,wy):pal[k];
				int r=c>>16&255,g=c>>8&255,b=c&255;
				if(set==3 || inlet){
					if(r>60 && r>g*2 && r>b*2)hd_surface[i]=magma;
					else if(inlet || (r<65 && g<41 && b<41))hd_surface[i]=crust;
					has_liquid=true;
				}else if(liquid){
					hd_surface[i]=water;
					has_liquid=true;
				}
			}
		}
	}
	if(!hd_effects || !has_liquid)return;
	{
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
		if(kind==magma || kind==crust){
			if(demo)c=ash_pixel(u,v);
			float density=surface_fraction(x,y,3);
			if(!density)continue;
			float area=surface_fade((surface_fraction(x,y,11)-.012f)*15);
			float core=surface_fade((density-.025f)*4.5f);
			float ember=.5f+.5f*swell(3*u+5*v+t/2+int(35*swell(7*u-2*v+t)));
			if(kind==magma)c=mix(c,0xffff8426,area*core*(.14f+.26f*ember));
			else c=mix(c,0xffbb3408,area*core*(.09f+.12f*ember));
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

// Move the ridges in broad, overlapping waves. World coordinates
// keep the field continuous across tile boundaries and when the camera pans.
void hd_creep(const uint32_t* pal) {
	const int cols=st().game->map_tile_width, rows=st().game->map_tile_height;
	auto covered=[&](int x,int y){
		if(x<0 || y<0 || x>=cols || y>=rows)return false;
		const auto& tile=st().tiles[y*cols+x];
		return (tile.flags & tile_t::flag_has_creep) &&
			(view->fog_player<0 || !(tile.visible & (1<<view->fog_player)));
	};
	// Interpolate the phase as well as the texels for slow, smooth motion.
	auto wave=[](int phase,float fraction){
		return swell(phase)+(swell(phase+1)-swell(phase))*fraction;
	};
	const uint32_t creep_ms=uint32_t(uint64_t(anim_ms)*17/60); // 85% of the previous 1/3 rate
	const int a=creep_ms/13,b=creep_ms/18,c=creep_ms/31;
	const float fa=creep_ms%13/13.f,fb=creep_ms%18/18.f,fc=creep_ms%31/31.f;
	for(int ty=cam_y/32;ty<rows && ty*32<cam_y+screen_h;++ty){
		for(int tx=cam_x/32;tx<cols && tx*32<cam_x+screen_w;++tx){
			if(!covered(tx,ty))continue;
			const bool left=covered(tx-1,ty),right=covered(tx+1,ty);
			const bool top=covered(tx,ty-1),bottom=covered(tx,ty+1);
			// Adjacent tiles share the same corner weights, including concave edges.
			const bool tl=top && left && covered(tx-1,ty-1);
			const bool tr=top && right && covered(tx+1,ty-1);
			const bool bl=bottom && left && covered(tx-1,ty+1);
			const bool br=bottom && right && covered(tx+1,ty+1);
			const int x0=tx*32-cam_x,y0=ty*32-cam_y;
			for(int y=std::max(1,y0);y<std::min(screen_h-1,y0+32);++y){
				const int v=y+cam_y;
				const int ey=std::min(top?6:y-y0,bottom?6:y0+31-y);
				for(int x=std::max(1,x0);x<std::min(screen_w-1,x0+32);++x){
					const int i=y*screen_w+x;
					if(frame8[i]!=hd_ground[i] || !map_pixel(x,y))continue;
					// Protect silhouettes even where a sprite and the ground share a colour.
					auto clear=[&](int j){return frame8[j]==hd_ground[j];};
					if(!clear(i-1) || !clear(i+1) || !clear(i-screen_w) || !clear(i+screen_w))continue;
					const int u=x+cam_x;
					const int ex=std::min(left?6:x-x0,right?6:x0+31-x);
					const bool corner=(y-y0<16)?(x-x0<16?tl:tr):(x-x0<16?bl:br);
					const int cornerDist=corner?6:std::max(std::min(x-x0,x0+31-x),std::min(y-y0,y0+31-y));
					const float edge=surface_fade(std::min(cornerDist,std::min(ex,ey))/6.f);
					const float drift=wave(2*u-3*v+c,fc);
					const float curl=wave(3*u+2*v+a+int(30*swell(u+2*v)),fa);
					const float fold=wave(3*v-2*u+b+int(24*swell(2*u-v)),fb);
					const float dx=edge*(1.3f*curl+.6f*drift);
					const float dy=edge*(.96f*fold-.45f*drift);
					// Sample around the displaced position, including whole pixels.
					// Clamp only at the viewport, never at internal tile boundaries.
					const float px=std::min(float(screen_w-1),std::max(0.f,x+dx));
					const float py=std::min(float(screen_h-1),std::max(0.f,y+dy));
					const int ix=std::min(int(px),screen_w-2),iy=std::min(int(py),screen_h-2);
					const auto* src=hd_ground.data()+iy*screen_w+ix;
					const float fx=px-ix,fy=py-iy;
					rgba[i]=mix(mix(pal[src[0]],pal[src[1]],fx),
						mix(pal[src[screen_w]],pal[src[screen_w+1]],fx),fy);
				}
			}
		}
	}
}

static uint32_t terrain_hash(uint32_t x) {
	x^=x>>16; x*=0x7feb352du; x^=x>>15; x*=0x846ca68bu;
	return x^(x>>16);
}

struct SurfaceWind { uint64_t time_ms; float strength; };
static SurfaceWind surface_wind(uint32_t ms) {
	// One smooth gust per window, with a different onset and duration.
	// Integrate the speed boost so the drift never jumps or slides back.
	const uint32_t window=ms/12000, seed=terrain_hash(window+713u);
	const double start=2800+seed%4001, duration=3400+(seed>>16)%1601;
	const double t=std::max(0.,std::min(1.,(ms%12000-start)/duration));
	constexpr double tau=6.283185307179586;
	const double extra=t-std::sin(tau*t)/tau;
	const double boost=(1.-std::cos(tau*t))*1000./duration;
	return {uint64_t(ms)+window*1000ull+uint64_t(extra*1000.+.5),float(boost)};
}

// All sheets share the wind but keep their own positions and lifetimes.
void hd_drift(bool snow) {
	const auto wind=surface_wind(anim_ms);
	const uint32_t tint=snow?0xffeef8ff:0xffffd18a;
	auto powder=[&](int i){
		int k=hd_ground[i];
		if(snow)return k==81 || k==214 || k==215 || (k>=241 && k<=245);
		return (k>=211 && k<=214) || k==236;
	};
	const int cols=st().game->map_tile_width;
	const int xmax=std::min(screen_w,map_w()-cam_x)-3;
	const int ymax=std::min(screen_h,map_h()-cam_y)-3;
	for(int row=cam_y/76-1;row<=(cam_y+screen_h)/76+1;++row){
		for(int col=cam_x/208-2;col<=(cam_x+screen_w)/208+1;++col){
			uint32_t seed=terrain_hash(uint32_t(row)*65537u+uint32_t(col)+713u);
			unsigned period=7200+seed%3800;
			unsigned age=(wind.time_ms+terrain_hash(seed))%period;
			if(age>=6500)continue;
			float life=age/6500.f;
			float fade=surface_fade(life*4)*surface_fade((1-life)*3)*(1.f+.42f*wind.strength);
			float cx=col*208+int((seed>>8)%134)+life*172-cam_x;
			float cy=row*76+int((seed>>16)%60)-life*36-cam_y;
			if(cx<-120 || cx>xmax+120 || cy<-44 || cy>ymax+44)continue;
			// A broad veil with two finer threads travelling at different speeds.
			for(int strand=0;strand<3;++strand){
				unsigned h=terrain_hash(seed+strand);
				float length=strand?38+h%30:84+h%24;
				float width=strand?1.6f:5.5f;
				float mx=cx+(strand?int(h%56)-28+(life-.5f)*28:0);
				float my=cy+(strand==0?0:strand==1?-6:5);
				for(int x=std::max(2,int(mx-length));x<=std::min(xmax,int(mx+length));++x){
					float dx=x-mx;
					float along=1-dx*dx/(length*length);
					if(along<=0)continue;
					float bend=swell(int(h&255)+int(2*dx)+age/54);
					float mid=my-.21f*dx+2.2f*bend;
					float opacity=fade*along*along*(snow?(strand?.125f:.095f):(strand?.072f:.056f))*(1+.28f*bend);
					for(int y=std::max(2,int(mid-width));y<=std::min(ymax,int(mid+width));++y){
						int i=y*screen_w+x;
						if(!powder(i) || frame8[i]!=hd_ground[i] || !hd_visible(x,y))continue;
						int tile=(cam_y+y)/32*cols+(cam_x+x)/32;
						if(st().tiles[tile].flags & tile_t::flag_has_creep)continue;
						if(snow){
							auto group=st().game->gfx_tiles[tile].group_index();
							if(group==6 || group==7)continue;
						}
						// Follow the surface palette through mixed transition tiles.
						int nearby=powder(i-2)+powder(i+2)+powder(i-2*screen_w)+powder(i+2*screen_w);
						if(nearby<3)continue;
						float across=(y-mid)/width;
						float soft=std::max(0.f,1-across*across);
						float grain=swell(int(9*dx)+int(17*(y-my))+int(h&255));
						rgba[i]=mix(rgba[i],tint,opacity*soft*soft*(1+.32f*grain)*(nearby==4?1.f:.5f));
					}
				}
			}
		}
	}
}

// Small glints on the pale ridges of frozen ground. The phase and the next
// highlight are deterministic in map space, independent of scrolling and FPS.
void hd_ice(const uint32_t* pal) {
	const int cols=st().game->map_tile_width;
	const int right=std::min(screen_w,map_w()-cam_x);
	const int bottom=std::min(screen_h,map_h()-cam_y);
	auto frozen=[&](int x,int y){
		int tile=(cam_y+y)/32*cols+(cam_x+x)/32;
		auto group=st().game->gfx_tiles[tile].group_index();
		return (group==6 || group==7) && !(st().tiles[tile].flags & tile_t::flag_has_creep);
	};
	for(int row=cam_y/64;row*64<cam_y+bottom;++row){
		for(int col=cam_x/64;col*64<cam_x+right;++col){
			uint32_t seed=terrain_hash(937u+row*65537u+col);
			// Randomise the onset inside each window, leaving a quiet gap.
			unsigned period=6500+seed%3600;
			uint64_t local=uint64_t(anim_ms)+terrain_hash(seed);
			uint32_t h=terrain_hash(seed+uint32_t(local/period));
			int age=int(local%period)-int(h%(period-3000));
			int duration=1050+int((h>>16)%700);
			if(age<0 || age>=duration)continue;
			int cx=col*64+12+int(terrain_hash(h)%40)-cam_x;
			int cy=row*64+12+int(terrain_hash(h+1)%40)-cam_y;
			if(cx<8 || cy<8 || cx>=right-8 || cy>=bottom-8 || !frozen(cx,cy))continue;

			// Find the nearest bright facet using the untouched terrain only.
			int x=cx,y=cy,best=0;
			for(int j=-7;j<=7;++j)for(int k=-7;k<=7;++k){
				int index=hd_ground[(cy+j)*screen_w+cx+k];
				int light=pal[index]&255;
				if(light<100 || light>168)continue;
				int score=100+light-2*(j*j+k*k);
				if(score>best){best=score;x=cx+k;y=cy+j;}
			}
			if(!best || x<7 || y<4 || x>=right-7 || y>=bottom-4 ||
			   !frozen(x,y) || !hd_visible(x,y))continue;
			int center=y*screen_w+x;
			if(frame8[center]!=hd_ground[center])continue;
			float t=float(age)/duration;
			float strength=surface_fade(t/.42f)*surface_fade((1-t)/.58f);
			float slope=(h&1)?.26f:-.26f;
			for(int j=-3;j<=3;++j)for(int k=-6;k<=6;++k){
				int i=center+j*screen_w+k;
				if(frame8[i]!=hd_ground[i] || !frozen(x+k,y+j) || !hd_visible(x+k,y+j))continue;
				float u=k-(t-.42f)*4.f,v=j-slope*k;
				float streak=std::max(0.f,1-u*u/36.f-v*v*.65f);
				float core=std::max(0.f,1-u*u*.30f-v*v*.52f);
				float alpha=strength*(.23f*streak*streak+.53f*core*core);
				rgba[i]=mix(rgba[i],0xffe1f7ff,alpha);
			}
		}
	}
}

// Delay the same gust at each world position. Two soft fronts cross the
// meadow, with a quiet interval before the next gust.
float foliage_wind(int x,int y,int lag=0) const {
	int delay=5*x-2*y+int(110*swell(y+2*x/5)+62*swell(3*y+x/3));
	uint64_t local=uint64_t(anim_ms)+120000-delay-lag;
	unsigned seed=terrain_hash(unsigned(local/10000)+387);
	int age=int(local%10000)-int(seed%1900);
	if(age<=0 || age>=4600)return 0;
	float t=age/(3200.f+(seed>>16)%1400);
	float a=surface_fade(t*3)*surface_fade((.72f-t)*2.65f);
	float b=surface_fade((t-.45f)*4)*surface_fade((1-t)*3.5f);
	return (.68f+.32f*((seed>>8)&255)/255.f)*(a+.57f*b);
}

// Decode only the current frame and orientation. Zero denotes a transparent pixel.
std::vector<uint8_t> effect_mask;
void sprite_mask(const image_t* image,const grp_t::frame_t& frame){
	int width=frame.size.x;
	effect_mask.assign(width*frame.size.y,0);
	draw_frame(frame,view->i_flag(image,image_t::flag_horizontally_flipped),effect_mask.data(),width,0,0,width,frame.size.y);
}

void hd_foliage(const uint32_t* pal) {
	const auto& game=*st().game;
	int set=game.tileset_index;
	if(set==0 || set==4){
		// Follow the grass palette across the irregular dirt/grass transitions.
		auto blade=[&](int k){
			return set==0 ? k>=223 && k<=225 : k==202 || (k>=226 && k<=229);
		};
		for(int y=1;y<screen_h-1 && y+cam_y<map_h();++y){
			int wy=y+cam_y;
			for(int x=1;x<screen_w-1 && x+cam_x<map_w();++x){
				int i=y*screen_w+x,k=hd_ground[i];
				if(!blade(k) || frame8[i]!=k)continue;
				int wx=x+cam_x,tile=wy/32*game.map_tile_width+wx/32;
				float wind=foliage_wind(wx,wy);
				if(!wind || (st().tiles[tile].flags & tile_t::flag_has_creep) || !hd_visible(x,y))continue;
				int near=blade(hd_ground[i+1])+blade(hd_ground[i-1])+
					blade(hd_ground[i-screen_w])+blade(hd_ground[i+screen_w]);
				if(near<2)continue;
				// Alternating lit and shaded tips, travelling with the front.
				int phase=wx-wy/2-int(anim_ms/5)+int(22*swell(wy*3+wx)+9*swell(wy*7-wx));
				float ripple=swell(phase)+.36f*swell(phase*2+wy*3);
				float bend=wind*near*.25f;
				int src=hd_ground[i-1];
				auto c=blade(src)?mix(rgba[i],pal[src],.62f*bend):rgba[i];
				rgba[i]=scale_rgb(c,1+bend*(.04f+.13f*ripple));
			}
		}
	}
	// Reuse the visible tree's own frame as a silhouette. Bend from the
	// crown down, leaving the roots, shadow and foreground sprites in place.
	for(auto& item:view->sorted_sprites){
		auto* sprite=item.second;
		auto* image=sprite->main_image;
		if(!image || !image->grp || image->frame_index>=image->grp->frames.size())continue;
		unsigned id=unsigned(sprite->sprite_type->id);
		bool bush=id>=20 && id<=22;
		if(!bush && !(id>=23 && id<=30) && !(id>=85 && id<=89) &&
		   !(id>=395 && id<=399) && !(id>=442 && id<=445) && id!=64 && id!=65)continue;
		if(view->fog_player>=0 && !view->sprite_position_explored(sprite))continue;
		auto pos=view->get_image_map_position(image)-xy(cam_x,cam_y);
		auto& frame=image->grp->frames.at(image->frame_index);
		int w=frame.size.x,h=frame.size.y;
		if(pos.x+w<=0 || pos.x>=screen_w || pos.y+h<=0 || pos.y>=screen_h || !w || !h)continue;
		int wx=sprite->position.x,wy=sprite->position.y;
		float wind=foliage_wind(wx,wy,140);
		if(!wind)continue;
		sprite_mask(image,frame);
		int phase=wx+wy+int(anim_ms/8);
		for(int j=std::max(0,-pos.y);j<h && j+pos.y<screen_h;++j){
			float flex=surface_fade(1-j/(h*.84f));
			if(!flex)break;
			float shift=wind*flex*(bush?.7f:1.f)*(1.65f+.62f*swell(phase+j*2)+.24f*swell(phase*2-j*4));
			int dx=int(shift);
			int y=pos.y+j;
			auto at=[&](int col){return col<0 || col>=w?0:int(effect_mask[j*w+col]);};
			for(int k=std::max(0,-pos.x);k<w+dx+1 && k+pos.x<screen_w;++k){
				int x=pos.x+k,i=y*screen_w+x;
				int old=at(k),a=at(k-dx),b=at(k-dx-1);
				if(!(old|a|b) || frame8[i]!=(old?old:hd_ground[i]) || !hd_visible(x,y))continue;
				auto ground=pal[hd_ground[i]];
				rgba[i]=mix(a?pal[a]:ground,b?pal[b]:ground,shift-dx);
			}
		}
	}
}

// Fine ash carried up and sideways in hot air. Each cell has an independent
// lifetime and origin, so drifting through a camera edge never resets a flake.
void hd_airborne_ash(bool demo) {
	for(int row=cam_y/80-1;row<=(cam_y+screen_h)/80+2;++row){
		for(int col=cam_x/96-2;col<=(cam_x+screen_w)/96+1;++col){
			uint32_t seed=terrain_hash(uint32_t(row)*65537u+uint32_t(col)+1945u);
			unsigned period=5200+seed%3800;
			uint64_t time=uint64_t(anim_ms)+terrain_hash(seed);
			unsigned age=time%period,h=terrain_hash(seed+unsigned(time/period));
			float t=float(age)/period;
			float alpha=surface_fade(t*5)*surface_fade((1-t)*4);
			int phase=int(h&255)+int(age/16);
			float x=col*96+int(h%90)+t*104+7*swell(phase)-cam_x;
			float y=row*80+int((h>>8)%80)-t*85+4*swell(phase*2)-cam_y;
			if(x<-2 || y<-2 || x>=screen_w+2 || y>=screen_h+2)continue;
			bool hot=(h&7)==0;
			float radius=1.16f+((h>>16)&255)*.0031f;
			float opacity=alpha*(hot?.62f:.42f)*(.86f+.14f*swell(phase*3));
			for(int j=int(y)-1;j<=int(y)+2;++j)for(int k=int(x)-1;k<=int(x)+2;++k){
				float d=((j-y)*(j-y)+(k-x)*(k-x))/(radius*radius);
				if(d>=1 || !hd_visible(k,j))continue;
				int i=j*screen_w+k;
				if(frame8[i]!=hd_ground[i])continue;
				float zone=demo?surface_fade((k+cam_x-512)/80.f)*surface_fade((j+cam_y-535)/96.f):1.f;
				rgba[i]=mix(rgba[i],hot?0xffff9446:0xffc7bcb0,zone*opacity*(1-d)*(1-d));
			}
		}
	}
}

// A cool, diffuse light inside one part of a deposit, with long dark intervals.
// World coordinates keep the timing stable when the camera or depletion frame changes.
void hd_mineral_glow(const uint32_t* pal){
	for(const auto& item:view->sorted_sprites){
		const auto* sprite=item.second;
		const auto* image=sprite->main_image;
		if(!image)continue;
		auto id=image->image_type->id;
		if(id!=ImageTypes::IMAGEID_Mineral_Field_Type1 && id!=ImageTypes::IMAGEID_Mineral_Field_Type2 &&
		   id!=ImageTypes::IMAGEID_Mineral_Field_Type3)continue;
		uint32_t seed=terrain_hash(unsigned(sprite->position.y)*65537u+unsigned(sprite->position.x));
		unsigned period=8500+(seed%6000)*85/100;
		uint64_t local=uint64_t(anim_ms)+terrain_hash(seed);
		unsigned event=terrain_hash(seed+uint32_t(local/period));
		int age=int(local%period)-int(event%(period-6000));
		int duration=1800+int((event>>16)%800);
		if(age<0 || age>=duration || !image->grp || image->frame_index>=image->grp->frames.size())continue;
		const auto& frame=image->grp->frames.at(image->frame_index);
		auto pos=view->get_image_map_position(image)-xy(cam_x,cam_y);
		int w=frame.size.x,h=frame.size.y;
		if(pos.x+w<=0 || pos.x>=screen_w || pos.y+h<=0 || pos.y>=screen_h || w<3 || h<3)continue;
		sprite_mask(image,frame);
		float t=float(age)/duration;
		float strength=surface_fade(t/.42f)*surface_fade((1-t)/.58f);
		float cx=w*(.27f+.46f*((event>>8)&255)/255.f),cy=h*(.59f-.16f*t);
		for(int j=std::max(1,-pos.y);j<h-1 && j+pos.y<screen_h;++j){
			for(int k=std::max(1,-pos.x);k<w-1 && k+pos.x<screen_w;++k){
				int m=j*w+k,c=effect_mask[m];
				if(!c || !effect_mask[m-1] || !effect_mask[m+1] || !effect_mask[m-w] || !effect_mask[m+w])continue;
				int x=pos.x+k,y=pos.y+j,i=y*screen_w+x;
				if(frame8[i]!=c || !hd_visible(x,y))continue;
				int blue=pal[c]&255,red=(pal[c]>>16)&255;
				float dx=(k-cx)/(.43f*w),dy=(j-cy)/(.48f*h);
				float core=surface_fade(1-dx*dx-dy*dy);
				float facet=surface_fade((blue-red-12)/64.f);
				// Screen blend leaves the brightest facets intact.
				float light=.245f*strength*core*facet;
				auto base_color=rgba[i];
				auto lift=[&](int shift,float tint){
					unsigned v=(base_color>>shift)&255;
					return unsigned((255-v)*light*tint+.5f)<<shift;
				};
				rgba[i]=base_color+lift(16,.40f)+lift(8,.86f)+lift(0,1.f);
			}
		}
	}
}

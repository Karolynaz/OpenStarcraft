// Presentation only. Coordinates, time and visual seeds are independent of
// the simulation RNG. The showcase runs through a front in under a minute.
struct Weather {
	float clouds=0, mist=0, storm=0, wind=0, flash=0;
};
Weather weather_at(int set,bool demo) const {
	Weather w;
	unsigned period=demo?48000:set==0?265000:185000;
	unsigned cycle=anim_ms/period;
	unsigned seed=terrain_hash(741u+cycle+set*79u);
	float seconds=(anim_ms%period)*.001f;
	float t=seconds/(demo?1.f:3.f+(seed%120)*.01f);
	auto window=[&](float a,float b,float c,float d){
		return surface_fade((t-a)/(b-a))*surface_fade((d-t)/(d-c));
	};
	w.clouds=window(0,6,25,36);
	w.storm=window(6,13,19,28)*(.78f+.22f*swell(int(seconds*9)));
	if(demo || set==4 || set==7)w.mist=window(2,10,26,34);
	if(set==0 && !demo)w.storm*=.42f;
	w.wind=w.storm*(.74f+.26f*swell(int(seconds*28)));
	if((demo || set==4) && w.storm>.4f){
		// Distant sheet lightning, one soft flash, never a strobe.
		float delta=seconds-(15+(seed%300)*.01f)*(demo?1.f:3.f+(seed%120)*.01f);
		w.flash=surface_fade(1+delta/.14f)*surface_fade(1-delta/.62f);
	}
	return w;
}
static float sky_noise(float x,float y){
	int ix=int(std::floor(x)),iy=int(std::floor(y));
	float u=surface_fade(x-ix),v=surface_fade(y-iy);
	auto value=[](int a,int b){
		return (terrain_hash(unsigned(a)*2654435761u+unsigned(b)*1013904223u)&65535)/65535.f;
	};
	return (1-v)*((1-u)*value(ix,iy)+u*value(ix+1,iy))+
		v*((1-u)*value(ix,iy+1)+u*value(ix+1,iy+1));
}
struct SkySample { float shade,veil; };
void sky_layer(int set,const Weather& w,float sec){
	if(w.clouds<=0 && w.mist<=0)return;
	bool dust=set==5,snow=set==6;
	uint32_t tint=dust?0xffd5aa74:snow?0xffd2e6fa:set==7?0xff948fb9:0xff9bbac0;
	// Interpolate the slow, soft fields on a map-aligned grid. No per-pixel
	// noise generation or seams when the camera crosses a terrain tile.
	constexpr int step=8;
	std::array<SkySample,wide_w/step+3> prev{},next{};
	int left=cam_x%step,top=cam_y%step;
	int nx=(screen_w+left+step-1)/step;
	for(int y=-top;y<screen_h;y+=step){
		for(int j=0;j<=nx;++j){
			float x=cam_x-left+j*step,v=cam_y+y+step;
			auto sample=[&](float wy){
				float a=x-sec*18,b=wy+sec*4;
				float n=.55f*sky_noise(a/212,b/148)+.30f*sky_noise((a+b*.35f)/94,b/73)
					+.15f*sky_noise(a/43,b/37);
				float shade=w.clouds*(.026f+.094f*surface_fade((n-.30f)*2.65f));
				float veil=0;
				if(w.mist>0 || ((dust || snow) && w.storm>0)){
					float u=x-sec*(dust?68:snow?47:14);
					float z=wy+x*.16f+19*sky_noise(u/110,wy/80);
					float bank=.67f*sky_noise(u/174,z/54)+.33f*sky_noise(u/96,z/22);
					veil=surface_fade((bank-.26f)*1.8f)*(w.mist*(set==7?.185f:.12f)+
						(dust?.25f:snow?.16f:0.f)*w.storm);
				}
				return SkySample{shade,veil};
			};
			if(y==-top)prev[j]=sample(v-step);
			next[j]=sample(v);
		}
		for(int py=std::max(0,y);py<std::min(screen_h,y+step);++py){
			float f=float(py-y)/step;
			auto row=[&](int j){return SkySample{prev[j].shade*(1-f)+next[j].shade*f,
				prev[j].veil*(1-f)+next[j].veil*f};};
			SkySample l=row(0);
			for(int j=0;j<nx;++j){
				auto r=row(j+1);
				int x=j*step-left;
				for(int px=std::max(0,x);px<std::min(screen_w,x+step);++px){
					int i=py*screen_w+px;
					if((py>=290 && !map_pixel(px,py)) || !(rgba[i]&0xffffff) || frame8[i]==117)continue;
					float s=float(px-x)/step;
					float veil=l.veil+(r.veil-l.veil)*s;
					float light=(1-l.shade-(r.shade-l.shade)*s)*(1-veil);
					auto c=rgba[i];
					auto channel=[&](int shift){
						float result=((c>>shift)&255)*light+((tint>>shift)&255)*veil;
						return unsigned(result+(255-result)*w.flash*.14f+.5f)<<shift;
					};
					rgba[i]=0xff000000u|channel(16)|channel(8)|channel(0);
				}
				l=r;
			}
		}
		prev.swap(next);
	}
}
void weather_dot(int x,int y,uint32_t color,float alpha){
	if(alpha<=0 || !hd_visible(x,y))return;
	auto i=y*screen_w+x;
	if(frame8[i]!=117)rgba[i]=mix(rgba[i],color,alpha);
}
void weather_point(float x,float y,uint32_t color,float alpha){
	int u=int(std::floor(x)),v=int(std::floor(y));
	float fx=x-u,fy=y-v;
	weather_dot(u,v,color,alpha*(1-fx)*(1-fy));
	weather_dot(u+1,v,color,alpha*fx*(1-fy));
	weather_dot(u,v+1,color,alpha*(1-fx)*fy);
	weather_dot(u+1,v+1,color,alpha*fx*fy);
}
void precipitation(int set,const Weather& w,const uint32_t* pal,bool demo){
	const bool dust=set==5,snow=set==6,space=set==1;
	if(!space && w.storm<=0)return;
	int span=space?82:dust?42:snow?32:34;
	// Each cell owns a landing point. Rain and its splash share the same
	// trajectory, even while the screen scrolls.
	for(int row=cam_y/span-1;row<=(cam_y+screen_h+210)/span;++row){
		for(int col=cam_x/span-2;col<=(cam_x+screen_w+260)/span;++col){
			unsigned seed=terrain_hash(unsigned(row)*65537u+unsigned(col)+7351u);
			unsigned period=space?9000+seed%6400:snow?3000+seed%2600:dust?1600+seed%1300:720+seed%720;
			uint64_t local=uint64_t(anim_ms)+terrain_hash(seed);
			unsigned h=terrain_hash(seed+unsigned(local/period));
			float t=float(local%period)/period;
			float depth=.55f+.45f*((h>>8)&255)/255.f;
			int x=col*span+int(h%span)-cam_x,y=row*span+int((h>>16)%span)-cam_y;
			float fade=surface_fade(t*6)*surface_fade((1-t)*5);
			if(space){
				float px=x-85*(1-t),py=y-28*(1-t)+3*swell(int(h&255)+int(250*t));
				if(hd_visible(int(px),int(py)) && !frame8[int(py)*screen_w+int(px)])
					weather_point(px,py,0xffa4cbee,fade*depth*.49f);
				continue;
			}
			if(snow || dust){
				float drift=swell(int(h&255)+int(340*t));
				float dx=(1-t)*(dust?235:126)+drift*(dust?3:12);
				float dy=dust?-.23f*dx+drift*4:(1-t)*147;
				float px=x-dx-20*w.wind,py=y-dy;
				float alpha=fade*w.storm*depth;
				if(snow){
					weather_point(px,py,0xffdeeeff,alpha*.90f);
					if(depth>.83f){
						weather_point(px+1,py,0xffc6dbec,alpha*.43f);
						weather_point(px,py+1,0xffc6dbec,alpha*.35f);
					}
				}else for(int k=0;k<8;++k)
					weather_point(px-k,py+.23f*k,0xffe6c594,alpha*(8-k)*.017f);
				continue;
			}
			const float fall=.59f;
			float slope=.18f+w.wind*.23f;
			if(t<fall){
				float distance=(1-t/fall)*175;
				float alpha=depth*w.storm*surface_fade(t*9);
				int length=4+int(depth*6);
				for(int k=0;k<length;++k)weather_point(x-slope*(distance+k),y-distance-k,
					0xffb7d5e9,alpha*.35f*(1-float(k)/length));
				continue;
			}
			if(!hd_visible(x,y))continue;
			int i=y*screen_w+x,k=hd_ground[i];
			if(frame8[i]!=k)continue;
			int tile=(cam_y+y)/32*st().game->map_tile_width+(cam_x+x)/32;
			auto group=st().game->gfx_tiles[tile].group_index();
			bool water=(!demo || x+cam_x<512) && water_color(set,group,k,(pal[k]>>16)&255,pal[k]&255);
			float age=(t-fall)/(1-fall);
			if(water){
				float radius=1+age*5;
				for(int a=0;a<256;a+=16){
					int xx=x+int(std::round(swell(a)*radius)),yy=y+int(std::round(.55f*swell(a+64)*radius));
					if(!hd_visible(xx,yy))continue;
					int p=yy*screen_w+xx,q=hd_ground[p];
					int g=st().game->gfx_tiles[(cam_y+yy)/32*st().game->map_tile_width+(cam_x+xx)/32].group_index();
					if(frame8[p]==q && water_color(set,g,q,(pal[q]>>16)&255,pal[q]&255))
						weather_dot(xx,yy,0xff94bddc,.18f*w.storm*(1-age));
				}
			}else if(age<.32f){
				float u=age/.32f;
				for(int sign:{-1,1})weather_point(x+sign*(.5f+2*u),y-6*u*(1-u),0xffbfdaea,w.storm*(1-u)*.3f);
			}
		}
	}
}

// Layered, expanding puffs from floor grates or hot lava. A fixed source
// stays attached to its tile as the puff curls away and becomes transparent.
void weather_plumes(bool steam,bool demo){
	const auto& game=*st().game;
	for(int ty=std::max(0,cam_y/32-1);ty<game.map_tile_height && ty*32<cam_y+screen_h+100;++ty){
		for(int tx=std::max(0,cam_x/32-2);tx<game.map_tile_width && tx*32<cam_x+screen_w+48;++tx){
			int tile=ty*game.map_tile_width+tx;
			unsigned seed=terrain_hash(tile+418u);
			if(seed%(steam?9:demo?3:12)!=0)continue;
			auto g=game.gfx_tiles[tile].group_index();
			if(steam?(g!=2 && g!=3):demo?(tx<16 || (g!=6 && g!=7)):(g!=14 && g!=15))continue;
			if(st().tiles[tile].flags&tile_t::flag_has_creep)continue;
			int x=tx*32+16-cam_x,y=ty*32+16-cam_y;
			if(!hd_visible(x,y))continue;
			int period=steam?6900+seed%6100:4500+seed%2100;
			int age=(uint64_t(anim_ms)+seed)%period;
			for(int n=0;n<6;++n){
				float t=(age-n*(steam?145:325))/(steam?2140.f:3750.f);
				if(t<=0 || t>=1)continue;
				float alpha=surface_fade(t*7)*surface_fade((1-t)*1.5f)*(steam?.122f:.088f);
				float cx=x+t*(steam?9:28)+t*7*swell(int(seed&255)+int(230*t)+n*11);
				float cy=y-t*(steam?45:61);
				float rx=3+t*(steam?12:22),ry=rx*1.25f;
				for(int j=int(cy-ry);j<=cy+ry;++j)for(int i=int(cx-rx);i<=cx+rx;++i){
					float u=(i-cx)/rx,v=(j-cy)/ry;
					float core=1-u*u-v*v;
					if(core<=0 || !hd_visible(i,j))continue;
					int p=j*screen_w+i;
					if(frame8[p]!=hd_ground[p])continue;
					float curl=.83f+.17f*swell(int(u*89+v*113+t*300));
					rgba[p]=mix(rgba[p],steam?0xffbed5de:0xff907669,alpha*core*core*curl);
				}
			}
		}
	}
}
void draw_weather(const uint32_t* pal){
	int set=st().game->tileset_index;
	bool demo=showcase();
	if(set==2){weather_plumes(true,false);return;}
	if(set==3 || demo){
		weather_plumes(false,demo);
		hd_airborne_ash(demo);
		if(!demo)return;
	}
	auto w=weather_at(set,demo);
	if(set!=1)sky_layer(set,w,anim_ms*.001f);
	precipitation(set,w,pal,demo);
}

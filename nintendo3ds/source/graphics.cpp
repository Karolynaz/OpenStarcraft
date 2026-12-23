#include "graphics.h"
#include "graphics_format.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
namespace port3ds {
namespace {
inline int snap_world(int coord,float scale){return scale==1.0f?coord:static_cast<int>(std::floor(coord*scale+0.5f));}
struct Input {
    FILE* file;
    explicit Input(const char* path) : file(std::fopen(path, "rb")) { if (!file) throw std::runtime_error("Prepare graphics.bin on the computer first"); }
    ~Input() { std::fclose(file); }
    void read(void* dst, unsigned size) { if (std::fread(dst, 1, size, file) != size) throw std::runtime_error("Truncated graphics.bin"); }
    unsigned u16() { unsigned char b[2]; read(b,2); return b[0] | (b[1]<<8); }
    unsigned u32() { const auto low=u16(); return low | (u16()<<16); }
};
}
Graphics::~Graphics() { clear(); }
void Graphics::clear() {
    if (page_count_ || cursor_texture_[0].data || cursor_texture_[1].data || minimap_markers_[0].data || minimap_markers_[1].data) C3D_FrameSync();
    for(auto& texture:fog_texture_){if(texture.data)C3D_TexDelete(&texture);texture={};}fog_slot_=0;fog_revision_=~0u;
    std::vector<uint8_t>().swap(fog_prev_[0]);std::vector<uint8_t>().swap(fog_prev_[1]);
    for(auto& texture:minimap_markers_){if(texture.data)C3D_TexDelete(&texture);texture={};}markers_slot_=0;markers_revision_=~0ull;
    for(auto& texture:cursor_texture_){if(texture.data)C3D_TexDelete(&texture);texture={};}cursor_key_=~0u;cursor_slot_=0;
    for (unsigned i=0;i<page_count_;++i) C3D_TexDelete(&pages_[i]);
    if(terrain_file_){std::fclose(terrain_file_);terrain_file_=nullptr;}terrain_ram_=false;terrain_slots_={};terrain_lookup_.clear();terrain_age_=0;terrain_view_={};
    page_count_=0; loaded_=false;
    tiles_.clear(); map_.clear(); sprites_.clear();cache_.reset();terrain_pages_=0;std::memset(occupied_,0,sizeof occupied_);
}
unsigned Graphics::texture_bytes() const { return page_count_*atlas_page_bytes+(cursor_texture_[0].data?64*64*4:0)+(fog_texture_[0].data?fog_side_*fog_side_*4:0)+(minimap_markers_[0].data?128*128*4:0); }
bool Graphics::load(const char* path, unsigned signature) {
    clear();
    try {
        Input in(path); char magic[8]; in.read(magic,8);
        const bool streamed=!std::memcmp(magic,"OB3DTRN1",8);
        if (!streamed && std::memcmp(magic,"OB3DGFX2",8)) throw std::runtime_error("Unsupported graphics.bin version");
        width_=in.u32(); height_=in.u32();
        if (in.u32()!=signature) throw std::runtime_error("Graphics belongs to a different map; prepare again");
        const unsigned pages=streamed?2:in.u32(), tile_count=in.u32(), sprite_count=streamed?0:in.u32(), cells=streamed?width_*height_:in.u32();
        if (width_<32 || width_>256 || height_<32 || height_>256 || cells!=width_*height_ ||
            !pages || pages>atlas_max_pages || !tile_count || tile_count>16384 || sprite_count!=0 || pages>3)
            throw std::runtime_error("Graphics exceeds original 3DS limits");
        auto rect = [&]() {
            Rect r{in.u16(),in.u16(),in.u16(),in.u16(),in.u16()};
            if (r.page>=pages || r.x+r.width>atlas_side || r.y+r.height>atlas_side)
                throw std::runtime_error("Atlas rectangle out of bounds");
            return r;
        };
        tiles_.resize(tile_count); map_.resize(cells); sprites_.resize(sprite_count);
        if(streamed){
            terrain_lookup_.assign(tile_count,-1);
            for(auto& t:map_){const unsigned v=in.u32();if(v>=tile_count)throw std::runtime_error("Invalid streamed tile index");t=v;}
            minimap_={0,0,0,128,128};
        }else {minimap_=rect();
        for(auto& r:tiles_) r=rect();
        for(auto& t:map_) { t=in.u16(); if(t>=tile_count) throw std::runtime_error("Invalid tile lookup"); }
        unsigned previous=0;
        for(unsigned i=0;i<sprite_count;++i) {
            auto& s=sprites_[i]; s.key=in.u32(); s.rect=rect();
            if(i && s.key<=previous) throw std::runtime_error("Unsorted sprite lookup");
            previous=s.key;
        }
        }
        for(unsigned i=0;i<pages;++i) {
            if(!C3D_TexInit(&pages_[i],atlas_side,atlas_side,GPU_RGBA5551))
                throw std::runtime_error("Not enough linear RAM for graphics atlas");
            ++page_count_;
            std::memset(pages_[i].data,0,atlas_page_bytes);
            if(!streamed)in.read(pages_[i].data,atlas_page_bytes);
            C3D_TexSetFilter(&pages_[i],GPU_NEAREST,GPU_NEAREST);
            C3D_TexSetWrap(&pages_[i],GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
            C3D_TexFlush(&pages_[i]);
        }
        terrain_pages_=page_count_;
        const unsigned cache_pages=(width_>128 || height_>128)?7:8;
        while(page_count_<cache_pages && linearSpaceFree()>atlas_page_bytes+256*1024){if(!C3D_TexInit(&pages_[page_count_],atlas_side,atlas_side,GPU_RGBA5551))throw std::runtime_error("Not enough RAM for sprite cache");++page_count_;}
        if(page_count_<terrain_pages_+3)throw std::runtime_error("Not enough linear RAM for sprite working set");
        cache_.reserve();frame_=0;cache_misses_=cache_overflows_=upload_pixels_=0;
        if(streamed){
            auto* dst=static_cast<uint16_t*>(pages_[0].data);for(unsigned y=0;y<128;++y)for(unsigned x=0;x<128;++x){const unsigned v=in.u16(),m=(x&1)|((y&1)<<1)|((x&2)<<1)|((y&2)<<2)|((x&4)<<2)|((y&4)<<3);dst[((y/8)*64+x/8)*64+m]=v;}
            C3D_TexFlush(&pages_[0]);terrain_offset_=std::ftell(in.file);
            if(std::fseek(in.file,0,SEEK_END) || std::ftell(in.file)!=terrain_offset_+long(tile_count)*2048)throw std::runtime_error("Truncated terrain tile bank");
            terrain_file_=std::fopen(path,"rb");if(!terrain_file_)throw std::runtime_error("Cannot open terrain tile bank");
        }else if(std::fgetc(in.file)!=EOF) throw std::runtime_error("Unexpected graphics data after atlas pages");
        for(auto& texture:cursor_texture_){
            if(!C3D_TexInit(&texture,64,64,GPU_RGBA5551))throw std::runtime_error("Not enough linear RAM for original cursor");
            C3D_TexSetFilter(&texture,GPU_NEAREST,GPU_NEAREST);C3D_TexSetWrap(&texture,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
        }
        fog_side_=(width_>128 || height_>128)?256:(width_>64 || height_>64)?128:64;
        fog_prev_[0].assign(size_t(fog_side_)*fog_side_,0xff);
        fog_prev_[1].assign(size_t(fog_side_)*fog_side_,0xff);
        for(auto& texture:fog_texture_){
            if(!C3D_TexInit(&texture,fog_side_,fog_side_,GPU_RGBA4))throw std::runtime_error("Not enough linear RAM for fog mask");
            // Tile-center samples interpolate on the GPU, softening the vision
            // boundary without a larger texture or a per-screen CPU mask.
            C3D_TexSetFilter(&texture,GPU_LINEAR,GPU_LINEAR);C3D_TexSetWrap(&texture,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
        }
        loaded_=true; std::snprintf(error_,sizeof error_,"Terrain %u pages + bounded GRP cache",terrain_pages_); return true;
    } catch(const std::exception& e) {
        std::snprintf(error_,sizeof error_,"%s",e.what()); clear(); return false;
    }
}
bool Graphics::load_ram(const Engine& engine) {
    clear();
    if(!engine.terrain_ready()){std::snprintf(error_,sizeof error_,"RAM terrain not ready");return false;}
    try{
        width_=engine.terrain_width();height_=engine.terrain_height();
        const unsigned tile_count=engine.terrain_tile_count();
        const unsigned cells=width_*height_;
        if(width_<32 || width_>256 || height_<32 || height_>256 || !tile_count)
            throw std::runtime_error("Invalid RAM terrain bounds");
        tiles_.resize(tile_count);
        map_.assign(engine.terrain_map(),engine.terrain_map()+cells);
        terrain_lookup_.assign(tile_count,-1);
        minimap_={0,0,0,128,128};
        for(unsigned i=0;i<2;++i){
            if(!C3D_TexInit(&pages_[i],atlas_side,atlas_side,GPU_RGBA5551))
                throw std::runtime_error("Not enough linear RAM for terrain atlas");
            ++page_count_;
            std::memset(pages_[i].data,0,atlas_page_bytes);
            C3D_TexSetFilter(&pages_[i],GPU_NEAREST,GPU_NEAREST);
            C3D_TexSetWrap(&pages_[i],GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
        }
        const auto* mini=engine.terrain_minimap();
        auto* dst=static_cast<uint16_t*>(pages_[0].data);
        for(unsigned y=0;y<128;++y)for(unsigned x=0;x<128;++x){
            const unsigned m=(x&1)|((y&1)<<1)|((x&2)<<1)|((y&2)<<2)|((x&4)<<2)|((y&4)<<3);
            dst[((y/8)*64+x/8)*64+m]=mini[y*128+x];
        }
        C3D_TexFlush(&pages_[0]);
        C3D_TexFlush(&pages_[1]);
        terrain_pages_=page_count_;
        const unsigned cache_pages=(width_>128 || height_>128)?7:8;
        while(page_count_<cache_pages && linearSpaceFree()>atlas_page_bytes+256*1024){
            if(!C3D_TexInit(&pages_[page_count_],atlas_side,atlas_side,GPU_RGBA5551))
                throw std::runtime_error("Not enough RAM for sprite cache");
            ++page_count_;
        }
        if(page_count_<terrain_pages_+3)throw std::runtime_error("Not enough linear RAM for sprite working set");
        cache_.reserve();frame_=0;cache_misses_=cache_overflows_=upload_pixels_=0;
        terrain_ram_=true;
        for(auto& texture:cursor_texture_){
            if(!C3D_TexInit(&texture,64,64,GPU_RGBA5551))throw std::runtime_error("Not enough linear RAM for original cursor");
            C3D_TexSetFilter(&texture,GPU_NEAREST,GPU_NEAREST);C3D_TexSetWrap(&texture,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
        }
        fog_side_=(width_>128 || height_>128)?256:(width_>64 || height_>64)?128:64;
        fog_prev_[0].assign(size_t(fog_side_)*fog_side_,0xff);
        fog_prev_[1].assign(size_t(fog_side_)*fog_side_,0xff);
        for(auto& texture:fog_texture_){
            if(!C3D_TexInit(&texture,fog_side_,fog_side_,GPU_RGBA4))throw std::runtime_error("Not enough linear RAM for fog mask");
            C3D_TexSetFilter(&texture,GPU_LINEAR,GPU_LINEAR);C3D_TexSetWrap(&texture,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
        }
        loaded_=true; std::snprintf(error_,sizeof error_,"RAM terrain %u pages + GRP cache",terrain_pages_); return true;
    }catch(const std::exception& e){
        std::snprintf(error_,sizeof error_,"%s",e.what()); clear(); return false;
    }
}
C2D_Image Graphics::image(const Rect& r, Tex3DS_SubTexture& sub, bool uv_bias) {
    const float bias = uv_bias ? 0.125f / 512.0f : 0.0f;
    sub={static_cast<u16>(r.width),static_cast<u16>(r.height),r.x/512.0f+bias,1-r.y/512.0f-bias,
         (r.x+r.width)/512.0f+bias,1-(r.y+r.height)/512.0f-bias};
    return {&pages_[r.page],&sub};
}
void Graphics::draw(const Rect& r, float x, float y, float sx, float sy, bool flip, bool shadow,unsigned opacity,float depth,bool uv_bias) {
    if(!r.width || !r.height) return;
    Tex3DS_SubTexture sub; const auto img=image(r,sub,uv_bias);
    C2D_ImageTint tint;
    if(!shadow && opacity<255)C2D_PlainImageTint(&tint,C2D_Color32(255,255,255,opacity),0);
    if(shadow) C2D_PlainImageTint(&tint,C2D_Color32(0,0,0,100),1);
    // Citro2D flips UVs and uses abs(width); x remains the left edge.
    C2D_DrawImageAt(img,x,y,depth,(shadow || opacity<255)?&tint:nullptr,flip?-sx:sx,sy);
}
Graphics::Rect Graphics::terrain_rect(unsigned slot)const {
    // First page reserves its top-left 4x4 cells for the 128px minimap.
    if(slot<240){
        const unsigned cell=slot<48?(slot/12)*16+4+slot%12:slot+16;
        return {0,(cell%16)*32,(cell/16)*32,32,32};
    }
    const unsigned cell=slot-240;
    return {1,(cell%16)*32,(cell/16)*32,32,32};
}
bool Graphics::upload_terrain_tiles(const unsigned short* ids,std::size_t count,bool (&dirty)[2],std::uint64_t* read_ticks,const Engine* engine){
#ifndef __3DS__
    (void)read_ticks;
#endif
    if(terrain_ram_ && engine){
        for(std::size_t i=0;i<count;++i){
            const unsigned id=ids[i];
            unsigned slot=0;
            for(unsigned s=1;s<terrain_slots_.size();++s)if(terrain_slots_[s].age<terrain_slots_[slot].age)slot=s;
            if(terrain_slots_[slot].age==terrain_age_)return false;
            const auto r=terrain_rect(slot);
            engine->decode_terrain_tile_morton(id,static_cast<uint16_t*>(pages_[r.page].data),r.x,r.y);
            const auto old=terrain_slots_[slot].tile;if(old<terrain_lookup_.size())terrain_lookup_[old]=-1;
            terrain_slots_[slot]={id,terrain_age_};terrain_lookup_[id]=short(slot);tiles_[id]=r;dirty[r.page]=true;
        }
        return true;
    }
    uint16_t pixels[4][1024];
    for(std::size_t first=0;first<count;){
        std::size_t batch=1;
        while(batch<4 && first+batch<count && ids[first+batch]==ids[first]+batch)++batch;
#ifdef __3DS__
        const auto read_begin=read_ticks?svcGetSystemTick():0;
#endif
        const bool read_ok=std::fseek(terrain_file_,terrain_offset_+long(ids[first])*sizeof pixels[0],SEEK_SET)==0 &&
            std::fread(pixels,sizeof pixels[0],batch,terrain_file_)==batch;
#ifdef __3DS__
        if(read_ticks)*read_ticks+=svcGetSystemTick()-read_begin;
#endif
        if(!read_ok)return false;
        for(std::size_t i=0;i<batch;++i){
            const unsigned id=ids[first+i];
            unsigned slot=0;
            for(unsigned s=1;s<terrain_slots_.size();++s)if(terrain_slots_[s].age<terrain_slots_[slot].age)slot=s;
            if(terrain_slots_[slot].age==terrain_age_)return false;
            const auto r=terrain_rect(slot);auto* out=static_cast<uint16_t*>(pages_[r.page].data);
            for(unsigned row=0;row<32;++row)for(unsigned col=0;col<32;++col){const unsigned px=r.x+col,py=r.y+row,m=(px&1)|((py&1)<<1)|((px&2)<<1)|((py&2)<<2)|((px&4)<<2)|((py&4)<<3);out[((py/8)*64+px/8)*64+m]=pixels[i][row*32+col];}
            const auto old=terrain_slots_[slot].tile;if(old<terrain_lookup_.size())terrain_lookup_[old]=-1;
            terrain_slots_[slot]={id,terrain_age_};terrain_lookup_[id]=short(slot);tiles_[id]=r;dirty[r.page]=true;
        }
        first+=batch;
    }
    return true;
}
bool Graphics::stream_terrain(unsigned x0,unsigned y0,unsigned x1,unsigned y1,std::uint64_t* read_ticks,const Engine* engine){
    const std::array<unsigned,4> view{{x0,y0,x1,y1}};
    if(view==terrain_view_)return true;
    ++terrain_age_;
    // Pin the resident viewport before replacing slots. Zoomed 75% mode covers
    // up to 18 by 11 tiles, including partially visible edges.
    unsigned short missing[20*13];
    auto* missing_end=missing;
    for(unsigned y=y0;y<y1;++y)for(unsigned x=x0;x<x1;++x){
        const auto id=map_[y*width_+x];
        const int slot=terrain_lookup_[id];
        if(slot>=0)terrain_slots_[slot].age=terrain_age_;
        else if(missing_end<missing+260)*missing_end++=id;
    }
    std::sort(missing,missing_end);
    const auto count=std::unique(missing,missing_end)-missing;
    // FrameBegin has already waited for the previous GPU queue, and no terrain
    // draws have been submitted in this frame. A VBlank wait here only delays uploads.
    bool dirty[2]{};
    if(!upload_terrain_tiles(missing,count,dirty,read_ticks,engine)){
        std::snprintf(error_,sizeof error_,"Cannot stream terrain tile");
        loaded_=false;
        return false;
    }
    const auto& old=terrain_view_;
    const int dx=int(x0+x1)-int(old[0]+old[2]),dy=int(y0+y1)-int(old[1]+old[3]);
    if(!terrain_ram_ && terrain_age_>1 && count<=4 && std::abs(dx)<=2 && std::abs(dy)<=2){
        // One extra read of up to four consecutive tiles on the leading edge.
        unsigned short ahead[20+13];
        auto* ahead_end=ahead;
        auto add=[&](unsigned x,unsigned y){
            const auto id=map_[y*width_+x];
            if(terrain_lookup_[id]<0 && ahead_end<ahead+33)*ahead_end++=id;
        };
        if((dx<0 && x0>0) || (dx>0 && x1<width_))
            for(unsigned y=y0;y<y1;++y)add(dx<0?x0-1:x1,y);
        if((dy<0 && y0>0) || (dy>0 && y1<height_))
            for(unsigned x=x0;x<x1;++x)add(x,dy<0?y0-1:y1);
        std::sort(ahead,ahead_end);
        ahead_end=std::unique(ahead,ahead_end);
        if(ahead_end!=ahead){
            std::size_t batch=1;
            while(batch<4 && ahead+batch<ahead_end && ahead[batch]==ahead[0]+batch)++batch;
            if(!upload_terrain_tiles(ahead,batch,dirty,read_ticks,engine))std::clearerr(terrain_file_);
        }
    }
    terrain_view_=view;
    for(unsigned i=0;i<2;++i)if(dirty[i])C3D_TexFlush(&pages_[i]);return true;
}
void Graphics::terrain(int cx,int cy,std::uint64_t* read_ticks,float scale) {
    if(!ready()) return;
    const int origin_x=snap_world(cx,scale),origin_y=snap_world(cy,scale);
    const int render_cx=scale==1.0f?cx:int(std::floor(origin_x/scale));
    const int render_cy=scale==1.0f?cy:int(std::floor(origin_y/scale));
    const int view_w=int(std::ceil(400.0f/scale)),view_h=int(std::ceil(240.0f/scale));
    const unsigned x0=std::max(0,render_cx/32), y0=std::max(0,render_cy/32);
    const unsigned x1=std::min(width_,static_cast<unsigned>(std::max(0,(render_cx+view_w+31)/32)));
    const unsigned y1=std::min(height_,static_cast<unsigned>(std::max(0,(render_cy+view_h+31)/32)));
    if(terrain_file_ && !stream_terrain(x0,y0,x1,y1,read_ticks))return;
    // Terrain quads do not overlap; group by texture for bounded draw batches.
    for(unsigned page=0;page<terrain_pages_;++page)
        for(unsigned y=y0;y<y1;++y) for(unsigned x=x0;x<x1;++x) {
            const auto& r=tiles_[map_[y*width_+x]];
            if(r.page!=page)continue;
            if(scale==1.0f)draw(r,static_cast<int>(x*32)-cx,static_cast<int>(y*32)-cy);
            else {
                const int sx0=snap_world(int(x*32),scale)-origin_x,sx1=snap_world(int((x+1)*32),scale)-origin_x;
                const int sy0=snap_world(int(y*32),scale)-origin_y,sy1=snap_world(int((y+1)*32),scale)-origin_y;
                draw(r,float(sx0),float(sy0),float(sx1-sx0)/32.0f,float(sy1-sy0)/32.0f,false,false,255,0,true);
            }
        }
}
void Graphics::terrain(int cx,int cy,const Engine& engine,std::uint64_t* read_ticks,float scale) {
    if(!ready()) return;
    const int origin_x=snap_world(cx,scale),origin_y=snap_world(cy,scale);
    const int render_cx=scale==1.0f?cx:int(std::floor(origin_x/scale));
    const int render_cy=scale==1.0f?cy:int(std::floor(origin_y/scale));
    const int view_w=int(std::ceil(400.0f/scale)),view_h=int(std::ceil(240.0f/scale));
    const unsigned x0=std::max(0,render_cx/32), y0=std::max(0,render_cy/32);
    const unsigned x1=std::min(width_,static_cast<unsigned>(std::max(0,(render_cx+view_w+31)/32)));
    const unsigned y1=std::min(height_,static_cast<unsigned>(std::max(0,(render_cy+view_h+31)/32)));
    if((terrain_ram_ || terrain_file_) && !stream_terrain(x0,y0,x1,y1,read_ticks,&engine))return;
    for(unsigned page=0;page<terrain_pages_;++page)
        for(unsigned y=y0;y<y1;++y) for(unsigned x=x0;x<x1;++x) {
            const auto& r=tiles_[map_[y*width_+x]];
            if(r.page!=page)continue;
            if(scale==1.0f)draw(r,static_cast<int>(x*32)-cx,static_cast<int>(y*32)-cy);
            else {
                const int sx0=snap_world(int(x*32),scale)-origin_x,sx1=snap_world(int((x+1)*32),scale)-origin_x;
                const int sy0=snap_world(int(y*32),scale)-origin_y,sy1=snap_world(int((y+1)*32),scale)-origin_y;
                draw(r,float(sx0),float(sy0),float(sx1-sx0)/32.0f,float(sy1-sy0)/32.0f,false,false,255,0,true);
            }
        }
}
void Graphics::release(const Rect& r) {
    const unsigned w=(r.width+31)/32,h=(r.height+31)/32,x=r.x/32,y=r.y/32;
    const unsigned mask=((1u<<w)-1)<<x;for(unsigned n=0;n<h;++n)occupied_[r.page][y+n]&=~mask;
}
bool Graphics::allocate(unsigned w,unsigned h,Rect& result) {
    const unsigned bw=(w+31)/32,bh=(h+31)/32;if(!bw || !bh || bw>16 || bh>16)return false;
    auto evict_oldest=[&](){
        uint32_t oldest_key=0;Rect oldest_rect{};std::uint64_t oldest_age=~0ull;bool found=false;
        cache_.for_each([&](uint32_t k,Cached& c){
            if(c.age!=frame_ && (!found || c.age<oldest_age)){found=true;oldest_key=k;oldest_rect=c.rect;oldest_age=c.age;}
        });
        if(!found)return false;
        release(oldest_rect);cache_.erase_slot(oldest_key);
        return true;
    };
    while(cache_.count>=3500)if(!evict_oldest())return false;
    for(;;){
        for(unsigned p=terrain_pages_;p<page_count_;++p)for(unsigned y=0;y+bh<=16;++y)for(unsigned x=0;x+bw<=16;++x){
            const unsigned mask=((1u<<bw)-1)<<x;bool free=true;
            for(unsigned n=0;n<bh;++n)if(occupied_[p][y+n]&mask){free=false;break;}
            if(!free)continue;for(unsigned n=0;n<bh;++n)occupied_[p][y+n]|=mask;
            result={p,x*32,y*32,w,h};return true;
        }
        if(!evict_oldest())return false;
    }
}
bool Graphics::cache_frame(const SpriteView& v,const Engine& engine,bool dirty[8]) {
    const auto key=sprite_key(v.image,v.frame,v.owner);
    if(auto* found=cache_.find(key)){found->age=frame_;return true;}
    const auto info=engine.sprite_info(v.image,v.frame);if(!info.valid)return false;
    if(!info.width || !info.height){cache_.insert(key,Cached{{terrain_pages_,0,0,0,0},frame_});return true;}
    Rect r;if(!allocate(info.width,info.height,r))return false;
    if(!engine.sprite_pixels_morton(v.image,v.frame,v.owner,static_cast<uint16_t*>(pages_[r.page].data),r.x,r.y)){release(r);return false;}
    cache_.insert(key,Cached{r,frame_});dirty[r.page]=true;++cache_misses_;upload_pixels_+=r.width*r.height;return true;
}
unsigned Graphics::sprites(const SpriteView* views,std::size_t count,int cx,int cy,const Engine& engine,float scale) {
    if(!ready())return count;++frame_;bool dirty[8]{};
    const int origin_x=snap_world(cx,scale),origin_y=snap_world(cy,scale);
    auto sx_at=[&](int wx){return scale==1.0f?float(wx-cx):float(snap_world(wx,scale)-origin_x);};
    auto sy_at=[&](int wy){return scale==1.0f?float(wy-cy):float(snap_world(wy,scale)-origin_y);};
    if(cache_.tombstones>1024 || cache_.count+cache_.tombstones>3200)cache_.compact();
    // Pin every texture used by this frame before any eviction/upload. No
    // queued Citro2D sprite can reference a rectangle overwritten this frame.
    const Cached* ready[2048];
    const bool bounded=count<=2048;
    bool all_cached=true;
    for(size_t i=0;i<count;++i){
        auto* entry=cache_.find(sprite_key(views[i].image,views[i].frame,views[i].owner));
        if(!entry)all_cached=false;
        else entry->age=frame_;
        if(bounded)ready[i]=entry;
    }
    bool fits=true;
    if(!all_cached)for(size_t i=0;i<count;++i){
        if(bounded && ready[i])continue;
        if(!cache_frame(views[i],engine,dirty)){fits=false;break;}
    }
    if(!fits){
        cache_.clear();std::memset(occupied_,0,sizeof occupied_);
        try{
            std::vector<size_t> sorted(count);for(size_t i=0;i<count;++i)sorted[i]=i;
            std::sort(sorted.begin(),sorted.end(),[&](size_t a,size_t b){const auto x=engine.sprite_info(views[a].image,views[a].frame),y=engine.sprite_info(views[b].image,views[b].frame);return x.height*x.width>y.height*y.width;});
            for(auto i:sorted)cache_frame(views[i],engine,dirty);
        }catch(const std::bad_alloc&){
            for(size_t i=0;i<count;++i)cache_frame(views[i],engine,dirty);
        }
    }
    // C3D_FrameEnd(0) flushes the linear heap once, including these uploads.
    // Avoid a second whole-page CPU flush for every cache miss.
    bool changed=false;for(unsigned p=terrain_pages_;p<page_count_;++p)changed=changed||dirty[p];
    if(changed){C2D_Flush();C3D_TexBind(0,&pages_[terrain_pages_]);}
    unsigned missing=0;
    auto set_blend=[](bool additive){
        C2D_Flush();
        C3D_AlphaBlend(GPU_BLEND_ADD,GPU_BLEND_ADD,GPU_SRC_ALPHA,additive?GPU_ONE:GPU_ONE_MINUS_SRC_ALPHA,GPU_ONE,GPU_ONE_MINUS_SRC_ALPHA);
    };
    if(count>2048) { // Public API fallback; the application caps views at 2048.
        bool additive=false;
        for(size_t i=0;i<count;++i){const auto& v=views[i];auto* entry=cache_.find(sprite_key(v.image,v.frame,v.owner));
            if(!entry){++missing;++cache_overflows_;continue;}
            if(additive!=v.additive){additive=v.additive;set_blend(additive);}
            draw(entry->rect,sx_at(v.x),sy_at(v.y),scale,scale,v.flipped,v.shadow,v.opacity);
        }
        if(additive)set_blend(false);
        return missing;
    }
    if(!all_cached)for(size_t i=0;i<count;++i) {
        if(fits && ready[i])continue;
        ready[i]=nullptr;
        const auto& v=views[i];auto* entry=cache_.find(sprite_key(v.image,v.frame,v.owner));
        if(!entry){++missing;++cache_overflows_;continue;}
        ready[i]=entry;
    }
    // Binary-alpha bodies can be grouped by texture. Distinct depth values
    // preserve their original painter order, including transparent GRP holes.
    // Translucent effects follow in painter order against the opaque depth;
    // they must not be grouped, because alpha blending is order-dependent.
    C2D_Flush();C3D_AlphaTest(true,GPU_GREATER,0);
    C3D_DepthTest(true,GPU_GEQUAL,GPU_WRITE_ALL);
    const float depth_step=1.f/(count+1);
    for(unsigned page=terrain_pages_;page<page_count_;++page)for(size_t i=0;i<count;++i) {
        const auto& v=views[i];const auto* entry=ready[i];
        if(!entry || entry->rect.page!=page || v.shadow || v.opacity<255 || v.additive)continue;
        draw(entry->rect,sx_at(v.x),sy_at(v.y),scale,scale,v.flipped,false,255,(i+1)*depth_step);
    }
    C2D_Flush();C3D_DepthTest(true,GPU_GEQUAL,GPU_WRITE_COLOR);
    bool additive=false;
    for(size_t i=0;i<count;++i) {
        const auto& v=views[i];if(!ready[i] || (!v.shadow && v.opacity==255 && !v.additive))continue;
        if(additive!=v.additive){
            additive=v.additive;set_blend(additive);
        }
        draw(ready[i]->rect,sx_at(v.x),sy_at(v.y),scale,scale,v.flipped,v.shadow,v.opacity,(i+1)*depth_step);
    }
    if(additive)set_blend(false);
    // The following selection bars, cursor, text and minimap are UI overlays.
    C2D_Flush();C3D_DepthTest(false,GPU_ALWAYS,GPU_WRITE_COLOR);
    return missing;
}
bool Graphics::update_fog(const Engine& engine) {
    if(!ready() || !engine.fog_enabled())return false;
    // Both screens can reuse the mask while native player vision is unchanged.
    const auto revision=engine.fog_revision();if(revision==fog_revision_)return true;
    C2D_Flush();fog_slot_^=1;auto* out=static_cast<uint16_t*>(fog_texture_[fog_slot_].data);
    uint8_t* prev=fog_prev_[fog_slot_].data();
    uint8_t alpha[256];
    constexpr unsigned x_offset[8]={0,1,4,5,16,17,20,21};
    for(unsigned y=0;y<fog_side_;++y){
        engine.fog_alpha_row(y,alpha,fog_side_);
        uint8_t* prow=prev+size_t(y)*fog_side_;
        const unsigned row_offset=(y&1)*2+(y&2)*4+(y&4)*8;
        auto* row=out+(y/8)*fog_side_*8+row_offset;
        for(unsigned x=0;x<fog_side_;x+=8){
            if(std::memcmp(prow+x,alpha+x,8)==0)continue;
            std::memcpy(prow+x,alpha+x,8);
            auto* block=row+x*8;
            for(unsigned i=0;i<8;++i)block[x_offset[i]]=alpha[x+i];
        }
    }
    C3D_TexFlush(&fog_texture_[fog_slot_]);fog_revision_=revision;return true;
}
void Graphics::fog(const Engine& engine,int cx,int cy,float scale){
    if(!update_fog(engine))return;
    const float extent=fog_side_*32.f;
    const float rcx=scale==1.0f?float(cx):snap_world(cx,scale)/scale;
    const float rcy=scale==1.0f?float(cy):snap_world(cy,scale)/scale;
    const float vw=400.0f/scale,vh=240.0f/scale;
    Tex3DS_SubTexture sub={400,240,rcx/extent,1-rcy/extent,(rcx+vw)/extent,1-(rcy+vh)/extent};
    C2D_DrawImageAt({&fog_texture_[fog_slot_],&sub},0,0,0,nullptr,1,1);
}
void Graphics::fog_minimap(const Engine& engine,float x,float y,float w,float h){
    if(!update_fog(engine))return;
    Tex3DS_SubTexture sub={static_cast<u16>(width_),static_cast<u16>(height_),0,1,width_/float(fog_side_),1-height_/float(fog_side_)};
    C2D_DrawImageAt({&fog_texture_[fog_slot_],&sub},x,y,0,nullptr,w/width_,h/height_);
}
bool Graphics::minimap_markers(const UnitMarker* units,std::size_t count,const UnitView* remembered,std::size_t remembered_count,bool observer,unsigned map_w,unsigned map_h,std::uint64_t revision,float x,float y,float w,float h){
    if(!ready() || !map_w || !map_h)return false;
    if(!minimap_markers_[0].data){
        if(linearSpaceFree()<128*1024)return false;
        for(auto& tex:minimap_markers_){
            if(!C3D_TexInit(&tex,128,128,GPU_RGBA5551)){
                for(auto& t:minimap_markers_)if(t.data){C3D_TexDelete(&t);t={};}
                return false;
            }
            C3D_TexSetFilter(&tex,GPU_NEAREST,GPU_NEAREST);
            C3D_TexSetWrap(&tex,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
        }
        markers_revision_=~0ull;
    }
    if(revision!=markers_revision_){
        C2D_Flush();
        markers_slot_^=1;
        auto* out=static_cast<uint16_t*>(minimap_markers_[markers_slot_].data);
        std::memset(out,0,128*128*sizeof(uint16_t));
        auto plot=[&](int wx,int wy,uint16_t col){
            const int px=wx*128/int(map_w),py=wy*128/int(map_h);
            for(int dy=0;dy<2;++dy)for(int dx=0;dx<2;++dx){
                const unsigned mx=unsigned(px+dx),my=unsigned(py+dy);
                if(mx>=128 || my>=128)continue;
                const unsigned m=(mx&1)|((my&1)<<1)|((mx&2)<<1)|((my&2)<<2)|((mx&4)<<2)|((my&4)<<3);
                out[((my>>3)*16+(mx>>3))*64+m]=col;
            }
        };
        constexpr uint16_t c_green=(100u>>3)<<11|(240u>>3)<<6|(180u>>3)<<1|1;
        constexpr uint16_t c_red=(240u>>3)<<11|(110u>>3)<<6|(100u>>3)<<1|1;
        constexpr uint16_t c_blue=(100u>>3)<<11|(150u>>3)<<6|(255u>>3)<<1|1;
        constexpr uint16_t c_lime=(90u>>3)<<11|(220u>>3)<<6|(80u>>3)<<1|1;
        constexpr uint16_t c_gray=(155u>>3)<<11|(170u>>3)<<6|(180u>>3)<<1|1;
        for(std::size_t i=0;i<count;++i){
            const auto& u=units[i];
            const uint16_t c=u.selected?c_green:u.owner==0?(observer?c_red:c_green):u.owner==1?c_blue:u.owner==2?c_lime:c_gray;
            plot(u.x,u.y,c);
        }
        for(std::size_t i=0;i<remembered_count;++i){
            const auto& r=remembered[i];
            plot(r.x,r.y,r.owner==1?c_blue:c_gray);
        }
        C3D_TexFlush(&minimap_markers_[markers_slot_]);
        markers_revision_=revision;
    }
    Tex3DS_SubTexture sub={128,128,0,1,1,0};
    return C2D_DrawImageAt({&minimap_markers_[markers_slot_],&sub},x,y,0,nullptr,w/128.f,h/128.f);
}
bool Graphics::ui_image(const SpriteView& view,float x,float y,float scale,const Engine& engine,unsigned clip_width,unsigned clip_left){
    if(!ready() || view.image<65380 || view.image>group_wireframe_image)return false;
    // Share this frame's pin age with the world, rather than evicting textures
    // still referenced by the top screen's queued GPU draws.
    const auto key=sprite_key(view.image,view.frame,view.owner);auto* found=cache_.find(key);
    if(!found){
        C2D_Flush();bool dirty[8]{};if(!cache_frame(view,engine,dirty))return false;
        found=cache_.find(key);if(!found)return false;
        // Bind the uploaded page itself. Citro2D caches its last texture:
        // forcing another page would make a same-texture draw sample it.
        C3D_TexBind(0,&pages_[found->rect.page]);
    }else found->age=frame_;
    auto rect=found->rect;
    if(clip_left>=rect.width)return false;
    rect.x+=clip_left;rect.width-=clip_left;
    if(clip_width)rect.width=std::min(rect.width,clip_width);
    draw(rect,x+view.x*scale,y+view.y*scale,scale,scale);return true;
}
bool Graphics::cursor(const SpriteView& v,float x,float y,const Engine& engine) {
    if(!ready() || v.image<cursor_image_base || v.image>=cursor_image_base+cursor_count)return false;
    const auto info=engine.sprite_info(v.image,v.frame);
    if(!info.valid || !info.width || !info.height || info.width>64 || info.height>64)return false;
    const auto key=sprite_key(v.image,v.frame,11);
    if(cursor_key_!=key){
        if(!engine.sprite_pixels(v.image,v.frame,11,cursor_pixels_,64*64))return false;
        // Alternate uploads so the preceding GPU frame can keep its texture.
        C2D_Flush();cursor_slot_^=1;auto* out=static_cast<uint16_t*>(cursor_texture_[cursor_slot_].data);std::fill_n(out,64*64,0);
        for(unsigned row=0;row<info.height;++row)for(unsigned col=0;col<info.width;++col){
            const unsigned morton=(col&1)|((row&1)<<1)|((col&2)<<1)|((row&2)<<2)|((col&4)<<2)|((row&4)<<3);
            out[((row/8)*8+col/8)*64+morton]=cursor_pixels_[row*info.width+col];
        }
        C3D_TexFlush(&cursor_texture_[cursor_slot_]);cursor_key_=key;
    }
    Tex3DS_SubTexture sub={static_cast<u16>(info.width),static_cast<u16>(info.height),0,1,info.width/64.f,1-info.height/64.f};
    return C2D_DrawImageAt({&cursor_texture_[cursor_slot_],&sub},x+v.x,y+v.y,0,nullptr,1,1);
}
void Graphics::minimap(float x,float y,float width,float height) {
    if(ready()) draw(minimap_,x,y,width/minimap_.width,height/minimap_.height);
}
}

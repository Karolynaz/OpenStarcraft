#include "graphics.h"
#include "graphics_format.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>
namespace port3ds {
namespace {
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
    if (page_count_ || cursor_texture_[0].data || cursor_texture_[1].data) C3D_FrameSync();
    for(auto& texture:fog_texture_){if(texture.data)C3D_TexDelete(&texture);texture={};}fog_slot_=0;fog_frame_=~0u;
    for(auto& texture:cursor_texture_){if(texture.data)C3D_TexDelete(&texture);texture={};}cursor_key_=~0u;cursor_slot_=0;
    for (unsigned i=0;i<page_count_;++i) C3D_TexDelete(&pages_[i]);
    if(terrain_file_){std::fclose(terrain_file_);terrain_file_=nullptr;}terrain_slots_={};terrain_lookup_.clear();terrain_age_=0;terrain_view_={};
    page_count_=0; loaded_=false;
    tiles_.clear(); map_.clear(); sprites_.clear();decltype(cache_){}.swap(cache_);std::vector<uint16_t>().swap(scratch_);terrain_pages_=0;std::memset(occupied_,0,sizeof occupied_);
}
unsigned Graphics::texture_bytes() const { return page_count_*atlas_page_bytes+(cursor_texture_[0].data?64*64*4:0)+(fog_texture_[0].data?fog_side_*fog_side_*4:0); }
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
        cache_.reserve(2048);scratch_.resize(512*512);frame_=0;cache_misses_=cache_overflows_=upload_pixels_=0;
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
C2D_Image Graphics::image(const Rect& r, Tex3DS_SubTexture& sub) {
    sub={static_cast<u16>(r.width),static_cast<u16>(r.height),r.x/512.0f,1-r.y/512.0f,
         (r.x+r.width)/512.0f,1-(r.y+r.height)/512.0f};
    return {&pages_[r.page],&sub};
}
void Graphics::draw(const Rect& r, float x, float y, float sx, float sy, bool flip, bool shadow,unsigned opacity,float depth) {
    if(!r.width || !r.height) return;
    Tex3DS_SubTexture sub; const auto img=image(r,sub);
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
bool Graphics::stream_terrain(unsigned x0,unsigned y0,unsigned x1,unsigned y1){
    const std::array<unsigned,4> view{{x0,y0,x1,y1}};
    if(view==terrain_view_)return true;
    ++terrain_age_;
    // Pin all already-resident viewport tiles before evicting old locations.
    for(unsigned y=y0;y<y1;++y)for(unsigned x=x0;x<x1;++x){const unsigned id=map_[y*width_+x];const int slot=terrain_lookup_[id];if(slot>=0)terrain_slots_[slot].age=terrain_age_;}
    bool dirty[2]{};uint16_t pixels[1024];
    for(unsigned y=y0;y<y1;++y)for(unsigned x=x0;x<x1;++x){const unsigned id=map_[y*width_+x];int slot=terrain_lookup_[id];
        if(slot<0){
            slot=0;for(unsigned i=1;i<terrain_slots_.size();++i)if(terrain_slots_[i].age<terrain_slots_[slot].age)slot=i;
            if(terrain_slots_[slot].age==terrain_age_ || std::fseek(terrain_file_,terrain_offset_+long(id)*2048,SEEK_SET) || std::fread(pixels,2,1024,terrain_file_)!=1024){std::snprintf(error_,sizeof error_,"Cannot stream terrain tile from SD");loaded_=false;return false;}
            if(!dirty[0] && !dirty[1])C3D_FrameSync();
            const auto r=terrain_rect(slot);auto* out=static_cast<uint16_t*>(pages_[r.page].data);
            for(unsigned row=0;row<32;++row)for(unsigned col=0;col<32;++col){const unsigned px=r.x+col,py=r.y+row,m=(px&1)|((py&1)<<1)|((px&2)<<1)|((py&2)<<2)|((px&4)<<2)|((py&4)<<3);out[((py/8)*64+px/8)*64+m]=pixels[row*32+col];}
            const auto old=terrain_slots_[slot].tile;if(old<terrain_lookup_.size())terrain_lookup_[old]=-1;
            terrain_slots_[slot].tile=id;terrain_lookup_[id]=short(slot);tiles_[id]=r;dirty[r.page]=true;
        }
        terrain_slots_[slot].age=terrain_age_;
    }
    terrain_view_=view;
    for(unsigned i=0;i<2;++i)if(dirty[i])C3D_TexFlush(&pages_[i]);return true;
}
void Graphics::terrain(int cx,int cy) {
    if(!ready()) return;
    const unsigned x0=std::max(0,cx/32), y0=std::max(0,cy/32);
    const unsigned x1=std::min(width_,static_cast<unsigned>((cx+431)/32));
    const unsigned y1=std::min(height_,static_cast<unsigned>((cy+271)/32));
    if(terrain_file_ && !stream_terrain(x0,y0,x1,y1))return;
    // Terrain quads do not overlap; group by texture for bounded draw batches.
    for(unsigned page=0;page<terrain_pages_;++page)
        for(unsigned y=y0;y<y1;++y) for(unsigned x=x0;x<x1;++x) {
            const auto& r=tiles_[map_[y*width_+x]];
            if(r.page==page) draw(r,static_cast<int>(x*32)-cx,static_cast<int>(y*32)-cy);
        }
}
void Graphics::release(const Rect& r) {
    const unsigned w=(r.width+31)/32,h=(r.height+31)/32,x=r.x/32,y=r.y/32;
    const unsigned mask=((1u<<w)-1)<<x;for(unsigned n=0;n<h;++n)occupied_[r.page][y+n]&=~mask;
}
bool Graphics::allocate(unsigned w,unsigned h,Rect& result) {
    const unsigned bw=(w+31)/32,bh=(h+31)/32;if(!bw || !bh || bw>16 || bh>16)return false;
    for(;;){
        for(unsigned p=terrain_pages_;p<page_count_;++p)for(unsigned y=0;y+bh<=16;++y)for(unsigned x=0;x+bw<=16;++x){
            const unsigned mask=((1u<<bw)-1)<<x;bool free=true;
            for(unsigned n=0;n<bh;++n)if(occupied_[p][y+n]&mask){free=false;break;}
            if(!free)continue;for(unsigned n=0;n<bh;++n)occupied_[p][y+n]|=mask;
            result={p,x*32,y*32,w,h};return true;
        }
        auto oldest=cache_.end();for(auto it=cache_.begin();it!=cache_.end();++it)if(it->second.age!=frame_ && (oldest==cache_.end() || it->second.age<oldest->second.age))oldest=it;
        if(oldest==cache_.end())return false;release(oldest->second.rect);cache_.erase(oldest);
    }
}
bool Graphics::cache_frame(const SpriteView& v,const Engine& engine,bool dirty[8]) {
    const auto key=sprite_key(v.image,v.frame,v.owner);auto found=cache_.find(key);
    if(found!=cache_.end()){found->second.age=frame_;return true;}
    const auto info=engine.sprite_info(v.image,v.frame);if(!info.valid)return false;
    if(!info.width || !info.height){cache_.emplace(key,Cached{{terrain_pages_,0,0,0,0},frame_});return true;}
    Rect r;if(!allocate(info.width,info.height,r))return false;
    if(!engine.sprite_pixels(v.image,v.frame,v.owner,scratch_.data(),scratch_.size())){release(r);return false;}
    auto* out=(uint16_t*)pages_[r.page].data;
    for(unsigned y=0;y<r.height;++y)for(unsigned x=0;x<r.width;++x){
        const unsigned px=r.x+x,py=r.y+y;
        const unsigned morton=(px&1)|((py&1)<<1)|((px&2)<<1)|((py&2)<<2)|((px&4)<<2)|((py&4)<<3);
        out[((py/8)*64+px/8)*64+morton]=scratch_[y*r.width+x];
    }
    cache_.emplace(key,Cached{r,frame_});dirty[r.page]=true;++cache_misses_;upload_pixels_+=r.width*r.height;return true;
}
unsigned Graphics::sprites(const SpriteView* views,std::size_t count,int cx,int cy,const Engine& engine) {
    if(!ready())return count;++frame_;bool dirty[8]{};
    // Pin every texture used by this frame before any eviction/upload. No
    // queued Citro2D sprite can reference a rectangle overwritten this frame.
    const Cached* ready[2048];
    const bool bounded=count<=2048;
    bool all_cached=true;
    for(size_t i=0;i<count;++i){
        auto it=cache_.find(sprite_key(views[i].image,views[i].frame,views[i].owner));
        if(it==cache_.end())all_cached=false;
        else it->second.age=frame_;
        if(bounded)ready[i]=it==cache_.end()?nullptr:&it->second;
    }
    bool fits=true;
    if(!all_cached)for(size_t i=0;i<count;++i){
        if(bounded && ready[i])continue;
        if(!cache_frame(views[i],engine,dirty)){fits=false;break;}
    }
    if(!fits){
        cache_.clear();std::memset(occupied_,0,sizeof occupied_);
        std::vector<size_t> sorted(count);for(size_t i=0;i<count;++i)sorted[i]=i;
        std::sort(sorted.begin(),sorted.end(),[&](size_t a,size_t b){const auto x=engine.sprite_info(views[a].image,views[a].frame),y=engine.sprite_info(views[b].image,views[b].frame);return x.height*x.width>y.height*y.width;});
        for(auto i:sorted)cache_frame(views[i],engine,dirty);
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
        for(size_t i=0;i<count;++i){const auto& v=views[i];auto it=cache_.find(sprite_key(v.image,v.frame,v.owner));
            if(it==cache_.end()){++missing;++cache_overflows_;continue;}
            if(additive!=v.additive){additive=v.additive;set_blend(additive);}
            draw(it->second.rect,v.x-cx,v.y-cy,1,1,v.flipped,v.shadow,v.opacity);
        }
        if(additive)set_blend(false);
        return missing;
    }
    if(!all_cached)for(size_t i=0;i<count;++i) {
        // Repacking invalidates all prior pointers. Incremental insertions
        // preserve references to pinned unordered_map entries.
        if(fits && ready[i])continue;
        ready[i]=nullptr;
        const auto& v=views[i];auto it=cache_.find(sprite_key(v.image,v.frame,v.owner));
        if(it==cache_.end()){++missing;++cache_overflows_;continue;}
        ready[i]=&it->second;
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
        draw(entry->rect,v.x-cx,v.y-cy,1,1,v.flipped,false,255,(i+1)*depth_step);
    }
    C2D_Flush();C3D_DepthTest(true,GPU_GEQUAL,GPU_WRITE_COLOR);
    bool additive=false;
    for(size_t i=0;i<count;++i) {
        const auto& v=views[i];if(!ready[i] || (!v.shadow && v.opacity==255 && !v.additive))continue;
        if(additive!=v.additive){
            additive=v.additive;set_blend(additive);
        }
        draw(ready[i]->rect,v.x-cx,v.y-cy,1,1,v.flipped,v.shadow,v.opacity,(i+1)*depth_step);
    }
    if(additive)set_blend(false);
    // The following selection bars, cursor, text and minimap are UI overlays.
    C2D_Flush();C3D_DepthTest(false,GPU_ALWAYS,GPU_WRITE_COLOR);
    return missing;
}
bool Graphics::update_fog(const Engine& engine) {
    if(!ready() || !engine.fog_enabled())return false;
    const auto frame=engine.frame();if(frame==fog_frame_)return true;
    C2D_Flush();fog_slot_^=1;auto* out=static_cast<uint16_t*>(fog_texture_[fog_slot_].data);
    uint8_t alpha[256];
    constexpr unsigned x_offset[8]={0,1,4,5,16,17,20,21};
    for(unsigned y=0;y<fog_side_;++y){
        engine.fog_alpha_row(y,alpha,fog_side_);
        const unsigned row_offset=(y&1)*2+(y&2)*4+(y&4)*8;
        auto* row=out+(y/8)*fog_side_*8+row_offset;
        for(unsigned x=0;x<fog_side_;x+=8){
            auto* block=row+x*8;
            for(unsigned i=0;i<8;++i)block[x_offset[i]]=alpha[x+i];
        }
    }
    C3D_TexFlush(&fog_texture_[fog_slot_]);fog_frame_=frame;return true;
}
void Graphics::fog(const Engine& engine,int cx,int cy){
    if(!update_fog(engine))return;
    const float extent=fog_side_*32.f;
    Tex3DS_SubTexture sub={400,240,cx/extent,1-cy/extent,(cx+400)/extent,1-(cy+240)/extent};
    C2D_DrawImageAt({&fog_texture_[fog_slot_],&sub},0,0,0,nullptr,1,1);
}
void Graphics::fog_minimap(const Engine& engine,float x,float y,float w,float h){
    if(!update_fog(engine))return;
    Tex3DS_SubTexture sub={static_cast<u16>(width_),static_cast<u16>(height_),0,1,width_/float(fog_side_),1-height_/float(fog_side_)};
    C2D_DrawImageAt({&fog_texture_[fog_slot_],&sub},x,y,0,nullptr,w/width_,h/height_);
}
bool Graphics::ui_image(const SpriteView& view,float x,float y,float scale,const Engine& engine,unsigned clip_width,unsigned clip_left){
    if(!ready() || view.image<65380 || view.image>group_wireframe_image)return false;
    // Share this frame's pin age with the world, rather than evicting textures
    // still referenced by the top screen's queued GPU draws.
    const auto key=sprite_key(view.image,view.frame,view.owner);auto found=cache_.find(key);
    if(found==cache_.end()){
        C2D_Flush();bool dirty[8]{};if(!cache_frame(view,engine,dirty))return false;
        found=cache_.find(key);if(found==cache_.end())return false;
        // Bind the uploaded page itself. Citro2D caches its last texture:
        // forcing another page would make a same-texture draw sample it.
        C3D_TexBind(0,&pages_[found->second.rect.page]);
    }else found->second.age=frame_;
    auto rect=found->second.rect;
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

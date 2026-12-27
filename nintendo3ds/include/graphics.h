#pragma once
#include <algorithm>
#include <new>
#include "engine.h"
#include <citro2d.h>
#include <vector>
#include <cstdio>
#include <unordered_map>
namespace port3ds {
class Graphics {
 struct Rect {unsigned page,x,y,width,height;};
 struct Sprite {std::uint32_t key;Rect rect;};
 struct Cached {Rect rect;std::uint64_t age=0;};
 C3D_Tex pages_[8]{},cursor_texture_[2]{},fog_texture_[2]{};
 TerrainData terrain_ram_;
 FILE* terrain_file_=nullptr;long terrain_offset_=0;
 struct TerrainSlot {unsigned tile=~0u;std::uint64_t age=0;};
 std::array<TerrainSlot,496> terrain_slots_{};std::vector<short> terrain_lookup_;std::uint64_t terrain_age_=0;
 std::array<unsigned,4> terrain_view_{};
 Rect terrain_rect(unsigned slot)const;
 bool upload_terrain_tiles(const unsigned short* ids,std::size_t count,bool (&dirty)[2],std::uint64_t* read_ticks);
 bool stream_terrain(unsigned x0,unsigned y0,unsigned x1,unsigned y1,std::uint64_t* read_ticks);
 C3D_Tex marker_texture_[2]{};
 C3D_Tex star_texture_{};
 void load_stars();
 void draw_stars(int cx,int cy,int width,int height);
 unsigned marker_slot_=0;
 std::uint64_t marker_revision_=~std::uint64_t(0);
 bool fog_initialized_[2]{};
 std::uint32_t fog_slot_revision_[2]{};
 unsigned fog_side_=64,fog_slot_=0;std::uint32_t fog_revision_=~0u;
 void allocate_terrain_page();
 void finish_load();
 bool update_fog(const Engine&);
 unsigned cursor_slot_=0;
 std::uint32_t cursor_key_=~0u;
 uint16_t cursor_pixels_[64*64]{};
 unsigned page_count_=0,terrain_pages_=0,width_=0,height_=0;
 std::vector<Rect> tiles_;
 std::vector<unsigned short> map_;
 std::vector<Sprite> sprites_;
 class FlatCache {
    struct Entry {uint32_t key=0;uint8_t state=0;Cached second{};};
    std::vector<Entry> entries_;
    unsigned deleted_=0;
    // Eviction candidates gathered by one table scan, oldest first. Entries
    // are rechecked before use: a slot may be erased or refilled meanwhile.
    std::vector<Entry*> victims_;
    std::size_t next_victim_=0;
    std::uint64_t victims_frame_=~std::uint64_t(0);
    void forget_victims(){victims_.clear();next_victim_=0;victims_frame_=~std::uint64_t(0);}
    static constexpr unsigned capacity=4096;
    unsigned bucket(uint32_t key) const {return ((key^(key>>16))*0x9e3779b9u)>>(32-12);}
 public:
    void reserve(){entries_.resize(capacity);forget_victims();}
    void clear(){std::fill(entries_.begin(),entries_.end(),Entry{});deleted_=0;forget_victims();}
    Entry* end(){return nullptr;}
    Entry* find(uint32_t key){
        unsigned index=bucket(key);
        for(unsigned n=0;n<capacity;++n,index=(index+1)&(capacity-1)){
            auto& e=entries_[index];
            if(!e.state)return nullptr;
            if(e.state==1 && e.key==key)return &e;
        }
        return nullptr;
    }
    bool emplace(uint32_t key,Cached value){
        unsigned index=bucket(key),first_deleted=capacity;
        for(unsigned n=0;n<capacity;++n,index=(index+1)&(capacity-1)){
            auto& e=entries_[index];
            if(e.state==2 && first_deleted==capacity)first_deleted=index;
            if(!e.state){
                if(first_deleted==capacity){e={key,1,value};return true;}
                break;
            }
        }
        if(first_deleted==capacity)return false;
        entries_[first_deleted]={key,1,value};--deleted_;return true;
    }
    void erase(Entry* entry){entry->state=2;++deleted_;}
    // Least recently used entry not pinned by this frame. Amortized: a full
    // scan refills up to 128 candidates instead of one scan per eviction.
    Entry* oldest(uint64_t frame){
        if(victims_frame_!=frame){victims_.clear();next_victim_=0;victims_frame_=frame;}
        for(bool refilled=false;;refilled=true){
            while(next_victim_<victims_.size()){
                auto* e=victims_[next_victim_++];
                if(e->state==1 && e->second.age!=frame)return e;
            }
            if(refilled)return nullptr;
            victims_.clear();next_victim_=0;
            try{
                for(auto& e:entries_)if(e.state==1 && e.second.age!=frame)victims_.push_back(&e);
            }catch(const std::bad_alloc&){
                victims_.clear();
                Entry* candidate=nullptr;
                for(auto& e:entries_)if(e.state==1 && e.second.age!=frame &&
                   (!candidate || e.second.age<candidate->second.age))candidate=&e;
                return candidate;
            }
            // Table order breaks ties, matching the former single-scan choice.
            auto by_age=[](const Entry* a,const Entry* b){return a->second.age!=b->second.age?a->second.age<b->second.age:a<b;};
            const std::size_t keep=std::min<std::size_t>(128,victims_.size());
            std::partial_sort(victims_.begin(),victims_.begin()+keep,victims_.end(),by_age);
            victims_.resize(keep);
        }
    }
    void compact(){
        if(deleted_<capacity/4)return;
        try{
            FlatCache replacement;
            replacement.reserve();
            for(auto& e:entries_)if(e.state==1)replacement.emplace(e.key,e.second);
            *this=std::move(replacement);
            forget_victims();
        }catch(const std::bad_alloc&){}
    }
 };
 FlatCache cache_;

 uint16_t occupied_[8][16]{};
 std::uint64_t frame_=0;
 unsigned cache_misses_=0,cache_overflows_=0,upload_pixels_=0;
 unsigned draw_drops_=0,cache_evictions_=0;
 Rect minimap_{};bool loaded_=false;
 char error_[160]="Graphics not loaded";
 C2D_Image image(const Rect&,Tex3DS_SubTexture&);
 void draw(const Rect&,float,float,float sx=1,float sy=1,bool flip=false,bool shadow=false,unsigned opacity=255,float depth=0);
 bool allocate(unsigned w,unsigned h,Rect& result);
 void release(const Rect&);
 bool cache_frame(const SpriteView&,const Engine&,bool dirty[8]);
public:
 ~Graphics();bool load(const char*,unsigned signature);void clear();
 bool ready()const{return loaded_;}const char* error()const{return error_;}
 unsigned texture_bytes()const;
 unsigned cache_misses()const{return cache_misses_;}unsigned cache_overflows()const{return cache_overflows_;}unsigned upload_pixels()const{return upload_pixels_;}
 // Per-sample counters: Citro2D draws refused for lack of vertex space, and
 // sprite-cache entries evicted to make room.
 unsigned take_draw_drops(){const auto n=draw_drops_;draw_drops_=0;return n;}
 unsigned take_cache_evictions(){const auto n=cache_evictions_;cache_evictions_=0;return n;}
 bool load(const Engine&,const char* root);
 void terrain(int,int,std::uint64_t* read_ticks=nullptr,int width=400,int height=240);
 unsigned sprites(const SpriteView*,std::size_t,int,int,const Engine&);
 void fog(const Engine&,int camera_x,int camera_y,int width=400,int height=240);
 void fog_minimap(const Engine&,float,float,float,float);
 bool ui_image(const SpriteView&,float x,float y,float scale,const Engine&,unsigned clip_width=0,unsigned clip_left=0);
 bool cursor(const SpriteView&,float,float,const Engine&);
 bool minimap_markers(float x,float y,float width,float height,
     const UnitMarker* units,std::size_t count,const UnitView* memories,std::size_t remembered,
     bool observer,std::uint64_t revision);
 void minimap(float,float,float,float);
};
}

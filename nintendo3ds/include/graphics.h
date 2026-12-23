#pragma once
#include "engine.h"
#include <citro2d.h>
#include <new>
#include <vector>
#include <cstdio>
namespace port3ds {
class Graphics {
 struct Rect {unsigned page,x,y,width,height;};
 struct Sprite {std::uint32_t key;Rect rect;};
 struct Cached {Rect rect;std::uint64_t age=0;};
 struct FlatCache {
  struct Slot {std::uint32_t key=0;Cached value{};std::uint8_t state=0;};
  static constexpr unsigned capacity=4096,mask=capacity-1;
  std::vector<Slot> slots;
  unsigned count=0,tombstones=0;
  static unsigned hash(std::uint32_t k){const std::uint32_t h=k*2654435761u;return (h^(h>>16))&mask;}
  void reserve(){if(slots.size()!=capacity)slots.assign(capacity,Slot{});}
  void clear(){count=tombstones=0;if(!slots.empty())std::fill(slots.begin(),slots.end(),Slot{});}
  void reset(){count=tombstones=0;std::vector<Slot>().swap(slots);}
  Cached* find(std::uint32_t key){
   if(slots.empty())return nullptr;
   unsigned i=hash(key);
   for(unsigned n=0;n<capacity;++n){
    auto& s=slots[i];
    if(s.state==0)return nullptr;
    if(s.state==1 && s.key==key)return &s.value;
    i=(i+1)&mask;
   }
   return nullptr;
  }
  Cached* insert(std::uint32_t key,const Cached& v){
   reserve();
   unsigned i=hash(key),first_tomb=capacity;
   for(unsigned n=0;n<capacity;++n){
    auto& s=slots[i];
    if(s.state==0){
     auto& dst=slots[first_tomb<capacity?first_tomb:i];
     if(dst.state==2)--tombstones;
     dst.key=key;dst.value=v;dst.state=1;++count;return &dst.value;
    }
    if(s.state==2 && first_tomb==capacity)first_tomb=i;
    else if(s.state==1 && s.key==key){s.value=v;return &s.value;}
    i=(i+1)&mask;
   }
   if(first_tomb<capacity){
    auto& dst=slots[first_tomb];--tombstones;
    dst.key=key;dst.value=v;dst.state=1;++count;return &dst.value;
   }
   return nullptr;
  }
  void erase_slot(std::uint32_t key){
   unsigned i=hash(key);
   for(unsigned n=0;n<capacity;++n){
    auto& s=slots[i];
    if(s.state==0)return;
    if(s.state==1 && s.key==key){s.state=2;--count;++tombstones;return;}
    i=(i+1)&mask;
   }
  }
  void compact(){
   if(slots.empty() || !tombstones)return;
   try {
    std::vector<Slot> old=slots;
    clear();
    for(const auto& s:old)if(s.state==1)insert(s.key,s.value);
   } catch(const std::bad_alloc&) {
    clear();
   }
  }
  template<class F>void for_each(F&& fn){
   for(auto& s:slots)if(s.state==1)fn(s.key,s.value);
  }
 };
 C3D_Tex pages_[8]{},cursor_texture_[2]{},fog_texture_[2]{},minimap_markers_[2]{};
 FILE* terrain_file_=nullptr;long terrain_offset_=0;bool terrain_ram_=false;
 struct TerrainSlot {unsigned tile=~0u;std::uint64_t age=0;};
 std::array<TerrainSlot,496> terrain_slots_{};std::vector<short> terrain_lookup_;std::uint64_t terrain_age_=0;
 std::array<unsigned,4> terrain_view_{};
 Rect terrain_rect(unsigned slot)const;
 bool upload_terrain_tiles(const unsigned short* ids,std::size_t count,bool (&dirty)[2],std::uint64_t* read_ticks,const Engine* engine=nullptr);
 bool stream_terrain(unsigned x0,unsigned y0,unsigned x1,unsigned y1,std::uint64_t* read_ticks,const Engine* engine=nullptr);
 unsigned fog_side_=64,fog_slot_=0;std::uint32_t fog_revision_=~0u;
 std::vector<std::uint8_t> fog_prev_[2];
 bool update_fog(const Engine&);
 unsigned cursor_slot_=0,markers_slot_=0;
 std::uint64_t markers_revision_=~0ull;
 std::uint32_t cursor_key_=~0u;
 uint16_t cursor_pixels_[64*64]{};
 unsigned page_count_=0,terrain_pages_=0,width_=0,height_=0;
 std::vector<Rect> tiles_;
 std::vector<unsigned short> map_;
 std::vector<Sprite> sprites_;
 FlatCache cache_;
 uint16_t occupied_[8][16]{};
 std::uint64_t frame_=0;
 unsigned cache_misses_=0,cache_overflows_=0,upload_pixels_=0;
 Rect minimap_{};bool loaded_=false;
 char error_[160]="Graphics not loaded";
 C2D_Image image(const Rect&,Tex3DS_SubTexture&,bool uv_bias=false);
 void draw(const Rect&,float,float,float sx=1,float sy=1,bool flip=false,bool shadow=false,unsigned opacity=255,float depth=0,bool uv_bias=false);
 bool allocate(unsigned w,unsigned h,Rect& result);
 void release(const Rect&);
 bool cache_frame(const SpriteView&,const Engine&,bool dirty[8]);
public:
 ~Graphics();bool load(const char*,unsigned signature);bool load_ram(const Engine&);void clear();
 bool ready()const{return loaded_;}const char* error()const{return error_;}
 unsigned texture_bytes()const;
 unsigned cache_misses()const{return cache_misses_;}unsigned cache_overflows()const{return cache_overflows_;}unsigned upload_pixels()const{return upload_pixels_;}
 void terrain(int cx,int cy,std::uint64_t* read_ticks=nullptr,float scale=1.0f);
 void terrain(int cx,int cy,const Engine& engine,std::uint64_t* read_ticks=nullptr,float scale=1.0f);
 unsigned sprites(const SpriteView*,std::size_t,int,int,const Engine&,float scale=1.0f);
 void fog(const Engine&,int camera_x,int camera_y,float scale=1.0f);
 void fog_minimap(const Engine&,float,float,float,float);
 bool minimap_markers(const UnitMarker* units,std::size_t count,const UnitView* remembered,std::size_t remembered_count,bool observer,unsigned map_w,unsigned map_h,std::uint64_t revision,float x,float y,float w,float h);
 bool ui_image(const SpriteView&,float x,float y,float scale,const Engine&,unsigned clip_width=0,unsigned clip_left=0);
 bool cursor(const SpriteView&,float,float,const Engine&);
 void minimap(float,float,float,float);
};
}

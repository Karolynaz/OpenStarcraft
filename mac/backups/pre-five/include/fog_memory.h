#pragma once
#include "engine.h"
#include "bwgame.h"
namespace port3ds {namespace detail {
// Only copy information while native player-zero sight reveals it. Never keep
// native pointers: unit slots can be recycled or hidden buildings can change.
class FogMemory {
    struct Building {
        bwgame::unit_id_32 id;
        int x=0,y=0;
        unsigned owner=0,type=0,stamp=0,count=0;
        bool active=false,visible=false;
        std::array<SpriteView,16> images;
    };
    std::array<Building,512> buildings_;
    std::vector<unsigned char> creep_;unsigned width_=0,height_=0;
    // Between creep changes only blocks with an unseen difference can gain
    // new information when the player's vision moves.
    static constexpr size_t block_size=64;
    std::vector<unsigned char> pending_;
    uint32_t revision_=0;
    bool first_update_=true;
    void update_creep(const bwgame::state& st) {
        const bool rescan=first_update_ || revision_!=st.creep_revision;
        for(size_t block=0;block<pending_.size();++block){
            if(!rescan && !pending_[block])continue;
            bool hidden_difference=false;
            const size_t end=std::min(creep_.size(),(block+1)*block_size);
            for(size_t i=block*block_size;i<end;++i){
                const auto& tile=st.tiles[i];
                const bool current=(tile.flags&bwgame::tile_t::flag_has_creep)!=0;
                if(!(tile.visible&1))creep_[i]=current;
                else if(creep_[i]!=current)hidden_difference=true;
            }
            pending_[block]=hidden_difference;
        }
        revision_=st.creep_revision;
        first_update_=false;
    }
public:
    template<class Archive> void transfer_snapshot(Archive& archive) {
        archive.fields(width_,height_);
        if(width_>256 || height_>256)throw std::runtime_error("Invalid remembered map dimensions");
        if(archive.reading()){
            creep_.resize(size_t(width_)*height_);
            pending_.resize((creep_.size()+block_size-1)/block_size);
            first_update_=true;
        }
        archive.bytes(creep_.data(),creep_.size());
        const auto count=archive.version()>=2?buildings_.size():64;
        if(archive.reading())for(auto& b:buildings_)b.active=false;
        for(size_t slot=0;slot<count;++slot){
            auto& building=buildings_[slot];
            archive.value(building.active);
            if(!building.active)continue;
            archive.fields(building.id,building.x,building.y,building.owner,building.type,
                           building.stamp,building.count,building.visible);
            if(building.type>=228 || building.id.index()>Engine::unit_capacity || building.count>building.images.size())throw std::runtime_error("Invalid remembered building");
            for(unsigned i=0;i<building.count;++i){
                auto& image=building.images[i];
                archive.fields(image.x,image.y,image.image,image.frame,image.owner,image.flipped,
                               image.shadow,image.order,image.opacity,image.additive);
            }
        }
    }

    static bool image(const bwgame::state_functions& f,const bwgame::sprite_t& sprite,const bwgame::image_t& img,unsigned layer,SpriteView& out) {
        using namespace bwgame;
        if((img.flags&image_t::flag_hidden) && !(img.modifier>=2 && img.modifier<=7) && !(sprite.flags&sprite_t::flag_burrowed))return false;
        if(img.modifier<0 || (img.modifier>7 && img.modifier!=9 && img.modifier!=10 && img.modifier!=12))return false;
        const auto p=f.get_image_map_position(&img);
        const bool trail=img.image_type->id==ImageTypes::IMAGEID_High_Templar_Glow;
        const bool glow=img.modifier==9 && img.image_type->color_shift!=5;
        out={p.x,p.y,unsigned(img.image_type->id),unsigned(img.frame_index),unsigned(sprite.owner),
            (img.flags&image_t::flag_horizontally_flipped)!=0,img.modifier==10,
            ((std::uint64_t(sprite.elevation_level)*8192+sprite.position.y)*4096+sprite.index)*64+layer,
            ((img.modifier>=2 && img.modifier<=7) || (sprite.flags&sprite_t::flag_burrowed))?112u:img.modifier==12?96u:trail?128u:img.modifier==9?(glow?255u:128u):255u,glow};
        return true;
    }
    void reset(){first_update_=true;for(auto& b:buildings_){b.active=false;b.visible=false;b.count=0;}std::fill(creep_.begin(),creep_.end(),0);}
    void update(const bwgame::state_functions& f) {
        using namespace bwgame;const auto& st=f.st;
        const unsigned w=st.game->map_tile_width,h=st.game->map_tile_height;
        if(width_!=w || height_!=h){creep_.assign(size_t(w)*h,0);pending_.resize((creep_.size()+block_size-1)/block_size);first_update_=true;width_=w;height_=h;}
        update_creep(st);
        std::array<short,Engine::unit_capacity+1> slots; // unit_id_32 indices are 1-based
        slots.fill(-1);
        for(size_t i=0;i<buildings_.size();++i){
            auto& b=buildings_[i];
            b.visible=false;
            if(b.active && b.id.index()<slots.size())slots[b.id.index()]=i;
        }
        for(const auto* u:ptr(st.visible_units)) {
            if(u->owner==0 || f.unit_dead(u) || (!f.ut_building(u) && !f.unit_is_mineral_field(u) && !f.unit_is(u,UnitTypes::Resource_Vespene_Geyser)) || f.u_flying(u) ||
               (u->sprite->flags&sprite_t::flag_hidden) || !(u->sprite->visibility_flags&1) || f.unit_is_undetected(u,0))continue;
            const auto id=f.get_unit_id_32(u);Building* slot=nullptr;
            const int known=slots[id.index()];
            if(known>=0 && buildings_[known].active && buildings_[known].id==id)slot=&buildings_[known];
            if(!slot)for(auto& b:buildings_)if(!b.active){slot=&b;break;}
            if(!slot){
                const bool resource=f.ut_resource(u);
                for(auto& candidate:buildings_){
                    const bool candidate_resource=f.ut_resource(f.get_unit_type(UnitTypes(candidate.type)));
                    if(!candidate_resource && resource)continue;
                    if(!slot || (candidate_resource && !f.ut_resource(f.get_unit_type(UnitTypes(slot->type)))) ||
                       (candidate_resource==f.ut_resource(f.get_unit_type(UnitTypes(slot->type))) && candidate.stamp<slot->stamp))
                        slot=&candidate;
                }
                if(!slot)continue;
            }
            slots[id.index()]=short(slot-buildings_.data());
            auto& b=*slot;b.active=true;b.visible=true;b.id=id;b.x=u->sprite->position.x;b.y=u->sprite->position.y;
            b.owner=u->owner;b.type=unsigned(u->unit_type->id);b.stamp=st.current_frame;b.count=0;
            unsigned layer=0;for(const auto& img:reverse(u->sprite->images))if(b.count<b.images.size() && image(f,*u->sprite,img,layer++,b.images[b.count]))++b.count;
        }
        for(auto& b:buildings_)if(b.active && !b.visible) {
            const unsigned x=unsigned(b.x/32),y=unsigned(b.y/32);
            // Re-observing an empty footprint removes the memory. Looking up
            // a hidden unit by ID here would reveal unseen deaths or lift-off.
            if(x>=w || y>=h || !(st.tiles[y*w+x].visible&1))b.active=false;
        }
    }
    bool creep(unsigned x,unsigned y)const{return x<width_ && y<height_ && creep_[y*width_+x];}
    std::size_t images(SpriteView* output,std::size_t capacity,int cx,int cy,const bwgame::state_functions& f,int width=400,int height=240) const {
        std::size_t n=0;
        for(const auto& b:buildings_)if(b.active && !b.visible)for(unsigned i=0;i<b.count && n<capacity;++i){
            const auto& v=b.images[i];const auto& grp=f.st.global->image_grp.at(v.image);
            const auto& frame=grp->frames.at(v.frame);
            if(v.x>=cx+width || v.y>=cy+height || v.x+int(frame.size.x)<=cx || v.y+int(frame.size.y)<=cy)continue;
            output[n++]=v;
        }
        return n;
    }
    std::size_t markers(UnitView* output,std::size_t capacity)const {
        std::size_t n=0;for(const auto& b:buildings_)if(b.active && !b.visible && n<capacity){output[n]={};output[n].x=b.x;output[n].y=b.y;output[n].owner=b.owner;output[n++].type=b.type;}return n;
    }
};
}}

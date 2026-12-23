#include "engine.h"
#include "native_snapshot.h"
#include "actions.h"
#include "graphics_format.h"
#include "battle_ai.h"
#include "terran_battle.h"
#include "creep_graphics.h"
#include "fog_memory.h"
#include "sound_ids.h"
#include <cmath>
#include "command_icons.h"
#include "campaign_runtime.h"
#include "campaign_map.h"
#include "campaign_ai.h"
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

namespace port3ds {
using namespace bwgame;
namespace {
constexpr unsigned first_selection_ring=unsigned(ImageTypes::IMAGEID_Selection_Circle_22pixels);
constexpr unsigned last_selection_ring=unsigned(ImageTypes::IMAGEID_Selection_Circle_Dashed_224pixels);
bool player_sees(const state_functions& f,const unit_t* unit) {
    return unit->owner==0 || ((unit->sprite->visibility_flags&1) && !f.unit_is_undetected(unit,0));
}
}
struct Engine::Impl {
    struct SoundFunctions : state_functions {
        std::array<SoundEvent,256> events{};
        unsigned count=0, dropped=0;bool fog=false, mute=false;
        detail::CampaignRuntime campaign;
        detail::CampaignAI campaign_ai;
        bool execute_trigger_action(execute_trigger_struct& ets,int owner,running_trigger& rt,running_trigger::action& ra,const trigger::action& a)override{
            // Melee/labs use adapter rules; map UMS triggers must not reset
            // lab funds or run campaign scripts in a custom melee match.
            if(!campaign.active)return true;
            bool handled=false;const bool result=campaign_action(ets,owner,rt,ra,a,handled);if(handled)return result;
            if(owner!=0)return state_functions::execute_trigger_action(ets,owner,rt,ra,a);
            auto camera=[&](){if(a.location>0 && unsigned(a.location)<=st.locations.size()){const auto& area=st.locations[a.location-1].area;campaign.camera=(area.from+area.to)/2;++campaign.camera_serial;}};
            switch(a.type){
            case 5:
                campaign.game_paused=campaign.honor_game_pause;
                campaign.cinematic=true;
                return true;
            case 6:
                campaign.game_paused=false;
                campaign.cinematic=false;
                return true;
            case 30:campaign.cinematic=true;return true;
            case 31:campaign.cinematic=false;return true;
            case 7:{
                if(!(ra.flags&1)){if(a.sound_index>0 && campaign_sound_base+unsigned(a.sound_index)<audio_sound_limit)play_sound(campaign_sound_base+a.sound_index,{},nullptr,false);campaign.message=a.string_index;campaign.message_until=st.current_frame+std::max(96,a.time_n*24/1000);}
                auto wait=a;wait.type=4;wait.time_n=std::max(1000,a.time_n);return state_functions::execute_trigger_action(ets,owner,rt,ra,wait);
            }
            case 9:campaign.message=a.string_index;campaign.message_until=st.current_frame+240;return true;
            case 10:camera();return true;
            case 12:campaign.objective=a.string_index;return true;
            case 8:if(a.sound_index>0 && campaign_sound_base+unsigned(a.sound_index)<audio_sound_limit)play_sound(campaign_sound_base+a.sound_index,{},nullptr,false);return true;
            case 17:case 32:return true; // leaderboard presentation uses the objective HUD
            default:return state_functions::execute_trigger_action(ets,owner,rt,ra,a);
            }
        }
        #include "campaign_triggers.h"
        explicit SoundFunctions(state& st) : state_functions(st) {}
        void play_sound(int id, xy pos, const unit_t* source,bool race) override {
            if(mute || id<0)return;
            // Frozen fog memories are silent. Global UI sounds have no map
            // position; native local effects require current player sight.
            if(fog){
                if(source){if(source->owner!=0 && (!source->sprite || !(source->sprite->visibility_flags&1)))return;}
                else if(pos.x>0 && pos.y>0 && pos.x<int(st.game->map_width) && pos.y<int(st.game->map_height) && !player_position_is_visible(0,pos))return;
            }
            if(count==events.size()) { ++dropped; return; }
            events[count++]={static_cast<unsigned>(id+(race?int(st.players[0].race):0)),static_cast<int>(pos.x),static_cast<int>(pos.y)};
        }
    };
    std::unique_ptr<game_player> player;
    std::shared_ptr<global_state> cached_global;
    std::string cached_global_root;
    bool cursors_loaded=false, team_loaded=false;
    unsigned cached_palette_tileset=~0u;
    int cached_sprite_top=0, cached_sprite_bottom=0, cached_sprite_height=0;
    struct TerrainBank {
        unsigned width=0, height=0;
        std::uint32_t signature=0;
        std::vector<std::uint16_t> map;
        std::vector<std::array<std::uint16_t, 16>> megatiles;
        std::vector<std::uint8_t> minitiles;
        std::array<std::uint16_t, 128*128> minimap{};
        bool ready=false;
        void clear(){
            width=height=0;signature=0;ready=false;
            std::vector<std::uint16_t>().swap(map);
            std::vector<std::array<std::uint16_t, 16>>().swap(megatiles);
            std::vector<std::uint8_t>().swap(minitiles);
        }
    } terrain;
    mutable unsigned cached_portrait_id_=~0u;
    mutable bool cached_portrait_anim_=false;
    mutable std::vector<std::uint16_t> cached_portrait_pixels_;
    std::unique_ptr<SoundFunctions> sound;
    char message[192] = "Not loaded";
    bool loaded = false,fog=false;
    savegame::Writer journal;std::string initial_map,initial_root;Scenario initial_scenario=Scenario::empty;MatchSetup initial_setup;
    std::unique_ptr<savegame::Reader> replay;
    savegame::Rules rules=savegame::Rules::current;
    using Selection=static_vector<unit_id_32,Engine::unit_capacity>;
    Selection selected;
    std::array<Selection,4> groups;
    // Only historical journal operations retain the original selection cap.
    unsigned selection_limit=Engine::unit_capacity;
    detail::FogMemory memory;
    std::array<int,1700> alert_hp;std::array<unsigned,1700> alert_ids{};unsigned alert_frame=0,alert_sound_frame=0;xy alert{};
    struct OwnedSound{unsigned id=0;std::vector<char> pcm8;};
    std::vector<OwnedSound> extra_sounds;
    detail::BattleAI ai;
    detail::TerranBattle battle;
    std::unique_ptr<detail::CreepGraphics> creep;
    std::unique_ptr<detail::CommandIcons> icons;
    std::array<grp_t,cursor_count> cursors;
    std::array<uint16_t,256> palette{};
    std::array<uint8_t,128> team{};
    std::array<std::array<uint16_t,256>,4> team_palette;
    std::array<std::array<uint16_t,256>,7> lights;
    int sprite_frame_top=0,sprite_frame_bottom=0,sprite_frame_height=0;
    template<class Emit>std::size_t visit_visible(std::size_t capacity,Emit emit) const;
    UnitView unit_view(const unit_t* unit,bool selected) const;
    unsigned options_for(const unit_t* u,const unit_id_32* group,std::size_t group_size,OptionPage page,MenuOption* output,unsigned capacity) const;
    bool load_chk_owned(const char* root,const char* map_path,a_vector<uint8_t> chk,Scenario scenario,const MatchSetup* setup,const std::function<void()>& progress,savegame::Rules rules);
    unit_t* first_selected() const {
        if (!loaded) return nullptr;
        for (auto id:selected) if (auto* u=player->funcs().get_unit(id))
            if (!player->funcs().unit_dead(u) && (!fog || player_sees(player->funcs(),u))) return u;
        return nullptr;
    }
    const char* command_message = "A select / B act";
};

namespace {
const char* unit_name(const unit_t* u) {
    switch(u->unit_type->id){
    case UnitTypes::Hero_Jim_Raynor_Vulture:case UnitTypes::Hero_Jim_Raynor_Marine:return "Jim Raynor";
    case UnitTypes::Hero_Fenix_Zealot:case UnitTypes::Hero_Fenix_Dragoon:return "Fenix";
    case UnitTypes::Hero_Zeratul:return "Zeratul";
    case UnitTypes::Hero_Samir_Duran:return "Samir Duran";
    case UnitTypes::Hero_Sarah_Kerrigan:return "Sarah Kerrigan";
    case UnitTypes::Hero_Infested_Kerrigan:return "Infested Kerrigan";
    case UnitTypes::Hero_Infested_Duran:return "Infested Duran";
    case UnitTypes::Hero_Alexei_Stukov:return "Alexei Stukov";
    case UnitTypes::Hero_Tassadar:return "Tassadar";
    case UnitTypes::Hero_Tassadar_Zeratul_Archon:return "Tassadar / Zeratul";
    case UnitTypes::Hero_Danimoth:return "Danimoth";
    case UnitTypes::Hero_Raszagal:return "Raszagal";
    case UnitTypes::Hero_Matriarch:return "Matriarch";
    case UnitTypes::Hero_Unclean_One:return "Unclean One";
    case UnitTypes::Hero_Gui_Montag:return "Gui Montag";
    case UnitTypes::Hero_Alan_Schezar:return "Alan Schezar";
    case UnitTypes::Hero_Tom_Kazansky:return "Tom Kazansky";
    case UnitTypes::Hero_Magellan:return "Magellan";
    case UnitTypes::Hero_Edmund_Duke_Tank_Mode:case UnitTypes::Hero_Edmund_Duke_Siege_Mode:return "Edmund Duke";
    case UnitTypes::Hero_Arcturus_Mengsk:return "Arcturus Mengsk";
    case UnitTypes::Hero_Hyperion:return "Hyperion";
    case UnitTypes::Hero_Norad_II:return "Norad II";
    case UnitTypes::Hero_Gerard_DuGalle:return "Gerard DuGalle";
    case UnitTypes::Hero_Torrasque:return "Torrasque";
    case UnitTypes::Hero_Devouring_One:return "Devouring One";
    case UnitTypes::Hero_Kukulza_Mutalisk:case UnitTypes::Hero_Kukulza_Guardian:return "Kukulza";
    case UnitTypes::Hero_Yggdrasill:return "Yggdrasill";
    case UnitTypes::Hero_Aldaris:return "Aldaris";
    case UnitTypes::Hero_Artanis:return "Artanis";
    case UnitTypes::Hero_Mojo:return "Mojo";
    case UnitTypes::Hero_Warbringer:return "Warbringer";
    case UnitTypes::Hero_Gantrithor:return "Gantrithor";
    case UnitTypes::Hero_Hunter_Killer:return "Hunter Killer";
    case UnitTypes::Hero_Dark_Templar:return "Dark Templar";
    default:break;
    }
    if(const char* n=zerg::name(u->unit_type->id))return n;
    if(const char* n=protoss::name(u->unit_type->id))return n;
    return terran::name(u->unit_type->id);
}
// Use the engine collision box with a small thumbstick tolerance. Prefer
// the nearest center when two boxes overlap; never select dead/hidden units.
unit_t* hit_unit(state_functions& funcs, int x, int y, bool own_only,bool fog=false,bool artefacts_only=false) {
    unit_t* best = nullptr;
    int distance = 0x7fffffff;
    for (unit_t* u : funcs.find_units({{x - 6, y - 6}, {x + 6, y + 6}})) {
        if(artefacts_only && !funcs.is_campaign_powerup(u))continue;
        if ((fog && !player_sees(funcs,u)) || funcs.ut_turret(u) || (own_only && u->owner != 0) || funcs.unit_dead(u) ||
            (u->sprite->flags & sprite_t::flag_hidden)) continue;
        const auto box = funcs.unit_inner_bounding_box(u, u->sprite->position);
        if (x < box.from.x - 6 || y < box.from.y - 6 || x > box.to.x + 6 || y > box.to.y + 6) continue;
        const int dx = u->sprite->position.x - x, dy = u->sprite->position.y - y;
        const int d2 = dx * dx + dy * dy;
        if (d2 < distance || (d2 == distance && best && ((best->owner && !u->owner) ||
            ((best->owner != 0) == (u->owner != 0) && !funcs.ut_building(best) && funcs.ut_building(u))))) {
            best = u;
            distance = d2;
        }
    }
    return best;
}
bool chk_path(const a_string& path){if(path.size()<4)return false;const auto n=path.size();return path[n-4]=='.' && (path[n-3]=='c' || path[n-3]=='C') && (path[n-2]=='h' || path[n-2]=='H') && (path[n-1]=='k' || path[n-1]=='K');}
void read_file(a_vector<uint8_t>& dst, const a_string& path) {
    data_loading::file_reader<> file(path);
    dst.resize(file.size());
    file.get_bytes(dst.data(), dst.size());
}
bool exists(const a_string& path) {
    auto* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    std::fclose(f);
    return true;
}
// Reject large maps before region/pathfinding allocation. Accept only the
// first DIM section, and reject duplicate dimensions rather than trusting it.
void validate_map(const a_vector<uint8_t>& chk, unsigned& width, unsigned& height, unsigned& tileset_index) {
    data_loading::data_reader_le r(chk.data(), chk.data() + chk.size());
    unsigned dims = 0;
    tileset_index = 0;
    while (r.left()) {
        auto tag = r.get<std::array<char, 4>>();
        auto len = r.get<uint32_t>();
        const auto* section = r.get_n(len);
        if (std::memcmp(tag.data(), "DIM ", 4) == 0) {
            if (++dims != 1 || len != 4) throw std::runtime_error("Invalid DIM section");
            data_loading::data_reader_le d(section, section + len);
            width = d.get<uint16_t>(); height = d.get<uint16_t>();
        } else if (std::memcmp(tag.data(), "ERA ", 4) == 0 && len >= 2) {
            data_loading::data_reader_le e(section, section + len);
            tileset_index = e.get<uint16_t>() % 8;
        }
    }
    if (dims != 1 || width < 32 || height < 32 || width > 256 || height > 256)
        throw std::runtime_error("Map dimensions must be between 32 and 256 tiles");
}
struct PcmWavView {
    const uint8_t* data = nullptr;
    uint32_t bytes = 0;
    uint16_t bps = 0;
};
bool parse_pcm_wav(const a_vector<uint8_t>& wav, PcmWavView& view) {
    if (wav.size() < 44 || std::memcmp(wav.data(), "RIFF", 4) || std::memcmp(wav.data() + 8, "WAVE", 4)) return false;
    uint16_t fmt = 0, ch = 0, bps = 0;
    uint32_t rate = 0, data_off = 0, data_len = 0;
    for (size_t off = 12; off + 8 <= wav.size();) {
        uint32_t sz = 0;
        std::memcpy(&sz, wav.data() + off + 4, 4);
        if (!std::memcmp(wav.data() + off, "fmt ", 4) && off + 24 <= wav.size()) {
            std::memcpy(&fmt, wav.data() + off + 8, 2);
            std::memcpy(&ch, wav.data() + off + 10, 2);
            std::memcpy(&rate, wav.data() + off + 12, 4);
            std::memcpy(&bps, wav.data() + off + 22, 2);
        } else if (!std::memcmp(wav.data() + off, "data", 4) && off + 8 + sz <= wav.size()) {
            data_off = uint32_t(off + 8);
            data_len = sz;
        }
        off += 8 + sz + (sz & 1);
    }
    if (fmt != 1 || ch != 1 || rate != 22050 || (bps != 8 && bps != 16) || !data_len) return false;
    view = {wav.data() + data_off, data_len, bps};
    return true;
}
}

std::size_t Engine::load_wav_pcm16(const char* data_root,const char* asset_path,std::int16_t* output,std::size_t capacity) {
    if(!data_root || !asset_path || !output || !capacity)return 0;
    try {
        a_string root(data_root);
        if(!root.empty() && root.back()!='/')root+='/';
        a_vector<uint8_t> wav;
        a_string loose(asset_path);
        for(auto& c:loose)if(c=='\\')c='/';
        if(exists(root+loose))read_file(wav,root+loose);
        else {data_loading::data_files_loader<> loader(data_loading::data_files_directory(root));loader(wav,asset_path);}
        PcmWavView view{};
        if(!parse_pcm_wav(wav,view))return 0;
        const std::size_t samples=std::min<std::size_t>(capacity,view.bps==16?view.bytes/2:view.bytes);
        if(view.bps==16){
            for(std::size_t i=0;i<samples;++i){
                int16_t s=0;std::memcpy(&s,view.data+i*2,2);
                output[i]=s;
            }
        }else{
            for(std::size_t i=0;i<samples;++i)output[i]=static_cast<std::int16_t>((int(view.data[i])-128)<<8);
        }
        return samples;
    } catch(const std::exception&) {
        return 0;
    }
}

bool Engine::preview_map(const char* data_root,const char* map_path,MapPreview& out) {
    out=MapPreview{};
    try {
        a_vector<uint8_t> chk;const a_string path(map_path);
        if(chk_path(path))read_file(chk,path);
        else {data_loading::mpq_file<> archive(path);archive(chk,"staredit/scenario.chk");}
        struct Chunk{const uint8_t* p=nullptr;size_t n=0;};Chunk dim,era,owners,units,sprp,strings,strx,terrain;
        size_t at=0;while(at+8<=chk.size()){
            const auto* tag=chk.data()+at;const size_t n=data_loading::value_at<uint32_t,true>(tag+4);at+=8;if(n>chk.size()-at)throw std::runtime_error("Truncated map chunk");
            auto keep=[&](const char* name,Chunk& dst){if(!std::memcmp(tag,name,4))dst={chk.data()+at,n};};
            keep("DIM ",dim);keep("ERA ",era);keep("OWNR",owners);keep("UNIT",units);keep("SPRP",sprp);keep("STR ",strings);keep("STRx",strx);keep("MTXM",terrain);at+=n;
        }
        auto word=[](const uint8_t* p){return unsigned(p[0]|(p[1]<<8));};
        if(dim.n!=4 || era.n<2)throw std::runtime_error("Missing map dimensions/tileset");
        out.width=word(dim.p);out.height=word(dim.p+2);out.tileset=word(era.p)&7;
        if(!out.width || !out.height || out.width>256 || out.height>256 || terrain.n<size_t(out.width)*out.height*2)throw std::runtime_error("Invalid preview dimensions");
        bool starts[8]{};for(size_t i=0;i+36<=units.n;i+=36)if(word(units.p+i+8)==214 && units.p[i+16]<8)starts[units.p[i+16]]=true;
        for(auto v:starts)out.players+=v;if(!out.players)for(size_t i=0;i<std::min<size_t>(8,owners.n);++i)if(owners.p[i]==5 || owners.p[i]==6)++out.players;
        auto string=[&](unsigned id,char* dst,size_t capacity){
            const auto c=strx.p?strx:strings;const size_t step=strx.p?4:2;if(!c.p || c.n<step || !id)return;
            const unsigned count=step==4?data_loading::value_at<uint32_t,true>(c.p):word(c.p);
            if(id>count || size_t(id)*step+step>c.n)return;
            const size_t off=step==4?data_loading::value_at<uint32_t,true>(c.p+id*step):word(c.p+id*step);size_t n=0;
            for(size_t i=off;i<c.n && c.p[i] && n+1<capacity;++i){const auto ch=c.p[i];if(ch=='\n' || ch>=32)dst[n++]=ch<127?char(ch):'?';}dst[n]=0;
        };
        if(sprp.n>=4){string(word(sprp.p),out.title,sizeof out.title);string(word(sprp.p+2),out.description,sizeof out.description);}
        if(!out.title[0]){const auto slash=path.find_last_of("/\\");std::snprintf(out.title,sizeof out.title,"%s",path.c_str()+(slash==a_string::npos?0:slash+1));}
        auto assets=data_loading::data_files_directory(data_root);a_vector<uint8_t> cv5,vx4,vr4,wpe;
        const char* names[]={"badlands","platform","install","ashworld","jungle","desert","ice","twilight"};const a_string name=a_string("tileset/")+names[out.tileset];
        assets(cv5,name+".cv5");assets(vx4,name+".vx4");assets(vr4,name+".vr4");assets(wpe,name+".wpe");if(wpe.size()!=1024)throw std::runtime_error("Invalid preview palette");
        for(unsigned y=0;y<128;++y)for(unsigned x=0;x<128;++x){
            const unsigned wx=(x*2+1)*out.width*32/256,wy=(y*2+1)*out.height*32/256;
            const unsigned tile=word(terrain.p+((wy/32)*out.width+wx/32)*2),entry=(tile>>4)*52+20+(tile&15)*2;
            if(entry+2>cv5.size())throw std::runtime_error("Preview CV5 bounds");const unsigned mega=word(cv5.data()+entry),off=mega*32+((wy%32/8)*4+(wx%32/8))*2;
            if(off+2>vx4.size())throw std::runtime_error("Preview VX4 bounds");const unsigned mini=word(vx4.data()+off),pixel=(mini/2)*64+(wy%8)*8+((mini&1)?7-wx%8:wx%8);
            if(pixel>=vr4.size())throw std::runtime_error("Preview VR4 bounds");const unsigned c=vr4[pixel]*4;
            out.pixels[y*128+x]=((wpe[c]>>3)<<11)|((wpe[c+1]>>3)<<6)|((wpe[c+2]>>3)<<1)|1;
        }
        // Resource/start markers remain useful on small terrain previews.
        for(size_t i=0;i+36<=units.n;i+=36){unsigned type=word(units.p+i+8),owner=units.p[i+16];if(type!=214 && type!=176 && type!=177 && type!=178 && type!=188)continue;
            unsigned x=word(units.p+i+4)*128/(out.width*32),y=word(units.p+i+6)*128/(out.height*32);const uint16_t color=type==214?(owner==0?0xf801:owner==1?0x003f:0x07c1):0x07ff;
            for(unsigned dy=0;dy<2;++dy)for(unsigned dx=0;dx<2;++dx)if(x+dx<128 && y+dy<128)out.pixels[(y+dy)*128+x+dx]=color;
        }
        out.valid=true;return true;
    }catch(const std::exception& e){std::snprintf(out.error,sizeof out.error,"%s",e.what());return false;}
}

Engine::Engine() : impl_(new Impl) {}
Engine::~Engine() = default;
bool Engine::load(const char* data_root, const char* map_path, Scenario scenario,const MatchSetup* setup,const std::function<void()>& progress) {
    const bool scripted=campaign::scenario(unsigned(scenario)) || (setup && setup->enabled && setup->game_type==2);
    auto rules=scripted?savegame::Rules::preplaced_hangars:savegame::Rules::current;
    if(scenario==Scenario::bw_zerg_bonus)rules=savegame::Rules::dark_origin_pause;
    return load_with_rules(data_root,map_path,scenario,setup,progress,rules);
}
bool Engine::load_with_rules(const char* data_root,const char* map_path,Scenario scenario,const MatchSetup* setup,const std::function<void()>& progress,savegame::Rules rules) {
    ++view_revision_;
    try {
        a_vector<uint8_t> chk;
        const a_string map(map_path);
        if (chk_path(map)) read_file(chk, map);
        else {
            data_loading::mpq_file<> archive(map);
            archive(chk, "staredit/scenario.chk");
        }
        return impl_->load_chk_owned(data_root,map_path,std::move(chk),scenario,setup,progress,rules);
    } catch (const std::exception& e) {
        impl_->loaded = false;
        std::snprintf(impl_->message, sizeof impl_->message, "%s", e.what());
        return false;
    }
}
bool Engine::load_chk_with_rules(const char* data_root,const char* map_path,const void* chk_bytes,std::size_t chk_size,Scenario scenario,const MatchSetup* setup,const std::function<void()>& progress,savegame::Rules rules) {
    ++view_revision_;
    const auto* p=static_cast<const uint8_t*>(chk_bytes);
    a_vector<uint8_t> chk(p,p+chk_size);
    return impl_->load_chk_owned(data_root,map_path,std::move(chk),scenario,setup,progress,rules);
}
bool Engine::Impl::load_chk_owned(const char* data_root,const char* map_path,a_vector<uint8_t> chk,Scenario scenario,const MatchSetup* setup,const std::function<void()>& progress,savegame::Rules rules) {
    replay.reset();
    this->rules=rules;
    journal.close();initial_root=data_root;alert_hp.fill(-1);alert_ids.fill(0);alert_frame=0;alert_sound_frame=0;extra_sounds.clear();initial_map=map_path;initial_scenario=scenario;initial_setup=setup?*setup:MatchSetup{};
    const bool patriots_blood=scenario==Scenario::bw_terran_campaign_7;
    const bool campaign=campaign::scenario(unsigned(scenario));
    const bool custom=!campaign && setup && setup->enabled;
    const bool ums=custom && setup->game_type==2;
    const bool scripted=campaign || ums;
    const bool honor_game_pause=rules==savegame::Rules::dark_origin_pause;
    const bool load_preplaced_hangars=rules==savegame::Rules::preplaced_hangars || honor_game_pause;
    loaded = false;
    fog=scripted || scenario==Scenario::melee || scenario==Scenario::versus_ai || scenario==Scenario::protoss_versus_ai || scenario==Scenario::zerg_versus_ai;
    if(custom && setup->observer)fog=false;
    battle.reset(scenario==Scenario::terran_battle || scenario==Scenario::protoss_battle || scenario==Scenario::zerg_battle,scenario_race(scenario));
    selected.clear();
    memory.reset();
    terrain.clear();
    cached_portrait_id_=~0u;cached_portrait_anim_=false;std::vector<uint16_t>().swap(cached_portrait_pixels_);
    for (auto& g:groups) g.clear();
    ai.reset(scenario==Scenario::ai_battle || scenario==Scenario::gas_battle || scenario==Scenario::protoss_ai_battle || scenario==Scenario::zerg_ai_battle,
        scenario==Scenario::ai_battle || scenario==Scenario::versus_ai || scenario==Scenario::gas_battle || scenario==Scenario::protoss_ai_battle || scenario==Scenario::protoss_versus_ai || scenario==Scenario::zerg_ai_battle || scenario==Scenario::zerg_versus_ai,
        scenario==Scenario::gas_battle || scenario==Scenario::protoss_ai_battle || scenario==Scenario::protoss_versus_ai || scenario==Scenario::zerg_ai_battle || scenario==Scenario::zerg_versus_ai,scenario_race(scenario)==2,scenario_race(scenario)==0);
    if(ums)ai.reset(false,false);
    else if(custom)ai.configure(*setup);
    sound.reset();
    creep.reset();
    icons.reset();
    player.reset();
    try {
        unsigned width = 0, height = 0, tileset_index = 0;
        validate_map(chk, width, height, tileset_index);
        if(ums){
            if(setup->races[0]<0 || setup->races[0]>2)throw std::runtime_error("Invalid player race");
            unsigned human=8;
            for(size_t at=0;at+8<=chk.size();){
                const auto length=campaign::get(chk.data()+at+4);
                if(!std::memcmp(chk.data()+at,"OWNR",4)){
                    if(length!=12)throw std::runtime_error("Invalid Use Map Settings player table");
                    for(unsigned i=0;i<8;++i)if(chk[at+8+i]==player_t::controller_open){human=i;break;}
                }
                at+=8+length;
            }
            if(human>=8)throw std::runtime_error("Use Map Settings needs an open player slot");
            campaign::normalize(chk,human);
        }
        std::array<unsigned,12> campaign_races{};campaign_races.fill(1);
        if(scripted)for(size_t at=0;at+8<=chk.size();){
            const auto length=campaign::get(chk.data()+at+4);
            if(!std::memcmp(chk.data()+at,"SIDE",4)){
                if(length!=12)throw std::runtime_error("Invalid map race table");
                for(unsigned i=0;i<12;++i){
                    const unsigned race=chk[at+8+i];
                    campaign_races[i]=race<3?race:ums?unsigned(setup->races[0]):0;
                }
            }
            at+=8+length;
        }
        if(custom && !ums){
            if(setup->races[0]<0 || setup->races[0]>2)throw std::runtime_error("Invalid player race");
            for(unsigned i=1;i<3;++i)if(setup->races[i]<-1 || setup->races[i]>2)throw std::runtime_error("Invalid AI race");
            if(setup->game_type>2)throw std::runtime_error("Invalid custom game type");
            // Compact sparse/native start owners into the three active UI slots.
            // Modify start markers only; resources retain their neutral ownership.
            std::array<int,8> remap;remap.fill(-1);unsigned starts=0;
            size_t at=0;while(at+8<=chk.size()){
                const auto n=data_loading::value_at<uint32_t,true>(chk.data()+at+4);auto* tag=chk.data()+at;at+=8;
                if(n>chk.size()-at)throw std::runtime_error("Truncated map section");
                if(!std::memcmp(tag,"UNIT",4))for(size_t j=at;j+36<=at+n;j+=36){auto* u=chk.data()+j;
                    if(data_loading::value_at<uint16_t,true>(u+8)==214){const auto owner=u[16];
                        if(owner>=8 || remap[owner]>=0)throw std::runtime_error("Invalid or duplicate start location");remap[owner]=int(starts++);
                    }
                }at+=n;
            }
            unsigned required=1;for(unsigned i=1;i<3;++i)if(setup->races[i]>=0)required=i+1;
            if(starts<required)throw std::runtime_error("Map has too few start locations for these AI slots");
            at=0;while(at+8<=chk.size()){const auto n=data_loading::value_at<uint32_t,true>(chk.data()+at+4);const bool units=!std::memcmp(chk.data()+at,"UNIT",4);at+=8;
                if(units)for(size_t j=at;j+36<=at+n;j+=36){auto* u=chk.data()+j;if(data_loading::value_at<uint16_t,true>(u+8)==214)u[16]=uint8_t(remap[u[16]]);}at+=n;
            }
        }
        a_string root(data_root);
        if (!root.empty() && root.back() != '/') root += '/';
        if(cached_global_root!=root.c_str()){
            cached_global.reset();cached_global_root=root.c_str();
            cursors_loaded=false;team_loaded=false;cached_palette_tileset=~0u;
            for(auto& cursor:cursors)cursor=grp_t{};
        }
        const bool loose_assets=exists(root + "arr/units.dat");
        std::unique_ptr<data_loading::data_files_loader<>> archive_loader;
        auto ensure_archive=[&](){
            if(!loose_assets && !archive_loader)
                archive_loader.reset(new data_loading::data_files_loader<>(data_loading::data_files_directory(root)));
        };
        auto load_asset=[&](a_vector<uint8_t>& dst, const a_string& name) {
            if (loose_assets) {
                a_string path = name;
                for (auto& c : path) if (c == '\\') c = '/';
                read_file(dst, root + path);
            } else {
                ensure_archive();
                (*archive_loader)(dst, name);
            }
        };
        if(!cached_global){
            auto g=std::make_shared<global_state>();
            global_init(*g,[&](a_vector<uint8_t>& dst,const a_string& name){load_asset(dst,name);if(progress)progress();},false);
            cached_global=std::move(g);
            cached_sprite_top=cached_sprite_bottom=cached_sprite_height=0;
            for(const auto& grp:cached_global->grps)for(const auto& frame:grp.frames){
                const int top=int(frame.offset.y)-int(grp.height/2);
                const int height=int(frame.size.y);
                cached_sprite_top=std::min(cached_sprite_top,top);
                cached_sprite_bottom=std::max(cached_sprite_bottom,top+height);
                cached_sprite_height=std::max(cached_sprite_height,height);
            }
        }
        ensure_tileset_loaded(*cached_global,tileset_index,[&](a_vector<uint8_t>& dst,const a_string& name){load_asset(dst,name);if(progress)progress();},true);
        player.reset(new game_player);
        auto& gp = *player;
        gp.init_shared(cached_global);
        game_load_functions loader(gp.st());
        loader.load_map_data(chk.data(), chk.size(), [&]() {
            const bool melee=scenario==Scenario::melee || scenario==Scenario::ai_battle || scenario==Scenario::versus_ai || scenario==Scenario::gas_battle || scenario==Scenario::protoss_ai_battle || scenario==Scenario::protoss_versus_ai || scenario==Scenario::zerg_ai_battle || scenario==Scenario::zerg_versus_ai;
            if(scripted){
                loader.setup_info.create_no_units=false;loader.setup_info.victory_condition=0;loader.setup_info.starting_units=0;loader.setup_info.resource_type=0;
                loader.setup_info.load_preplaced_hangars=load_preplaced_hangars;
                std::array<bool,8> computers{};
                for(unsigned i=0;i<8;++i)computers[i]=gp.st().players[i].controller==player_t::controller_computer;
                for(unsigned i=0;i<8;++i)for(unsigned j=0;j<8;++j)if(i!=j){
                    const auto force=gp.st().players[i].force;
                    if((campaign && computers[i] && computers[j]) ||
                       (ums && force>=1 && force<=4 && force==gp.st().players[j].force && (gp.st().game->forces[force-1].flags&2)))
                        gp.st().alliances[i][j]=2;
                }
                for(unsigned i=0;i<12;++i){auto& p=gp.st().players[i];p.race=static_cast<race_t>(campaign_races[i]);if(p.controller==player_t::controller_open)p.controller=ums && i!=0?player_t::controller_closed:player_t::controller_occupied;else if(p.controller==player_t::controller_computer)p.controller=player_t::controller_occupied;}
                return;
            }
            loader.setup_info.create_no_units = !melee;
            loader.setup_info.victory_condition = 0;
            loader.setup_info.starting_units = custom?1:0;
            loader.setup_info.resource_type = 1;
            loader.setup_info.starting_minerals = 50;
            for (unsigned i = 0; i != 12; ++i) {
                auto& p = gp.st().players[i];
                const bool active=custom?i<3 && setup->races[i]>=0:i<2;
                p.controller = active ? player_t::controller_occupied : player_t::controller_inactive;
                p.race = static_cast<race_t>(custom && i<3 && setup->races[i]>=0?setup->races[i]:int(scenario_race(scenario)));
                loader.setup_info.create_melee_units_for_player[i] = active && melee;
            }
        });
        // Maps without an authored preplaced hangar still use the previous
        // replay profile, so both executable versions can open their saves.
        if(rules==savegame::Rules::preplaced_hangars && !loader.has_preplaced_hangars)
            this->rules=savegame::Rules::authored_hangars;
        if(custom && !ums)for(unsigned p=0;p<3;++p)for(unsigned q=0;q<3;++q)if(p!=q)gp.st().alliances[p][q]=setup->teams[p]==setup->teams[q]?2:0;
        if(scripted)for(const auto& trigger:gp.st().game->triggers){
            for(const auto& c:trigger.conditions){if(!c.type)break;if(c.flags&2)continue;if(c.type!=1 && c.type!=5 && c.type!=6 && c.type!=7 && c.type!=16 && c.type!=17 && c.type!=23 && c.type!=2 && c.type!=3 && c.type!=4 && c.type!=11 && c.type!=12 && c.type!=14 && c.type!=15 && c.type!=21 && c.type!=22)throw std::runtime_error("Unsupported campaign trigger condition "+std::to_string(c.type));}
            for(const auto& a:trigger.actions){if(a.flags&2)continue;if(!a.type)break;if(a.type!=1 && a.type!=2 && a.type!=3 && a.type!=4 && a.type!=5 && a.type!=6 && a.type!=7 && a.type!=8 && a.type!=9 && a.type!=10 && a.type!=11 && a.type!=12 && a.type!=13 && a.type!=14 && a.type!=45 && a.type!=54 && a.type!=55 && a.type!=15 && a.type!=16 && a.type!=17 && a.type!=19 && a.type!=21 && a.type!=22 && a.type!=23 && a.type!=24 && a.type!=25 && a.type!=26 && a.type!=27 && a.type!=28 && a.type!=30 && a.type!=31 && a.type!=32 && a.type!=36 && a.type!=37 && a.type!=38 && a.type!=39 && a.type!=41 && a.type!=42 && a.type!=43 && a.type!=44 && a.type!=46 && a.type!=47 && a.type!=48 && a.type!=49 && a.type!=50 && a.type!=51 && a.type!=52 && a.type!=57)throw std::runtime_error("Unsupported campaign trigger action "+std::to_string(a.type));}
        }
        // The deterministic controller runs after loading; native player slots stay human.
        if (scenario == Scenario::two_units) {
            auto* type = loader.get_unit_type(UnitTypes::Terran_Marine);
            if (!loader.create_initial_unit(type, {128, 128}, 0) ||
                !loader.create_initial_unit(type, {512, 128}, 1))
                throw std::runtime_error("Could not place the two probe units");
        }
        if(!ums && (scenario==Scenario::ai_battle || scenario==Scenario::versus_ai || scenario==Scenario::gas_battle || scenario==Scenario::protoss_ai_battle || scenario==Scenario::protoss_versus_ai || scenario==Scenario::zerg_ai_battle || scenario==Scenario::zerg_versus_ai)) {
            unit_t* bases[3]={nullptr,nullptr,nullptr};
            for(unsigned p=0;p!=(custom?3u:2u);++p) for(auto* u:ptr(gp.st().player_units[p]))
                if(loader.unit_is(u,(custom?setup->races[p]:int(scenario_race(scenario)))==0?UnitTypes::Zerg_Hatchery:(custom?setup->races[p]:int(scenario_race(scenario)))==2?UnitTypes::Protoss_Nexus:UnitTypes::Terran_Command_Center)) bases[p]=u;
            if(custom)for(unsigned p=0;p<3;++p)if(setup->races[p]>=0 && !bases[p])throw std::runtime_error("Cannot create a base at the map start location");
            if(!custom && (!bases[0] || !bases[1] || !loader.is_reachable(bases[0],bases[1])))
                throw std::runtime_error("AI ground battle needs connected start locations");
        }
        if(arena_scenario(scenario))battle.setup(loader,scenario==Scenario::terran_lab || scenario==Scenario::protoss_lab || scenario==Scenario::zerg_lab);
        // Normal player skirmishes retain native exploration. Prepared labs
        // and observer fixtures keep their historical fully explored terrain.
        if(!fog)for(auto& tile:gp.st().tiles)tile.explored&=~3;
        auto pcx=[&](const a_string& name) {
            a_vector<uint8_t> src;load_asset(src,name);
            if(src.size()<128 || src[3]!=8 || src[65]!=1)throw std::runtime_error("Invalid palette PCX");
            const unsigned row=src[66]|(src[67]<<8),h=(src[10]|(src[11]<<8))-(src[6]|(src[7]<<8))+1;
            if(!row || row>1024 || !h || h>1024)throw std::runtime_error("Palette PCX bounds");
            a_vector<uint8_t> out;out.reserve(row*h);size_t at=128;
            while(out.size()<row*h){if(at>=src.size())throw std::runtime_error("Truncated palette PCX");unsigned c=src[at++],n=1;if((c&192)==192){n=c&63;if(at>=src.size())throw std::runtime_error("PCX run");c=src[at++];}if(!n || n>row*h-out.size())throw std::runtime_error("PCX bounds");while(n--)out.push_back(c);}
            return out;
        };
        const char* tilesets[]={"badlands","platform","install","ashworld","jungle","desert","ice","twilight"};
        const unsigned active_tileset=gp.st().game->tileset_index;
        const auto terrain_dir=a_string("tileset/")+tilesets[active_tileset];
        sprite_frame_top=cached_sprite_top;sprite_frame_bottom=cached_sprite_bottom;sprite_frame_height=cached_sprite_height;
        if(!team_loaded){
            auto t=pcx("game/tunit.pcx");if(t.size()<128)throw std::runtime_error("Team palette bounds");std::copy_n(t.begin(),128,team.begin());
            team_loaded=true;
        }
        if(cached_palette_tileset!=active_tileset){
            a_vector<uint8_t> wpe;load_asset(wpe,terrain_dir+".wpe");
            if(wpe.size()!=1024)throw std::runtime_error("Palette bounds");
            for(unsigned i=0;i<256;++i)palette[i]=((wpe[i*4]>>3)<<11)|((wpe[i*4+1]>>3)<<6)|((wpe[i*4+2]>>3)<<1)|1;
            for(unsigned owner=0;owner<4;++owner) {
                team_palette[owner]=palette;
                const unsigned tm=owner<3?owner:11;
                for(unsigned c=8;c<16;++c)team_palette[owner][c]=palette[team[tm*8+c-8]];
            }
            const char* light_names[]={"ofire","gfire","bfire","bexpl","trans50","red","green"};
            for(unsigned i=0;i<7;++i) {
                const auto table=pcx(terrain_dir+"/"+light_names[i]+".pcx");
                lights[i][0]=0;
                for(unsigned c=1;c<256;++c) {
                    const unsigned at=256*(c-1);
                    lights[i][c]=at<table.size()?palette[table[at]]:0;
                }
                if(progress)progress();
            }
            cached_palette_tileset=active_tileset;
        }
        if(!cursors_loaded){
            // Original cursor canvases are 128x128 with the pointer hotspot at
            // (64,64). Keep the native frame offsets; do not center cropped frames.
            for(unsigned i=0;i<cursor_count;++i){
                a_vector<uint8_t> bytes;load_asset(bytes,a_string("cursor/")+cursor_file(i)+".grp");
                auto grp=read_grp(data_loading::data_reader_le(bytes.data(),bytes.data()+bytes.size()));
                if(grp.width!=128 || grp.height!=128 || grp.frames.empty() || grp.frames.size()>16)throw std::runtime_error("Cursor GRP bounds");
                for(const auto& frame:grp.frames)if(frame.size.x>64 || frame.size.y>64 || frame.offset.x+frame.size.x>128 || frame.offset.y+frame.size.y>128)throw std::runtime_error("Cursor frame bounds");
                cursors[i]=std::move(grp);
            }
            cursors_loaded=true;
        }
        if(scripted || scenario_race(scenario)==0 || (custom && (setup->races[1]==0 || setup->races[2]==0))){creep.reset(new detail::CreepGraphics);creep->load(gp.st(),terrain_dir,palette,load_asset);}
        // UI art is optional for loose-asset installations; core gameplay can
        // retain its text menu if the original command assets were not supplied.
        try {icons.reset(new detail::CommandIcons);icons->load(load_asset,pcx,ums?unsigned(gp.st().players[0].race):scenario_race(scenario));}
        catch(const std::exception&){icons.reset();}
        {
            a_vector<uint8_t> vx4,vr4;
            load_asset(vx4,terrain_dir+".vx4");
            load_asset(vr4,terrain_dir+".vr4");
            const auto& st=gp.st();const auto& game=*st.game;
            const unsigned map_w=game.map_tile_width,map_h=game.map_tile_height;
            uint16_t max_mega=0;
            for(auto id:st.tiles_mega_tile_index)if(id>max_mega)max_mega=id;
            std::vector<int32_t> mega_remap(size_t(max_mega)+1,-1);
            std::vector<int32_t> mini_remap(vr4.size()/64,-1);
            terrain.width=map_w;terrain.height=map_h;
            uint32_t sig=game.map_tile_width^(game.map_tile_height<<8)^(game.tileset_index<<16);
            for(auto id:st.tiles_mega_tile_index)sig=(sig^id)*16777619u;
            terrain.signature=sig;
            terrain.map.resize(st.tiles_mega_tile_index.size());
            for(size_t cell=0;cell<st.tiles_mega_tile_index.size();++cell){
                const unsigned mega=st.tiles_mega_tile_index[cell];
                if(mega_remap[mega]<0){
                    if(size_t(mega)*32+32>vx4.size())throw std::runtime_error("Terrain VX4 bounds");
                    const auto local_mega=terrain.megatiles.size();
                    terrain.megatiles.emplace_back();
                    auto& dst=terrain.megatiles.back();
                    for(unsigned sub=0;sub<16;++sub){
                        const unsigned off=mega*32+sub*2;
                        const unsigned mini_ref=vx4[off]|(vx4[off+1]<<8);
                        const unsigned mini_id=mini_ref>>1,flip=mini_ref&1;
                        if(mini_id>=mini_remap.size())throw std::runtime_error("Terrain VR4 bounds");
                        if(mini_remap[mini_id]<0){
                            const unsigned local_mini=unsigned(terrain.minitiles.size()/64);
                            const size_t base=terrain.minitiles.size();
                            terrain.minitiles.resize(base+64);
                            std::memcpy(terrain.minitiles.data()+base,vr4.data()+size_t(mini_id)*64,64);
                            mini_remap[mini_id]=int32_t(local_mini);
                        }
                        dst[sub]=uint16_t((unsigned(mini_remap[mini_id])<<1)|flip);
                    }
                    mega_remap[mega]=int32_t(local_mega);
                }
                terrain.map[cell]=uint16_t(mega_remap[mega]);
            }
            for(unsigned y=0;y<128;++y)for(unsigned x=0;x<128;++x){
                const unsigned wx=(x*2+1)*game.map_width/256,wy=(y*2+1)*game.map_height/256;
                const auto local_mega=terrain.map[wy/32*map_w+wx/32];
                const unsigned mini_ref=terrain.megatiles[local_mega][(wy%32/8)*4+(wx%32/8)];
                const unsigned col=(mini_ref&1)?7-(wx%8):(wx%8),row=wy%8;
                terrain.minimap[y*128+x]=palette[terrain.minitiles[size_t(mini_ref>>1)*64+row*8+col]];
            }
            terrain.ready=true;
        }
        sound.reset(new Impl::SoundFunctions(gp.st()));
        sound->fog=fog;
        sound->campaign.use_authored_hangars=rules==savegame::Rules::authored_hangars ||
                                                  load_preplaced_hangars;
        sound->campaign.honor_game_pause=honor_game_pause;
        sound->campaign.active=scripted;sound->campaign.mission=campaign::index(unsigned(scenario));
        if(scripted)for(size_t at=0;at+8<=chk.size();){unsigned n=data_loading::value_at<uint32_t,true>(chk.data()+at+4);if(!std::memcmp(chk.data()+at,"UPRP",4)){if(n>64*20 || n%20)throw std::runtime_error("Campaign unit property bounds");for(unsigned i=0;i<n/20;++i)std::copy_n(chk.data()+at+8+i*20,20,sound->campaign.properties[i].begin());}at+=8+n;}
        if(scripted){
            sound->campaign_ai.load(load_asset);
            sound->campaign_ai.use_valued_regions=rules!=savegame::Rules::early_bw_zerg;
            sound->campaign_ai.use_location_alliances=patriots_blood;
        }
        try{
            const unsigned race=unsigned(gp.st().players[0].race);
            auto load_advisor_wav=[&](unsigned sid,const char* path){
                a_vector<uint8_t> wav;load_asset(wav,path);
                PcmWavView view{};if(!parse_pcm_wav(wav,view))return;
                const unsigned samples=view.bps==16?view.bytes/2:view.bytes;
                std::vector<char> pcm8(samples);
                if(view.bps==16){
                    for(unsigned i=0;i<samples;++i){
                        int16_t s=0;std::memcpy(&s,view.data+i*2,2);
                        pcm8[i]=static_cast<char>(s>>8);
                    }
                }else{
                    for(unsigned i=0;i<samples;++i)pcm8[i]=static_cast<char>(int(view.data[i])-128);
                }
                extra_sounds.push_back({sid,std::move(pcm8)});
            };
            const char* base_wav=race==0?"sound/Zerg/Advisor/ZAdUpd00.WAV":race==2?"sound/Protoss/Advisor/PAdUpd00.WAV":"sound/Terran/Advisor/TAdUpd00.WAV";
            const char* forces_wav=race==0?"sound/Zerg/Advisor/ZAdUpd01.WAV":race==2?"sound/Protoss/Advisor/PAdUpd01.WAV":"sound/Terran/Advisor/TAdUpd01.WAV";
            load_advisor_wav(advisor_base_under_attack(race),base_wav);
            load_advisor_wav(advisor_forces_under_attack(race),forces_wav);
        }catch(const std::exception&){}
        archive_loader.reset();
        if(progress)progress();
        if(campaign){sound->campaign.camera=gp.st().game->start_locations[0];sound->campaign.camera_serial=1;}
        // User-requested shorter Reign of Fire intro: only the four authored
        // generators start damaged; the Psi Disrupter and other missions keep
        // their original HP and native destruction / victory triggers.
        if(scenario==Scenario::bw_zerg_campaign_2)for(auto* u:ptr(gp.st().player_units[7]))if(loader.unit_is(u,UnitTypes::Special_Power_Generator) && u->hp>fp8::integer(150))loader.set_unit_hp(u,fp8::integer(150));
        if(scenario==Scenario::bw_zerg_campaign && rules!=savegame::Rules::early_bw_zerg)detail::CampaignRuntime::prepare_burrowed_ambushers(loader);
        loaded = true;
        std::snprintf(message, sizeof message, "Loaded %ux%u tiles", width, height);
        return true;
    } catch (const std::exception& e) {
        std::snprintf(message, sizeof message, "%s", e.what());
        sound.reset();
        player.reset();
        terrain.clear();
        return false;
    }
}
// A private map-local tile bank is built while audio is unloaded. GPU terrain
// uploads then read only the viewport's tiles, independent of map variety.
bool Engine::write_terrain(const char* data_root,const char* output){
    if(!ready())return false;
    FILE* out=nullptr;
    bool opened=false;
    auto io_error=[](const char* stage){
        const int code=errno;
        return std::runtime_error(std::string(stage)+" (SD error "+std::to_string(code)+")");
    };
    try{
        const auto& st=impl_->player->st();const auto& game=*st.game;
        const char* names[]={"badlands","platform","install","ashworld","jungle","desert","ice","twilight"};
        a_vector<uint8_t> vx4,vr4;
        auto read=[&](a_vector<uint8_t>& dst,const a_string& name){a_string root(data_root);if(!root.empty() && root.back()!='/')root+='/';if(exists(root+"arr/units.dat"))read_file(dst,root+name);else{auto assets=data_loading::data_files_directory(root);assets(dst,name);}};
        read(vx4,a_string("tileset/")+names[game.tileset_index]+".vx4");
        read(vr4,a_string("tileset/")+names[game.tileset_index]+".vr4");
        auto pixel=[&](unsigned id,unsigned x,unsigned y){const auto off=id*32+((y/8)*4+x/8)*2;if(off+2>vx4.size())throw std::runtime_error("Terrain VX4 bounds");const unsigned mini=vx4[off]|vx4[off+1]<<8,src=mini/2*64+(y%8)*8+((mini&1)?7-x%8:x%8);if(src>=vr4.size())throw std::runtime_error("Terrain VR4 bounds");return impl_->palette[vr4[src]];};
        std::vector<unsigned short> ids(st.tiles_mega_tile_index.begin(),st.tiles_mega_tile_index.end());
        std::sort(ids.begin(),ids.end());ids.erase(std::unique(ids.begin(),ids.end()),ids.end());
        // This cache is disposable. Graphics validates the signature and exact
        // file size before use and rebuilds an interrupted write on next launch.
        out=std::fopen(output,"wb");
        if(!out)throw io_error("Cannot open terrain cache");
        opened=true;
        auto put=[&](unsigned v){unsigned char b[4]={uint8_t(v),uint8_t(v>>8),uint8_t(v>>16),uint8_t(v>>24)};if(std::fwrite(b,1,4,out)!=4)throw io_error("Cannot write terrain cache");};
        if(std::fwrite("OB3DTRN1",1,8,out)!=8)throw io_error("Cannot write terrain cache");
        put(game.map_tile_width);put(game.map_tile_height);put(terrain_signature());put(ids.size());
        for(auto id:st.tiles_mega_tile_index)put(std::lower_bound(ids.begin(),ids.end(),id)-ids.begin());
        // Minimap colors sample native map terrain, without UI start markers.
        for(unsigned y=0;y<128;++y)for(unsigned x=0;x<128;++x){const unsigned wx=(x*2+1)*game.map_width/256,wy=(y*2+1)*game.map_height/256;const auto value=pixel(st.tiles_mega_tile_index[wy/32*game.map_tile_width+wx/32],wx%32,wy%32);unsigned char b[2]={uint8_t(value),uint8_t(value>>8)};if(std::fwrite(b,1,2,out)!=2)throw io_error("Cannot write minimap cache");}
        for(auto id:ids){uint16_t tile[1024];for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x)tile[y*32+x]=pixel(id,x,y);if(std::fwrite(tile,2,1024,out)!=1024)throw io_error("Cannot write terrain cache");}
        if(std::fflush(out))throw io_error("Cannot flush terrain cache");
        const int closed=std::fclose(out);
        out=nullptr;
        if(closed)throw io_error("Cannot close terrain cache");
        return true;
    }catch(const std::exception& e){
        if(out)std::fclose(out);
        if(opened)std::remove(output);
        std::snprintf(impl_->message,sizeof impl_->message,"%s",e.what());
        return false;
    }
}

bool Engine::surrender(){
    ++view_revision_;
    savegame::Writer::Guard record(impl_->journal,{frame(),savegame::surrender});if(ready() && impl_->sound->campaign.active){impl_->sound->st.players[0].victory_state=2;return true;}return ready() && !impl_->battle.enabled() && impl_->ai.surrender();}
bool Engine::tick() {
    ++view_revision_;
    if(impl_->replay)return replay_step();
    return simulate_frame();
}
bool Engine::simulate_frame() {
    if (!impl_->loaded) return false;
    try {
        if(impl_->sound->campaign.game_paused){
            // Trigger waits and transmissions advance during the authored pause.
            ++impl_->sound->st.current_frame;
            impl_->sound->process_triggers();
            return true;
        }
        if(impl_->sound->campaign.active){impl_->sound->campaign.advance();impl_->sound->campaign.rescue(*impl_->sound);}
        impl_->sound->next_frame();
        if(impl_->sound->campaign.game_paused)return true;
        if(impl_->sound->campaign.active)impl_->sound->campaign_ai.step(*impl_->sound);
        if(impl_->initial_scenario==Scenario::bw_zerg_campaign_5)
            impl_->sound->campaign.true_colors_opening(*impl_->sound);
        if(impl_->initial_scenario==Scenario::bw_zerg_campaign_2 && !count_units(0,7,false)){
            auto& f=*impl_->sound;action_state state;action_functions commands(f.st,state);
            for(auto* u:ptr(f.st.visible_units))if((u->owner==1 || u->owner==2) && (f.unit_is(u,UnitTypes::Terran_Marine) || f.unit_is(u,UnitTypes::Hero_Jim_Raynor_Marine)) && u->order_type->id==Orders::AttackMove){
                unit_t* target=nullptr;int nearest=512*512;
                for(auto* v:ptr(f.st.visible_units))if(f.unit_is(v,UnitTypes::Special_Power_Generator) && !f.unit_dead(v) && !f.u_invincible(v) && f.unit_can_attack_target(u,v)){const auto d=v->sprite->position-u->sprite->position;const int distance=d.x*d.x+d.y*d.y;if(distance<nearest){target=v;nearest=distance;}}
                if(target){commands.action_select(u->owner,u);commands.action_order(u->owner,f.get_order_type(Orders::AttackUnit),target->sprite->position,target,nullptr,false);}
            }
        }
        impl_->ai.step(*impl_->player);
        impl_->battle.step(*impl_->player);
        {
            const auto& f=impl_->player->funcs();
            bool base_hit=false,unit_hit=false;
            for(auto* u:ptr(impl_->player->st().player_units[0]))if(u->index<1700){
                unsigned id=impl_->sound->get_unit_id_32(u).raw_value;
                int hp=u->hp.raw_value+(u->unit_type->has_shield?u->shield_points.raw_value:0);
                if(impl_->alert_ids[u->index]==id && impl_->alert_hp[u->index]>hp && u->last_attacking_player!=0 && u->last_attacking_player<11 && !impl_->player->st().alliances[0][u->last_attacking_player]){
                    const int drop=impl_->alert_hp[u->index]-hp;
                    const bool self_burn=drop==20 && f.unit_race(u)==race_t::terran && f.ut_building(u) && f.unit_hp_percent(u)<=33 && !u->shield_points.raw_value;
                    if(!self_burn){
                        impl_->alert_frame=frame();impl_->alert=u->sprite->position;
                        base_hit|=f.ut_building(u);unit_hit|=!f.ut_building(u);
                    }
                }
                impl_->alert_hp[u->index]=hp;impl_->alert_ids[u->index]=id;
            }
            if((base_hit || unit_hit) && (!impl_->alert_sound_frame || frame()-impl_->alert_sound_frame>=24*12)){
                const unsigned race=unsigned(impl_->player->st().players[0].race);
                impl_->sound->play_sound(int(base_hit?advisor_base_under_attack(race):advisor_forces_under_attack(race)),{},nullptr,false);
                impl_->alert_sound_frame=frame();
            }
        }
        if(impl_->fog)impl_->memory.update(impl_->player->funcs());
        return true;
    } catch (const std::exception& e) {
        std::snprintf(impl_->message, sizeof impl_->message, "%s", e.what());
        impl_->loaded = false;
        return false;
    }
}
std::size_t Engine::drain_sounds(SoundEvent* out, std::size_t capacity) {
    if(!impl_->sound) return 0;
    auto& s=*impl_->sound;
    const auto n=std::min<std::size_t>(s.count,capacity);
    std::copy_n(s.events.begin(),n,out);
    s.dropped+=s.count-n;s.count=0;return n;
}
std::size_t Engine::extra_sounds(ExtraSound* out, std::size_t capacity) const {
    const auto n=std::min(impl_->extra_sounds.size(),capacity);
    for(std::size_t i=0;i<n;++i){
        const auto& s=impl_->extra_sounds[i];
        out[i]={s.id,s.pcm8.data(),unsigned(s.pcm8.size())};
    }
    return n;
}
unsigned Engine::dropped_sounds() const { return impl_->sound?impl_->sound->dropped:0; }
void Engine::advance_wall_time(std::uint64_t us) {if(ready() && impl_->battle.enabled())impl_->journal.append({frame(),savegame::elapsed,int(uint32_t(us)),int(uint32_t(us>>32))});if(ready())impl_->battle.elapsed(impl_->player->funcs(),us);}
SelectionSummary Engine::selection_summary() const {
    SelectionSummary result;
    if(!ready())return result;
    if(summary_revision_==view_revision_)return cached_summary_;
    const auto& f=impl_->player->funcs();
    bool workers_only=true;
    for(auto id:impl_->selected){
        const auto* u=f.get_unit(id);
        if(!u || f.unit_dead(u))continue;
        if(!f.ut_worker(u))workers_only=false;
        if(impl_->fog && !player_sees(f,u))continue;
        if(result.count++==0){
            result.own=u->owner==0;
            result.production=result.own && (f.ut_building(u) || f.unit_is(u,UnitTypes::Zerg_Larva));
        }
    }
    result.production=result.production && result.count==1;
    result.workers_only=workers_only && result.count>0;
    cached_summary_=result;
    summary_revision_=view_revision_;
    return result;
}
AlertView Engine::latest_alert() const {
    if(!ready())return {};
    const auto& campaign=impl_->sound->campaign;
    if(campaign.ping_frame>impl_->alert_frame)
        return {campaign.ping_frame,campaign.ping.x,campaign.ping.y};
    return {impl_->alert_frame,impl_->alert.x,impl_->alert.y};
}
bool Engine::rally_point(int& from_x,int& from_y,int& to_x,int& to_y) const {
    if(!ready() || impl_->selected.size()!=1)return false;
    const auto* u=impl_->first_selected();
    if(!u || u->owner!=0)return false;
    const auto& f=impl_->player->funcs();
    if(f.unit_dead(u) || !f.u_completed(u) || !f.unit_is_factory(u))return false;
    const auto from=u->sprite->position;
    const auto* target=u->building.rally.unit;
    const auto to=(target && !f.unit_dead(target) && (!impl_->fog || player_sees(f,target)))?target->sprite->position:u->building.rally.pos;
    if((!to.x && !to.y) || (to.x==from.x && to.y==from.y))return false;
    from_x=from.x;from_y=from.y;to_x=to.x;to_y=to.y;
    return true;
}
Snapshot Engine::snapshot(bool count_units) const {
    Snapshot s;
    if (!impl_->loaded) return s;
    auto& st = impl_->player->st();
    const auto alert=latest_alert();
    s.alert_frame=alert.frame;s.alert_x=alert.x;s.alert_y=alert.y;
    s.frame = st.current_frame;
    s.width = st.game->map_tile_width; s.height = st.game->map_tile_height;
    s.minerals = st.current_minerals[0]; s.gas = st.current_gas[0];
    const auto race = static_cast<unsigned>(st.players[0].race);
    s.human_race=race;
    s.units_completed=std::max(0,st.total_non_buildings_ever_completed[0]);
    s.buildings_completed=std::max(0,st.total_buildings_ever_completed[0]);
    s.minerals_gathered=std::max(0,st.total_minerals_gathered[0]);
    s.gas_gathered=std::max(0,st.total_gas_gathered[0]);
    s.supply = st.supply_used[0][race].integer_part();
    s.supply_max = std::min(200,st.supply_available[0][race].integer_part());
    const auto& funcs = impl_->player->funcs();
    if (const auto* u = impl_->first_selected()) {
        s.selected_name = unit_name(u);s.selected_building=funcs.ut_building(u);s.selected_larva=funcs.unit_is(u,UnitTypes::Zerg_Larva);
        s.selected_shields=u->unit_type->has_shield?u->shield_points.integer_part():0;s.selected_max_shields=u->unit_type->has_shield?u->unit_type->shield_points:0;
        s.selected_hp = u->hp.integer_part(); s.selected_max_hp = u->unit_type->hitpoints.integer_part();
        s.queue = u->build_queue.size();
        if(funcs.ut_has_energy(u)){s.selected_energy=u->energy.integer_part();s.selected_max_energy=funcs.unit_max_energy(u).integer_part();}
        if(funcs.ut_building(u) && (funcs.unit_is_researching(u) || funcs.unit_is_upgrading(u)))s.work_frames=u->building.upgrade_research_time;
        s.selection=funcs.ut_worker(u) ? SelectionKind::workers : funcs.unit_is(u,UnitTypes::Terran_Command_Center) ?
            SelectionKind::command_center : funcs.unit_is(u,UnitTypes::Terran_Barracks) ? SelectionKind::barracks : SelectionKind::other;
    }
    const auto selection=selection_summary();
    s.selected=selection.count;s.workers_only=selection.workers_only;
    s.campaign=campaign::scenario(unsigned(impl_->initial_scenario));s.scripted=impl_->sound->campaign.active;s.countdown_active=s.scripted && impl_->sound->campaign.countdown_active;s.countdown_seconds=impl_->sound->campaign.countdown();


    if(s.scripted){const auto& c=impl_->sound->campaign;s.next_scenario=c.text(impl_->player->st(),c.next_scenario);s.objectives=c.text(impl_->player->st(),c.objective);s.transmission=frame()<c.message_until?c.text(impl_->player->st(),c.message):"";s.mission_camera_serial=c.camera_serial;s.mission_camera_x=c.camera.x;s.mission_camera_y=c.camera.y;}
    s.observer=impl_->ai.observer() || impl_->battle.enabled(); s.winner=impl_->battle.enabled()?impl_->battle.winner():impl_->ai.winner();if(s.scripted){int result=impl_->player->st().players[0].victory_state;s.winner=result>=3?0:result==2?1:-1;}
    s.benchmark=impl_->battle.enabled();s.battle_seconds=impl_->battle.seconds();s.end_reason=impl_->battle.reason();
    s.score[0]=impl_->battle.score(0);s.score[1]=impl_->battle.score(1);
    for(unsigned p=0;p!=3;++p) {
        auto& v=s.players[p];
        v.scouts=impl_->ai.tactics(p).scouts();v.casts=impl_->ai.tactics(p).casts();v.drop_units=impl_->ai.tactics(p).drops();v.difficulty=impl_->ai.difficulty(p);
        v.minerals=st.current_minerals[p]; v.gas=st.current_gas[p];
        const auto player_race=static_cast<unsigned>(st.players[p].race);
        v.supply=st.supply_used[p][player_race].integer_part(); v.supply_max=std::min(200,st.supply_available[p][player_race].integer_part());
        v.ai=impl_->ai.enabled(p) || (p<2 && impl_->battle.enabled()); v.trained=impl_->ai.trained(p); v.built=impl_->ai.built(p); v.waves=impl_->ai.waves(p); v.lost=p<2 && impl_->battle.enabled()?impl_->battle.lost(p):impl_->ai.lost(p);
        if(count_units || s.winner>=0)for(const auto& u:st.player_units[p]) if(!funcs.unit_dead(&u) && !funcs.ut_turret(&u)) {
            ++v.live;
            if(funcs.ut_worker(&u)) ++v.workers;
            else if(funcs.ut_building(&u)) ++v.buildings;
            else ++v.army;
        }
    }
    if(count_units)for (unsigned p = 0; p != 12; ++p)
        for (const auto& u : st.player_units[p]) { (void)u; ++s.units; }
    return s;
}
SelectionInfo Engine::selection_info()const {
    SelectionInfo out;if(!ready())return out;const auto* u=impl_->first_selected();if(!u)return out;
    const auto& f=impl_->player->funcs();const auto* t=u->unit_type;const auto& st=impl_->player->st();
    out.valid=true;out.count=selection_summary().count;out.own=u->owner==0;out.type=unsigned(t->id);out.name=unit_name(u);
    if(f.ut_worker(u) && u->worker.powerup)out.carried_powerup=unsigned(u->worker.powerup->unit_type->id);
    out.building=f.ut_building(u);out.completed=f.u_completed(u);out.hp=u->hp.integer_part();out.max_hp=t->hitpoints.integer_part();
    if(t->has_shield){out.shields=u->shield_points.integer_part();out.max_shields=t->shield_points;}
    if(f.ut_has_energy(u)){out.energy=u->energy.integer_part();out.max_energy=f.unit_max_energy(u).integer_part();}
    out.armor=f.unit_armor(u).integer_part();out.kills=u->kill_count;out.armor_level=f.player_upgrade_level(u->owner,t->armor_upgrade);if(t->has_shield)out.shield_level=f.player_upgrade_level(u->owner,UpgradeTypes::Protoss_Plasma_Shields);
    auto add_icon=[&](int icon,int level){
        if(icon<=0)return;
        for(unsigned i=0;i<out.upgrade_count;++i)if(out.upgrades[i].icon==unsigned(icon))return;
        if(out.upgrade_count<out.upgrades.size())out.upgrades[out.upgrade_count++]={unsigned(icon),level};
    };
    auto add_upgrade=[&](UpgradeTypes id,int level){if(id!=UpgradeTypes::None)add_icon(f.get_upgrade_type(id)->icon,level);};
    UpgradeTypes armor_icon=t->armor_upgrade;
    // Static building armor uses a race icon even when no upgrade applies.
    if(out.building && (armor_icon==UpgradeTypes::None || f.get_upgrade_type(armor_icon)->icon<=0)){
        const auto race=f.unit_race(u);
        if(race==race_t::terran)armor_icon=UpgradeTypes::Terran_Vehicle_Plating;
        if(race==race_t::zerg)armor_icon=UpgradeTypes::Zerg_Carapace;
        if(race==race_t::protoss)armor_icon=UpgradeTypes::Protoss_Ground_Armor;
    }
    add_upgrade(armor_icon,out.armor_level);if(t->has_shield)add_upgrade(UpgradeTypes::Protoss_Plasma_Shields,out.shield_level);
    if(const auto* w=f.unit_or_subunit_ground_weapon(u)){out.ground_weapon=true;out.ground_damage=f.weapon_damage_amount(w,u->owner).integer_part();out.ground_level=f.player_upgrade_level(u->owner,w->damage_upgrade);add_icon(w->icon,out.ground_level);}
    if(const auto* w=f.unit_or_subunit_air_weapon(u)){out.air_weapon=true;out.air_damage=f.weapon_damage_amount(w,u->owner).integer_part();out.air_level=f.player_upgrade_level(u->owner,w->damage_upgrade);add_icon(w->icon,out.air_level);}
    const unsigned owner=u->owner<3?u->owner:0,race=unsigned(st.players[owner].race);
    out.supply_used=st.supply_used[owner][race].integer_part();out.supply_total=std::min(200,st.supply_available[owner][race].integer_part());out.supply_provided=t->supply_provided.integer_part();
    out.queue_count=std::min<unsigned>(5,u->build_queue.size());for(unsigned i=0;i<out.queue_count;++i)out.queue[i]=unsigned(u->build_queue[i]->id);
    auto unit_work=[&](WorkKind kind,const unit_type_t* type,int remaining){out.work=kind;out.work_icon=unsigned(type->id);out.work_name=zerg::name(type->id);if(!out.work_name)out.work_name=protoss::name(type->id);if(!out.work_name)out.work_name=terran::name(type->id);out.total=type->build_time;out.remaining=remaining;};
    if(f.unit_is_morphing_building(u) || (!out.completed && f.unit_race(u)==race_t::zerg && !out.building)){
        unit_work(WorkKind::morph,u->build_queue.empty()?t:u->build_queue.front(),u->remaining_build_time);
    }else if(!out.completed){unit_work(WorkKind::construction,t,u->remaining_build_time);}
    else if(out.building && f.unit_is_researching(u)){const auto* tech=u->building.researching_type;out.work=WorkKind::research;out.work_icon=tech->icon;out.work_name="Researching";catalogue::techs([&](const terran::Research& entry){if(entry.type==tech->id)out.work_name=entry.name;});out.total=tech->research_time;out.remaining=u->building.upgrade_research_time;}
    else if(out.building && f.unit_is_upgrading(u)){const auto* upgrade=u->building.upgrading_type;out.work=WorkKind::upgrade;out.work_icon=upgrade->icon;out.work_name="Upgrading";catalogue::upgrades([&](const terran::Upgrade& entry){if(entry.type==upgrade->id)out.work_name=entry.name;});out.total=f.upgrade_time_cost(u->owner,upgrade);out.remaining=u->building.upgrade_research_time;}
    else if(f.unit_is_building_addon(u) && u->current_build_unit){unit_work(WorkKind::addon,u->current_build_unit->unit_type,u->current_build_unit->remaining_build_time);}
    else if(out.queue_count){const auto* type=u->build_queue.front();unit_work(WorkKind::training,type,u->current_build_unit && !f.unit_dying(u->current_build_unit)?u->current_build_unit->remaining_build_time:type->build_time);}
    return out;
}
bool Engine::cancel_selected_work(unsigned slot){
    ++view_revision_;
    savegame::Writer::Guard record(impl_->journal,{frame(),savegame::cancel,int(slot)});
    const auto info=selection_info();if(!info.valid || info.count!=1 || !info.own || info.work==WorkKind::none || slot>=5)return false;
    auto* u=impl_->first_selected();action_state state;action_functions a(impl_->player->st(),state);a.action_select(0,u);bool ok=false;
    if(info.work==WorkKind::training){if(slot>=info.queue_count)return false;
        // Native training clears a cancelled head's current_build_unit on the
        // next simulation tick. A second head cancellation before that tick
        // must not erase another paid item without refunding it.
        if(slot==0 && u->current_build_unit && impl_->player->funcs().unit_dying(u->current_build_unit)){impl_->command_message="Cancellation pending next simulation tick";return false;}
        ok=a.action_cancel_build_queue(0,slot);}
    else if(slot)return false;
    else if(info.work==WorkKind::research)ok=a.action_cancel_research(0);
    else if(info.work==WorkKind::upgrade)ok=a.action_cancel_upgrade(0);
    else if(info.work==WorkKind::morph)ok=a.action_cancel_morph(0);
    else if(info.work==WorkKind::addon)ok=a.action_cancel_addon(0);
    else if(info.work==WorkKind::construction)ok=a.action_cancel_building_unit(0);
    impl_->command_message=ok?"Production cancelled":"Cannot cancel this production";return ok;
}
SpriteView Engine::selection_wireframe()const {
    const auto info=selection_info();
    return info.valid?unit_wireframe(info.type,info.hp,info.max_hp,info.shields):SpriteView{};
}
SpriteView Engine::unit_wireframe(unsigned type,int hp,int max_hp,int shields,bool group)const {
    if(type>=228 || !impl_->icons)return {};
    const unsigned shield=shields>0?1:0;
    if(group && type<impl_->icons->group_wireframes.frames.size()){
        const auto& tile=impl_->icons->group_wireframes.frames[type];
        if(tile.size.x && tile.size.y){
            const unsigned damage=hp<max_hp?std::min(8,1+(max_hp-std::max(0,hp))*8/max_hp):0;
            return {0,0,group_wireframe_image,type+228*(damage+9*shield),11,false,false,0,255};
        }
    }
    if(!impl_->icons->has_wireframes)return {};
    const unsigned damage=hp>=max_hp?0:hp>max_hp/3?1:2;
    return {0,0,detail::wireframe_image,type+228*(damage+3*shield),11,false,false,0,255};
}
const char* Engine::error() const { return impl_->message; }
bool Engine::ready() const { return impl_->loaded; }
// Reign of Fire's authored movie was framed for 640x480. Follow its actual
// SCV transport / attacked generators until the rescued Drones begin normal gameplay.
bool Engine::cinematic_focus(int& x,int& y)const{
 if(!ready() || impl_->initial_scenario!=Scenario::bw_zerg_campaign_2 || count_units(0,41,false))return false;
 const auto& f=impl_->player->funcs();
 for(auto* u:ptr(f.st.visible_units))if(!f.unit_dead(u) && f.unit_is(u,UnitTypes::Terran_Dropship))for(auto* passenger:f.loaded_units(u))if(f.unit_is(passenger,UnitTypes::Terran_SCV)){x=u->sprite->position.x;y=u->sprite->position.y;return true;}
 // The retail trigger movie moves the rescued SCV separately from its
 // transport. After the generators fall, follow the delivery Dropship even
 // when it has no native cargo slot; ownership transfers only at touchdown.
 if(!count_units(0,7,false) && !count_units(7,200,false)){
  unit_t* delivery=nullptr;int best=0x7fffffff;
  for(auto* u:ptr(f.st.visible_units))if(!f.unit_dead(u) && f.unit_is(u,UnitTypes::Terran_Dropship)){const auto p=u->sprite->position;const int d=(p.x-1456)*(p.x-1456)+(p.y-3504)*(p.y-3504);if(d<best){best=d;delivery=u;}}
  if(delivery){x=delivery->sprite->position.x;y=delivery->sprite->position.y;return true;}
 }
 for(auto* u:ptr(f.st.visible_units))if(!f.unit_dead(u) && (f.unit_is(u,UnitTypes::Terran_Marine) || f.unit_is(u,UnitTypes::Hero_Jim_Raynor_Marine))){auto* target=u->order_target.unit;if(target && f.unit_is(target,UnitTypes::Special_Power_Generator) && !f.unit_dead(target)){x=target->sprite->position.x;y=target->sprite->position.y;return true;}}
 return false;
}

unsigned Engine::count_units(unsigned owner,unsigned type,bool completed) const {
    if(!ready() || owner>=12 || type>=228)return 0;unsigned n=0;const auto& f=impl_->player->funcs();
    for(auto* u:ptr(f.st.player_units[owner]))if(!f.unit_dead(u) && unsigned(u->unit_type->id)==type && (!completed || f.u_completed(u)))++n;
    return n;
}
bool Engine::researched(unsigned tech) const {return ready() && tech<44 && impl_->player->funcs().player_has_researched(0,static_cast<TechTypes>(tech));}
unsigned Engine::upgrade_level(unsigned type) const {return ready() && type<61?impl_->player->funcs().player_upgrade_level(0,static_cast<UpgradeTypes>(type)):0;}
bool Engine::select(int x, int y) {
    ++view_revision_;
    savegame::Writer::Guard record(impl_->journal,{frame(),savegame::select,x,y});
    if (!ready()) return false;
    auto& funcs = impl_->player->funcs();
    auto* nearest = hit_unit(funcs,x,y,false,impl_->fog);
    impl_->selected.clear();
    if(nearest) impl_->selected.push_back(funcs.get_unit_id_32(nearest));
    if(!impl_->selected.empty()) {
        auto* u=impl_->first_selected();
        if(u && !u->owner && u->unit_type->first_what_sound) impl_->sound->play_sound(u->unit_type->first_what_sound,{},u,false);
    }
    return !impl_->selected.empty();
}
unsigned Engine::own_unit_at(int x,int y)const{
    if(!ready())return 0;auto& f=impl_->player->funcs();auto* u=hit_unit(f,x,y,true,impl_->fog);return u?f.get_unit_id_32(u).raw_value:0;
}
unsigned Engine::select_similar(int x,int y,int cx,int cy,int view_w,int view_h){
    ++view_revision_;
    savegame::Writer::Guard record(impl_->journal,{frame(),savegame::similar_all,x,y,cx,cy});
    if(!ready())return 0;auto& f=impl_->player->funcs();auto* target=hit_unit(f,x,y,true,impl_->fog);if(!target)return 0;
    if(f.ut_building(target)){select(x,y);return impl_->selected.size();}
    impl_->selected.clear();
    for(auto* u:ptr(f.st.player_units[0])){
        if(u->unit_type!=target->unit_type || f.unit_dead(u) || f.ut_turret(u) || f.us_hidden(u) || (impl_->fog && !player_sees(f,u)))continue;
        const auto pos=u->sprite->position;if(pos.x<cx || pos.y<cy || pos.x>=cx+view_w || pos.y>=cy+view_h)continue;
        if(impl_->selected.size()==impl_->selection_limit)break;impl_->selected.push_back(f.get_unit_id_32(u));
    }
    impl_->command_message="Matching units on screen selected";return impl_->selected.size();
}
void Engine::clear_selection() {
    ++view_revision_;
    savegame::Writer::Guard record(impl_->journal,{frame(),savegame::clear}); impl_->selected.clear(); }
void Engine::deselect_passengers() {
    if(!ready() || impl_->selected.empty())return;
    const auto& f=impl_->player->funcs();
    const auto end=std::remove_if(impl_->selected.begin(),impl_->selected.end(),[&](auto id){
        const auto* unit=f.get_unit(id);
        return unit && f.u_loaded(unit);
    });
    const auto size=end-impl_->selected.begin();
    if(size==impl_->selected.size())return;
    impl_->journal.append({frame(),savegame::deselect_passengers});
    impl_->selected.resize(size);
    ++view_revision_;
}
bool Engine::activate(int x,int y) {
    ++view_revision_;
    savegame::Writer::Guard record(impl_->journal,{frame(),savegame::activate,x,y});
    if(!ready()) return false;
    if(impl_->ai.observer() || impl_->battle.enabled()) { const bool ok=select(x,y); impl_->command_message=ok?"Observer selection":"Selection cleared"; return ok; }
    auto& f=impl_->player->funcs();
    const auto* current=impl_->first_selected();
    auto* target=hit_unit(f,x,y,true,impl_->fog);
    bool has_scv=false;
    for(auto id:impl_->selected)if(const auto* m=f.get_unit(id))
        if(m->owner==0 && !f.unit_dead(m) && f.unit_is(m,UnitTypes::Terran_SCV) && (!impl_->fog || player_sees(f,m))){has_scv=true;break;}
    // A remains context-sensitive for artefacts even if an original trigger
    // gave the item to the human slot. Do not replace the worker selection
    // with the immobile artefact when the player is trying to collect it.
    const auto* item=current && f.ut_worker(current)?hit_unit(f,x,y,false,impl_->fog,true):nullptr;
    const bool pickup=item && f.is_campaign_powerup(item);
    const bool loading=current && target && ((f.unit_provides_space(target) && f.unit_can_load_target(target,current)) || (f.unit_provides_space(current) && f.unit_can_load_target(current,target)));
    const bool repairing=has_scv && target && f.unit_race(target)==race_t::terran &&
        ((!f.u_completed(target) && f.u_grounded_building(target)) ||
         (f.u_completed(target) && f.ut_mechanical(target) && target->hp<target->unit_type->hitpoints));
    const bool healing=current && target && f.unit_is(current,UnitTypes::Terran_Medic) && f.ut_organic(target) && target->hp<target->unit_type->hitpoints;
    const bool gas=current && target && f.ut_worker(current) && f.unit_is_refinery(target);
    const bool recharge=current && target && f.unit_can_use_shield_battery(current,target);
    const bool nydus=current && target && !f.ut_building(current) && f.unit_can_move(current) && f.unit_can_enter_nydus(current,target);
    if(target && !pickup && !loading && !repairing && !healing && !gas && !recharge && !nydus) {
        const bool ok=select(x,y);impl_->command_message=ok?"Unit selected":"Selection cleared";return ok;
    }
    if(!current || current->owner!=0) { const bool ok=select(x,y); impl_->command_message=ok?"Unit selected":"Select a unit first"; return ok; }
    return command(Command::context,x,y);
}
unsigned Engine::select_army(int cx,int cy,int view_w,int view_h) {
    ++view_revision_;
    savegame::Writer::Guard record(impl_->journal,{frame(),savegame::army_all,cx,cy,view_w,view_h});
    impl_->selected.clear();
    if(!ready()) return 0;
    const auto& f=impl_->player->funcs();
    for(const auto* u:ptr(impl_->player->st().visible_units)) {
        if(u->owner!=0 || f.unit_dead(u) || f.ut_turret(u) || !f.u_completed(u) || f.ut_worker(u) || f.ut_building(u) || f.us_hidden(u) || f.unit_is(u,UnitTypes::Zerg_Larva) || f.unit_is(u,UnitTypes::Zerg_Egg) || f.unit_is(u,UnitTypes::Zerg_Cocoon) || f.unit_is(u,UnitTypes::Zerg_Lurker_Egg)) continue;
        const auto p=u->sprite->position;
        if(p.x<cx || p.x>=cx+view_w || p.y<cy || p.y>=cy+view_h) continue;
        if(impl_->selected.size()==impl_->selection_limit) break;
        impl_->selected.push_back(f.get_unit_id_32(u));
    }
    return impl_->selected.size();
}
unsigned Engine::select_workers(int camera_x,int camera_y,int view_w,int view_h) {
    ++view_revision_;
    savegame::Writer::Guard record(impl_->journal,{frame(),savegame::workers_all,camera_x,camera_y,view_w,view_h});
    impl_->selected.clear();
    if(!ready()) return 0;
    const auto& f=impl_->player->funcs();
    for(const auto* u:ptr(impl_->player->st().visible_units)) {
        if(u->owner!=0 || f.unit_dead(u) || !f.u_completed(u) || !f.ut_worker(u) || f.us_hidden(u)) continue;
        const auto pos=u->sprite->position;if(camera_x>=0 && (pos.x<camera_x || pos.x>=camera_x+view_w || pos.y<camera_y || pos.y>=camera_y+view_h))continue;
        if(impl_->selected.size()==impl_->selection_limit) break;
        impl_->selected.push_back(f.get_unit_id_32(u));
    }
    return impl_->selected.size();
}
bool Engine::store_group(unsigned slot) {savegame::Writer::Guard record(impl_->journal,{frame(),savegame::store,int(slot)});
    if(slot>=4 || !ready()) return false;
    impl_->groups[slot].clear();
    const auto& f=impl_->player->funcs();
    for(auto id:impl_->selected) if(auto* u=f.get_unit(id))
        if(!f.unit_dead(u) && (!impl_->fog || player_sees(f,u))) impl_->groups[slot].push_back(id);
    return !impl_->groups[slot].empty();
}
bool Engine::recall_group(unsigned slot,int* x,int* y) {
    ++view_revision_;
    savegame::Writer::Guard record(impl_->journal,{frame(),savegame::recall,int(slot)});
    if(slot>=4 || !ready()) return false;
    impl_->selected.clear();
    const auto& f=impl_->player->funcs();
    int sx=0,sy=0;
    Impl::Selection retained;
    for(auto id:impl_->groups[slot]) if(auto* u=f.get_unit(id)) {
        if(f.unit_dead(u) || (u->owner!=0 && !impl_->ai.observer() && !impl_->battle.enabled())) continue;
        retained.push_back(id);
        // Entering a refinery is temporary. Keep this live bookmark while the
        // worker is hidden, but do not select or command an unavailable unit.
        if(f.us_hidden(u) || (impl_->fog && !player_sees(f,u))) continue;
        impl_->selected.push_back(id); sx+=u->sprite->position.x; sy+=u->sprite->position.y;
    }
    impl_->groups[slot]=retained;
    if(impl_->selected.empty()) return false;
    if(x) *x=sx/static_cast<int>(impl_->selected.size());
    if(y) *y=sy/static_cast<int>(impl_->selected.size());
    return true;
}
bool Engine::observer_focus(int& x,int& y) const {
    if(!ready()) return false;
    const auto& st=impl_->player->st(); const auto& f=impl_->player->funcs();
    unsigned active[3]{},n=0;
    for(unsigned p=0;p<3;++p)if(!st.player_units[p].empty())active[n++]=p;
    if(!n)return false;
    // Visit every live base even during fighting, then spend one slot following
    // action/airlifts. Three-sided matches never omit the third base.
    const unsigned slot=(st.current_frame/(24*8))%(n+1);
    if(slot<n){const unit_t* base=nullptr;int best=0x7fffffff;const auto side=active[slot];
        for(const auto* u:ptr(st.player_units[side]))if(!f.unit_dead(u) && f.ut_resource_depot(u) && (!impl_->fog || player_sees(f,u))){auto d=u->sprite->position-st.game->start_locations[side];int dist=d.x*d.x+d.y*d.y;if(dist<best){best=dist;base=u;}}
        if(base){x=base->sprite->position.x;y=base->sprite->position.y;return true;}
    }
    const unit_t* moving=nullptr;
    for(unsigned i=0;i<n;++i){unsigned p=active[(i+st.current_frame/(24*8))%n];for(const auto* u:ptr(st.player_units[p])) {
        if(f.unit_dead(u) || f.ut_building(u) || f.ut_worker(u) || f.ut_turret(u) || f.us_hidden(u) || (impl_->fog && !player_sees(f,u)))continue;
        const auto* target=u->order_target.unit;
        if(target && target->owner<3 && !st.alliances[p][target->owner] && !f.unit_dead(target) && (!impl_->fog || player_sees(f,target))) {
            x=(u->sprite->position.x+target->sprite->position.x)/2;y=(u->sprite->position.y+target->sprite->position.y)/2;return true;
        }
        if(f.u_flying(u) && f.unit_provides_space(u) && !f.loaded_units(u).empty()){x=u->sprite->position.x;y=u->sprite->position.y;return true;}
        if(u->order_type->id==Orders::AttackMove)moving=u;
    }}
    if(moving){x=moving->sprite->position.x;y=moving->sprite->position.y;return true;}
    return false;
}
const char* Engine::command_status() const { return impl_->command_message; }
PlacementView Engine::placement_unit(unsigned id,int x,int y) const {
    PlacementView view;
    if(!ready() || id>=228)return view;
    const auto& f=impl_->player->funcs();const auto* type=f.get_unit_type(static_cast<UnitTypes>(id));
    if(!f.ut_building(type))return view;
    view.width=type->placement_size.x;view.height=type->placement_size.y;
    view.x=(x-view.width/2)/32*32;view.y=(y-view.height/2)/32*32;
    const auto* u=impl_->first_selected();
    if(f.unit_is_refinery(type)) {
        bool found=false;
        for(auto* g:ptr(impl_->player->st().visible_units))if(f.unit_is(g,UnitTypes::Resource_Vespene_Geyser) && !f.unit_dead(g) && (!impl_->fog || player_sees(f,g))) {
            auto p=g->sprite->position;if(std::abs(x-p.x)<=64 && std::abs(y-p.y)<=48) {view.x=p.x-view.width/2;view.y=p.y-view.height/2;found=true;break;}
        }
        if(!found && impl_->fog){
            int gx=0,gy=0;
            if(impl_->memory.find_marker(unsigned(UnitTypes::Resource_Vespene_Geyser),x,y,64,48,gx,gy)){view.x=gx-view.width/2;view.y=gy-view.height/2;found=true;}
        }
        if(!found)return view;
    }
    view.valid=!impl_->ai.enabled(0) && !impl_->battle.enabled() && u && u->owner==0 && !f.unit_dead(u) &&
        ((f.unit_is_nydus(u) && f.unit_is(type,UnitTypes::Zerg_Nydus_Canal) && !u->building.nydus.exit && f.u_completed(u)) || (f.unit_can_build(u,type) && f.has_available_resources_for(0,type))) && x>=view.width/2 && y>=view.height/2 &&
        f.can_place_building(u,0,type,{view.x+view.width/2,view.y+view.height/2},!impl_->fog,!impl_->fog);
    return view;
}
PlacementView Engine::placement(Command kind,int x,int y) const {
    if(kind!=Command::depot && kind!=Command::barracks && kind!=Command::refinery)return {};
    return placement_unit(static_cast<unsigned>(kind==Command::depot?UnitTypes::Terran_Supply_Depot:kind==Command::refinery?UnitTypes::Terran_Refinery:UnitTypes::Terran_Barracks),x,y);
}
bool Engine::command(Command command, int x, int y) {
    ++view_revision_;
    savegame::Writer::Guard record(impl_->journal,{frame(),savegame::command,int(command),x,y});
    auto fail = [&](const char* why) { impl_->command_message = why; return false; };
    if (!ready()) return fail("Load game with L first");
    auto& player = *impl_->player;
    auto& funcs = player.funcs();
    auto* u = impl_->first_selected();
    if(impl_->ai.enabled(0) || impl_->battle.enabled()) return fail("Observer mode: AI controls both armies");
    if (!u || u->owner != 0 || funcs.unit_dead(u)) return fail("Select an own unit with A");
    action_state actions;
    action_functions commands(player.st(), actions);
    if (!commands.action_select(0, u)) return fail("Unit cannot receive commands");
    bool accepted = false;
    const char* message = "Command accepted";
    switch (command) {
    case Command::context:
    case Command::attack:
    case Command::stop:
    case Command::primary: {
        if (x < 0 || y < 0 || x >= static_cast<int>(player.st().game->map_width) ||
            y >= static_cast<int>(player.st().game->map_height)) return fail("Target outside map");
        auto* target = hit_unit(funcs, x, y, false,impl_->fog);
        // A friendly scout or escort may stand directly over the artefact.
        // For workers, the explicit item hit wins over Follow/selecting the
        // overlapping friendly unit; pickup still requires physical contact.
        if(funcs.ut_worker(u))if(auto* item=hit_unit(funcs,x,y,false,impl_->fog,true))target=item;
        const bool repair_damaged_building=command==Command::context && target &&
            funcs.ut_building(target) && funcs.u_completed(target) &&
            funcs.unit_race(target)==race_t::terran && funcs.ut_mechanical(target) &&
            target->hp<target->unit_type->hitpoints && player.st().alliances[0][target->owner];
        if (command == Command::context) {
            message = "Move / interact / rally";
            bool has_scv=false;
            if(repair_damaged_building)for(auto id:impl_->selected)if(auto* member=funcs.get_unit(id))
                if(member->owner==0 && !funcs.unit_dead(member) && funcs.unit_is(member,UnitTypes::Terran_SCV)){has_scv=true;break;}
            if(has_scv)message="Repairing target";
            else if(const auto* order=funcs.get_default_order(funcs.default_action(u),u,{x,y},target,nullptr)) {
                switch (order->id) {
                case Orders::MoveToMinerals: message = "Gather minerals"; break;
                case Orders::MoveToGas: message = "Gather gas"; break;
                case Orders::AttackDefault: message = "Attack target"; break;
                case Orders::Repair: message = "Repairing target"; break;
                case Orders::ConstructingBuilding: message = "Resuming construction"; break;
                case Orders::RallyPointTile:
                case Orders::RallyPointUnit: message = "Rally point set"; break;
                default: break;
                }
            }
        }
        // Issue group actions in native batches of at most twelve. Buildings
        // are single-select; no upstream selection limits are changed.
        static_vector<unit_t*,12> batch;
        auto issue=[&](bool force_repair) {
            if(batch.empty()) return;
            commands.action_select(0,batch);
            if(force_repair) accepted=commands.action_order(0,commands.get_order_type(Orders::Repair),{x,y},target,nullptr,false) || accepted;
            else if(command==Command::context) accepted=commands.action_default_order(0,{x,y},target,nullptr,false) || accepted;
            else if(command==Command::stop) accepted=commands.action_stop(0,false) || accepted;
            else if(command==Command::primary) {
                accepted=commands.action_siege(0,false) || accepted;
                accepted=commands.action_unsiege(0,false) || accepted;
            } else accepted=commands.action_order(0,commands.get_order_type(Orders::AttackMove),{x,y},nullptr,nullptr,false) || accepted;
            batch.clear();
        };
        if(repair_damaged_building){
            for(auto id:impl_->selected) if(auto* member=funcs.get_unit(id)) {
                if(member->owner!=0 || funcs.unit_dead(member) || !funcs.unit_is(member,UnitTypes::Terran_SCV)) continue;
                batch.push_back(member); if(batch.size()==12) issue(true);
            }
            issue(true);
        }
        for(auto id:impl_->selected) if(auto* member=funcs.get_unit(id)) {
            if(member->owner!=0 || funcs.unit_dead(member)) continue;
            if(repair_damaged_building && funcs.unit_is(member,UnitTypes::Terran_SCV)) continue;
            batch.push_back(member); if(batch.size()==12) issue(false);
        }
        issue(false);
        if (command != Command::context)
            message=command==Command::stop ? "Stop" : command==Command::primary ? "Siege mode toggled" : "Attack-move to cursor";
        break;
    }
    case Command::train: {
        if (!funcs.unit_is(u, UnitTypes::Terran_Command_Center) && !funcs.unit_is(u, UnitTypes::Terran_Barracks))
            return fail("Select Command Center / Barracks");
        auto* type = funcs.get_unit_type(funcs.unit_is(u, UnitTypes::Terran_Command_Center) ? UnitTypes::Terran_SCV : UnitTypes::Terran_Marine);
        if (!funcs.unit_can_build(u, type)) return fail("Building incomplete / queue full");
        if (!funcs.has_available_resources_for(0, type)) return fail("Not enough minerals / gas");
        if (!funcs.has_available_supply_for(0, type)) return fail("Build more Supply Depots");
        accepted = commands.action_train(0, type); message = "Unit added to training queue"; break;
    }
    case Command::depot:
    case Command::barracks:
    case Command::refinery: {
        auto* type = funcs.get_unit_type(command == Command::depot ? UnitTypes::Terran_Supply_Depot : command == Command::refinery ? UnitTypes::Terran_Refinery : UnitTypes::Terran_Barracks);
        if (!funcs.unit_can_build(u, type)) return fail("Select an available SCV");
        if (!funcs.has_available_resources_for(0, type)) return fail("Not enough minerals / gas");
        const auto site = placement(command,x,y);
        if (!site.valid)
            return fail("Cannot build here: blocked / unexplored");
        accepted = commands.action_build(0, commands.get_order_type(Orders::PlaceBuilding), type,
                                         {static_cast<std::size_t>(site.x/32), static_cast<std::size_t>(site.y/32)});
        message = "SCV moving to construction site"; break;
    }
    case Command::cancel:
        if(funcs.unit_race(u)==race_t::zerg && (!funcs.u_completed(u) || funcs.unit_is_morphing_building(u) || u->order_type->id==Orders::ZergUnitMorph)) accepted=commands.action_cancel_morph(0);
        else if (!funcs.u_completed(u) && funcs.ut_building(u)) accepted = commands.action_cancel_building_unit(0);
        else accepted = commands.action_cancel_build_queue(0, 254);
        message = "Construction / last queued unit cancelled"; break;
    }
    if (!accepted) return fail("Command unavailable for this unit");
    if(u->unit_type->first_yes_sound && !funcs.ut_building(u)) impl_->sound->play_sound(u->unit_type->first_yes_sound,{},u,false);
    impl_->command_message = message;
    return true;
}
unsigned Engine::options(OptionPage page,MenuOption* output,unsigned capacity) const {
    if(!ready())return 0;
    return impl_->options_for(impl_->first_selected(),impl_->selected.data(),impl_->selected.size(),page,output,capacity);
}
unsigned Engine::Impl::options_for(const unit_t* u,const unit_id_32* group,std::size_t group_size,OptionPage page,MenuOption* output,unsigned capacity) const {
    if(!loaded || !u || u->owner!=0)return 0;
    const auto& f=player->funcs();unsigned n=0;
    auto add=[&](const char* name,OptionKind kind,unsigned id,bool target,bool enabled,int minerals=0,int gas=0) {
        if(n>=capacity)return;auto& o=output[n++];o.icon=~0u;o.code=option_code(kind,id);o.target=target;o.enabled=enabled;
        auto order_icon=[&](Orders order){const auto* type=f.get_order_type(order);if(type->highlight>=0)o.icon=unsigned(type->highlight);else if(unsigned(type->tech_type)<44)o.icon=unsigned(f.get_tech_type(type->tech_type)->icon);};
        switch(kind){
        case OptionKind::build:case OptionKind::addon:case OptionKind::train:case OptionKind::morph:o.icon=id;break;
        case OptionKind::research:o.icon=f.get_tech_type(TechTypes(id))->icon;break;
        case OptionKind::upgrade:o.icon=f.get_upgrade_type(UpgradeTypes(id))->icon;break;
        case OptionKind::order:order_icon(id==unsigned(Orders::MoveUnload)?Orders::Unload:Orders(id));if(id==unsigned(Orders::RechargeShieldsBattery))o.icon=unsigned(UnitTypes::Protoss_Shield_Battery);if(id==unsigned(Orders::RallyPointTile) || id==unsigned(Orders::RallyPointUnit))o.icon=312u;break;
        case OptionKind::stim:o.icon=f.get_tech_type(TechTypes::Stim_Packs)->icon;break;
        case OptionKind::siege:order_icon(f.unit_is(u,UnitTypes::Terran_Siege_Tank_Siege_Mode)?Orders::Unsieging:Orders::Sieging);break;
        case OptionKind::cloak:order_icon(f.u_cloaked(u)?Orders::Decloak:Orders::Cloak);break;
        case OptionKind::burrow:order_icon(f.u_burrowed(u)?Orders::Unburrowing:Orders::Burrowing);break;
        case OptionKind::liftoff:order_icon(Orders::BuildingLiftoff);break;
        case OptionKind::land:order_icon(Orders::BuildingLand);break;
        case OptionKind::unload:order_icon(Orders::Unload);break;
        case OptionKind::merge:o.icon=unsigned(f.get_tech_type(id?TechTypes::Dark_Archon_Meld:TechTypes::Archon_Warp)->icon);break;
        case OptionKind::larvae:o.icon=unsigned(UnitTypes::Zerg_Larva);break;
        case OptionKind::nydus:o.icon=unsigned(UnitTypes::Zerg_Nydus_Canal);break;
        default:break;
        }
        if(minerals || gas)std::snprintf(o.label,sizeof o.label,"%s %s %d/%d",enabled?"":"x",name,minerals,gas);
        else std::snprintf(o.label,sizeof o.label,"%s%s",enabled?"":"x ",name);
    };
    if(f.unit_race(u)==race_t::zerg && !f.u_completed(u)){add("Cancel morph / construction",OptionKind::cancel,0,false,true);return n;}
    if(page==OptionPage::basic || page==OptionPage::advanced) {
        unsigned index=0;catalogue::buildings([&](const terran::Product& b){
            if(b.parent!=u->unit_type->id)return;
            const auto* t=f.get_unit_type(b.type);if(f.ut_addon(t))return;
            if((page==OptionPage::basic)==(index++<9))add(b.name,OptionKind::build,unsigned(b.type),true,f.unit_can_build(u,t) && f.has_available_resources_for(0,t),t->mineral_cost,t->gas_cost);
        });if(page==OptionPage::advanced && f.unit_is(u,UnitTypes::Zerg_Drone))add(f.u_burrowed(u)?"Unburrow":"Burrow",OptionKind::burrow,0,false,f.unit_can_use_tech(u,f.get_tech_type(TechTypes::Burrowing)));return n;
    }
    if(f.unit_is_hatchery(u))add("Select Larva",OptionKind::larvae,0,false,true);
    if(f.ut_building(u) || f.unit_is_carrier(u) || f.unit_is_reaver(u)) {
        catalogue::units([&](const terran::Product& b){if(b.parent==u->unit_type->id && page==OptionPage::primary) {
            const auto* t=f.get_unit_type(b.type);add(b.name,OptionKind::train,unsigned(b.type),false,f.unit_can_build(u,t) && f.has_available_resources_for(0,t) && f.has_available_supply_for(0,t),t->mineral_cost,t->gas_cost);
        }
        });catalogue::buildings([&](const terran::Product& b){if(b.parent==u->unit_type->id && page==OptionPage::primary) {
            const auto* t=f.get_unit_type(b.type);add(b.name,f.unit_race(u)==race_t::zerg?OptionKind::morph:OptionKind::addon,unsigned(b.type),false,f.unit_can_build(u,t) && f.has_available_resources_for(0,t),t->mineral_cost,t->gas_cost);
        }
        });catalogue::techs([&](const terran::Research& t){if(t.parent==u->unit_type->id) {
            const auto* type=f.get_tech_type(t.type);add(t.name,OptionKind::research,unsigned(t.type),false,f.unit_can_research(u,type,0) && f.has_available_resources_for(0,type,false),type->mineral_cost,type->gas_cost);
        }
        });catalogue::upgrades([&](const terran::Upgrade& t){if(zerg::parent(u->unit_type->id,t.parent)) {
            const auto* type=f.get_upgrade_type(t.type);char label[40];std::snprintf(label,sizeof label,"%s L%d",t.name,f.player_upgrade_level(0,t.type)+1);
            add(label,OptionKind::upgrade,unsigned(t.type),false,f.unit_can_upgrade(u,type,0) && f.has_available_resources_for(0,type,false),f.upgrade_mineral_cost(0,type),f.upgrade_gas_cost(0,type));
        }
        });if(page==OptionPage::secondary) {
            if(u->unit_type->id==UnitTypes::Terran_Command_Center || u->unit_type->id==UnitTypes::Terran_Barracks || u->unit_type->id==UnitTypes::Terran_Factory || u->unit_type->id==UnitTypes::Terran_Starport || u->unit_type->id==UnitTypes::Terran_Science_Facility || u->unit_type->id==UnitTypes::Terran_Engineering_Bay)
                add(f.u_flying(u)?"Land at cursor":"Lift off",f.u_flying(u)?OptionKind::land:OptionKind::liftoff,0,f.u_flying(u),f.u_completed(u));
            if(f.ut_building(u) && f.unit_is_factory(u))add("Set Rally Point",OptionKind::order,unsigned(Orders::RallyPointTile),true,f.u_completed(u));
            if(f.unit_provides_space(u))add("Unload all",OptionKind::unload,0,false,!f.loaded_units(u).empty());
            add("Cancel work/queue",OptionKind::cancel,0,false,true);
            if(!f.ut_building(u)){add("Attack-move",OptionKind::order,unsigned(Orders::AttackMove),true,true);add("Stop",OptionKind::order,unsigned(Orders::Stop),false,true);}
        }
        if(f.unit_is(u,UnitTypes::Zerg_Nydus_Canal))add("Build Nydus exit",OptionKind::nydus,unsigned(UnitTypes::Zerg_Nydus_Canal),true,!u->building.nydus.exit && f.u_completed(u));
        if(f.unit_is(u,UnitTypes::Protoss_Shield_Battery))add("Recharge shields",OptionKind::order,unsigned(Orders::RechargeShieldsBattery),true,f.u_completed(u) && !f.unit_is_disabled(u) && u->energy>0_fp8);
        if(u->unit_type->id==UnitTypes::Terran_Comsat_Station)add("Scanner Sweep (50 energy)",OptionKind::order,unsigned(Orders::CastScannerSweep),true,f.u_completed(u) && !f.unit_is_disabled(u) && u->energy>=fp8::integer(50));
        return n;
    }
    unsigned product_index=0;
    catalogue::units([&](const terran::Product& b){if(b.parent!=u->unit_type->id)return;
        const unsigned index=product_index++;if((page==OptionPage::primary)!=(index<9))return;
        const auto* t=f.get_unit_type(b.type);add(b.name,OptionKind::morph,unsigned(b.type),false,f.unit_can_build(u,t) && f.has_available_resources_for(0,t) && f.has_available_supply_for(0,t),t->mineral_cost,t->gas_cost);
    });
    if(f.unit_is(u,UnitTypes::Zerg_Larva))return n;
    if(f.ut_can_burrow(u))add(f.u_burrowed(u)?"Unburrow":"Burrow",OptionKind::burrow,0,false,f.unit_can_use_tech(u,f.get_tech_type(TechTypes::Burrowing)));
    auto ability=[&](const char* name,Orders order,TechTypes tech) {
        const auto* type=f.get_tech_type(tech);char label[64];if(type->energy_cost)std::snprintf(label,sizeof label,"%s (%u energy)",name,unsigned(type->energy_cost));else if(tech==TechTypes::Spider_Mines)std::snprintf(label,sizeof label,"%s (%u left)",name,unsigned(f.unit_spider_mine_count(u)));else std::snprintf(label,sizeof label,"%s",name);
        bool enabled=false;
        for(std::size_t gi=0;gi<group_size;++gi)if(const auto* caster=f.get_unit(group[gi]))if(caster->owner==0 && caster->unit_type==u->unit_type && !f.unit_dead(caster) && f.unit_can_use_tech(caster,type) && caster->energy>=fp8::integer(type->energy_cost))enabled=true;
        const auto index=n;add(label,OptionKind::order,unsigned(order),true,enabled);if(n>index)output[index].icon=unsigned(type->icon);
    };
    auto transport_options=[&](){
        const bool can_unload=!f.loaded_units(u).empty() && f.unit_can_receive_order(u,f.get_order_type(Orders::Unload),0);
        add("Load unit",OptionKind::order,unsigned(Orders::PickupTransport),true,f.unit_provides_space(u));
        add("Unload all",OptionKind::unload,0,false,can_unload);
        add("Unload at target",OptionKind::order,unsigned(Orders::MoveUnload),true,can_unload && f.u_flying(u));
    };
    switch(u->unit_type->id) {
    case UnitTypes::Zerg_Queen:case UnitTypes::Hero_Matriarch:
        ability("Parasite",Orders::CastParasite,TechTypes::Parasite);ability("Spawn Broodlings",Orders::CastSpawnBroodlings,TechTypes::Spawn_Broodlings);ability("Ensnare",Orders::CastEnsnare,TechTypes::Ensnare);ability("Infest Command Center",Orders::CastInfestation,TechTypes::Infestation);break;
    case UnitTypes::Zerg_Defiler:case UnitTypes::Hero_Unclean_One:
        ability("Dark Swarm",Orders::CastDarkSwarm,TechTypes::Dark_Swarm);ability("Plague",Orders::CastPlague,TechTypes::Plague);ability("Consume",Orders::CastConsume,TechTypes::Consume);break;
    case UnitTypes::Zerg_Overlord:case UnitTypes::Hero_Yggdrasill:transport_options();break;
    case UnitTypes::Protoss_High_Templar:
        ability("Psionic Storm",Orders::CastPsionicStorm,TechTypes::Psionic_Storm);ability("Hallucination",Orders::CastHallucination,TechTypes::Hallucination);
        add("Merge nearest Templar",OptionKind::merge,0,false,true);break;
    case UnitTypes::Hero_Tassadar:
        ability("Psionic Storm",Orders::CastPsionicStorm,TechTypes::Psionic_Storm);ability("Hallucination",Orders::CastHallucination,TechTypes::Hallucination);break;
    case UnitTypes::Hero_Infested_Kerrigan:
        ability("Psionic Storm",Orders::CastPsionicStorm,TechTypes::Psionic_Storm);ability("Ensnare",Orders::CastEnsnare,TechTypes::Ensnare);ability("Consume",Orders::CastConsume,TechTypes::Consume);
        add("Toggle Cloak",OptionKind::cloak,0,false,f.unit_can_use_tech(u,f.get_tech_type(TechTypes::Personnel_Cloaking)));break;
    case UnitTypes::Protoss_Dark_Templar:add("Merge nearest Dark Templar",OptionKind::merge,1,false,true);break;
    case UnitTypes::Protoss_Dark_Archon:
        ability("Feedback",Orders::CastFeedback,TechTypes::Feedback);ability("Mind Control",Orders::CastMindControl,TechTypes::Mind_Control);ability("Maelstrom",Orders::CastMaelstrom,TechTypes::Maelstrom);break;
    case UnitTypes::Protoss_Arbiter:case UnitTypes::Hero_Danimoth:ability("Recall",Orders::CastRecall,TechTypes::Recall);ability("Stasis Field",Orders::CastStasisField,TechTypes::Stasis_Field);break;
    case UnitTypes::Protoss_Corsair:case UnitTypes::Hero_Raszagal:ability("Disruption Web",Orders::CastDisruptionWeb,TechTypes::Disruption_Web);break;
    case UnitTypes::Protoss_Shuttle:transport_options();break;
    case UnitTypes::Terran_Marine:case UnitTypes::Hero_Jim_Raynor_Marine:case UnitTypes::Terran_Firebat:case UnitTypes::Hero_Gui_Montag:add("Stim Packs",OptionKind::stim,0,false,f.unit_can_use_tech(u,f.get_tech_type(TechTypes::Stim_Packs)));break;
    case UnitTypes::Terran_Siege_Tank_Tank_Mode:case UnitTypes::Terran_Siege_Tank_Siege_Mode:case UnitTypes::Hero_Edmund_Duke_Tank_Mode:case UnitTypes::Hero_Edmund_Duke_Siege_Mode:add("Toggle Siege Mode",OptionKind::siege,0,false,f.unit_can_use_tech(u,f.get_tech_type(TechTypes::Tank_Siege_Mode)));break;
    case UnitTypes::Terran_Vulture:case UnitTypes::Hero_Jim_Raynor_Vulture:ability("Spider Mine",Orders::PlaceMine,TechTypes::Spider_Mines);break;
    case UnitTypes::Terran_Wraith:case UnitTypes::Hero_Tom_Kazansky:add("Toggle Cloak",OptionKind::cloak,0,false,f.unit_can_use_tech(u,f.get_tech_type(TechTypes::Cloaking_Field)));break;
    case UnitTypes::Terran_Ghost:case UnitTypes::Hero_Sarah_Kerrigan:case UnitTypes::Hero_Samir_Duran:case UnitTypes::Hero_Infested_Duran:case UnitTypes::Hero_Alexei_Stukov:
        add("Toggle Cloak",OptionKind::cloak,0,false,f.unit_can_use_tech(u,f.get_tech_type(TechTypes::Personnel_Cloaking)));
        ability("Lockdown",Orders::CastLockdown,TechTypes::Lockdown);add("Nuclear Strike",OptionKind::order,unsigned(Orders::NukePaint),true,true);if(f.unit_is(u,UnitTypes::Hero_Infested_Duran))ability("Consume",Orders::CastConsume,TechTypes::Consume);break;
    case UnitTypes::Terran_Medic:ability("Heal",Orders::MedicHeal,TechTypes::Healing);ability("Restoration",Orders::CastRestoration,TechTypes::Restoration);ability("Optical Flare",Orders::CastOpticalFlare,TechTypes::Optical_Flare);break;
    case UnitTypes::Terran_SCV:add("Repair",OptionKind::order,unsigned(Orders::Repair),true,true);break;
    case UnitTypes::Terran_Science_Vessel:case UnitTypes::Hero_Magellan:ability("Defensive Matrix",Orders::CastDefensiveMatrix,TechTypes::Defensive_Matrix);ability("EMP Shockwave",Orders::CastEMPShockwave,TechTypes::EMP_Shockwave);ability("Irradiate",Orders::CastIrradiate,TechTypes::Irradiate);break;
    case UnitTypes::Terran_Battlecruiser:case UnitTypes::Hero_Hyperion:case UnitTypes::Hero_Norad_II:case UnitTypes::Hero_Gerard_DuGalle:ability("Yamato Gun",Orders::FireYamatoGun,TechTypes::Yamato_Gun);break;
    case UnitTypes::Terran_Dropship:transport_options();break;
    default:break;
    }
    if(page==OptionPage::secondary) {
        add("Attack-move",OptionKind::order,unsigned(Orders::AttackMove),true,true);
        add("Hold position",OptionKind::order,unsigned(Orders::HoldPosition),false,true);
        add("Stop",OptionKind::order,unsigned(Orders::Stop),false,true);
    }
    return n;
}
bool Engine::perform(unsigned code,int x,int y) {
    ++view_revision_;
    savegame::Writer::Guard record(impl_->journal,{frame(),savegame::perform,int(code),x,y});
    auto fail=[&](const char* m){impl_->command_message=m;return false;};
    if(!ready())return fail("Load a scenario first");
    if(impl_->ai.enabled(0) || impl_->battle.enabled())return fail("Observer: AI controls both armies");
    const auto kind=static_cast<OptionKind>(code>>16);const unsigned id=code&65535;
    struct SelectionRestore{Engine* self;Impl* p;Impl::Selection saved;bool restore=false;~SelectionRestore(){if(restore){p->selected=saved;++self->view_revision_;}}} selection{this,impl_.get(),impl_->selected,false};
    if(impl_->selected.size()>1 && (kind==OptionKind::merge || kind==OptionKind::morph || kind==OptionKind::train || kind==OptionKind::stim || kind==OptionKind::siege || kind==OptionKind::cloak || kind==OptionKind::order || kind==OptionKind::unload || kind==OptionKind::burrow)){
        const auto& pf=impl_->player->funcs();
        unit_id_32 chosen{};for(auto uid:selection.saved){const auto* candidate=pf.get_unit(uid);if(!candidate || pf.unit_dead(candidate) || (impl_->fog && !player_sees(pf,candidate)))continue;MenuOption rows[32];unsigned count=impl_->options_for(candidate,&uid,1,OptionPage::primary,rows,32);for(unsigned i=0;i<count;++i)if(rows[i].code==code && rows[i].enabled){chosen=uid;break;}if(chosen.raw_value)break;}
        if(chosen.raw_value && !impl_->selected.empty() && impl_->selected.front().raw_value!=chosen.raw_value){auto it=std::find(impl_->selected.begin(),impl_->selected.end(),chosen);std::rotate(impl_->selected.begin(),it,it+1);selection.restore=true;++view_revision_;}
    }
    auto* u=impl_->first_selected();if(!u || u->owner!=0)return fail("Select an own unit/building");
    auto& p=*impl_->player;auto& f=p.funcs();action_state state;action_functions a(p.st(),state);a.action_select(0,u);bool ok=false;
    if(kind==OptionKind::larvae) {
        if(!f.unit_is_hatchery(u))return fail("Select Hatchery / Lair / Hive");
        for(auto* larva:ptr(p.st().player_units[0]))if(f.unit_is(larva,UnitTypes::Zerg_Larva) && larva->connected_unit==u && !f.unit_dead(larva)) {impl_->selected.clear();impl_->selected.push_back(f.get_unit_id_32(larva));impl_->command_message="Larva selected: Y / L+Y morph menus";return true;}
        return fail("No available Larva");
    } else if(kind==OptionKind::morph) {
        const auto* type=f.get_unit_type(static_cast<UnitTypes>(id));bool allowed=false;
        catalogue::units([&](const terran::Product& r){if(unsigned(r.type)==id && r.parent==u->unit_type->id)allowed=true;});
        catalogue::buildings([&](const terran::Product& r){if(unsigned(r.type)==id && r.parent==u->unit_type->id)allowed=true;});
        if(!allowed || f.unit_race(u)!=race_t::zerg)return fail("Invalid Zerg morph recipe");
        if(!f.unit_can_build(u,type) || !f.has_available_resources_for(0,type) || !f.has_available_supply_for(0,type))return fail("Morph needs prerequisites, resources or supply");
        ok=f.ut_building(u)?a.action_morph_building(0,type):a.action_morph(0,type);
    } else if(kind==OptionKind::nydus){
        if(!f.unit_is_nydus(u))return fail("Select Nydus Canal");const auto place=placement_unit(unsigned(UnitTypes::Zerg_Nydus_Canal),x,y);
        if(!place.valid)return fail("Nydus exit needs free creep");ok=a.action_build(0,a.get_order_type(Orders::BuildNydusExit),u->unit_type,{size_t(place.x/32),size_t(place.y/32)});
    } else if(kind==OptionKind::build || kind==OptionKind::addon || kind==OptionKind::train) {
        const terran::Product* recipe=nullptr;
        catalogue::buildings([&](const terran::Product& r){if(unsigned(r.type)==id && r.parent==u->unit_type->id)recipe=&r;});
        if(kind==OptionKind::train) {recipe=nullptr;catalogue::units([&](const terran::Product& r){if(unsigned(r.type)==id && r.parent==u->unit_type->id)recipe=&r;});}
        if(!recipe)return fail("This unit cannot make that product");
        const auto* type=f.get_unit_type(recipe->type);
        if(!f.unit_can_build(u,type))return fail("Requires prerequisites, addon, or free queue");
        if(!f.has_available_resources_for(0,type))return fail("Not enough minerals / gas");
        if(kind==OptionKind::train) {
            if(!f.has_available_supply_for(0,type))return fail("Build more Supply Depots");
            ok=(f.unit_is_carrier(u) || f.unit_is_reaver(u))?a.action_train_fighter(0):a.action_train(0,type);
        } else if(kind==OptionKind::addon) {
            const auto pos=u->sprite->position-u->unit_type->placement_size/2+type->addon_position+type->placement_size/2;
            if(!f.can_place_building(u,0,type,pos,true,true))return fail("Addon area is blocked");
            const auto tile=(pos-type->placement_size/2)/32;
            const auto* order=a.get_order_type(Orders::PlaceAddon);
            if(!f.unit_build_order_valid(u,order,type,0))return fail("Addon cannot be started now");
            // The parent already occupies its ground footprint. Rechecking that
            // footprint via action_build rejects the SCV which just finished it.
            // Keep native addon placement/clearance and the native construction
            // order; only flying parents need action_build's relocation path.
            if(f.u_grounded_building(u)) {f.place_building(u,order,type,u->sprite->position);ok=true;}
            else ok=a.action_build(0,order,type,{size_t(tile.x),size_t(tile.y)});
        } else {
            const auto place=placement_unit(id,x,y);if(!place.valid)return fail("Invalid placement / occupied terrain");
            ok=a.action_build(0,a.get_order_type(f.unit_race(type)==race_t::protoss?Orders::PlaceProtossBuilding:f.unit_race(type)==race_t::zerg?Orders::DroneStartBuild:Orders::PlaceBuilding),type,{size_t(place.x/32),size_t(place.y/32)});
        }
    } else if(kind==OptionKind::research) {
        bool allowed=false;catalogue::techs([&](const terran::Research& t){if(unsigned(t.type)==id && t.parent==u->unit_type->id)allowed=true;});
        if(!allowed)return fail("This building cannot research that technology");
        ok=a.action_research(0,a.get_tech_type(static_cast<TechTypes>(id)));
    } else if(kind==OptionKind::upgrade) {
        bool allowed=false;catalogue::upgrades([&](const terran::Upgrade& t){if(unsigned(t.type)==id && zerg::parent(u->unit_type->id,t.parent))allowed=true;});
        if(!allowed)return fail("This building cannot perform that upgrade");
        ok=a.action_upgrade(0,a.get_upgrade_type(static_cast<UpgradeTypes>(id)));
    } else if(kind==OptionKind::merge) {
        const auto type=id?UnitTypes::Protoss_Dark_Templar:UnitTypes::Protoss_High_Templar;
        if(!f.unit_is(u,type))return fail("Select the matching Templar");
        unit_t* other=nullptr;int distance=0x7fffffff;
        for(auto* candidate:ptr(p.st().player_units[0]))if(candidate!=u && f.unit_is(candidate,type) && !f.unit_dead(candidate) && !f.us_hidden(candidate)) {
            const auto d=candidate->sprite->position-u->sprite->position;const int dd=d.x*d.x+d.y*d.y;
            if(dd<distance){distance=dd;other=candidate;}
        }
        if(!other)return fail("Requires two matching Templar");
        a.action_select(0,std::array<unit_t*,2>{{u,other}});
        ok=id?a.action_morph_dark_archon(0):a.action_morph_archon(0);
    } else if(kind==OptionKind::cancel) {
        if(f.unit_is_researching(u))ok=a.action_cancel_research(0);
        else if(f.unit_is_upgrading(u))ok=a.action_cancel_upgrade(0);
        else if(f.unit_is_building_addon(u))ok=a.action_cancel_addon(0);
        else return command(Command::cancel,x,y);
    } else if(kind==OptionKind::liftoff)ok=a.action_liftoff(0,u->sprite->position);
    else if(kind==OptionKind::land) {
        const auto* type=u->unit_type;const xy pos={(x-type->placement_size.x/2)/32*32+type->placement_size.x/2,(y-type->placement_size.y/2)/32*32+type->placement_size.y/2};
        if(!f.u_flying(u) || !f.can_place_building(u,0,type,pos,true,true))return fail("Cannot land here");
        f.issue_order(u,false,a.get_order_type(Orders::BuildingLand),{pos});ok=true;
    } else {
        // Apply immediate abilities to each native single-unit selection. Group
        // movement stays in the existing batches of twelve.
        for(auto uid:impl_->selected)if(auto* member=f.get_unit(uid)) {
            if(member->owner!=0 || f.unit_dead(member) || f.us_hidden(member))continue;
            a.action_select(0,member);
            if(kind==OptionKind::burrow)ok=(f.u_burrowed(member)?a.action_unburrow(0):a.action_burrow(0,false))||ok;
            else if(kind==OptionKind::stim)ok=a.action_stim_pack(0)||ok;
            else if(kind==OptionKind::siege)ok=(f.unit_is_sieged_tank(member)?a.action_unsiege(0,false):a.action_siege(0,false))||ok;
            else if(kind==OptionKind::cloak) {
                const auto tech=(f.unit_is_ghost(member) || f.unit_is(member,UnitTypes::Hero_Infested_Kerrigan))?TechTypes::Personnel_Cloaking:TechTypes::Cloaking_Field;
                if(!f.unit_can_use_tech(member,f.get_tech_type(tech)))continue;
                if(f.u_requires_detector(member))a.action_decloak(0);else if(member->energy>=fp8::integer(f.get_tech_type(tech)->energy_cost))a.action_cloak(0);else continue;
                ok=true; // Native action_cloak changes state but returns false.
            } else if(kind==OptionKind::unload)ok=a.action_unload_all(0,false)||ok;
            else if(kind==OptionKind::order && id<unsigned(Orders::None)) {
                const auto order=static_cast<Orders>(id);
                if(order==Orders::MoveUnload && (!f.u_flying(member) || f.loaded_units(member).empty()))continue;
                if(order==Orders::RallyPointTile || order==Orders::RallyPointUnit) {
                    if(!f.unit_is_factory(member) || !f.u_completed(member))continue;
                    auto* target=hit_unit(f,x,y,false,impl_->fog);
                    ok=a.action_order(0,a.get_order_type(target?Orders::RallyPointUnit:Orders::RallyPointTile),{x,y},target,nullptr,false)||ok;
                    continue;
                }
                if(order==Orders::Repair) {
                    if(!f.unit_is(member,UnitTypes::Terran_SCV))continue;
                    auto* target=hit_unit(f,x,y,false,impl_->fog);
                    if(!target || f.unit_race(target)!=race_t::terran || !f.ut_mechanical(target) || !f.u_completed(target) || target->hp>=target->unit_type->hitpoints || !p.st().alliances[0][target->owner])continue;
                    ok=a.action_order(0,a.get_order_type(Orders::Repair),{x,y},target,nullptr,false)||ok;
                    continue;
                }
                const bool ground=order==Orders::CastDarkSwarm || order==Orders::CastPlague || order==Orders::CastEnsnare || order==Orders::CastPsionicStorm || order==Orders::CastStasisField || order==Orders::CastRecall || order==Orders::CastMaelstrom || order==Orders::CastDisruptionWeb || order==Orders::PlaceMine || order==Orders::CastEMPShockwave || order==Orders::CastScannerSweep || order==Orders::NukePaint || order==Orders::AttackMove || order==Orders::Move || order==Orders::Patrol || order==Orders::MoveUnload;
                auto* target=ground?nullptr:hit_unit(f,x,y,false,impl_->fog);
                ok=a.action_order(0,a.get_order_type(static_cast<Orders>(id)),{x,y},target,nullptr,false)||ok;
            }
        }
    }
    if(!ok){
        if(kind==OptionKind::order && id==unsigned(Orders::Repair))return fail("Select a damaged Terran target");
        return fail("Unavailable: prerequisites, resources, energy or target");
    }
    impl_->command_message=(kind==OptionKind::order && (id==unsigned(Orders::RallyPointTile) || id==unsigned(Orders::RallyPointUnit)))?"Rally point set":
        (kind==OptionKind::order && id==unsigned(Orders::Repair))?"Repairing target":"Command accepted";
    return true;
}
bool Engine::move_selected(int x, int y) {
    ++view_revision_;
    savegame::Writer::Guard record(impl_->journal,{frame(),savegame::move,x,y});
    if (!ready() || impl_->ai.enabled(0) || impl_->battle.enabled()) return false;
    auto& player = *impl_->player;
    auto& funcs = player.funcs();
    auto* u = impl_->first_selected();
    if (!u || u->owner != 0 || funcs.unit_dead(u)) return false;
    if (x < 0 || y < 0 || x >= static_cast<int>(player.st().game->map_width) ||
        y >= static_cast<int>(player.st().game->map_height)) return false;
    action_state actions;
    action_functions commands(player.st(), actions);
    commands.action_select(0, u);
    return commands.action_order(0, commands.get_order_type(Orders::Move), {x, y}, nullptr, nullptr, false);
}
UnitView Engine::Impl::unit_view(const unit_t* u,bool is_selected) const {
        const auto& funcs=player->funcs();
        const auto* t = u->unit_type;
        unsigned cargo=0;for(auto* passenger:funcs.loaded_units(u)){(void)passenger;++cargo;}
        UnitView view ={u->sprite->position.x, u->sprite->position.y, static_cast<unsigned>(u->owner), is_selected,
                       static_cast<unsigned>(t->id), u->hp.integer_part(), t->hitpoints.integer_part(),
                       t->dimensions.from.x + t->dimensions.to.x + 1, t->dimensions.from.y + t->dimensions.to.y + 1,
                       funcs.u_completed(u), funcs.ut_worker(u), funcs.unit_is_mineral_field(u),funcs.unit_is(u,UnitTypes::Resource_Vespene_Geyser),funcs.unit_is_refinery(u),funcs.u_flying(u),cargo,t->has_shield?u->shield_points.integer_part():0,t->has_shield?int(t->shield_points):0,unsigned(funcs.unit_is_carrier(u)?funcs.unit_interceptor_count(u):funcs.unit_is_reaver(u)?funcs.unit_scarab_count(u):0),unsigned(u->order_type->id),u->energy.integer_part(),funcs.u_burrowed(u),funcs.ut_worker(u) && u->worker.powerup?unsigned(u->worker.powerup->unit_type->id):0,funcs.u_disabled(u)};
        if(is_selected){
            const auto* sprite=u->sprite->sprite_type;
            const unsigned ring=first_selection_ring+sprite->selection_circle;
            const auto& grps=player->st().global->image_grp;
            const int ring_height=ring<=last_selection_ring && grps[ring] && !grps[ring]->frames.empty()
                ?int(grps[ring]->frames[0].size.y):view.height;
            view.bar_width=std::max(19,sprite->health_bar_size);
            view.bar_y=u->sprite->position.y+sprite->selection_circle_vpos+ring_height/2+6;
            if(funcs.ut_has_energy(u))view.max_energy=funcs.unit_max_energy(u).integer_part();
            else if(funcs.u_hallucination(u) || funcs.unit_is(u,UnitTypes::Zerg_Broodling)){
                view.max_energy=funcs.default_remove_timer(u);
                view.energy=u->remove_timer;
            }
        }
        return view;
}
template<class Emit>
std::size_t Engine::Impl::visit_visible(std::size_t capacity,Emit emit) const {
    if(!loaded)return 0;
    const auto& funcs=player->funcs();
    std::array<bool,Engine::unit_capacity> marked{};
    for(auto id:selected)if(const auto* unit=funcs.get_unit(id))marked[unit->index]=true;
    std::size_t n=0;
    for(const auto* unit:ptr(player->st().visible_units)){
        if(n==capacity)break;
        if(funcs.unit_dead(unit) || funcs.ut_turret(unit) || (fog && !player_sees(funcs,unit)))continue;
        emit(n++,unit,marked[unit->index]);
    }
    return n;
}
std::size_t Engine::visible_units(UnitView* output,std::size_t capacity) const {
    return impl_->visit_visible(capacity,[&](size_t i,const unit_t* unit,bool selected){
        output[i]=impl_->unit_view(unit,selected);
    });
}
std::size_t Engine::visible_markers(UnitMarker* output,std::size_t capacity) const {
    return impl_->visit_visible(capacity,[&](size_t i,const unit_t* unit,bool selected){
        output[i]={unit->sprite->position.x,unit->sprite->position.y,unsigned(unit->owner),selected};
    });
}
std::size_t Engine::selected_units(UnitView* output,std::size_t capacity) const {
    if(!ready())return 0;
    const auto& funcs=impl_->player->funcs();
    std::size_t n=0;
    for(auto id:impl_->selected){
        if(n==capacity)break;
        const auto* unit=funcs.get_unit(id);
        if(!unit || funcs.unit_dead(unit) || funcs.us_hidden(unit) || (impl_->fog && !player_sees(funcs,unit)))continue;
        output[n++]=impl_->unit_view(unit,true);
    }
    return n;
}
std::uint32_t Engine::terrain_signature() const {
    if (!ready()) return 0;
    const auto& st = impl_->player->st();
    auto hash = terrain_hash_step(2166136261u, st.game->map_tile_width);
    hash = terrain_hash_step(hash, st.game->map_tile_height);
    hash = terrain_hash_step(hash, st.game->tileset_index);
    for (auto tile : st.tiles_mega_tile_index) hash = terrain_hash_step(hash, tile);
    return hash;
}
std::uint32_t Engine::frame() const {return ready()?impl_->player->st().current_frame:0;}
bool Engine::fog_enabled() const {return ready() && impl_->fog;}
std::uint32_t Engine::fog_revision() const {return ready()?impl_->player->st().player_vision_revision:0;}
void Engine::set_fog_enabled(bool enabled) {
    ++view_revision_;
    savegame::Writer::Guard record(impl_->journal,{frame(),savegame::fog,int(enabled)});impl_->fog=enabled;if(impl_->sound)impl_->sound->fog=enabled;if(enabled && ready())impl_->memory.update(impl_->player->funcs());}
std::size_t Engine::remembered_units(UnitView* output,std::size_t capacity)const {return fog_enabled()?impl_->memory.markers(output,capacity):0;}
FogCell Engine::fog_cell(unsigned x,unsigned y) const {
    if(!ready())return FogCell::unexplored;
    const auto& st=impl_->player->st();if(x>=st.game->map_tile_width || y>=st.game->map_tile_height)return FogCell::unexplored;
    if(!impl_->fog)return FogCell::visible;
    const auto& tile=st.tiles[y*st.game->map_tile_width+x];
    return !(tile.visible&1)?FogCell::visible:!(tile.explored&1)?FogCell::explored:FogCell::unexplored;
}
void Engine::fog_alpha_row(unsigned y,uint8_t* alpha,unsigned count) const {
    unsigned width=0;
    if(ready()){
        const auto& st=impl_->player->st();
        if(y<st.game->map_tile_height){
            width=std::min<unsigned>(count,st.game->map_tile_width);
            const auto* row=st.tiles.data()+y*st.game->map_tile_width;
            if(impl_->fog){
                for(unsigned x=0;x<width;++x)
                    alpha[x]=!(row[x].visible&1)?0:!(row[x].explored&1)?10:15;
            }else std::fill_n(alpha,width,0);
        }
    }
    std::fill(alpha+width,alpha+count,15);
}
CursorKind Engine::cursor_kind(int x,int y,bool targeting) const {
    if(!ready())return CursorKind::arrow;
    const auto* unit=hit_unit(impl_->player->funcs(),x,y,false,impl_->fog);
    if(!unit)return targeting?CursorKind::target:CursorKind::arrow;
    if(unit->owner==0)return targeting?CursorKind::target:CursorKind::own;
    if(unit->owner>0 && unit->owner<3)return targeting?CursorKind::target_enemy:CursorKind::enemy;
    return targeting?CursorKind::target_neutral:CursorKind::neutral;
}
SpriteView Engine::resource_icon(unsigned kind)const {
    if(!ready() || !impl_->icons || !impl_->icons->has_resources || kind>2)return {};
    const unsigned race=unsigned(impl_->player->st().players[0].race);
    if(race>2)return {};
    const unsigned frame=kind==0?0:kind==1?1+race:4+race;
    return {0,0,detail::resource_icon_image,frame,11,false,false,0,255};
}
SpriteView Engine::command_icon(unsigned icon,bool enabled)const {return ready() && impl_->icons?impl_->icons->view(icon,enabled):SpriteView{};}
SpriteView Engine::command_button()const {return ready() && impl_->icons?SpriteView{0,0,detail::command_button_image,0,11,false,false,0,255}:SpriteView{};}
SpriteView Engine::cursor_image(CursorKind kind,std::uint64_t elapsed_us) const {
    const auto index=unsigned(kind);if(!ready() || index>=cursor_count)return {};
    const auto& grp=impl_->cursors[index];if(grp.frames.empty())return {};
    const unsigned frame=(elapsed_us/100000)%grp.frames.size();const auto& f=grp.frames[frame];
    return {int(f.offset.x)-64,int(f.offset.y)-64,cursor_image_base+index,frame,11,false,false,0,255};
}
SpriteInfo Engine::sprite_info(unsigned image,unsigned frame) const {
    if(image==65384)return {60,56,frame<110*17};
    if(image==selection_bar_image)return {256,3,frame<6};
    if(!ready())return {};
    if(image==detail::wireframe_image)return impl_->icons && impl_->icons->has_wireframes && frame<228*6?SpriteInfo{64,64,true}:SpriteInfo{};
    if(image==group_wireframe_image)return impl_->icons && frame<228*18 &&
        frame%228<impl_->icons->group_wireframes.frames.size()?SpriteInfo{32,32,true}:SpriteInfo{};
    if(image==detail::resource_icon_image)return impl_->icons && impl_->icons->has_resources && frame<7?SpriteInfo{14,14,true}:SpriteInfo{};
    if(image==detail::command_icon_image)return impl_->icons?impl_->icons->info(frame):SpriteInfo{};
    if(image==detail::command_button_image)return impl_->icons && frame==0?SpriteInfo{48,40,true}:SpriteInfo{};
    if(image>=cursor_image_base && image<cursor_image_base+cursor_count){const auto& grp=impl_->cursors[image-cursor_image_base];if(frame>=grp.frames.size())return {};const auto& f=grp.frames[frame];return {unsigned(f.size.x),unsigned(f.size.y),true};}
    if(impl_->creep && image==detail::creep_tile_image)return frame<16?SpriteInfo{32,32,true}:SpriteInfo{};
    if(impl_->creep && image==detail::creep_edge_image){if(frame>=impl_->creep->edges.frames.size())return {};const auto& r=impl_->creep->edges.frames[frame];return {unsigned(r.size.x),unsigned(r.size.y),true};}
    if(image>=impl_->player->st().global->image_grp.size())return {};
    const auto& grp=impl_->player->st().global->image_grp[image];if(!grp || frame>=grp->frames.size())return {};
    const auto& f=grp->frames[frame];return {unsigned(f.size.x),unsigned(f.size.y),true};
}
bool Engine::terrain_ready() const { return ready() && impl_->terrain.ready; }
unsigned Engine::terrain_width() const { return impl_->terrain.width; }
unsigned Engine::terrain_height() const { return impl_->terrain.height; }
unsigned Engine::terrain_tile_count() const { return unsigned(impl_->terrain.megatiles.size()); }
const std::uint16_t* Engine::terrain_map() const { return impl_->terrain.map.data(); }
const std::uint16_t* Engine::terrain_minimap() const { return impl_->terrain.minimap.data(); }
void Engine::decode_terrain_tile_morton(unsigned unique_tile,std::uint16_t* page_data,unsigned dst_x,unsigned dst_y) const {
    static constexpr uint8_t morton8[64]={
        0,1,4,5,16,17,20,21, 2,3,6,7,18,19,22,23,
        8,9,12,13,24,25,28,29, 10,11,14,15,26,27,30,31,
        32,33,36,37,48,49,52,53, 34,35,38,39,50,51,54,55,
        40,41,44,45,56,57,60,61, 42,43,46,47,58,59,62,63
    };
    static constexpr uint8_t morton8_flip[64]={
        21,20,17,16,5,4,1,0, 23,22,19,18,7,6,3,2,
        29,28,25,24,13,12,9,8, 31,30,27,26,15,14,11,10,
        53,52,49,48,37,36,33,32, 55,54,51,50,39,38,35,34,
        61,60,57,56,45,44,41,40, 63,62,59,58,47,46,43,42
    };
    const auto& tb=impl_->terrain;
    const auto& mega=tb.megatiles[unique_tile];
    const uint16_t* pal=impl_->palette.data();
    const uint8_t* minis=tb.minitiles.data();
    const unsigned bx0=dst_x>>3,by0=dst_y>>3;
    for(unsigned sub=0;sub<16;++sub){
        const unsigned ref=mega[sub];
        const uint8_t* src=minis+size_t(ref>>1)*64;
        const uint8_t* lut=(ref&1)?morton8_flip:morton8;
        uint16_t* dst=page_data+((by0+(sub>>2))*64+(bx0+(sub&3)))*64;
        for(unsigned k=0;k<64;++k)dst[lut[k]]=pal[src[k]];
    }
}
bool Engine::sprite_pixels(unsigned image,unsigned frame,unsigned owner,uint16_t* out,std::size_t capacity) const {
    if(image==65384){
        constexpr unsigned portraits=110,pixels=60*56;
        if(capacity<pixels || frame>=portraits*17)return false;
        const unsigned pid=frame%portraits,sub=frame/portraits;
        if(impl_->cached_portrait_id_!=pid){
            const auto directory=impl_->initial_root+(impl_->initial_root.empty() || impl_->initial_root.back()!='/'?"/":"")+"portraits/";
            const auto base=directory+std::to_string(pid);
            impl_->cached_portrait_id_=~0u;impl_->cached_portrait_anim_=false;
            try{
                if(FILE* f=std::fopen((base+"-anim.bin").c_str(),"rb")){
                    impl_->cached_portrait_pixels_.resize(16*pixels);
                    if(std::fread(impl_->cached_portrait_pixels_.data(),2,16*pixels,f)==16*pixels){
                        impl_->cached_portrait_id_=pid;impl_->cached_portrait_anim_=true;
                    }
                    std::fclose(f);
                }
                if(impl_->cached_portrait_id_!=pid){
                    if(FILE* f=std::fopen((base+".bin").c_str(),"rb")){
                        impl_->cached_portrait_pixels_.resize(pixels);
                        if(std::fread(impl_->cached_portrait_pixels_.data(),2,pixels,f)==pixels){
                            impl_->cached_portrait_id_=pid;impl_->cached_portrait_anim_=false;
                        }
                        std::fclose(f);
                    }
                }
            }catch(const std::bad_alloc&){
                impl_->cached_portrait_id_=~0u;impl_->cached_portrait_anim_=false;
                std::vector<uint16_t>().swap(impl_->cached_portrait_pixels_);
                return false;
            }
            if(impl_->cached_portrait_id_!=pid){
                std::vector<uint16_t>().swap(impl_->cached_portrait_pixels_);
                return false;
            }
        }
        const unsigned slot=(impl_->cached_portrait_anim_ && sub>=1 && sub<=16)?(sub-1):0;
        if(impl_->cached_portrait_anim_ && !sub){
            // Frame 0 uses portrait still (<id>.bin) if not covered by anim frame 0;
            // anim starts at frame 1, so only sub >= 1 reads anim.bin directly.
            const auto directory=impl_->initial_root+(impl_->initial_root.empty() || impl_->initial_root.back()!='/'?"/":"")+"portraits/";
            FILE* f=std::fopen((directory+std::to_string(pid)+".bin").c_str(),"rb");
            if(f){const bool ok=std::fread(out,2,pixels,f)==pixels;std::fclose(f);if(ok)return true;}
        }
        std::memcpy(out,impl_->cached_portrait_pixels_.data()+size_t(slot)*pixels,pixels*sizeof(uint16_t));
        return true;
    }

    const auto info=sprite_info(image,frame);if(!info.valid || info.width>512 || info.height>512 || size_t(info.width)*info.height>capacity)return false;
    if(image==selection_bar_image){
        constexpr unsigned colors[][3]={{73,79,84},{65,214,61},{229,189,55},{226,49,42},{65,130,245},{223,156,64}};
        for(unsigned y=0;y<info.height;++y)for(unsigned x=0;x<info.width;++x){
            const unsigned gain=x%3==2?27:y==0?120:y==1?100:63;
            const auto& c=colors[frame];
            out[y*info.width+x]=uint16_t((std::min(255u,c[0]*gain/100)>>3)<<11 |
                (std::min(255u,c[1]*gain/100)>>3)<<6 | (std::min(255u,c[2]*gain/100)>>3)<<1 | 1);
        }
        return true;
    }
    if(image==detail::wireframe_image)return impl_->icons && impl_->icons->wire_pixels(frame,out,capacity);
    if(image==group_wireframe_image)return impl_->icons && impl_->icons->wire_pixels(frame,out,capacity,true);
    if(image==detail::resource_icon_image){std::copy(impl_->icons->resources[frame].begin(),impl_->icons->resources[frame].end(),out);return true;}
    if(image==detail::command_icon_image)return impl_->icons && impl_->icons->pixels(frame,owner==0,out,capacity);
    if(image==detail::command_button_image){std::copy(impl_->icons->button.begin(),impl_->icons->button.end(),out);return true;}
    if(image==detail::creep_tile_image){std::copy(impl_->creep->tiles[frame].begin(),impl_->creep->tiles[frame].end(),out);return true;}
    const bool cursor=image>=cursor_image_base && image<cursor_image_base+cursor_count;
    const auto& st=impl_->player->st();const auto& source=cursor?impl_->cursors[image-cursor_image_base].frames[frame]:image==detail::creep_edge_image?impl_->creep->edges.frames[frame]:st.global->image_grp[image]->frames[frame];
    std::fill_n(out,size_t(info.width)*info.height,0);
    const bool edge=image==detail::creep_edge_image;
    const bool ordinary=!edge && !cursor;
    const auto& type=st.global->image_types.vec[ordinary?image:0];
    const uint16_t* colors=(edge || cursor)?impl_->palette.data():impl_->team_palette[owner<3?owner:3].data();
    const bool ring=image>=first_selection_ring && image<=last_selection_ring;
    const auto color=[&](unsigned index){
        if(ring && index<8)return uint16_t(owner==0?0x3611:owner==11?0xe681:0xd2c5);
        return colors[index];
    };
    if(ordinary && type.modifier==9 && type.color_shift!=5 && type.color_shift>=1 && type.color_shift<=7)colors=impl_->lights[type.color_shift-1].data();
    for(unsigned y=0;y<info.height;++y) {
        const auto* p=source.data_container.data()+source.line_data_offset[y];unsigned x=0;
        while(x<info.width) {
            unsigned token=*p++,n=token&127;if(token&128){x+=n;continue;}
            if(token&64){n=std::min(token&63,info.width-x);const auto c=color(*p++);std::fill_n(out+y*info.width+x,n,c);x+=n;}
            else {const unsigned end=x+std::min(n,info.width-x);while(x<end)out[y*info.width+x++]=color(*p++);}
        }
    }
    // Shadow GRP indices are a coverage mask, not palette colors. Baking
    // black into the cached mask also keeps it independent of GPU tint state.
    if(ordinary && !ring && type.modifier==10)for(size_t i=0;i<size_t(info.width)*info.height;++i)if(out[i]&1)out[i]=1;
    return true;
}
bool Engine::sprite_pixels_morton(unsigned image,unsigned frame,unsigned owner,std::uint16_t* page_data,unsigned dst_x,unsigned dst_y) const {
    static constexpr uint8_t mx[8]={0,1,4,5,16,17,20,21};
    static constexpr uint8_t my[8]={0,2,8,10,32,34,40,42};
    const auto info=sprite_info(image,frame);
    if(!info.valid || info.width>512 || info.height>512 || dst_x+info.width>512 || dst_y+info.height>512)return false;
    const unsigned tile_x0=dst_x>>3;
    const bool aligned=(dst_x&7)==0;
    auto write_linear=[&](const uint16_t* src){
        if(aligned){
            for(unsigned y=0;y<info.height;++y){
                const unsigned py=dst_y+y;
                uint16_t* const row=page_data+((py>>3)*64+tile_x0)*64+my[py&7];
                const uint16_t* const srow=src+size_t(y)*info.width;
                for(unsigned x=0;x<info.width;++x)row[(x>>3)*64+mx[x&7]]=srow[x];
            }
        }else{
            for(unsigned y=0;y<info.height;++y){
                const unsigned py=dst_y+y;
                uint16_t* const row=page_data+((py>>3)*64)*64+my[py&7];
                const uint16_t* const srow=src+size_t(y)*info.width;
                for(unsigned x=0;x<info.width;++x){
                    const unsigned px=dst_x+x;
                    row[(px>>3)*64+mx[px&7]]=srow[x];
                }
            }
        }
    };
    if(image==65384 || image==selection_bar_image || image==detail::wireframe_image || image==group_wireframe_image ||
       image==detail::resource_icon_image || image==detail::command_icon_image || image==detail::command_button_image ||
       image==detail::creep_tile_image){
        std::array<uint16_t,256*64> linear;
        if(size_t(info.width)*info.height<=linear.size()){
            if(!sprite_pixels(image,frame,owner,linear.data(),linear.size()))return false;
            write_linear(linear.data());
            return true;
        }
        std::vector<uint16_t> big(size_t(info.width)*info.height);
        if(!sprite_pixels(image,frame,owner,big.data(),big.size()))return false;
        write_linear(big.data());
        return true;
    }
    const bool cursor=image>=cursor_image_base && image<cursor_image_base+cursor_count;
    const auto& st=impl_->player->st();
    const auto& source=cursor?impl_->cursors[image-cursor_image_base].frames[frame]:image==detail::creep_edge_image?impl_->creep->edges.frames[frame]:st.global->image_grp[image]->frames[frame];
    const bool edge=image==detail::creep_edge_image;
    const bool ordinary=!edge && !cursor;
    const auto& type=st.global->image_types.vec[ordinary?image:0];
    const uint16_t* colors=(edge || cursor)?impl_->palette.data():impl_->team_palette[owner<3?owner:3].data();
    const bool ring=image>=first_selection_ring && image<=last_selection_ring;
    const bool shadow=ordinary && !ring && type.modifier==10;
    if(ordinary && type.modifier==9 && type.color_shift!=5 && type.color_shift>=1 && type.color_shift<=7)colors=impl_->lights[type.color_shift-1].data();
    auto color=[&](unsigned index)->uint16_t{
        uint16_t c=(ring && index<8)?uint16_t(owner==0?0x3611:owner==11?0xe681:0xd2c5):colors[index];
        return shadow?((c&1)?uint16_t(1):uint16_t(0)):c;
    };
    for(unsigned y=0;y<info.height;++y){
        const unsigned py=dst_y+y;
        uint16_t* const row=page_data+((py>>3)*64+(aligned?tile_x0:0))*64+my[py&7];
        const auto* p=source.data_container.data()+source.line_data_offset[y];
        unsigned x=0;
        if(aligned){
            while(x<info.width){
                unsigned token=*p++,n=token&127;
                if(token&128){
                    const unsigned end=x+std::min(n,info.width-x);
                    while(x<end){row[(x>>3)*64+mx[x&7]]=0;++x;}
                    continue;
                }
                if(token&64){
                    const unsigned end=x+std::min(token&63,info.width-x);
                    const uint16_t c=color(*p++);
                    while(x<end){row[(x>>3)*64+mx[x&7]]=c;++x;}
                }else{
                    const unsigned end=x+std::min(n,info.width-x);
                    while(x<end){row[(x>>3)*64+mx[x&7]]=color(*p++);++x;}
                }
            }
            while(x<info.width){row[(x>>3)*64+mx[x&7]]=0;++x;}
        }else{
            while(x<info.width){
                unsigned token=*p++,n=token&127;
                if(token&128){
                    const unsigned end=x+std::min(n,info.width-x);
                    while(x<end){const unsigned px=dst_x+x++;row[(px>>3)*64+mx[px&7]]=0;}
                    continue;
                }
                if(token&64){
                    const unsigned end=x+std::min(token&63,info.width-x);
                    const uint16_t c=color(*p++);
                    while(x<end){const unsigned px=dst_x+x++;row[(px>>3)*64+mx[px&7]]=c;}
                }else{
                    const unsigned end=x+std::min(n,info.width-x);
                    while(x<end){const unsigned px=dst_x+x++;row[(px>>3)*64+mx[px&7]]=color(*p++);}
                }
            }
            while(x<info.width){const unsigned px=dst_x+x++;row[(px>>3)*64+mx[px&7]]=0;}
        }
    }
    return true;
}
std::size_t Engine::image_types(unsigned* output,std::size_t capacity) const {
    if(!ready()) return 0;
    bool seen[1024]{};
    std::size_t n=0;
    for(const auto& line:impl_->player->st().sprites_on_tile_line) for(const auto& sprite:line)
        for(const auto& img:sprite.images) {
            if(img.modifier<0 || (img.modifier>7 && img.modifier!=9 && img.modifier!=10 && img.modifier!=12)) continue;
            const unsigned id=static_cast<unsigned>(img.image_type->id);
            if(id>=1024 || seen[id]) continue;
            seen[id]=true;
            if(n<capacity) output[n++]=id;
        }
    return n;
}
std::size_t Engine::visible_images(SpriteView* output, std::size_t capacity, int cx, int cy,bool selection_rings,int view_w,int view_h) const {
    if (!ready()) return 0;
    const auto& st = impl_->player->st();
    const auto& funcs = impl_->player->funcs();
    std::size_t n = 0;
    if(impl_->creep){
        const int w=st.game->map_tile_width,h=st.game->map_tile_height;
        const xy dirs[]={{1,1},{0,1},{-1,1},{1,0},{-1,0},{1,-1},{0,-1},{-1,-1}};
        auto has=[&](int x,int y){return x>=0 && y>=0 && x<w && y<h && (impl_->fog?impl_->memory.creep(x,y):(st.tiles[x+y*w].flags&tile_t::flag_has_creep));};
        for(int y=std::max(0,cy/32);y<std::min(h,(cy+view_h+31)/32);++y)for(int x=std::max(0,cx/32);x<std::min(w,(cx+view_w+31)/32);++x){
            if(n==capacity || (impl_->fog && fog_cell(x,y)==FogCell::unexplored))continue;
            if(has(x,y))output[n++]={x*32,y*32,detail::creep_tile_image,detail::creep_variant(x,y),11,false,false,0,255};
            else{unsigned mask=0;for(unsigned d=0;d<8;++d)if(has(x+dirs[d].x,y+dirs[d].y))mask|=1<<d;
                const unsigned frame=impl_->creep->edge_frames[mask];if(frame && frame<=impl_->creep->edges.frames.size()){const auto& r=impl_->creep->edges.frames[frame-1];output[n++]={x*32+int(r.offset.x),y*32+int(r.offset.y),detail::creep_edge_image,frame-1,11,false,false,0,255};}
            }
        }
    }
    if(selection_rings)for(auto id:impl_->selected){
        const auto* unit=funcs.get_unit(id);
        if(!unit || funcs.unit_dead(unit) || funcs.us_hidden(unit) || !unit->sprite ||
           (impl_->fog && !player_sees(funcs,unit)))continue;
        const auto& sprite=*unit->sprite;
        const unsigned image=first_selection_ring+sprite.sprite_type->selection_circle;
        if(image>last_selection_ring || !sprite_info(image,0).valid || n==capacity)continue;
        const auto& grp=*st.global->image_grp[image];
        const auto& frame=grp.frames[0];
        const int x=sprite.position.x+int(frame.offset.x)-int(grp.width/2);
        const int y=sprite.position.y+sprite.sprite_type->selection_circle_vpos+int(frame.offset.y)-int(grp.height/2);
        if(x>=cx+view_w || y>=cy+view_h || x+int(frame.size.x)<=cx || y+int(frame.size.y)<=cy)continue;
        output[n++]={x,y,image,0,unit->owner==0?0u:unit->owner==11?11u:1u,false,false,1,255};
    }
    // Detection is per unit; visual effects use the native sprite visibility.
    // The fixed native sprite pool bounds this scratch without frame allocation.
    bool undetected[2500];
    if(impl_->fog)std::fill_n(undetected,2500,false);
    if(impl_->fog)for(const auto* unit:ptr(st.visible_units))if(!player_sees(impl_->player->funcs(),unit)){
        if(unit->sprite->index<2500)undetected[unit->sprite->index]=true;
        if(unit->subunit && unit->subunit->sprite->index<2500)undetected[unit->subunit->sprite->index]=true;
    }
    // Keep the native row order for equal depths and capacity truncation.
    // Frozen shadows use absolute map Y, so their displacement is tracked
    // separately from ordinary iscript offsets.
    const auto& offsets=st.sprite_render_offsets;
    int top=impl_->sprite_frame_top+offsets.offset_min;
    int bottom=impl_->sprite_frame_bottom+offsets.offset_max;
    if(offsets.frozen_min<=offsets.frozen_max){
        top=std::min(top,offsets.frozen_min);
        bottom=std::max(bottom,offsets.frozen_max+impl_->sprite_frame_height);
    }
    const auto first=funcs.get_sprite_tile_line_index(cy-bottom+1);
    const auto last=funcs.get_sprite_tile_line_index(cy+view_h-top-1);
    for(auto row=first;row<=last;++row)for(const auto& sprite:st.sprites_on_tile_line[row]){
        if (sprite.flags & sprite_t::flag_hidden) continue;
        if(impl_->fog && (!(sprite.visibility_flags&1) || (sprite.index<2500 && undetected[sprite.index])))continue;
        unsigned layer = 0;
        for (const auto& img : reverse(sprite.images)) {
            if((img.flags & image_t::flag_hidden) && !(img.modifier>=2 && img.modifier<=7) && !(sprite.flags&sprite_t::flag_burrowed))continue;
            // Keep unsupported distortion effects out of the color pipeline.
            // Fire/glow tables use an additive RGB approximation; trans50
            // images retain source/team colors and blend at half opacity.
            if(img.modifier<0 || (img.modifier>7 && img.modifier!=9 && img.modifier!=10 && img.modifier!=12))continue;
            const auto p = funcs.get_image_map_position(&img);
            const auto& frame = img.grp->frames.at(img.frame_index);
            if (p.x >= cx + view_w || p.y >= cy + view_h || p.x + static_cast<int>(frame.size.x) <= cx ||
                p.y + static_cast<int>(frame.size.y) <= cy) continue;
            if (n == capacity) continue;
            // The Templar afterimage is a separate native iscript sprite,
            // not an extra selectable unit. Preserve its native frames and
            // positions, but soften it instead of drawing a second solid body.
            const bool trail=img.image_type->id==ImageTypes::IMAGEID_High_Templar_Glow;
            const bool glow=img.modifier==9 && img.image_type->color_shift!=5;
            output[n++] = {p.x, p.y, static_cast<unsigned>(img.image_type->id), static_cast<unsigned>(img.frame_index),
                           static_cast<unsigned>(sprite.owner), (img.flags & image_t::flag_horizontally_flipped) != 0,
                           img.modifier == 10,
                           ((static_cast<std::uint64_t>(sprite.elevation_level) * 8192 + sprite.position.y) * 4096 + sprite.index) * 64 + layer++,
                           ((img.modifier>=2 && img.modifier<=7) || (sprite.flags&sprite_t::flag_burrowed))?112u:img.modifier==12?96u:trail?128u:img.modifier==9?(glow?255u:128u):255u,glow};
        }
    }
    // The native pickup removes the artefact unit from the visible/finder
    // lists. Its logical pointer still drives original Bring/rescue triggers,
    // but no attached image was being drawn: the SCV appeared empty-handed.
    // Draw the original artefact image above its carrier without exposing a
    // second selectable unit, moving the hidden unit or mutating game state.
    for(const auto* carrier:ptr(st.visible_units)){
        if(!funcs.ut_worker(carrier) || funcs.unit_dead(carrier) || funcs.us_hidden(carrier) || (impl_->fog && !player_sees(funcs,carrier)))continue;
        const auto* item=carrier->worker.powerup;if(!item || !item->sprite || !funcs.is_campaign_powerup(item) || !funcs.us_hidden(item))continue;
        const auto& sprite=*carrier->sprite;const auto shift=sprite.position-item->sprite->position-xy(0,12);
        unsigned layer=32;
        for(const auto& img:reverse(item->sprite->images)){
            if(img.modifier==10 || img.modifier<0 || img.modifier>7)continue;
            const auto p=funcs.get_image_map_position(&img)+shift;const auto& frame=img.grp->frames.at(img.frame_index);
            if(p.x>=cx+view_w || p.y>=cy+view_h || p.x+int(frame.size.x)<=cx || p.y+int(frame.size.y)<=cy || n==capacity)continue;
            output[n++]={p.x,p.y,unsigned(img.image_type->id),unsigned(img.frame_index),unsigned(carrier->owner),(img.flags&image_t::flag_horizontally_flipped)!=0,false,((std::uint64_t(sprite.elevation_level)*8192+sprite.position.y)*4096+sprite.index)*64+layer++,255};
        }
    }
    if(impl_->fog && n<capacity)n+=impl_->memory.images(output+n,capacity-n,cx,cy,funcs,view_w,view_h);
    std::sort(output, output + n, [](const SpriteView& a, const SpriteView& b) { return a.order < b.order; });
    return n;
}
std::size_t state_size() { return sizeof(state); }
std::size_t unit_size() { return sizeof(unit_t); }
bool core_self_test() {
    // PKWARE DCL vector from zlib/contrib/blast/test.pk and test.txt.
    // Exercises the decoder whose uint_fast8_t promoted differently on ARM.
    uint8_t compressed[] = {0x00, 0x04, 0x82, 0x24, 0x25, 0x8f, 0x80, 0x7f};
    uint8_t output[13]{};
    try {
        data_loading::decompress(compressed, sizeof compressed, output, sizeof output);
        if (std::memcmp(output, "AIAIAIAIAIAIA", sizeof output) != 0) return false;
        uint8_t unaligned[] = {0, 0x78, 0x56, 0x34, 0x12};
        if (data_loading::value_at<uint32_t, true>(unaligned + 1) != 0x12345678) return false;
        return fp8::integer(3).raw_value == 768;
    } catch (...) { return false; }
}
#include "hud_engine.h"
#include "save_engine.h"

}

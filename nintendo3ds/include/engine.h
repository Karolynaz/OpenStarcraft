#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <array>
#include "cursor.h"
#include "skirmish.h"
#include "map_preview.h"
#include "selection_info.h"
#include "save_format.h"
#include "campaign_catalogue.h"

namespace port3ds {
enum class Scenario { empty, two_units, melee, ai_battle, versus_ai, gas_battle, terran_battle, terran_lab, protoss_battle, protoss_lab, zerg_battle, zerg_lab, protoss_ai_battle, protoss_versus_ai, zerg_ai_battle, zerg_versus_ai, terran_campaign, zerg_campaign, protoss_campaign, bw_protoss_campaign, bw_terran_campaign, bw_zerg_campaign, terran_campaign_2, zerg_campaign_2, protoss_campaign_2, terran_campaign_3, zerg_campaign_3, protoss_campaign_3, terran_campaign_4, protoss_campaign_4, zerg_campaign_4, terran_campaign_5, bw_protoss_campaign_2, terran_campaign_6, terran_campaign_7, zerg_campaign_5, zerg_campaign_6, zerg_campaign_7, zerg_campaign_8, bw_zerg_campaign_2, bw_zerg_campaign_3, bw_terran_campaign_2, bw_protoss_campaign_3, bw_terran_campaign_3, bw_protoss_campaign_4, bw_terran_campaign_4, zerg_campaign_9, protoss_campaign_5, protoss_campaign_6, protoss_campaign_7, protoss_campaign_8, protoss_campaign_9, protoss_campaign_10, terran_campaign_8, terran_campaign_9, terran_campaign_10, zerg_campaign_10, bw_terran_campaign_6, terran_boot_camp, bw_terran_campaign_7, bw_terran_campaign_8, bw_protoss_campaign_6, bw_protoss_campaign_7, bw_protoss_campaign_8, bw_protoss_campaign_5, bw_terran_campaign_5_ground_zero, bw_terran_campaign_5_birds,
    bw_zerg_campaign_5=campaign::true_colors_scenario,
    bw_zerg_campaign_4a,bw_zerg_campaign_4b,bw_zerg_campaign_4c,
    bw_zerg_campaign_4d,bw_zerg_campaign_4e,bw_zerg_campaign_4f,
    bw_zerg_campaign_6,bw_zerg_campaign_7,bw_zerg_campaign_8,
    bw_zerg_campaign_9=campaign::reckoning_scenario,
    bw_zerg_campaign_10=campaign::omega_scenario,
    bw_zerg_bonus=campaign::dark_origin_scenario };
static_assert(unsigned(Scenario::bw_zerg_campaign)==savegame::early_bw_zerg_scenario,"Preserve saved scenario identity");
inline bool arena_scenario(Scenario s) {return s>=Scenario::terran_battle && s<=Scenario::zerg_lab;}
inline unsigned scenario_race(Scenario s) {
    if(campaign::scenario(unsigned(s)))return campaign::race(unsigned(s));
    return s==Scenario::zerg_battle || s==Scenario::zerg_lab || s==Scenario::zerg_ai_battle || s==Scenario::zerg_versus_ai?0:
        s==Scenario::protoss_battle || s==Scenario::protoss_lab || s==Scenario::protoss_ai_battle || s==Scenario::protoss_versus_ai?2:1;
}
enum class FogCell : unsigned { unexplored, explored, visible };
enum class Command { context, attack, stop, train, depot, barracks, cancel, primary, refinery };
enum class SelectionKind { none, workers, command_center, barracks, other };
enum class OptionKind : unsigned { build=1, addon, train, research, upgrade, order, stim, siege, cloak, liftoff, land, unload, cancel, merge, morph, burrow, larvae, nydus };
enum class OptionPage { primary, secondary, basic, advanced };
struct MenuOption { char label[64]{}; unsigned code=0,icon=~0u; bool target=false, enabled=false; };
inline unsigned option_code(OptionKind kind,unsigned id=0) {return (unsigned(kind)<<16)|id;}
struct PlayerView {
    int minerals = 0, gas = 0, supply = 0, supply_max = 0;
    unsigned workers = 0, army = 0, buildings = 0, live = 0;
    unsigned trained = 0, built = 0, waves = 0, lost = 0;
    bool ai = false;
    unsigned scouts=0,casts=0,drop_units=0;AiDifficulty difficulty=AiDifficulty::medium;
};
struct PlacementView { int x = 0, y = 0, width = 0, height = 0; bool valid = false; };
struct SelectionSummary {
    unsigned count=0;
    bool own=false,workers_only=false,production=false;
};
struct AlertView {
    std::uint32_t frame=0;
    int x=0,y=0;
};
struct Snapshot {
    std::uint32_t frame = 0;
    unsigned units = 0;
    unsigned width = 0, height = 0;
    int minerals = 0, gas = 0, supply = 0, supply_max = 0;
    const char* selected_name = "No selection";
    int selected_hp = 0, selected_max_hp = 0;
    int selected_shields=0,selected_max_shields=0;
    unsigned queue = 0;
    unsigned selected = 0;
    int selected_energy=0,selected_max_energy=0,work_frames=0;
    bool selected_building=false,selected_larva=false,workers_only=false;
    SelectionKind selection = SelectionKind::none;
    std::array<PlayerView,3> players{};
    int winner = -1;
    bool observer = false, benchmark = false,campaign=false,scripted=false;
    unsigned alert_frame=0;int alert_x=0,alert_y=0;
    std::string objectives,transmission,next_scenario;unsigned mission_camera_serial=0;int mission_camera_x=0,mission_camera_y=0;
    unsigned battle_seconds=0,end_reason=0,score[2]{};
    bool countdown_active=false;unsigned countdown_seconds=0;
    unsigned human_race=1,units_completed=0,buildings_completed=0;
    unsigned minerals_gathered=0,gas_gathered=0;
};
struct SoundEvent { unsigned id = 0; int x = 0, y = 0; };
struct ExtraSound { unsigned id = 0; const char* pcm8 = nullptr; unsigned samples = 0; };
struct UnitMarker {int x,y;unsigned owner;bool selected;};
struct UnitView {
    int x = 0, y = 0;
    unsigned owner = 0;
    bool selected = false;
    unsigned type = 0;
    int hp = 0, max_hp = 0, width = 0, height = 0;
    bool completed = false, worker = false, mineral = false, geyser = false, refinery = false;
    bool flying=false; unsigned cargo=0;
    int shields=0,max_shields=0; unsigned fighters=0;
    unsigned order=0;int energy=0;bool burrowed=false;unsigned carried_powerup=0;bool disabled=false;
    int max_energy=0,bar_width=0,bar_y=0;
};
constexpr unsigned selection_bar_image=65385;
constexpr unsigned group_wireframe_image=65386;
struct SpriteInfo {unsigned width=0,height=0;bool valid=false;};
struct SpriteView {
    int x = 0, y = 0;
    unsigned image = 0, frame = 0, owner = 0;
    bool flipped = false, shadow = false;
    std::uint64_t order = 0;
    unsigned opacity=255;
    bool additive=false;
};
// The platform UI never includes the engine's large implementation headers.
class Engine {
public:
    static bool preview_map(const char* data_root,const char* map_path,MapPreview& output);
    static std::size_t load_wav_pcm16(const char* data_root,const char* asset_path,std::int16_t* output,std::size_t capacity);
    Engine();
    ~Engine();
    bool load(const char* data_root, const char* map_path, Scenario scenario,const MatchSetup* setup=nullptr,const std::function<void()>& progress={});
    bool write_terrain(const char* data_root,const char* output);
    bool start_recording(const char* session_path);
    bool save_game(const char* path,const SaveView& view,std::uint64_t saved_at=0);
    static bool inspect_save(const char* path,SaveInfo& info,char* error,std::size_t capacity);
    // Listing validates metadata and length. Opening still validates the payload.
    static bool inspect_save_header(const char* path,SaveInfo& info,char* error,std::size_t capacity);
    bool load_save(const char* data_root,const char* path,const char* session_path,const char* extracted_map,SaveView& view,const std::function<bool(unsigned,unsigned)>& progress={});
    bool watch_save(const char* data_root,const char* path,const char* extracted_map,const std::function<bool(unsigned,unsigned)>& progress={});
    bool replay_finished() const;
    std::uint32_t state_digest() const;
    bool surrender();
    bool tick();
    void advance_wall_time(std::uint64_t microseconds);
    unsigned abilities(MenuOption* output,unsigned capacity) const;
    void movement_options(MenuOption* output)const;
    unsigned select_area(int x,int y,int width,int height);
    SpriteView portrait()const;
    unsigned options(OptionPage page,MenuOption* output,unsigned capacity) const;
    bool perform(unsigned code,int world_x=0,int world_y=0);
    PlacementView placement_unit(unsigned type,int x,int y) const;
    std::size_t drain_sounds(SoundEvent* output, std::size_t capacity);
    std::size_t extra_sounds(ExtraSound* output, std::size_t capacity) const;
    unsigned dropped_sounds() const;
    Snapshot snapshot(bool count_units=true) const;
    AlertView latest_alert() const;
    bool rally_point(int& from_x,int& from_y,int& to_x,int& to_y) const;
    std::uint64_t view_revision() const { return view_revision_; }
    SelectionSummary selection_summary() const;
    SelectionInfo selection_info() const;
    bool cancel_selected_work(unsigned slot);
    SpriteView selection_wireframe() const;
    SpriteView unit_wireframe(unsigned type,int hp,int max_hp,int shields,bool group=false) const;
    void deselect_passengers();
    const char* error() const;
    bool ready() const;
    bool cinematic_focus(int& x,int& y)const;
    unsigned count_units(unsigned owner,unsigned type,bool completed=true) const;
    bool researched(unsigned tech) const;
    unsigned upgrade_level(unsigned upgrade) const;
    bool select(int world_x, int world_y);
    unsigned own_unit_at(int world_x,int world_y)const;
    unsigned select_similar(int world_x,int world_y,int camera_x,int camera_y,int view_w=400,int view_h=240);
    bool activate(int world_x, int world_y);
    void clear_selection();
    unsigned select_army(int camera_x, int camera_y, int view_w=400, int view_h=240);
    unsigned select_workers(int camera_x=-1,int camera_y=-1,int view_w=400,int view_h=240);
    bool store_group(unsigned slot);
    bool recall_group(unsigned slot, int* center_x = nullptr, int* center_y = nullptr);
    bool observer_focus(int& x, int& y) const;
    bool move_selected(int world_x, int world_y);
    bool command(Command command, int world_x = 0, int world_y = 0);
    const char* command_status() const;
    PlacementView placement(Command building, int world_x, int world_y) const;
    std::size_t visible_markers(UnitMarker* output,std::size_t capacity) const;
    std::size_t visible_units(UnitView* output, std::size_t capacity) const;
    static constexpr unsigned unit_capacity=1700;
    std::size_t selected_units(UnitView* output, std::size_t capacity) const;
    std::size_t visible_images(SpriteView* output, std::size_t capacity, int camera_x, int camera_y,bool selection_rings=false,int view_w=400,int view_h=240) const;
    std::size_t remembered_units(UnitView* output,std::size_t capacity) const;
    std::uint32_t frame() const;
    bool fog_enabled() const;
    std::uint32_t fog_revision() const;
    void set_fog_enabled(bool enabled);
    void fog_alpha_row(unsigned y,uint8_t* alpha,unsigned count) const;
    FogCell fog_cell(unsigned tile_x,unsigned tile_y) const;
    CursorKind cursor_kind(int world_x,int world_y,bool targeting=false) const;
    SpriteView resource_icon(unsigned kind) const;
    SpriteView command_icon(unsigned icon,bool enabled=true) const;
    SpriteView command_button() const;
    SpriteView cursor_image(CursorKind kind,std::uint64_t elapsed_us) const;
    SpriteInfo sprite_info(unsigned image,unsigned frame) const;
    bool sprite_pixels(unsigned image,unsigned frame,unsigned owner,std::uint16_t* output,std::size_t capacity) const;
    bool sprite_pixels_morton(unsigned image,unsigned frame,unsigned owner,std::uint16_t* page_data,unsigned dst_x,unsigned dst_y) const;
    std::size_t image_types(unsigned* output, std::size_t capacity) const;
    std::uint32_t terrain_signature() const;
    bool terrain_ready() const;
    unsigned terrain_width() const;
    unsigned terrain_height() const;
    unsigned terrain_tile_count() const;
    const std::uint16_t* terrain_map() const;
    const std::uint16_t* terrain_minimap() const;
    void decode_terrain_tile_morton(unsigned unique_tile,std::uint16_t* page_data,unsigned dst_x,unsigned dst_y) const;
private:
    // Advances when simulation or player actions can change HUD or map markers.
    std::uint64_t view_revision_=0;
    mutable std::uint64_t summary_revision_=0;
    mutable SelectionSummary cached_summary_;
    bool load_with_rules(const char* root,const char* path,Scenario scenario,const MatchSetup* setup,const std::function<void()>& progress,savegame::Rules rules);
    bool load_chk_with_rules(const char* root,const char* map_path,const void* chk_bytes,std::size_t chk_size,Scenario scenario,const MatchSetup* setup,const std::function<void()>& progress,savegame::Rules rules);
    void transfer_snapshot(FILE* file,bool reading,unsigned version=savegame::snapshot_version);
    bool load_journal(const char* root,const char* path,const char* session,const char* extracted,SaveView& view,const std::function<bool(unsigned,unsigned)>& progress);
    bool apply_journal_commands(savegame::Reader& reader);
    bool journal_matches(const savegame::Reader& reader) const;
    bool replay_step();
    bool simulate_frame();
    std::uint32_t state_digest(unsigned campaign_identity,bool old_ai_digest=false) const;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
bool core_self_test();
std::size_t state_size();
std::size_t unit_size();
}

#pragma once
#include <vector>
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
// context_engage (desktop only) is appended so journal values stay stable.
enum class Command { context, attack, stop, train, depot, barracks, cancel, primary, refinery, context_engage };
enum class SelectionKind { none, workers, command_center, barracks, other };
enum class OptionKind : unsigned { build=1, addon, train, research, upgrade, order, stim, siege, cloak, liftoff, land, unload, cancel, merge, morph, burrow, larvae, nydus, rally };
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
    bool own=false,workers_only=false,production=false,eggs_only=false;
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
    std::array<PlayerView,lobby_slots> players{};
    int winner = -1;
    bool observer = false, benchmark = false,campaign=false,scripted=false;
    unsigned alert_frame=0;int alert_x=0,alert_y=0;
    unsigned speaker=228,radio_serial=0,radio_frames=0;
    std::string objectives,transmission,next_scenario;unsigned mission_camera_serial=0;int mission_camera_x=0,mission_camera_y=0;
    unsigned battle_seconds=0,end_reason=0,score[2]{};
    bool countdown_active=false;unsigned countdown_seconds=0;
    unsigned human_race=1,units_completed=0,buildings_completed=0;
    unsigned minerals_gathered=0,gas_gathered=0;
};
struct SoundEvent { unsigned id = 0; int x = 0, y = 0; unsigned line=0,speaker=228,duration=0,serial=0; };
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
#ifdef OPENBW_MAC_LOBBY
    unsigned member_id=0;
    const char* member_name=nullptr;
#endif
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
struct TerrainData {
    unsigned width=0,height=0;
    std::array<std::uint16_t,256> palette{};
    std::vector<std::uint16_t> map;
    std::vector<std::array<std::uint16_t,16>> megatiles;
    std::vector<std::array<std::uint8_t,64>> minitiles;
    // Space maps: five layers of small stars behind the holes of the platform.
    // Pictures sit in 8x8 cells of a 64x128 sheet.
    struct Star {std::uint8_t layer,u,v,w,h;std::uint16_t x,y;};
    std::vector<Star> stars;std::vector<std::uint16_t> star_sheet;

    std::uint16_t pixel(unsigned tile,unsigned x,unsigned y) const {
        const auto mini=megatiles[tile][(y/8)*4+x/8];
        return palette[minitiles[mini>>1][(y&7)*8+((x&7)^((mini&1)?7:0))]];
    }
};

// Wall time accumulated by each simulation phase while profiling is enabled.
struct TickPhases {
    std::uint64_t native_us=0, scripts_us=0, ai_us=0, battle_us=0, fog_us=0;
    unsigned ticks=0;
};
class Engine {
public:
    static bool saved_map_info(const char* path,MapPreview& output);
    static bool preview_map(const char* data_root,const char* map_path,MapPreview& output,bool metadata_only=false);
    Engine();
    ~Engine();
    void unload();
    bool load(const char* data_root, const char* map_path, Scenario scenario,const MatchSetup* setup=nullptr,const std::function<void()>& progress={});
    bool load_terrain(const char* root,TerrainData& output) const;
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
    // Original single-player cheat codes (desktop client). Journaled.
    enum class Cheat : int { money=1, reveal, fast_build, invincible, upgrades, win, lose };
    bool cheat(Cheat);
    static bool parse_cheat(const char* text, Cheat& out);
    void enable_desktop_orders();
    bool tick();
    void advance_wall_time(std::uint64_t microseconds);
    // A null clock disables phase profiling (the default).
    void set_profiling_clock(std::uint64_t (*clock_us)()) { profile_clock_=clock_us; }
    TickPhases take_tick_phases() { const auto r=phases_; phases_={}; return r; }
    unsigned request_help(int x,int y);
    bool set_alliance(unsigned player, bool allied);
    unsigned abilities(MenuOption* output,unsigned capacity) const;
    void movement_options(MenuOption* output)const;
    unsigned select_area(int x,int y,int width,int height);
    // Desktop shift-click/shift-drag: add a unit (or remove it when already
    // selected) / add the own units in a rectangle to the current selection.
    unsigned focus_type(unsigned type);
    unsigned toggle_select(int world_x,int world_y);
    unsigned add_area(int x,int y,int width,int height);
    SpriteView portrait()const;
    unsigned options(OptionPage page,MenuOption* output,unsigned capacity) const;
    bool perform(unsigned code,int world_x=0,int world_y=0);
    PlacementView placement_unit(unsigned type,int x,int y) const;
    std::size_t drain_sounds(SoundEvent* output, std::size_t capacity);
    unsigned dropped_sounds() const;
    Snapshot snapshot(bool count_units=true,bool include_campaign_text=true) const;
    const std::string& campaign_objectives() const;
    std::string campaign_line(unsigned id)const;
    const std::string& campaign_transmission() const;
    AlertView latest_alert() const;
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
    unsigned select_similar(int world_x,int world_y,int camera_x,int camera_y,int width=400,int height=240);
    // engage: armed units attack-move to open ground (journaled separately
    // so older saves replay unchanged).
    bool activate(int world_x, int world_y, bool engage=false);
    void clear_selection();
    unsigned select_army(int camera_x, int camera_y,int width=400,int height=240);
    unsigned select_workers(int camera_x=-1,int camera_y=-1,int width=400,int height=240);
    // Keep the former portrait slot for older desktop replays.
#ifdef OPENBW_MAC_LOBBY
    static constexpr unsigned portrait_group=10, group_count=11;
#else
    static constexpr unsigned group_count=10;
#endif
    bool store_group(unsigned slot);
    bool recall_group(unsigned slot, int* center_x = nullptr, int* center_y = nullptr);
    bool observer_focus(int& x, int& y) const;
    bool move_selected(int world_x, int world_y);
    // queue: append to the units' orders (desktop shift+click). Recorded as
    // bit 8 of the command field; the 3DS front end never sets it.
    bool command(Command command, int world_x = 0, int world_y = 0, bool queue = false);
    // What an option is short of, for the original advisor voice/text.
    enum class Shortage { none, minerals, gas, supply };
    Shortage shortage(unsigned option_code) const;
    // Plays the race advisor's line for a shortage (when voices are on).
    Shortage advise(unsigned option_code);
    // Desktop voices: vary select/acknowledge lines and play the annoyed
    // lines when one unit is clicked repeatedly. Off on 3DS (bank size).
    void set_desktop_voices(bool enabled) { desktop_voices_=enabled; }
    // perform() codes may carry queued_option (bit 31) for shift+click.
    static constexpr unsigned queued_option = 0x80000000u;
    const char* command_status() const;
    PlacementView placement(Command building, int world_x, int world_y) const;
    std::size_t visible_markers(UnitMarker* output,std::size_t capacity) const;
    std::size_t visible_units(UnitView* output, std::size_t capacity) const;
    static constexpr unsigned unit_capacity=1700;
    std::size_t selected_units(UnitView* output, std::size_t capacity) const;
    std::size_t visible_images(SpriteView* output, std::size_t capacity, int camera_x, int camera_y,bool selection_rings=false,int width=400,int height=240) const;
    std::size_t remembered_units(UnitView* output,std::size_t capacity) const;
    std::uint32_t frame() const;
    bool fog_enabled() const;
    std::uint32_t fog_revision() const;
    void set_fog_enabled(bool enabled);
    unsigned fog_dirty_blocks(unsigned row,std::uint32_t since) const;
    void fog_alpha_row(unsigned y,uint8_t* alpha,unsigned count,unsigned start=0) const;
    FogCell fog_cell(unsigned tile_x,unsigned tile_y) const;
    CursorKind cursor_kind(int world_x,int world_y,bool targeting=false) const;
    SpriteView resource_icon(unsigned kind) const;
    SpriteView command_icon(unsigned icon,bool enabled=true) const;
    SpriteView command_button() const;
    SpriteView cursor_image(CursorKind kind,std::uint64_t elapsed_us) const;
    SpriteInfo sprite_info(unsigned image,unsigned frame) const;
    bool sprite_pixels(unsigned image,unsigned frame,unsigned owner,std::uint16_t* output,std::size_t capacity) const;
    bool sprite_atlas_pixels(unsigned image,unsigned frame,unsigned owner,std::uint16_t* out,unsigned x,unsigned y) const;
    std::size_t image_types(unsigned* output, std::size_t capacity) const;
    std::uint32_t terrain_signature() const;
    // Desktop renderer access: read-only native bwgame::state and the unit
    // indices of the current selection. On 3DS only source/tactics.cpp uses it.
#ifdef OPENBW_MAC_LOBBY
    struct CombatScore { unsigned kills=0,razed=0,unit_points=0,building_points=0; };
    CombatScore combat_score(unsigned player) const;
    unsigned action_count() const;
    bool select_member(unsigned id, bool temporary, bool record, bool hold_march=false,bool same_type=false);
    enum DesktopEdit : unsigned { append_id, remove_id, add_group, steal_group, movement_mode };
    bool desktop_edit(unsigned op,unsigned value);
    unsigned group_size(unsigned slot) const;
    struct Waypoint { int x=0,y=0; unsigned target=0; };
    struct Route { unsigned count=0; Waypoint points[8]{}; };
    struct UnitPolicy {
        unsigned id=0,repeat=0,spell=0,unload_until=0;
        Route army,workers;
    };
    enum Control { rally_path, worker_path, toggle_spell, repeat_train, swap_queue, automation, drop_one };
    bool control(unsigned op,unsigned id,int x=0,int y=0);
    // Console portrait of whoever sends a mission message.
    SpriteView speaker_portrait(unsigned type) const;
    int speaker_portrait_id(unsigned type) const;
    const UnitPolicy* policy(unsigned id)const;
    unsigned tasks(unsigned id)const;
#endif
    const void* native_state() const;
    std::size_t selected_indices(unsigned* output,std::size_t capacity) const;
private:
    // Advances when simulation or player actions can change HUD or map markers.
    std::uint64_t view_revision_=0;
    bool desktop_voices_=false;
    void play_select_voice(const void* unit);
    void desktop_announcements();
    unsigned voice_counter_=0,voice_unit_=0,voice_clicks_=0,voice_frame_=0;
    int voice_line(int first,int last){if(!desktop_voices_ || last<=first)return first;return first+int(voice_counter_++%unsigned(last-first+1));}
    std::uint64_t (*profile_clock_)()=nullptr;
    TickPhases phases_;
    mutable std::uint64_t summary_revision_=0;
    mutable SelectionSummary cached_summary_;
    bool load_with_rules(const char* root,const char* path,Scenario scenario,const MatchSetup* setup,const std::function<void()>& progress,savegame::Rules rules,const std::vector<std::uint8_t>* saved_map=nullptr);
    void prepare_portrait(unsigned id) const;
    bool decode_sprite(unsigned image,unsigned frame,unsigned owner,std::uint16_t* out,std::size_t capacity,unsigned atlas_x,unsigned atlas_y,bool atlas) const;
    void transfer_snapshot(FILE* file,bool reading,unsigned version,bool four_groups=false);
    bool load_journal(const char* root,const char* path,const char* session,const char* extracted,SaveView& view,const std::function<bool(unsigned,unsigned)>& progress);
    bool apply_journal_commands(savegame::Reader& reader);
    bool journal_matches(const savegame::Reader& reader) const;
    bool replay_step();
    bool simulate_frame();
    std::uint32_t state_digest(unsigned campaign_identity,bool old_ai_digest=false,unsigned groups=~0u) const;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
bool core_self_test();
std::size_t state_size();
std::size_t unit_size();
}

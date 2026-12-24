#include <3ds.h>
#include <citro2d.h>
#include "controls.h"
#include "engine.h"
#include "graphics.h"
#include "scheduler.h"
#include "frame_pacer.h"
#include "redraw_gate.h"
#include "input.h"
#include "ability_controls.h"
#include "command_grid.h"
#include "frontend_draw.h"
#include "pause_menu.h"
#include "result_draw.h"
#include "campaign_movie.h"
#include "save_slots.h"
#include "selection_draw.h"
#include "source_id.h"
#include "audio.h"
#include "csv_log.h"
#include <cstdio>
#include <cstring>
#include <malloc.h>
#include <sys/stat.h>

extern "C" {
u32 __ctru_heap_size = 36 * 1024 * 1024;
u32 __ctru_linear_heap_size = 8 * 1024 * 1024;
u32 __stacksize__ = 256 * 1024;
}
namespace {
constexpr const char* userdata = "sdmc:/3ds/openbw/";
const char* root = userdata;
constexpr const char* session_path="sdmc:/3ds/openbw/saves/session.ob3";
constexpr const char* restore_map="sdmc:/3ds/openbw/saves/restored-map";
bool find_save(unsigned slot,std::string& path,port3ds::SaveInfo& info,char* error,size_t size){
 path=port3ds::SaveSlots::path(userdata,slot);if(port3ds::Engine::inspect_save_header(path.c_str(),info,error,size))return true;
 char first[192];std::snprintf(first,sizeof first,"%s",error);
 path+=".bak";if(port3ds::Engine::inspect_save_header(path.c_str(),info,error,size))return true;std::snprintf(error,size,"%s",first);path.clear();return false;
}

bool restored = false;
void lifecycle(APT_HookType hook, void*) {
    if (hook == APTHOOK_ONRESTORE || hook == APTHOOK_ONWAKEUP) restored = true;
}
u64 now_us() {
    const u64 ticks = svcGetSystemTick();
    const u64 seconds=ticks/SYSCLOCK_ARM11;
    const u64 remainder=ticks-seconds*SYSCLOCK_ARM11;
    constexpr u64 reciprocal=((1000000ULL<<32)+SYSCLOCK_ARM11-1)/SYSCLOCK_ARM11;
    const u64 rounded=(remainder*reciprocal)>>32;
    return seconds*1000000+rounded-(rounded*SYSCLOCK_ARM11>remainder*1000000);
}
void load_stage(unsigned scenario,const char* stage,const char* detail="") {
    // Close each record before the next loading stage, including fatal failures.
    mkdir("sdmc:/3ds/openbw/logs",0777);
    FILE* f=std::fopen("sdmc:/3ds/openbw/logs/scenario-load.log","a");
    if(!f)return;
    const auto heap=mallinfo();
    std::fprintf(f,"%llu build=%s scenario=%u stage=%s heap_used=%d heap_free=%d linear_free=%lu %s\n",
        static_cast<unsigned long long>(osGetTime()),port3ds::source_id,scenario,stage,heap.uordblks,heap.fordblks,
        static_cast<unsigned long>(linearSpaceFree()),detail);
    std::fclose(f);
}

}

int main() {
    // Older CIA/CCI builds may include game data in RomFS.
    struct Bundle {
        bool mounted=false;
        Bundle(){if(R_SUCCEEDED(romfsInit())){if(auto* file=std::fopen("romfs:/openbw/StarDat.mpq","rb")){std::fclose(file);mounted=true;root="romfs:/openbw/";}else romfsExit();}}
        ~Bundle(){if(mounted)romfsExit();}
    } bundle;
    mkdir("sdmc:/3ds",0777);mkdir("sdmc:/3ds/openbw",0777);
    mkdir("sdmc:/3ds/openbw/campaign",0777);mkdir("sdmc:/3ds/openbw/saves",0777);
    const std::string map=std::string(root)+"maps/probe.scx",arena=std::string(root)+"maps/arena.chk";
    bool new_3ds=false;
    APT_CheckNew3DS(&new_3ds);
    bool new_3ds_speedup=true;
    osSetSpeedupEnable(new_3ds_speedup);
    // Auto keeps 60 FPS while frames fit, and paces at an even 30 FPS when
    // they do not, instead of alternating 16/33 ms presentation.
    enum class FrameRate:unsigned{automatic,sixty,thirty};
    FrameRate frame_rate=FrameRate::automatic;
    gfxInitDefault();
    if (!C3D_Init(C3D_DEFAULT_CMDBUF_SIZE)) { gfxExit(); return 1; }
    if (!C2D_Init(4096)) { C3D_Fini(); gfxExit(); return 1; }
    C2D_Prepare();
    auto* top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    auto* bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    auto text_buf = C2D_TextBufNew(4096);
    if (!top || !bottom || !text_buf) {
        if (text_buf) C2D_TextBufDelete(text_buf);
        C2D_Fini(); C3D_Fini(); gfxExit(); return 1;
    }
    port3ds::Frontend front;port3ds::BriefingArt presentation_art;port3ds::SaveSlots save_slots;
    constexpr const char* terrain_cache="sdmc:/3ds/openbw/map-terrain.bin";
    auto scan_slots=[&](){save_slots.scan(userdata,port3ds::Engine::inspect_save_header);};
    auto loading_screen=[&](int restore_percent=-1){
        // The native briefing frame is already presented. Keep its framebuffer
        // during blocking IO instead of replacing it with a thumbnail.
        if(front.briefing_loading)return;
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);C2D_TextBufClear(text_buf);
        C2D_TargetClear(top,C2D_Color32(0,0,0,255));C2D_TargetClear(bottom,C2D_Color32(0,0,0,255));
        C2D_SceneBegin(bottom);
        char message[32]="Loading";
        if(restore_percent>=0)std::snprintf(message,sizeof message,"Loading %d%%",restore_percent);
        port3ds::ui_centered(text_buf,message,{0,0,320,240},.65f,C2D_Color32(80,255,80,255));
        if(restore_percent>=0)port3ds::ui_text(text_buf,"B: Cancel",160,147,.46f,C2D_Color32(215,230,235,255),true);
        C3D_FrameEnd(0);
    };
    aptHookCookie cookie;
    aptHook(&cookie, lifecycle, nullptr);
    const bool self_test = port3ds::core_self_test();
    const Result audio = ndspInit();
    if (R_SUCCEEDED(audio)) ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    front.init(root,userdata);
    const bool assets_ready=[] {
        for(const char* name:{"StarDat.mpq","BrooDat.mpq","Patch_rt.mpq"}){
            auto* file=std::fopen((std::string(root)+name).c_str(),"rb");
            if(!file)return false;
            std::fclose(file);
        }
        return true;
    }();
    auto play_movie=[&](const char* name,unsigned scenario,bool startup,bool blizzard_logo=false){
        port3ds::CampaignMovie movie;
        if(!movie.open(std::string(root)+"campaign/movies",name,R_SUCCEEDED(audio),front.music_volume,startup)){
            load_stage(scenario,startup?"startup-movie-unavailable":"campaign-movie-unavailable",name);
            return true;
        }
        load_stage(scenario,startup?"startup-movie":"campaign-movie",name);
        C2D_Prepare();
        const auto start=now_us();
        while(aptMainLoop()){
            hidScanInput();
            if(hidKeysDown()&(KEY_A|KEY_B|KEY_START)){
                if(startup)load_stage(scenario,"startup-skipped",name);
                return false;
            }
            C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
            const bool playing=movie.update(now_us()-start);
            const auto black=C2D_Color32(0,0,0,255);
            C2D_TargetClear(top,black);C2D_SceneBegin(top);
            if(playing)movie.draw(blizzard_logo);
            C2D_TargetClear(bottom,black);C2D_SceneBegin(bottom);
            C3D_FrameEnd(0);
            if(!playing){
                if(startup)load_stage(scenario,"startup-movie-ended",name);
                return true;
            }
        }
        return false;
    };
    if(assets_ready && play_movie("blizzard-logo",0,true,true))
        play_movie(front.brood?"brood-war-opening":"starcraft-opening",0,true);
    port3ds::Engine engine;
    // Varied and annoyed voices, completion/research lines, attack warnings
    // and advisor errors (same as the desktop client).
    engine.set_desktop_voices(true);
    while(!front.quit){
    int launch_scenario=-1;port3ds::MatchSetup match_setup;
    unsigned continue_campaign=~0u,finished_episode=~0u,return_episode=~0u;
    const char* movie_name=nullptr;
    std::string launch_map,restore_path;bool return_custom=false,pending_restore=false,watching=false;port3ds::SaveInfo restore_info;
    front.play=false;

    {
        port3ds::OrbitArt orbit_art;front.transition=0;
        port3ds::UiArt art;port3ds::MenuAnimation animation;const bool art_ok=assets_ready && art.load((std::string(root)+"ui/menu.bin").c_str()) && animation.load((std::string(root)+"ui/animations.bin").c_str());
        port3ds::Audio briefing_audio,story_audio;briefing_audio.set_volume(front.music_volume,front.effects_volume);story_audio.set_volume(front.music_volume,front.effects_volume);unsigned story_music_race=~0u;unsigned spoken_mission=~0u,spoken_page=~0u,spoken_voice=~0u,spoken_serial=~0u,spoken_group=~0u;int touch_y=-1;std::string animation_path=std::string(root)+"ui/animations.bin";
        C2D_Prepare();u64 last=now_us();
        while(aptMainLoop()){
            hidScanInput();const u32 down=hidKeysDown();circlePosition stick{};hidCircleRead(&stick);
            const auto now=now_us();const float menu_dt=std::min<u64>(now-last,50000)/1000000.f;last=now;
            if(!art_ok){
                if(down&KEY_START)break;
                C3D_FrameBegin(C3D_FRAME_SYNCDRAW);C2D_TextBufClear(text_buf);
                const auto black=C2D_Color32(0,0,0,255);
                C2D_TargetClear(top,black);C2D_SceneBegin(top);
                C2D_TargetClear(bottom,black);C2D_SceneBegin(bottom);
                const auto white=C2D_Color32(255,255,255,255);
                port3ds::ui_text(text_buf,"Game files missing",160,84,.55f,white,true);
                port3ds::ui_text(text_buf,"Copy the game folder to SD:/3ds/openbw/",160,116,.40f,white,true);
                port3ds::ui_text(text_buf,"START: Exit",160,148,.40f,white,true);
                C3D_FrameEnd(0);
                continue;
            }
            front.stick(stick.dx,stick.dy,menu_dt);
            if(front.dialog==port3ds::Frontend::Dialog::story && (hidKeysHeld()&KEY_TOUCH)){touchPosition t{};hidTouchRead(&t);if(touch_y>=0)front.scroll_story(touch_y-int(t.py));touch_y=t.py;}else touch_y=-1;
            if(down&KEY_TOUCH){touchPosition t{};hidTouchRead(&t);front.x=t.px;front.y=t.py;front.hover=front.hit(t.px,t.py);front.activate(front.hover);}
            if(down&KEY_A)front.confirm();
            if((down&KEY_START) && front.rich_briefing && front.dialog==port3ds::Frontend::Dialog::briefing)front.activate(116);
            if(down&KEY_Y){
                if(front.dialog==port3ds::Frontend::Dialog::load_slots){
                    front.activate(130);
                    watching=front.load_requested_slot<5;
                }else front.replay_briefing();
            }
            if(down&KEY_B)front.back();
            if(front.dialog==port3ds::Frontend::Dialog::briefing && !front.briefing_paginated){
                if(auto measure=C2D_TextBufNew(160)){front.paginate_briefing([&](const char* line){return port3ds::ui_width(measure,line,port3ds::Frontend::briefing_font);},port3ds::Frontend::briefing_width,port3ds::Frontend::briefing_rows);C2D_TextBufDelete(measure);}
            }
            if(front.dialog==port3ds::Frontend::Dialog::story && front.story_lines.empty()){
                if(auto measure=C2D_TextBufNew(160)){front.layout_story([&](const char* line){return port3ds::ui_width(measure,line,port3ds::Frontend::story_font);},port3ds::Frontend::story_width);C2D_TextBufDelete(measure);}
            }
            const std::string wanted_animation=front.rich_briefing && front.presentation()?(front.dialog==port3ds::Frontend::Dialog::story?"":std::string(root)+"campaign/"+port3ds::campaign::missions[front.mission].key+"-animations.bin"):std::string(root)+"ui/animations.bin";
            if(animation_path!=wanted_animation){animation.clear();animation_path=wanted_animation;if(!animation_path.empty() && !animation.load(animation_path.c_str())){std::snprintf(front.error,sizeof front.error,"Install the updated briefing animation package.");front.dialog=port3ds::Frontend::Dialog::error;front.play=false;}}
            if(!presentation_art.sync(front,root)){std::snprintf(front.error,sizeof front.error,"Install the updated private campaign presentation assets.");front.dialog=port3ds::Frontend::Dialog::error;front.play=false;front.briefing_loading=false;}
            if(front.dialog==port3ds::Frontend::Dialog::story){
                const auto race=port3ds::campaign::play_race(port3ds::campaign::missions[front.mission]);
                if(story_music_race!=race){story_audio.unload();const char* prefix=race==0?"zerg":race==2?"protoss":"terran";const auto folder=std::string(root)+"audio"+(race==0?"/zerg":race==2?"/protoss":"");story_audio.load(folder.c_str(),R_SUCCEEDED(audio),prefix,nullptr,0,true);story_music_race=race;load_stage(port3ds::campaign::missions[front.mission].scenario,story_audio.stats().ready?"story-music-ready":"story-music-off",story_audio.error());last=now_us();}
                story_audio.update(nullptr,0,0,0,false);
            }else if(story_music_race!=~0u){story_audio.unload();story_music_race=~0u;}
            // Briefing audio is owned by this menu scope, and fully released
            // before the world/terrain/audio allocations of a mission begin.
            front.briefing_speaking=false;
            bool briefing_voice_active=false;
            if(front.dialog==port3ds::Frontend::Dialog::briefing && (!front.rich_briefing || front.briefing_ready()) && !front.briefing_loading){
                if(spoken_mission!=front.mission || spoken_serial!=front.briefing_serial){if(spoken_mission!=front.mission)briefing_audio.unload();spoken_mission=front.mission;spoken_serial=front.briefing_serial;spoken_page=spoken_voice=spoken_group=~0u;briefing_audio.reset();}
                const auto voice=front.briefing_sound();
                const auto group=front.briefing_page<front.briefing_groups.size()?front.briefing_groups[front.briefing_page]:front.briefing_page;
                if(voice && !briefing_audio.stats().ready && spoken_page!=front.briefing_page){
                    const auto& mission=port3ds::campaign::missions[front.mission];
                    const auto bank=std::string(root)+"campaign/"+mission.key+"-effects.bin";
                    const auto race=port3ds::campaign::play_race(mission);
                    const char* prefix=race==0?"zerg":race==2?"protoss":"terran";
                    const auto audio_root=std::string(root)+"audio"+(race==0?"/zerg":race==2?"/protoss":"");
                    briefing_audio.load(audio_root.c_str(),R_SUCCEEDED(audio),prefix,bank.c_str());last=now_us();
                    load_stage(mission.scenario,briefing_audio.stats().ready?"briefing-audio-ready":"briefing-audio-off",briefing_audio.error());
                }
                if(spoken_page!=front.briefing_page){
                    if(spoken_voice!=voice || spoken_group!=group){
                        briefing_audio.reset();port3ds::SoundEvent event{voice,0,0};
                        briefing_audio.update(&event,voice?1:0,0,0,false);spoken_voice=voice;
                    }else front.briefing_started=true; // The same spoken paragraph continues.
                }
                front.briefing_speaking=briefing_audio.playing(voice);
                briefing_voice_active=briefing_audio.active(voice);
                if(front.briefing_speaking || !briefing_voice_active)front.briefing_started=true;
                spoken_page=front.briefing_page;spoken_group=group;
            }else if(spoken_mission!=~0u){const auto stats=briefing_audio.stats();char detail[96];std::snprintf(detail,sizeof detail,"played=%u missing=%u IO=%u",stats.played,stats.missing,stats.io_errors);load_stage(port3ds::campaign::missions[spoken_mission].scenario,"briefing-audio-done",detail);briefing_audio.unload();spoken_mission=spoken_page=spoken_voice=~0u;}
            front.update_presentation(menu_dt,front.briefing_speaking,briefing_voice_active);
            if(front.quit)break;
            if(front.screen==port3ds::Frontend::Screen::custom && front.preview_dirty){front.preview_dirty=false;port3ds::Engine::preview_map(root,front.map_path().c_str(),front.preview);if(front.preview.valid)art.preview(front.preview.pixels.data());last=now_us();}
            if(down&KEY_DUP)front.direction(0);if(down&KEY_DRIGHT)front.direction(1);if(down&KEY_DDOWN)front.direction(2);if(down&KEY_DLEFT)front.direction(3);
            if(front.load){
                front.load=false;
                scan_slots();
                for(unsigned i=0;i<port3ds::SaveSlots::count;++i){
                    const auto& slot=save_slots.slots[i];
                    front.load_enabled[i]=slot.available;
                    front.slot_info[i]=slot.info;
                    if(!slot.available)continue;
                    struct stat st{};
                    stat(slot.path.c_str(),&st);
                    front.load_labels[i]=orbit::save_details(i,slot.info,st.st_mtime);
                }
                front.open_slots();
            }
            if(front.load_requested_slot<5){watching=watching || front.replay_picker;const auto slot=front.load_requested_slot;front.load_requested_slot=~0u;if(find_save(slot,restore_path,restore_info,front.error,sizeof front.error)){launch_scenario=int(restore_info.scenario);match_setup=restore_info.setup;pending_restore=true;front.dialog=port3ds::Frontend::Dialog::none;break;}watching=false;front.dialog=port3ds::Frontend::Dialog::error;}
            if(front.play){if(front.briefing_loading){
                C3D_FrameBegin(C3D_FRAME_SYNCDRAW);C2D_TextBufClear(text_buf);C2D_TargetClear(top,C2D_Color32(0,0,0,255));C2D_SceneBegin(top);port3ds::draw_campaign_top(front,presentation_art,text_buf);
                C2D_TargetClear(bottom,C2D_Color32(0,0,0,255));C2D_SceneBegin(bottom);port3ds::draw_campaign_bottom(front,presentation_art,art,text_buf,animation,unsigned(now/125000));C3D_FrameEnd(0);C3D_FrameSync();presentation_art.clear();
            }launch_scenario=int(front.scenario());match_setup=front.match(unsigned(now));launch_map=front.map_path();break;}
            C3D_FrameBegin(C3D_FRAME_SYNCDRAW);C2D_TextBufClear(text_buf);
            C2D_TargetClear(top,C2D_Color32(0,0,0,255));C2D_SceneBegin(top);C3D_DepthTest(false,GPU_ALWAYS,GPU_WRITE_COLOR);
            if(front.rich_briefing && front.presentation())port3ds::draw_campaign_top(front,presentation_art,text_buf);else port3ds::draw_frontend_top(front,art,text_buf);
            C2D_TargetClear(bottom,C2D_Color32(0,0,0,255));C2D_SceneBegin(bottom);
            if(front.rich_briefing && front.presentation())port3ds::draw_campaign_bottom(front,presentation_art,art,text_buf,animation,unsigned(now/125000));else port3ds::draw_frontend(front,orbit_art,art,animation,text_buf,unsigned(now/125000));
            C3D_FrameEnd(0);
        }
    }
    if(launch_scenario>=0) {
        port3ds::Graphics graphics;
        port3ds::Audio sound;
        sound.set_volume(front.music_volume,front.effects_volume);
        port3ds::Scheduler scheduler;
        port3ds::FramePacer frame_pacer;
        port3ds::RedrawGate redraw;
        u64 skipped_us=0;
        unsigned render_interval=1,calm_seconds=0,busy_seconds=0;
        port3ds::Controls controls;
        unsigned scenario = unsigned(launch_scenario), loaded_scenario = scenario;
        port3ds::ResultArt result_art;
        port3ds::MissionObjectivesPanel objectives_panel;
        port3ds::UiArt hud_art;
        auto hud_buf=C2D_TextBufNew(4096);
        port3ds::InputRouter input;port3ds::UnitDoubleClick double_click;
        using Menu=port3ds::PauseMenu::Page;
        auto overlay=[&](Menu p){return port3ds::PauseMenu::overlay(p);};
        float menu_x=160,menu_y=60;
        const char* notice_title="Save Game";char notice_message[192]="";
        port3ds::OptionPage option_page=port3ds::OptionPage::primary;
        port3ds::MenuOption option_rows[9]{};unsigned option_count=0;
        Menu menu=Menu::none; unsigned choice=0;
        bool result_shown=false,result_defeat=false,result_save_failed=false;
        unsigned mission_camera_serial=0;
        bool initial_load=true, auto_camera=true, attacking=false, warming=false;
        u64 camera_manual_until=0;
        bool paused = true;
        bool pending_load = false;
        bool placing = false;
        unsigned ability_page=0,catalogue_page=0;bool production_focus=false;
        bool drag_pending=false,drag_box=false;int drag_x=0,drag_y=0;
        unsigned placing_code=0, target_code=0;
        char target_help[128]{};
        auto shown_cursor=port3ds::CursorKind::arrow;u64 cursor_since=now_us();
        u64 previous = now_us(), interval = previous, next_text = 0;
        unsigned renders = 0, ticks = 0;
        double tick_sum = 0, tick_max = 0, fps = 0, tps = 0, mean = 0, worst = 0;
        double render_sum=0,wait_sum=0,collect_sum=0,sprite_sum=0,end_sum=0,gpu_sum=0;
        unsigned frames_over_33ms=0,frames_over_50ms=0;
        u64 last_present=0,terrain_read_ticks=0,gpu_wait_sum=0,fog_sum=0;
        // Always measured: frame time minus VBlank pacing waits drives Auto.
        u64 busy_sum=0;unsigned busy_frames=0,max_frame_ticks=0;
        auto reset_sample=[&](u64 start) {
            interval=start;
            renders=ticks=0;tick_sum=tick_max=0;
            render_sum=wait_sum=collect_sum=sprite_sum=end_sum=gpu_sum=0;
            frames_over_33ms=frames_over_50ms=0;
            terrain_read_ticks=gpu_wait_sum=fog_sum=0;
            busy_sum=0;busy_frames=max_frame_ticks=0;
            engine.take_tick_phases();
        };
        port3ds::CsvLog log;
        bool audio_paused_last=true;
        u64 last_log_flush_us=0;
        const char* action = "Loading player vs AI...";
        C2D_Text message{};
        port3ds::CachedHudText transmission_text,clock_text,replay_title,replay_action,replay_exit;
        C2D_Text menu_rows[9]{},resource_values[3]{};
        // 40 controlled units per side plus the map's neutral resources.
        constexpr unsigned unit_view_capacity=512;
        // Reused frame scratch stays off the 256 KiB stack during map and save loading.
        static port3ds::UnitMarker units[unit_view_capacity];
        std::size_t marker_count=0;
        u64 marker_revision=~u64(0), rows_revision=~u64(0);
        Menu rows_menu=Menu::none;
        auto rows_option_page=option_page;
        unsigned rows_page=0;
        static port3ds::UnitView selected_units[port3ds::Engine::unit_capacity];
        static port3ds::SpriteView images[2048];
        u64 image_revision=~u64(0);
        int image_x=0,image_y=0,image_width=0,image_height=0;
        std::size_t image_count=0;
        port3ds::PlacementView placement_preview{};
        u64 placement_revision=~u64(0);
        unsigned placement_type=0;
        int placement_x=0,placement_y=0;
        auto get_placement=[&](unsigned type,int x,int y){
            const auto revision=engine.view_revision();
            if(placement_revision!=revision || placement_type!=type || placement_x!=x || placement_y!=y){
                placement_preview=engine.placement_unit(type,x,y);
                placement_revision=revision;
                placement_type=type;placement_x=x;placement_y=y;
            }
            return placement_preview;
        };
        unsigned missing_images = 0;
        auto toggle_log=[&]() {
            if(log) { log.close(); engine.set_profiling_clock(nullptr); action="CSV logging closed"; return; }
            mkdir("sdmc:/3ds/openbw/logs",0777);
            log.open("sdmc:/3ds/openbw/logs/ai-audio-benchmark.csv","scenario,frame,units,fps,tps,mean_tick_us,max_tick_us,heap_bytes,linear_used,backlog,atlas_bytes,missing_images,red_workers,red_army,red_buildings,red_minerals,red_lost,blue_workers,blue_army,blue_buildings,blue_minerals,blue_lost,winner,audio_ready,sfx_played,sfx_culled,sfx_missing,sfx_voice_drops,event_drops,music_buffers,music_underruns,audio_io_errors,music_track,dsp_drops,red_gas,blue_gas,csv_flush_us,battle_seconds,red_score,blue_score,end_reason,cache_misses,cache_overflows,upload_pixels,csv_dropped,csv_errors,render_cpu_us,frame_wait_us,sprite_collect_us,sprite_draw_us,frame_end_us,gpu_us,source_id,frames_over_33ms,frames_over_50ms,simulation_us,terrain_read_us,gpu_wait_us,fog_us,native_us,scripts_us,ai_us,battle_us,fog_memory_us,max_frame_ticks,render_interval,busy_frame_us,draw_drops,cache_evictions\n");
            engine.set_profiling_clock(log?now_us:nullptr);
            reset_sample(now_us());
            last_present=0;
            action=log?"CSV logging enabled":"Cannot open ai-audio-benchmark.csv";
        };
        bool force_zoom_out=false;
        u64 pending_wall_time=0;
        while (aptMainLoop()) {
            hidScanInput();
            u32 down = hidKeysDown();
            const u32 held=hidKeysHeld();
            if (((held & (KEY_L | KEY_R)) == (KEY_L | KEY_R) && (down & KEY_SELECT)) ||
                (watching && (down & KEY_X))) {
                force_zoom_out=!force_zoom_out;
                down &= ~KEY_SELECT;
            }
            const float zoom=force_zoom_out?0.75f:1.0f-0.25f*osGet3DSliderState();
            const u64 now = now_us();
            if (restored) {
                previous=now; scheduler.reset(); restored=false;
                reset_sample(now);
                last_present=0;
            }
            const u64 elapsed = now - previous;
            if (!paused && engine.ready()) {scheduler.add(elapsed);if(!watching) pending_wall_time+=elapsed;}
            previous = now;
            const bool load_now = pending_load;
            pending_load = false;
            if(initial_load && self_test) { initial_load=false; pending_load=true;if(front.briefing_loading)continue; }
            // Present the loading message for one frame before blocking SD IO.
            if (load_now) {
                pending_wall_time=0;
                loading_screen();double_click.reset();
                result_art.clear();
                placing = false; attacking=false;drag_pending=drag_box=false;ability_page=catalogue_page=0;menu=Menu::none;result_shown=false;
                // Release resident PCM and sprite scratch before the core's
                // temporary MPQ/GRP initialization peak on original hardware.
                load_stage(scenario,"release-start");
                sound.unload();graphics.clear();hud_art.clear();
                load_stage(scenario,"core-start");
                const auto mode=static_cast<port3ds::Scenario>(scenario);
                const bool arena_mode=port3ds::arena_scenario(mode);

                loaded_scenario = scenario;
                if(scenario==unsigned(launch_scenario)){char setup_info[80];std::snprintf(setup_info,sizeof setup_info,"human=%d ai1=%d ai2=%d",match_setup.races[0],match_setup.races[1],match_setup.races[2]);load_stage(scenario,"match-setup",setup_info);}
                const bool campaign_mode=port3ds::campaign::scenario(scenario);
                const bool custom_match=scenario==unsigned(launch_scenario) && match_setup.enabled;
                const bool restoring=pending_restore;port3ds::SaveView restored_view;
                int shown_percent=-1;
                u64 last_restore_draw=0;
                auto progress=[&](unsigned done,unsigned total){
                    if(!aptMainLoop())return false;
                    hidScanInput();
                    if(hidKeysHeld()&KEY_B)return false;
                    const int percent=!watching && total?int(uint64_t(done)*100/total):0;
                    const auto time=now_us();
                    if(percent!=shown_percent && (shown_percent<0 || time-last_restore_draw>=100000 || percent==100)){
                        shown_percent=percent;
                        last_restore_draw=time;
                        loading_screen(percent);
                    }
                    return true;
                };
                mkdir("sdmc:/3ds/openbw/saves",0777);
                u64 last_load_draw=now_us();auto animate_loading=[&](){const auto t=now_us();if(t-last_load_draw>=375000){loading_screen();last_load_draw=t;}};
                auto restore=[&]{
                    return watching?engine.watch_save(root,restore_path.c_str(),restore_map,progress):
                        engine.load_save(root,restore_path.c_str(),session_path,restore_map,restored_view,progress);
                };
                bool loaded_ok=restoring?restore():
                    engine.load(root,(custom_match || campaign_mode)?launch_map.c_str():arena_mode?arena.c_str():map.c_str(),mode,scenario==unsigned(launch_scenario)?&match_setup:nullptr,animate_loading);
                if(restoring && !loaded_ok && !std::strcmp(engine.error(),"Save checksum failed or file truncated") &&
                   (restore_path.size()<4 || restore_path.substr(restore_path.size()-4)!=".bak")){
                    const auto backup=restore_path+".bak";
                    if(port3ds::Engine::inspect_save_header(backup.c_str(),restore_info,front.error,sizeof front.error)){
                        restore_path=backup;
                        scenario=loaded_scenario=unsigned(restore_info.scenario);
                        loaded_ok=restore();
                    }
                }
                paused=!loaded_ok;
                pending_restore=false;
                if(!restoring && engine.ready())engine.start_recording(session_path);
                if(restoring && !loaded_ok){std::snprintf(front.error,sizeof front.error,"%s",engine.error());front.dialog=port3ds::Frontend::Dialog::error;return_custom=true;break;}
                if(restoring)launch_map=std::string(restore_map)+(restore_info.raw_map?".chk":".scx");
                next_text=0;input=port3ds::InputRouter{};
                load_stage(scenario,engine.ready()?"core-ready":"core-failed",engine.ready()?"":engine.error());
                // Reserve the contiguous sprite scratch before segmented PCM
                // fills smaller holes left by the native core initialization.
                if(custom_match && !engine.ready()){std::snprintf(front.error,sizeof front.error,"%s",engine.error());front.dialog=port3ds::Frontend::Dialog::error;return_custom=true;break;}
                // Release before atlas allocation as well: otherwise the early
                // photo splits the contiguous block later required by ndsp.
                // The already presented objectives remain on screen during IO.
                if(engine.ready() && !hud_art.load((std::string(root)+"ui/"+port3ds::HudLayout::skin(engine.snapshot().human_race)).c_str())){
                    std::snprintf(front.error,sizeof front.error,"Missing updated race HUD assets");front.dialog=port3ds::Frontend::Dialog::error;return_custom=true;break;
                }
                bool terrain_ok=true;
                if((custom_match || campaign_mode || restoring) && engine.ready()){
                    const auto signature=engine.terrain_signature();
                    if(graphics.load(engine,root)){
                        load_stage(scenario,"terrain-ram");
                    }else if(graphics.load(terrain_cache,signature)){
                        load_stage(scenario,"terrain-cache-hit");
                    }else{
                        load_stage(scenario,"terrain-cache-start",launch_map.c_str());
                        terrain_ok=engine.write_terrain(root,terrain_cache);
                        if(terrain_ok)graphics.load(terrain_cache,signature);
                    }
                }
                else if (engine.ready()) graphics.load((std::string(root)+(arena_mode?"graphics-arena.bin":"graphics.bin")).c_str(), engine.terrain_signature());
                else graphics.clear();
                load_stage(scenario,graphics.ready()?"graphics-ready":"graphics-off",!terrain_ok?engine.error():graphics.ready()?"":graphics.error());
                if((custom_match || campaign_mode || restoring) && (!terrain_ok || !graphics.ready())){std::snprintf(front.error,sizeof front.error,"%s",terrain_ok?graphics.error():engine.error());front.dialog=port3ds::Frontend::Dialog::error;return_custom=true;break;}
                const std::string shared_effects=std::string(root)+"audio/effects-all.bin";
                std::string effect_path=shared_effects;if(campaign_mode)effect_path=(std::string(root)+"campaign/")+port3ds::campaign::missions[port3ds::campaign::index(scenario)].key+"-effects.bin";
                const unsigned next_race=engine.ready()?engine.snapshot().human_race:port3ds::scenario_race(mode);
                if(engine.ready())sound.load((std::string(root)+(next_race==0?"audio/zerg":next_race==2?"audio/protoss":"audio")).c_str(),R_SUCCEEDED(audio),next_race==0?"zerg":next_race==2?"protoss":"terran",effect_path.c_str(),engine.snapshot().width*engine.snapshot().height>128*128?2*1024*1024:4*1024*1024,false,false,campaign_mode?shared_effects.c_str():nullptr);
                // Native loading frame stays displayed until the first world frame.
                load_stage(scenario,sound.stats().ready?"audio-ready":"audio-off",sound.error());
                // Atlas descriptors keep their addresses across reloads, while
                // their GPU buffers can move. Invalidate Citro2D's texture cache.
                C2D_Prepare();
                scheduler.reset();warming=true;
                controls = port3ds::Controls{};
                controls.set_zoom(zoom);
                const auto state = engine.snapshot();
                mission_camera_serial=0;
                if (engine.ready()) {
                    controls.map_size(state.width, state.height);
                    const auto count = engine.visible_markers(units, unit_view_capacity);
                    for (std::size_t i = 0; i != count; ++i) if (units[i].owner == 0) {
                        controls.focus(units[i].x, units[i].y);
                        break;
                    }
                }
                previous=now_us();
                reset_sample(previous);
                last_present=0;
                fps = tps = mean = worst = 0;
                auto_camera=engine.snapshot().observer;
                if(restoring && !watching){controls.camera_x=restored_view.camera_x+200-200/controls.zoom();controls.camera_y=restored_view.camera_y+120-120/controls.zoom();controls.clamp_camera();controls.cursor_x=restored_view.cursor_x;controls.cursor_y=restored_view.cursor_y;auto_camera=restored_view.auto_camera;mission_camera_serial=state.mission_camera_serial;}
                camera_manual_until=0;
                action = engine.ready() ? (auto_camera ? "AI vs AI: automatic camera / START menu" : "Circle Pad cursor / A action / B cancel") : engine.error();
            }
            controls.set_zoom(zoom);
            const int view_width=controls.view_width(),view_height=controls.view_height();
            circlePosition circle{}; hidCircleRead(&circle);
            const float ui_seconds=std::min<u64>(elapsed,50000)/1000000.0f;
            if(overlay(menu)) {
                auto axis=[](int v){return std::abs(v)<=20?0.f:std::copysign(std::min(1.f,(std::abs(v)-20)/136.f),float(v));};
                menu_x=std::max(0.f,std::min(319.f,menu_x+axis(circle.dx)*190*ui_seconds));
                menu_y=std::max(0.f,std::min(239.f,menu_y-axis(circle.dy)*190*ui_seconds));
                if(std::abs(circle.dx)>20 || std::abs(circle.dy)>20){const int hit=(menu==Menu::result?port3ds::ResultScreen::hit(int(menu_x),int(menu_y),port3ds::ResultScreen::count(result_defeat,result_save_failed)):port3ds::PauseMenu::hit(int(menu_x),int(menu_y),port3ds::PauseMenu::count(menu)));if(hit>=0)choice=unsigned(hit);}
            }else controls.stick(circle.dx,circle.dy,ui_seconds);
            if(std::abs(circle.dx)>20 || std::abs(circle.dy)>20) camera_manual_until=now+8000000;
            auto command=[&](port3ds::Command c) {
                engine.command(c,controls.world_x(),controls.world_y()); action=engine.command_status();
            };
            auto menu_count=[&]() -> unsigned {return menu==Menu::catalogue?option_count:menu==Menu::result?port3ds::ResultScreen::count(result_defeat,result_save_failed):port3ds::PauseMenu::count(menu);};
            auto refresh_catalogue=[&](){
                if(rows_revision==engine.view_revision() && rows_menu==Menu::catalogue &&
                   rows_option_page==option_page && rows_page==catalogue_page)return;
                port3ds::MenuOption all[64];unsigned total=engine.options(option_page,all,64);unsigned per_page=total>9?8:9,pages=std::max(1u,(total+per_page-1)/per_page);catalogue_page%=pages;
                for(auto& row:option_rows)row={};
                option_count=0;for(unsigned i=catalogue_page*per_page;i<total && option_count<per_page;++i)option_rows[option_count++]=all[i];
                if(pages>1){auto& next=option_rows[8];next={};next.code=0xffff0004;next.enabled=true;next.icon=229;std::snprintf(next.label,sizeof next.label,"Next page");option_count=9;}
                rows_revision=engine.view_revision();rows_menu=Menu::catalogue;
                rows_option_page=option_page;rows_page=catalogue_page;
            };
            auto open_options=[&](port3ds::OptionPage page){option_page=page;catalogue_page=0;refresh_catalogue();choice=0;menu=option_count?Menu::catalogue:Menu::none;};
            auto refresh_world=[&](){
                if(rows_revision==engine.view_revision() && rows_menu==Menu::none && rows_page==ability_page)return;
                rows_revision=engine.view_revision();rows_menu=Menu::none;rows_page=ability_page;
                const auto selected=engine.selection_summary();
                for(auto& row:option_rows)row={};
                option_count=0;
                if(!selected.own)return;
                option_count=9;
                if(selected.production){
                    port3ds::MenuOption all[64],extra[32];unsigned total=engine.options(port3ds::OptionPage::primary,all,64),n=engine.options(port3ds::OptionPage::secondary,extra,32);
                    for(unsigned i=0;i<n && total<64;++i){bool duplicate=false;for(unsigned j=0;j<total;++j)duplicate|=all[j].code==extra[i].code;if(!duplicate)all[total++]=extra[i];}
                    const unsigned per=total>9?8:9,pages=std::max(1u,(total+per-1)/per);ability_page%=pages;rows_page=ability_page;option_count=0;
                    for(unsigned i=ability_page*per;i<total && option_count<per;++i)option_rows[option_count++]=all[i];
                    if(pages>1){auto& next=option_rows[8];next.code=0xffff0003;next.enabled=true;next.icon=229;std::snprintf(next.label,64,"More actions");option_count=9;}return;
                }
                engine.movement_options(option_rows);
                if(selected.workers_only){
                    option_rows[4].code=0xffff0001;option_rows[4].enabled=true;option_rows[4].icon=selected.workers_only?228:229;
                    option_rows[5].code=0xffff0002;option_rows[5].enabled=true;option_rows[5].icon=230;
                    std::snprintf(option_rows[4].label,64,"%s",selected.workers_only?"Build":"Production / actions");
                    std::snprintf(option_rows[5].label,64,"%s",selected.workers_only?"Advanced build":"Other actions");
                }else{
                    port3ds::MenuOption abilities[64];unsigned total=engine.abilities(abilities,64),per_page=total>5?4:5,pages=std::max(1u,(total+per_page-1)/per_page);ability_page%=pages;rows_page=ability_page;
                    for(unsigned i=0;i<per_page && ability_page*per_page+i<total;++i)option_rows[4+i]=abilities[ability_page*per_page+i];
                    if(pages>1){option_rows[8].code=0xffff0003;option_rows[8].enabled=true;option_rows[8].icon=229;std::snprintf(option_rows[8].label,64,"More abilities");}
                }
            };
            if(menu==Menu::catalogue)refresh_catalogue();
            bool exit_requested=false;
            auto use_option=[&](const port3ds::MenuOption& option) {
                if(option.code==0xffff0001 || option.code==0xffff0002){const bool worker=engine.selection_summary().workers_only;open_options(worker?(option.code==0xffff0001?port3ds::OptionPage::basic:port3ds::OptionPage::advanced):(option.code==0xffff0001?port3ds::OptionPage::primary:port3ds::OptionPage::secondary));return;}
                if(option.code==0xffff0003){++ability_page;refresh_world();return;}
                if(option.code==0xffff0004){++catalogue_page;refresh_catalogue();return;}
                if(!option.enabled){const auto need=engine.advise(option.code);action=need==port3ds::Engine::Shortage::minerals?"Not enough minerals":need==port3ds::Engine::Shortage::gas?"Not enough Vespene Gas":need==port3ds::Engine::Shortage::supply?"Not enough supply":"Unavailable: research, energy, resources or queue";return;}
                const auto kind=static_cast<port3ds::OptionKind>(option.code>>16);
                if(kind==port3ds::OptionKind::build) {placing=true;attacking=false;placing_code=option.code;action="A place building / B cancel";}
                else if(option.target) {attacking=true;placing=false;target_code=option.code;std::snprintf(target_help,sizeof target_help,"%.64s: A target / B cancel",option.label);action=target_help;}
                else {engine.perform(option.code,controls.world_x(),controls.world_y());action=engine.command_status();}
                menu=Menu::none;
            };
            auto activate_menu=[&]() {
                if(menu==Menu::result){
                    const auto ended=engine.snapshot();
                    if(result_save_failed && choice==0){
                        result_save_failed=!front.complete_mission(scenario,ended.next_scenario);
                        return;
                    }
                    if(result_defeat){
                        if(choice==0)continue_campaign=port3ds::campaign::index(scenario);
                        else if(choice==1)front.load=true;
                        else return_episode=port3ds::campaign::index(scenario);
                    }else if(ended.campaign && ended.winner==0){
                        movie_name=port3ds::campaign_movie_after(scenario);
                        continue_campaign=port3ds::ResultScreen::next_mission(scenario,true,ended.next_scenario);
                        if(port3ds::ResultScreen::finale(scenario))finished_episode=port3ds::campaign::index(scenario);
                        else if(continue_campaign>=port3ds::campaign::count)return_episode=port3ds::campaign::index(scenario);
                    }
                    return_custom=true;exit_requested=true;return;
                }
                if(menu==Menu::system) {
                    if(choice<2){scan_slots();menu=choice==0?Menu::save_slots:Menu::load_slots;choice=0;return;}
                    if(choice==2){menu=Menu::end_confirm;choice=1;return;}
                    if(choice==3){menu=Menu::options;choice=0;return;}
                    menu=Menu::none;return;
                } else if(menu==Menu::save_slots){
                    const auto slot=choice;port3ds::SaveView view;view.camera_x=controls.camera_x+200/controls.zoom()-200;view.camera_y=controls.camera_y+120/controls.zoom()-120;view.cursor_x=controls.cursor_x;view.cursor_y=controls.cursor_y;view.auto_camera=auto_camera;
                    notice_title="Save Game";if(engine.save_game(port3ds::SaveSlots::path(userdata,slot).c_str(),view,osGetTime()/1000-2208988800ULL))std::snprintf(notice_message,sizeof notice_message,"Game saved to slot %u.",slot+1);else std::snprintf(notice_message,sizeof notice_message,"%s",engine.error());menu=Menu::notice;choice=0;return;
                } else if(menu==Menu::load_slots){
                    if(!save_slots.slots[choice].available)return;
                    if(find_save(choice,restore_path,restore_info,notice_message,sizeof notice_message)){scenario=restore_info.scenario;launch_scenario=int(scenario);match_setup=restore_info.setup;pending_restore=pending_load=true;menu=Menu::none;}else {notice_title="Load Game";menu=Menu::notice;choice=0;}return;
                } else if(menu==Menu::notice){menu=Menu::system;choice=0;return;}
                else if(menu==Menu::end_confirm){
                    if(choice==0){
                        if(engine.snapshot().scripted && engine.surrender())menu=Menu::none;
                        else {return_custom=true;exit_requested=true;}
                    }else {menu=Menu::system;choice=2;}
                    return;
                } else if(menu==Menu::options){
                    if(choice==0){front.show_portraits=!front.show_portraits;front.save();return;}
                    if(choice==1 || choice==2){
                        auto& volume=choice==1?front.music_volume:front.effects_volume;
                        volume=volume>=100?0:std::min(100u,volume+10);
                        sound.set_volume(front.music_volume,front.effects_volume);
                        front.save();next_text=0;return;
                    }
                    if(choice==3){
                        frame_rate=frame_rate==FrameRate::automatic?FrameRate::sixty:frame_rate==FrameRate::sixty?FrameRate::thirty:FrameRate::automatic;
                        render_interval=frame_rate==FrameRate::thirty?2:1;calm_seconds=busy_seconds=0;next_text=0;return;
                    }
                    if(choice==4){
                        // Original single-player cheat codes, typed on the software keyboard.
                        SwkbdState keyboard;char code[64]={};
                        swkbdInit(&keyboard,SWKBD_TYPE_NORMAL,2,sizeof code-1);
                        swkbdSetHintText(&keyboard,"Cheat code");
                        if(swkbdInputText(&keyboard,code,sizeof code)==SWKBD_BUTTON_CONFIRM){
                            port3ds::Engine::Cheat cheat;
                            if(port3ds::Engine::parse_cheat(code,cheat)){action=engine.cheat(cheat)?"Cheat enabled":"Cheat failed";menu=Menu::none;}
                            else action="Unknown cheat code";
                        }
                        next_text=0;return;
                    }
                    if(choice==5){menu=Menu::dev;choice=0;return;}menu=Menu::system;choice=3;return;
                } else if(menu==Menu::dev) {
                    if(choice==0){menu=Menu::scenarios;choice=0;return;}
                    if(choice==1){auto_camera=!auto_camera;action=auto_camera?"Automatic camera on":"Automatic camera off";}
                    if(choice==2)toggle_log();
                    if(choice==3){pending_load=true;action="Loading scenario and graphics...";menu=Menu::none;return;}
                    if(choice==4){engine.set_fog_enabled(!engine.fog_enabled());action=engine.fog_enabled()?"Fog of war: player vision":"Fog of war: full-map observer";}
                    if(choice==5){menu=Menu::ai_tests;choice=0;return;}
                    if(choice==6 && new_3ds){
                        new_3ds_speedup=!new_3ds_speedup;
                        osSetSpeedupEnable(new_3ds_speedup);
                        next_text=0;
                    }
                    if(choice==7){menu=Menu::options;choice=5;}return;
                } else if(menu==Menu::ai_tests){
                    if(choice==port3ds::ai_observer_tests.size()){menu=Menu::dev;choice=5;return;}
                    const auto& test=port3ds::ai_observer_tests[choice];
                    scenario=test.scenario;
                    launch_scenario=int(scenario);
                    match_setup=test.match();
                    launch_map=test.map_path(front.base);
                    pending_load=true;
                } else if(menu==Menu::scenarios) {
                    if(choice==7){menu=Menu::legacy;choice=0;return;}
                    static const unsigned modes[]={10,11,8,9,6,7,4};scenario=modes[choice];launch_scenario=-1;match_setup={};pending_load=true;action="Loading scenario and graphics...";
                } else if(menu==Menu::legacy){static const unsigned modes[]={14,15,12,13,5,3,1,2};scenario=modes[choice];launch_scenario=-1;match_setup={};pending_load=true;action="Loading skirmish...";} else if(menu==Menu::catalogue) {refresh_catalogue();if(choice<option_count)use_option(option_rows[choice]);else {menu=Menu::none;action="Selection has no available commands";}return;}
                menu=Menu::none;
            };
            auto click_unit=[&](bool select_only){const int x=controls.world_x(),y=controls.world_y();
                if(double_click.tap(engine.own_unit_at(x,y),now))engine.select_similar(x,y,int(controls.camera_x),int(controls.camera_y),view_width,view_height);
                else if(select_only)engine.select(x,y);else engine.activate(x,y,true);
                action=engine.command_status();ability_page=0;choice=0;production_focus=false;
            };
            if(watching){
                if(down&KEY_B){return_custom=true;break;}
                if(down&KEY_START && !engine.replay_finished()){
                    paused=!paused;
                    scheduler.reset();
                    previous=now_us();
                }
                if(held&KEY_TOUCH){
                    touchPosition touch{};
                    hidTouchRead(&touch);
                    controls.minimap_touch(touch.px,touch.py);
                    camera_manual_until=now+8000000;
                }
            }else{
            port3ds::InputFrame frame;
            frame.a=down&KEY_A; frame.b=down&KEY_B; frame.x=down&KEY_X; frame.y=down&KEY_Y;
            if(overlay(menu)){frame.x=frame.y=false;}
            frame.start=down&KEY_START; frame.select=down&KEY_SELECT;if(result_shown)frame.select=false; frame.l=held&KEY_L; frame.r=held&KEY_R;frame.l_pressed=down&KEY_L;frame.r_pressed=down&KEY_R; if(overlay(menu))frame.r=frame.l=false; frame.time=now;
            if(down&KEY_DUP) frame.direction=0; else if(down&KEY_DRIGHT) frame.direction=1;
            else if(down&KEY_DDOWN) frame.direction=2; else if(down&KEY_DLEFT) frame.direction=3;
                        if(menu==Menu::none && !placing && !attacking && !frame.l && !frame.r && (down&KEY_A) && !engine.selection_summary().count){drag_pending=true;drag_box=false;drag_x=controls.world_x();drag_y=controls.world_y();frame.a=false;}
            if(drag_pending){frame.a=false;if(std::abs(controls.world_x()-drag_x)+std::abs(controls.world_y()-drag_y)>7)drag_box=true;if(hidKeysUp()&KEY_A){if(drag_box)engine.select_area(std::min(drag_x,controls.world_x()),std::min(drag_y,controls.world_y()),std::abs(drag_x-controls.world_x()),std::abs(drag_y-controls.world_y()));else click_unit(true);drag_pending=drag_box=false;}}
            const bool direct_production=menu==Menu::none && !placing && !attacking && engine.selection_summary().production;
            if(!direct_production)production_focus=false;
            if(std::abs(circle.dx)>20 || std::abs(circle.dy)>20)production_focus=false;
            const bool world_shortcut=direct_production && (frame.select || (frame.direction>=0 && (frame.l || frame.r)));
            const auto event=input.read(frame,!world_shortcut && (menu!=Menu::none || direct_production),!world_shortcut && (menu==Menu::catalogue || direct_production));
            using I=port3ds::InputAction;
            if(event.action!=I::none && event.action!=I::confirm){drag_pending=drag_box=false;double_click.reset();}
            const bool was_overlay=overlay(menu);
            if(direct_production && (event.action==I::hotkey || event.action==I::previous || event.action==I::next || (event.action==I::confirm && production_focus)))refresh_world();
            switch(event.action) {
            case I::system:
                if(result_shown){menu=Menu::result;choice=0;break;}
                menu=overlay(menu)?Menu::none:Menu::system;choice=0;menu_x=160;menu_y=60;break;
            case I::cancel:
                if(result_shown)break;
                if(overlay(menu)){menu=port3ds::PauseMenu::back(menu);choice=0;break;}
                if(menu!=Menu::none || placing || attacking) { menu=Menu::none;placing=false;attacking=false;action="Action cancelled"; }
                else { engine.clear_selection();action="Selection cleared"; }
                break;
            case I::army: placing=false;attacking=false;engine.select_army(controls.camera_x,controls.camera_y,view_width,view_height);action="Military units on screen selected";menu=Menu::none;break;
            case I::workers: placing=false;attacking=false;engine.select_workers(int(controls.camera_x),int(controls.camera_y),view_width,view_height);action="Workers on screen selected";menu=Menu::none;break;
            case I::all:engine.select_area(int(controls.camera_x),int(controls.camera_y),view_width,view_height);menu=Menu::none;placing=attacking=false;break;
            case I::patrol:case I::stop:case I::attack:{port3ds::MenuOption movement[4];engine.movement_options(movement);use_option(movement[event.action==I::patrol?1:event.action==I::stop?2:3]);break;}
            case I::hotkey:
                if((menu==Menu::catalogue || direct_production) && event.slot<option_count)
                    use_option(option_rows[event.slot]);
                break;
            case I::power:placing=attacking=false;refresh_world();if(event.slot<5 && option_rows[4+event.slot].label[0])use_option(option_rows[4+event.slot]);break;
            case I::confirm:
                if(direct_production && production_focus){if(choice>=option_count)choice=0;if(option_count)use_option(option_rows[choice]);}
                else if(menu!=Menu::none)activate_menu();
                else if(placing){if(engine.perform(placing_code,controls.world_x(),controls.world_y()))placing=false;action=engine.command_status();}
                else if(attacking){if(engine.perform(target_code,controls.world_x(),controls.world_y()))attacking=false;action=engine.command_status();}
                else click_unit(false);
                break;
            case I::previous:case I::next:
                if(direct_production)production_focus=true;
                if(menu_count() || direct_production)choice=(menu==Menu::catalogue || direct_production)?port3ds::CommandGrid::move(choice,event.slot,direct_production?option_count:menu_count()):event.action==I::previous?(choice+menu_count()-1)%menu_count():(choice+1)%menu_count();
                break;
            case I::store: action=engine.store_group(event.slot)?"Group saved to D-pad":"Empty group saved"; break;
            case I::recall: {
                placing=false;attacking=false;
                int x=0,y=0;
                if(engine.recall_group(event.slot,&x,&y)) {
                    if(event.center) { controls.center_camera(x,y);camera_manual_until=now+8000000; }
                    action=event.center?"Group selected and camera centered":"Group selected";
                } else action="Group empty or temporarily inside building";
                break;
            }
            default: break;
            }
            if(down&KEY_TOUCH) {
                touchPosition t{};hidTouchRead(&t);
                if(overlay(menu)){const int hit=(menu==Menu::result?port3ds::ResultScreen::hit(t.px,t.py,menu_count()):port3ds::PauseMenu::hit(t.px,t.py,menu_count()));if(hit>=0){choice=unsigned(hit);activate_menu();}}
                else if(menu==Menu::none || menu==Menu::catalogue){
                    if(menu==Menu::none)refresh_world();
                    const int hit=port3ds::CommandGrid::hit(t.px,t.py,9);
                    if(hit>=0 && hit<int(option_count)){choice=unsigned(hit);use_option(option_rows[choice]);}
                    else {
                        const auto info=engine.selection_info();const int production=port3ds::ProductionPanel::hit(t.px,t.py,info);
                        if(production>=0){engine.cancel_selected_work(unsigned(production));action=engine.command_status();}
                        else if(info.count>1){
                            const auto total=engine.selected_units(selected_units,port3ds::Engine::unit_capacity);
                            for(unsigned slot=0;slot<port3ds::HudLayout::selection_cards(total);++slot)
                                if(port3ds::HudLayout::selection(slot).hit(t.px,t.py)){
                                    const auto& u=selected_units[slot];
                                    engine.select(u.x,u.y);
                                    break;
                                }
                        }
                    }
                }
            }
            if((held&KEY_TOUCH) && !overlay(menu)){touchPosition touch{};hidTouchRead(&touch);const auto alert=engine.latest_alert();const auto maprect=controls.minimap_bounds();
                const bool on_alert=alert.frame && engine.frame()-alert.frame<24*10 &&
                    std::abs(touch.px-(maprect.x+alert.x*maprect.w/controls.map_width()))<7 &&
                    std::abs(touch.py-(maprect.y+alert.y*maprect.h/controls.map_height()))<7;
                if(controls.minimap_touch(touch.px,touch.py)){if(on_alert)controls.center_camera(alert.x,alert.y);camera_manual_until=now+8000000;}}
            if(was_overlay!=overlay(menu)){rows_revision=~u64(0);paused=overlay(menu) || !engine.ready();scheduler.reset();previous=now_us();}
            // Menus own all simulation and camera input until dismissed.
            if(overlay(menu))paused=true;
            }
            if(exit_requested) break;
            const bool step = false;
            unsigned frame_ticks=0;
            u64 simulation_us=0,frame_tick_max=0;
            // Two ticks per frame normally; up to four while catching up, so a
            // slow renderer cannot make the 24 Hz simulation fall behind.
            const unsigned tick_limit=scheduler.backlog()>=2?4:2;
            for (unsigned n = 0; n != tick_limit && engine.ready(); ++n) {
                if (!(step && n == 0) && (paused || !scheduler.due() || engine.replay_finished())) break;
                const u64 begin = log?now_us():0;
                if(pending_wall_time) {
                    engine.advance_wall_time(pending_wall_time);
                    pending_wall_time=0;
                }
                const bool ok = engine.tick();
                const auto duration=log?now_us()-begin:0;
                if (!ok) {
                    paused=true;
                    std::snprintf(front.error,sizeof front.error,"%s",engine.error());
                    front.dialog=port3ds::Frontend::Dialog::error;
                    return_custom=true;exit_requested=true;
                    break;
                }
                ++frame_ticks;
                simulation_us+=duration;
                frame_tick_max=std::max(frame_tick_max,duration);
                if (!paused) scheduler.consume();
            }
            if(exit_requested)break;
            max_frame_ticks=std::max(max_frame_ticks,frame_ticks);
            if(!watching)engine.deselect_passengers();
            const u64 sample_time=now_us();
            const auto state=engine.snapshot(log && sample_time-interval>=1000000,false);
            if(!paused && state.observer && auto_camera && now>=camera_manual_until) {
                int x=0,y=0; if(engine.observer_focus(x,y)) controls.follow(x,y,ui_seconds);
            }
            if(!paused){int x=0,y=0;if(engine.cinematic_focus(x,y))controls.follow(x,y,ui_seconds);}
            if(state.scripted && state.mission_camera_serial!=mission_camera_serial){controls.focus(state.mission_camera_x,state.mission_camera_y);mission_camera_serial=state.mission_camera_serial;}
            if(watching && engine.replay_finished())paused=true;
            if(!watching && state.winner>=0 && !result_shown) {
                result_defeat=state.campaign && state.winner!=0;
                result_save_failed=state.campaign && state.winner==0 && !front.complete_mission(scenario,engine.snapshot(false).next_scenario);
                result_shown=true;paused=true;scheduler.reset();menu=Menu::result;choice=0;action=state.observer?(state.winner==0?"Red wins":state.winner==1?"Blue wins":state.winner==2?"Green wins":"Battle finished"):(state.winner==0?"Victory!":state.winner==3?"Draw":"Defeat");
                // Result pages replace the world: free its linear textures and
                // PCM before allocating the two native-resolution result pages.
                sound.unload();graphics.clear();hud_art.clear();presentation_art.clear();
                const bool result_ok=result_art.load(root,state.human_race,state.winner==0);
                C2D_Prepare();
                load_stage(scenario,result_ok?"result-art-ready":"result-art-off");
                menu_x=160;menu_y=port3ds::ResultScreen::button(0,port3ds::ResultScreen::count(result_defeat,result_save_failed)).y+12;next_text=0;
            }
            port3ds::SoundEvent sound_events[256];
            const auto sound_count=engine.drain_sounds(sound_events,256);
            sound.update(sound_events,sound_count,controls.camera_x+200/controls.zoom()-200,
                         controls.camera_y+120/controls.zoom()-120,paused);
            const auto sound_stats=sound.stats();
            const bool flush_pending=paused && !audio_paused_last;
            audio_paused_last=paused;
            if (sample_time - interval >= 1000000) {
                const double seconds = (sample_time - interval) / 1000000.0;
                fps = renders / seconds; tps = ticks / seconds;
                mean = ticks ? tick_sum / ticks : 0; worst = tick_max;
                const double busy_us=busy_frames?double(busy_sum)/busy_frames:0;
                if(frame_rate==FrameRate::sixty)render_interval=1;
                else if(frame_rate==FrameRate::thirty)render_interval=2;
                else if(paused || !engine.ready()){render_interval=1;calm_seconds=busy_seconds=0;}
                else if(render_interval==1){
                    // Two consecutive seconds over a 60 Hz budget select even 30 FPS.
                    busy_seconds=busy_us>15500?busy_seconds+1:0;
                    if(busy_seconds>=2){render_interval=2;busy_seconds=calm_seconds=0;}
                }else{
                    calm_seconds=busy_us<10500?calm_seconds+1:0;
                    if(calm_seconds>=3){render_interval=1;busy_seconds=calm_seconds=0;}
                }
                const auto phases=engine.take_tick_phases();
                const double phase_ticks=std::max(1u,phases.ticks);
                if (log) {
                    const auto heap=mallinfo();
                    const u32 linear_used=__ctru_linear_heap_size-linearSpaceFree();
                    const double samples=std::max(1u,renders);
                    char row[1600];std::snprintf(row,sizeof row, "%u,%lu,%u,%.2f,%.2f,%.1f,%.1f,%d,%lu,%llu,%u,%u,%u,%u,%u,%d,%u,%u,%u,%u,%d,%u,%d,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%d,%d,%llu,%u,%u,%u,%u,%u,%u,%u,%u,%u,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%s,%u,%u,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%u,%u,%.1f,%u,%u\n",
                        loaded_scenario, static_cast<unsigned long>(state.frame), state.units,
                        fps, tps, mean, worst, heap.uordblks, static_cast<unsigned long>(linear_used),
                        static_cast<unsigned long long>(scheduler.backlog()), graphics.texture_bytes(), missing_images,
                        state.players[0].workers,state.players[0].army,state.players[0].buildings,state.players[0].minerals,state.players[0].lost,
                        state.players[1].workers,state.players[1].army,state.players[1].buildings,state.players[1].minerals,state.players[1].lost,state.winner,
                        unsigned(sound_stats.ready),sound_stats.played,sound_stats.culled,sound_stats.missing,sound_stats.voice_drops,engine.dropped_sounds(),
                        sound_stats.music_buffers,sound_stats.music_underruns,sound_stats.io_errors,sound_stats.music_track,sound_stats.dsp_drops,state.players[0].gas,state.players[1].gas,static_cast<unsigned long long>(last_log_flush_us),state.battle_seconds,state.score[0],state.score[1],state.end_reason,graphics.cache_misses(),graphics.cache_overflows(),graphics.upload_pixels(),log.stats().dropped,log.stats().errors,render_sum/samples,wait_sum/samples,collect_sum/samples,sprite_sum/samples,end_sum/samples,gpu_sum/samples,port3ds::source_id,
                        frames_over_33ms,frames_over_50ms,tick_sum/samples,
                        terrain_read_ticks*(1000000.0/SYSCLOCK_ARM11)/samples,gpu_wait_sum/samples,fog_sum/samples,
                        phases.native_us/phase_ticks,phases.scripts_us/phase_ticks,phases.ai_us/phase_ticks,phases.battle_us/phase_ticks,phases.fog_us/phase_ticks,
                        max_frame_ticks,render_interval,busy_us,graphics.take_draw_drops(),graphics.take_cache_evictions());
                    log.write(row);
                }
                reset_sample(sample_time);
            }
            if(flush_pending && log)log.flush();
            last_log_flush_us=log.stats().flush_us;
            if (sample_time >= next_text || down) {
                char error[220];
                C2D_TextBufClear(text_buf);
                if(menu_count()){
                    const char* system[]={"Save Game","Load Game","End Game","Options","Return to Game (B)"};
                    char music_label[32],effects_label[32];
                    std::snprintf(music_label,sizeof music_label,"Music: %u%%",front.music_volume);
                    std::snprintf(effects_label,sizeof effects_label,"Effects: %u%%",front.effects_volume);
                    const char* rate_label=frame_rate==FrameRate::sixty?"Frame rate: 60 FPS":frame_rate==FrameRate::thirty?"Frame rate: 30 FPS":render_interval==2?"Frame rate: Auto (30 now)":"Frame rate: Auto (60 now)";
                    const char* options[]={front.show_portraits?"Portraits: ON":"Portraits: OFF",music_label,effects_label,rate_label,"Cheat code...","Dev Menu","Back (B)"};
                    const char* dev[]={"Scenarios",auto_camera?"Auto camera: ON":"Auto camera: OFF",log?"CSV: ON":"CSV: OFF","Reload current",engine.fog_enabled()?"Fog: ON (player)":"Fog: OFF (observer)","AI tests",!new_3ds?"New 3DS 804 MHz: unavailable":new_3ds_speedup?"New 3DS 804 MHz: ON":"New 3DS 804 MHz: OFF","Back (B)"};
                    const char* ending[]={"End Game","Cancel (B)"};
                    const char* notice[]={"OK (B)"};
                    const char* modes[]={"All Zerg battle","Zerg laboratory","All Protoss battle","Protoss laboratory","All Terran battle","Terran laboratory","Player vs AI","More scenarios..."};
                    const char* legacy[]={"Zerg AI vs AI","Zerg player vs AI","Protoss AI vs AI","Protoss player vs AI","Gas AI vs AI","Marines AI vs AI","Two Marines","Manual base"};
                    if(menu==Menu::catalogue)choice=std::min(choice,option_count?option_count-1:0u);
                    for(unsigned i=0;i<menu_count();++i){
                        const char* label=menu==Menu::save_slots || menu==Menu::load_slots?save_slots.slots[i].label.c_str():menu==Menu::result?port3ds::ResultScreen::label(i,result_defeat,result_save_failed):menu==Menu::system?system[i]:menu==Menu::options?options[i]:menu==Menu::dev?dev[i]:menu==Menu::ai_tests?(i<port3ds::ai_observer_tests.size()?port3ds::ai_observer_tests[i].label:"Back (B)"):menu==Menu::notice?notice[i]:menu==Menu::end_confirm?ending[i]:menu==Menu::scenarios?modes[i]:menu==Menu::legacy?legacy[i]:option_rows[i].label;
                        C2D_TextParse(&menu_rows[i],text_buf,label);
                        C2D_TextOptimize(&menu_rows[i]);
                    }
                }
                std::snprintf(error, sizeof error, "%s\n%.100s", action, !engine.ready()?engine.error():!sound_stats.ready ? sound.error() : graphics.ready() ? engine.error() : graphics.error());
                C2D_TextParse(&message, text_buf, error); C2D_TextOptimize(&message);
                char values[3][32];
                std::snprintf(values[0],sizeof values[0],"%d",state.minerals);
                std::snprintf(values[1],sizeof values[1],"%d",state.gas);
                std::snprintf(values[2],sizeof values[2],"%d/%d",state.supply,state.supply_max);
                for(unsigned i=0;i<3;++i){C2D_TextParse(&resource_values[i],text_buf,values[i]);C2D_TextOptimize(&resource_values[i]);}
                next_text = sample_time + 250000;
            }
            auto portrait=front.show_portraits && !watching && menu!=Menu::result?engine.portrait():port3ds::SpriteView{};
            if(portrait.image)portrait.frame+=110*(1+(state.frame/3)%16);
            const port3ds::RedrawGate::View redraw_view{engine.view_revision(),controls.camera_x,controls.camera_y,controls.zoom(),
                controls.cursor_x,controls.cursor_y,
                unsigned(menu)|choice<<5|ability_page<<11|catalogue_page<<15|unsigned(option_page)<<19|unsigned(production_focus)<<24|
                unsigned(placing)<<25|unsigned(attacking)<<26|unsigned(paused)<<27};
            const bool must_draw=menu==Menu::result || overlay(menu) || pending_load || warming || !engine.ready() || !graphics.ready();
            const bool draw_panel=must_draw || redraw.panel(redraw_view,(hidKeysDown()|hidKeysUp()|(hidKeysHeld()&KEY_TOUCH))!=0,sample_time);
            if(!must_draw && !redraw.frame(redraw_view,(hidKeysDown()|hidKeysHeld()|hidKeysUp())!=0,sample_time)){
                // Nothing on either screen would change: leave the CPU to the
                // simulation and wait for the next refresh.
                const u64 skip_begin=now_us();
                C3D_FrameSync();
                skipped_us+=now_us()-skip_begin;
                ticks+=frame_ticks;tick_sum+=simulation_us;tick_max=std::max(tick_max,double(frame_tick_max));
                continue;
            }
            redraw.drawn(redraw_view,draw_panel,sample_time);
            const u64 render_begin=log?now_us():0;
            if(menu!=Menu::result && marker_revision!=engine.view_revision()){
                marker_count=engine.visible_markers(units,unit_view_capacity);
                marker_revision=engine.view_revision();
            }
            const auto count=menu==Menu::result?0:marker_count;
            const auto group_count=menu==Menu::result?0:engine.selected_units(selected_units,port3ds::Engine::unit_capacity);
            const u32 bg = C2D_Color32(8, 16, 24, 255), grid = C2D_Color32(25, 49, 57, 255);
            const u32 green = C2D_Color32(100, 240, 180, 255), white = C2D_Color32(215, 230, 235, 255);
            const u64 wait_begin=log?now_us():0;
            // Split Citro3D's SYNCDRAW sequence to exclude VBlank from GPU queue wait.
            u64 sync_us=0;
            if(frame_pacer.needs_sync(C3D_FrameCounter(0),C3D_FrameCounter(1),render_interval)){
                const u64 sync_begin=now_us();
                do C3D_FrameSync();
                while(frame_pacer.too_soon(C3D_FrameCounter(0),C3D_FrameCounter(1),render_interval));
                sync_us=now_us()-sync_begin;
            }
            const u64 gpu_wait_begin=log?now_us():0;
            C3D_FrameBegin(0);
            const u64 frame_began=log?now_us():0;
            C2D_TextBufClear(hud_buf);
            frame_pacer.began(C3D_FrameCounter(0),C3D_FrameCounter(1));
            const u64 waited=log?now_us()-wait_begin:0;
            if(log)gpu_sum+=C3D_GetDrawingTime()*1000;
            if(menu==Menu::result){
                C2D_TargetClear(top,bg);C2D_SceneBegin(top);
                port3ds::draw_result_top(result_art,state,action,hud_buf,result_save_failed);
                C2D_TargetClear(bottom,bg);C2D_SceneBegin(bottom);
                port3ds::draw_result_bottom(result_art,hud_buf,choice,result_defeat,result_save_failed);
            }else{
            C2D_TargetClear(top, bg); C2D_SceneBegin(top);
            if (controls.zoom()!=1.0f) C2D_ViewScale(controls.zoom(),controls.zoom());
            if (graphics.ready()) graphics.terrain(controls.camera_x,controls.camera_y,log?&terrain_read_ticks:nullptr,view_width,view_height);
            else {
                for (int x = -static_cast<int>(controls.camera_x) % 32; x < view_width; x += 32)
                    C2D_DrawLine(x, 0, grid, x, view_height, grid, 1, 0);
                for (int y = -static_cast<int>(controls.camera_y) % 32; y < view_height; y += 32)
                    C2D_DrawLine(0, y, grid, view_width, y, grid, 1, 0);
            }
            if(!graphics.ready())for (std::size_t i = 0; i != count; ++i) {
                const auto& u = units[i];
                const float x = u.x - controls.camera_x, y = u.y - controls.camera_y;
                if (x < -8 || x > view_width+8 || y < -8 || y > view_height+8) continue;
                C2D_DrawRectSolid(x - 4, y - 4, 0, 8, 8, u.owner == 0 ? green : C2D_Color32(240, 110, 100, 255));
            }
            const u64 collect_begin=log?now_us():0;
            const int camera_x=int(controls.camera_x),camera_y=int(controls.camera_y);
            if(image_revision!=engine.view_revision() || image_x!=camera_x || image_y!=camera_y ||
               image_width!=view_width || image_height!=view_height) {
                image_count=engine.visible_images(images,2048,camera_x,camera_y,true,view_width,view_height);
                image_revision=engine.view_revision();
                image_x=camera_x;image_y=camera_y;image_width=view_width;image_height=view_height;
            }
            const u64 sprites_begin=log?now_us():0;
            collect_sum+=sprites_begin-collect_begin;
            missing_images=graphics.sprites(images,image_count,controls.camera_x,controls.camera_y,engine);
            if(log)sprite_sum+=now_us()-sprites_begin;
            const u64 fog_begin=log?now_us():0;
            graphics.fog(engine,controls.camera_x,controls.camera_y,view_width,view_height);
            if(log)fog_sum+=now_us()-fog_begin;
            if (placing) {
                const auto site=get_placement(placing_code&65535,controls.world_x(),controls.world_y());
                const u32 color=site.valid ? C2D_Color32(70,230,100,100) : C2D_Color32(240,60,60,100);
                C2D_DrawRectSolid(site.x-controls.camera_x,site.y-controls.camera_y,0,site.width,site.height,color);
            }
            for(std::size_t i=0;i<group_count;++i)if(selected_units[i].max_hp>0)
                port3ds::draw_unit_bars(selected_units[i],controls.camera_x,controls.camera_y,graphics,engine,view_width,view_height);
            if(drag_pending && drag_box)port3ds::ui_border({int(std::min(drag_x,controls.world_x())-controls.camera_x),int(std::min(drag_y,controls.world_y())-controls.camera_y),std::abs(drag_x-controls.world_x()),std::abs(drag_y-controls.world_y())},green);
            if (controls.zoom()!=1.0f) {
                C2D_Flush();
                C2D_ViewReset();
            }
            const float cx = controls.cursor_x, cy = controls.cursor_y;
            // Fixed, separate resource groups, as in the original HUD.
            // Only unusually large values shrink; normal amounts stay readable.
            constexpr float resource_column=104,resource_gap=16,resource_icon=21;
            constexpr float resource_start=400-8-3*resource_column-2*resource_gap;
            for(unsigned i=0;i<3;++i){
                const float x=resource_start+i*(resource_column+resource_gap);
                float width,height;C2D_TextGetDimensions(&resource_values[i],.72f,.72f,&width,&height);
                const float size=width>78?.72f*78/width:.72f;
                graphics.ui_image(engine.resource_icon(i),x,3,resource_icon/14,engine);
                C2D_DrawText(&resource_values[i],C2D_WithColor,x+27,3,0,size,size,C2D_Color32(0,0,0,190));
                C2D_DrawText(&resource_values[i],C2D_WithColor,x+26,2,0,size,size,C2D_Color32(80,255,80,255));
            }
            if(state.scripted){
                const auto& text=engine.campaign_transmission();
                if(!text.empty()){
                    C2D_DrawRectSolid(3,145,0,394,92,C2D_Color32(3,8,15,235));
                    transmission_text.draw(text.c_str(),9,149,.48f,white,false,382);
                }
            }
            if(placing || attacking || pending_load || !engine.ready())C2D_DrawText(&message,C2D_WithColor|C2D_WordWrap,8,204,0,.46f,.46f,white,384.f);
            auto cursor=engine.cursor_kind(controls.world_x(),controls.world_y(),attacking);
            if(menu!=Menu::none)cursor=port3ds::CursorKind::arrow;
            else if(placing){const auto site=get_placement(placing_code&65535,controls.world_x(),controls.world_y());cursor=site.valid?port3ds::CursorKind::target:port3ds::CursorKind::target_enemy;}
            else {const auto edge=port3ds::edge_cursor(cx,cy,circle.dx,circle.dy);if(edge!=port3ds::CursorKind::arrow)cursor=edge;}
            if(cursor!=shown_cursor){shown_cursor=cursor;cursor_since=now;}
            if(!overlay(menu) && !graphics.cursor(engine.cursor_image(cursor,now-cursor_since),cx,cy,engine)){
                C2D_DrawLine(cx-6,cy,green,cx+6,cy,green,2,0);C2D_DrawLine(cx,cy-6,green,cx,cy+6,green,2,0);
            }
            if(overlay(menu)){
                C2D_DrawRectSolid(0,0,0,400,240,C2D_Color32(0,0,0,state.campaign?255:155));
                const auto& objectives=engine.campaign_objectives();
                if(state.campaign || !objectives.empty())objectives_panel.draw(objectives,hud_buf);
            }
            if(draw_panel){
            C2D_TargetClear(bottom, bg); C2D_SceneBegin(bottom);
            hud_art.draw("hud",0,0);
            char clock[20];const unsigned seconds=state.countdown_active?state.countdown_seconds:state.frame/24;std::snprintf(clock,sizeof clock,"%s%02lu:%02lu",state.countdown_active?"T-":"",static_cast<unsigned long>(seconds/60),static_cast<unsigned long>(seconds%60));
            const auto clock_rect=port3ds::HudLayout::clock();
            clock_text.draw(clock,clock_rect.x+clock_rect.w/2.f,clock_rect.y+clock_rect.h/2.f+1.5f,.47f,white,true);
            if(watching){
                replay_title.draw(engine.replay_finished()?"REPLAY ENDED":paused?"PAUSED":"REPLAY",152,136,.38f,white,true);
                if(!engine.replay_finished())
                    replay_action.draw(paused?"START: Play":"START: Pause",152,158,.34f,white,true);
                replay_exit.draw("B: Exit",152,176,.40f,white,true);
            }
            if(!watching && menu==Menu::none)refresh_world();
            if(!watching && menu==Menu::catalogue)refresh_catalogue();
            if(!watching && (menu==Menu::none || menu==Menu::catalogue)){
                const bool production=menu==Menu::catalogue || engine.selection_summary().production;
                for(unsigned i=0;i<option_count;++i){if(!option_rows[i].label[0])continue;auto cell=port3ds::CommandGrid::cell(i);
                    graphics.ui_image(engine.command_icon(option_rows[i].icon,option_rows[i].enabled),cell.x,cell.y,1,engine);
                    if((menu==Menu::catalogue || (menu==Menu::none && production_focus && production)) && i==choice)port3ds::ui_border({cell.x,cell.y,36,34},green);
                    hud_art.draw_command_badge(production,i,cell.x+18,port3ds::CommandGrid::badge_y(i));

                }
            }
            if(!watching && menu==Menu::none && !state.selected && !state.observer){
                const char* labels[]={"All units","Army","Workers"};
                const char* keys[]={"Select","R+X","R+Y"};
                for(unsigned i=0;i<3;++i){
                    const auto cell=port3ds::CommandGrid::cell(i);
                    port3ds::ui_centered(hud_buf,labels[i],{cell.x-3,cell.y+5,42,13},.32f,white);
                    port3ds::ui_centered(hud_buf,keys[i],{cell.x-3,cell.y+22,42,13},.37f,green);
                }
            }
            const auto selected_info=engine.selection_info();
            if(selected_info.count==1)port3ds::draw_selection_info(selected_info,graphics,engine,hud_art);
            if(state.observer && !selected_info.count){
                int y=20;for(unsigned p=0;p<3;++p)if(state.players[p].ai){const auto& side=state.players[p];char row[80];std::snprintf(row,sizeof row,"AI %u %s\nScout %u\nCast %u Drop %u",p+1,side.difficulty==port3ds::AiDifficulty::medium?"M":"E",side.scouts,side.casts,side.drop_units);port3ds::panel_text(hud_art,row,18,y,'W',81);y+=54;}
            }
            if(group_count>1){
                const auto cards=port3ds::HudLayout::selection_cards(group_count);
                for(unsigned slot=0;slot<cards;++slot)
                    port3ds::draw_group_wireframe(selected_units[slot],graphics,engine,port3ds::HudLayout::selection(slot));
                if(group_count>cards){
                    const auto cell=port3ds::HudLayout::selection(cards);
                    port3ds::draw_group_cell(cell);
                    char extra[12];std::snprintf(extra,sizeof extra,"+%u",unsigned(group_count-cards));
                    port3ds::ui_centered(hud_buf,extra,{cell.x,cell.y,cell.w,cell.h},.43f,green);
                }
            }
            if(portrait.image){
                const auto rect=port3ds::HudLayout::portrait();
                graphics.ui_image(portrait,rect.x,rect.y,1,engine);
            }
            const auto mini=controls.minimap_bounds();
            C2D_DrawRectSolid(mini.x, mini.y, 0, mini.w, mini.h, grid);
            graphics.minimap(mini.x,mini.y,mini.w,mini.h);
            const float sx = mini.w / controls.map_width(), sy = mini.h / controls.map_height();
            static port3ds::UnitView memories[512];const auto remembered=engine.remembered_units(memories,512);
            if(!graphics.minimap_markers(mini.x,mini.y,mini.w,mini.h,units,count,memories,remembered,
                                         state.observer,engine.view_revision())){
                for (std::size_t i = 0; i != count; ++i) {
                    const u32 color=units[i].selected?green:units[i].owner==0?
                        (state.observer?C2D_Color32(240,110,100,255):green):units[i].owner==1?
                        C2D_Color32(100,150,255,255):units[i].owner==2?C2D_Color32(90,220,80,255):C2D_Color32(155,170,180,255);
                    C2D_DrawRectSolid(mini.x + units[i].x * sx, mini.y + units[i].y * sy, 0, 2, 2,color);
                }
                for(std::size_t i=0;i<remembered;++i)C2D_DrawRectSolid(mini.x+memories[i].x*sx,mini.y+memories[i].y*sy,0,2,2,memories[i].owner==1?C2D_Color32(100,150,255,255):C2D_Color32(155,170,180,255));
            }
            graphics.fog_minimap(engine,mini.x,mini.y,mini.w,mini.h);
            const float mx = mini.x + controls.camera_x * sx, my = mini.y + controls.camera_y * sy;
            C2D_DrawLine(mx, my, green, mx + view_width * sx, my, green, 1, 0);
            C2D_DrawLine(mx, my, green, mx, my + view_height * sy, green, 1, 0);
            C2D_DrawLine(mx + view_width * sx, my, green, mx + view_width * sx, my + view_height * sy, green, 1, 0);
            C2D_DrawLine(mx, my + view_height * sy, green, mx + view_width * sx, my + view_height * sy, green, 1, 0);
            if(state.alert_frame && state.frame-state.alert_frame<24*10 && (state.frame/6)%2)C2D_DrawCircleSolid(mini.x+state.alert_x*sx,mini.y+state.alert_y*sy,0,3,C2D_Color32(255,75,45,255));
            if(overlay(menu)){
                C2D_DrawRectSolid(0,0,0,320,240,C2D_Color32(0,0,0,155));
                const auto panel=port3ds::PauseMenu::panel(menu_count());
                port3ds::button_skin().panel(panel);
                const char* heading=menu==Menu::save_slots?"Save Game":menu==Menu::load_slots?"Load Game":menu==Menu::system?"Game Menu":menu==Menu::options?"Options":menu==Menu::dev?"Dev Menu":menu==Menu::ai_tests?"AI tests":menu==Menu::scenarios?"Test scenarios":menu==Menu::legacy?"More scenarios":menu==Menu::notice?notice_title:menu==Menu::end_confirm?"End this game?":action;
                port3ds::ui_text(hud_buf,heading,160,panel.y+11,.63f,white,true);
                if(menu==Menu::notice){
                    port3ds::ui_limited(hud_buf,notice_message,40,100,.49f,240,4,white);
                }
                for(unsigned i=0;i<menu_count();++i){const auto r=port3ds::PauseMenu::row(i,menu_count());
                    const bool slots=menu==Menu::save_slots || menu==Menu::load_slots;
                    const bool empty=menu==Menu::load_slots && !save_slots.slots[i].available;
                    port3ds::button_skin().face(r,empty?port3ds::ButtonSkin::off:i==choice?port3ds::ButtonSkin::hot:port3ds::ButtonSkin::normal);
                    const float size=slots?.43f:menu_count()>6?.49f:.55f;float w,h;C2D_TextGetDimensions(&menu_rows[i],size,size,&w,&h);
                    const auto color=empty?C2D_Color32(92,102,116,255):i==choice?C2D_Color32(214,255,140,255):C2D_Color32(126,214,72,255);
                    if(slots){const auto& slot=save_slots.slots[i];const auto& label=port3ds::ui_fits(slot.label.c_str(),size,r.w-12)?slot.label:slot.short_label;port3ds::ui_centered(hud_buf,label.c_str(),r,size,color);}
                    else C2D_DrawText(&menu_rows[i],C2D_WithColor,r.x+(r.w-w)/2,r.y+(r.h-h)/2+1.5f,0,size,size,color);
                }
                graphics.cursor(engine.cursor_image(port3ds::CursorKind::arrow,now-cursor_since),menu_x,menu_y,engine);
            }
            } // Unchanged bottom screens keep their last picture.
            } // World and pause UI are replaced by the result screens.
            if((pending_load || warming) && !front.briefing_loading){
                C2D_SceneBegin(top);C2D_DrawRectSolid(0,0,0,400,240,C2D_Color32(0,0,0,255));
                C2D_SceneBegin(bottom);C2D_DrawRectSolid(0,0,0,320,240,C2D_Color32(0,0,0,255));
                port3ds::ui_centered(text_buf,"Loading",{0,0,320,240},.65f,C2D_Color32(80,255,80,255));
            }
            const u64 end_begin=log?now_us():0;
            C3D_FrameEnd(0);
            const u64 render_end=now_us();
            end_sum+=render_end-end_begin;wait_sum+=waited;render_sum+=render_end-render_begin-waited;
            ticks+=frame_ticks;
            tick_sum+=simulation_us;
            tick_max=std::max(tick_max,double(frame_tick_max));
            gpu_wait_sum+=frame_began-gpu_wait_begin;
            if(last_present) {
                const u64 frame_us=render_end-last_present-std::min(skipped_us,render_end-last_present);
                frames_over_33ms+=frame_us>33000;
                frames_over_50ms+=frame_us>50000;
                busy_sum+=frame_us>sync_us?frame_us-sync_us:0;++busy_frames;
            }
            last_present=render_end;
            skipped_us=0;
            ++renders;
            if(warming) {
                // The first present can include GPU uploads and SD cache work.
                // Start the simulation clock only after that loading frame.
                C3D_FrameSync();
                presentation_art.clear();front.briefing_loading=false;front.dialog=port3ds::Frontend::Dialog::none;
                warming=false;scheduler.reset();previous=now_us();
                reset_sample(previous);
                last_present=0;
            }
        }
        log.close();
        engine.set_profiling_clock(nullptr);
        engine.unload();
        if(hud_buf)C2D_TextBufDelete(hud_buf);
    }
    if(!return_custom)break;
    if(movie_name){
        presentation_art.clear();
        play_movie(movie_name,unsigned(launch_scenario),false);
    }
    front.screen=(watching || match_setup.observer || port3ds::campaign::scenario(unsigned(launch_scenario)))?port3ds::Frontend::Screen::campaign:port3ds::Frontend::Screen::custom;front.transition=0;front.preview_dirty=true;front.x=240;front.y=218;
    if(front.dialog!=port3ds::Frontend::Dialog::error)front.dialog=port3ds::Frontend::Dialog::none;
    if(finished_episode<port3ds::campaign::count)front.open_episode_complete(finished_episode);
    else if(return_episode<port3ds::campaign::count){
        const auto& ended=port3ds::campaign::missions[return_episode];
        front.open_episode(port3ds::campaign::opening(ended.brood,ended.race));
    }
    else if(continue_campaign<port3ds::campaign::count){front.brood=port3ds::campaign::missions[continue_campaign].brood;front.open_briefing(continue_campaign);}
    C2D_Prepare();
    }
    presentation_art.clear();
    if (R_SUCCEEDED(audio)) ndspExit();
    aptUnhook(&cookie);
    C2D_TextBufDelete(text_buf);
    port3ds::button_skin().clear();C2D_Fini(); C3D_Fini(); gfxExit();
    return 0;
}

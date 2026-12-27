#include <3ds.h>
#include <citro2d.h>
#include "controls.h"
#include "engine.h"
#include "graphics.h"
#include "scheduler.h"
#include "frame_pacer.h"
#include "redraw_gate.h"
#include "input.h"
#include "command_grid.h"
#include "frontend_draw.h"
#include "mission_art.h"
#include "pause_menu.h"
#include "result_draw.h"
#include "campaign_movie.h"
#include "selection_draw.h"
#include "source_id.h"
#include "audio.h"
#include "menu_cues.h"
#include "battle_draw.h"
#include "radio_queue.h"
#include "portrait_player.h"
#include "csv_log.h"
#include <cstdio>
#include <cstring>
#include <malloc.h>
#include <sys/stat.h>

extern "C" {
u32 __ctru_heap_size = 36 * 1024 * 1024;
// 8 MiB for the battle plus 128 KiB for the menu font, its upload strip and the
// menu sounds; without these large missions had no room left for audio.
u32 __ctru_linear_heap_size = (8 * 1024 + 128) * 1024;
u32 __stacksize__ = 256 * 1024;
}
namespace {
constexpr const char* userdata = "sdmc:/3ds/openbw/";
const char* root = userdata;
constexpr const char* session_path="sdmc:/3ds/openbw/saves/session.ob3";
constexpr const char* restore_map="sdmc:/3ds/openbw/saves/restored-map";
constexpr const char* saves_folder="sdmc:/3ds/openbw/saves/";
constexpr const char* replays_folder="sdmc:/3ds/openbw/replays/";
// The software keyboard replaces both screens until it closes.
bool ask(const char* hint,std::string& value,unsigned limit){
 SwkbdState keyboard;char text[128]{};
 swkbdInit(&keyboard,SWKBD_TYPE_NORMAL,2,int(std::min(limit,unsigned(sizeof text-1)/3)));
 swkbdSetHintText(&keyboard,hint);swkbdSetInitialText(&keyboard,value.c_str());
 swkbdSetValidation(&keyboard,SWKBD_ANYTHING,0,0);
 const bool ok=swkbdInputText(&keyboard,text,sizeof text)==SWKBD_BUTTON_CONFIRM;
 C2D_Prepare();
 if(ok)value=text;
 return ok;
}
// The D-pad and the left stick move the highlight of every menu.
int menu_direction(const circlePosition& stick){
 const u32 held=hidKeysHeld();
 return port3ds::MenuKeys::direction(held&KEY_DUP,held&KEY_DRIGHT,held&KEY_DDOWN,held&KEY_DLEFT,stick.dx,stick.dy);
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
    mkdir("sdmc:/3ds/openbw/campaign",0777);mkdir(saves_folder,0777);mkdir(replays_folder,0777);
    const std::string map=std::string(root)+"maps/probe.scx",arena=std::string(root)+"maps/arena.chk";
    bool new_3ds=false;
    APT_CheckNew3DS(&new_3ds);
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
    port3ds::Frontend front;port3ds::BriefingArt presentation_art;front.new_3ds=new_3ds;
    auto& options=front.options;auto& metal=port3ds::menu_art();
    constexpr const char* terrain_cache="sdmc:/3ds/openbw/map-terrain.bin";
    auto loading_screen=[&](int restore_percent=-1){
        // The native briefing frame is already presented. Keep its framebuffer
        // during blocking IO instead of replacing it with a thumbnail.
        if(front.briefing_loading)return;
        metal.preload({port3ds::Layer::loading});
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);C2D_TextBufClear(text_buf);
        C2D_TargetClear(top,C2D_Color32(0,0,0,255));C2D_TargetClear(bottom,C2D_Color32(0,0,0,255));
        C2D_SceneBegin(top);
        C2D_SceneBegin(bottom);
        char message[32]="Loading";
        if(restore_percent>=0)std::snprintf(message,sizeof message,"Loading %d%%",restore_percent);
        port3ds::draw_loading(message);
        if(restore_percent>=0)port3ds::ui_text(text_buf,"B: Cancel",160,162,.46f,port3ds::ink::light,true);
        C3D_FrameEnd(0);
    };
    aptHookCookie cookie;
    aptHook(&cookie, lifecycle, nullptr);
    const bool self_test = port3ds::core_self_test();
    const Result audio = ndspInit();
    using Cue=port3ds::MenuCues;
    Cue cues;cues.init(R_SUCCEEDED(audio));
    auto cue=[&](Cue::Sound id){cues.play(id,options.effects);};
    if (R_SUCCEEDED(audio)) ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    front.init(root,userdata);
    osSetSpeedupEnable(options.fast_cpu);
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
        if(!movie.open(std::string(root)+"campaign/movies",name,R_SUCCEEDED(audio),options.music,startup)){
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
    front.play=false;front.load_path.clear();

    {
        port3ds::MissionArt mission_art(root);front.preview_dirty=true;
        front.picture=[&](unsigned,port3ds::UiRect r){mission_art.draw(r.x,r.y);};
        port3ds::UiArt art;port3ds::MenuAnimation animation;const bool art_ok=assets_ready && art.load((std::string(root)+"ui/menu.bin").c_str()) && animation.load((std::string(root)+"ui/animations.bin").c_str());
        port3ds::Audio briefing_audio,story_audio;briefing_audio.set_volume(options.music,options.effects);story_audio.set_volume(options.music,options.effects);unsigned story_music_race=~0u;unsigned spoken_mission=~0u,spoken_page=~0u,spoken_voice=~0u,spoken_serial=~0u,spoken_group=~0u;int touch_y=-1;std::string animation_path=std::string(root)+"ui/animations.bin";
        using Dialog=port3ds::Frontend::Dialog;
        using Press=port3ds::Frontend::MapKey;
        bool last_leaving=false,last_presentation=false;
        unsigned preview_age=0,save_age=0,mission_age=0,resting_mission=~0u;std::string shown_save;
        static port3ds::MapPreview count_preview;
        auto load_preview=[&]{
            front.preview_dirty=false;front.save_preview.clear();
            if(front.map_path().empty()){front.preview.valid=false;return;}
            port3ds::Engine::preview_map(root,front.map_path().c_str(),front.preview);
            if(front.preview.valid)art.preview(front.preview.pixels.data());
        };
        C2D_Prepare();u64 last=now_us();
        cue(Cue::enter);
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
            const bool browsing=front.dialog==Dialog::map_list || front.dialog==Dialog::lobby;
            // A press must not act on the map that was highlighted before.
            preview_age=front.preview_dirty?preview_age+1:0;
            if(browsing && front.preview_dirty && (preview_age>6 || (down&(KEY_A|KEY_TOUCH)))){load_preview();last=now_us();}
            front.refresh();
            front.move(menu_direction(stick),menu_dt);
            if(down&(KEY_A|KEY_B|KEY_TOUCH|KEY_START))cue(Cue::click);
            if(hidKeysHeld()&KEY_TOUCH){
                touchPosition t{};hidTouchRead(&t);
                if(front.dialog==Dialog::story){if(touch_y>=0)front.scroll_story(touch_y-int(t.py));touch_y=t.py;}
                else front.touch(t.px,t.py,!(down&KEY_TOUCH));
            }else touch_y=-1;
            if(down&KEY_A)front.confirm();
            if((down&KEY_START) && front.rich_briefing && front.dialog==Dialog::briefing)front.activate(port3ds::Frontend::brief_start);
            if(front.dialog==Dialog::map_list){
                if(down&KEY_Y)front.map_key(Press::star);
                if(down&KEY_X)front.map_key(Press::stars);
                if(down&KEY_R)front.map_key(Press::random,unsigned(now>>8));
                if(down&KEY_L)front.map_key(Press::last);
                if(down&KEY_SELECT)front.map_key(Press::find);
                front.filter_step([&](const std::string& path){port3ds::Engine::preview_map(root,path.c_str(),count_preview,true);return count_preview.valid?count_preview.players:0u;});
            }else{
                if(down&KEY_L)front.shoulder(false);
                if(down&KEY_R)front.shoulder(true);
                if(down&KEY_Y)front.replay_briefing();
            }
            if(down&KEY_B)front.back();
            if(front.entry!=port3ds::Frontend::Entry::none){
                const bool name=front.entry==port3ds::Frontend::Entry::name;
                std::string value=name?options.name:front.map_query;
                if(ask(name?"Player name":"Find a map",value,name?24:40))front.entered(value);
                front.entry=port3ds::Frontend::Entry::none;last=now_us();
            }
            if(front.dialog==Dialog::briefing && !front.briefing_paginated){
                if(auto measure=C2D_TextBufNew(160)){front.paginate_briefing([&](const char* line){return port3ds::ui_width(measure,line,port3ds::Frontend::briefing_font);},port3ds::Frontend::briefing_width,port3ds::Frontend::briefing_rows);C2D_TextBufDelete(measure);}
            }
            if(front.dialog==Dialog::story && front.story_text.empty()){
                if(auto measure=C2D_TextBufNew(160)){front.layout_story([&](const char* line){return port3ds::ui_width(measure,line,port3ds::Frontend::story_font);},port3ds::Frontend::story_width);C2D_TextBufDelete(measure);}
            }
            const std::string wanted_animation=front.rich_briefing && front.presentation()?(front.dialog==Dialog::story?"":std::string(root)+"campaign/"+port3ds::campaign::missions[front.mission].key+"-animations.bin"):std::string(root)+"ui/animations.bin";
            if(animation_path!=wanted_animation){animation.clear();animation_path=wanted_animation;if(!animation_path.empty() && !animation.load(animation_path.c_str())){std::snprintf(front.error,sizeof front.error,"Install the updated briefing animation package.");front.dialog=Dialog::error;front.play=false;}}
            if(!presentation_art.sync(front,root)){std::snprintf(front.error,sizeof front.error,"Install the updated private campaign presentation assets.");front.dialog=Dialog::error;front.play=false;front.briefing_loading=false;}
            if(front.dialog==Dialog::story){
                const auto race=port3ds::campaign::play_race(port3ds::campaign::missions[front.mission]);
                if(story_music_race!=race){story_audio.unload();const char* prefix=race==0?"zerg":race==2?"protoss":"terran";const auto folder=std::string(root)+"audio"+(race==0?"/zerg":race==2?"/protoss":"");story_audio.load(folder.c_str(),R_SUCCEEDED(audio),prefix,nullptr,0,true);story_music_race=race;load_stage(port3ds::campaign::missions[front.mission].scenario,story_audio.stats().ready?"story-music-ready":"story-music-off",story_audio.error());last=now_us();}
                story_audio.update(nullptr,0,0,0,false);
            }else if(story_music_race!=~0u){story_audio.unload();story_music_race=~0u;}
            // Briefing audio is owned by this menu scope, and fully released
            // before the world/terrain/audio allocations of a mission begin.
            front.briefing_speaking=false;
            bool briefing_voice_active=false;
            if(front.dialog==Dialog::briefing && (!front.rich_briefing || front.briefing_ready()) && !front.briefing_loading){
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
            const bool presenting=front.rich_briefing && front.presentation();
            if(presenting && (front.briefing_loading!=last_leaving || !last_presentation))cue(front.briefing_loading?Cue::leave:Cue::enter);
            last_leaving=front.briefing_loading;last_presentation=presenting;
            if(front.quit)break;
            if(front.load){
                front.load=false;
                front.saves.begin(front.load_replays?port3ds::SaveMenu::Mode::replays:port3ds::SaveMenu::Mode::load,
                    front.load_replays?replays_folder:saves_folder,port3ds::Engine::inspect_save_header);
                front.dialog=Dialog::load_slots;shown_save.clear();save_age=0;last=now_us();
            }
            if(front.dialog==Dialog::load_slots){
                // A custom game shows its map once the highlight has rested.
                const auto* slot=front.saves.slot();const std::string path=slot?slot->path:"";
                if(path!=shown_save){shown_save=path;save_age=0;front.save_preview.clear();}
                else if(++save_age==8 && slot && slot->available && port3ds::campaign::index(slot->info.scenario)>=port3ds::campaign::count){
                    if(port3ds::Engine::saved_map_info(path.c_str(),front.preview)){art.preview(front.preview.pixels.data());front.save_preview=path;}
                    front.preview_dirty=true;last=now_us();
                }
            }else if(!front.save_preview.empty()){front.save_preview.clear();front.preview_dirty=true;}
            if(!front.load_path.empty()){
                restore_path=front.load_path;watching=front.watch;front.load_path.clear();
                if(port3ds::Engine::inspect_save_header(restore_path.c_str(),restore_info,front.error,sizeof front.error)){
                    launch_scenario=int(restore_info.scenario);match_setup=restore_info.setup;pending_restore=true;front.dialog=Dialog::none;break;
                }
                watching=false;front.dialog=Dialog::error;
            }
            if(front.play){if(front.briefing_loading){
                C3D_FrameBegin(C3D_FRAME_SYNCDRAW);C2D_TextBufClear(text_buf);C2D_TargetClear(top,C2D_Color32(0,0,0,255));C2D_SceneBegin(top);port3ds::draw_campaign_top(front,presentation_art,text_buf);
                C2D_TargetClear(bottom,C2D_Color32(0,0,0,255));C2D_SceneBegin(bottom);port3ds::draw_campaign_bottom(front,presentation_art,text_buf,animation,unsigned(now/125000));C3D_FrameEnd(0);C3D_FrameSync();presentation_art.clear();
            }launch_scenario=int(front.scenario());match_setup=front.match(unsigned(now));launch_map=front.map_path();break;}
            front.refresh();
            if(!presenting){
                if(front.ui.cue)cue(front.ui.cue==1?Cue::enter:front.ui.cue==2?Cue::leave:Cue::hover);
            }
            front.ui.cue=0;
            // Reads one picture, so the highlight may pass over missions first.
            if(front.dialog==Dialog::campaign_missions && front.mission_count()){
                const unsigned id=front.mission_choices[front.mission_row];
                mission_age=id==resting_mission?mission_age+1:0;resting_mission=id;
                if((mission_age==4 || front.ui.phase!=port3ds::MenuUi::idle) && mission_art.want(id)){C2D_Prepare();last=now_us();}
            }
            metal.service();
            C3D_FrameBegin(C3D_FRAME_SYNCDRAW);C2D_TextBufClear(text_buf);
            C2D_TargetClear(top,C2D_Color32(0,0,0,255));C2D_SceneBegin(top);C3D_DepthTest(false,GPU_ALWAYS,GPU_WRITE_COLOR);
            if(front.rich_briefing && front.presentation())port3ds::draw_campaign_top(front,presentation_art,text_buf);else port3ds::draw_frontend_top(front,art,text_buf);
            C2D_TargetClear(bottom,C2D_Color32(0,0,0,255));C2D_SceneBegin(bottom);
            if(front.rich_briefing && front.presentation())port3ds::draw_campaign_bottom(front,presentation_art,text_buf,animation,unsigned(now/125000));else port3ds::draw_frontend(front,animation,text_buf,unsigned(now/125000));
            C3D_FrameEnd(0);
        }
    }
    if(launch_scenario>=0) {
        port3ds::Graphics graphics;
        port3ds::Audio sound;
        sound.set_volume(options.music,options.effects);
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
        using Pause=port3ds::PauseMenu;
        using Menu=Pause::Page;
        auto overlay=[&](Menu p){return Pause::overlay(p);};
        // Rendering state; the simulation never depends on it.
        Pause pause;Pause::Context context;
        port3ds::Tactics tactics(engine);tactics.apply(options.gameplay);
        port3ds::ScoreTable scores;
        float dim=0;                              // 1 behind an open menu.
        std::string toast;u64 toast_until=0;
        auto say=[&](std::string text,unsigned ms=2600){toast=std::move(text);toast_until=now_us()+ms*1000ull;};
        port3ds::Tactics::Tip tip;u64 tip_until=0;
        std::vector<port3ds::Tactics::Mark> marks;std::vector<port3ds::UnitView> health_units;
        int card_touch=-1;u64 card_time=0;unsigned card_code=0;bool select_used=false,worker_route=false;
        port3ds::ShoulderChord shoulders;
        unsigned member_page=0,member_last=0;u64 member_time=0;
        int marker_x=0,marker_y=0;u64 marker_since=0;
        unsigned replay_speed=1;
        port3ds::RadioQueue radio_queue;std::string spoken;
        port3ds::RadioView radio;port3ds::PortraitPlayer console_portrait,speaker_portrait;
        port3ds::OptionPage option_page=port3ds::OptionPage::primary;
        port3ds::MenuOption option_rows[9]{};unsigned option_count=0;
        Menu& menu=pause.page; unsigned choice=0;
        bool result_shown=false;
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
        bool minimap_terrain=true,alliances_only=false;int map_button=-1;
        port3ds::CachedHudText clock_text,replay_title,replay_action,replay_exit;
        C2D_Text resource_values[3]{};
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
                force_zoom_out=!force_zoom_out;select_used=true;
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
            if (!paused && engine.ready()) {scheduler.add(watching?elapsed*replay_speed:options.game_time(elapsed));if(!watching) pending_wall_time+=elapsed;}
            previous = now;
            const bool load_now = pending_load;
            pending_load = false;
            if(initial_load && self_test) { initial_load=false; pending_load=true;if(front.briefing_loading)continue; }
            // Present the loading message for one frame before blocking SD IO.
            if (load_now) {
                pending_wall_time=0;
                loading_screen();double_click.reset();
                result_art.clear();
                placing = false; attacking=worker_route=false;drag_pending=drag_box=false;ability_page=catalogue_page=0;menu=Menu::none;result_shown=false;
                context=Pause::Context{};scores.clear();dim=0;pause.ui=port3ds::MenuUi{};card_touch=-1;tip={};toast.clear();marker_since=0;replay_speed=1;metal.clear();
                // Release resident PCM and sprite scratch before the core's
                // temporary MPQ/GRP initialization peak on original hardware.
                load_stage(scenario,"release-start");
                radio_queue.clear();sound.unload();graphics.clear();hud_art.clear();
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
                if(!restoring && engine.ready()){engine.start_recording(session_path);engine.enable_desktop_orders();}
                tactics.attach(watching);tactics.apply(options.gameplay);tactics.sample(scores);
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
                // Voices such as "under attack" are missing from an old bank.
                if(sound.stats().ready && !(sound.contains(117+next_race) && sound.contains(120+next_race)))
                    say("Some voices are missing. Copy audio/effects-all.bin to the SD card again.",9000);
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
                context.campaign=state.campaign;context.scripted=state.scripted;context.custom=custom_match;context.new_3ds=new_3ds;
                for(unsigned p=1;!watching && !state.scripted && !state.campaign && !state.observer && p<port3ds::lobby_slots;++p)if(state.players[p].ai)context.players.push_back(p);
                auto_camera=engine.snapshot().observer;
                if(restoring && !watching){controls.camera_x=restored_view.camera_x+200-200/controls.zoom();controls.camera_y=restored_view.camera_y+120-120/controls.zoom();controls.clamp_camera();controls.cursor_x=restored_view.cursor_x;controls.cursor_y=restored_view.cursor_y;auto_camera=restored_view.auto_camera;mission_camera_serial=state.mission_camera_serial;}
                camera_manual_until=0;
                action = engine.ready() ? (auto_camera ? "AI vs AI: automatic camera / START menu" : "Circle Pad cursor / A action / B cancel") : engine.error();
            }
            controls.set_zoom(zoom);
            const int view_width=controls.view_width(),view_height=controls.view_height();
            circlePosition circle{}; hidCircleRead(&circle);
            const float ui_seconds=std::min<u64>(elapsed,50000)/1000000.0f;
            if(!overlay(menu)){
                controls.pointer_rate=port3ds::Settings::rate(options.pointer);controls.scroll_rate=port3ds::Settings::rate(options.scroll);
                controls.stick(circle.dx,circle.dy,ui_seconds);
            }
            if(std::abs(circle.dx)>20 || std::abs(circle.dy)>20) camera_manual_until=now+8000000;
            const bool shift=!watching && (held&KEY_SELECT);
            auto refresh_catalogue=[&](){
                if(rows_revision==engine.view_revision() && rows_menu==Menu::catalogue &&
                   rows_option_page==option_page && rows_page==catalogue_page)return;
                port3ds::MenuOption all[64];unsigned total=0;tactics.with([&]{total=engine.options(option_page,all,64);});unsigned per_page=total>9?8:9,pages=std::max(1u,(total+per_page-1)/per_page);catalogue_page%=pages;
                for(auto& row:option_rows)row={};
                option_count=0;for(unsigned i=catalogue_page*per_page;i<total && option_count<per_page;++i)option_rows[option_count++]=all[i];
                if(pages>1){auto& next=option_rows[8];next={};next.code=0xffff0004;next.enabled=true;next.icon=port3ds::next_icon;std::snprintf(next.label,sizeof next.label,"Next page");option_count=9;}
                rows_revision=engine.view_revision();rows_menu=Menu::catalogue;
                rows_option_page=option_page;rows_page=catalogue_page;
            };
            auto open_options=[&](port3ds::OptionPage page){option_page=page;catalogue_page=0;refresh_catalogue();choice=0;menu=option_count?Menu::catalogue:Menu::none;};
            auto refresh_world=[&](){
                if(rows_revision==engine.view_revision() && rows_menu==Menu::none && rows_page==ability_page)return;
                rows_revision=engine.view_revision();rows_menu=Menu::none;rows_page=ability_page;
                port3ds::SelectionSummary selected;
                tactics.with([&]{selected=engine.selection_summary();});
                for(auto& row:option_rows)row={};
                option_count=0;
                if(!selected.own)return;
                option_count=9;
                // Unfinished work can only be cancelled, as in the original.
                port3ds::SelectionInfo busy;if(selected.count==1)tactics.with([&]{busy=engine.selection_info();});
                if(selected.eggs_only || busy.work==port3ds::WorkKind::construction || busy.work==port3ds::WorkKind::morph){
                    const bool morph=busy.work!=port3ds::WorkKind::construction;
                    auto& o=option_rows[0];o.code=port3ds::option_code(port3ds::OptionKind::cancel,0);o.enabled=true;o.icon=236;
                    std::snprintf(o.label,sizeof o.label,morph?"Cancel morph":"Cancel construction");option_count=1;return;
                }
                if(selected.production){
                    port3ds::MenuOption all[64],extra[32];unsigned total=tactics.production(all,63),n=0;
                    if(!total)tactics.with([&]{total=engine.options(port3ds::OptionPage::primary,all,63);n=engine.options(port3ds::OptionPage::secondary,extra,32);});
                    for(unsigned i=0;i<n && total<63;++i){bool duplicate=false;for(unsigned j=0;j<total;++j)duplicate|=all[j].code==extra[i].code;if(!duplicate)all[total++]=extra[i];}
                    if(tactics.has_worker_rally()){auto& o=all[total++];o={};o.code=0xffff0005;o.enabled=o.target=true;o.icon=231;std::snprintf(o.label,sizeof o.label,"Drone rally");}
                    const unsigned per=total>9?8:9,pages=std::max(1u,(total+per-1)/per);ability_page%=pages;rows_page=ability_page;option_count=0;
                    for(unsigned i=ability_page*per;i<total && option_count<per;++i)option_rows[option_count++]=all[i];
                    if(pages>1){auto& next=option_rows[8];next.code=0xffff0003;next.enabled=true;next.icon=port3ds::next_icon;std::snprintf(next.label,64,"More actions");option_count=9;}return;
                }
                tactics.with([&]{engine.movement_options(option_rows);});
                // Buildings do not walk, so their card starts with what they can do.
                const bool mobile=option_rows[0].enabled;
                if(!mobile)for(unsigned i=0;i<4;++i)option_rows[i]={};
                const auto put=[&](port3ds::MenuOption& row,const char* label,unsigned code,unsigned icon,bool target){
                    row={};row.code=code;row.icon=icon;row.enabled=true;row.target=target;std::snprintf(row.label,sizeof row.label,"%s",label);
                };
                using K=port3ds::OptionKind;
                if(selected.workers_only){
                    // The build pages have an icon of their own for each race.
                    const unsigned type=engine.selected_units(selected_units,port3ds::Engine::unit_capacity)?selected_units[0].type:7;
                    const unsigned icon=type==41?257:type==64?272:234;
                    put(option_rows[4],type==41?"Basic mutation":"Build structure",0xffff0001,icon,false);
                    put(option_rows[5],type==41?"Advanced mutation":"Build advanced structure",0xffff0002,icon+1,false);
                    put(option_rows[6],"Gather",port3ds::option_code(K::order,port3ds::order_gather),231,true);
                    put(option_rows[7],"Return cargo",port3ds::option_code(K::order,port3ds::order_return),233,false);
                    if(type==7)put(option_rows[8],"Repair",port3ds::option_code(K::order,port3ds::order_repair),232,true);
                    else if(type==41){
                        port3ds::MenuOption abilities[64];unsigned total=0;tactics.with([&]{total=engine.abilities(abilities,64);});
                        for(unsigned i=0;i<total;++i)if(static_cast<K>(abilities[i].code>>16)==K::burrow)option_rows[8]=abilities[i];
                    }
                }else{
                    port3ds::MenuOption abilities[64];unsigned total=0;tactics.with([&]{total=engine.abilities(abilities,64);});
                    total=std::min(total,58u);
                    if(mobile)put(abilities[total++],"Hold position",port3ds::option_code(K::order,port3ds::order_hold),255,false);
                    if(const unsigned worker=selected.count>1?tactics.worker_type():0){
                        const unsigned icon=worker==41?257:worker==64?272:234;
                        put(abilities[total++],"Workers: gather",0xffff0008,231,false);
                        put(abilities[total++],"Workers: build",0xffff0006,icon,false);
                        put(abilities[total++],"Workers: advanced build",0xffff0007,icon+1,false);
                    }
                    unsigned per_page=total>5?4:5,pages=std::max(1u,(total+per_page-1)/per_page);ability_page%=pages;rows_page=ability_page;
                    for(unsigned i=0;i<per_page && ability_page*per_page+i<total;++i)option_rows[4+i]=abilities[ability_page*per_page+i];
                    if(pages>1){option_rows[8].code=0xffff0003;option_rows[8].enabled=true;option_rows[8].icon=port3ds::next_icon;std::snprintf(option_rows[8].label,64,"More abilities");}
                }
            };
            if(menu==Menu::catalogue)refresh_catalogue();
            bool exit_requested=false;
            auto acknowledge=[&](unsigned code){
                if(static_cast<port3ds::OptionKind>(code>>16)==port3ds::OptionKind::rally)return;
                marker_x=controls.world_x();marker_y=controls.world_y();marker_since=now;
            };
            auto use_option=[&](const port3ds::MenuOption& option) {
                if(option.code==0xffff0001 || option.code==0xffff0002){const bool worker=engine.selection_summary().workers_only;open_options(worker?(option.code==0xffff0001?port3ds::OptionPage::basic:port3ds::OptionPage::advanced):(option.code==0xffff0001?port3ds::OptionPage::primary:port3ds::OptionPage::secondary));return;}
                if(option.code==0xffff0003){++ability_page;refresh_world();return;}
                if(option.code==0xffff0004){++catalogue_page;refresh_catalogue();return;}
                if(option.code==0xffff0005){attacking=worker_route=true;placing=false;target_code=option.code;action="Drone rally point: A target / B cancel";return;}
                if(option.code>=0xffff0006 && option.code<=0xffff0008){
                    const auto code=option.code;const auto worker=tactics.worker_type();tactics.reset_focus();
                    if(!worker || !engine.focus_type(worker))return;
                    if(code!=0xffff0008){open_options(code==0xffff0006?port3ds::OptionPage::basic:port3ds::OptionPage::advanced);return;}
                    attacking=true;placing=false;worker_route=false;target_code=port3ds::option_code(port3ds::OptionKind::order,port3ds::order_gather);action="Gather: A target / B cancel";return;
                }
                if(!option.enabled){
                    if(!tactics.advise(option.code) || tactics.describe(option).lines.size()>1){tip=tactics.describe(option);tip_until=now+2600000;}
                    return;
                }
                const auto kind=static_cast<port3ds::OptionKind>(option.code>>16);
                worker_route=false;
                if(kind==port3ds::OptionKind::build || kind==port3ds::OptionKind::land || kind==port3ds::OptionKind::nydus) {placing=true;attacking=false;placing_code=option.code;action="A: place building   B: cancel";}
                else if(option.target) {attacking=true;placing=false;target_code=option.code;std::snprintf(target_help,sizeof target_help,"%.64s: A target / B cancel",option.label);action=target_help;}
                else if(!tactics.perform(option.code,controls.world_x(),controls.world_y(),shift) && !tactics.advise(option.code) && engine.command_status()[0])say(engine.command_status());
                menu=Menu::none;
            };
            auto apply_options=[&]{
                sound.set_volume(options.music,options.effects);osSetSpeedupEnable(options.fast_cpu);
                render_interval=options.frame_rate==2?2:1;calm_seconds=busy_seconds=0;next_text=0;
                tactics.apply(options.gameplay);front.save();rows_revision=~u64(0);
            };
            auto save_view=[&]{
                port3ds::SaveView view;view.camera_x=controls.camera_x+200/controls.zoom()-200;view.camera_y=controls.camera_y+120/controls.zoom()-120;
                view.cursor_x=controls.cursor_x;view.cursor_y=controls.cursor_y;view.auto_camera=auto_camera;return view;
            };
            const u64 unix_time=osGetTime()/1000-2208988800ULL;
            auto save_as=[&](const std::string& path,const std::string& name){
                const bool ok=engine.save_game(path.c_str(),save_view(),unix_time);
                pause.notice("Save Game",ok?"Saved: "+name:engine.error(),ok?Menu::none:Menu::system);
            };
            auto save_replay=[&]{
                const auto id=port3ds::campaign::index(scenario);
                const auto state=engine.snapshot(false,false);
                char date[40]{};const std::time_t time=std::time_t(unix_time);
                if(const auto* t=std::gmtime(&time))std::strftime(date,sizeof date,"%Y-%m-%d %H-%M-%S",t);
                const std::string name=std::string(date)+" "+(id<port3ds::campaign::count?port3ds::campaign::missions[id].title:std::string(port3ds::Frontend::race_name(state.human_race))+" custom")+(state.winner==0?" Victory":" Defeat");
                return engine.save_game((replays_folder+port3ds::SaveSlots::file_name(name)+".ob3").c_str(),{},unix_time);
            };
            auto open_saves=[&](port3ds::SaveMenu::Mode mode){
                pause.saves.begin(mode,mode==port3ds::SaveMenu::Mode::replays?replays_folder:saves_folder,port3ds::Engine::inspect_save_header);menu=Menu::saves;
            };
            auto run_scenario=[&](unsigned id){scenario=id;launch_scenario=-1;match_setup={};pending_load=true;action="Loading scenario...";menu=Menu::none;};
            auto close_result=[&](unsigned button){
                const auto ended=engine.snapshot();
                if(context.save_failed && button==0){context.save_failed=!front.complete_mission(scenario,ended.next_scenario);return;}
                if(!context.defeat && !context.save_failed && button==0){
                    context.replay_saved=save_replay();
                    if(!context.replay_saved)pause.notice("Save Replay",engine.error(),Menu::result);
                    return;
                }
                if(context.defeat){
                    if(button==0)continue_campaign=port3ds::campaign::index(scenario);
                    else if(button==1){front.load=true;front.load_replays=false;}
                    else return_episode=port3ds::campaign::index(scenario);
                }else if(ended.campaign && ended.winner==0){
                    movie_name=port3ds::campaign_movie_after(scenario);
                    continue_campaign=port3ds::ResultScreen::next_mission(scenario,true,ended.next_scenario);
                    if(port3ds::ResultScreen::finale(scenario))finished_episode=port3ds::campaign::index(scenario);
                    else if(continue_campaign>=port3ds::campaign::count)return_episode=port3ds::campaign::index(scenario);
                }
                return_custom=true;exit_requested=true;
            };
            auto menu_back=[&]{
                if(pause.ui.close_popup() || menu==Menu::result)return;
                if(menu==Menu::notice){menu=pause.notice_back;return;}
                if(menu==Menu::options){pause.options.act(options,{port3ds::OptionsMenu::cancel,0});apply_options();}
                if(menu==Menu::saves && pause.saves.mode==port3ds::SaveMenu::Mode::replays){open_saves(port3ds::SaveMenu::Mode::load);return;}
                menu=menu==Menu::alliances && alliances_only?Menu::none:Pause::back(menu);
            };
            auto menu_action=[&](port3ds::MenuAction a){
                const int id=a.id;if(id<0)return;
                switch(menu){
                case Menu::system:
                    if(id==Pause::save)open_saves(port3ds::SaveMenu::Mode::save);
                    else if(id==Pause::load)open_saves(port3ds::SaveMenu::Mode::load);
                    else if(id==Pause::options_row){pause.options.begin(options,0);menu=Menu::options;}
                    else if(id==Pause::alliances_row){alliances_only=false;menu=Menu::alliances;}
                    else if(id==Pause::end_mission)menu=Menu::mission;
                    else menu=Menu::none;
                    return;
                case Menu::mission:
                    if(id==Pause::restart){pending_load=true;pending_restore=false;menu=Menu::none;action="Restarting...";}
                    else if(id==Pause::give_up)menu=Menu::surrender;
                    else if(id==Pause::leave){return_custom=true;exit_requested=true;}
                    else menu=Menu::system;
                    return;
                case Menu::surrender:
                    if(id==Pause::yes){if(engine.surrender())menu=Menu::none;else {return_custom=true;exit_requested=true;}}
                    else menu=Menu::mission;
                    return;
                case Menu::alliances:
                    if(id==Pause::close)menu_back();
                    else if(id>Pause::ally && id<Pause::ally+int(port3ds::lobby_slots)){const unsigned p=unsigned(id-Pause::ally);engine.set_alliance(p,!tactics.allied(p));}
                    return;
                case Menu::saves:{
                    using Mode=port3ds::SaveMenu::Mode;
                    const int button=pause.saves.act(a);const auto* slot=pause.saves.slot();
                    if(button==port3ds::SaveMenu::cancel)menu_back();
                    else if(button==port3ds::SaveMenu::left && pause.saves.mode==Mode::load)open_saves(Mode::replays);
                    else if(button==port3ds::SaveMenu::left){
                        const auto id=port3ds::campaign::index(scenario);
                        std::string name=(id<port3ds::campaign::count?port3ds::campaign::missions[id].title:std::string(port3ds::Frontend::race_name(engine.snapshot(false,false).human_race))+" game")+" "+port3ds::elapsed_time(engine.frame()).substr(1);
                        name=port3ds::SaveSlots::file_name([&]{for(auto& c:name)if(c==':')c='.';return name;}());
                        if(!ask("Name of the save",name,40))return;
                        name=port3ds::SaveSlots::file_name(name);
                        if(!name.empty())save_as(saves_folder+name+".ob3",name);
                    }else if(button==port3ds::SaveMenu::open && slot){
                        if(pause.saves.mode==Mode::save){
                            auto path=slot->path;if(path.size()>4 && !path.compare(path.size()-4,4,".bak"))path.resize(path.size()-4);
                            save_as(path,slot->name);
                        }else if(slot->available){
                            const std::string path=slot->path;char problem[192]{};port3ds::SaveInfo info;
                            if(!port3ds::Engine::inspect_save_header(path.c_str(),info,problem,sizeof problem)){pause.notice("Load Game",problem);return;}
                            restore_path=path;restore_info=info;scenario=info.scenario;launch_scenario=int(scenario);match_setup=info.setup;
                            watching=pause.saves.mode==Mode::replays;pending_restore=pending_load=true;menu=Menu::none;
                        }
                    }
                    return;
                }
                case Menu::options:
                    switch(pause.options.act(options,a)){
                    case port3ds::OptionsMenu::Result::changed:apply_options();break;
                    case port3ds::OptionsMenu::Result::closed:case port3ds::OptionsMenu::Result::cancelled:apply_options();menu=Menu::system;break;
                    case port3ds::OptionsMenu::Result::name:{std::string name=options.name;if(ask("Player name",name,24) && !name.empty()){options.name=name;front.save();}break;}
                    case port3ds::OptionsMenu::Result::cheat:{
                        // Original single-player cheat codes, typed on the software keyboard.
                        std::string code;if(!ask("Cheat code",code,40))break;
                        port3ds::Engine::Cheat cheat;
                        if(port3ds::Engine::parse_cheat(code.c_str(),cheat)){say(engine.cheat(cheat)?"Cheat enabled":"Cheat failed");menu=Menu::none;}
                        else pause.notice("Cheat code","Unknown cheat code",Menu::options);
                        break;
                    }
                    case port3ds::OptionsMenu::Result::developer:menu=Menu::dev;break;
                    default:break;
                    }
                    return;
                case Menu::dev:
                    switch(id-Pause::dev_first){
                    case 0:menu=Menu::scenarios;break;
                    case 1:menu=Menu::ai_tests;break;
                    case 2:auto_camera=!auto_camera;break;
                    case 3:toggle_log();break;
                    case 4:pending_load=true;pending_restore=false;menu=Menu::none;break;
                    case 5:engine.set_fog_enabled(!engine.fog_enabled());break;
                    default:break;
                    }
                    return;
                case Menu::ai_tests:case Menu::scenarios:case Menu::legacy:{
                    if(id==Pause::close){menu=Pause::back(menu);return;}
                    const unsigned row=unsigned(id-Pause::rows);
                    if(menu==Menu::ai_tests){
                        if(row>=port3ds::ai_observer_tests.size())return;
                        const auto& test=port3ds::ai_observer_tests[row];
                        scenario=test.scenario;launch_scenario=int(scenario);match_setup=test.match();launch_map=test.map_path(front.base);pending_load=true;menu=Menu::none;
                        return;
                    }
                    const auto& list=Pause::scenario_list(menu==Menu::legacy);
                    if(row<list.size())run_scenario(list[row].second);else menu=Menu::legacy;
                    return;
                }
                case Menu::notice:menu=pause.notice_back;return;
                case Menu::result:
                    if(pause.select_tab(a))return;
                    if(id==port3ds::MenuPage::tabs_ok){if(context.defeat || context.save_failed)pause.ui.direction(2);else close_result(1);}
                    else if(id>=Pause::result_first && id<=Pause::result_third)close_result(unsigned(id-Pause::result_first));
                    return;
                default:return;
                }
            };
            auto click_unit=[&](bool select_only){const int x=controls.world_x(),y=controls.world_y();
                const auto own=engine.own_unit_at(x,y);const auto selected=engine.selection_summary();
                if(shift && selected.count && selected.own){
                    // Shift of the Mac: change the group, or queue another order.
                    if(own){if(!tactics.pick_building(x,y,false,true))engine.toggle_select(x,y);tactics.reset_focus();}
                    else if(tactics.context(x,y,true))acknowledge(0);
                }else if(double_click.tap(own,now)){
                    if(!tactics.pick_building(x,y,true,false))engine.select_similar(x,y,int(controls.camera_x),int(controls.camera_y),view_width,view_height);
                    tactics.reset_focus();
                }else if(select_only){engine.select(x,y);tactics.reset_focus();}
                else if(!own && selected.own && selected.count){if(tactics.context(x,y,false))acknowledge(0);}
                else if(own && tactics.builder_at_work(x,y)){engine.select(x,y);tactics.reset_focus();} // The SCV on the site needs no help.
                else {engine.activate(x,y,true);if(own)tactics.reset_focus();}
                action=engine.command_status();ability_page=0;choice=0;production_focus=false;member_page=0;
            };
            // The order at the pointer, or at a point touched on the minimap.
            auto issue_target=[&](int x,int y){
                using K=port3ds::OptionKind;
                const auto code=placing?placing_code:target_code;
                const bool repeat=placing && tactics.keeps_placing(code),queue=shift && (!placing || repeat);
                const bool march=code==port3ds::option_code(K::order,6) || code==port3ds::option_code(K::order,14);
                const bool ok=worker_route?tactics.worker_rally(x,y,queue):tactics.perform(code,x,y,queue,march);
                if(ok && !placing && !worker_route)acknowledge(code);
                if(!ok && !tactics.advise(code) && engine.command_status()[0])say(engine.command_status());
                if(ok && !(queue && (repeat || !placing)))placing=attacking=worker_route=false;
                action=engine.command_status();
            };
            // The touch card of an empty selection.
            auto quick_command=[&](unsigned slot){
                int x=0,y=0;bool moved=false;
                const int cx=int(controls.camera_x),cy=int(controls.camera_y);
                if(slot==0){engine.select_area(cx,cy,view_width,view_height);tactics.limit_buildings();}
                else if(slot==1)engine.select_army(cx,cy,view_width,view_height);
                else if(slot==2)engine.select_workers(cx,cy,view_width,view_height);
                else moved=tactics.next_event(x,y);
                tactics.reset_focus();ability_page=0;choice=0;rows_revision=~u64(0);
                if(moved){controls.center_camera(x,y);camera_manual_until=now+8000000;}
            };
            if(watching){
                if(down&KEY_B){return_custom=true;break;}
                if((down&KEY_DRIGHT) && replay_speed<8){replay_speed*=2;next_text=0;}
                if((down&KEY_DLEFT) && replay_speed>1){replay_speed/=2;next_text=0;}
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
            if(shift && (down&~(KEY_SELECT|KEY_CPAD_UP|KEY_CPAD_DOWN|KEY_CPAD_LEFT|KEY_CPAD_RIGHT)))select_used=true;
            if(down&KEY_SELECT)select_used=false;
            const auto jump=[&](int x,int y){controls.center_camera(x,y);camera_manual_until=now+8000000;};
            const auto fresh=[&]{placing=attacking=worker_route=false;ability_page=0;choice=0;member_page=0;production_focus=false;rows_revision=~u64(0);};
            port3ds::InputFrame frame;
            frame.a=down&KEY_A; frame.b=down&KEY_B; frame.x=down&KEY_X; frame.y=down&KEY_Y;
            if(overlay(menu)){frame.x=frame.y=false;}
            frame.start=down&KEY_START;frame.l=held&KEY_L; frame.r=held&KEY_R;frame.l_pressed=down&KEY_L;frame.r_pressed=down&KEY_R; if(overlay(menu))frame.r=frame.l=false; frame.time=now;
            // SELECT is the Shift key of the Mac; on its own it takes everyone.
            frame.select=(hidKeysUp()&KEY_SELECT) && !select_used && menu==Menu::none && !result_shown;
            if(hidKeysUp()&KEY_SELECT)select_used=true;
            const bool chord=shoulders.read(held&KEY_L,held&KEY_R,(held&KEY_SELECT) || (down&~(KEY_L|KEY_R|KEY_SELECT)));
            if((held&KEY_L) && (held&KEY_R))frame.l_pressed=frame.r_pressed=false;
            if(chord && !overlay(menu))frame.l=frame.r=frame.l_pressed=true;
            // Menus repeat a held direction and take it from the stick as well.
            const int menu_step=overlay(menu)?pause.ui.keys.step(menu_direction(circle),ui_seconds):-1;
            if(overlay(menu))frame.direction=-1; else if(down&KEY_DUP) frame.direction=0; else if(down&KEY_DRIGHT) frame.direction=1;
            else if(down&KEY_DDOWN) frame.direction=2; else if(down&KEY_DLEFT) frame.direction=3;
            const bool direct_production=menu==Menu::none && !placing && !attacking && engine.selection_summary().production;
            if(shift && menu==Menu::none && !placing && !attacking && !(frame.l && frame.r)){
                int x=0,y=0;bool used=true,moved=false;
                if(frame.direction>=0){engine.desktop_edit(port3ds::Engine::add_group,unsigned(frame.direction));say("Added to group");}
                else if(frame.b)moved=tactics.next_event(x,y);
                else if(direct_production)used=false; // SELECT + a card key trains five.
                else if(frame.x){moved=tactics.next_idle_worker(x,y);fresh();}
                else if(frame.y){if(tactics.whole_army())fresh();}
                else if(frame.l_pressed){moved=tactics.idle_production(x,y);fresh();}
                else if(frame.r_pressed){if(!tactics.cycle_type())moved=tactics.next_base(x,y);rows_revision=~u64(0);ability_page=0;}
                else used=false;
                if(moved)jump(x,y);
                if(used){drag_pending=drag_box=false;double_click.reset();frame=port3ds::InputFrame{};frame.time=now;}
            }
            if(menu==Menu::none && !placing && !attacking && !frame.l && !frame.r && frame.a && (!engine.selection_summary().count || shift)){drag_pending=true;drag_box=false;drag_x=controls.world_x();drag_y=controls.world_y();frame.a=false;}
            if(drag_pending){
                frame.a=false;
                if(std::abs(controls.world_x()-drag_x)+std::abs(controls.world_y()-drag_y)>7)drag_box=true;
                if(hidKeysUp()&KEY_A){
                    const int x=std::min(drag_x,controls.world_x()),y=std::min(drag_y,controls.world_y()),w=std::abs(drag_x-controls.world_x()),h=std::abs(drag_y-controls.world_y());
                    if(drag_box){
                        if(!tactics.pick_area(x,y,w,h,shift)){
                            // SELECT keeps the squad and adds the box to it.
                            static unsigned kept[port3ds::Engine::unit_capacity];std::size_t old=0;
                            if(shift && !engine.selection_summary().production){old=engine.selected_units(selected_units,port3ds::Engine::unit_capacity);for(std::size_t i=0;i<old;++i)kept[i]=selected_units[i].owner==0?selected_units[i].member_id:0;}
                            engine.select_area(x,y,w,h);
                            for(std::size_t i=0;i<old;++i)if(kept[i])engine.desktop_edit(port3ds::Engine::append_id,kept[i]);
                        }
                        tactics.limit_buildings();tactics.reset_focus();fresh();
                    }else click_unit(!shift);
                    drag_pending=drag_box=false;
                }
            }
            if(!direct_production)production_focus=false;
            if(std::abs(circle.dx)>20 || std::abs(circle.dy)>20)production_focus=false;
            const bool world_shortcut=direct_production && (frame.select || (frame.direction>=0 && (frame.l || frame.r)));
            const auto event=input.read(frame,!world_shortcut && (menu!=Menu::none || direct_production),!world_shortcut && (menu==Menu::catalogue || direct_production));
            using I=port3ds::InputAction;
            if(event.action!=I::none && event.action!=I::confirm){drag_pending=drag_box=false;double_click.reset();}
            const bool was_overlay=overlay(menu);
            if(direct_production && (event.action==I::hotkey || event.action==I::previous || event.action==I::next || (event.action==I::confirm && production_focus)))refresh_world();
            if(was_overlay && (down&(KEY_A|KEY_B|KEY_TOUCH|KEY_START)))cue(Cue::click);
            if(was_overlay && (down&(KEY_L|KEY_R)))menu_action(pause.ui.shoulder(down&KEY_R));
            if(menu==Menu::result && (down&KEY_Y)){context.chart=!context.chart;pause.bars=0;cue(Cue::click);}
            if(menu==Menu::result && (down&KEY_X) && (context.defeat || context.save_failed) && !context.replay_saved){
                cue(Cue::click);context.replay_saved=save_replay();
                if(!context.replay_saved)pause.notice("Save Replay",engine.error(),Menu::result);
            }
            if(was_overlay && menu_step>=0){menu_action(pause.ui.direction(unsigned(menu_step)));if(menu==Menu::saves)pause.saves.follow(pause.ui.hover);}
            switch(event.action) {
            case I::system:
                if(result_shown){menu=Menu::result;break;}
                if(menu==Menu::options)apply_options();
                menu=overlay(menu)?Menu::none:Menu::system;choice=0;break;
            case I::cancel:
                if(menu==Menu::result){if(pause.ui.phase==port3ds::MenuUi::idle)close_result(context.defeat?2:1);break;}
                if(was_overlay){menu_back();break;}
                if(menu!=Menu::none || placing || attacking) { menu=Menu::none;placing=attacking=worker_route=false;action="Action cancelled"; }
                else { engine.clear_selection();tactics.reset_focus();action="Selection cleared"; }
                break;
            case I::army: engine.select_army(controls.camera_x,controls.camera_y,view_width,view_height);tactics.reset_focus();fresh();menu=Menu::none;break;
            case I::workers: engine.select_workers(int(controls.camera_x),int(controls.camera_y),view_width,view_height);tactics.reset_focus();fresh();menu=Menu::none;break;
            case I::all:engine.select_area(int(controls.camera_x),int(controls.camera_y),view_width,view_height);tactics.limit_buildings();tactics.reset_focus();fresh();menu=Menu::none;break;
            case I::patrol:case I::stop:case I::attack:{port3ds::MenuOption movement[4];tactics.with([&]{engine.movement_options(movement);});use_option(movement[event.action==I::patrol?1:event.action==I::stop?2:3]);break;}
            case I::hotkey:
                if((menu==Menu::catalogue || direct_production) && event.slot<option_count)
                    use_option(option_rows[event.slot]);
                break;
            case I::power:placing=attacking=worker_route=false;refresh_world();if(event.slot<5 && option_rows[4+event.slot].label[0])use_option(option_rows[4+event.slot]);break;
            case I::confirm:
                if(direct_production && production_focus){if(choice>=option_count)choice=0;if(option_count)use_option(option_rows[choice]);}
                else if(was_overlay)menu_action(pause.ui.confirm());
                else if(menu==Menu::catalogue){refresh_catalogue();if(choice<option_count)use_option(option_rows[choice]);else menu=Menu::none;}
                else if(placing || attacking)issue_target(controls.world_x(),controls.world_y());
                else click_unit(false);
                break;
            case I::previous:case I::next:
                if(was_overlay)break;
                if(direct_production)production_focus=true;
                if(option_count)choice=port3ds::CommandGrid::move(choice,event.slot,option_count);
                break;
            case I::store: engine.store_group(event.slot);say("Group saved");break;
            case I::recall: {
                int x=0,y=0;
                if(engine.recall_group(event.slot,&x,&y)) {
                    if(event.center)jump(x,y);
                    tactics.reset_focus();fresh();
                } else say("Group is empty");
                break;
            }
            default: break;
            }
            // The card answers when the stylus leaves it; holding explains.
            touchPosition t{};if(held&KEY_TOUCH)hidTouchRead(&t);
            if(overlay(menu)){
                card_touch=-1;
                if(was_overlay && (held&KEY_TOUCH))menu_action(pause.ui.touch(t.px,t.py,!(down&KEY_TOUCH)));
            }else{
                if(menu==Menu::none)refresh_world();
                const bool quick=menu==Menu::none && !engine.selection_summary().count;
                const auto rects=controls.minimap_bounds();
                const bool on_map=(held&KEY_TOUCH) && t.px>=rects.x && t.px<rects.x+rects.w && t.py>=rects.y && t.py<rects.y+rects.h;
                const auto card_hit=[&]{return quick?port3ds::quick_hit(t.px,t.py):port3ds::CommandGrid::hit(t.px,t.py,9);};
                if(card_touch>=0 && (held&KEY_TOUCH)){
                    if(card_hit()!=card_touch || (!quick && (card_touch>=int(option_count) || option_rows[card_touch].code!=card_code))){card_touch=-1;tip={};}
                    else if(!quick && now-card_time>450000){
                        const auto& option=option_rows[card_touch];
                        if(tip.empty() || now>=tip_until){tip=tactics.describe(option);tip_until=now+500000;}
                        tip_until=std::max(tip_until,now+100000);
                        if((down&KEY_SELECT) && tactics.toggle_automatic(option.code)){select_used=true;rows_revision=~u64(0);}
                    }
                }else if(card_touch>=0){
                    const int hit=card_touch;card_touch=-1;
                    if(now-card_time<=450000){
                        tip={};choice=unsigned(hit);
                        if(quick)quick_command(unsigned(hit));
                        else if(hit<int(option_count) && option_rows[hit].code==card_code)use_option(option_rows[hit]);
                    }
                    tip={};
                }
                if(!(held&KEY_TOUCH))map_button=-1;
                if(down&KEY_TOUCH){
                    const int hit=card_hit();
                    if(port3ds::HudLayout::terrain().hit(t.px,t.py)){map_button=0;minimap_terrain=!minimap_terrain;}
                    else if(port3ds::HudLayout::alliance().hit(t.px,t.py) && !watching){
                        map_button=1;
                        // Opened from here, the window returns to the battle.
                        if(context.players.empty())say(port3ds::campaign::index(scenario)<port3ds::campaign::count?"Alliances are fixed in this mission":"No computers to ally with");
                        else{alliances_only=true;menu=Menu::alliances;}
                    }
                    else if(hit>=0 && (quick?hit<int(port3ds::quick_count):hit<int(option_count) && option_rows[hit].label[0])){card_touch=hit;card_time=now;card_code=option_rows[hit].code;}
                    else if(on_map){
                        int x,y;controls.minimap_world(t.px,t.py,x,y);
                        if(attacking)issue_target(x,y);
                        else if(shift && engine.selection_summary().own){if(tactics.context(x,y,false))acknowledge(0);}
                    }else{
                        port3ds::SelectionInfo info;tactics.with([&]{info=engine.selection_info();});
                        const int production=port3ds::ProductionPanel::hit(t.px,t.py,info);
                        port3ds::Tactics::Passenger cargo[8];const unsigned loaded=tactics.passengers(cargo,8);
                        int passenger=-1;for(unsigned i=0;i<loaded;++i)if(port3ds::HudLayout::cargo(i).hit(t.px,t.py))passenger=int(i);
                        const unsigned total=unsigned(engine.selected_units(selected_units,port3ds::Engine::unit_capacity));
                        if(total>1){
                            const auto cards=port3ds::HudLayout::selection_cards(total);
                            const unsigned first=port3ds::HudLayout::page_first(member_page,total);
                            for(unsigned slot=0;slot<port3ds::HudLayout::selection_slots;++slot)if(port3ds::HudLayout::selection(slot).hit(t.px,t.py)){
                                if(slot==cards && total>cards){++member_page;break;}
                                if(first+slot>=total || slot>=cards)break;
                                const auto id=selected_units[first+slot].member_id;
                                placing=attacking=worker_route=false;rows_revision=~u64(0);ability_page=0;
                                if(shift)engine.desktop_edit(port3ds::Engine::remove_id,id);
                                else if(id==member_last && now-member_time<=350000){tactics.reset_focus();engine.select_member(id,false,true);member_page=0;}
                                else tactics.toggle_member(id);
                                member_last=id;member_time=now;break;
                            }
                        }else if(production>=0){if(!engine.cancel_selected_work(unsigned(production)))say(engine.command_status());}
                        else if(passenger>=0)tactics.drop_passenger(unsigned(passenger));
                        else if(port3ds::HudLayout::portrait().hit(t.px,t.py) && total){controls.center_camera(selected_units[0].x,selected_units[0].y);camera_manual_until=now+8000000;}
                    }
                }
                if((held&KEY_TOUCH) && card_touch<0 && on_map && !attacking && !(shift && engine.selection_summary().own)){
                    const auto alert=engine.latest_alert();
                    const bool on_alert=alert.frame && engine.frame()-alert.frame<24*10 &&
                        std::abs(t.px-(rects.x+alert.x*rects.w/controls.map_width()))<7 &&
                        std::abs(t.py-(rects.y+alert.y*rects.h/controls.map_height()))<7;
                    if(controls.minimap_touch(t.px,t.py)){if(on_alert)controls.center_camera(alert.x,alert.y);camera_manual_until=now+8000000;}
                }
            }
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
            const unsigned tick_limit=watching && replay_speed>2?replay_speed:scheduler.backlog()>=2?4:2;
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
            tactics.tick(sample_time);
            if(frame_ticks)tactics.sample(scores);
            {std::string text;if(tactics.message(text))say(std::move(text));}
            const auto state=engine.snapshot(log && sample_time-interval>=1000000,false);
            if(!paused && state.observer && auto_camera && now>=camera_manual_until) {
                int x=0,y=0; if(engine.observer_focus(x,y)) controls.follow(x,y,ui_seconds);
            }
            if(!paused){int x=0,y=0;if(engine.cinematic_focus(x,y))controls.follow(x,y,ui_seconds);}
            if(state.scripted && state.mission_camera_serial!=mission_camera_serial){controls.focus(state.mission_camera_x,state.mission_camera_y);mission_camera_serial=state.mission_camera_serial;}
            if(watching && engine.replay_finished())paused=true;
            if(!watching && state.winner>=0 && !result_shown) {
                context.defeat=state.campaign && state.winner!=0;
                context.save_failed=state.campaign && state.winner==0 && !front.complete_mission(scenario,engine.snapshot(false).next_scenario);
                context.result_title=state.observer?(state.winner==0?"Red wins":state.winner==1?"Blue wins":state.winner==2?"Green wins":"Battle finished"):(state.winner==0?"Victory!":state.winner==int(port3ds::lobby_slots)?"Draw":"Defeat");
                context.replay_saved=options.auto_replay && !state.observer && save_replay();
                tactics.sample(scores,true);
                tactics.score(scores,engine.snapshot(),options.name,port3ds::campaign::index(scenario),engine.action_count());
                result_shown=true;paused=true;scheduler.reset();menu=Menu::result;pause.ui=port3ds::MenuUi{};dim=0;
                pause.result_tab=0;pause.bars=0;
                // Result pages replace the world: free its linear textures and
                // PCM before allocating the two native-resolution result pages.
                radio_queue.clear();sound.unload();graphics.clear();hud_art.clear();presentation_art.clear();
                const bool result_ok=result_art.load(root,state.human_race,state.winner==0);
                C2D_Prepare();
                load_stage(scenario,result_ok?"result-art-ready":"result-art-off");
            }
            port3ds::SoundEvent sound_events[256];
            const auto sound_count=radio_queue.take(sound_events,engine.drain_sounds(sound_events,256));
            if(const auto* line=radio_queue.next(now,paused,[&](unsigned id){return sound.length_ms(id);})){
                spoken=engine.campaign_line(line->line);
                sound.update(line,1,0,0,paused);
            }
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
                if(options.frame_rate==1)render_interval=1;
                else if(options.frame_rate==2)render_interval=2;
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
            const float menu_dt=std::min<u64>(elapsed,50000)/1000000.f;
            const bool show_pause=overlay(menu) && menu!=Menu::result;
            if(overlay(menu)){
                context.auto_camera=auto_camera;context.logging=bool(log);context.fog=engine.fog_enabled();
                for(auto p:context.players)context.allied[p]=tactics.allied(p);
            }
            pause.ui.show(pause.build(options,context));
            pause.ui.advance(menu_dt);
            if(menu==Menu::result && pause.ui.phase==port3ds::MenuUi::idle)pause.bars=std::min(1.f,pause.bars+menu_dt/.7f);
            if(pause.ui.cue)cue(pause.ui.cue==1?Cue::enter:pause.ui.cue==2?Cue::leave:Cue::hover);
            pause.ui.cue=0;
            const float dim_before=dim;
            dim=show_pause?std::min(1.f,dim+menu_dt/.3f):std::max(0.f,dim-menu_dt/.25f);
            const bool pause_visible=menu!=Menu::result && (dim>0 || pause.ui.shown().key);
            if(dim_before>0 && dim<=0)redraw.reset();
            if(!tip.empty() && card_touch<0 && sample_time>=tip_until){tip={};redraw.reset();}
            if (sample_time >= next_text || down) {
                char error[220];
                C2D_TextBufClear(text_buf);
                if(menu==Menu::catalogue)choice=std::min(choice,option_count?option_count-1:0u);
                std::snprintf(error, sizeof error, "%s\n%.100s", action, !engine.ready()?engine.error():!sound_stats.ready ? sound.error() : graphics.ready() ? engine.error() : graphics.error());
                C2D_TextParse(&message, text_buf, error); C2D_TextOptimize(&message);
                char values[3][32];
                std::snprintf(values[0],sizeof values[0],"%d",state.minerals);
                std::snprintf(values[1],sizeof values[1],"%d",state.gas);
                std::snprintf(values[2],sizeof values[2],"%d/%d",state.supply,state.supply_max);
                for(unsigned i=0;i<3;++i){C2D_TextParse(&resource_values[i],text_buf,values[i]);C2D_TextOptimize(&resource_values[i]);}
                next_text = sample_time + 250000;
            }
            port3ds::SpriteView portrait{};
            const auto& transmission=engine.campaign_transmission();
            if(options.portraits && menu!=Menu::result){
                if(!watching)tactics.with([&]{portrait=engine.portrait();});
            }
            const port3ds::RedrawGate::View redraw_view{engine.view_revision(),controls.camera_x,controls.camera_y,controls.zoom(),
                controls.cursor_x,controls.cursor_y,
                unsigned(menu)|choice<<5|ability_page<<11|catalogue_page<<15|unsigned(option_page)<<19|unsigned(production_focus)<<24|
                unsigned(placing)<<25|unsigned(attacking)<<26|unsigned(paused)<<27 ^ (tactics.focused()*2654435761u+unsigned(tactics.active_type()+1)*40503u+member_page*97u+replay_speed)};
            const bool must_draw=pause_visible || menu==Menu::result || overlay(menu) || pending_load || warming || !engine.ready() || !graphics.ready();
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
            metal.service();
            const u64 render_begin=log?now_us():0;
            if(menu!=Menu::result && marker_revision!=engine.view_revision()){
                marker_count=engine.visible_markers(units,unit_view_capacity);
                marker_revision=engine.view_revision();
            }
            const auto count=menu==Menu::result?0:marker_count;
            const auto group_count=menu==Menu::result?0:engine.selected_units(selected_units,port3ds::Engine::unit_capacity);
            // Life bars of every unit in view, as chosen in the options.
            std::size_t health_count=0;
            if(options.gameplay.health%3 && !watching && menu!=Menu::result){
                if(health_units.empty())health_units.resize(port3ds::Engine::unit_capacity);
                const auto all=engine.visible_units(health_units.data(),health_units.size());
                for(std::size_t i=0;i<all;++i){
                    const auto& u=health_units[i];
                    if(u.selected || u.max_hp<=0 || u.x<int(controls.camera_x)-80 || u.y<int(controls.camera_y)-80 || u.x>int(controls.camera_x)+view_width+80 || u.y>int(controls.camera_y)+view_height+80)continue;
                    if(options.gameplay.health==1 && u.hp>=u.max_hp && u.shields>=u.max_shields)continue;
                    if(health_count!=i)health_units[health_count]=u;
                    ++health_count;
                }
            }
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
                port3ds::draw_result_top(result_art,state,pause,context,scores,hud_buf);
                C2D_TargetClear(bottom,bg);C2D_SceneBegin(bottom);
                port3ds::draw_result_bottom(result_art,pause,hud_buf);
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
            marks.clear();
            tactics.waypoints(marks);
            const unsigned placing_type=placing?(static_cast<port3ds::OptionKind>(placing_code>>16)==port3ds::OptionKind::land?engine.selection_info().type:placing_code&65535):~0u;
            tactics.power(placing_type,marks);
            if(attacking && !worker_route)tactics.aim(target_code,controls.world_x(),controls.world_y(),marks);
            port3ds::draw_marks(tactics.marks(),controls.camera_x,controls.camera_y,view_width,view_height);
            port3ds::draw_marks(marks,controls.camera_x,controls.camera_y,view_width,view_height);
            bool site_valid=false;const char* site_note=nullptr;
            if(placing) {
                const auto site=get_placement(placing_type,controls.world_x(),controls.world_y());
                site_valid=site.valid;
                port3ds::SpriteView ghost;
                if(tactics.ghost(placing_type,site,ghost))graphics.sprites(&ghost,1,controls.camera_x,controls.camera_y,engine);
                if(site.width && options.gameplay[port3ds::Gameplay::Grid])port3ds::draw_site_grid(site,controls.camera_x,controls.camera_y);
                marks.clear();
                site_note=tactics.site(placing_type,site,marks);
                port3ds::draw_marks(marks,controls.camera_x,controls.camera_y,view_width,view_height);
                marks.clear();
            }
            if(marker_since){
                port3ds::SpriteView order;
                if(tactics.marker(marker_x,marker_y,now-marker_since,order))graphics.sprites(&order,1,controls.camera_x,controls.camera_y,engine);
                else marker_since=0;
            }
            if(drag_pending && drag_box)port3ds::ui_border({int(std::min(drag_x,controls.world_x())-controls.camera_x),int(std::min(drag_y,controls.world_y())-controls.camera_y),std::abs(drag_x-controls.world_x()),std::abs(drag_y-controls.world_y())},green);
            if (controls.zoom()!=1.0f) {
                C2D_Flush();
                C2D_ViewReset();
            }
            // Labels and bars keep their size when the battlefield is drawn smaller.
            port3ds::draw_labels(tactics.marks(),controls.camera_x,controls.camera_y,controls.zoom(),hud_buf);
            port3ds::draw_labels(marks,controls.camera_x,controls.camera_y,controls.zoom(),hud_buf);
            if(options.gameplay.health<3)for(std::size_t i=0;i<group_count;++i)if(selected_units[i].max_hp>0)
                port3ds::draw_unit_bars(selected_units[i],controls.camera_x,controls.camera_y,graphics,engine,controls.zoom());
            for(std::size_t i=0;i<health_count;++i)
                port3ds::draw_unit_bars(health_units[i],controls.camera_x,controls.camera_y,graphics,engine,controls.zoom());
            const float cx = controls.cursor_x, cy = controls.cursor_y;
            // Someone speaking has the upper edge alone: the words need the room.
            const bool voiced=radio_queue.speaking();
            const auto& line=radio_queue.line();
            const bool talking=state.scripted && (voiced?!spoken.empty():!transmission.empty() && !radio_queue.heard(state.radio_serial));
            if(talking){
                const int face=options.portraits?engine.speaker_portrait_id(voiced?line.speaker:state.speaker):-1;
                radio.set(voiced?spoken:transmission,voiced?line.serial:state.radio_serial,face>=0,voiced?line.duration*24/1000:state.radio_frames,now);
                if(face>=0)speaker_portrait.draw(root,unsigned(face),true,(now-radio.since)/1000,8,6);
                radio.draw(face>=0,now,hud_buf);
            }else{
                radio.clear();
                const int amounts[]={state.minerals,state.gas};char supply[16];
                std::snprintf(supply,sizeof supply,"%d/%d",state.supply,state.supply_max);
                port3ds::draw_resources(engine,graphics,hud_buf,amounts,supply);
            }
            if(!watching && dim<=0){
                if(!talking)port3ds::draw_management(tactics,engine,graphics,hud_buf);
                if(options.gameplay[port3ds::Gameplay::Alerts])port3ds::draw_notices(tactics,now,hud_buf);
            }
            if(!pending_load && engine.ready() && dim<=0){
                const char* note=now<toast_until?toast.c_str():site_note?site_note:placing || attacking?action:nullptr;
                if(!tip.empty())port3ds::draw_tip(tip,graphics,engine,hud_buf,220);
                else if(note && *note){
                    const float w=std::min(384.f,port3ds::ui_width(port3ds::text_scratch(),note,.46f));
                    C2D_DrawRectSolid(196-w/2,184,0,w+8,17,C2D_Color32(3,7,18,170));
                    port3ds::ui_text(hud_buf,note,200,185,.46f,port3ds::ink::rgb(0xf0d050),true);
                }
            }
            if(pending_load || !engine.ready())C2D_DrawText(&message,C2D_WithColor|C2D_WordWrap,8,204,0,.46f,.46f,white,384.f);
            auto cursor=engine.cursor_kind(controls.world_x(),controls.world_y(),attacking);
            if(menu!=Menu::none)cursor=port3ds::CursorKind::arrow;
            else if(placing){const auto site=get_placement(placing_code&65535,controls.world_x(),controls.world_y());cursor=site.valid?port3ds::CursorKind::target:port3ds::CursorKind::target_enemy;}
            else {const auto edge=port3ds::edge_cursor(cx,cy,circle.dx,circle.dy);if(edge!=port3ds::CursorKind::arrow)cursor=edge;}
            if(cursor!=shown_cursor){shown_cursor=cursor;cursor_since=now;}
            if(!overlay(menu) && !graphics.cursor(engine.cursor_image(cursor,now-cursor_since),cx,cy,engine)){
                C2D_DrawLine(cx-6,cy,green,cx+6,cy,green,2,0);C2D_DrawLine(cx,cy-6,green,cx,cy+6,green,2,0);
            }
            if(dim>0){
                const float ease=1-(1-dim)*(1-dim)*(1-dim);
                C2D_DrawRectSolid(0,0,0,400,240,C2D_Color32(0,0,0,int(135*ease)));
                const auto& objectives=engine.campaign_objectives();
                static const std::string melee="Destroy all enemy buildings.";
                static const std::string scripted="Follow the mission instructions.";
                objectives_panel.draw(objectives.empty()?(state.scripted?scripted:melee):objectives,hud_buf,int((1-ease)*240));
            }
            if(draw_panel){
            C2D_TargetClear(bottom, bg); C2D_SceneBegin(bottom);
            hud_art.draw("hud",0,0);
            char clock[20];const unsigned seconds=state.countdown_active?state.countdown_seconds:state.frame/24;std::snprintf(clock,sizeof clock,"%s%02lu:%02lu",state.countdown_active?"T-":"",static_cast<unsigned long>(seconds/60),static_cast<unsigned long>(seconds%60));
            const auto clock_rect=port3ds::HudLayout::clock();
            clock_text.draw(clock,clock_rect.x+clock_rect.w/2.f,clock_rect.y+clock_rect.h/2.f+1.5f,.47f,white,true);
            if(watching){
                {char speed[24];std::snprintf(speed,sizeof speed,replay_speed>1?"REPLAY x%u":"REPLAY",replay_speed);
                replay_title.draw(engine.replay_finished()?"REPLAY ENDED":paused?"PAUSED":speed,212,42,.42f,white,true);}
                if(!engine.replay_finished())
                    replay_action.draw(paused?"START: Play":"START: Pause",212,72,.42f,white,true);
                replay_exit.draw("B: Exit",212,96,.42f,white,true);
            }
            if(!watching && menu==Menu::none)refresh_world();
            if(!watching && menu==Menu::catalogue)refresh_catalogue();
            if(!watching && (menu==Menu::none || menu==Menu::catalogue)){
                const bool production=menu==Menu::catalogue || engine.selection_summary().production;
                for(unsigned i=0;i<option_count;++i){if(!option_rows[i].label[0])continue;auto cell=port3ds::CommandGrid::cell(i);
                    const bool pressed=card_touch==int(i);
                    if(option_rows[i].icon==port3ds::next_icon)port3ds::chevron(cell.x+18+pressed,cell.y+17+pressed,true,port3ds::ink::arrow);
                    else{
                        // Icons differ in size; each sits in the middle, above its key.
                        const auto icon=engine.command_icon(option_rows[i].icon,option_rows[i].enabled);
                        const auto size=engine.sprite_info(icon.image,icon.frame);
                        const int dx=size.valid?std::max(0,(36-int(size.width))/2):0,dy=size.valid?std::max(0,(30-int(size.height))/2):0;
                        graphics.ui_image(icon,cell.x+dx+pressed,cell.y+dy+pressed,1,engine);
                    }
                    const bool focus=(menu==Menu::catalogue || (production_focus && production)) && i==choice;
                    port3ds::hud_edge({cell.x,cell.y,36,34},focus || pressed);
                    if(!state.observer)port3ds::draw_cue(tactics.cue(option_rows[i].code),cell.x,cell.y,36,34,hud_buf);
                    hud_art.draw_command_badge(production,i,cell.x+18,port3ds::CommandGrid::badge_y(i));
                }
            }
            if(!watching && menu==Menu::none && !state.selected && !state.observer)
                port3ds::draw_quick_card(hud_buf,card_touch);
            port3ds::SelectionInfo selected_info;tactics.with([&]{selected_info=engine.selection_info();});
            if(group_count==1 && selected_info.count==1){
                port3ds::draw_selection_info(selected_info,graphics,engine,hud_art);
                port3ds::Tactics::Passenger cargo[8];const unsigned loaded=tactics.passengers(cargo,8);
                for(unsigned i=0;i<loaded;++i)port3ds::draw_cargo(cargo[i],port3ds::HudLayout::cargo(i),graphics,engine);
            }
            if(state.observer && !selected_info.count){
                int y=156,x=12;for(unsigned p=0;p<3;++p,x+=72)if(state.players[p].ai){const auto& side=state.players[p];char row[80];std::snprintf(row,sizeof row,"AI %u %s\nScout %u\nCast %u Drop %u",p+1,side.difficulty==port3ds::AiDifficulty::medium?"M":"E",side.scouts,side.casts,side.drop_units);port3ds::panel_text(hud_art,row,x,y,'W',70);}
            }
            if(group_count>1){
                const auto cards=port3ds::HudLayout::selection_cards(group_count);
                const unsigned first=port3ds::HudLayout::page_first(member_page,unsigned(group_count));
                for(unsigned slot=0;slot<cards && first+slot<group_count;++slot){
                    const auto& u=selected_units[first+slot];const auto cell=port3ds::HudLayout::selection(slot);
                    port3ds::draw_group_wireframe(u,graphics,engine,cell);
                    if((tactics.focused() && tactics.focused()==u.member_id) || tactics.active_type()==int(u.type))port3ds::hud_edge({cell.x,cell.y,cell.w,cell.h},true);
                    if(const unsigned queue=tactics.queue_length(u.member_id)){
                        C2D_DrawRectSolid(cell.x+cell.w-11,cell.y+cell.h-12,0,10,11,C2D_Color32(0,0,0,220));
                        port3ds::ui_text(hud_buf,std::to_string(queue).c_str(),cell.x+cell.w-6,cell.y+cell.h-13,.38f,port3ds::ink::rgb(0xf0d050),true);
                    }
                }
                if(group_count>cards){
                    const auto cell=port3ds::HudLayout::selection(cards);
                    char extra[12];std::snprintf(extra,sizeof extra,"+%u",unsigned(group_count-cards));
                    port3ds::ui_centered(hud_buf,extra,{cell.x,cell.y,cell.w,cell.h},.43f,green);
                }
            }
            if(portrait.image){
                const auto rect=port3ds::HudLayout::portrait();
                if(!console_portrait.draw(root,portrait.frame,false,now/1000,rect.x,rect.y)){
                    // The first frames, from a card without the full videos.
                    portrait.frame+=110*(1+(state.frame/3)%16);
                    graphics.ui_image(portrait,rect.x,rect.y,1,engine);
                }
            }
            const auto mini=controls.minimap_bounds();
            port3ds::draw_map_icon(port3ds::HudLayout::terrain(),false,minimap_terrain,map_button==0,true);
            port3ds::draw_map_icon(port3ds::HudLayout::alliance(),true,menu==Menu::alliances,map_button==1,!context.players.empty() && !watching);
            C2D_DrawRectSolid(mini.x, mini.y, 0, mini.w, mini.h, C2D_Color32(0,0,0,255));
            if(minimap_terrain)graphics.minimap(mini.x,mini.y,mini.w,mini.h);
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
            if(state.alert_frame && state.frame>=state.alert_frame && state.frame-state.alert_frame<24*10)port3ds::draw_alert({int(mini.x),int(mini.y),int(mini.w),int(mini.h)},mini.x+state.alert_x*sx,mini.y+state.alert_y*sy,state.frame-state.alert_frame);
            if(pause_visible){
                C2D_DrawRectSolid(0,0,0,320,240,C2D_Color32(0,0,0,int(165*dim)));
                port3ds::draw_menu(pause.ui,hud_buf,[]{});
            }
            } // Unchanged bottom screens keep their last picture.
            } // World and pause UI are replaced by the result screens.
            if((pending_load || warming) && !front.briefing_loading){
                C2D_SceneBegin(top);C2D_DrawRectSolid(0,0,0,400,240,C2D_Color32(0,0,0,255));
                C2D_SceneBegin(bottom);C2D_DrawRectSolid(0,0,0,320,240,C2D_Color32(0,0,0,255));
                port3ds::draw_loading("Loading");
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
    front.preview_dirty=true;
    if(front.dialog!=port3ds::Frontend::Dialog::error)front.dialog=port3ds::Frontend::Dialog::none;
    if(launch_scenario>=0 && match_setup.enabled && !match_setup.observer && !watching && front.dialog==port3ds::Frontend::Dialog::none)front.show_maps();
    if(finished_episode<port3ds::campaign::count)front.open_episode_complete(finished_episode);
    else if(return_episode<port3ds::campaign::count){
        const auto& ended=port3ds::campaign::missions[return_episode];
        front.open_episode(port3ds::campaign::opening(ended.brood,ended.race));
    }
    else if(continue_campaign<port3ds::campaign::count){front.brood=port3ds::campaign::missions[continue_campaign].brood;front.open_briefing(continue_campaign);}
    C2D_Prepare();
    }
    presentation_art.clear();
    cues.clear();
    if (R_SUCCEEDED(audio)) ndspExit();
    aptUnhook(&cookie);
    C2D_TextBufDelete(text_buf);
    metal.clear();C2D_Fini(); C3D_Fini(); gfxExit();
    return 0;
}

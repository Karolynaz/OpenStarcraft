// Engine definitions, included inside namespace port3ds after Impl is complete.
namespace {
bool checked_save(const char* path,savegame::Header& h,char* error,size_t capacity,bool verify_payload=true,std::vector<uint8_t>* map_payload=nullptr){
 auto fail=[&](const char* s){std::snprintf(error,capacity,"%s",s);return false;};FILE* file=std::fopen(path,"rb");if(!file)return fail("No saved game in this slot");
 bool ok=false;do{
  if(std::fread(h.bytes.data(),1,h.bytes.size(),file)!=h.bytes.size() || !h.supported_format()){fail("Unsupported or invalid save format");break;}
  const auto crc=h.field(28);h.field(28,0);const auto actual=savegame::hash(2166136261u,h.bytes.data(),h.bytes.size());h.field(28,crc);
  if(crc!=actual || h.field(1)>savegame::max_frames || h.field(2)>savegame::max_events || !h.field(3) || h.field(3)>savegame::max_map || h.field(4)>1 || (h.field(6)>15 && !campaign::scenario(h.field(6)))){fail("Invalid or damaged save metadata");break;}
  const auto info=h.info();
  const auto rules=savegame::rules(h);
  if(!savegame::valid_rules(rules,info.scenario) || (h.field(0)>=savegame::format_version && h.field(savegame::simulation_field)!=savegame::rules_version(rules))){
   fail("Save uses a different simulation version");break;
  }
  bool valid=unsigned(info.setup.difficulty)<=1 && info.setup.game_type<=2 && info.setup.minerals<=10000 && info.setup.start_slot<lobby_slots && info.setup.pace<=2;
  for(unsigned p=0;p<lobby_slots;++p)valid=valid && info.setup.races[p]>=-1 && info.setup.races[p]<=2 && info.setup.teams[p]<lobby_slots && info.setup.side_difficulty[p]>=-1 && info.setup.side_difficulty[p]<=1;
  for(float v:{info.view.camera_x,info.view.camera_y,info.view.cursor_x,info.view.cursor_y})valid=valid && std::isfinite(v) && std::abs(v)<1000000;
  if(!valid){fail("Invalid save settings");break;}
  const unsigned snapshot_size=h.field(savegame::snapshot_size_field);
  const unsigned snapshot_version=h.field(savegame::snapshot_version_field);
  if(snapshot_size>savegame::max_snapshot_size || bool(snapshot_size)!=bool(snapshot_version)){
   fail("Invalid mission snapshot size");break;
  }
  if(!verify_payload){
   const long size=long(savegame::header_size+h.journal_bytes()+snapshot_size);
   if(std::fseek(file,0,SEEK_END) || std::ftell(file)!=size){fail("Save file has an invalid length");break;}
   ok=true;break;
  }
  uint32_t digest=2166136261u;
  if(map_payload){
   try {map_payload->resize(h.field(3));}
   catch(const std::bad_alloc&){fail("Not enough memory for saved map");break;}
   if(std::fread(map_payload->data(),1,map_payload->size(),file)!=map_payload->size()){fail("Truncated saved map");break;}
   digest=savegame::hash(digest,map_payload->data(),map_payload->size());
  }else if(!savegame::copy(file,nullptr,h.field(3),&digest)){fail("Truncated saved map");break;}
  constexpr unsigned batch_size=4096/savegame::record_size;
  unsigned previous=0;
  unsigned char bytes[batch_size*savegame::record_size];
  for(unsigned remaining=h.field(2);remaining && valid;){
   const unsigned count=std::min(remaining,batch_size);
   const size_t length=count*savegame::record_size;
   if(std::fread(bytes,1,length,file)!=length){valid=false;break;}
   digest=savegame::hash(digest,bytes,length);
   for(unsigned i=0;i<count;++i){
    const auto r=savegame::decode(bytes+i*savegame::record_size);
    if(r.frame<previous || r.frame>h.field(1) || r.op<1 || r.op>savegame::last ||
       (r.op==savegame::alliance && (r.a<=0 || unsigned(r.a)>=lobby_slots || unsigned(r.b)>1)) ||
       ((r.op==savegame::store || r.op==savegame::recall) && unsigned(r.a)>=Engine::group_count) ||
       (r.op==savegame::command && ((unsigned(r.a)&~0x1ffu) || (unsigned(r.a)&0xffu)>unsigned(Command::context_engage)))){
     valid=false;break;
    }
    previous=r.frame;
   }
   remaining-=count;
  }
  if(!valid || !savegame::copy(file,nullptr,snapshot_size,&digest) || digest!=h.field(7) || std::fgetc(file)!=EOF || std::ferror(file)){fail("Save checksum failed or file truncated");break;}ok=true;
 }while(false);std::fclose(file);return ok;
}
}
bool Engine::inspect_save(const char* path,SaveInfo& info,char* error,size_t capacity){savegame::Header h;if(!checked_save(path,h,error,capacity))return false;info=h.info();return true;}
bool Engine::saved_map_info(const char* path,MapPreview& output){
 savegame::Header h;
 std::vector<uint8_t> bytes;
 char error[128]{};
 if(!checked_save(path,h,error,sizeof error,true,&bytes))return false;
 return map_preview_data(nullptr,h.field(4)?"map.chk":"map.scx",output,true,&bytes);
}
bool Engine::inspect_save_header(const char* path,SaveInfo& info,char* error,size_t capacity){
 savegame::Header h;
 if(!checked_save(path,h,error,capacity,false))return false;
 info=h.info();
 return true;
}
uint32_t Engine::state_digest() const {
 return state_digest(unsigned(impl_->initial_scenario));
}
uint32_t Engine::state_digest(unsigned campaign_identity,bool old_ai_digest,unsigned groups) const {
 if(!ready())return 0;const auto& st=impl_->player->st();const auto& f=impl_->player->funcs();uint32_t hash=2166136261u;auto add=[&](uint32_t v){unsigned char bytes[4];savegame::put(bytes,v);hash=savegame::hash(hash,bytes,4);};
 add(st.players[0].victory_state);const auto& campaign=impl_->sound->campaign;add(campaign.active);add(campaign.cinematic);add(campaign.objective);add(campaign.message);add(campaign.message_until);add(campaign.camera_serial);add(campaign.camera.x);add(campaign.camera.y);if(campaign.active){for(auto v:st.shared_vision)add(v);for(const auto& row:st.alliances)for(auto v:row)add(v);add(campaign_identity);add(campaign.next_scenario);add(uint32_t(campaign.countdown_frames));add(uint32_t(campaign.countdown_frames>>32));add(campaign.countdown_paused);add(campaign.countdown_active);for(auto v:campaign.switches)add(v);for(auto v:campaign.scores)add(v);for(const auto& row:campaign.deaths)for(auto v:row)add(v);for(const auto& row:campaign.kills)for(auto v:row)add(v);for(auto v:campaign.death_ids)add(v);add(campaign.ping_frame);add(campaign.ping.x);add(campaign.ping.y);impl_->sound->campaign_ai.digest(add,!old_ai_digest);}
 add(st.current_frame);add(st.lcg_rand_state);add(st.active_orders_size);add(st.active_bullets_size);add(st.active_thingies_size);add(impl_->fog);
 for(unsigned p=0;p<12;++p){add(st.current_minerals[p]);add(st.current_gas[p]);for(auto v:st.tech_researched[p])add(v);for(auto v:st.upgrade_levels[p])add(v);
  for(auto* u:ptr(st.player_units[p])){add(f.get_unit_id_32(u).raw_value);add(unsigned(u->unit_type->id));add(u->status_flags);add(u->kill_count);add(u->hp.raw_value);add(u->shield_points.raw_value);add(u->energy.raw_value);add(u->exact_position.x.raw_value);add(u->exact_position.y.raw_value);add(unsigned(u->order_type->id));add(u->order_state);add(u->order_signal);add(u->main_order_timer);add(u->sprite?u->sprite->elevation_level:0);for(const auto& order:u->order_queue){add(unsigned(order.order_type->id));add(order.target.position.x);add(order.target.position.y);add(order.target.unit?f.get_unit_id_32(order.target.unit).raw_value:0);}add(0xfffffffeu);add(u->order_target.pos.x);add(u->order_target.pos.y);add(u->order_target.unit?f.get_unit_id_32(u->order_target.unit).raw_value:0);add(u->remaining_build_time);add(u->carrying_flags);if(f.ut_worker(u))add(u->worker.powerup?f.get_unit_id_32(u->worker.powerup).raw_value:0);for(auto* t:u->build_queue)add(unsigned(t->id));add(0xffffffffu);}
 }
 for(const auto& tile:st.tiles){add(tile.visible);add(tile.explored);add(tile.flags);}
 for(auto id:impl_->selected)add(id.raw_value);add(0xffffffffu);for(unsigned i=0;i<impl_->groups.size() && i<groups;++i){for(auto id:impl_->groups[i])add(id.raw_value);add(0xffffffffu);}
 for(unsigned p=0;p<impl_->ai.snapshot_slots();++p){add(impl_->ai.trained(p));add(impl_->ai.built(p));add(impl_->ai.waves(p));add(impl_->ai.target(p).x);add(impl_->ai.target(p).y);add(impl_->ai.tactics(p).casts());add(impl_->ai.tactics(p).drops());}add(impl_->ai.winner());add(impl_->battle.winner());add(impl_->battle.seconds());return hash;
}
bool Engine::start_recording(const char* path){
 if(!ready() || impl_->replay || frame()!=0){std::snprintf(impl_->message,sizeof impl_->message,"Recording must start at frame zero of a live game");return false;}
 FILE* map=std::fopen(impl_->initial_map.c_str(),"rb");if(!map)return false;std::fseek(map,0,SEEK_END);const auto size=std::ftell(map);std::rewind(map);
 if(size<=0 || size>savegame::max_map){std::fclose(map);return false;}savegame::Header h;std::memcpy(h.bytes.data(),"OB3SAVE1",8);h.set_current_version();savegame::set_rules(h,impl_->rules);h.field(3,unsigned(size));h.field(4,chk_path(impl_->initial_map));SaveInfo info;info.scenario=unsigned(impl_->initial_scenario);info.setup=impl_->initial_setup;h.setup(info);
 const bool ok=impl_->journal.open(path,h,map);std::fclose(map);return ok;
}
void Engine::transfer_snapshot(FILE* file,bool reading,unsigned version,bool four_groups){
 detail::StateArchive archive(file,reading,version);
 detail::NativeSnapshot(archive,*impl_->sound).transfer();
 impl_->sound->campaign.transfer_snapshot(archive);
 impl_->sound->campaign_ai.transfer_snapshot(archive);
 impl_->ai.transfer_snapshot(archive);
 impl_->battle.transfer_snapshot(archive);
 impl_->memory.transfer_snapshot(archive);
 archive.fields(impl_->selected);
 if(four_groups){
  for(auto& group:impl_->groups)group.clear();
  for(unsigned i=0;i<4;++i)archive.fields(impl_->groups[i]);
 }else archive.fields(impl_->groups);
 archive.fields(impl_->fog,impl_->alert_hp,
                impl_->alert_ids,impl_->alert_frame,impl_->alert);
 if(version>=3){
  impl_->desktop.transfer(archive);
  auto& c=impl_->sound->campaign;
  archive.fields(c.speaker,c.radio_serial,c.radio_frames);
 }
 archive.finish();
 if(reading){
  impl_->sound->fog=impl_->fog;
  impl_->sound->rebuild_sprite_render_offsets();
  impl_->sound->rebuild_unit_finder_boxes();
  impl_->sound->st.invalidate_player_vision();
 }
}
bool Engine::save_game(const char* path,const SaveView& view,std::uint64_t saved_at){
 auto fail=[&](const char* s){std::snprintf(impl_->message,sizeof impl_->message,"%s",s);return false;};auto& writer=impl_->journal;
 if(!ready() || !writer.flush())return fail("Save unavailable: session journal failed");
 if(writer.path==path)return fail("Save and session paths must differ");
 auto h=writer.header;h.set_current_version();savegame::set_rules(h,impl_->rules);h.field(1,frame());h.field(2,writer.events);h.field(5,state_digest());h.view(view);if(!saved_at){const auto now=std::time(nullptr);if(now>0)saved_at=std::uint64_t(now);}h.field(29,uint32_t(saved_at));h.field(30,uint32_t(saved_at>>32));h.field(28,0);
 const std::string temp=std::string(path)+".tmp",backup=std::string(path)+".bak";FILE* out=std::fopen(temp.c_str(),"wb+");if(!out)return fail("Cannot create save on SD");
 bool ok=std::fwrite(h.bytes.data(),1,h.bytes.size(),out)==h.bytes.size();uint32_t checksum=2166136261u;
 if(ok)ok=writer.export_records(out,h.journal_bytes(),&checksum);
 if(ok){
  const auto snapshot_start=std::ftell(out);
  try {
   transfer_snapshot(out,false,savegame::snapshot_version);
   const auto length=std::ftell(out)-snapshot_start;
   detail::require_snapshot(snapshot_start>=0 && length>0 && length<=savegame::max_snapshot_size);
   h.field(savegame::snapshot_size_field,unsigned(length));
   h.field(savegame::snapshot_version_field,savegame::snapshot_version);
   ok=std::fseek(out,snapshot_start,SEEK_SET)==0 && savegame::copy(out,nullptr,length,&checksum);
  } catch(const std::exception& e){
   std::fclose(out);std::remove(temp.c_str());return fail(e.what());
  }
 }
 h.field(7,checksum);h.field(28,savegame::hash(2166136261u,h.bytes.data(),h.bytes.size()));
 if(ok)ok=std::fseek(out,0,SEEK_SET)==0 && std::fwrite(h.bytes.data(),1,h.bytes.size(),out)==h.bytes.size();if(std::fclose(out))ok=false;
 if(!ok){std::remove(temp.c_str());return fail("Save write failed; previous save retained");}
 SaveInfo check;char reason[192];if(!inspect_save(temp.c_str(),check,reason,sizeof reason)){std::remove(temp.c_str());return fail(reason);}
 const bool had=exists(path);if(had){std::remove(backup.c_str());if(std::rename(path,backup.c_str())){std::remove(temp.c_str());return fail("Cannot preserve previous save");}}
 if(std::rename(temp.c_str(),path)){if(had)std::rename(backup.c_str(),path);return fail("Cannot finish save; previous save retained");}
 impl_->command_message="Game saved";return true;
}
bool Engine::apply_journal_commands(savegame::Reader& reader){
 while(reader.pending && reader.next.frame==frame()){
  const auto r=reader.next;
  const bool capped=r.op==savegame::similar || r.op==savegame::rectangle ||
                    r.op==savegame::army || r.op==savegame::workers;
  impl_->selection_limit=capped?192:Engine::unit_capacity;
  switch(r.op){
  case savegame::similar:case savegame::similar_all:select_similar(r.a,r.b,r.c,r.d);break;
  case savegame::similar_view:
   select_similar(r.a,r.b,int16_t(r.c&0xffff),int16_t(r.d&0xffff),uint32_t(r.c)>>16,uint32_t(r.d)>>16);break;
  case savegame::army_view:select_army(r.a,r.b,r.c,r.d);break;
  case savegame::workers_view:select_workers(r.a,r.b,r.c,r.d);break;
  case savegame::rectangle:case savegame::rectangle_all:select_area(r.a,r.b,r.c,r.d);break;
  case savegame::select:select(r.a,r.b);break;
  case savegame::toggle:toggle_select(r.a,r.b);break;
  case savegame::add_rectangle:add_area(r.a,r.b,r.c,r.d);break;
  case savegame::desktop_orders:enable_desktop_orders();break;
  case savegame::signal:request_help(r.a,r.b);break;
#ifdef OPENBW_MAC_LOBBY
  case savegame::member:if(!select_member(unsigned(r.a),r.b!=0,false,r.c!=0,r.d!=0))return false;break;
  case savegame::desktop_control:if(!control(unsigned(r.a),unsigned(r.b),r.c,r.d))return false;break;
  case savegame::desktop_edit:if(!desktop_edit(unsigned(r.a),unsigned(r.b)))return false;break;
#endif
  case savegame::focus_type:focus_type(r.a);break;
  case savegame::alliance:if(!set_alliance(r.a,r.b!=0))return false;break;
  case savegame::cheat:cheat(Cheat(r.a));break;
  case savegame::clear:clear_selection();break;
  case savegame::deselect_passengers:deselect_passengers();break;
  case savegame::activate:activate(r.a,r.b);break;
  case savegame::activate_engage:activate(r.a,r.b,true);break;
  case savegame::army:case savegame::army_all:select_army(r.a,r.b);break;
  case savegame::workers:case savegame::workers_all:select_workers(r.a,r.b);break;
  case savegame::store:store_group(r.a);break;
  case savegame::recall:recall_group(r.a);break;
  case savegame::command:command(Command(r.a&0xff),r.b,r.c,(r.a&0x100)!=0);break;
  case savegame::perform:perform(unsigned(r.a),r.b,r.c);break;
  case savegame::move:move_selected(r.a,r.b);break;
  case savegame::cancel:cancel_selected_work(r.a);break;
  case savegame::fog:set_fog_enabled(r.a);break;
  case savegame::surrender:surrender();break;
  case savegame::elapsed:advance_wall_time(uint64_t(uint32_t(r.a))|(uint64_t(uint32_t(r.b))<<32));break;
  default:return false;
  }
  impl_->selection_limit=Engine::unit_capacity;
  if(!reader.advance())return false;
 }
 return !reader.pending || reader.next.frame>frame();
}
bool Engine::replay_finished() const {
 return ready() && impl_->replay && !impl_->replay->pending && frame()==impl_->replay->end_frame;
}
bool Engine::replay_step(){
 if(replay_finished())return true;
 auto& reader=*impl_->replay;
 if(!simulate_frame())return false;
 if(apply_journal_commands(reader) && (!replay_finished() || journal_matches(reader))){
  if(replay_finished())reader.file.reset();
  return true;
 }
 impl_->loaded=false;
 std::snprintf(impl_->message,sizeof impl_->message,"Replay differs from this version or its assets");
 return false;
}
bool Engine::journal_matches(const savegame::Reader& reader) const {
 if(reader.pending || frame()!=reader.end_frame)return false;
 // Saves from before December 2026 hashed four control groups instead of ten.
 constexpr unsigned old_groups=4;
 if(state_digest()==reader.digest || state_digest(unsigned(impl_->initial_scenario),false,old_groups)==reader.digest)return true;
 if(!reader.legacy || !impl_->sound->campaign.active)return false;
 // V1 stored a digest of the mission's catalogue position, which may move.
 const auto current=campaign::index(unsigned(impl_->initial_scenario));
 const bool old_ai_digest=impl_->rules==savegame::Rules::early_bw_zerg;
 if(state_digest(current,old_ai_digest,old_groups)==reader.digest)return true;
 for(unsigned i=0;i<campaign::count;++i)
  if(i!=current && state_digest(i,old_ai_digest,old_groups)==reader.digest)return true;
 return false;
}
bool Engine::load_save(const char* root,const char* path,const char* session,const char* extracted,SaveView& view,const std::function<bool(unsigned,unsigned)>& progress){
 return load_journal(root,path,session,extracted,view,progress);
}
bool Engine::watch_save(const char* root,const char* path,const char* extracted,const std::function<bool(unsigned,unsigned)>& progress){
 SaveView unused;
 return load_journal(root,path,nullptr,extracted,unused,progress);
}
bool Engine::load_journal(const char* root,const char* path,const char* session,const char* extracted,SaveView& view,const std::function<bool(unsigned,unsigned)>& progress){
 std::vector<uint8_t> map_bytes;
 savegame::Header h;if(!checked_save(path,h,impl_->message,sizeof impl_->message,true,&map_bytes))return false;
 savegame::Reader reader;
 reader.remaining=h.field(2);
 reader.end_frame=h.field(1);
 reader.digest=h.field(5);
 reader.legacy=h.field(0)==savegame::legacy_version;
 reader.file.reset(std::fopen(path,"rb"));
 if(!reader.file)return false;
 const auto map_path=std::string(extracted)+(h.field(4)?".chk":".scx");
 bool ok=std::fseek(reader.file.get(),long(savegame::header_size)+h.field(3),SEEK_SET)==0;
 if(!ok){std::snprintf(impl_->message,sizeof impl_->message,"Cannot seek to saved journal");return false;}
 const auto info=h.info();
 if(progress && !progress(0,reader.end_frame)){std::snprintf(impl_->message,sizeof impl_->message,"Load cancelled");return false;}
 const auto poll_loading=[&](){
  if(!progress(0,reader.end_frame))throw std::runtime_error("Load cancelled");
 };
 if(!load_with_rules(root,map_path.c_str(),Scenario(info.scenario),&info.setup,progress?std::function<void()>(poll_loading):std::function<void()>{},savegame::rules(h),&map_bytes))return false;
 std::vector<uint8_t>().swap(map_bytes);

 const auto version=h.field(savegame::snapshot_version_field);
 if(session && version && version<=savegame::snapshot_version){
  const long offset=long(savegame::header_size+h.journal_bytes());
  // Version 2 was written with four control groups at first, then with ten.
  // The first reading that does not match the file starts over once.
  for(bool four_groups=false;;four_groups=true)try {
   detail::require_snapshot(std::fseek(reader.file.get(),offset,SEEK_SET)==0);
   transfer_snapshot(reader.file.get(),true,version,four_groups);
   if(std::ftell(reader.file.get())!=offset+h.field(savegame::snapshot_size_field))throw std::runtime_error("Snapshot length mismatch");
   if(frame()!=reader.end_frame || (four_groups?state_digest(unsigned(impl_->initial_scenario),false,4):state_digest())!=reader.digest)throw std::runtime_error("Restored state differs from saved state");
   reader.file.reset();
   if(!impl_->journal.clone(path,session,h))throw std::runtime_error("Cannot create resumed session journal");
   impl_->sound->count=0;impl_->sound->dropped=0;
   view=info.view;impl_->command_message="Saved game loaded";
   return true;
  } catch(const std::exception& e){
   impl_->loaded=false;
   if(version<=2 && !four_groups && reader.file){
    std::vector<uint8_t> again;savegame::Header same;
    if(checked_save(path,same,impl_->message,sizeof impl_->message,true,&again) &&
       load_with_rules(root,map_path.c_str(),Scenario(info.scenario),&info.setup,{},savegame::rules(h),&again))continue;
   }
   std::snprintf(impl_->message,sizeof impl_->message,"Mission snapshot: %.155s",e.what());
   return false;
  }
 }

 // Old effects must never be queued or visibility-tested during restore.
 impl_->sound->mute=session!=nullptr;
 ok=reader.advance() && apply_journal_commands(reader);
 if(!session && ok && (reader.end_frame || journal_matches(reader))){
  impl_->replay=std::make_unique<savegame::Reader>(std::move(reader));
  if(replay_finished())impl_->replay->file.reset();
  return true;
 }
 bool cancelled=false;
 while(ok && frame()<reader.end_frame){
  ok=simulate_frame() && apply_journal_commands(reader);
  if(ok && (frame()%8==0 || frame()==reader.end_frame) && progress && !progress(frame(),reader.end_frame)){
   cancelled=true;ok=false;
  }
 }
 reader.file.reset();
 if(ok)ok=journal_matches(reader);
 if(ok)ok=impl_->journal.clone(path,session,h);
 if(!ok || !session){impl_->loaded=false;std::snprintf(impl_->message,sizeof impl_->message,"%s",cancelled?"Load cancelled":"Save replay differs from this version or its assets");return false;}
 impl_->sound->mute=false;impl_->sound->count=0;impl_->sound->dropped=0;view=info.view;impl_->command_message="Saved game loaded";return true;
}

// Engine HUD helpers, included with Impl complete.
unsigned Engine::select_area(int x,int y,int width,int height){
    ++view_revision_;
 savegame::Writer::Guard record(impl_->journal,{frame(),savegame::rectangle_all,x,y,width,height});impl_->selected.clear();if(!ready())return 0;
 auto& f=impl_->player->funcs();unit_t* building=nullptr;
 for(auto* u:ptr(impl_->player->st().visible_units)){
  if(u->owner || f.unit_dead(u) || f.us_hidden(u) || f.ut_turret(u) || !player_sees(f,u))continue;
  const auto p=u->sprite->position;if(p.x<x || p.y<y || p.x>x+width || p.y>y+height)continue;
  if(f.ut_building(u)){if(!building)building=u;continue;}
  if(impl_->selected.size()<impl_->selection_limit)impl_->selected.push_back(f.get_unit_id_32(u));
 }
 if(impl_->selected.empty() && building)impl_->selected.push_back(f.get_unit_id_32(building));return impl_->selected.size();
}
// A group made with shift holds only the player's own mobile units, like the
// original; a building or foreign unit in the old selection is replaced.
static bool groupable(const state_functions& f,const unit_t* u){return u && !u->owner && !f.unit_dead(u) && !f.ut_building(u) && !f.us_hidden(u) && !f.ut_turret(u);}
// Narrow an existing selection without re-hit-testing overlapping sprites.
unsigned Engine::focus_type(unsigned type){
 ++view_revision_;
 savegame::Writer::Guard record(impl_->journal,{frame(),savegame::focus_type,int(type)});
 if(!ready())return 0;
 auto& f=impl_->player->funcs();auto& sel=impl_->selected;
 auto end=std::remove_if(sel.begin(),sel.end(),[&](auto id){
  auto* u=f.get_unit(id);
  return !groupable(f,u) || unsigned(u->unit_type->id)!=type;
 });
 sel.resize(end-sel.begin());
 return sel.size();
}
unsigned Engine::toggle_select(int x,int y){
 ++view_revision_;
 savegame::Writer::Guard record(impl_->journal,{frame(),savegame::toggle,x,y});if(!ready())return 0;
 auto& f=impl_->player->funcs();auto* target=hit_unit(f,x,y,true,impl_->fog);
 if(!groupable(f,target)){if(impl_->selected.empty())select(x,y);return impl_->selected.size();}
 const auto id=f.get_unit_id_32(target);auto& sel=impl_->selected;
 for(auto it=sel.begin();it!=sel.end();++it)if(*it==id){std::move(it+1,sel.end(),it);sel.resize(sel.size()-1);return sel.size();}
 sel.resize(std::remove_if(sel.begin(),sel.end(),[&](auto uid){return !groupable(f,f.get_unit(uid));})-sel.begin());
 if(sel.size()<impl_->selection_limit)sel.push_back(id);
 return sel.size();
}
unsigned Engine::add_area(int x,int y,int width,int height){
 ++view_revision_;
 savegame::Writer::Guard record(impl_->journal,{frame(),savegame::add_rectangle,x,y,width,height});if(!ready())return 0;
 auto& f=impl_->player->funcs();auto& sel=impl_->selected;
 sel.resize(std::remove_if(sel.begin(),sel.end(),[&](auto uid){return !groupable(f,f.get_unit(uid));})-sel.begin());
 for(auto* u:ptr(impl_->player->st().visible_units)){
  if(!groupable(f,u) || !player_sees(f,u))continue;
  const auto p=u->sprite->position;if(p.x<x || p.y<y || p.x>x+width || p.y>y+height)continue;
  const auto id=f.get_unit_id_32(u);if(std::find(sel.begin(),sel.end(),id)!=sel.end())continue;
  if(sel.size()<impl_->selection_limit)sel.push_back(id);
 }
 return sel.size();
}
void Engine::movement_options(MenuOption* out)const{
 if(!ready())return;const auto& f=impl_->player->funcs();const Orders orders[]={Orders::Move,Orders::Patrol,Orders::Stop,Orders::AttackMove};
 const char* names[]={"Move / action","Patrol","Stop","Attack move"};
 for(unsigned i=0;i<4;++i){out[i]={};std::snprintf(out[i].label,sizeof out[i].label,"%s",names[i]);out[i].code=option_code(OptionKind::order,unsigned(orders[i]));out[i].target=i!=2;out[i].icon=unsigned(f.get_order_type(orders[i])->highlight);out[i].enabled=false;
  for(auto id:impl_->selected)if(auto* u=f.get_unit(id))if(!u->owner && !f.unit_dead(u) && !f.ut_building(u))out[i].enabled=true;
 }
}
unsigned Engine::abilities(MenuOption* out,unsigned cap)const{
 if(!ready())return 0;
 const auto& saved=impl_->selected;
 const auto& f=impl_->player->funcs();
 unsigned counts[228]{},n=0;
 const unit_t* representatives[228]{};
 for(auto uid:saved){
  auto* u=f.get_unit(uid);
  if(!u || u->owner || f.unit_dead(u) || f.us_hidden(u))continue;
  unsigned type=unsigned(u->unit_type->id);
  if(type>=228)continue;
  ++counts[type];
  if(!representatives[type] || representatives[type]->energy<u->energy)representatives[type]=u;
 }
 unsigned users[256]{};
 cap=std::min(cap,256u);
 for(unsigned type=0;type<228;++type)if(counts[type]){
  MenuOption rows[32];unsigned count=impl_->options_for_unit(OptionPage::primary,rows,32,representatives[type],saved);
  for(unsigned i=0;i<count;++i){
   auto kind=OptionKind(rows[i].code>>16);
   if(kind==OptionKind::build || kind==OptionKind::research || kind==OptionKind::upgrade || kind==OptionKind::addon || kind==OptionKind::larvae)continue;
   unsigned j=0;
   while(j<n && out[j].code!=rows[i].code)++j;
   if(j==cap)continue;
   if(j==n)out[n++]=rows[i];
   else out[j].enabled|=rows[i].enabled;
   users[j]+=counts[type];
  }
 }
 auto priority=[](const MenuOption& o){
  auto k=OptionKind(o.code>>16);
  if(k==OptionKind::stim)return 0;
  if(k==OptionKind::siege)return 1;
  if(k==OptionKind::cloak)return 2;
  return o.enabled?3:4;
 };
 // Keep common toggles on page one. Within a tier prefer the most users.
 for(unsigned i=1;i<n;++i)for(unsigned j=i;j;--j){
  int a=priority(out[j-1]),b=priority(out[j]);
  if(a<b || (a==b && users[j-1]>=users[j]))break;
  std::swap(out[j-1],out[j]);std::swap(users[j-1],users[j]);
 }
 return n;
}
SpriteView Engine::portrait()const{
 if(!ready())return {};const auto* u=impl_->first_selected();if(!u)return {};
 int portrait=u->unit_type->portrait;const auto& f=impl_->player->funcs();
 if(f.ut_building(u))portrait=f.unit_race(u)==race_t::zerg?38:f.unit_race(u)==race_t::protoss?59:17;
 if(portrait<0 || portrait>=110)return {};
 prepare_portrait(unsigned(portrait));
 return {0,0,65384,unsigned(portrait),11,false,false,0,255};
}
#ifdef OPENBW_MAC_LOBBY
int Engine::speaker_portrait_id(unsigned type)const{
 if(!ready() || type>=228)return -1;
 const int portrait=impl_->player->funcs().get_unit_type(UnitTypes(type))->portrait;
 return portrait>=0 && portrait<110?portrait:-1;
}
SpriteView Engine::speaker_portrait(unsigned type)const{
 if(!ready() || type>=228)return {};
 const int portrait=impl_->player->funcs().get_unit_type(UnitTypes(type))->portrait;
 if(portrait<0 || portrait>=110)return {};
 prepare_portrait(unsigned(portrait));
 return {0,0,65384,unsigned(portrait),11,false,false,0,255};
}
#endif

#pragma once
// Teleport > Worlds and the Debug category: level changes the same way the game's own doors and
// level exits do.
// Each door runs a Meridian SaveGameNode and then a SwitchLevelNode (both in the world .mer files);
// this repeats their native steps instead of creating node objects:
//  SaveGameNode::Execute (6a4d60), Toy Box part: "FinishLevel" event (the game then saves), plus
//   "YouveGotaFriend" when the CoOpActive variable is 1. Its other steps only mark story levels done.
//  SwitchLevelNode::Execute (6a67a0): queue "TS3Hud::Destroy" (5bf5c0, takes a native string), set the
//   NewAvatarStartLocator variable (4a3fb0) when the arrival point isn't 0, then either hand the level
//   to the AutoSave screen ("SetReportingLevel" + push "AutoSave") or send "SwitchLevel" with its name,
//   and set the save's LoadSavedData flag ([[b29a60]+159]).
// Door values read from the worlds' .mer data: town -> interior arrival 0; interior -> town arrival
// 3 (Enchanted Glen), 2 (Haunted House), 5 (Spaceport); LoadSavedData 1 everywhere.
// Story Mode: the story levels' own Switch Level nodes (e.g. Buzz's video game into its second part) use
// arrival 0. Story travel skips the Save Game step: in a story level that step marks the level as
// completed. It also leaves LoadSavedData alone, like a node with that box unticked; the game clears
// the flag itself after a load (5d83fa).
// Debug: worlds the PC game never loads. No save, and the switch goes straight to the "SwitchLevel" event
// (the node's own route when the AutoSave screen isn't there, and the one the front end uses), so nothing
// is written while a hidden world is loaded. (The developers' level select screen, "LevelSelect7", only
// exists in the front end: in gameplay the screen stack has no such screen, so it isn't offered.)
namespace WorldTravel {
// Same order as the menu's Worlds list and LogNames::worlds: Toy Box first, then Story Mode.
// The story worlds are the story levels the PC game plays, from worlddatabase.txt (GUI_toybarn is the bonus
// gallery screen, not a level). Each two-part level keeps its parts next to each other.
static const char* const levels[TS3WorldCount]={"WesternTown","SpacePort_interior","EnchantedGlen_Interior","HauntedHouse_Tutorial",
 "ST_Train","ST_AndysRoom","ST_Bonnie_Woody","ST_Bonnie_Woody_Rocket","ST_BuzzGame","ST_BuzzGame_INT",
 "ST_DayCare","ST_PrisonBreak","ST_HauntedBakery","ST_JunkYard"};
// Debug items, same order as the menu and LogNames::debugItems. Every worlddatabase.txt entry whose world
// files ship on PC but which the PC game never loads: WT_StuntPark (only reachable from the debug
// WT_TrendyNoAI map), the debug-flagged WT_SkatePark and WT_Trendy, the wii_only TrainStub, ST_AndysBasement
// and ST_BuzzFlight (the Wii splits Train Rescue and Andy's House in two and adds a flight part before Buzz's
// game; on PC the train and basement are built into the levels, so these are the Wii's own builds), ShootingGallery (the
// PS3 PlayStation Move mode, front-end extra "level_shootinggallery"), and the developer test maps with real
// world data. Holo_Lott and HoloVlad have entries but no map, so they stay out.
// The rest are world files with no row of their own: Trendy town's two variants, the story mode hub set,
// the Toy Box interiors' outside sets, the cutscene sets that have a floor
// and the other developer maps. Each borrows a row whose settings suit it (the developers' HoloTest and
// Holo_Template story rows, the HoloRoss Toy Box row, WT_Trendy for its variants), and the game is handed
// the item's folder when it sets up that row's world (World_SetWorldPath, 4cf850). A map without player
// start points starts you at a named locator instead of the origin (spawn). Which files go with which
// row, and where to start, was researched in Toy Story 3 Yee Haw Edition's debug menu.
// Left out: WesternTownAi (Western Town's files on the real Toy Box save), cutscene sets without a floor and
// st_bonnie_woody4 (despite its name a copy of st_bonnie_woody_cin02: 22 of its 23 files are identical).
struct DebugWorld{const char* row;const char* files;const char* spawn;};
static const DebugWorld debugWorlds[TS3DebugItemCount]={
 {"WT_StuntPark"},{"WT_SkatePark",0,"StartPosition_P2_WT_Mod_SkatePark|Transform"},{"WT_Trendy"},{"TrainStub"},{"ST_AndysBasement"},
 {"ST_BuzzFlight"},{"ShootingGallery"},{"HoloPlayground"},{"modelviewer",0,"START_Buzz"},{"holoempty"},
 {"WT_Trendy","wt_trendynoai"},{"WT_Trendy","wt_trendynobldg"},
 {"HoloTest","gui_storymode","LOC_Woody|Transform"},{"GUI_StoryMode_Boardgame"},
 {"HoloRoss","enchantedglen"},{"HoloRoss","hauntedhouse"},{"HoloRoss","spaceport"},
 {"HoloTest","cin_st_andysroom"},{"HoloTest","cin_st_andysroom_hallway"},{"HoloTest","cin_buzzland01"},
 {"HoloTest","st_woodybullseyetrain_world"},{"Holo_Template","st_bonnie_woody_cin"},{"Holo_Template","st_bonnie_woody_cin02"},
 {"HoloTest","holopeter"},{"HoloTest","holo_del_empty-tiniracer","LOC_JempGenPlayer1|Transform"}};
static const int galleryItem=6;   // ShootingGallery: the menu opens there with only Debug
static const int townArrival[TS3ToyBoxWorldCount]={0,5,3,2};   // arrival point in town when leaving each world
static bool IsStory(unsigned index){return index>=TS3ToyBoxWorldCount&&index<TS3WorldCount;}
static bool ready;
static bool redirectReady;    // the level-loading calls below are relayed: borrowed rows and start locators work
static char level[64];   // the event argument; kept alive after the call, like the node's own copy
// The Debug item being loaded or played (-1: none), and the folder the main world last loaded from.
static volatile LONG redirect=-1;
static char mainWorld[64];
typedef void(*SetWorldPathFn)(void*,const char*,int);
typedef void*(*SpawnFn)(void*,void*,float*,float,BYTE);
static SetWorldPathFn setWorldPath;   // the game's functions once checked (tests replace them)
static SpawnFn spawnPlayer;
// World_SetWorldPath(world, name, slot) for the main world (slot 0): the current item's borrowed row gets
// the item's folder; any other world ends the item.
static void SetWorldPath(void* world,const char* name,int slot){
 __try{
  if(slot==0&&name&&*name){
   const LONG i=redirect;
   if(i>=0&&i<LONG(TS3DebugItemCount)){
    const DebugWorld& w=debugWorlds[i];
    if(w.files&&lstrcmpiA(name,w.row)==0){
     char text[160];wsprintfA(text,"[Debug] Loading the files of %s in place of %s",w.files,w.row);Diagnostics::Write(Diagnostics::Info,text);
     name=w.files;
    }else if(lstrcmpiA(name,w.files?w.files:w.row)!=0)InterlockedExchange(&redirect,-1);
   }
   lstrcpynA(mainWorld,name,sizeof(mainWorld));
  }
 }__except(1){}
 setWorldPath(world,name,slot);
}
// A named locator's position in the loaded world, found the way the level start finds
// "AvatarNewLocation_N|Transform" (5ae807-5ae8a8): an engine string for the name, the world scene
// ([b28c38], 48ff20), its node (22e40), the node's transform brought up to date, position at +0x48.
static bool LocatorPosition(const char* path,float* xyz){
 void* allocator=*(void**)A(0x9bb6d8);if(!allocator)allocator=((void*(*)())A(0x2215c0))();
 char* text=0;((void(*)(char**,const char*,void*))A(0x23fb0))(&text,path,allocator);
 void* scenes=*(void**)A(0xb28c38);
 void* scene=scenes?((void*(*)(void*,unsigned))A(0x48ff20))(scenes,0):0;
 BYTE* node=scene&&text?((BYTE*(*)(void*,char**))A(0x22e40))(scene,&text):0;
 // Release the string as the game does: its header sits 0x18 before the text (allocator, references at +0x10).
 if(text){BYTE* header=(BYTE*)text-0x18;if(InterlockedDecrement((LONG*)(header+0x10))<=0){void* owner=*(void**)header;((void(*)(void*,void*))(*(void***)owner)[2])(owner,header);}}
 if(!node)return false;
 void* owner=*(void**)(node+0x30);
 if(*(WORD*)(node+0x40)!=*(WORD*)(*(BYTE**)(node+0x38)+0x40)&&owner)((void(*)(void*))(*(void***)owner)[15])(owner);
 xyz[0]=*(float*)(node+0x48);xyz[1]=*(float*)(node+0x4c);xyz[2]=*(float*)(node+0x50);
 return true;
}
// The level start's spawn when the world has no player start points (5aea22: no spawn data, the origin).
static void* SpawnAtOrigin(void* players,void* data,float* position,float heading,BYTE flag){
 float at[4];
 __try{
  const LONG i=redirect;
  if(!data&&position&&i>=0&&i<LONG(TS3DebugItemCount)){
   const DebugWorld& w=debugWorlds[i];
   if(w.spawn&&lstrcmpiA(mainWorld,w.files?w.files:w.row)==0&&LocatorPosition(w.spawn,at)){
    at[3]=position[3];position=at;
    char text[160];wsprintfA(text,"[Debug] No start points in %s: starting at %s",mainWorld,w.spawn);Diagnostics::Write(Diagnostics::Info,text);
   }
  }
 }__except(1){}
 return spawnPlayer(players,data,position,heading,flag);
}
// Relays the main world's path calls (5 sites) and the no-start-point spawn, after checking the code they
// rely on. Off on any other build: the borrowed-row items then report that they're unavailable.
static void InstallRedirect(){
 const BYTE pathBytes[]={0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x57,0x48,0x81,0xec,0xa0,0x00,0x00,0x00};
 const BYTE spawnBytes[]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x70};
 const BYTE noData[]={0x33,0xd2,0x49,0x8b,0xce};   // xor edx,edx / mov rcx,r14 right before the spawn call
 const ULONG_PTR sites[6]={0x5caf03,0x5caf89,0x5f0b0f,0x5f0b4d,0x5f0b89,0x5aea22};
 void* const hooks[6]={(void*)SetWorldPath,(void*)SetWorldPath,(void*)SetWorldPath,(void*)SetWorldPath,(void*)SetWorldPath,(void*)SpawnAtOrigin};
 __try{
  // The locator lookup's own calls and globals (mov reg,[rip+disp] loads of [9bb6d8] and [b28c38]).
  const BYTE* alloc=(const BYTE*)A(0x5ae807);const BYTE* scenes=(const BYTE*)A(0x5ae831);
  bool ok=RegionTeleport::Prefix(0x4cf850,pathBytes,sizeof(pathBytes))&&RegionTeleport::Prefix(0x5af7e0,spawnBytes,sizeof(spawnBytes))&&
   RegionTeleport::Prefix(0x5aea1d,noData,sizeof(noData))&&
   CallRelay::OriginalCall(0x5ae813,0x2215c0)&&CallRelay::OriginalCall(0x5ae829,0x23fb0)&&CallRelay::OriginalCall(0x5ae838,0x48ff20)&&
   CallRelay::OriginalCall(0x5ae84c,0x22e40)&&
   alloc[0]==0x48&&alloc[1]==0x8b&&alloc[2]==0x05&&A(0x5ae807)+7+*(const LONG*)(alloc+3)==A(0x9bb6d8)&&
   scenes[0]==0x48&&scenes[1]==0x8b&&scenes[2]==0x0d&&A(0x5ae831)+7+*(const LONG*)(scenes+3)==A(0xb28c38);
  for(unsigned k=0;ok&&k<5;++k)ok=CallRelay::OriginalCall(sites[k],0x4cf850);
  ok=ok&&CallRelay::OriginalCall(sites[5],0x5af7e0);
  if(!ok)return;
  setWorldPath=(SetWorldPathFn)A(0x4cf850);spawnPlayer=(SpawnFn)A(0x5af7e0);
  redirectReady=CallRelay::Install(sites,hooks,6);
 }__except(1){redirectReady=false;}
}
static void Install(){
 const BYTE eventBytes[]={0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x48,0x83,0xec,0x20};
 const BYTE varSetBytes[]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89};
 const BYTE screenBytes[]={0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b};
 const BYTE varGetBytes[]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89};
 const BYTE hudBytes[]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x18,0x48,0x89};
 const BYTE stringBytes[]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89};
 const BYTE saveNodeBytes[]={0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48};
 const BYTE switchNodeBytes[]={0x48,0x89,0x5c,0x24,0x10,0x57,0x48,0x81,0xec,0x30,0x01,0x00};
 __try{
  ready=RegionTeleport::Prefix(0x49e160,eventBytes,sizeof(eventBytes))&&RegionTeleport::Prefix(0x4a3fb0,varSetBytes,sizeof(varSetBytes))&&RegionTeleport::Prefix(0x4b2500,screenBytes,sizeof(screenBytes))&&
   RegionTeleport::Prefix(0x48e2b0,varGetBytes,sizeof(varGetBytes))&&RegionTeleport::Prefix(0x5bf5c0,hudBytes,sizeof(hudBytes))&&RegionTeleport::Prefix(0x23fb0,stringBytes,sizeof(stringBytes))&&
   // The two node methods this copies: still the same code, still in their vtables.
   RegionTeleport::Prefix(0x6a4d60,saveNodeBytes,sizeof(saveNodeBytes))&&RegionTeleport::Prefix(0x6a67a0,switchNodeBytes,sizeof(switchNodeBytes))&&
   *(void**)A(0x814050+29*8)==(void*)A(0x6a4d60)&&*(void**)A(0x813f30+29*8)==(void*)A(0x6a67a0)&&
   lstrcmpA((const char*)A(0x76efc0),"SwitchLevel")==0&&lstrcmpA((const char*)A(0x7a63d8),"FinishLevel")==0&&
   lstrcmpA((const char*)A(0x7b2f90),"NewAvatarStartLocator")==0&&lstrcmpA((const char*)A(0x7926f8),"AutoSave")==0&&
   lstrcmpA((const char*)A(0x7926a0),"SetReportingLevel")==0&&lstrcmpA((const char*)A(0x76f830),"CoOpActive")==0&&
   lstrcmpA((const char*)A(0x814140),"YouveGotaFriend")==0&&lstrcmpA((const char*)A(0x7b16d8),"TS3Hud::Destroy")==0;
 }__except(1){ready=false;}
 if(ready)InstallRedirect();
}
// Which of the listed worlds is loaded (-1: another one). The world manager starts with its name.
// Toy Box gameplay only matches the Toy Box worlds and anything else only the story levels, so the
// menu always offers the current mode's list.
static int Current(const Context& c){
 const char* name=((const char*(*)())A(0x5bb6a0))();if(!name)return -1;
 const int first=c.toyBox?0:int(TS3ToyBoxWorldCount),last=c.toyBox?int(TS3ToyBoxWorldCount):int(TS3WorldCount);
 for(int i=first;i<last;++i)if(lstrcmpiA(name,levels[i])==0)return i;
 return -1;
}
static bool Available(const Context& c){return ready&&!RegionTeleport::Active()&&Current(c)>=0;}
// Which Debug world is loaded (-1: none of them).
// Items that borrow a row only count while they're the one loaded. The game names the loaded world by the
// folder it came from, so a borrowed row's item goes by its own files ("cin_buzzland01", not "HoloTest").
static int CurrentDebug(){
 const char* name=((const char*(*)())A(0x5bb6a0))();if(!name)return -1;
 const LONG item=redirect;
 if(item>=0&&item<LONG(TS3DebugItemCount)){const DebugWorld& w=debugWorlds[item];
  if(lstrcmpiA(name,w.files?w.files:w.row)==0||lstrcmpiA(name,w.row)==0)return int(item);}
 for(unsigned i=0;i<TS3DebugItemCount;++i)if(!debugWorlds[i].files&&lstrcmpiA(name,debugWorlds[i].row)==0)return int(i);
 return -1;
}
static bool DebugAvailable(){return ready&&!RegionTeleport::Active();}
static void Send(const char* name,void* argument){
 typedef void(*EventFn)(void*,const char*,void*,unsigned __int64);
 ((EventFn)A(0x49e160))(*(void**)A(0xb29a70),name,argument,0);
}
// SwitchLevelNode::Execute's steps. viaAutoSave: hand the level to the AutoSave screen when it's up, like
// the node; loadSaved: set LoadSavedData, like a node with that box ticked.
static void SwitchTo(const char* name,int arrival,bool viaAutoSave,bool loadSaved){
 lstrcpynA(level,name,sizeof(level));
 void* allocator=*(void**)A(0x9bb6d8);if(!allocator)allocator=((void*(*)())A(0x2215c0))();
 void* hud=0;((void(*)(void**,const char*,void*))A(0x23fb0))(&hud,(const char*)A(0x7b16d8),allocator);
 ((void(*)(void*,void**))A(0x5bf5c0))(*(void**)A(0xb2ef08),&hud);   // releases the string
 if(arrival)((void(*)(void*,const char*,int))A(0x4a3fb0))(*(void**)A(0xb29a48),(const char*)A(0x7b2f90),arrival);
 void* screens=viaAutoSave?*(void**)A(0xb2ef10):0;
 if(screens&&((void*(*)(void*,const char*))A(0x4b2500))(screens,(const char*)A(0x7926f8))){
  Send((const char*)A(0x7926a0),level);
  typedef void(*PushFn)(void*,const char*,int);((PushFn)(*(void***)screens)[4])(screens,(const char*)A(0x7926f8),-1);
 }else Send((const char*)A(0x76efc0),level);
 if(loadSaved)*(BYTE*)(*(BYTE**)A(0xb29a60)+0x159)=1;
}
static void Go(const Context& c,unsigned index){
 if(index>=TS3WorldCount){Message(TS3CheatInvalid,"Invalid selection.");return;}
 if(!ready){Message(TS3CheatFault,"World travel is unavailable for this game build.");return;}
 const int here=Current(c);
 if(here<0){Message(TS3CheatNoPosition,"Worlds are available in Toy Box and Story Mode.");return;}
 if(here==int(index)){Message(TS3CheatInvalid,"You are already in this world.");return;}
 // Never across modes: Toy Box and Story Mode keep different saves and settings.
 const bool story=IsStory(index);
 if(story!=IsStory(unsigned(here))){Message(TS3CheatInvalid,story?"Story levels are available in Story Mode.":"Toy Box worlds are available in Toy Box.");return;}
 if(ZurgTransform::Active(c)){Message(TS3CheatInvalid,"Transform back before travelling.");return;}
 // Flight holds the current character; the level change replaces it.
 if(enabled)Stop("[Flight] Turned off for world travel");
 // Leaving an interior goes back to its own door in town; entering an interior uses its start point.
 const int arrival=index==0?townArrival[here]:0;
 char text[160];wsprintfA(text,story?"[Teleport] Going from %s to %s (%s, arrival point %d)":"[Teleport] Saving, then going from %s to %s (%s, arrival point %d)",
  LogNames::worlds[here],LogNames::worlds[index],levels[index],arrival);Diagnostics::Write(Diagnostics::Info,text);
 // Save Game node (Toy Box only).
 if(!story){
  Send((const char*)A(0x7a63d8),0);
  if(((int(*)(void*,const char*))A(0x48e2b0))(*(void**)A(0xb29a48),(const char*)A(0x76f830))==1)Send((const char*)A(0x814140),0);
 }
 SwitchTo(levels[index],arrival,true,!story);
 Message(TS3CheatOk,story?"Loading the level...":"Saving, then loading the world...");
}
// Debug worlds: from any gameplay, never saving.
static void GoDebug(const Context& c,unsigned index){
 if(index>=TS3DebugItemCount){Message(TS3CheatInvalid,"Invalid selection.");return;}
 if(!ready){Message(TS3CheatFault,"World travel is unavailable for this game build.");return;}
 const DebugWorld& w=debugWorlds[index];
 if(w.files&&!redirectReady){Message(TS3CheatFault,"This world needs game code that differs in this build.");return;}
 const char* name=((const char*(*)())A(0x5bb6a0))();
 if(CurrentDebug()==int(index)){Message(TS3CheatInvalid,"You are already in this world.");return;}
 if(ZurgTransform::Active(c)){Message(TS3CheatInvalid,"Transform back before travelling.");return;}
 if(enabled)Stop("[Flight] Turned off for world travel");
 char from[96];const int hidden=CurrentDebug();if(hidden>=0)lstrcpyA(from,LogNames::debugItems[hidden]);else LogNames::World(name,false,from);
 char text[256];wsprintfA(text,"[Debug] Going from %s to %s without saving (%s%s%s)",from,LogNames::debugItems[index],w.row,w.files?", with the files of ":"",w.files?w.files:"");
 Diagnostics::Write(Diagnostics::Info,text);
 // Items with their own folder or start locator are followed by the two relays above.
 InterlockedExchange(&redirect,redirectReady&&(w.files||w.spawn)?LONG(index):-1);
 SwitchTo(w.row,0,false,false);
 Message(TS3CheatOk,"Loading the level...");
}
}

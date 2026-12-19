// Included by PublicModMenu.cpp.
// The renderer submits POD commands only. Native routines run in Tick(actor).
#include "../menu/ModMenuApi.h"
namespace CheatMenuBridge {
// The menu (TS3ModMenu.dll) and the game run on different threads and share only these plain
// structs. The menu queues one command at a time; the game thread runs it and publishes a snapshot
// of the current state for the menu to draw.
static volatile LONG openFlag,openTick,queueState,snapshotBusy,probeRequested,probeTick;
static TS3CheatCommand queued;
static TS3CheatSnapshot published;
static DWORD lastPublish,lastCommandId,contextId;
static bool codeChecked,codeReady,inputInitialized;
static volatile LONG travelInput;
struct Context {void* actor;void* worldManager;void* saveData;unsigned __int64 handle;int world,slot,coins,pixar;bool toyBox,currency;};
static Context previous;
static Vec remembered;
static bool hasRemembered;
static int pendingKind=-1,pendingTarget,pendingSlot=-1;
static int pendingLastBalance;
static DWORD pendingLastTick,pendingQuietMs;
static TS3CheatResult result;
static char status[128];
static DWORD statusTick;
static bool StatusVisible(DWORD now){return DWORD(now-statusTick)<4000;}
static void Copy(void* to,const void* from,SIZE_T bytes){
 volatile BYTE* d=(volatile BYTE*)to;const volatile BYTE* s=(const volatile BYTE*)from;
 for(SIZE_T i=0;i<bytes;++i)d[i]=s[i];
}
// The menu reports that it is open every frame. If that stops for 750 ms (alt-tab, device lost),
// it counts as closed.
static bool Open(){return openFlag&&(DWORD)(GetTickCount()-(DWORD)openTick)<750;}
static void SetOpen(uint32_t open){
 if(open==3){Diagnostics::GameClosing();return;}   // the game window was asked to close, not the menu
 // Log opening and closing once per change; SetOpen(1) repeats every frame while the menu is open.
 if(open!=2&&LONG(open!=0)!=Diagnostics::menuOpen){
  InterlockedExchange(&Diagnostics::menuOpen,open!=0);
  if(open)InterlockedExchange(&Diagnostics::menuOpened,1);   // the menu logs "Opened with ..." / "Closed: ..." itself
 }
 if(open==2){Diagnostics::Write(Diagnostics::Trace,"[Menu] Open requested; checking gameplay first");InterlockedExchange(&probeTick,(LONG)GetTickCount());InterlockedExchange(&probeRequested,1);return;}
 if(open){InterlockedExchange(&openTick,(LONG)GetTickCount());InterlockedExchange(&openFlag,1);}
 else InterlockedExchange(&openFlag,0);
 MenuInputGate::SetExternalMenu(open!=0||travelInput);
}
static void SetTravelInput(bool active){InterlockedExchange(&travelInput,active?1:0);MenuInputGate::SetExternalMenu(active||Open());}
static bool ReadSnapshot(TS3CheatSnapshot* out,uint32_t bytes){
 if(!out||bytes!=sizeof(TS3CheatSnapshot)||InterlockedCompareExchange(&snapshotBusy,1,0))return false;
 Copy(out,&published,sizeof(published));InterlockedExchange(&snapshotBusy,0);
 if((DWORD)(GetTickCount()-out->tick)>1500){out->gameReady=out->currencyReady=out->savedPosition=out->teleportPending=out->returnAvailable=0;}
 return out->version==TS3MenuApiVersion;
}
// Checks a command from the menu before queueing it. The ranges are checked again here because
// the menu is a separate DLL.
static bool Submit(const TS3CheatCommand* command,uint32_t bytes){
 if(!Open()||!command||bytes!=sizeof(TS3CheatCommand)||!command->id||!command->contextId||
    command->action<TS3CheatFlightToggle||command->action>TS3CheatDebugItem)return false;
 // Turning flight on may carry the remembered flight speed; 0 keeps the current one.
 if(command->action==TS3CheatFlightToggle&&command->value!=0&&!(command->value>=1&&command->value<=200))return false;
 if(command->action==TS3CheatFlightSpeed&&!(command->value>=1&&command->value<=200))return false;
 if((command->action==TS3CheatAddCoins||command->action==TS3CheatAddPixar)&&
    (!command->amount||command->amount>0x7fffffffU))return false;
 if(command->action==TS3CheatSpawnObject&&command->amount>=TS3ObjectCount)return false;
 if(command->action==TS3CheatEquipWeapon&&command->amount>=9)return false;
 if(command->action==TS3CheatSpawnNpc&&!TS3ValidNpcSelection(command->amount))return false;
 if(command->action==TS3CheatSpawnVehicle&&command->amount>=TS3VehicleCount)return false;
 if(command->action==TS3CheatWorldSky&&command->amount>=4)return false;
 if(command->action==TS3CheatTeleportPlace&&command->amount>=TS3PlaceCount)return false;
 if(command->action==TS3CheatTravelWorld&&command->amount>=TS3WorldCount)return false;
 if(command->action==TS3CheatDebugItem&&command->amount>=TS3DebugItemCount)return false;
 if((command->action==TS3CheatRememberPosition||command->action==TS3CheatReturnPosition||command->action==TS3CheatClearPosition)&&command->amount>=6)return false;
 if(command->action==TS3CheatRunMultiplier&&!(command->value>=0.5f&&command->value<=5.f))return false;
 if(command->action==TS3CheatJumpMultiplier&&!(command->value>=0.5f&&command->value<=3.f))return false;
 if(InterlockedCompareExchange(&queueState,1,0))return false;
 Copy(&queued,command,sizeof(queued));MemoryBarrier();InterlockedExchange(&queueState,2);return true;
}
static bool Foreground(){DWORD id=0;GetWindowThreadProcessId(GetForegroundWindow(),&id);return id==GetCurrentProcessId();}
static bool Pose(const Vec& v){return v.x>-100000&&v.x<100000&&v.y>-100000&&v.y<100000&&v.z>-100000&&v.z<100000;}
static bool NativeMenuOpen(){
 // The same five native screen stacks used by the existing shop bridge.
 // HUD objects are separate; +38 is visible and +39 enables GUI input.
 BYTE* manager=*(BYTE**)A(0xb2ef10);if(!manager)return true;
 for(int i=0;i<5;++i){BYTE* entry=*(BYTE**)(manager+0x1c8+i*8);if(!entry)continue;
  BYTE* screen=*(BYTE**)(entry+0x70);if(screen&&screen[0x38]&&screen[0x39])return true;
 }
 return false;
}
// Copies the save file to Mod Menu/Backups and checks the copy byte for byte, with a README on
// how to restore it. Coins, Pixar Balls and weapons are only added after this succeeds.
static WCHAR backupName[96];   // folder name of the last backup, for the log
static bool WriteBackup(const Context& c,DWORD id,int kind,unsigned int amount,const char* weapon);
// Makes a verified copy of the save before currency or a weapon is added, and logs whether it worked.
static bool BackupCurrency(const Context& c,DWORD id,int kind,unsigned int amount,const char* weapon=0){
 backupName[0]=0;bool ok=WriteBackup(c,id,kind,amount,weapon);char name[96];WideCharToMultiByte(CP_UTF8,0,backupName,-1,name,96,0,0);
 char text[200];
 if(ok)wsprintfA(text,"[Backup] Save copied and verified: Mod Menu\\Backups\\%s",name);
 else wsprintfA(text,"[Backup] Save backup failed%s%s; nothing was changed",name[0]?" in ":"",name);
 Diagnostics::Write(ok?Diagnostics::Success:Diagnostics::Error,text);return ok;
}
static bool WriteBackup(const Context& c,DWORD id,int kind,unsigned int amount,const char* weapon){
 // Only on an explicit currency, weapon or toy capsule command, never while hidden or on a timer.
 WCHAR source[MAX_PATH],folder[MAX_PATH],saved[MAX_PATH],readme[MAX_PATH];
 DWORD n=GetEnvironmentVariableW(L"APPDATA",source,MAX_PATH);
 if(!n||n>MAX_PATH-80)return false;
 lstrcatW(source,L"\\Disney\\Toy Story 3 Complete Edition\\savedata\\Saved Game");
 n=GetModuleFileNameW(0,folder,MAX_PATH);if(!n||n>=MAX_PATH)return false;
 int slash=-1;for(unsigned i=0;i<n;++i)if(folder[i]=='\\')slash=(int)i;
 if(slash<0||slash>MAX_PATH-125)return false;folder[slash+1]=0;
 lstrcatW(folder,L"Mod Menu\\Backups");
 if(!CreateDirectoryW(folder,0)&&GetLastError()!=ERROR_ALREADY_EXISTS)return false;
 SYSTEMTIME time;GetSystemTime(&time);WCHAR suffix[96];
 wsprintfW(suffix,L"\\%04u%02u%02uT%02u%02u%02uZ-slot%u-cheat-change-%lu-%lu",time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute,time.wSecond,c.slot+1,GetTickCount(),id);
 lstrcatW(folder,suffix);lstrcpynW(backupName,suffix+1,96);if(!CreateDirectoryW(folder,0))return false;
 lstrcpyW(saved,folder);lstrcatW(saved,L"\\Saved Game");lstrcpyW(readme,folder);lstrcatW(readme,L"\\README.txt");
 HANDLE input=CreateFileW(source,GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,0);
 if(input==INVALID_HANDLE_VALUE)return false;
 LARGE_INTEGER size={};bool ok=GetFileSizeEx(input,&size)&&size.QuadPart>0&&size.QuadPart<64*1024*1024;
 if(ok)ok=CopyFileW(source,saved,TRUE)!=0;
 HANDLE verify=ok?CreateFileW(saved,GENERIC_READ,FILE_SHARE_READ,0,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,0):INVALID_HANDLE_VALUE;
 if(verify==INVALID_HANDLE_VALUE)ok=false;
 static BYTE left[4096],right[4096];LONGLONG remaining=size.QuadPart;
 while(ok&&remaining>0){DWORD ask=remaining>4096?4096:(DWORD)remaining,a=0,b=0;
  ok=ReadFile(input,left,ask,&a,0)&&a==ask&&ReadFile(verify,right,ask,&b,0)&&b==ask;
  if(ok)for(DWORD i=0;i<ask;++i)if(left[i]!=right[i]){ok=false;break;}
  remaining-=ask;
 }
 if(verify!=INVALID_HANDLE_VALUE)CloseHandle(verify);CloseHandle(input);
 if(!ok)return false;
 char text[1024];int length=wsprintfA(text,"Mod Menu save backup, made before adding currency.\r\nSlot: %d\r\nRequested change: add %u %s.\r\nThis is a full copy of your last saved game, including all slots and the shared profile. Anything not yet saved in the game is not included. The game was not forced to save.\r\nTo restore it, close the game, then copy this Saved Game file over the one in %%APPDATA%%\\Disney\\Toy Story 3 Complete Edition\\savedata.\r\nThis backup was checked byte for byte before the currency was added.\r\n",c.slot+1,amount,kind?"Pixar Balls":"coins");
 if(kind==3)length=wsprintfA(text,"Mod Menu save backup, made before spawning a toy capsule.\r\nSlot: %d\r\nCapsule item: %s\r\nPicking up the capsule unlocks this item, the same way the game's own capsules do. Save normally to keep it. This is a full copy of your last saved game, including all slots and the shared profile. Anything not yet saved in the game is not included.\r\nTo restore it, close the game, then copy this Saved Game file over the one in %%APPDATA%%\\Disney\\Toy Story 3 Complete Edition\\savedata.\r\nThis backup was checked byte for byte before the capsule was spawned.\r\n",c.slot+1,weapon);
 else if(weapon)length=wsprintfA(text,"Mod Menu save backup, made before adding a weapon.\r\nSlot: %d\r\nWeapon: %s\r\nThe weapon is unlocked and equipped without spending currency. Save normally to keep it. This is a full copy of your last saved game, including all slots and the shared profile. Anything not yet saved in the game is not included.\r\nTo restore it, close the game, then copy this Saved Game file over the one in %%APPDATA%%\\Disney\\Toy Story 3 Complete Edition\\savedata.\r\nThis backup was checked byte for byte before the weapon was unlocked.\r\n",c.slot+1,weapon);
 HANDLE note=CreateFileW(readme,GENERIC_WRITE,FILE_SHARE_READ,0,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,0);if(note==INVALID_HANDLE_VALUE)return false;
 DWORD written=0;ok=WriteFile(note,text,length,&written,0)&&written==(DWORD)length;CloseHandle(note);return ok;
}
static bool CheckCode(){
 // Native pickup spawn has a bool fourth argument (r9b), saved at [rsp+20].
 // Match the installed executable and the existing validated viewer award path.
 const BYTE prefix[]={0x44,0x88,0x4c,0x24,0x20,0x89,0x54,0x24,0x10,0x48,0x89,0x4c,0x24,0x08};
 __try{for(unsigned i=0;i<sizeof(prefix);++i)if(*(BYTE*)(A(0x1b7af0)+i)!=prefix[i])return false;}
 __except(EXCEPTION_EXECUTE_HANDLER){return false;}
 return true;
}
// Reads what a command needs about the current game: player, save slot, world, whether it's Toy Box,
// and the coin and Pixar Ball counts. Fails in menus, during loading or if anything looks wrong.
static bool ReadContext(void* actor,Context& c){
 c.actor=0;c.worldManager=0;c.saveData=0;c.handle=0;c.world=-1;c.slot=-1;c.coins=c.pixar=-1;c.toyBox=c.currency=false;
 __try{
  if(!actor||actor!=Player())return false;
  unsigned __int64 handle=At<unsigned __int64>(actor,0x38);
  if(!handle||Resolve(handle)!=actor||!At<void*>(actor,0x28)||!Pose(At<Vec>(actor,0x80)))return false;
  BYTE* save=*(BYTE**)A(0xb29a60);void* wm=*(void**)A(0xb2c760);
  if(!save||!*(void**)(save+0x1a0)||!wm)return false;
  int slot=*(int*)(save+0x64),world=At<int>(wm,0x3080);
  if(slot<0||slot>=16||world<0||!At<void*>(wm,0x3088)||NativeMenuOpen())return false;
  c.actor=actor;c.handle=handle;c.slot=slot;c.world=world;c.worldManager=wm;c.saveData=*(void**)(save+0x1a0);
  c.toyBox=RewardWorldIsToyBox(wm,(RewardPropertyFn)A(0x476ef0),(RewardValueFn)A(0x477200));
  BYTE* stats=*(BYTE**)A(0xb2fdb8);
  if(stats){BYTE* records=*(BYTE**)(stats+8);int count=*(int*)(stats+0x10);
   if(records&&count>=247&&count<=512){c.coins=*(int*)(records+47*96+0x4c);c.pixar=*(int*)(records+102*96+0x4c);}}
  BYTE* pickups=*(BYTE**)A(0xb2fda0);
  c.currency=codeReady&&c.toyBox&&c.coins>=0&&c.pixar>=0&&pickups&&*(void**)pickups==(void*)A(0x7a4b70)&&*(void**)(pickups+0x158)&&*(void**)(pickups+0x170);
  return true;
 }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
// Category of the action being run, used as the [Tag] of its log lines.
static const char* category="Menu";
// Every result shown in the menu also goes to the session log, tagged with the action's category.
// "Doing something..." messages are progress (INFO); SUCCESS is only for finished actions.
static void Message(TS3CheatResult r,const char* text){
 result=r;statusTick=GetTickCount();lstrcpynA(status,text,128);
 int n=lstrlenA(text);bool progress=n>=3&&text[n-1]=='.'&&text[n-2]=='.'&&text[n-3]=='.';
 unsigned level=r==TS3CheatOk?(progress?Diagnostics::Info:Diagnostics::Success):r==TS3CheatFault?Diagnostics::Error:Diagnostics::Warning;
 char line[200];wsprintfA(line,"[%s] %s",category,text);Diagnostics::Write(level,line);
}
static const char* Category(uint32_t action){
 switch(action){
 case TS3CheatFlightToggle:case TS3CheatFlightSpeed:return "Flight";
 case TS3CheatRememberPosition:case TS3CheatReturnPosition:case TS3CheatClearPosition:case TS3CheatTeleportPlace:case TS3CheatTravelWorld:return "Teleport";
 case TS3CheatDebugItem:return "Debug";
 case TS3CheatAddCoins:case TS3CheatAddPixar:return "Currency";
 case TS3CheatGodToggle:return "Player";
 case TS3CheatSpawnObject:case TS3CheatClearObjects:return "Objects";
 case TS3CheatSuperSpeed:case TS3CheatSuperJump:case TS3CheatRunMultiplier:case TS3CheatJumpMultiplier:return "Movement";
 case TS3CheatEquipWeapon:case TS3CheatBuzzLaser:return "Weapons";
 case TS3CheatSpawnNpc:case TS3CheatClearNpcs:return "NPCs";
 case TS3CheatZurgTransform:return "Zurg";
 case TS3CheatSwitchCharacter:return "Character";
 case TS3CheatFreezeTimers:return "Timers";
 case TS3CheatSpawnVehicle:case TS3CheatClearVehicles:return "Vehicles";
 case TS3CheatWorldSky:return "World";
 default:return "Menu";
 }
}
static const char* ActionName(uint32_t action){
 static const char* const names[]={"none","Flight toggle","Flight speed","Save position","Return to position","Add coins","Add Pixar Balls","God mode","Spawn object","Clear objects",
  "Walk speed toggle","Jump height toggle","Equip weapon","Spawn NPC","Clear NPCs","Zurg transformation","Freeze timers","Spawn vehicle","Change sky","Walk speed",
  "Jump height","Clear position","Clear vehicles","Teleport to place","Buzz's laser","Switch character","Go to","Go to"};
 return action<sizeof(names)/sizeof(names[0])?names[action]:"unknown";
}
#include "ModLogNames.h"
static void ExtrasFrame();
#include "ModRegionTeleport.h"
#include "ModPlayerObjects.h"
#include "ModNpcs.h"
#include "ModNpcMovement.h"
#include "ModBuzzLaser.h"
#include "ModMovementWeapons.h"
#include "ModZurg.h"
#include "ModCharacter.h"
#include "ModCallRelay.h"
#include "ModWorldTravel.h"
#include "ModGallerySound.h"
#include "ModShootingGallery.h"
#include "ModTimers.h"
#include "ModZurgHud.h"
#include "ModVehiclesWorld.h"
static void ExtrasFrame(){PlayerObjects::Frame();WorldNpcs::Frame();ZurgTransform::Frame();CharacterSwitch::Frame();ZurgTransform::Retired::Frame();VehiclesWorld::Frame();GalleryTrigger::Frame();}
// Added coins and Pixar Balls arrive as a pickup you collect. Watch the balance until it reaches
// the target, or stop waiting after 15 seconds without a change.
static bool UpdatePendingCurrency(bool valid,const Context& c,DWORD now=GetTickCount()){
 DWORD elapsed=now-pendingLastTick;pendingLastTick=now;
 // Pauses, loading and suspended frames do not consume the recovery interval.
 if(!valid||pendingKind<0)return false;
 if(pendingSlot>=0&&c.slot!=pendingSlot){pendingKind=-1;pendingSlot=-1;return false;}
 int balance=pendingKind?c.pixar:c.coins;if(balance<0)return false;
 // Spending while pickups are arriving must not leave an unreachable target.
 if(balance<pendingLastBalance)pendingTarget-=pendingLastBalance-balance;
 if(balance!=pendingLastBalance)pendingQuietMs=0;
 else pendingQuietMs+=elapsed>250?250:elapsed;
 pendingLastBalance=balance;
 bool complete=balance>=pendingTarget;
 bool stalled=!complete&&pendingQuietMs>=15000;
 if(complete||stalled){pendingKind=-1;pendingSlot=-1;pendingQuietMs=0;}
 // A stalled/partial native award is never retried or filled automatically.
 return stalled;
}
// Runs one command on the game thread. Only one action that changes the world can run at a time.
static void Execute(const TS3CheatCommand& command,const Context& c){
 // What was asked for, with its value, so a log can be followed step by step.
 {category=Category(command.action);char detail[72],name[56];detail[0]=0;int tenths=int(command.value*10+.5f);
  switch(command.action){
  case TS3CheatFlightSpeed:wsprintfA(detail," (speed %d)",int(command.value+.5f));break;
  case TS3CheatAddCoins:case TS3CheatAddPixar:wsprintfA(detail," (%u)",command.amount);break;
  case TS3CheatRunMultiplier:case TS3CheatJumpMultiplier:wsprintfA(detail," (x%d.%d)",tenths/10,tenths%10);break;
  case TS3CheatSwitchCharacter:wsprintfA(detail," (%s)",command.amount==0?"Woody":command.amount==1?"Buzz":command.amount==2?"Jessie":"?");break;
  case TS3CheatRememberPosition:case TS3CheatReturnPosition:case TS3CheatClearPosition:wsprintfA(detail," (slot %u)",command.amount+1);break;
  case TS3CheatSpawnNpc:if(TS3ValidNpcSelection(command.amount))LogNames::Npc(command.amount,name);else lstrcpyA(name,"?");wsprintfA(detail," (%s)",name);break;
  case TS3CheatSpawnObject:wsprintfA(detail," (%s)",command.amount<TS3ObjectCount?LogNames::objects[command.amount]:"?");break;
  case TS3CheatEquipWeapon:wsprintfA(detail," (%s)",command.amount<9?LogNames::weapons[command.amount]:"?");break;
  case TS3CheatSpawnVehicle:wsprintfA(detail," (%s)",command.amount<TS3VehicleCount?LogNames::vehicles[command.amount]:"?");break;
  case TS3CheatWorldSky:wsprintfA(detail," (%s)",command.amount<4?LogNames::skies[command.amount]:"?");break;
  case TS3CheatTeleportPlace:wsprintfA(detail," (%s)",command.amount<TS3PlaceCount?LogNames::places[command.amount]:"?");break;
  case TS3CheatTravelWorld:wsprintfA(detail," %s",command.amount<TS3WorldCount?LogNames::worlds[command.amount]:"?");break;
  case TS3CheatDebugItem:wsprintfA(detail," %s",command.amount<TS3DebugItemCount?LogNames::debugItems[command.amount]:"?");break;
  }
  char text[160];wsprintfA(text,"[%s] Requested: %s%s",category,ActionName(command.action),detail);Diagnostics::Write(Diagnostics::Debug,text);
  Diagnostics::Action(text+lstrlenA(category)+3);}
 if(RegionTeleport::Active()||PlayerObjects::spawnPending||WorldNpcs::pending||ZurgTransform::pending||CharacterSwitch::pending||VehiclesWorld::pending||VehiclesWorld::skyPending){Message(TS3CheatBusy,"Wait for the current action to finish.");return;}
 // Flight, Walk speed and Jump height are for walking and mounts, not cars (flying or faster cars: a 1.3.0 idea).
 // Turning them off or back to normal is always allowed.
 bool raising=(command.action==TS3CheatFlightToggle&&!enabled)||(command.action==TS3CheatSuperSpeed&&!MovementWeapons::fast)||
  (command.action==TS3CheatSuperJump&&!MovementWeapons::jump)||((command.action==TS3CheatRunMultiplier||command.action==TS3CheatJumpMultiplier)&&command.value!=1);
 if(raising&&Driving(c.actor)){Message(TS3CheatInvalid,"Not available while driving.");return;}
 __try{
  switch(command.action){
  case TS3CheatClearVehicles:VehiclesWorld::Request(c,0xffffffffU,false);break;
  case TS3CheatSpawnVehicle:VehiclesWorld::Request(c,command.amount,false);break;
  case TS3CheatWorldSky:VehiclesWorld::Request(c,command.amount,true);break;
  case TS3CheatRunMultiplier:MovementWeapons::SetMultiplier(c,true,command.value);break;
  case TS3CheatJumpMultiplier:MovementWeapons::SetMultiplier(c,false,command.value);break;
  case TS3CheatClearPosition:RegionTeleport::ClearSlot(command.amount);break;
  case TS3CheatFreezeTimers:ChallengeTimers::Toggle();break;
  case TS3CheatZurgTransform:ZurgTransform::Request(c);break;
  case TS3CheatSpawnNpc:WorldNpcs::Request(c,command.amount);break;
  case TS3CheatClearNpcs:WorldNpcs::Request(c,0xffffffffU);break;
  case TS3CheatSuperSpeed:MovementWeapons::Toggle(c,true);break;
  case TS3CheatSuperJump:MovementWeapons::Toggle(c,false);break;
  case TS3CheatEquipWeapon:
   // Buzz's forced laser and the Zurg transformation each own the weapon slot.
   {const bool owned=(MovementWeapons::OwnedMask(c)&(1u<<command.amount))!=0;
    if(BuzzLaser::Active(c)){Message(TS3CheatInvalid,owned?"Disable Buzz's laser to equip first.":"Disable Buzz's laser to add and equip first.");break;}
    if(ZurgTransform::Active(c)){Message(TS3CheatInvalid,owned?"Transform back to equip first.":"Transform back to add and equip first.");break;}}
   MovementWeapons::Equip(c,command.amount,command.id);break;
  case TS3CheatBuzzLaser:BuzzLaser::Toggle(c);break;
  case TS3CheatSwitchCharacter:CharacterSwitch::Request(c,command.amount);break;
  case TS3CheatClearObjects:PlayerObjects::Request(c,TS3ObjectCount);break;
  case TS3CheatGodToggle:PlayerObjects::Toggle(c);break;
  case TS3CheatSpawnObject:PlayerObjects::Request(c,command.amount);break;
  case TS3CheatFlightToggle:
   if(enabled)Stop("[Flight] Turned off from the menu");else{if(command.value>=1&&command.value<=200)speed=command.value;StartFlight(c.actor);}
   Message(TS3CheatOk,enabled?"Flight / noclip enabled.":"Flight / noclip disabled.");break;
  case TS3CheatFlightSpeed:
   if(!enabled){Message(TS3CheatInvalid,"Enable flight to adjust its speed.");break;}
   if(!(command.value>=1&&command.value<=200)){Message(TS3CheatInvalid,"Choose a flight speed from 1 to 200.");break;}
   speed=command.value;Message(TS3CheatOk,"Flight speed updated for this session.");break;
  case TS3CheatRememberPosition:
   RegionTeleport::Remember(c,command.amount);break;
  case TS3CheatReturnPosition:
   RegionTeleport::ReturnSlot(c,command.amount);break;
  case TS3CheatTeleportPlace:
   RegionTeleport::GoPlace(c,command.amount);break;
  case TS3CheatTravelWorld:WorldTravel::Go(c,command.amount);break;
  case TS3CheatDebugItem:WorldTravel::GoDebug(c,command.amount);break;
  case TS3CheatAddCoins:case TS3CheatAddPixar:{
   if(!c.currency){Message(TS3CheatNoGame,"Currency cheats are available during Toy Box gameplay.");break;}
   if(pendingKind>=0){Message(TS3CheatBusy,"Collect the previous currency pickup first.");break;}
   int kind=command.action==TS3CheatAddCoins?0:1,balance=kind?c.pixar:c.coins;
   unsigned int room=0x7fffffffU-(unsigned int)balance,amount=command.amount<room?command.amount:room;
   if(!amount){Message(TS3CheatMaxBalance,"This currency is already at the game limit.");break;}
   if(!command.amount||command.amount>0x7fffffffU){Message(TS3CheatInvalid,"Invalid amount.");break;}
   if(!BackupCurrency(c,command.id,kind,amount)){Message(TS3CheatFault,"Save backup could not be verified. Currency was not changed.");break;}
   Vec at=At<Vec>(c.actor,0x80);at.y+=0.25f;Vec second=at;
   typedef bool(*Spawn)(void*,int,int,bool,const Vec*,const Vec*,bool,bool,const char*,bool);
   pendingKind=kind;pendingTarget=balance+(int)amount;pendingSlot=c.slot;
   pendingLastBalance=balance;pendingLastTick=GetTickCount();pendingQuietMs=0;
   bool ok=((Spawn)A(0x1b7af0))(*(void**)A(0xb2fda0),kind,(int)amount,false,&at,&second,false,false,0,false);
   Message(ok?TS3CheatOk:TS3CheatPartial,ok?"Currency added. Collect the pickup, then save normally.":"Currency may be partly added. Collect it before trying again.");break;
  }
  default:Message(TS3CheatInvalid,"Unsupported command.");break;
  }
 }__except(EXCEPTION_EXECUTE_HANDLER){Message(TS3CheatFault,"Game state changed; command stopped. Do not repeat a partial currency award.");}
}
// Called every frame from the player's actor update.
// For crash reports: what the menu had switched on. Called from the crash handler, so it only reads.
static void DescribeFeatures(char* out,int size){
 char text[512];int n=0;text[0]=0;
 auto add=[&](const char* part){if(n+lstrlenA(part)+3<int(sizeof(text))){if(n){lstrcatA(text,", ");n+=2;}lstrcatA(text,part);n+=lstrlenA(part);}};
 if(enabled){char t[48];wsprintfA(t,"flight (speed %d)",int(speed));add(t);}
 if(MovementWeapons::fast){char t[48];wsprintfA(t,"Walk speed x%d.%d",int(MovementWeapons::runMultiplier),int(MovementWeapons::runMultiplier*10)%10);add(t);}
 if(MovementWeapons::jump){char t[48];wsprintfA(t,"Jump height x%d.%d",int(MovementWeapons::jumpMultiplier),int(MovementWeapons::jumpMultiplier*10)%10);add(t);}
 if(PlayerObjects::god)add("God mode");if(ChallengeTimers::frozen)add("timers frozen");if(ZurgTransform::menuZurg)add("playing as Zurg");
 if(pendingKind>=0)add("currency pickup pending");
 if(!n)add("none");lstrcpynA(out,text,size);
}
// In gameplay: the player is in control and no game menu is open. Only asked while the Trace Console is open.
static bool PlayingNow(void* actor){__try{return actor&&actor==Player()&&!NativeMenuOpen();}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
// Why the menu can't open right now, for the session log. Same checks as ReadContext, in order.
static const char* NotReadyReason(void* actor){
 __try{
  if(!actor||actor!=Player())return "no player in control yet (title screen, loading or a cutscene)";
  BYTE* save=*(BYTE**)A(0xb29a60);void* wm=*(void**)A(0xb2c760);
  if(!save||!*(void**)(save+0x1a0)||!wm)return "no save is loaded yet";
  if(NativeMenuOpen())return "a game menu is open (pause, shop or mission)";
 }__except(EXCEPTION_EXECUTE_HANDLER){}
 return "the game is loading or changing area";
}
// The Shooting Gallery has no player character ReadContext accepts, but Debug travel needs none: there the
// menu opens with only Debug. Same player, save and game menu checks as ReadContext; no world checks.
static bool InGallery(){return WorldTravel::ready&&WorldTravel::CurrentDebug()==WorldTravel::galleryItem;}
static bool GalleryContext(void* actor,Context& c){
 __try{
  if(!actor||actor!=Player()||!InGallery())return false;
  BYTE* save=*(BYTE**)A(0xb29a60);void* wm=*(void**)A(0xb2c760);
  if(!save||!*(void**)(save+0x1a0)||!wm||NativeMenuOpen())return false;
  const int slot=*(int*)(save+0x64);if(slot<0||slot>=16)return false;
  c.actor=actor;c.handle=0;c.slot=slot;c.world=At<int>(wm,0x3080);c.worldManager=wm;c.saveData=*(void**)(save+0x1a0);
  return true;
 }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
// Snapshot place: 1 in the Shooting Gallery, 2 in another Debug world, 0 anywhere else.
static uint32_t Place(bool playing){
 if(!playing||!WorldTravel::ready)return 0;
 const int item=WorldTravel::CurrentDebug();return item==WorldTravel::galleryItem?1:item>=0?2:0;
}
static void Tick(void* actor){
 // Tab requests a single game-thread validation without opening or blocking input.
 if(InterlockedExchange(&probeRequested,0)&&DWORD(GetTickCount()-(DWORD)probeTick)<750){
  Context probeContext;bool valid=ReadContext(actor,probeContext);const bool gallery=!valid&&GalleryContext(actor,probeContext);
  if(!valid&&!gallery){char text[128];wsprintfA(text,"[Menu] Not opened: %s",NotReadyReason(actor));Diagnostics::Write(Diagnostics::Info,text);}
  TS3CheatSnapshot probe;for(unsigned i=0;i<sizeof(probe);++i)((volatile BYTE*)&probe)[i]=0;ReadSnapshot(&probe,sizeof(probe));probe.version=TS3MenuApiVersion;probe.tick=GetTickCount();probe.gameReady=valid||gallery;probe.place=Place(valid||gallery);
  const uint32_t probePlace=probe.place;
  probe.toyBox=valid&&probeContext.toyBox;probe.currencyReady=valid&&probeContext.currency;probe.coins=probeContext.coins;probe.pixar=probeContext.pixar;probe.movementReady=MovementWeapons::ready;
  probe.slot=valid?probeContext.slot:-1;
  probe.runMultiplier=MovementWeapons::fast?MovementWeapons::runMultiplier:1.f;probe.jumpMultiplier=MovementWeapons::jump?MovementWeapons::jumpMultiplier:1.f;
  probe.vehiclePending=VehiclesWorld::pending;probe.skyPending=VehiclesWorld::skyPending;
  probe.vehicleSummonedMask=probe.vehicleAvailableMask=probe.vehicleSpawnedMask=0;
  if(valid)VehiclesWorld::VehicleState(probeContext,probe.vehicleSummonedMask,probe.vehicleAvailableMask,probe.vehicleSpawnedMask);
  probe.spawnedVehicles=valid?VehiclesWorld::CountOwned():0;
  probe.timersReady=ChallengeTimers::ready;probe.timersFrozen=ChallengeTimers::frozen;
  probe.buzzLaserReady=valid&&BuzzLaser::Available(probeContext);probe.buzzLaserEnabled=valid&&BuzzLaser::Active(probeContext);
  probe.zurgReady=valid&&probePlace==0&&ZurgTransform::Available(probeContext);probe.zurgActive=valid&&ZurgTransform::Active(probeContext);
  probe.worldsReady=valid&&WorldTravel::Available(probeContext);probe.currentWorld=valid?WorldTravel::Current(probeContext):-1;
  probe.debugReady=(valid||gallery)&&WorldTravel::DebugAvailable();probe.debugWorld=valid||gallery?WorldTravel::CurrentDebug():-1;
  probe.characterReady=valid&&CharacterSwitch::Available(probeContext);probe.character=valid?CharacterSwitch::Current(probeContext):-1;
  probe.flightEnabled=enabled;probe.flightSpeed=speed;probe.superSpeed=MovementWeapons::fast;probe.superJump=MovementWeapons::jump;probe.godEnabled=PlayerObjects::god;
  if(!InterlockedCompareExchange(&snapshotBusy,1,0)){Copy(&published,&probe,sizeof(probe));InterlockedExchange(&snapshotBusy,0);}
  else InterlockedExchange(&probeRequested,1);
 }

 // Every feature checks the game code and installs on the first gameplay frame (it took about 8 ms), so the
 // first Tab only opens the menu. After that, one cheap lease/queue check while closed; no files, threads or
 // world scans.
 if(module&&!inputInitialized){MenuInputGate::InitializeExternal();inputInitialized=true;}   // Ctrl+Backspace (Trace Console) must not reach the game before any Tab
 if(module&&!codeChecked){codeReady=CheckCode();RegionTeleport::Install();PlayerObjects::Install();MovementWeapons::Install();ZurgTransform::Install();ChallengeTimers::Install();ZurgHud::Install();VehiclesWorld::Install();WorldTravel::Install();GalleryTrigger::Install();codeChecked=true;}
 if(codeChecked&&!Diagnostics::describe){
  Diagnostics::describe=DescribeFeatures;
  // Each feature checks the game code it needs before hooking anything. One line when all of them found it;
  // otherwise one warning naming the menu features that stay off (named as on the menu pages).
  struct {const char* name;bool ready;} parts[]={{"Currency",codeReady},{"Teleport and spawning",RegionTeleport::hookReady},{"Objects and God mode",PlayerObjects::ready},
   {"Walk speed, Jump height and Weapons",MovementWeapons::ready},{"Zurg",ZurgTransform::ready},{"Freeze timers",ChallengeTimers::ready},
   {"Zurg's health bar in Story Mode",ZurgHud::ready},{"Vehicles and Sky",VehiclesWorld::ready},{"Other worlds and Debug",WorldTravel::ready},{"Shooting Gallery controller",GalleryTrigger::ready}};
  char off[256];off[0]=0;for(auto& part:parts)if(!part.ready){if(off[0])lstrcatA(off,", ");lstrcatA(off,part.name);}
  if(!off[0])Diagnostics::Write(Diagnostics::Success,"[Startup] All menu features are ready");
  else{char text[320];wsprintfA(text,"[Startup] Turned off because this copy of the game is different: %s",off);Diagnostics::Write(Diagnostics::Warning,text);}
  if(!MenuInputGate::hooksReady)Diagnostics::Write(Diagnostics::Warning,"[Startup] The game may still react to keys and the mouse while the menu is open");
 }
 if(MenuInputGate::ConsoleOpen()&&PlayingNow(actor))InterlockedExchange(&MenuInputGate::gameplayTick,(LONG)GetTickCount());
 if(!Open()&&queueState!=2&&pendingKind<0&&!PlayerObjects::god&&!PlayerObjects::spawnPending&&!WorldNpcs::pending&&!ChallengeTimers::frozen)return;
 DWORD now=GetTickCount();if(queueState!=2&&(DWORD)(now-lastPublish)<100)return;
 if(!module)return;
 if(Open()&&!inputInitialized){MenuInputGate::InitializeExternal();inputInitialized=true;}
 Context c;bool valid=ReadContext(actor,c);const bool gallery=!valid&&GalleryContext(actor,c);RegionTeleport::Observe(c,valid);PlayerObjects::Protect(c,valid);PlayerObjects::Observe(c,valid);WorldNpcs::Observe(c,valid);if(valid){ZurgTransform::Observe(c);CharacterSwitch::Observe(c);}
 ChallengeTimers::Observe(c,valid);
 bool same=(valid||gallery)&&c.actor==previous.actor&&c.handle==previous.handle&&c.world==previous.world&&c.slot==previous.slot&&c.worldManager==previous.worldManager&&c.saveData==previous.saveData;
 if(!same){++contextId;if(!contextId)++contextId;Copy(&previous,&c,sizeof(c));
  // The level by name, with the game's own world file and number kept for anyone reading the log closely.
  if(valid){char where[80],text[160];const char* file=0;
   __try{file=RewardWorldProperty(At<void*>(c.worldManager,0x3088),c.world,"filename",(RewardPropertyFn)A(0x476ef0),(RewardValueFn)A(0x477200));}__except(EXCEPTION_EXECUTE_HANDLER){file=0;}
   LogNames::World(file,c.toyBox,where);
   // A hidden Debug world goes by its menu name: it's neither a Toy Box world nor a whole story level.
   const int hidden=WorldTravel::ready?WorldTravel::CurrentDebug():-1;
   if(hidden>=0)wsprintfA(text,"[Game] In gameplay: %s (Debug level), world %d, save slot %d",LogNames::debugItems[hidden],c.world,c.slot+1);
   else wsprintfA(text,"[Game] In gameplay: %s, world %d, save slot %d, %s",where,c.world,c.slot+1,c.toyBox?"Toy Box":"Story Mode");
   Diagnostics::Write(Diagnostics::Info,text);}
  else if(gallery){char text[96];wsprintfA(text,"[Game] In the Shooting Gallery, save slot %d: only Debug works here",c.slot+1);Diagnostics::Write(Diagnostics::Info,text);}
  else Diagnostics::Write(Diagnostics::Debug,"[Game] Left gameplay (menu, cutscene or loading screen)");
 }
 if(UpdatePendingCurrency(valid,c))Message(TS3CheatPartial,"Award not fully confirmed. Adding is available again; no extra currency was granted.");
 if(queueState==2){
  TS3CheatCommand command;Copy(&command,&queued,sizeof(command));
  if(command.id<=lastCommandId)Message(TS3CheatStale,"This command has already been handled.");
  else{
   lastCommandId=command.id;
   // Refusals are logged under the command's own category, naming the command (Execute logs it otherwise).
   category=Category(command.action);
   if(!(valid||gallery)||!Foreground()||!Open()||command.contextId!=contextId){
    char text[96];wsprintfA(text,"[%s] Not run: %s",category,ActionName(command.action));Diagnostics::Write(Diagnostics::Debug,text);}
   if(!(valid||gallery)||!Foreground())Message(TS3CheatNoGame,"Return to gameplay before using this cheat.");
   else if(!Open())Message(TS3CheatStale,"The menu was closed before this could run, so it was skipped.");
   else if(command.contextId!=contextId)Message(TS3CheatStale,"You changed area or character before this could run. Choose it again.");
   else if(InGallery()&&command.action!=TS3CheatDebugItem){category="Menu";Message(TS3CheatInvalid,"Only Debug works in the Shooting Gallery.");}
   // Zurg's transformation is made for whole levels; in a hidden world only turning back is allowed.
   else if(command.action==TS3CheatZurgTransform&&Place(true)==2&&!ZurgTransform::Active(c)){category="Zurg";Message(TS3CheatInvalid,"Zurg isn't available in hidden worlds.");}
   else Execute(command,c);
  }
  InterlockedExchange(&queueState,0);
 }
 TS3CheatSnapshot snap;for(unsigned i=0;i<sizeof(snap);++i)((volatile BYTE*)&snap)[i]=0;
 snap.timersReady=ChallengeTimers::ready;snap.timersFrozen=ChallengeTimers::frozen;
 const uint32_t place=Place(valid||gallery);
 snap.zurgReady=valid&&place==0&&ZurgTransform::Available(c);snap.zurgActive=valid&&ZurgTransform::Active(c);
 snap.characterReady=valid&&CharacterSwitch::Available(c);snap.character=valid?CharacterSwitch::Current(c):-1;
 snap.version=TS3MenuApiVersion;snap.tick=now;snap.contextId=contextId;
 // Gameplay presence and action availability are separate: spawning does not
 // unload the level. The UI gates actions using the individual pending flags.
 snap.gameReady=valid||gallery;snap.place=place;
 snap.npcsReady=PlayerObjects::ready&&RegionTeleport::hookReady;snap.npcPending=WorldNpcs::pending;snap.spawnedNpcs=valid?WorldNpcs::Count():0;
 snap.superSpeed=MovementWeapons::fast;snap.superJump=MovementWeapons::jump;snap.movementReady=MovementWeapons::ready;snap.weaponMask=valid?MovementWeapons::OwnedMask(c):0;
 snap.spawnedObjects=valid?PlayerObjects::Count():0;
 snap.godEnabled=PlayerObjects::god;snap.objectsReady=PlayerObjects::ready&&RegionTeleport::hookReady;snap.spawnPending=PlayerObjects::spawnPending;snap.toyBox=valid&&c.toyBox;snap.currencyReady=valid&&c.currency;
 snap.flightEnabled=enabled;snap.flightSpeed=speed;snap.savedPosition=valid&&hasRemembered;snap.currencyPending=pendingKind>=0?pendingKind+1:0;
 snap.slot=valid?c.slot:-1;snap.coins=valid?c.coins:-1;snap.pixar=valid?c.pixar:-1;
 // Character switch and Zurg transform complete on the next world frame; Execute already refuses
 // overlapping commands, so they are not shown as pending (that disabled every control for a frame).
 snap.teleportPending=RegionTeleport::Active();snap.returnAvailable=valid&&RegionTeleport::ReturnAvailable(c);
 snap.vehiclesReady=valid&&VehiclesWorld::ready&&RegionTeleport::hookReady;snap.vehiclePending=VehiclesWorld::pending;
 if(valid)VehiclesWorld::VehicleState(c,snap.vehicleSummonedMask,snap.vehicleAvailableMask,snap.vehicleSpawnedMask);
 snap.spawnedVehicles=valid?VehiclesWorld::CountOwned():0;
 snap.skyReady=valid&&VehiclesWorld::SkyAvailable(c);snap.skyPending=VehiclesWorld::skyPending;snap.activeSky=valid?VehiclesWorld::ActiveSky(c):-1;
 snap.worldsReady=valid&&WorldTravel::Available(c);snap.currentWorld=valid?WorldTravel::Current(c):-1;
 snap.debugReady=(valid||gallery)&&WorldTravel::DebugAvailable();snap.debugWorld=valid||gallery?WorldTravel::CurrentDebug():-1;
 snap.placesReady=valid&&RegionTeleport::PlacesAvailable(c);snap.buzzLaserReady=valid&&BuzzLaser::Available(c);snap.buzzLaserEnabled=valid&&BuzzLaser::Active(c);snap.positionMask=valid?RegionTeleport::SlotMask(c,false):0;snap.returnMask=valid?RegionTeleport::SlotMask(c,true):0;
 snap.runMultiplier=MovementWeapons::fast?MovementWeapons::runMultiplier:1.f;snap.jumpMultiplier=MovementWeapons::jump?MovementWeapons::jumpMultiplier:1.f;
 snap.lastCommandId=lastCommandId;snap.result=result;if(StatusVisible(GetTickCount()))lstrcpynA(snap.status,status,128);
 if(!InterlockedCompareExchange(&snapshotBusy,1,0)){Copy(&published,&snap,sizeof(snap));InterlockedExchange(&snapshotBusy,0);lastPublish=now;}
}
// What TS3ModMenu.dll gets from GetCheatMenuApi: these calls and nothing else.
static void LogFromMenu(uint32_t level,const char* text){Diagnostics::Write(level,text);}
static uint32_t ReadLogLines(uint32_t first,TS3LogLine* out,uint32_t max){static_assert(sizeof(TS3LogLine)==sizeof(Diagnostics::Line),"log line layout");return Diagnostics::Read(first,(Diagnostics::Line*)out,max);}
static const TS3CheatMenuApi api={TS3MenuApiVersion,sizeof(TS3CheatMenuApi),SetOpen,ReadSnapshot,Submit,LogFromMenu,ReadLogLines};
}
extern "C" __declspec(dllexport) const TS3CheatMenuApi* GetCheatMenuApi(uint32_t version){
 if(version!=TS3MenuApiVersion){Diagnostics::Write(Diagnostics::Error,"[Startup] TS3ModMenu.dll and dinput8.dll are from different versions; menu disabled");return 0;}
 if(!InterlockedExchange(&Diagnostics::menuAttached,1))Diagnostics::Write(Diagnostics::Success,"[Startup] TS3ModMenu.dll connected");   // asked for more than once; logged once
 return &CheatMenuBridge::api;
}


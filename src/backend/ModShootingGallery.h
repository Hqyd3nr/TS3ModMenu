#pragma once
// Shooting Gallery on a controller. The gallery (Debug > Shooting Gallery) is the PS3 PlayStation Move
// mode. On PC the sticks already move its pointer and reticle (the shooter camera's non-Wiimote fallback
// reads the stick vectors), and a left mouse click fires the game's own way: it hit-tests the scene under
// the pointer, aims the current gun there and pulls its trigger (measured: the aim point lies on the ray
// through the pointer, at the depth of whatever it hits). A controller button does nothing, so:
//  - RT is shown to the game as the left mouse button while the gallery game is running
//    (MenuInputGate adds the button to the mouse state and a press/release to its buffered data), so the
//    game's own click code fires at the reticle with its own hit test. Only in the gallery screen's play states
//    (ScreenShootingGallery +0x260, entered by 139f30: 3 start screen, 4 game start with its music and Woody's
//    line, 5-8 playing, 9 game over, 10-14 results, 15 calibrate, 16 exit), so no ball is shot on the start
//    screen and the PS Move-only Calibrate sign (state 15 asks the gallery controller for a "calibrate" state
//    that the PC gallery doesn't have, and it leaves) can't be hit by the controller.
//  - RT is the only button that shoots. The game itself also fires on X, so X is hidden from it here
//    (MenuInputGate::galleryHideButtons), and RB with it.
//  - The menu signs work through buttons too: a shot sign sends the "UIWorldHit" event with its name, and
//    the gallery screen's handler (edd00) acts on SG_UI_Start_Hit / _Exit_Hit on the start screen and
//    SG_UI_Continue_Hit on the results screens, ignoring the rest. A sends Start and Continue, B sends Exit,
//    through the same event sender as world travel (49e160), so a sign doesn't have to be hit. Space and E do
//    the same as A and B: the start screen's PC prompts show them (Start: Space, Exit to Game Board: E), but no
//    game code reads them (the screen only moves on through its Start/Calibrate/Exit flags and this handler).
//  - Outside play (the start screen and results) the left mouse button is hidden from the game
//    (MenuInputGate::galleryBlockClick): the PC gallery maps a left click to Calibrate ("Calibrate" prompt with a
//    mouse icon; Start is Space, Exit to Game Board is E), which leaves, and a click there fires a ball too.
//  - On the start screen only B leaves: the gallery screen's sign-hit handler (UIWorldHit vtable 78a248, slot 3
//    = edd00) is wrapped so a shot or click on the Exit sign is ignored unless B sent it, and the Calibrate
//    sign is always ignored. Start and Continue pass through unchanged.
// On PS3 the whole gallery runs on the Move trigger (weapon power-ups are signs too, and the gallery gun
// has no reload), so this covers every action. The other buttons stay with the game.
namespace GalleryTrigger {
static bool ready;
static WORD lastButtons;
static void* screen;   // the ScreenShootingGallery object once seen (vtable 78a270 at +0, state at +0x260)
static bool IsScreen(void* p){return p&&*(void**)p==(void*)A(0x78a270);}
// Finds the gallery screen in the game's screen list (manager [b2ef10], first [+0x30], next [+0x80], as the
// find-by-name at 4b2500 walks it): the entry itself, or a pointer held in the entry. The sign-hit wrapper also
// records it from the handler (screen = [handler+0x20]).
static void FindScreen(){
 if(IsScreen(screen))return;
 screen=0;BYTE* manager=*(BYTE**)A(0xb2ef10);if(!manager)return;
 int guard=0;
 for(BYTE* node=*(BYTE**)(manager+0x30);node&&guard<512;node=*(BYTE**)(node+0x80),++guard){
  if(IsScreen(node)){screen=node;return;}
  for(int o=0;o<0x100;o+=8){void* p=*(void**)(node+o);if((ULONG_PTR)p>0x10000&&!IsBadReadPtr(p,8)&&IsScreen(p)){screen=p;return;}}
 }
}
static int ScreenState(){FindScreen();return IsScreen(screen)?*(int*)((BYTE*)screen+0x260):-1;}
// Sign-hit wrapper: Exit only when B sent it (within a second), Calibrate never.
typedef void(*SignHitFn)(void*,const char*);
static SignHitFn signHitOriginal;
static volatile LONG exitRequested;   // tick of the last B press, 0 when none is waiting
static void SignHit(void* handler,const char* sign){
 __try{
  if(handler&&IsScreen(*(void**)((BYTE*)handler+0x20)))screen=*(void**)((BYTE*)handler+0x20);
  if(sign&&lstrcmpA(sign,(const char*)A(0x793a58))==0)return;
  if(sign&&lstrcmpA(sign,(const char*)A(0x793a70))==0){
   const LONG asked=InterlockedExchange(&exitRequested,0);
   if(!asked||DWORD(GetTickCount()-(DWORD)asked)>1000)return;
  }
 }__except(1){}
 signHitOriginal(handler,sign);
}
static void Install(){
 const BYTE screenFind[]={0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x59,0x30};
 const BYTE signHit[]={0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x59,0x20,0x48,0x8b,0xfa,0x8b,0x83,0x60,0x02,0x00,0x00,0x83,0xf8,0x03};
 ready=false;
 __try{
  // WorldTravel::ready covers the event sender (49e160) and the event manager used for the sign events.
  ready=WorldTravel::ready&&RegionTeleport::Prefix(0xedd00,signHit,sizeof(signHit))&&lstrcmpA((const char*)A(0x793928),"UIWorldHit")==0&&
   lstrcmpA((const char*)A(0x793a48),"SG_UI_Start_Hit")==0&&lstrcmpA((const char*)A(0x793a70),"SG_UI_Exit_Hit")==0&&
   lstrcmpA((const char*)A(0x793a80),"SG_UI_Continue_Hit")==0&&
   // The screen's state update (slot 38) and the screen list walk.
   *(void**)A(0x78a270+38*8)==(void*)A(0x123c30)&&RegionTeleport::Prefix(0x4b2500,screenFind,sizeof(screenFind))&&
   lstrcmpA((const char*)A(0x793a58),"SG_UI_Calibrate_Hit")==0;
  // Wrap the sign-hit handler, only if its table slot still holds the game's function.
  if(ready){
   void** slot=(void**)A(0x78a248+3*8);DWORD old;
   ready=*slot==(void*)A(0xedd00)&&VirtualProtect(slot,sizeof(void*),PAGE_READWRITE,&old);
   if(ready){
    signHitOriginal=(SignHitFn)A(0xedd00);
    ready=InterlockedCompareExchangePointer(slot,(void*)SignHit,(void*)A(0xedd00))==(void*)A(0xedd00);
    DWORD unused;VirtualProtect(slot,sizeof(void*),old,&unused);
   }
  }
 }__except(1){ready=false;}
 // The sound fix (ModGallerySound.h) was installed from DllMain; report it here, where logging is set up.
 Diagnostics::Write(GallerySound::installed?Diagnostics::Info:Diagnostics::Warning,GallerySound::installed?
  "[Sound] Shooting Gallery: ready to add its missing sound effects":"[Sound] Shooting Gallery: can't add its missing sound effects (this copy of the game is different)");
 Diagnostics::Write(WorldSounds::installed?Diagnostics::Info:Diagnostics::Warning,WorldSounds::installed?
  "[Sound] Levels: ready to add missing sound effects":"[Sound] Levels: can't add missing sound effects (this copy of the game is different)");
}
// Every frame. Only in the gallery, with the game in front and neither the mod menu nor a game menu open.
static void Frame(){
 static bool listsLogged;   // the game reads its sound lists once, at startup
 if(!listsLogged&&WorldSounds::added){listsLogged=true;char text[96];
  wsprintfA(text,"[Sound] Levels: added missing sound effects for %u levels",WorldSounds::added);Diagnostics::Write(Diagnostics::Info,text);}
 if(!ready)return;
 __try{
  const char* world=((const char*(*)())A(0x5bb6a0))();
  DWORD foreground=0;GetWindowThreadProcessId(GetForegroundWindow(),&foreground);
  bool fire=false;WORD buttons=0,keys=0;LONG hide=0;
  const bool gallery=world&&lstrcmpiA(world,"ShootingGallery")==0;
  static DWORD entered;
  if(!gallery){screen=0;entered=0;}else if(!entered)entered=GetTickCount();
  static bool soundLogged;
  if(gallery&&!soundLogged){soundLogged=true;Diagnostics::Write(Diagnostics::Info,GallerySound::added?"[Sound] Shooting Gallery: added its missing sound effects":
   "[Sound] Shooting Gallery: no sound effects added (the game files already list them, or this copy of the game is different)");}
  // Left click only during play (states 4-8); elsewhere in the gallery it would calibrate (and leave).
  {const int state=gallery?ScreenState():-1;const LONG block=gallery&&state>=0&&(state<4||state>8);
   if(block!=MenuInputGate::galleryBlockClick)InterlockedExchange(&MenuInputGate::galleryBlockClick,block);}
  if(gallery&&foreground==GetCurrentProcessId()&&!Diagnostics::menuOpen&&!NativeMenuOpen()){
   // RT past a quarter, like a real trigger pull. X and RB never reach the game.
   hide=0x4000|0x0200;
   FlightPad pad={};
   if(ReadFlightPad(pad)){buttons=pad.buttons;fire=pad.rt>=64;}
   // Space and E, as the prompts say: same as A and B below.
   if(GetAsyncKeyState(VK_SPACE)&0x8000)keys|=0x1000;
   if(GetAsyncKeyState('E')&0x8000)keys|=0x2000;
   // Only while the game runs. If the screen can't be found, firing stays allowed rather than dead (the
   // sign-hit wrapper still keeps the start screen from being left by a shot).
   const int state=ScreenState();
   static bool foundLogged,missingLogged;
   if(state>=0&&!foundLogged){foundLogged=true;Diagnostics::Write(Diagnostics::Info,"[Debug] Shooting Gallery: RT shoots, only during a round");}
   if(state<0&&!missingLogged&&entered&&DWORD(GetTickCount()-entered)>10000){missingLogged=true;Diagnostics::Write(Diagnostics::Warning,"[Debug] Shooting Gallery: gallery screen not found, so RT shoots at any time");}
   if(state>=0&&(state<4||state>8))fire=false;
  }
  if(hide!=MenuInputGate::galleryHideButtons)InterlockedExchange(&MenuInputGate::galleryHideButtons,hide);
  if(fire!=(MenuInputGate::galleryClick!=0)){
   InterlockedExchange(&MenuInputGate::galleryClick,fire);
   static bool logged;
   if(fire&&!logged){logged=true;Diagnostics::Write(Diagnostics::Info,"[Debug] Shooting Gallery: first shot with RT");}
  }
  // Menu signs on a fresh press: A or Space = Start (start screen) and Continue (results), B or E = Exit
  // (start screen). The handler ignores them in every other state.
  const WORD menu=WORD((buttons|keys)&0x3000),pressed=WORD(menu&~lastButtons);lastButtons=menu;
  typedef void(*EventFn)(void*,const char*,void*,unsigned __int64);
  void* events=*(void**)A(0xb29a70);
  if(events&&(pressed&0x1000)){((EventFn)A(0x49e160))(events,(const char*)A(0x793928),(void*)A(0x793a48),0);((EventFn)A(0x49e160))(events,(const char*)A(0x793928),(void*)A(0x793a80),0);}
  if(events&&(pressed&0x2000)){InterlockedExchange(&exitRequested,LONG(GetTickCount()|1));((EventFn)A(0x49e160))(events,(const char*)A(0x793928),(void*)A(0x793a70),0);}
 }__except(1){ready=false;InterlockedExchange(&MenuInputGate::galleryClick,0);InterlockedExchange(&MenuInputGate::galleryBlockClick,0);InterlockedExchange(&MenuInputGate::galleryHideButtons,0);Diagnostics::Write(Diagnostics::Warning,"[Debug] Shooting Gallery controls turned off after an error");}
}
}

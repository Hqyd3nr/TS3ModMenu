// Native HealthIF and carriable spawn paths audited against the installed EXE.
namespace PlayerObjects {
static bool god,ready;
static int godSlot=-1;
static void* godSave;
static bool spawnPending;
static Context spawnContext;
static unsigned spawnIndex,serial;
static DWORD lastSpawn;
static unsigned __int64 initialHandles[8];static void* initialActors[8];static unsigned initialCarry[8];static DWORD initialBreak[8];
static unsigned __int64* spawned=initialHandles;
static void** spawnedActors=initialActors;
static unsigned* carryFixFrames=initialCarry;
// Breakables only: breakIntact plus the breakable's index until the player touches it, then the tick it
// burst (removed a few seconds later). 0 for everything else.
static DWORD* breakTicks=initialBreak;
static constexpr unsigned breakableCount=TS3ObjectBreakables;
static constexpr DWORD breakIntact=1,breakIntactEnd=breakIntact+breakableCount,breakRemoveAfter=5000;
static unsigned capacity=8;
static bool Grow(){
 if(capacity>0x3fffffffU)return false;unsigned next=capacity*2;HANDLE heap=GetProcessHeap();
 auto handles=(unsigned __int64*)HeapAlloc(heap,HEAP_ZERO_MEMORY,SIZE_T(next)*sizeof(*spawned));
 auto actors=(void**)HeapAlloc(heap,HEAP_ZERO_MEMORY,SIZE_T(next)*sizeof(*spawnedActors));
 auto carry=(unsigned*)HeapAlloc(heap,HEAP_ZERO_MEMORY,SIZE_T(next)*sizeof(*carryFixFrames));
 auto ticks=(DWORD*)HeapAlloc(heap,HEAP_ZERO_MEMORY,SIZE_T(next)*sizeof(*breakTicks));
 if(!handles||!actors||!carry||!ticks){if(handles)HeapFree(heap,0,handles);if(actors)HeapFree(heap,0,actors);if(carry)HeapFree(heap,0,carry);if(ticks)HeapFree(heap,0,ticks);return false;}
 Copy(handles,spawned,SIZE_T(capacity)*sizeof(*spawned));Copy(actors,spawnedActors,SIZE_T(capacity)*sizeof(*spawnedActors));
 Copy(carry,carryFixFrames,SIZE_T(capacity)*sizeof(*carryFixFrames));Copy(ticks,breakTicks,SIZE_T(capacity)*sizeof(*breakTicks));
 if(spawned!=initialHandles){HeapFree(heap,0,spawned);HeapFree(heap,0,spawnedActors);HeapFree(heap,0,carryFixFrames);HeapFree(heap,0,breakTicks);}
 spawned=handles;spawnedActors=actors;carryFixFrames=carry;breakTicks=ticks;capacity=next;return true;
}
static Context objectContext;
static bool trackedContext;
static void Observe(const Context& c,bool valid){
 if(!valid)return;
 if(!trackedContext||c.slot!=objectContext.slot||c.saveData!=objectContext.saveData||c.world!=objectContext.world||c.worldManager!=objectContext.worldManager){
  // Volatile stores keep this no-CRT DLL from emitting a memset dependency.
  for(unsigned i=0;i<capacity;++i){((volatile unsigned __int64*)spawned)[i]=0;((void* volatile*)spawnedActors)[i]=0;((volatile unsigned*)carryFixFrames)[i]=0;((volatile DWORD*)breakTicks)[i]=0;}
  Copy(&objectContext,&c,sizeof(c));trackedContext=true;
 }
}
static bool OwnedSpawn(unsigned index,void* actor,void* player){
 return index<capacity&&actor&&actor==spawnedActors[index]&&actor!=player&&At<unsigned __int64>(actor,0x38)==spawned[index]&&At<void*>(actor,0x168)==actor;
}
static unsigned Count(){
 unsigned count=0;void* player=Player();
 for(unsigned i=0;i<capacity;++i){
  if(!spawned[i])continue;
  void* actor=Resolve(spawned[i]);
  if(OwnedSpawn(i,actor,player))++count;
  else {spawned[i]=0;spawnedActors[i]=0;carryFixFrames[i]=0;breakTicks[i]=0;}
 }
 return count;
}
// Each model is its own archive (assets/characters/carriable/<name>.zip) loaded
// on demand, so the catalogue is the same in Toy Box and Story levels. Native
// world definitions use the same Carriable.sx / Carriable.bmx; breaking and
// explosions come from each model's own data (_BR / _EXP).
static const char* models[TS3ObjectProps]={
 "Barrel_Medium_NB","Barrel_Large_NB","Barrel_Medium_BR","Barrel_Large_BR","Crate_Large_NB","Crate_Large_BR","Crate_Huge_NB","Parcel_Large_BR","TNTBarrel_Medium_EXP",
 "Kickball_Small_NB","BatteryAA_Medium_NB","BatteryD_Large_NB","Battery9V_Large_NB","STAndysCellphone_Medium_NB","CrushedCube_Large_NB","CrushedCube_Huge_NB",
 "MoneyBag_Small_NB","MoneyBag_Medium_NB","MoneyBag_Large_NB","RedStone_Medium_NB",
 "SpaceBattery_Medium_NB","SpaceParcel1_Large_NB","SpaceParcel2_Large_NB",
 "VeggiesCarrot_Medium_NB","VeggiesCorn_Medium_NB","VeggiesPumpkin_Medium_NB","VeggiesTomato_Medium_NB"};
// Animals after the props: pets, farm animals and Sunnyside toys that walk around and can be
// carried. They spawn with their own native behaviour files instead of Carriable.sx.
#include "ModObjectAnimals.h"
static_assert(sizeof(animalParams)/sizeof(*animalParams)==TS3ObjectAnimals,"animal table out of step with the API");
// Breakables after the animals: the three gift presents the stagecoach drops in Toy Box, the board of
// the Zurg Targets challenge (the full target is part of Western Town's own level file) and two of the
// Buzz level asteroids. None has carry motions, so they spawn as plain props with a DynamicExploder and
// BreakTouched bursts them when the player walks into them, as the stagecoach's presents do. The
// presents use the stagecoach's own setup (Stagecoach_Crate.sx) minus that script, which would open a
// Toy Barn delivery and unlock it in the save; the asteroids use SimpleAsteroid.sx's values.
// Piece nodes are <piece>0..; the loader stops at the first missing node or after lastpiece.
// lift: model origin above the ground (asteroids are centred); ahead: spawn distance; reach: touch radius.
struct Breakable{const char* model;const char* root;const char* piece;unsigned last;const char* octfile;const char* sound;const char* dust;float lift,ahead,reach;};
static const Breakable breakables[TS3ObjectBreakables]={
 {"objects/ps_wt_presentred_br","PS_WT_PresentRed","Piece_PresentRed_",5,"objects/ps_wt_presentred_br","small_wood_break","Shack_Dust",0,3,1.7f},
 {"objects/ps_wt_presentpolkadot_br","PS_WT_PresentPolkaDot","Piece_PresentPolkaDot_",5,"objects/ps_wt_presentpolkadot_br","small_wood_break","Shack_Dust",0,3,1.7f},
 {"objects/ps_wt_presentbluestriped_br","PS_WT_PresentBlueStriped","Piece_PresentBlueStriped_",5,"objects/ps_wt_presentbluestriped_br","small_wood_break","Shack_Dust",0,3,1.7f},
 {"objects/ps_wt_zurgtarget_br","PS_WT_ZurgTarget","Piece_PS_WT_ZurgTarget_BR_",8,"objects/ps_wt_zurgtarget_br","small_wood_break","Shack_Dust",0.72f,3,1.9f},
 {"objects/Roid1",0,"roid1_",24,"objects/Roid1Pieces","rock_explode","Shack_Dust",2,5.5f,3.2f},
 {"objects/Roid2",0,"roid2_",24,"objects/Roid2Pieces","rock_explode","Shack_Dust",3.9f,7.5f,5.3f}};
// The _BR barrels, crate and parcel in the props list stay ordinary carry props, as in 1.2.1: a spawned
// one never finds its break pieces (Piece_<Model>_0.. are in the model, but the game's lookup for them
// fails for these rigged carriables), so they cannot break.
static const Breakable& BreakableAt(unsigned k){return breakables[k];}
static unsigned BreakableObject(unsigned k){return TS3ObjectFirstBreakable+k;}
static int BreakableFor(unsigned object){
 return object>=TS3ObjectFirstBreakable&&object<TS3ObjectFirstExtra?int(object-TS3ObjectFirstBreakable):-1;
}
// The stagecoach's present keys as they are (Stagecoach_Crate.sx's exploder values), plus hideActor (that
// script hides the burst model itself) and the components it attaches by hand. Model, root, piece, piece,
// last, octfile, sound, dust.
static const char breakableParams[]="class=compactor;destroyWhenDead=False;propTargetable=True;propCarryable=False;voiceset=Pickup;"
 "model_name=%s;rootNode=%s;dynexp/piece=%s;dynexp/lastpiece=%s%u;dynexp/octfile=%s;"
 "dynexp/mass=100.0;dynexp/size=1.0;dynexp/lifetime=1.5;dynexp/sound=%s;dynexp/particleFX1=%s;"
 "dynexp/fadeOverTime=1;SurfaceType=nothing;dynexp/pieceMaxMass=3.0;dynexp/pieceMaxRotVel=4.0;dynexp/collideWithTerrain=1;"
 "dynexp/explodeOnWeapon=0;dynexp/explodeOnCollision=0;dynexp/gravity=-5.0;dynexp/radialExp=1;dynexp/radialExpScale=5.0;"
 "dynexp/inputVelScale=0.4;dynexp/stayOpaqueTime=0.5;dynexp/hideActor=1;"
 "AddComponent_VelocityController=True;AddComponent_GroundFollower=True;AddComponent_DynamicExploder=True;enableShutdown=True;shutdownDistance=30;";
// SimpleAsteroid.sx's exploder values (it is the only asteroid set up this way), with the presents'
// gravity. Pieces stay solid for 3 s, then fade. Its asteroid_explode sound and Zurg_Explode effect only
// exist in Buzz's flying level, so it uses Western Town's own rock break (the gold rocks' rock_explode) and
// the stagecoach's dust. Model, piece, piece, last, piece file, sound, dust.
static const char asteroidParams[]="class=compactor;destroyWhenDead=False;propTargetable=True;propCarryable=False;"
 "model_name=%s;dynexp/piece=%s;dynexp/lastpiece=%s%u;dynexp/octfile=%s;"
 "dynexp/mass=1000.0;dynexp/size=1.0;dynexp/lifetime=2.0;dynexp/sound=%s;dynexp/particleFX1=%s;"
 "dynexp/fadeOverTime=1;SurfaceType=nothing;dynexp/pieceMaxMass=200.0;dynexp/pieceMaxRotVel=4.0;dynexp/collideWithTerrain=1;"
 "dynexp/explodeOnWeapon=0;dynexp/explodeOnCollision=0;dynexp/gravity=-5.0;dynexp/radialExp=1;dynexp/radialExpScale=0.5;"
 "dynexp/inputVelScale=0.9;dynexp/stayOpaqueTime=3.0;dynexp/hideActor=1;AddComponent_DynamicExploder=True;enableShutdown=True;shutdownDistance=60;";
static void BreakableParams(char* out,const Breakable& b){
 if(b.root)wsprintfA(out,breakableParams,b.model,b.root,b.piece,b.piece,b.last,b.octfile,b.sound,b.dust);
 else wsprintfA(out,asteroidParams,b.model,b.piece,b.piece,b.last,b.octfile,b.sound,b.dust);
}
// The gold rock's own model: solid, but its break pieces and the gold it gives belong to Western Town's
// level file and mining quest, so a spawned one cannot be mined.
static const char goldRockParams[]="class=compactor;destroyWhenDead=False;propTargetable=True;propCarryable=False;"
 "model_name=objects/ENV_DS_RockWithGold_Large_BR;SurfaceType=default;enableShutdown=True;shutdownDistance=30;";
// A Toy Box toy capsule with the game's own script (CapsuleBob.sx): the placement keys of the Western Town
// capsules minus their Meridian IDs. Picking it up runs the game's own unlock for Lock, like any capsule.
static const char capsuleParams[]="class=compActor;name=UnlockCapsule;enableShutdown=1;shutdownDistance=20;ActorInteractionSettings=True;"
 "collideWithActors=False;collideWithWeapons=False;ai=objects/CapsuleBob.sx;model_name=objects/UNI_CapsuleToy;"
 "choName=UNI_CapsuleToy;choAnchor=ANC_UNI_Capsule_Coin_00;choAttachName=CardMesh;collisonScale=2.0;"
 "Lock=%s;LockState=AVAILABLE;SpawnDBItems=1;SpawnAnim=0;Scale=1.000000;"
 "interactionSettings=True;collideWithRigidBodies=0;noCollideWithCamera=1;ignoresSame=1;juggernaut=0;impotent=0;";
#include "ModCapsuleLocks.h"
static constexpr unsigned capsuleLockCount=sizeof(capsuleLocks)/sizeof(*capsuleLocks);
static bool capsulePromised[capsuleLockCount];   // already given to a capsule spawned this session
static constexpr unsigned kickball=9,mrWobbles=TS3ObjectProps+9,goldRock=TS3ObjectFirstExtra,toyCapsule=goldRock+1,clearObjects=TS3ObjectCount;
// Within reach: walking into it, standing on it, or a close attack. base is the object's ground point.
static bool Touching(const Vec& player,const Vec& base,float reach){
 const float dx=base.x-player.x,dy=base.y-player.y,dz=base.z-player.z;
 return dx*dx+dz*dz<reach*reach&&dy>-2.f&&dy<2.f;
}
// GetGroundHeightBelowPoint (script handler 0x5e8e70), step for step: a world ray from just above the
// point to 10 m below it with the same collision filter, then the hit the handler reads.
struct Vec4{float x,y,z,w;};
static bool GroundBelow(const Vec& point,float& ground){
 alignas(16) BYTE query[0x100];bool hit=false;
 __try{
  ((void(*)(void*))A(0x424070))(query);
  void* ray=*(void**)(query+0x68);
  if(ray){
   DWORD& bits=*(DWORD*)(*(BYTE**)((BYTE*)ray+0x20)+0x9c);
   const DWORD mask1=*(const DWORD*)A(0x7d515c),value1=*(const DWORD*)A(0x7d513c),mask2=*(const DWORD*)A(0x7d5160),value2=*(const DWORD*)A(0x7d514c);
   bits=(bits&~mask1)|(mask1&value1);bits=(bits&~mask2)|(mask2&value2);
   const Vec4 from={point.x,point.y+0.05f,point.z,0},to={point.x,point.y-10.f,point.z,0};
   ((void(*)(void*,const Vec4*,const Vec4*))A(0x41ddd0))(ray,&from,&to);
   BYTE* result=0;((void(*)(BYTE**,void*))A(0x412d90))(&result,*(void**)((BYTE*)ray+0x18));
   if(result){
    ((void(*)(void*,int))A(0x417370))(result,0x20);
    BYTE* hits=result+SIZE_T(At<unsigned>(result,0x150))*0x130+0x20;
    const int found=((int(*)(void*))A(0x56340))(hits);
    if(found){Vec4 scratch;const float* at=((const float*(*)(void*,Vec4*,int))A(0x418af0))(hits,&scratch,found);ground=at[1];hit=true;}
    // Same reference release as the handler.
    LONG left=InterlockedDecrement((volatile LONG*)(result+8));
    if(!(left&0x3fffffff)){if(left<0)((void(*)(void*))A(0x255220))(result);else (*(void(**)(void*,int))*(void**)result)(result,1);}
   }
  }
  ((void(*)(void*))A(0x424af0))(query);
 }__except(EXCEPTION_EXECUTE_HANDLER){return false;}
 return hit;
}
// A random capsule item that is still locked (lock state 0) and not already in another spawned capsule.
static const char* PickCapsuleLock(){
 __try{void* manager=*(void**)A(0xb2fde0);if(!manager||*(void**)manager!=(void*)A(0x7a2b30))return 0;
  unsigned open=0;bool usable[capsuleLockCount];
  for(unsigned i=0;i<capsuleLockCount;++i){void* lock=((void*(*)(void*,const char*))A(0x614c40))(manager,capsuleLocks[i]);
   usable[i]=lock&&At<int>(lock,0xa0)==0&&!capsulePromised[i];open+=usable[i];}
  if(!open)return 0;
  unsigned pick=(GetTickCount()/7+serial*2654435761u)%open;
  for(unsigned i=0;i<capsuleLockCount;++i)if(usable[i]&&!pick--){capsulePromised[i]=true;return capsuleLocks[i];}
 }__except(EXCEPTION_EXECUTE_HANDLER){}
 return 0;
}
// ActorMarkForDeath uses the embedded lifecycle component at +160. Deletion is deferred by the engine,
// including carried-object cleanup.
static void Remove(void* actor){((void(*)(void*,float,bool))A(0x55e160))((BYTE*)actor+0x160,0.f,false);}
static bool CanRefresh(bool protectedNow,float remaining){return !protectedNow||(remaining>0&&remaining<0.35f);}
static void* Health(void* actor){
 int id=*(int*)A(0xb2a464);if(id<=0||!actor)return 0;
 void** vt=*(void***)actor;
 if(vt[9]!=(void*)A(0x5598e0))return 0;
 void* h=((void*(*)(void*,int))vt[9])(actor,id);
 if(!h)return 0;
 void* table=*(void**)h;
 if(table!=(void*)A(0x7692b0)&&table!=(void*)A(0x7d9660))return 0;
 if(*(void**)((BYTE*)h-0x10)!=actor)return 0;
 return h;
}
static void Protect(const Context& c,bool valid){
 if(!god)return;
 if(valid&&(c.slot!=godSlot||c.saveData!=godSave)){god=false;return;}
 if(!valid)return;
 __try{void* h=Health(c.actor);if(!h)return;
  if(CanRefresh(At<BYTE>(h,0x24)!=0,At<float>(h,0x28)))
   ((void(*)(void*,bool,float,int,const char*))A(0x459770))(h,true,0.5f,0,0);
 }__except(EXCEPTION_EXECUTE_HANDLER){god=false;}
}
static void Toggle(const Context& c){
 if(god){god=false;Message(TS3CheatOk,"God mode off. Damage protection ends shortly.");return;}
 if(!ready||!Health(c.actor)){Message(TS3CheatFault,"God mode is unavailable for this character.");return;}
 god=true;godSlot=c.slot;godSave=c.saveData;Protect(c,true);
 Message(TS3CheatOk,"God mode enabled.");
}
static void Request(const Context& c,unsigned index){
 if(!ready||!RegionTeleport::hookReady){Message(TS3CheatFault,"Object spawning is unavailable for this build.");return;}
 if(index>clearObjects){Message(TS3CheatInvalid,"Choose an object to spawn.");return;}
 if(spawnPending){Message(TS3CheatBusy,"Wait a moment before spawning another object.");return;}
 if(index==toyCapsule&&!c.toyBox){Message(TS3CheatNoGame,"Toy capsules are Toy Box only.");return;}
 Copy(&spawnContext,&c,sizeof(c));spawnIndex=index;spawnPending=true;
 Message(TS3CheatOk,index==clearObjects?"Clearing spawned objects...":"Spawning object...");
}
// The lightHand player throw path switches to the inventory-ball action.
// A spawned physical kickball must use the normal carried-object throw instead.
static bool BallNeedsCarryFix(const char* style){return style&&lstrcmpA(style,"lightHand")==0;}
static void RepairBallCarry(){
 for(unsigned i=0;i<capacity;++i){if(!carryFixFrames[i])continue;--carryFixFrames[i];
  __try{
   void* actor=spawned[i]?Resolve(spawned[i]):0;
   if(!OwnedSpawn(i,actor,Player())){carryFixFrames[i]=0;continue;}
   void* property=((void*(*)(void*,const char*))A(0x55fd40))(actor,"CarryStyle");
   if(!property||At<BYTE>(property,0x2a)!=7||!BallNeedsCarryFix(At<const char*>(property,8)))continue;
   void* pool=*(void**)A(0x9c2700);if(!pool)continue;
   const char* value=((const char*(*)(void*,const char*))A(0x24f860))(pool,"mediumHand");
   if(value){At<const char*>(property,8)=value;carryFixFrames[i]=0;}
  }__except(EXCEPTION_EXECUTE_HANDLER){carryFixFrames[i]=0;}
 }
}
// The piece loader (vtable slot 44) runs once, on the component's first update, and marks itself done
// (+0xcb) even when it found nothing. A freshly spawned model can still be loading then, which leaves an
// empty piece list: the burst then deletes the object and throws nothing. So look again before bursting.
static unsigned Pieces(void* exploder){
 if(!At<unsigned>(exploder,0x20)&&!At<BYTE>(exploder,0x3c)&&At<BYTE>(exploder,0xcb)){
  At<BYTE>(exploder,0xcb)=0;((void(*)(void*))A(0x642890))(exploder);
 }
 return At<unsigned>(exploder,0x20);
}
// Near but not touching: how far off the player is, in centimetres, at most every 2 s. Tells a reach
// that is too small apart from an object that is not where it looks.
static DWORD nearLogged;
static void LogNear(const char* name,const Vec& player,const Vec& base,float reach){
 const float dx=base.x-player.x,dz=base.z-player.z,d2=dx*dx+dz*dz;
 if(d2>(reach+5)*(reach+5)||DWORD(GetTickCount()-nearLogged)<2000)return;
 nearLogged=GetTickCount();
 float d=d2;if(d>0){float r=d;for(int k=0;k<8;++k)r=0.5f*(r+d/r);d=r;}
 Diagnostics::Writef(Diagnostics::Trace,"[Objects] %s: %d cm away (bursts within %d), ground %d cm above your feet",
  name,int(d*100),int(reach*100),int((base.y-player.y)*100));
}
// DynamicExploder::Explode (vtable slot 45, the call behind the script's ExplodeActor) only queues the
// burst; the component's own update throws the pieces, hides the model and deletes the object.
static void BreakTouched(){
 void* player=Player();if(!player)return;
 for(unsigned i=0;i<capacity;++i){const DWORD tick=breakTicks[i];if(!tick)continue;
  __try{
   void* actor=spawned[i]?Resolve(spawned[i]):0;
   if(!OwnedSpawn(i,actor,player)){
    if(tick<breakIntactEnd)Diagnostics::Writef(Diagnostics::Debug,"[Objects] %s was removed by the game before it burst",LogNames::objects[BreakableObject(tick-breakIntact)]);
    breakTicks[i]=0;continue;}
   if(tick>=breakIntactEnd){if(DWORD(GetTickCount()-tick)>=breakRemoveAfter){Remove(actor);breakTicks[i]=0;}continue;}
   const Breakable& b=BreakableAt(tick-breakIntact);
   const char* name=LogNames::objects[BreakableObject(tick-breakIntact)];
   Vec base=At<Vec>(actor,0x80);base.y-=b.lift;
   const Vec feet=At<Vec>(player,0x80);
   if(!Touching(feet,base,b.reach)){LogNear(name,feet,base,b.reach);continue;}
   void* exploder=((void*(*)(void*,const char*))A(0x558fb0))(actor,"DynamicExploder");
   if(!exploder||*(void**)exploder!=(void*)A(0x809760)){
    Diagnostics::Writef(Diagnostics::Warning,"[Objects] %s has no break component, so it stays whole",name);breakTicks[i]=0;continue;}
   const unsigned pieces=Pieces(exploder);
   // Without pieces the burst would only delete it: leave it whole and say so in the log.
   if(!pieces){Diagnostics::Writef(Diagnostics::Warning,"[Objects] %s: the game found no break pieces, so it stays whole",name);breakTicks[i]=0;continue;}
   Diagnostics::Writef(Diagnostics::Debug,"[Objects] %s burst into %u pieces",name,pieces);
   // Presents and crates burst outwards where they stand, as the stagecoach's do; asteroid pieces also
   // fly the way the player is facing (scaled by inputVelScale).
   const Vec dir=Direction(player),push=b.root?Vec{0,0,0}:Vec{dir.x*8,4,dir.z*8};
   ((void(*)(void*,const Vec*))A(0x66cbe0))(exploder,&push);
   DWORD now=GetTickCount();breakTicks[i]=now>=breakIntactEnd?now:breakIntactEnd;
  }__except(EXCEPTION_EXECUTE_HANDLER){breakTicks[i]=0;}
 }
}
static void Frame(){
 RepairBallCarry();BreakTouched();
 if(!spawnPending)return;
 spawnPending=false;lastSpawn=GetTickCount();
 __try{
  Context c;if(!ReadContext(Player(),c)||c.actor!=spawnContext.actor||c.handle!=spawnContext.handle||c.slot!=spawnContext.slot||c.saveData!=spawnContext.saveData||c.world!=spawnContext.world||c.worldManager!=spawnContext.worldManager||RegionTeleport::Active()){
   Message(TS3CheatStale,"Object spawn cancelled because gameplay changed.");return;}
  void* stream=*(void**)A(0xb2ef20);
  bool streaming=stream&&At<BYTE>(stream,0x40)!=0;
  if(!RegionTeleport::LoadingStateReady(((bool(*)())A(0x477410))(),streaming,streaming&&At<BYTE>(stream,0xb8)!=0,streaming?At<int>(stream,0xbc):0,streaming?At<int>(stream,0xb4):0)){Message(TS3CheatBusy,"Wait for the area to finish loading.");return;}
  if(spawnIndex==clearObjects){
   unsigned count=0;
   for(unsigned i=0;i<capacity;++i){
    void* actor=spawned[i]?Resolve(spawned[i]):0;
    if(OwnedSpawn(i,actor,c.actor)){Remove(actor);breakTicks[i]=0;++count;}
    // Retain live handles until native removal completes.
    if(!actor){spawned[i]=0;spawnedActors[i]=0;carryFixFrames[i]=0;breakTicks[i]=0;}
   }
   Message(TS3CheatOk,count?"Spawned objects cleared.":"No spawned objects to clear in this area.");return;
  }
  int free=-1;for(unsigned i=0;i<capacity;++i)if(!spawned[i]||!OwnedSpawn(i,Resolve(spawned[i]),c.actor)){free=int(i);break;}
  if(free<0){unsigned old=capacity;if(!Grow()){Message(TS3CheatFault,"Not enough memory to track another object.");return;}free=int(old);}
  // Props and animals drop from 1 m up and settle by themselves. The breakables, the gold rock and the
  // capsule have no physics, so they are put on the ground below their spot (asteroids further out).
  const int breakIndex=BreakableFor(spawnIndex);const bool breakable=breakIndex>=0;
  const float ahead=breakable?BreakableAt(unsigned(breakIndex)).ahead:3.f;
  Vec dir=Direction(c.actor),at=At<Vec>(c.actor,0x80);at.x+=dir.x*ahead;at.z+=dir.z*ahead;
  if(spawnIndex>=TS3ObjectFirstBreakable){
   Vec probe=at;probe.y+=1.5f;float ground;
   at.y=(GroundBelow(probe,ground)?ground:at.y)+(breakable?BreakableAt(unsigned(breakIndex)).lift:0.f);
  }else at.y+=1;
  if(!Pose(at)){Message(TS3CheatInvalid,"Cannot spawn at this position.");return;}
  // The capsule's item is unlocked in the save when it is picked up, so back the save up first.
  const char* lock=0;
  if(spawnIndex==toyCapsule){
   if(!c.toyBox){Message(TS3CheatNoGame,"Toy capsules are Toy Box only.");return;}
   lock=PickCapsuleLock();
   if(!lock){Message(TS3CheatInvalid,"Every toy capsule item is already unlocked.");return;}
   if(!BackupCurrency(c,0,3,0,lock)){Message(TS3CheatFault,"Save backup failed. The capsule was not spawned.");return;}
  }
  char params[1024],name[64];wsprintfA(name,"CheatProp_%lu_%u",GetTickCount(),++serial);
  if(breakable)BreakableParams(params,BreakableAt(unsigned(breakIndex)));
  else if(spawnIndex<TS3ObjectProps)wsprintfA(params,"class=compactor;destroyWhenDead=True;propTargetable=True;propCarryable=True;voiceset=Pickup;model_name=characters/Carriable/%s;anim1=Characters/Carriable.sx;behaviorMapFile=Characters/Carriable.bmx;AddComponent_AiBehaviorControl=True;enableShutdown=True;shutdownDistance=30;",models[spawnIndex]);
  // Mr. Wobbles comes in 12 colours (MrWobbles01-12): each spawn picks one.
  else if(spawnIndex<TS3ObjectFirstBreakable)wsprintfA(params,animalParams[spawnIndex-TS3ObjectProps],spawnIndex==mrWobbles?unsigned((GetTickCount()/16+serial)%12+1):0U);
  else if(spawnIndex==goldRock)lstrcpynA(params,goldRockParams,sizeof(params));
  else wsprintfA(params,capsuleParams,lock);
  // Exactly the parameter-constructor / create / name-setup / free sequence
  // used by native script callbacks. Runs after the actor traversal.
  unsigned __int64 set[3]={};
  ((void*(*)(void*,const char*))A(0x4f1c60))(set,params);
  void* actor=((void*(*)(void*,const Vec*,float,bool,bool))A(0x554a80))(set,&at,0.f,false,false);
  if(actor){((void(*)(void*,const char*,void*))A(0x557ba0))(actor,name,0);spawned[free]=At<unsigned __int64>(actor,0x38);spawnedActors[free]=actor;carryFixFrames[free]=spawnIndex==kickball?120:0;breakTicks[free]=breakable?breakIntact+unsigned(breakIndex):0;}
  ((void(*)(void*))A(0x4f2870))(set);
  if(lock&&actor)Diagnostics::Writef(Diagnostics::Info,"[Objects] Toy capsule holds %s",lock);
  Message(actor?TS3CheatOk:TS3CheatFault,!actor?"The game could not create this object here.":lock?"Toy capsule spawned. Walk into it to unlock its item.":"Object spawned in front of you.");
 }__except(EXCEPTION_EXECUTE_HANDLER){Message(TS3CheatFault,"Object creation stopped after a game-state change. Do not repeat immediately.");}
}
static void Install(){
 __try{
  ready=true;
#include "ModPlayerObjectsGuards.h"
 }__except(EXCEPTION_EXECUTE_HANDLER){ready=false;}
}
}

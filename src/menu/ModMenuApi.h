#pragma once
// Shared by dinput8.dll and TS3ModMenu.dll. Raise TS3MenuApiVersion whenever a struct or command
// changes, so a mismatched pair of DLLs refuses to connect.
#include <stdint.h>
inline constexpr uint32_t TS3MenuApiVersion=18;
// Objects: every carriable model the game ships (assets/characters/carriable),
// minus five without carry motions or with no real model, then the carryable
// animals, then the breakables that only the backend breaks (gift presents, the
// Zurg target and two asteroids), then the gold rock and the toy capsule, last.
// Order is shared with the menu's names/categories.
inline constexpr unsigned TS3ObjectProps=27,TS3ObjectAnimals=18,TS3ObjectBreakables=6,TS3ObjectExtras=2;
inline constexpr unsigned TS3ObjectFirstBreakable=TS3ObjectProps+TS3ObjectAnimals,TS3ObjectFirstExtra=TS3ObjectFirstBreakable+TS3ObjectBreakables;
inline constexpr unsigned TS3ObjectCount=TS3ObjectFirstExtra+TS3ObjectExtras;
// Toy Box places: native avatar start/drop-in points in the WesternTown hub scene.
inline constexpr unsigned TS3PlaceCount=11;
inline constexpr unsigned TS3VehicleCount=12;
// Teleport > Worlds. The first four are Toy Box (Town, then the Spaceport, Enchanted Glen and
// Haunted House interiors); the rest are the story levels and their parts, for Story Mode.
inline constexpr unsigned TS3ToyBoxWorldCount=4;
inline constexpr unsigned TS3WorldCount=14;
// Debug category: levels and maps the PC game never loads.
inline constexpr unsigned TS3DebugItemCount=25;
inline bool TS3VehicleIsCar(unsigned i){return i<4||(i>=6&&i<=9)||i==11;}

// Fixed-width POD ABI between dinput8 (game thread) and the in-game renderer.
// Callbacks never expose game pointers or accept memory addresses.
enum TS3CheatAction : uint32_t {
 TS3CheatFlightToggle=1, TS3CheatFlightSpeed=2,
 TS3CheatRememberPosition=3, TS3CheatReturnPosition=4,
 TS3CheatAddCoins=5, TS3CheatAddPixar=6, TS3CheatGodToggle=7, TS3CheatSpawnObject=8, TS3CheatClearObjects=9, TS3CheatSuperSpeed=10, TS3CheatSuperJump=11, TS3CheatEquipWeapon=12,
 TS3CheatSpawnNpc=13, TS3CheatClearNpcs=14, TS3CheatZurgTransform=15, TS3CheatFreezeTimers=16,
 TS3CheatSpawnVehicle=17, TS3CheatWorldSky=18, TS3CheatRunMultiplier=19,
 TS3CheatJumpMultiplier=20, TS3CheatClearPosition=21, TS3CheatClearVehicles=22,
 TS3CheatTeleportPlace=23, TS3CheatBuzzLaser=24, TS3CheatSwitchCharacter=25, TS3CheatTravelWorld=26, TS3CheatDebugItem=27
};
enum TS3CheatResult : uint32_t {
 TS3CheatNone=0, TS3CheatOk=1, TS3CheatNoGame=2, TS3CheatStale=3,
 TS3CheatBusy=4, TS3CheatInvalid=5, TS3CheatFault=6,
 TS3CheatMaxBalance=7, TS3CheatNoPosition=8, TS3CheatPartial=9
};
struct TS3CheatCommand {
 uint32_t id, contextId, action, amount;
 float value;
};
struct TS3CheatSnapshot {
 uint32_t version, tick, contextId, gameReady, toyBox, currencyReady;
 // currencyPending: 0 = idle, 1 = coins, 2 = Pixar Balls.
 uint32_t flightEnabled, savedPosition, currencyPending, lastCommandId, result;
 int32_t slot, coins, pixar;
 float flightSpeed;
 char status[128];
 uint32_t teleportPending,returnAvailable;
 uint32_t godEnabled,objectsReady,spawnPending;
 uint32_t superSpeed,superJump,movementReady,weaponMask;
 uint32_t npcsReady,npcPending,spawnedNpcs;
 uint32_t spawnedObjects;
 uint32_t zurgReady,zurgActive;
 uint32_t timersReady,timersFrozen;
 uint32_t vehiclesReady,vehiclePending,skyReady,skyPending;
 uint32_t vehicleSummonedMask,vehicleAvailableMask,vehicleSpawnedMask;
 uint32_t spawnedVehicles;
 uint32_t positionMask,returnMask;
 float runMultiplier,jumpMultiplier;
 int32_t activeSky; // -1 unknown; menu sky index from native current-world selection.
 uint32_t placesReady; // main Toy Box hub world, travel idle.
 uint32_t buzzLaserReady,buzzLaserEnabled; // Toy Box Buzz; laser forced as in st_buzzgame.
 uint32_t characterReady; // Toy Box player; Player > Character switch possible.
 int32_t character; // 0 Woody, 1 Buzz, 2 Jessie, -1 other (Zurg) or unknown. Also the command amount.
 uint32_t worldsReady;   // Teleport > Worlds can be used now (a listed world of either mode, no travel running).
 int32_t currentWorld;   // index in the Worlds list, -1 for any other world or unknown.
 uint32_t debugReady;    // Debug items can be used now (any gameplay, no travel running).
 int32_t debugWorld;     // index of the Debug world that is loaded, -1 for any other world.
 // 0: Toy Box or a story level. 1: the Shooting Gallery, where only Debug works (there is no player character to
 // use; gameReady is still set so the menu opens). 2: another Debug world (the menu shows "???").
 uint32_t place;
};
// One line of the session log. level: 0 TRACE, 1 DEBUG, 2 INFO, 3 SUCCESS, 4 WARNING, 5 ERROR, 6 FATAL.
// time: milliseconds since local midnight. sequence counts up from 0 for the whole session.
struct TS3LogLine { uint32_t sequence, level, time; char text[232]; };
struct TS3CheatMenuApi {
 uint32_t version, bytes;
 void (*SetOpen)(uint32_t open);
 bool (*ReadSnapshot)(TS3CheatSnapshot* out,uint32_t bytes);
 bool (*Submit)(const TS3CheatCommand* command,uint32_t bytes);
 void (*Log)(uint32_t level,const char* text);                       // add a line to the session log
 uint32_t (*ReadLog)(uint32_t first,TS3LogLine* out,uint32_t max);   // lines with sequence >= first
};
// SetOpen(1) once per visible frame; expires after 750 ms without refresh.
// SetOpen(2) requests one gameplay snapshot without opening or capturing input.
// SetOpen(0) on close/device loss. ReadSnapshot is a cheap copy, not a scan.
// SetOpen(3) when the game window is asked to close (Alt+F4, the X button, Windows shutting down):
// an error after that is reported as the game closing with an error, not as a crash.
// Submit accepts one outstanding command; observe lastCommandId before another.
// Commands are accepted on the game's actor update thread and are context-bound.
// Region travel is deferred to the native main-loop callback for safe streaming.
typedef const TS3CheatMenuApi* (*TS3GetCheatMenuApiFn)(uint32_t version);


// NPC selection is category in the low byte and a validated variant in the next byte.
// Townsperson variant zero randomises a verified native outfit; 1..8 select one.
inline bool TS3ValidNpcSelection(uint32_t selection){
 const uint32_t counts[]={9,17,1,5,1,3,2,18};
 uint32_t group=selection&255,variant=selection>>8;
 return group<8&&variant<counts[group];
}

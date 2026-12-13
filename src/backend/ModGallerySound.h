#pragma once
// Shooting Gallery sound effects. The PC port maps each original sound bank (.fev) to its converted
// .bank through data_dx/sound/bank_name_replacement.txt, read once at startup by 26e2a0. That table has
// no line for shooting_gallery.fev, although shooting_gallery_shooting_gallery_se.bank ships, so the
// gallery plays only its music and Woody's lines. Rather than edit the game's file, the mod hands the
// loader one more line when it reaches the end of the table, so the fix comes and goes with the mod.
// The loader reads lines through 25b950(file, buffer, size), which copies one line (newline included)
// and returns false at the end of the file. Its two calls (first line at 26e310, the rest at 26ea42) are
// pointed at the functions below with CallRelay.
// Installed from DllMain (which sets the game's base first), before the game reads the table. If the table
// already lists the gallery bank (an edited file), nothing is added.
namespace GallerySound {
typedef bool(*ReadLineFn)(void*,char*,unsigned);
static ReadLineFn original; // the game's line reader
static bool installed;      // both calls point at the relay
static bool added;          // the line was handed to the loader (for the log)
static bool listed,given;   // this read of the table: already has the line / line handed over

static const char line[]="shooting_gallery.fev,shooting_gallery_shooting_gallery_se.bank";
static bool Contains(const char* text,const char* part){
 for(;*text;++text){const char* a=text;const char* b=part;while(*a&&*b&&*a==*b){++a;++b;}if(!*b)return true;}
 return false;
}
static bool ReadLine(void* file,char* buffer,unsigned size){
 if(original(file,buffer,size)){if(!listed&&Contains(buffer,"shooting_gallery.fev"))listed=true;return true;}
 // End of the table: one extra line, in the same form as the table's own last line (no newline).
 if(listed||given||!buffer||size<sizeof(line))return false;
 for(unsigned i=0;i<sizeof(line);++i)buffer[i]=line[i];
 given=added=true;return true;
}
static bool FirstLine(void* file,char* buffer,unsigned size){listed=given=false;return ReadLine(file,buffer,size);}

static void Install(){
 __try{
  const ULONG_PTR sites[2]={0x26e310,0x26ea42};void* hooks[2]={(void*)FirstLine,(void*)ReadLine};
  // The table name and both calls must be the game's own, and both must read 0x800-byte lines into the
  // same buffer (mov r8d,0x800 / lea rdx,[rbp+0xf0] right before each call).
  const BYTE args[]={0x41,0xb8,0x00,0x08,0x00,0x00,0x48,0x8d,0x95,0xf0,0x00,0x00,0x00};
  if(lstrcmpA((const char*)A(0x7bb188),"bank_name_replacement.txt"))return;
  for(unsigned i=0;i<2;++i){
   if(!CallRelay::OriginalCall(sites[i],0x25b950))return;
   const BYTE* before=(const BYTE*)A(sites[i]-3-sizeof(args));
   for(unsigned k=0;k<sizeof(args);++k)if(before[k]!=args[k])return;
  }
  original=(ReadLineFn)A(0x25b950);
  if(!CallRelay::Install(sites,hooks,2))return;
  installed=true;
 }__except(1){}
}
}

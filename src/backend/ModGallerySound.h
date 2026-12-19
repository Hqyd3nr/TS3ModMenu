#pragma once
// Sound effects for worlds the PC version loads without all of their sound banks. A world's banks are loaded
// only through its section in FileList.txt (startup.zip), named after the world's folder (the name the level
// start hands World_SetWorldPath; loader 497810, section lookup 48c620: no section, no banks). Banks loaded
// for one world stay for the next, which the game relies on for second parts: Bonnie's House part 2 and
// Buzz's video game part 2 are normally reached from part 1, so their own lists lack part 1's banks (Bonnie
// part 2 has no section at all). Teleport goes straight to them, so the mod gives them part 1's banks too.
// Worlds the PC game never loads have no section either: the Wii parts the PC levels absorbed (TrainStub,
// ST_AndysBasement, ST_BuzzFlight) get the Wii's lists (data.zip filelist_wii.txt), the unused Toy Box maps
// get the list of the world each was built from (Stunt Park, Western Town).
// The list also asks for "jessie.fev" where the bank is jesse.fev; that bank only holds one placeholder sound
// (jesse_temp3) nothing plays, so it is left alone.
// FileList.txt is read once at startup by 4979a0, which loads the whole file through 250b60 (4979de) and frees
// it through 24f400 (497d0d); both calls are relayed. A header names a section; a repeated header adds to
// the same section and a new one is made at its first line (497b45-497ce1), so the mod appends sections with
// only the banks each world lacks. A bank the file already lists for that world is left alone.
namespace WorldSounds {
typedef BYTE*(*LoadFn)(const char*,int*,ULONG_PTR,ULONG_PTR,ULONG_PTR);
typedef void(*FreeFn)(void*);
static LoadFn load;       // the game's file loader and the matching free
static FreeFn release;
static bool installed;    // both calls point at the relay
static unsigned added;    // worlds given banks (for the log)
static BYTE* given;       // the longer copy of the file, until the game frees it
struct Section{const char* name;const char* const* banks;};
static const char* const trainStub[]={"trainstub.fev","woody.fev","cows_train.fev","greenalien.fev",0};
static const char* const basement[]={"st_andysbasement.fev","paratroopers.fev","buzz.fev","woody.fev",0};
static const char* const buzzFlight[]={"st_buzzgame.fev","st_buzzflight.fev","buzz.fev",0};
static const char* const stuntPark[]={"westerntown.fev","buzz.fev","wt_stunt_park.fev","cows.fev",0};
static const char* const westernTown[]={"ufo.fev","buzz.fev","bullseye.fev","greenalien.fev","cows.fev","bendito.fev",
 "caterpillar.fev","dragon.fev","westerntown.fev","paratroopers.fev","wt_characters.fev","zurg_main.fev",0};
static const char* const bonnie[]={"st_bonnie_woody.fev","st_bonnie_woody_rocket.fev","woody.fev",0};   // part 1's list
static const char* const buzzGame[]={"st_buzzflight.fev","st_buzzgame.fev","buzz.fev","zurgbot.fev",0};  // part 1's list
static const Section sections[]={
 {"TrainStub",trainStub},{"ST_AndysBasement",basement},{"ST_BuzzFlight",buzzFlight},{"WT_SkatePark",stuntPark},
 {"WT_Trendy",westernTown},{"wt_trendynoai",westernTown},{"wt_trendynobldg",westernTown},
 {"ST_Bonnie_Woody_Rocket",bonnie},{"ST_BuzzGame_INT",buzzGame}};
static const unsigned sectionCount=sizeof(sections)/sizeof(sections[0]);
static char Lower(char c){return c>='A'&&c<='Z'?char(c+32):c;}
// Whether text[at..at+length) is word, in any case.
static bool Same(const BYTE* text,int at,int length,const char* word){
 int k=0;while(k<length&&word[k]&&Lower((char)text[at+k])==Lower(word[k]))++k;
 return k==length&&!word[k];
}
// Whether the file already lists bank under a "[section]" header (any case), the way the game reads it:
// one entry per line, leading blanks skipped, a // comment or trailing blanks ignored.
static bool Listed(const BYTE* text,int size,const char* section,const char* bank){
 bool inside=false;
 for(int i=0;i<size;){
  int end=i;while(end<size&&text[end]!='\n'&&text[end]!='\r'&&text[end])++end;
  int a=i;while(a<end&&(text[a]==' '||text[a]=='\t'))++a;
  if(a<end&&text[a]=='['){int b=a+1;while(b<end&&text[b]!=']')++b;inside=b<end&&Same(text,a+1,b-a-1,section);}
  else if(inside){int b=a;while(b<end&&text[b]!=' '&&text[b]!='\t'&&!(text[b]=='/'&&b+1<end&&text[b+1]=='/'))++b;if(b>a&&Same(text,a,b-a,bank))return true;}
  i=end+1;
 }
 return false;
}
static void Append(BYTE* to,int& at,const char* text){while(*text)to[at++]=(BYTE)*text++;}
static BYTE* Load(const char* name,int* size,ULONG_PTR a,ULONG_PTR b,ULONG_PTR c){
 BYTE* text=load(name,size,a,b,c);
 __try{
  if(!text||!size||*size<0||!name||lstrcmpiA(name,"FileList.txt")||given)return text;
  // missing[i]: bit k set when sections[i] lacks its k-th bank.
  unsigned missing[sectionCount];int extra=0;unsigned count=0;
  for(unsigned i=0;i<sectionCount;++i){
   missing[i]=0;
   for(unsigned k=0;sections[i].banks[k];++k)if(!Listed(text,*size,sections[i].name,sections[i].banks[k])){missing[i]|=1u<<k;extra+=lstrlenA(sections[i].banks[k])+2;}
   if(missing[i]){extra+=5+lstrlenA(sections[i].name);++count;}   // \r\n[name]\r\n
  }
  if(!count)return text;
  BYTE* copy=(BYTE*)HeapAlloc(GetProcessHeap(),0,SIZE_T(*size)+extra+1);
  if(!copy)return text;
  int at=*size;for(int i=0;i<at;++i)copy[i]=text[i];
  for(unsigned i=0;i<sectionCount;++i){
   if(!missing[i])continue;
   Append(copy,at,"\r\n[");Append(copy,at,sections[i].name);Append(copy,at,"]\r\n");
   for(unsigned k=0;sections[i].banks[k];++k)if(missing[i]&(1u<<k)){Append(copy,at,sections[i].banks[k]);Append(copy,at,"\r\n");}
  }
  copy[at]=0;
  release(text);
  given=copy;*size=at;added=count;
  return copy;
 }__except(1){}
 return text;
}
static void Free(void* text){
 if(text&&text==given){given=0;HeapFree(GetProcessHeap(),0,text);return;}
 release(text);
}
static void Install(){
 __try{
  // The parser must be the game's own: its one caller hands it "FileList.txt", and it loads and frees the
  // file with the calls below.
  if(lstrcmpA((const char*)A(0x7f9b70),"FileList.txt")||!CallRelay::OriginalCall(0x5caf9c,0x4979a0))return;
  if(!CallRelay::OriginalCall(0x4979de,0x250b60)||!CallRelay::OriginalCall(0x497d0d,0x24f400))return;
  load=(LoadFn)A(0x250b60);release=(FreeFn)A(0x24f400);
  const ULONG_PTR sites[2]={0x4979de,0x497d0d};void* hooks[2]={(void*)Load,(void*)Free};
  installed=CallRelay::Install(sites,hooks,2);
 }__except(1){}
}
}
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
 WorldSounds::Install();   // same moment: before the game reads its files at startup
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

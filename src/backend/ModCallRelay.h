#pragma once
// Points some of the game's own call instructions at the mod's functions. Each call site keeps its
// E8 rel32 form; only the target changes, to a small relay page next to the game (an absolute jump per
// hook), so no game function's code is copied or moved. Callers check every site with OriginalCall
// first, so another build (or another mod that already moved the call) leaves the game untouched.
namespace CallRelay {
static bool OriginalCall(ULONG_PTR site,ULONG_PTR target){return *(BYTE*)A(site)==0xe8&&A(site)+5+*(LONG*)A(site+1)==A(target);}
// sites: game RVAs of E8 calls; hooks: the function each one should call instead. All or nothing.
static bool Install(const ULONG_PTR* sites,void* const* hooks,unsigned count){
 if(!count||count>16)return false;
 BYTE* relay=0;ULONG_PTR origin=A(0)&~ULONG_PTR(0xffff);
 // Within rel32 reach of the game: the first free 64 KB slot above or below it.
 for(ULONG_PTR delta=0x10000;delta<0x70000000&&!relay;delta+=0x10000){
  relay=(BYTE*)VirtualAlloc((void*)(origin+delta),4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
  if(!relay&&origin>delta)relay=(BYTE*)VirtualAlloc((void*)(origin-delta),4096,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);
 }
 if(!relay)return false;
 for(unsigned i=0;i<count;++i){BYTE* p=relay+i*16;p[0]=0xff;p[1]=0x25;*(DWORD*)(p+2)=0;*(void**)(p+6)=hooks[i];}   // jmp [rip+0]; address
 DWORD unused;if(!VirtualProtect(relay,4096,PAGE_EXECUTE_READ,&unused)){VirtualFree(relay,0,MEM_RELEASE);return false;}
 FlushInstructionCache(GetCurrentProcess(),relay,count*16);
 DWORD protection[16];unsigned writable=0;
 for(;writable<count;++writable)if(!VirtualProtect((void*)A(sites[writable]+1),4,PAGE_EXECUTE_READWRITE,&protection[writable]))break;
 if(writable!=count){while(writable){--writable;VirtualProtect((void*)A(sites[writable]+1),4,protection[writable],&unused);}VirtualFree(relay,0,MEM_RELEASE);return false;}
 for(unsigned i=0;i<count;++i){*(LONG*)A(sites[i]+1)=(LONG)((ULONG_PTR)(relay+i*16)-(A(sites[i])+5));FlushInstructionCache(GetCurrentProcess(),(void*)A(sites[i]),5);}
 for(unsigned i=count;i--;)VirtualProtect((void*)A(sites[i]+1),4,protection[i],&unused);
 return true;
}
}

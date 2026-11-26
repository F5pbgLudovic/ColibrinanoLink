// ftd2xx.dll intermediaire : (1) ne montre que la ColibriNANO ; (2) journalise les appels (ftlog.txt)
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "exports.h"
typedef unsigned long (__stdcall *fCreate)(unsigned long*);
typedef unsigned long (__stdcall *fDetail)(unsigned long,unsigned long*,unsigned long*,unsigned long*,unsigned long*,char*,char*,void*);
typedef unsigned long (__stdcall *fOpen)(void*,void**);
typedef unsigned long (__stdcall *fList)(void*,void*,unsigned long);
typedef unsigned long (__stdcall *fRW)(void*,void*,unsigned long,unsigned long*);
typedef unsigned long (__stdcall *fH)(void*);
typedef unsigned long (__stdcall *fHD)(void*,unsigned long);
typedef unsigned long (__stdcall *fHDD)(void*,unsigned long,unsigned long);
typedef unsigned long (__stdcall *fBM)(void*,unsigned char,unsigned char);
typedef unsigned long (__stdcall *fLT)(void*,unsigned char);
typedef unsigned long (__stdcall *fFC)(void*,unsigned short,unsigned char,unsigned char);
static HMODULE R; static fCreate pC; static fDetail pD; static fOpen pO; static fList pL;
static fRW pW,pRd,pUA; static fH pRes,pCl; static fHD pPu; static fHDD pUSB,pTO; static fBM pBM; static fLT pLT; static fFC pFC;
static unsigned long map_[32]; static unsigned long nmap=0; static FILE* lg; static DWORD t0; static unsigned long long rdTotal=0; static unsigned rdCalls=0; static int seen=0;
static void L(const char* fmt,...){ if(!lg) return; va_list a; va_start(a,fmt); fprintf(lg,"[%6lu] ",GetTickCount()-t0); vfprintf(lg,fmt,a); fputc('\n',lg); fflush(lg); va_end(a); }
static void hex(const char* tag,const void* p,unsigned long n){ if(!lg) return; fprintf(lg,"[%6lu] %s (%lu octets):",GetTickCount()-t0,tag,n); for(unsigned long i=0;i<n&&i<96;i++) fprintf(lg," %02x",((unsigned char*)p)[i]); fputc('\n',lg); fflush(lg); }
static void init(){
  if(R) return; R=LoadLibraryA("ftd2xx_real.dll"); t0=GetTickCount(); lg=fopen("ftlog.txt","a");
  pC=(fCreate)GetProcAddress(R,"FT_CreateDeviceInfoList"); pD=(fDetail)GetProcAddress(R,"FT_GetDeviceInfoDetail");
  pO=(fOpen)GetProcAddress(R,"FT_Open"); pL=(fList)GetProcAddress(R,"FT_ListDevices");
  pW=(fRW)GetProcAddress(R,"FT_Write"); pRd=(fRW)GetProcAddress(R,"FT_Read"); pUA=(fRW)GetProcAddress(R,"FT_EE_UARead");
  pRes=(fH)GetProcAddress(R,"FT_ResetDevice"); pCl=(fH)GetProcAddress(R,"FT_Close"); pPu=(fHD)GetProcAddress(R,"FT_Purge");
  pUSB=(fHDD)GetProcAddress(R,"FT_SetUSBParameters"); pTO=(fHDD)GetProcAddress(R,"FT_SetTimeouts");
  pBM=(fBM)GetProcAddress(R,"FT_SetBitMode"); pLT=(fLT)GetProcAddress(R,"FT_SetLatencyTimer"); pFC=(fFC)GetProcAddress(R,"FT_SetFlowControl");
  unsigned long n=0; pC(&n); nmap=0;
  for(unsigned long i=0;i<n&&nmap<32;i++){ unsigned long fl,ty,id,loc; char s[64]={0},d[64]={0}; void*h; pD(i,&fl,&ty,&id,&loc,s,d,&h);
    if(strncmp(d,"Colibri",7)==0) map_[nmap++]=i; }
}
extern "C" {
unsigned long __stdcall My_FT_Open(int idx,void** h){ init(); if(idx<0||(unsigned long)idx>=nmap){L("Open(%d) refuse (hors ColibriNANO)",idx);return 2;} unsigned long r=pO((void*)(INT_PTR)map_[idx],h); L("Open(%d->reel %lu)=%lu",idx,map_[idx],r); return r; }
unsigned long __stdcall My_FT_ListDevices(void* a1,void* a2,unsigned long fl){ init();
  if(fl&0x80000000UL){ *(unsigned long*)a1=nmap; return 0; }
  if(fl&0x40000000UL){ unsigned long i=(unsigned long)(INT_PTR)a1; if(i>=nmap) return 2; return pL((void*)(INT_PTR)map_[i],a2,fl); }
  if(fl&0x20000000UL){ char** arr=(char**)a1; for(unsigned long i=0;i<nmap;i++){ unsigned long r=pL((void*)(INT_PTR)map_[i],arr[i],(fl&3)|0x40000000UL); if(r) return r; } arr[nmap]=0; *(unsigned long*)a2=nmap; return 0; }
  return pL(a1,a2,fl); }
unsigned long __stdcall My_FT_Write(void* h,void* b,unsigned long n,unsigned long* w){ init(); hex("WRITE",b,n); unsigned long r=pW(h,b,n,w); L("  -> %lu ecrit=%lu",r,w?*w:0); return r; }
unsigned long __stdcall My_FT_Read(void* h,void* b,unsigned long n,unsigned long* g){ init(); unsigned long r=pRd(h,b,n,g); rdCalls++; if(g) rdTotal+=*g; if(n<=64){ hex("READ",b,g?*g:0); } else if(*g>0&&!seen++){ hex("  1er flux",b,*g); } else if((rdCalls%500)==0){ L("READ demande=%lu recu=%lu (appels=%u total=%llu)",n,g?*g:0,rdCalls,rdTotal); if(g&&*g) hex("  debut flux",b,*g);} return r; }
unsigned long __stdcall My_FT_EE_UARead(void* h,void* b,unsigned long n,unsigned long* g){ init(); unsigned long r=pUA(h,b,n,g); hex("EE_UARead",b,g?*g:0); return r; }
unsigned long __stdcall My_FT_SetBitMode(void* h,unsigned char m,unsigned char mode){ init(); L("SetBitMode mask=%02x mode=%02x",m,mode); return pBM(h,m,mode); }
unsigned long __stdcall My_FT_SetUSBParameters(void* h,unsigned long a,unsigned long b){ init(); L("SetUSBParameters in=%lu out=%lu",a,b); return pUSB(h,a,b); }
unsigned long __stdcall My_FT_SetLatencyTimer(void* h,unsigned char t){ init(); L("SetLatencyTimer %u",t); return pLT(h,t); }
unsigned long __stdcall My_FT_SetTimeouts(void* h,unsigned long a,unsigned long b){ init(); L("SetTimeouts read=%lu write=%lu",a,b); return pTO(h,a,b); }
unsigned long __stdcall My_FT_SetFlowControl(void* h,unsigned short f,unsigned char x,unsigned char y){ init(); L("SetFlowControl %u %u %u",f,x,y); return pFC(h,f,x,y); }
unsigned long __stdcall My_FT_ResetDevice(void* h){ init(); L("ResetDevice"); return pRes(h); }
unsigned long __stdcall My_FT_Purge(void* h,unsigned long m){ init(); L("Purge %lu",m); return pPu(h,m); }
unsigned long __stdcall My_FT_Close(void* h){ init(); L("Close"); return pCl(h); }
}
BOOL WINAPI DllMain(HINSTANCE,DWORD,LPVOID){return TRUE;}

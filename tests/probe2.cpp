// Sonde 2 : probe2.exe <SampleRateID> -> ecrit l'ini, ouvre, mesure le debit reel
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include <stdlib.h>
typedef bool (__stdcall *InitHW_t)(char*,char*,int&);
typedef bool (__stdcall *OpenHW_t)();
typedef int  (__stdcall *StartHW_t)(long);
typedef void (__stdcall *StopHW_t)();
typedef void (__stdcall *CloseHW_t)();
typedef long (__stdcall *GetHWSR_t)();
typedef int  (__stdcall *SetHWLO_t)(long);
typedef void (*CB_t)(int,int,float,void*);
typedef void (__stdcall *SetCB_t)(CB_t);
static volatile LONG64 total=0;
static void cb(int cnt,int status,float lo,void* data){ if(cnt>0) total+=cnt; }
static LONG CALLBACK veh(PEXCEPTION_POINTERS e){ if(e->ExceptionRecord->ExceptionCode==0xC0000005){ HMODULE m=0; GetModuleHandleExA(6,(LPCSTR)e->ExceptionRecord->ExceptionAddress,&m); char n[260]={0}; GetModuleFileNameA(m,n,260); printf("ACCESS VIOLATION addr=%p module=%s base=%p rva=%x info0=%d addr=%p\n",e->ExceptionRecord->ExceptionAddress,n,m,(unsigned)((char*)e->ExceptionRecord->ExceptionAddress-(char*)m),(int)e->ExceptionRecord->ExceptionInformation[0],(void*)e->ExceptionRecord->ExceptionInformation[1]); } return EXCEPTION_CONTINUE_SEARCH; }
int main(int argc,char**argv){ AddVectoredExceptionHandler(1,veh);
  setvbuf(stdout,NULL,_IONBF,0);
  if(argc>1){ FILE*f=fopen("ColibriNano_settings.ini","w"); fprintf(f,"[General]\nSampleRateID=%s\nATT=0\nDevice=0\n",argv[1]); fclose(f); }
  HMODULE h=LoadLibraryA("ExtIO_ColibriNANO.dll"); if(!h){printf("LoadLibrary echec\n");return 1;}
  auto InitHW=(InitHW_t)GetProcAddress(h,"InitHW"); auto OpenHW=(OpenHW_t)GetProcAddress(h,"OpenHW");
  auto StartHW=(StartHW_t)GetProcAddress(h,"StartHW"); auto StopHW=(StopHW_t)GetProcAddress(h,"StopHW");
  auto CloseHW=(CloseHW_t)GetProcAddress(h,"CloseHW"); auto GetHWSR=(GetHWSR_t)GetProcAddress(h,"GetHWSR");
  auto SetHWLO=(SetHWLO_t)GetProcAddress(h,"SetHWLO"); auto SetCB=(SetCB_t)GetProcAddress(h,"SetCallback");
  long lo=argc>2?atol(argv[2]):7100000; char name[256]={0},model[256]={0}; int type=0;
  puts("init"); InitHW(name,model,type); puts("open"); OpenHW(); { DWORD t0=GetTickCount(); while(GetTickCount()-t0<1500){ MSG m; while(PeekMessage(&m,0,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessage(&m);} Sleep(5);} } puts("cb"); SetCB(cb); puts("lo"); printf("pre SR=%ld\n",GetHWSR()); SetHWLO(lo); puts("sr");
  long sr=GetHWSR(); puts("start"); int n=StartHW(lo); puts("started");
  DWORD t=GetTickCount(); while(GetTickCount()-t<2000){ MSG m; while(PeekMessage(&m,0,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessage(&m);} Sleep(1);}
  printf("ID=%s GetHWSR=%ld StartHW=%d mesure=%lld ech/2s => %.0f /s\n",argc>1?argv[1]:"-",sr,n,(long long)total,total/2.0);
  StopHW(); CloseHW(); return 0;
}

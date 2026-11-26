// Sonde : charge ExtIO_ColibriNANO.dll, ouvre la cle, compte les echantillons recus
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <math.h>
typedef bool (__stdcall *InitHW_t)(char*,char*,int&);
typedef bool (__stdcall *OpenHW_t)();
typedef int  (__stdcall *StartHW_t)(long);
typedef void (__stdcall *StopHW_t)();
typedef void (__stdcall *CloseHW_t)();
typedef long (__stdcall *GetHWSR_t)();
typedef int  (__stdcall *SetHWLO_t)(long);
typedef long (__stdcall *GetHWLO_t)();
typedef void (*CB_t)(int,int,float,void*);
typedef void (__stdcall *SetCB_t)(CB_t);
static volatile LONG64 total=0; static volatile LONG calls=0; static int firstcnt=0; static int16_t first[16]; static unsigned char raw[8192]; static int rawn=0;
static void cb(int cnt,int status,float lo,void* data){
  if(cnt>0){ total+=cnt; if(!firstcnt){firstcnt=cnt; memcpy(first,data,sizeof(first)); memcpy(raw,data,cnt*8>8192?8192:cnt*8); rawn=cnt;} calls++; }
  else printf("status cb: cnt=%d status=%d\n",cnt,status);
}
int main(int argc,char**argv){ setvbuf(stdout,NULL,_IONBF,0); if(argc>1){FILE*f=fopen("ColibriNano_settings.ini","w"); fprintf(f,"[General]
SampleRateID=%s
ATT=0
Device=0
",argv[1]); fclose(f);}
  HMODULE h=LoadLibraryA("ExtIO_ColibriNANO.dll"); if(!h){printf("LoadLibrary echec %lu\n",GetLastError());return 1;}
  auto InitHW=(InitHW_t)GetProcAddress(h,"InitHW"); auto OpenHW=(OpenHW_t)GetProcAddress(h,"OpenHW");
  auto StartHW=(StartHW_t)GetProcAddress(h,"StartHW"); auto StopHW=(StopHW_t)GetProcAddress(h,"StopHW");
  auto CloseHW=(CloseHW_t)GetProcAddress(h,"CloseHW"); auto GetHWSR=(GetHWSR_t)GetProcAddress(h,"GetHWSR");
  auto SetHWLO=(SetHWLO_t)GetProcAddress(h,"SetHWLO"); auto GetHWLO=(GetHWLO_t)GetProcAddress(h,"GetHWLO");
  auto SetCB=(SetCB_t)GetProcAddress(h,"SetCallback");
  char name[256]={0},model[256]={0}; int type=0;
  bool ok=InitHW(name,model,type); printf("InitHW=%d name='%s' model='%s' type=%d\n",ok,name,model,type);
  ok=OpenHW(); printf("OpenHW=%d\n",ok);
  SetCB(cb);
  printf("SR=%ld LO=%ld\n",GetHWSR(),GetHWLO());
  puts("avant SetHWLO"); SetHWLO(7100000); puts("apres SetHWLO");
  int n=StartHW(7100000); printf("StartHW=%d\n",n);
  {DWORD t=GetTickCount(); while(GetTickCount()-t<2000){ MSG m; while(PeekMessage(&m,0,0,0,PM_REMOVE)){TranslateMessage(&m);DispatchMessage(&m);} Sleep(1);} }
  printf("recu: %lld echantillons en 3 s (%d appels), 1er bloc=%d ; SR=%ld LO=%ld\n",(long long)total,(int)calls,firstcnt,GetHWSR(),GetHWLO());
  for(int i=0;i<16;i++)printf("%d ",first[i]); printf("\n");
  { float* f=(float*)raw; int* q=(int*)raw; double pf=0,pq=0; int nf=0;
    for(int i=0;i<rawn*2;i++){ if(f[i]==f[i]&&fabs(f[i])<1e6){pf+=f[i]*(double)f[i];nf++;} pq+=(double)q[i]*q[i]; }
    printf("as float rms=%g (valid %d/%d) ; as int32 rms=%g\n",sqrt(pf/(nf?nf:1)),nf,rawn*2,sqrt(pq/(rawn*2)));
    for(int i=0;i<8;i++) printf("  [%d] float=%g int32=%d hex=%08x\n",i,f[i],q[i],q[i]); }
  StopHW(); CloseHW(); return 0;
}

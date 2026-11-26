#include <windows.h>
#include <stdio.h>
typedef unsigned long (__stdcall *CreateInfoList_t)(unsigned long*);
typedef unsigned long (__stdcall *GetInfoDetail_t)(unsigned long,unsigned long*,unsigned long*,unsigned long*,unsigned long*,char*,char*,void*);
int main(){ setvbuf(stdout,NULL,_IONBF,0);
 HMODULE h=LoadLibraryA("ftd2xx.dll"); if(!h){puts("no ftd2xx");return 1;}
 auto C=(CreateInfoList_t)GetProcAddress(h,"FT_CreateDeviceInfoList"); auto G=(GetInfoDetail_t)GetProcAddress(h,"FT_GetDeviceInfoDetail");
 unsigned long n=0; unsigned long r=C(&n); printf("status=%lu n=%lu\n",r,n);
 for(unsigned long i=0;i<n;i++){ unsigned long fl,ty,id,loc; char ser[64]={0},desc[64]={0}; void* hd; G(i,&fl,&ty,&id,&loc,ser,desc,&hd);
  printf("#%lu flags=0x%lx(open=%lu) type=%lu id=%08lx loc=%lx serial='%s' desc='%s'\n",i,fl,fl&1,ty,id,loc,ser,desc);}
 return 0;}

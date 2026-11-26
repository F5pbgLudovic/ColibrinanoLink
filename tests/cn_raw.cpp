#include "../src/colibri.h"
#include <stdio.h>
#include <stdlib.h>
int main(int argc,char**argv){
  int code=argc>1?atoi(argv[1]):2; double f=argc>2?atof(argv[2]):7100000; ColibriDevice d; std::string e;
  if(!d.open(e)){printf("%s\n",e.c_str());return 1;}
  FILE* fo=fopen("raw.bin","wb"); size_t tot=0;
  d.rawCb=[&](const uint8_t* p,size_t n){ if(tot<4000000){fwrite(p,1,n,fo);tot+=n;} };
  if(!d.start(code,f,nullptr,e)){printf("%s\n",e.c_str());return 1;}
  Sleep(2000); d.stop(); fclose(fo); printf("raw.bin %zu octets\n",tot); return 0; }

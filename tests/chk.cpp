#include <windows.h>
#include <stdio.h>
int main(){ HMODULE h=LoadLibraryA("ftd2xx.dll"); typedef unsigned long(__stdcall*L)(void*,void*,unsigned long);
 L f=(L)GetProcAddress(h,"FT_ListDevices"); unsigned long n=99; f(&n,0,0x80000000UL); printf("peripheriques vus: %lu\n",n);
 for(unsigned long i=0;i<n;i++){char d[64]={0},s[64]={0}; f((void*)(INT_PTR)i,d,0x40000002UL); f((void*)(INT_PTR)i,s,0x40000001UL); printf("#%lu desc=%s serie=%s\n",i,d,s);} return 0;}

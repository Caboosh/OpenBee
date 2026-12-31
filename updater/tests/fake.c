#include <stdint.h>
#include <stdlib.h>
#include <string.h>
static int fd=-1; void fake_set(int f){fd=f;}
void HidD_GetHidGuid(uint8_t*g){memset(g,0x42,16);}
static uint16_t cap(int i){return i==2||i==3?65:0;}
unsigned char HidD_GetPreparsedData(void*h,void**p){*p=(void*)0x1234;return 1;}
unsigned char HidD_FreePreparsedData(void*p){return p==(void*)0x1234;}
int HidP_GetCaps(void*p,uint16_t*c){for(int i=0;i<32;i++)c[i]=cap(i);return 0x00110000;}
void*SetupDiGetClassDevsW(uint8_t*g,void*e,void*p,uint32_t f){return f==0x12&&g[3]==0x42?(void*)7:(void*)-1;}
int SetupDiDestroyDeviceInfoList(void*s){return s==(void*)7;}
static const char*names[]={"\\\\?\\hid#vid_046d&pid_c52b#x","\\\\?\\HID#VID_2E3C&PID_AF01#6&1#{4d1e55b2}"};
int SetupDiEnumDeviceInterfaces(void*s,void*d,uint8_t*g,uint32_t i,uint32_t*it){if(it[0]!=32)abort();if(i>=2||fd<0)return 0;it[1]=i;return 1;}
int SetupDiGetDeviceInterfaceDetailW(void*s,uint32_t*it,uint8_t*b,int n,int*need,void*d){const char*q=names[it[1]];int l=strlen(q)+1;*need=4+2*l;if(!b||n<*need)return 0;if(*(uint32_t*)b!=8)abort();for(int i=0;i<l;i++)((uint16_t*)(b+4))[i]=q[i];return 1;}
void*CreateFileW(const uint16_t*n,uint32_t a,uint32_t sh,void*x,uint32_t how,uint32_t fl,void*t){if(fd<0||a!=0xC0000000u||how!=3||fl!=0x40000000||n[8]!='V')return (void*)-1;return (void*)(intptr_t)fd;}
int CancelIoEx(void*h,void*o){return 1;}

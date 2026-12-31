// Artery's own F415 USB bootloader code (ref/), with flash and USB replaced. Speaks 65-byte reports on a pty.
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <termios.h>
#include <sys/mman.h>
#include "ref/hid_iap_class.h"
void iap_init(void); iap_info_type iap_info;
uint32_t app_addr=0x08005000; static int m, locked=1, reports, drop=-1, refuse=-1, flip=-1, quit_at=-1, stale=0; static uint32_t crc; static FILE*lg; static const char*dump;
static int nrep;
void flash_unlock(void){locked=0;} void flash_lock(void){locked=1;}
static void chk(uint32_t a){ if(locked||a<0x08004C00||a>=0x08018000){fprintf(stderr,"BAD FLASH ACCESS %08x\n",a);exit(9);} }
void flash_sector_erase(uint32_t a){chk(a);memset((void*)(uintptr_t)(a&~1023u),0xFF,1024);}
void flash_word_program(uint32_t a,uint32_t v){chk(a);uint32_t*p=(void*)(uintptr_t)a;if(*p!=0xFFFFFFFF&&v!=*p){fprintf(stderr,"NOT ERASED %08x\n",a);exit(9);}*p=v;}
void crc_data_reset(void){crc=~0u;} uint32_t crc_data_get(void){return crc;}
uint32_t crc_one_word_calculate(uint32_t w){crc^=w;for(int i=0;i<32;i++)crc=crc&0x80000000u?crc<<1^0x04C11DB7:crc<<1;return crc;}
void delay_ms(int x){(void)x;}
static void save(void){FILE*f=fopen(dump,"wb");fwrite((void*)0x08000000,1,0x20000,f);fclose(f);}
usb_sts_type usb_iap_class_send_report(void*u,uint8_t*r,uint16_t n){(void)u;uint8_t b[65]={0};nrep++;
  if(nrep==drop)return 0; memcpy(b+1,r,n); if(nrep==refuse){b[3]=0;b[4]=0xFF;}
  if(stale&&nrep==stale){uint8_t z[65]={0,0x5A,0xA0,0xFF};(void)!write(m,z,65);}
  // reference fills the CRC/address bytes after iap_respond but before sending, so r is complete here
  if(write(m,b,65)!=65)exit(8); return 0;}
int main(int c,char**v){dump=v[1];lg=fopen(v[2],"wb");
 for(int i=3;i<c;i++){int n;if(sscanf(v[i],"drop=%d",&n)==1)drop=n;if(sscanf(v[i],"refuse=%d",&n)==1)refuse=n;if(sscanf(v[i],"flip=%d",&n)==1)flip=n;if(sscanf(v[i],"quit=%d",&n)==1)quit_at=n;if(sscanf(v[i],"stale=%d",&n)==1)stale=n;if(sscanf(v[i],"app=%x",&n)==1)app_addr=n;}
 uint8_t*fl=mmap((void*)0x08000000,0x20000,3,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED,-1,0);
 FILE*o=fopen(dump,"rb"); if(o){(void)!fread(fl,1,0x20000,o);fclose(o);}else for(int i=0;i<0x20000;i++)fl[i]=i*7;
 mmap((void*)0x1FFFF000,4096,3,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED,-1,0);*(uint32_t*)0x1FFFF7E0=128;
 m=posix_openpt(O_RDWR|O_NOCTTY);grantpt(m);unlockpt(m);int s=open(ptsname(m),O_RDWR|O_NOCTTY);struct termios t;tcgetattr(s,&t);cfmakeraw(&t);tcsetattr(s,TCSANOW,&t);
 printf("%s\n",ptsname(m));fflush(stdout); iap_init();
 for(;;){uint8_t b[65];int n=0;while(n<65){int k=read(m,b+n,65-n);if(k<=0){save();return 0;}n+=k;}
  fwrite(b,1,65,lg);fflush(lg);reports++;
  if(reports==quit_at){save();return 3;}
  usbd_hid_iap_process(0,b+1,64);
  if(reports==flip)fl[0x5000+300]^=1;
  if(b[1]==0x5A&&b[2]==0xA6){save();usleep(300000);return 0;}
  save();
 }}

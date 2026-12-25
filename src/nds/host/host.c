#include <stdio.h>
#include <malloc.h>
static void mrep(const char*w){struct mallinfo2 m=mallinfo2();fprintf(stderr,"malloc %s: inuse %zu KiB mmapped %zu KiB\n",w,m.uordblks/1024,m.hblkhd/1024);}
#include "drv.h"
#include "wipe/gpu.h"
#include "wipe/pad.h"
#include <stdlib.h>
#include <time.h>
#include <signal.h>
#include <sys/mman.h>
#include <stdint.h>
#include <string.h>
static uint8_t *exe_img; static uint32_t exe_base, exe_size; static uint8_t touched_pages[1024];
static void segv(int sig, siginfo_t *si, void *ctx){ (void)sig;(void)ctx;
    uintptr_t a=(uintptr_t)si->si_addr, lo=((uintptr_t)exe_img+4095)&~(uintptr_t)4095;
    if(a>=lo && a<(uintptr_t)exe_img+exe_size){ size_t pg=(a-lo)/4096; touched_pages[pg]=1; mprotect((void*)(lo+pg*4096),4096,PROT_READ|PROT_WRITE); return; }
    signal(SIGSEGV,SIG_DFL); }
void drv_opened(uint8_t *exe, uint32_t base, uint32_t size){
    if(!getenv("EXE_TRACE")) return;
    exe_img=exe; exe_base=base; exe_size=size;
    struct sigaction sa; memset(&sa,0,sizeof sa); sa.sa_sigaction=segv; sa.sa_flags=SA_SIGINFO; sigaction(SIGSEGV,&sa,NULL);
    uintptr_t lo=((uintptr_t)exe+4095)&~(uintptr_t)4095, hi=((uintptr_t)exe+size)&~(uintptr_t)4095;
    mprotect((void*)lo,hi-lo,PROT_NONE);
}
static void exe_report(void){ if(!exe_img) return; uintptr_t lo=((uintptr_t)exe_img+4095)&~(uintptr_t)4095; unsigned n=0;
    fprintf(stderr,"exe touched pages (guest addr):");
    for(unsigned i=0;i<1024;i++) if(touched_pages[i]){ n++; fprintf(stderr," %08x",(unsigned)(exe_base+(lo-(uintptr_t)exe_img)+i*4096)); }
    fprintf(stderr,"\n%u pages of %u\n",n,exe_size/4096); }
static const char *outdir; static uint32_t limit, every = 40, last_field;
static double t0;
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}
uint16_t drv_buttons(uint32_t f){ return (f > 100 && f % every < 3) ? PAD_CROSS : 0; }
static void shot(const char *name){
    const uint8_t *px = gpu_scanout(); if(!px) return;
    int x,y,w,h; gpu_display_rect(&x,&y,&w,&h);
    char p[512]; snprintf(p,sizeof p,"%s/%s.ppm",outdir,name);
    FILE *o=fopen(p,"wb"); fprintf(o,"P6 %d %d 255\n",w,h); fwrite(px,1,(size_t)w*h*3,o); fclose(o);
}
void drv_field(uint32_t f){
    last_field=f;
    if (f % 250 == 0) { char n[32]; snprintf(n,sizeof n,"f%05u",f); shot(n);
        fprintf(stderr,"field %u stage %s menu %u race %u t=%.1fs\n",f,drv_stage,drv_menu_frames,drv_race_updates,now()-t0);}
    if (f >= limit) { shot("last"); exe_report(); { extern void heapwrap_report(uintptr_t,uintptr_t,uintptr_t,uintptr_t); uintptr_t b[4]; drv_heap_bounds(b); heapwrap_report(b[0],b[1],b[2],b[3]); } fprintf(stderr,"limit at stage %s\n",drv_stage); exit(0); }
}
void drv_mark(int m){(void)m;}
void drv_menu_frame(void){ static unsigned n; if(n==1||n==40)mrep("menu"); if(++n==130){unsigned a,b;drv_heap_usage(&a,&b);fprintf(stderr,"menu heap temp %u KiB main %u KiB\n",a,b);} }
void drv_race_start(void){ mrep("race start"); fprintf(stderr,"RACE START at field %u\n",last_field); }
void drv_race_update(uint32_t u,int started){ if(u==100||u==300)mrep("race"); if(u==300){unsigned a,b;drv_heap_usage(&a,&b);fprintf(stderr,"heap touched temp %u KiB main %u KiB\n",a,b);} if(u==200||u==400){char n[32];snprintf(n,sizeof n,"race%u",u);shot(n);} (void)started; }
int main(int argc,char**argv){ outdir=argv[2]; limit=(uint32_t)atoi(argv[3]); if(argc>4)every=(uint32_t)atoi(argv[4]); t0=now(); return drv_run(argv[1],false); }

/* bench.c - time one module .so on the Move, as its own process beside the firmware. It opens no audio device.
 * ./bench SO DIR syn|fx SCRIPT [blocks]   SCRIPT lines:  set KEY VALUE | on NOTE VEL | off NOTE | run BLOCKS (warm-up)
 * Prints median, p95 and max microseconds per 128-frame block over the measured blocks. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
typedef struct { uint32_t v; int sr, fr; uint8_t *mem; int oo, io; void *f[40]; } host_t;
typedef struct { uint32_t v; void *(*create)(const char*,const char*); void (*destroy)(void*); void (*midi)(void*,const uint8_t*,int,int); void (*set)(void*,const char*,const char*); int (*get)(void*,const char*,char*,int); int (*err)(void*,char*,int); void (*render)(void*,int16_t*,int); } syn_t;
typedef struct { uint32_t v; void *(*create)(const char*,const char*); void (*destroy)(void*); void (*render)(void*,int16_t*,int); void (*set)(void*,const char*,const char*); int (*get)(void*,const char*,char*,int); void (*midi)(void*,const uint8_t*,int,int); } fx_t;
static uint8_t mem[65536]; static void lg(const char*m){(void)m;} static int snd(const uint8_t*p,int n){(void)p;return n;} static int zero(void){return 0;} static float bpm(void){return 120.f;} static int rcv(void*p){(void)p;return 0;} static double pos(void){return 0;}
static double now(void){struct timespec t;clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t);return t.tv_sec*1e6+t.tv_nsec*1e-3;}
static int cmp(const void*a,const void*b){double x=*(double*)a,y=*(double*)b;return x<y?-1:x>y;}
int main(int c,char**a){ if(c<5)return 1; int fx=!strcmp(a[3],"fx"),B=c>5?atoi(a[5]):4000; host_t h={2,44100,128,mem,256,2304,{lg,snd,snd,zero,0,0,0,bpm,snd,rcv,pos}};
  void*so=dlopen(a[1],RTLD_NOW); if(!so){puts(dlerror());return 1;} void*(*in)(host_t*)=dlsym(so,fx?"move_audio_fx_init_v2":"move_plugin_init_v2"); void*api=in(&h); syn_t*s=api; fx_t*f=api;
  void*i=fx?f->create(a[2],"{}"):s->create(a[2],"{}"); if(!i){puts("no instance");return 1;}
#ifdef __aarch64__
  uint64_t r; __asm__ volatile("mrs %0, fpcr":"=r"(r)); r|=1u<<24; __asm__ volatile("msr fpcr, %0"::"r"(r));   /* the Schwung host sets FZ on the audio thread */
#endif
  int16_t b[256]; uint32_t rng=1; unsigned n=0; double*t=malloc(sizeof(double)*B);
#define BLK do{ for(int k=0;k<128;k++){ rng=rng*1664525u+1013904223u; double x=.35*sin(n*.0313)+.2*sin(n*.0071)+.08*((int)(rng>>9)*(1./4194304)-1); n++; int16_t v=(int16_t)(x*30000); if(fx){b[2*k]=v;b[2*k+1]=(int16_t)(-v*.8);} else b[2*k]=b[2*k+1]=0; ((int16_t*)(mem+2304))[2*k]=v; ((int16_t*)(mem+2304))[2*k+1]=v; } if(fx)f->render(i,b,128); else s->render(i,b,128);}while(0)
  FILE*q=fopen(a[4],"r"); char l[512],k[128],v[256]; while(q&&fgets(l,512,q)){ int x,y; if(sscanf(l,"set %127s %255[^\n]",k,v)==2){ if(fx)f->set(i,k,v); else s->set(i,k,v);} else if(sscanf(l,"on %d %d",&x,&y)==2){uint8_t m[3]={0x90,x,y}; if(fx)f->midi(i,m,3,0); else s->midi(i,m,3,0);} else if(sscanf(l,"off %d",&x)==1){uint8_t m[3]={0x80,x,0}; if(fx)f->midi(i,m,3,0); else s->midi(i,m,3,0);} else if(sscanf(l,"run %d",&x)==1) for(int j=0;j<x;j++)BLK; }
  double e=0; for(int j=0;j<B;j++){ double t0=now(); BLK; t[j]=now()-t0; for(int k=0;k<256;k++)e+=(double)b[k]*b[k]; }
  qsort(t,B,sizeof(double),cmp); printf("median %.1f p95 %.1f max %.1f us  rms %.4f\n",t[B/2],t[(int)(B*.95)],t[B-1],sqrt(e/(256.*B))/32768); return 0; }

/* Switch 2: x86-64 test code for the whole route (recompiler, promote_regs, x86_order): unaligned fields, a queue, a flag wait.
 * Built for the PC by fake_game.py and check_order.sh; nothing of the game. */
#include <stdint.h>
#include <string.h>
typedef struct __attribute__((packed)) { uint8_t t; uint32_t a; uint16_t b; uint64_t c; } P;
typedef struct Q { volatile uint32_t head, tail; uint64_t slot[64]; } Q;
static uint64_t glob; static uint32_t tab[256];
__attribute__((noinline)) uint64_t mix(const uint8_t *p, uint32_t n){ uint64_t h=1469598103934665603ull; for(uint32_t i=0;i<n;i++){ h^=p[i]; h*=1099511628211ull; } glob+=h; return h; }
__attribute__((noinline)) void sort(int32_t *v,int n){ for(int i=1;i<n;i++){ int32_t x=v[i]; int j=i-1; while(j>=0&&v[j]>x){v[j+1]=v[j];j--;} v[j+1]=x; } }
__attribute__((noinline)) uint64_t packed(uint8_t *b){ P*p=(P*)(b+1); for(int i=0;i<9;i++){ p[i].t=i; p[i].a=i*77777u; p[i].b=i*13; p[i].c=(uint64_t)i<<37; } uint64_t s=0; for(int i=0;i<9;i++) s+=p[i].a*3+p[i].b+p[i].c+p[i].t; return s; }
__attribute__((noinline)) int push(Q*q,uint64_t v){ uint32_t t=q->tail; if(t-q->head>=64) return 0; q->slot[t&63]=v; __asm__ volatile("":::"memory"); q->tail=t+1; return 1; }
__attribute__((noinline)) int pop(Q*q,uint64_t*v){ uint32_t h=q->head; if(q->tail==h) return 0; __asm__ volatile("":::"memory"); *v=q->slot[h&63]; __asm__ volatile("":::"memory"); q->head=h+1; return 1; }
__attribute__((noinline)) uint64_t waitflag(volatile uint32_t*f){ volatile uint64_t loc=7; while(!*f){} __sync_fetch_and_add(f,5); loc+=*f; return loc; }
uint64_t test_all(uint8_t *buf){ /* buf: 4096 bytes */
  for(int i=0;i<256;i++) tab[i]=i*2654435761u; memcpy(buf,tab,1024);
  int32_t *v=(int32_t*)buf; sort(v,200); uint64_t r=mix(buf,1024);
  r^=packed(buf+1500); Q*q=(Q*)(buf+2048); q->head=q->tail=0; uint64_t x,s=0; for(int k=0;k<500;k++){ push(q,k*r); if(k%3) while(pop(q,&x)) s=s*31+x; }
  *(uint32_t*)(buf+3000)=3; r+=waitflag((uint32_t*)(buf+3000)); *(uint16_t*)(buf+3101)+=77; buf[3200]^=buf[3]; r+=*(uint16_t*)(buf+3101);
  return r^s^glob^mix(buf,3300); }

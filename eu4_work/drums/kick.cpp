/* BENTO_MOD K1: DaisySP live kick in native one-shot sample position.
 * Application only. DSP MIT; see vendor/daisysp/LICENSE. */
#include "vendor/daisysp/Source/Drums/synthbassdrum.h"
#include "own_api.h" /* 1.7.1 port: our own fixed entry points (m7core: link symbols) */
#include "vendor/daisysp/Source/Drums/synthsnaredrum.h"
#include "vendor/daisysp/Source/Drums/hihat.h"
#include "clap.h"
#include "snare909.h"
#include "drum_transition.h"
#ifndef BENTO_NO_ANALOG
#include "analog.h"
#endif
#ifdef BENTO_SYNCUSSION
#include "syncussion.h"
#ifdef BENTO_SYNCUSSION
#include "syncussion_attack.h"
#endif
#endif
#include "step_lock_shared.h"
#define KICK_FRAMES 144019u
#define SIGNATURE 0xb1e70a5cu
#include "kick_assignment.h"
#include "kick_knobs.h"
#include "drum_models.h"
#include "mod_matrix.h"
struct Slot {u32 root,handle,descriptor,provider,file,voice,left,last;daisysp::SyntheticBassDrum kick;};
struct Armed {u32 root,handle,ticket;};
struct State {u32 magic,random,starts,blocks;Slot slots[16];u32 serial;Armed armed[128];u32 ui_serial;u32 a_voice,a_now,a_root,a_serial,a_mode,a_glide,a_last_root,a_last_note;u32 a_pub[2];};
#define K ((State*)0x24042000u)
#define MAGIC 0x474b5342u
#ifdef M7C_MPROF
static u8 kick_quiet[16];   /* cpu4: consecutive blocks below -80 dB per slot (m7core bss) */
#endif
/* K14 uses ONLY gaps in K7's already-reserved RAM. S ends at 45810;
 * A ends at 47420. Native send/lock layouts and capacities are unchanged. */
static_assert(sizeof(daisysp::SyntheticSnareDrum)==288,"Snare state size changed");
static_assert(0x24045820u+7u*288u<=0x24046000u,"Snare pool A overlaps lock table");
static_assert(0x24047420u+9u*288u<=0x24047e40u,"Snare pool B overlaps model IDs");
static_assert(sizeof(daisysp::HiHat<>)<=256,"HiHat overlaps retrigger bridge");
#define VOICE_LOCKS ((u32*)0x24047e80u)
static_assert(0x24047e80u+32*4u<=0x24048000u,"Synth locks overlap UI");
#define MODELS ((u32*)0x24047e40u)
static daisysp::SyntheticSnareDrum *snare(Slot *s){u32 i=s-K->slots;return (daisysp::SyntheticSnareDrum*)(i<7?0x24045820u+i*288u:0x24047420u+(i-7)*288u);}
static daisysp::HiHat<> *hat(Slot*s){return (daisysp::HiHat<>*)snare(s);}
/* CH12: Clap shares the snare/hat pool; Tom uses the Slot's own kick engine. */
static_assert(sizeof(bento::Clap)<=256,"Clap overlaps retrigger bridge");
static bento::Clap *clap(Slot*s){return (bento::Clap*)snare(s);}
/* P10: the Snare engine is the 909 model; same pool cell. */
static_assert(sizeof(bento::Snare909)<=256,"909 Snare overlaps retrigger bridge");
static bento::Snare909 *s909(Slot*s){return (bento::Snare909*)snare(s);}
#ifdef BENTO_SYNCUSSION
static_assert(sizeof(bento::Syncussion)<=256,"Syncussion overlaps retrigger bridge");
static bento::Syncussion *syncussion(Slot*s){return (bento::Syncussion*)snare(s);}
#endif
/* Last 32 bytes of each existing 288-byte pool cell, after every live engine.
 * Apply after velocity so retriggers with changed accents remain continuous. */
static_assert(sizeof(bento::DrumTransition)<=32,"Retrigger bridge exceeds pool tail");
static bento::DrumTransition *transition(Slot *s){return (bento::DrumTransition*)((u8*)snare(s)+256);}
static u32 model(Slot*s){return MODELS[s-K->slots]&255u;}
static u32 duration(Slot*s){if(drum_sync(model(s)))return 480000u;return MODELS[s-K->slots]&0x100u?48000u*8u:KICK_FRAMES+model(s)-1;}
/* Wide pitched-synth notes are a cold path; retain the drum pitch fast path. */
static __attribute__((noinline)) float wide_pitch(Slot *s,float ratio){
 return ratio>0 && ratio<=64.f && drum_sync(model(s))?ratio:1.f;
}
static const u8 snare_defaults[7]={10,45,50,65,70,0,0};
/* P10 ("punch for the kick, weight for the snare").
 * Kick: knob 7 is Punch (was Dirt; the engine's own dirt is off on the Kick):
 * a fast extra pitch dive (6 ms) on top of Sweep, then warm saturation.
 * Snare: the 909 model (snare909.h); knob 3 is Tone (was FM).
 * Punch 0 sounds exactly as before. The Kick's dive envelope lives in the
 * slot's snare-pool cell, unused by Kick voices. */
static float *punch_env(Slot *s){return (float*)snare(s);}
/* R6.11 de-click (8 Nov: Kick clicks when retriggered before its decay
 * ends). Kick and Tom do not use their pool cell beyond the Punch float at +0,
 * so the old voice is kept there on a retrigger and faded out under the new
 * hit (TAIL samples, smoothstep) instead of being cut. +4: the voice's last
 * velocity; +8: the tail. Own random state so the new hit's noise is the same
 * with or without a tail. */
#define TAIL 240u
struct KickTail {u32 remaining,left,random;float velocity,pe,out,step;daisysp::SyntheticBassDrum kick;};
static_assert(8+sizeof(KickTail)<=256,"Kick tail overlaps the retrigger bridge");
/* perf2 (17 Nov: the synth Snare clicks when a hit overlaps the previous
 * decay, "the same problem we had with the kick"): Snare and Clap get the same
 * old-voice tail. Their engines are small (68 / 52 bytes at +0 of the cell), so
 * the tail head and a copy of the old engine sit at +128 and the voice's last
 * velocity at +124. HiHat (204 bytes) has no room and keeps the bridge. */
#define NOISE_TAIL 128u
static bool noisy(u32 engine){return engine==3||engine==7;}
static_assert(sizeof(bento::Snare909)<=124&&sizeof(bento::Clap)<=sizeof(bento::Snare909),"Snare/Clap reach the last velocity (the tail copies a Snare-sized cell)");
static_assert(NOISE_TAIL+__builtin_offsetof(KickTail,kick)+sizeof(bento::Snare909)<=256&&NOISE_TAIL+__builtin_offsetof(KickTail,kick)+sizeof(bento::Clap)<=256,"Snare tail overlaps the retrigger bridge");
static float *last_velocity(Slot *s,u32 engine){return (float*)((u8*)snare(s)+(noisy(engine)?NOISE_TAIL-4:4));}
static KickTail *kick_tail(Slot *s,u32 engine){return (KickTail*)((u8*)snare(s)+(noisy(engine)?NOISE_TAIL:8));}
static bool tailed(u32 engine){return engine==1||engine==9||noisy(engine);}
static inline float warm(float x,float g){
 float y=g*x;if(y>3.f)y=3.f;if(y<-3.f)y=-3.f;float y2=y*y; /* t(3)=1: a true saturator */float t=y*(27.f+y2)/(27.f+9.f*y2);float n=g*(27.f+g*g)/(27.f+9.f*g*g);return t/n;
}
struct Extra {float punch,sweep;};
static_assert(sizeof(State)<=0x1500,"Kick state overlaps L7 send state");
static_assert(__builtin_offsetof(State,a_pub)==0x14f8,"P4 Analog display word moved (ANALOG_PUB in kick_knobs.h)");
/* K4: two separate cache-line-aligned diagnostic areas. M7 owns E00..E7F;
 * UI owns F00..F7F. Neither overlaps State or the held-step UI state. */
#define D ((volatile u32*)0x24043e00u)
static void diagnostic_init(){if(D[0]!=0x3444474bu){for(u32 i=0;i<32;i++)D[i]=0;D[0]=0x3444474bu;}}
static void publish(){
 __asm__ volatile("dsb" ::: "memory");
 if(*(volatile u32*)0xe000ed14u & (1u<<16))
  for(u32 a=0x24043e00u;a<0x24043e80u;a+=32)*(volatile u32*)0xe000ef68u=a;
 __asm__ volatile("dsb" ::: "memory");
}
extern "C" __attribute__((used)) void kick_command_probe(void *root,const u32 *record){
 diagnostic_init();D[1]++;D[2]=(u32)root;D[3]=root?W(root,0):0;
 D[4]=root?W(root,12):0;D[5]=record[2];D[6]=record[4];publish();
}
extern "C" void *memset(void *p,int value,unsigned n){for(unsigned i=0;i<n;i++)((u8*)p)[i]=(u8)value;return p;}
extern "C" void *memcpy(void *p,const void *s,unsigned n){for(unsigned i=0;i<n;i++)((u8*)p)[i]=((const u8*)s)[i];return p;}
extern "C" float sqrtf(float x){float out;__asm__("vsqrt.f32 %0,%1":"=t"(out):"t"(x));return out;}
extern "C" float fabsf(float x){return __builtin_fabsf(x);} /* drum-eco: one vabs instead of compare+select */
extern "C" int rand(void){u32 v=K->random;v^=v<<13;v^=v>>17;v^=v<<5;K->random=v;return (int)(v&0x7fffffffu);}
/* Bounded deterministic embedded math. No libc, double helpers or OS calls. */
/* drum-eco: only filter coefficients call sinf now (Svf, Snare, Clap: arguments 0..pi/4; the Kick's sine is a
   parabola in its block renderer), so no range reduction; Taylor to x^9 (error < 4e-6 up to pi/2). */
extern "C" __attribute__((noinline)) float sinf(float x){
 float q=x*x;return x*(1+q*(-.1666666666667f+q*(.0083333333333f+q*(-.0001984126984f+q*.0000027557319f))));
}
static float exp2f_small(float x){
 if(x<-24)return 0;if(x>16)x=16;
 int n=(int)x;if((float)n>x)n--;float f=(x-(float)n)*.6931471805599453f;
 float y=1+f*(1+f*(.5f+f*(.1666666666667f+f*(.0416666666667f+f*(.0083333333333f+f*(.0013888888889f+f*.0001984126984f))))));
 union {u32 bits;float value;} scale={(u32)(n+127)<<23};return y*scale.value;
}
extern "C" float powf(float a,float b){
 if(a==2)return exp2f_small(b);if(a==1)return 1;if(a<=0)return 0;
 union {float value;u32 bits;} v={a};int e=(int)((v.bits>>23)&255)-127;v.bits=(v.bits&0x7fffff)|0x3f800000;
 float z=(v.value-1)/(v.value+1),q=z*z;
 float l=2*z*(1+q*(1.f/3+q*(1.f/5+q*(1.f/7+q*(1.f/9+q*(1.f/11+q/13))))));
 return exp2f_small(b*((float)e+l*1.4426950408889634f));
}
/* exp9: init runs once per boot; it lives in the Syncussion control cave to
   make room for the per-oscillator Analog code in the main Kick reservation. */
#ifdef BENTO_SYNCUSSION
__attribute__((noinline,section(".sync_control")))
#endif
static void init(){if(K->magic!=MAGIC){memset((void*)K,0,sizeof(State));memset((void*)0x24045820u,0,7*288);memset((void*)0x24047420u,0,9*288+16*4);memset(VOICE_LOCKS,0,32*4);K->random=0x51b37a29;K->magic=MAGIC;}}
#ifdef BENTO_SYNCUSSION
extern "C" __attribute__((used)) void kick_sync_clock(u32 frames){
 if(K->magic!=MAGIC||!frames||frames>1024)return;
 for(u32 i=0;i<16;i++)if(model(&K->slots[i])==15&&!K->slots[i].left)syncussion(&K->slots[i])->AdvanceDormant(frames);
}
#endif
/* K3 explicit assignment from the native loader. No PCM/cache probe needed.
 * 128 current pads fit; oldest assignments from prior projects are reclaimed
 * only when capacity is reached. Never dereference remembered/freed roots. */
extern "C" __attribute__((used)) void kick_enable(void *root,u32 enabled){
 diagnostic_init();if(!root || W(root,0)!=0x080ac66cu)return;init();
 Armed *chosen=0;u32 age=0;
 for(u32 i=0;i<128;i++){
  Armed *a=&K->armed[i];
  if(a->root==(u32)root)a->root=0;
  if(!a->root)chosen=a;
 }
 for(u32 i=0;i<16;i++)if(K->slots[i].root==(u32)root){K->slots[i].left=0;K->slots[i].root=0;K->slots[i].voice=0;}
 if(!enabled)return;
 if(!chosen)for(u32 i=0;i<128;i++){
  u32 d=K->serial-K->armed[i].ticket;
  if(!chosen || d>age){age=d;chosen=&K->armed[i];}
 }
 chosen->root=(u32)root;chosen->handle=W(root,12);chosen->ticket=++K->serial;D[7]++;publish();
}
/* This path is independent of the native queued-property route. The K4 device
 * report proves the UI sees the reserved name but M7 receives no private key.
 * UI MPU marks this reserved SRAM as non-cacheable. M7 invalidates reader-only
 * mailbox lines; it never cleans or writes them while the UI owns them. */
static void invalidate(u32 first,u32 last){
 __asm__ volatile("dsb" ::: "memory");
 if(*(volatile u32*)0xe000ed14u & (1u<<16))
  for(u32 a=first;a<last;a+=32)*(volatile u32*)0xe000ef5cu=a;
 __asm__ volatile("dsb" ::: "memory");
}
extern "C" __attribute__((used)) u32 kick_assignment(void *root){
 init();invalidate(0x24043500u,0x24043520u);
 if(ASSIGN->magic!=ASSIGN_MAGIC)return 0;
 u32 serial=ASSIGN->serial;
 if(!K->ui_serial || K->ui_serial!=serial){invalidate(0x24043520u,0x24043d20u);K->ui_serial=serial;}
 u32 handle=W(root,12);
 for(u32 i=0;i<128;i++){
  KickAssignment *e=&ASSIGN->entries[i];u32 before=e->sequence,h=e->handle,value=e->enabled;
  __asm__ volatile("dmb" ::: "memory");
  if(before && !(before&1) && before==e->sequence && h==handle)return value?1:2;
 }return 0;
}
/* Snapshot UI-owned knobs. Only these cache lines are invalidated; M7 owns
 * no writes to this table. In-flight commits use defaults until next block. */
/* Returns 1 when this pad's synth routes apply: the UI entry matches the engine
 * and its routes were made for this engine (CH11 tag in reserved bits 4..7). */
static int parameters(void *root,u8 *values,u32 engine,u32 *attack=0){
 if(attack)*attack=0;
 for(u32 j=0;j<7;j++)values[j]=drum_defaults(engine)[j];
 init();invalidate(0x24043500u,0x24043520u);
 if(KNOBS->magic!=KNOBS_MAGIC)return 0;
 u32 serial=KNOBS->serial;
 if(!K->ui_serial || K->ui_serial!=serial){invalidate(0x24043520u,0x24043d20u);K->ui_serial=serial;}
 for(u32 i=0;i<128;i++){
  KickKnob *e=&KNOBS->entries[i];u32 before=e->sequence;
  u32 reserved=e->reserved;
  if(!before || (before&1) || e->handle!=W(root,12) || MOD_ENGINE(reserved)!=engine)continue;
  u8 next[7];for(u32 j=0;j<7;j++)next[j]=e->values[j];
  u32 av=0;
#ifdef BENTO_SYNCUSSION
  u32 p=KNOBS->reserved[0];
  if(attack&&engine==15&&sync_attack_memory(p)){
   invalidate(p,p+32);SyncAttack *a=(SyncAttack*)p;
   if(a->magic==SYNC_ATTACK_MAGIC){
    u32 line=(p+32+i)&~31u;invalidate(line,line+32);
    av=a->values[i];if(av>100)av=0;
   }
  }
#endif
  __asm__ volatile("dmb" ::: "memory");
  if(before!=e->sequence || (KNOBS->serial&1))return 0;
  if(attack)*attack=av;
  int routes=!MOD_TAG(reserved) || MOD_TAG(reserved)==engine;
  if(drum_family(engine)==1?(next[0]<25 || next[0]>180):next[0]>100)return routes;
  for(u32 j=1;j<7;j++)if(next[j]>100)return routes;
  for(u32 j=0;j<7;j++)values[j]=next[j];return routes;
 }
 return 0;
}
extern "C" __attribute__((used)) void kick_parameters(void *root,u8 *values){parameters(root,values,1);}
/* Click shares the existing entry transaction/serial but has separate cache
 * lines. Snapshot sequence is checked after reading both sources. */
static u32 click(void *root,u32 fallback,u32 engine=1){
 invalidate(0x24043d80u,0x24043e00u);
 if(KNOBS->magic!=KNOBS_MAGIC)return fallback;
 for(u32 i=0;i<128;i++){
  KickKnob *e=&KNOBS->entries[i];u32 seq=e->sequence;
  if(!seq || (seq&1) || e->handle!=W(root,12) || (e->reserved&15u)!=engine)continue;
  u32 value=CLICKS[i];__asm__ volatile("dmb" ::: "memory");
  if(seq==e->sequence && value<=100u)return value;
 }return fallback;
}
/* CH11: native modulation sources. Source objects keep their value at +4;
 * the ids and offsets are the ones the native sampler binds (080925E0/08092F20):
 * per voice LFO1 +610, velocity +B4, key +BC, pressure +C4; per pad Auto A-D
 * +650+8n, pitch bend +120, mod wheel +108, MIDI volume +110, MIDI pan +118. */
static float source(void *root,void *voice,u32 src){
 u32 p=src==4?(u32)voice+0x610u:src==13?(u32)voice+0xb4u:src==14?(u32)voice+0xbcu:src==32||src==33?(u32)voice+0xc4u:
  src>=9&&src<=12?(u32)root+0x650u+(src-9)*8u:src==25?(u32)root+0x120u:src==26?(u32)root+0x108u:src==28?(u32)root+0x110u:src==29?(u32)root+0x118u:0;
 if(!p)return 0;float v=*(volatile float*)(p+4);if(!(v==v))return 0;return v>4?4:v<-4?-4:v;
}
/* Add each route's amount x source x the parameter's range, then clamp. The
 * base (knob or accepted lock) is never written back. */
#ifdef BENTO_SYNCUSSION
__attribute__((noinline,section(".sync_control")))
#endif
static void modulate(void *root,void *voice,float *values,u32 engine){
 u32 n=W(root,MOD_COUNT);if(!n || n>MOD_RECORDS)return;
 for(u32 i=0;i<n;i++){
  u8 *r=(u8*)root+MOD_LIST+i*12;int j=mod_index(H(r,4));if(j<0 || (u32)j>=mod_count(engine))continue;
  float amount=*(volatile float*)r;if(!(amount==amount))continue;
  values[j]+=amount*source(root,voice,H(r,6))*(float)mod_span(engine,(u32)j);
 }
 for(u32 j=0;j<mod_count(engine);j++){float lo=(float)mod_low(engine,j),hi=lo+(float)mod_span(engine,j);if(values[j]<lo)values[j]=lo;if(values[j]>hi)values[j]=hi;}
}
#ifdef BENTO_SYNCUSSION
__attribute__((noinline,section(".sync_process")))
#endif
static void values_for(Slot *s,const u8 *background,float *values,void *voice,int routes,u32 attack=0){
 u8 merged[8];for(u32 j=0;j<7;j++)merged[j]=background[j];merged[7]=drum_sync(model(s))?(u8)attack:(u8)click((void*)s->root,merged[2],model(s));
 for(u32 j=0;j<2;j++){u32 w=VOICE_LOCKS[(s-K->slots)*2+j],k=lock_kind(w);if(synth_model(k)==drum_family(model(s)) && (model(s)==1 || synth_index(k)<drum_count(model(s))))merged[synth_index(k)]=(u8)decode_value(w);}
 for(u32 j=0;j<8;j++)values[j]=(float)merged[j];
 if(routes && voice)modulate((void*)s->root,voice,values,model(s));
 }
static void apply(Slot *s,const u8 *background,float ratio,void *voice,int routes,Extra *x=0){
 if(drum_sync(model(s)))return;
 float values[8];values_for(s,background,values,voice,routes);
 if(model(s)==5){auto *h=hat(s);h->SetFreq((100+values[0]*10.7f)*ratio);h->SetDecay(values[1]*.01f);h->SetTone(values[2]*.01f);h->SetAccent(values[3]*.01f);h->SetNoisiness(values[4]*.01f);return;}
 if(model(s)==7){auto *c=clap(s);c->SetTune(values[0]*.01f);c->SetDecay(values[1]*.01f);c->SetTone(values[2]*.01f);c->SetAccent(values[3]*.01f);c->SetSpread(values[4]*.01f);return;}
 if(model(s)==3){auto *n=s909(s);n->SetFreq(140.f*powf(2.f,values[0]*.02f)*ratio);n->SetDecay(values[1]*.01f);n->SetTone(values[2]*.01f);n->SetAccent(values[3]*.01f);n->SetSnappy(values[4]*.01f);return;}
 /* Tom / FM perc: the kick's FM engine an octave-scaled range up, no Click
  * (its transient follows Tone): Tune 25..180 = 40 Hz x 2^((v-25)/28), 40 Hz..1.85 kHz. */
 if(model(s)==9)s->kick.SetFreq(40.f*powf(2.f,(values[0]-25.f)*(1.f/28.f))*ratio);else
 s->kick.SetFreq(values[0]*ratio);s->kick.SetDecay(values[1]*.01f);
 s->kick.SetTone(values[2]*.01f);s->kick.SetAccent(values[3]*.01f);
 s->kick.SetFmEnvelopeAmount(values[4]*.01f);s->kick.SetFmEnvelopeDecay(values[5]*.01f);
 s->kick.SetDirtiness(model(s)==1?0.f:values[6]*.01f);if(model(s)==1){s->kick.SetClick(values[7]*.01f);if(x){x->punch=values[6]*.01f;x->sweep=values[4]*.01f;}}s->kick.UpdateCoefficients();
}
/* CH11: 0x3F route commands for synth destinations, from the sampler's own
 * command switch (0808F38E). Upsert by (key, slot); source 0 removes. Native
 * destinations return 0 and take the original path. */
extern "C" __attribute__((used)) int kick_route(void *root,const u8 *record){
 if(mod_index(H(record,12))<0 && H(record,12)!=0x36 && H(record,12)!=0x37)return 0;
 if(!root || W(root,0)!=0x080ac66cu)return 1;
 u32 key=H(record,12),slot=H(record,16)&255u,src=H(record,20);int amount=(short)H(record,22);
 u32 n=W(root,MOD_COUNT);if(n>MOD_RECORDS)return 1;
 u8 *list=(u8*)root+MOD_LIST;u32 i=0;
 for(;i<n;i++)if(H(list+i*12,4)==key && B(list+i*12,8)==slot)break;
 if(!src){if(i<n){for(u32 k=i*12;k+12<n*12;k++)list[k]=list[k+12];W(root,MOD_COUNT)=n-1;}return 1;}
 if(i==n){if(n==MOD_RECORDS)return 1;W(root,MOD_COUNT)=n+1;}
 u8 *r=list+i*12;*(volatile float*)r=(float)amount/1000.f;H(r,4)=(unsigned short)key;H(r,6)=(unsigned short)src;B(r,8)=(u8)slot;
 return 1;
}
extern "C" __attribute__((used)) int kick_selected(void *root){
 init();for(u32 i=0;i<128;i++)if(K->armed[i].root==(u32)root && K->armed[i].handle==W(root,12))return 1;return 0;
}
/* K6: hardware report provider 100455E0 lies inside native MPU region 5,
 * 10040000..1004FFFF (RASR 1307001F). K1-K5 incorrectly rejected it.
 * Native M7 MPU regions include C0000000..C3FFFFFF AND C4000000..C5FFFFFF.
 * K1/K2 omitted the second region, rejecting valid native sample/audio buffers. */
static bool memory(u32 p){return p>=0x10040000u && p<0x10050000u || p>=0x20000000u && p<0x30040000u || p>=0xc0000000u && p<0xc6000000u;}
/* Native descriptor's virtual sample reader: immutable position-zero probe.
 * Exact frame count + 32 signed one-LSB samples identify our browser carrier. */
extern "C" __attribute__((used)) int kick_marker(void *descriptor){
 diagnostic_init();D[30]=1;if(!memory((u32)descriptor) || !memory(W(descriptor,0)))return 0;
 D[26]=FN(0x08054ec0,u32(*)(void*))(descriptor);D[30]=2;u32 engine=D[26]==KICK_FRAMES?1:D[26]==KICK_FRAMES+2?3:D[26]==KICK_FRAMES+4?5:D[26]==KICK_FRAMES+6?7:D[26]==KICK_FRAMES+8?9:0;
#ifdef BENTO_SYNCUSSION
 if(D[26]==SYNCUSSION_FRAMES||D[26]==SYNCUSSION_MELODIC_FRAMES)engine=15;
#endif
 if(!engine)return 0;
 D[28]=FN(0x08054f80,u32(*)(void*))(descriptor);D[30]=3;if(D[28])return 0;
 D[27]=FN(0x08054e00,u32(*)(void*))(descriptor);D[30]=4;if(D[27]!=48000)return 0;
 float probe[32];for(u32 i=0;i<32;i++)probe[i]=0;
 FN(0x08054da0,void(*)(void*,float*,u32,int,u32))(descriptor,probe,32,0,0);
 float mag=fabsf(probe[0]);union {float f;u32 u;} m={mag};D[29]=m.u;D[30]=5;if(mag<0.00000001f || mag>1.000001f)return 0;
 D[30]=6;for(u32 i=0;i<32;i++)if(probe[i]!=(SIGNATURE&(1u<<i)?mag:-mag))return 0;
 D[30]=7;return (int)engine;
}
static u32 now(){return *(volatile u32*)0x30035f40u;}
static Slot *find(void *root,void *descriptor,void *voice){
 (void)voice;
 for(u32 i=0;i<16;i++){Slot *s=&K->slots[i];if(s->root==(u32)root && s->handle==W(root,12) && s->descriptor==(u32)descriptor && s->provider==W(descriptor,0) && s->file==W(descriptor,4))return s;}return 0;
}
extern "C" __attribute__((used)) void kick_voice(void *voice,void *root){
 diagnostic_init();D[8]++;D[9]=(u32)root;D[10]=root?W(root,0):0;D[11]=voice?W(voice,12):0;D[12]=1;publish();
 if(!root || W(root,0)!=0x080ac66cu || !voice || !memory(W(voice,12)))return;
 init();void *d=(void*)W(voice,12);Slot *s=find(root,d,voice);
 u32 engine=kick_selected(root)?1:(u32)kick_marker(d);
 if(!engine){
  for(u32 i=0;i<16;i++)if(K->slots[i].root==(u32)root){K->slots[i].left=0;K->slots[i].root=0;K->slots[i].voice=0;}
  D[12]=2;publish();return;
 }
 if(!s)for(u32 i=0;i<16;i++)if(!K->slots[i].left || (u32)(now()-K->slots[i].last)>5000u){s=&K->slots[i];break;}
 if(!s){D[12]=3;publish();return;}
 bool owned=false;
 if(s->root==(u32)root && s->voice && W(root,0x60)<=16)
  for(u32 i=0;i<W(root,0x60);i++)if(W(root,0x20+i*4)==s->voice){owned=true;break;}
 /* Native setup clears a recycled voice's active flag before this hook.
  * Our remaining samples, not that transient flag, own the audible tail. */
 bool continuing=owned && s->left && model(s)==engine && s->handle==W(root,12);
 bool tail=continuing && tailed(engine),handover=false;
 auto *t=transition(s);
 if(tailed(engine)){
  KickTail *kt=kick_tail(s,engine);
  /* Very fast retriggers (< TAIL apart): the older tail is still sounding; its
     last contribution and step go to the additive bridge instead of a cut. */
  if(tail && kt->remaining){t->last=kt->out;t->slope=kt->step;handover=true;}
  kt->remaining=0;kt->out=kt->step=0;
  if(tail){if(noisy(engine))memcpy((void*)&kt->kick,(void*)snare(s),sizeof(bento::Snare909)) /* >= Clap */;else memcpy((void*)&kt->kick,(void*)&s->kick,sizeof(s->kick));kt->left=s->left;kt->velocity=*last_velocity(s,engine);kt->pe=engine==1?punch_env(s)[0]:0;kt->random=K->random^0x9e3779b9u;kt->remaining=TAIL;}
 }
 t->Start(continuing,!tail||handover);
#ifdef BENTO_SYNCUSSION
 bool retrigger=engine==15 && model(s)==15 && s->root==(u32)root && s->handle==W(root,12);
 if(engine==15 && !retrigger)syncussion(s)->Init(W(root,12)^0x51b37a29u);
#endif
 /* Monophonic per sound. Only touch old voice if still in this native root. */
 if(s->root==(u32)root && s->voice!=(u32)voice && W(root,0x60)<=16)
  for(u32 i=0;i<W(root,0x60);i++)if(W(root,0x20+i*4)==s->voice && s->voice)B((void*)s->voice,0)=0;
#ifdef M7C_MPROF
 kick_quiet[s-K->slots]=0;
#endif
 memset((void*)s,0,sizeof(Slot));s->root=(u32)root;s->handle=W(root,12);s->descriptor=(u32)d;s->provider=W(d,0);s->file=W(d,4);s->voice=(u32)voice;s->left=drum_sync(engine)?480000u:KICK_FRAMES+engine-1;s->last=now();MODELS[s-K->slots]=engine;
 // Accepted-note payload is snapshotted per voice; no pad/background mutation.
 u32 packed=W((void*)0x24046000u,0)==0x374c5042u && W((void*)0x24046000u,8)==(u32)root?W((void*)0x24046000u,12):0;
 for(u32 j=0;j<2;j++)VOICE_LOCKS[(s-K->slots)*2+j]=lock_slot(packed,j);
 if(engine==1)punch_env(s)[0]=1.f;
#ifdef BENTO_SYNCUSSION
 if(engine==15)syncussion(s)->Trigger();
 else
#endif
 if(engine==3)s909(s)->Init(48000);else if(engine==5)hat(s)->Init(48000);else if(engine==7)clap(s)->Init(48000);else if(!drum_sync(engine))s->kick.Init(48000);u8 values[7];parameters(root,values,engine);
 // Only long-decay hats reserve the longer voice lifetime; closed hats keep
 // the previous CPU cost. Include the accepted per-voice Decay lock.
 if(engine==5){u32 decay=values[1];for(u32 j=0;j<2;j++){u32 w=VOICE_LOCKS[(s-K->slots)*2+j];if(lock_kind(w)==26)decay=(u32)decode_value(w);}if(decay>70)MODELS[s-K->slots]|=0x100u;s->left=duration(s);}
 apply(s,values,1,voice,0);if(engine==3)s909(s)->Trig();else if(engine==5)hat(s)->Trig();else if(engine==7)clap(s)->Trig();else if(!drum_sync(engine))s->kick.Trig();K->starts++;D[18]++;D[12]=0;publish();
}
/* R6.3 (7 Nov: drum synths quieter than samples): per-engine output
 * gain so a default hit peaks near -1 dBFS like a normalized drum sample.
 * Measured default peaks (emulator, old 0.6 scale): Kick -4.6, Snare -6.8,
 * HiHat -10.1, Clap -8.0, Tom -6.1, Metal -7.3 dBFS. Clip at +-1 unchanged. */
static inline float engine_gain(u32 e){return e==1?.906f:e==3?1.164f:e==5?1.716f:e==7?1.344f:e==9?1.08f:e==15?1.236f:.6f;}
#ifdef BENTO_SYNCUSSION
 static __attribute__((noinline)) u32 render_syncussion(Slot *s,const u8 *background,void *voice,int routes,float ratio,u32 n,float *samples,float velocity,u32 block_peak,u32 attack){
  float values[8];values_for(s,background,values,voice,routes,attack);
  /* R6.3 (7 Nov): Syncussion is retired; engine 15 is the Metal engine with fixed switches (R6.4: B Metallic,
   * sweep down, LFO wave off, S&H on); run 14 (13 Nov) folded them into the engine (syncussion.h).
   * A melodic Syncussion carrier left in an old project (Multisample zone, 144035 frames) plays this Metal
   * engine pitched by the played note at the old melodic level: audible, notes intact, no conversion on load. */
  float gain=engine_gain(15);
  if(W((void*)s->descriptor,0x24)==SYNCUSSION_MELODIC_FRAMES){
   values[0]=25.f+32.f*155.f/72.f;
   u32 root_note=W((void*)s->root,0x604);
   if(root_note&&root_note!=60)ratio*=bento::Syncussion::exp2(((float)root_note-60.f)/12.f);
   gain=.6f;
  }
  bento::Syncussion *synth=syncussion(s);
  auto c=synth->Prepare(values,ratio,velocity,values[7]);
  for(u32 i=0;i<n;i++){
   float x=s->left?synth->Process(c)*gain:0;
   if(!(x==x))x=0;if(x>1)x=1;if(x<-1)x=-1;
   if(s->left<256)x*=s->left*(1.f/256);
   samples[i]=x;union {float f;u32 u;} peak={fabsf(x)};
   if(peak.u>block_peak)block_peak=peak.u;if(s->left)s->left--;
  }
  if(!synth->Active())s->left=0;
  return block_peak;
 }
#endif
/* drum-eco (18 Nov: cheaper drum synths): Snare, HiHat and Clap render a whole block per call
 * (__restrict: the samples never alias the engine), one noinline copy per engine shared by hot loop and tail. */
template<class E>static __attribute__((noinline)) void engine_block(E *o,const typename E::BlockCoefficients &c,float *__restrict out,u32 n){
 for(u32 i=0;i<n;i++)out[i]=o->ProcessPrepared(c);
}
/* R6.11: the previous Kick/Tom voice, faded out under the new hit (exp11: also Snare/Clap,
   whose old engine copy runs on its own block coefficients and its own noise state). */
static __attribute__((noinline)) void render_tail(Slot *s,const Extra &ex,u32 engine,u32 n,float *samples){
 KickTail *kt=kick_tail(s,engine);if(!kt->remaining)return;
 u32 saved=K->random;K->random=kt->random;
 bool punch=engine==1&&ex.punch>0;float g=1.f+3.f*ex.punch,gain=engine_gain(engine);
 auto *sn=(bento::Snare909*)&kt->kick;auto *cl=(bento::Clap*)&kt->kick;
 bento::Snare909::BlockCoefficients snc={};bento::Clap::BlockCoefficients cc={};
 if(engine==3)snc=sn->PrepareBlock();else if(engine==7)cc=cl->PrepareBlock();
 float raw[16];
 for(u32 i=0;i<n&&kt->remaining;i++){
  float x;
  if(engine==3||engine==7){if(!(i&15u)){if(engine==3)engine_block(sn,snc,raw,16u);else engine_block(cl,cc,raw,16u);}x=raw[i&15u]*gain;} /* whole chunks: blocks are multiples of 16 */
  else{if(!(i&15u)){if(punch)kt->kick.SetFmEnvelopeAmountRaw(ex.sweep);kt->kick.ProcessBlock(raw,16u,K->random,punch?&kt->pe:0,ex.punch*2.f);}
   x=punch?warm(raw[i&15u],g)*gain:raw[i&15u]*gain;}
  if(!(x==x))x=0;if(x>1)x=1;if(x<-1)x=-1;
  if(kt->left<256)x*=kt->left*(1.f/256);if(kt->left)kt->left--;
  float u=(float)kt->remaining*(1.f/TAIL);
  /* No clamp of the sum: two overlapping voices add (a clamp here clipped the
     new hit's peak); each voice is still clamped to +-1 and NaN-guarded. */
  float y=x*kt->velocity*(u*u*(3.f-2.f*u));
  kt->step=y-kt->out;kt->out=y;samples[i]+=y;kt->remaining--;
 }
 kt->random=K->random;K->random=saved;
}
/* cpu4 (10 Dec: drums may get cheaper, but an end must never click): a voice's last KICK_FADE samples (10 ms) fade
   with a raised-cosine-like smoothstep (was a 256-sample linear ramp); used for the natural end and for the early end below. */
#define KICK_FADE 480u
static inline float kick_fade(u32 l){float u=(float)l*(1.f/KICK_FADE);return u*u*(3.f-2.f*u);}
/* P10 Kick Punch, out of the plain engines' hot loop. */
static __attribute__((noinline)) u32 render_weight(Slot *s,const Extra &ex,u32 n,float *samples,float velocity,u32 block_peak){
 float g=1.f+3.f*ex.punch;
 u32 left=s->left,live=left<n?left:n;const float eg=engine_gain(1);
 s->kick.SetFmEnvelopeAmountRaw(ex.sweep);s->kick.ProcessBlock(samples,live,K->random,punch_env(s),ex.punch*2.f);
 for(u32 i=0;i<n;i++){
  float x=0;
  if(i<live){x=warm(samples[i],g)*eg;if(!(x==x))x=0;x=__builtin_fminf(__builtin_fmaxf(x,-1.f),1.f);u32 l=left-i;if(l<KICK_FADE)x*=kick_fade(l);}
  samples[i]=x*velocity;union {float f;u32 u;} peak={x};peak.u&=0x7fffffffu;if(peak.u>block_peak)block_peak=peak.u;
 }
 s->left=left-live;
 return block_peak;
}
/* Integer/pointer ABI only. Native processing after this handles level, pan,
 * amplitude/filter envelopes, mute and bus mixing, retaining all L8 locks. */
extern "C" __attribute__((used)) int kick_render(void *root,void *voice,void *temp,void *output){
 diagnostic_init();D[13]++;D[14]=(u32)root;D[15]=root?W(root,0):0;D[16]=voice?W(voice,12):0;D[31]=root?W(root,12):0;D[25]=voice && memory(W(voice,12))?W((void*)W(voice,12),0):0;D[17]=1; /* perf1: published with the next rendered synth block, not per voice */
 if(!root || W(root,0)!=0x080ac66cu || !voice || !memory(W(voice,12)))return 0;
 init();void *d=(void*)W(voice,12);Slot *s=find(root,d,voice);
 if(!s){if(!kick_selected(root) && !kick_marker(d)){D[17]=2;return 0;}kick_voice(voice,root);s=find(root,d,voice);if(!s){D[17]=3;return 0;}}
 if(s->voice!=(u32)voice){D[17]=4;return 0;}
 u32 n=FN(0x080a1d60,u32(*)(void*))(output);
 D[20]=n;D[21]=(u32)temp;D[22]=W(temp,0);D[23]=W(temp,8);
 if(!n || n>1024 || W(temp,0)<n || !memory(W(temp,8))){D[17]=5;return 0;}
 /* Mark mono and obtain native writable scratch. Never replace its allocation. */
 float *samples=FN(0x08052340,float*(*)(void*))(temp);
 FN(0x08052f00,void(*)(void*,u32))(temp,n);
 /* CH11: the native render entry ticks the voice LFO1 first; synth voices skip
  * that entry, so tick it here (LFO1 routes to Pitch/Level and to synth params). */
 if(memory(W(voice,0x5dc)))FN(0x08064a80,void(*)(void*,u32))((u8*)voice+0x5d8,n);
 /* Same pitch multiplier as the original sample renderer, evaluated per block. */
 u32 pitch_bits=FN(OWN_KICK_PITCH,u32(*)(void*,void*))(root,voice);
 union {u32 bits;float value;} pitch={pitch_bits};
 float ratio=pitch.value;if(__builtin_expect(!(ratio>0) || ratio>8,0))ratio=wide_pitch(s,ratio);
 u8 values[7];u32 attack=0;int routes=parameters(root,values,model(s),&attack);Extra ex={0,0};apply(s,values,ratio,voice,routes,&ex);
 float velocity=*(volatile float*)((u8*)voice+0xb8);if(!(velocity>=0))velocity=0;if(velocity>1)velocity=1;
 // Coefficients are constant for this block, after pitch and locks apply.
 // Keep them on the stack: no fixed-RAM layout or voice capacity changes.
 bento::Snare909::BlockCoefficients snc={};
 daisysp::HiHat<>::BlockCoefficients hc={};
 bento::Clap::BlockCoefficients cc={};
 u32 engine=model(s);
 if(engine==3)snc=s909(s)->PrepareBlock();
 else if(engine==5)hc=hat(s)->PrepareBlock();
 else if(engine==7)cc=clap(s)->PrepareBlock();
 u32 block_peak=D[24];
#ifdef BENTO_SYNCUSSION
 if(engine==15)block_peak=render_syncussion(s,values,voice,routes,ratio,n,samples,velocity,block_peak,attack);
 else
#endif
 if(engine==1&&ex.punch>0)block_peak=render_weight(s,ex,n,samples,velocity,block_peak);
 else {
 u32 left=s->left,live=left<n?left:n;
 /* drum-eco: every engine renders its block first; the loop below only shapes it (gain/left kept in registers) */
 if(engine==3)engine_block(s909(s),snc,samples,live);
 else if(engine==5)engine_block(hat(s),hc,samples,live);
 else if(engine==7)engine_block(clap(s),cc,samples,live);
 else s->kick.ProcessBlock(samples,live,K->random);
 const float g=engine_gain(engine);
 for(u32 i=0;i<n;i++){
  float x=0;
  if(i<live){x=samples[i]*g;if(!(x==x))x=0;x=__builtin_fminf(__builtin_fmaxf(x,-1.f),1.f);u32 l=left-i;if(l<KICK_FADE)x*=kick_fade(l);}
  samples[i]=x*velocity;union {float f;u32 u;} peak={x};peak.u&=0x7fffffffu;if(peak.u>block_peak)block_peak=peak.u;
 }
 s->left=left-live;
 }
 if(tailed(engine)){render_tail(s,ex,engine,n,samples);*last_velocity(s,engine)=velocity;}
 if(!drum_sync(engine)){
  auto *t=transition(s);
  for(u32 i=0;i<n&&t->remaining;i++)samples[i]=t->Process(samples[i]);
  t->End(samples,n);
 }
 /* R6.15 (hardware 9 Nov: the Kick still clicks on a retrigger while the
  * previous hit sounds; same in R6.10 and R6.14). On the real native path the new
  * hit gets ANOTHER voice; the native note-on (mono 08095178, full polyphony
  * 08093A60, also choke/stop/gate-off) fades the OLD voice through its per-voice
  * ramp voice+0x58 (08063960: release state 4, flag +0x18, remaining +0x10 of
  * total +0x14 = 256 samples) and switches the voice off when the ramp ends -
  * at ~6 % of its level, a one-sample step. Our tail/bridge never runs there.
  * So shape this voice to reach exactly 0 by the ramp's end (smoothstep over the
  * remaining samples, on top of the native gain). Nothing changes while the ramp
  * is not releasing: isolated hits stay bit-identical. */
 {u8 *ramp=(u8*)voice+0x58;
  if(__builtin_expect(B(ramp,0x18)!=0,0)&&B(ramp,4)==4){int rem=(int)W(ramp,0x10),tot=(int)W(ramp,0x14); /* loads only while releasing */
   if(tot>1&&tot<=48000&&rem>=0&&rem<=tot)
    for(u32 i=0;i<n;i++){int r=rem-1-(int)i;float u=r>0?(float)r/(float)(tot-1):0.f;samples[i]*=u*u*(3.f-2.f*u);}}
 }
 /* perf1 (17 Nov): a synth voice ends once it is inaudible instead of after its fixed 3 s / 8 s: after the
    first 20 ms, a whole block whose synth output (before velocity) stays below 1e-5 (-100 dB) switches it off.
    Velocity 0 never ends a voice (its level can still be raised). Metal keeps its own end. */
 /* cpu4 (10 Dec, hardware: the drum synths are the largest M7 load): below -80 dB (1e-4, was -100 dB and an immediate
    end) the voice starts its 10 ms smoothstep fade instead of rendering its inaudible tail for seconds. */
 #ifdef M7C_MPROF   /* m7core build (has bss): quiet must hold for 24 blocks (64 ms, two periods of a 30 Hz kick - one block can sit on a zero crossing) */
 if(!drum_sync(engine)&&s->left>KICK_FADE&&duration(s)-s->left>960u){float m=0;for(u32 i=0;i<n;i++){float a=fabsf(samples[i]);if(a>m)m=a;}u8 *q=&kick_quiet[s-K->slots];
  if(m>=1e-4f*velocity)*q=0;else if(++*q>=24u)s->left=KICK_FADE;} /* velocity 0: threshold 0, never true */
 #else
 if(!drum_sync(engine)&&s->left&&duration(s)-s->left>960u){float m=0;for(u32 i=0;i<n;i++){float a=fabsf(samples[i]);if(a>m)m=a;}if(!(m>=1e-5f*velocity))s->left=0;} /* velocity 0: threshold 0, never true */
 #endif
 D[24]=block_peak;
 u32 elapsed=duration(s)-s->left;
 // Keep the native carrier cursor alive while the longer synthesized hat rings.
 if(drum_sync(engine))elapsed%=KICK_FRAMES+14;
 if(engine==5&&s->left&&elapsed>=KICK_FRAMES+4)elapsed=KICK_FRAMES+3;
 W(voice,0x40)=elapsed;W(voice,0x44)=0;
 auto *t=transition(s);
 if(t->pending){
  /* Both native note paths initialize these again after kick_voice. Restore
   * only at first render; the native postprocessor still owns new targets. */
  *(float*)((u8*)voice+0xcc)=t->gain;
  *(float*)((u8*)voice+0x94)=t->pan_left;
  *(float*)((u8*)voice+0xa4)=t->pan_right;
  t->pending=0;
 }
 /* cpu4: the native per-voice postprocessor (level / pan / envelopes / filter / mix) is timed apart (mprof dn=) */
#ifndef KICK_NATIVE_POST
#define KICK_NATIVE_POST(call) call
#endif
 KICK_NATIVE_POST(FN(0x08092d00,void(*)(void*,void*,void*,void*))(root,voice,temp,output));
 t->gain=*(float*)((u8*)voice+0xcc);
 t->pan_left=*(float*)((u8*)voice+0x94);
 t->pan_right=*(float*)((u8*)voice+0xa4);
 if(!B(voice,0))s->left=0;
 if(!s->left)B(voice,0)=0;s->last=now();K->blocks++;D[19]++;D[17]=0;publish();return 1;
}

#ifndef BENTO_NO_ANALOG /* exp3n (8 Dec): the Analog mode is gone from the 1.7.1 Playground (m7core drums.cpp defines it); Wavetable stays 1010's */
/* A1 "Analog" Wavetable tracks. The UI marks a Wavetable instrument as analog
 * with a KickKnob entry (engine 13) keyed by the instrument's handle; values[0]
 * is Sync (0 off). Two vtable hooks: the Wavetable root's per-voice render
 * (slot 18, 0809BE80) records the voice and the track's mode; the WT oscillator
 * render (class 080AC3E4 slot 0, 08081360) is replaced for WT1/WT2 of analog
 * voices. Pitch, level, smoothing and mixing use the native helpers in the
 * native order; only the wavetable read (080A1860) and its "table loaded" gate
 * are replaced. The third "Osc" (sub) stays native. */
#define ANALOG_ENGINE 13u
static u32 analog_mode(void *root){
 invalidate(0x24043500u,0x24043520u);
 if(KNOBS->magic!=KNOBS_MAGIC)return 0;
 u32 serial=KNOBS->serial,handle=W(root,12);
 if(serial && K->a_root==(u32)root && K->a_serial==serial)return K->a_mode;
 if(!K->ui_serial || K->ui_serial!=serial){invalidate(0x24043520u,0x24043d20u);K->ui_serial=serial;}
 u32 mode=0;
 for(u32 i=0;i<128;i++){
  KickKnob *e=&KNOBS->entries[i];u32 seq=e->sequence;
  if(!seq || (seq&1) || e->handle!=handle || MOD_ENGINE(e->reserved)!=ANALOG_ENGINE)continue;
  u32 sync=e->values[0],glide=e->values[1],wt=e->values[2]&3u;__asm__ volatile("dmb" ::: "memory");
  if(seq!=e->sequence)continue;
  /* exp9: mode 1 = an Analog oscillator, 2 = Sync, 4 / 8 = WT1 / WT2 stay
     native Wavetable (values[2]; 0 = both Analog, every pre-exp9 track). */
  if(wt!=3u)mode=1u|(sync?2u:0u)|wt<<2;K->a_glide=glide>100?100:glide;break;
 }
 if(!mode)K->a_glide=0;
 K->a_root=(u32)root;K->a_serial=serial;K->a_mode=mode;return mode;
}
#define FLOAT(p,o) (*(volatile float*)((u8*)(p)+(o)))
/* Glide: a new note on a voice starts from the track's previous note and
 * slides to its own pitch. The offset (octaves) is added to WT1/WT2 in
 * kick_analog_osc and to the sub (Osc, voice+4C, whose native pitch reads its
 * +4 detune every block); it decays exponentially in WT1's render. */
extern "C" __attribute__((used)) void kick_analog_enter(void *root,void *voice){
 init();K->a_voice=(u32)voice;K->a_now=root && voice?analog_mode(root):0;
 if(!(K->a_now&1))return;
 bento::AnalogOsc *g=(bento::AnalogOsc*)((u8*)voice+((K->a_now&4u)?0x994:0x7a4)+0x10c); /* exp9: glide in the first Analog oscillator */
 if(g->magic!=ANALOG_OSC_MAGIC){g->magic=ANALOG_OSC_MAGIC;g->phase=0;g->delayed=0;g->note=0xffffffffu;g->glide=0;g->sub_applied=0;}
 u32 note=W((u8*)voice+0x7a4,0x10);
 if(note!=g->note){
  u32 last=K->a_last_root==(u32)root?K->a_last_note:note;
  g->glide=K->a_glide?((float)(int)last-(float)(int)note)*(1.f/12.f):0.f;
  g->note=note;K->a_last_root=(u32)root;K->a_last_note=note;
 }
 if(!K->a_glide)g->glide=0;
 if(!(g->glide==g->glide))g->glide=0;
 u8 *sub=(u8*)voice+0x4c;float delta=g->glide-g->sub_applied;
 if(delta!=0){FLOAT(sub,4)=FLOAT(sub,4)+delta;g->sub_applied=g->glide;}
}
extern "C" __attribute__((used)) int kick_analog_osc(void *osc,void *scratch,void *out){
 u8 *voice=(u8*)K->a_voice;u32 mode=K->a_now;
 if(K->magic!=MAGIC || !voice)return 0;
 u32 which=(u8*)osc==voice+0x7a4?0:(u8*)osc==voice+0x994?1:2;if(which>1)return 0;
 if(!(mode&1) || (mode&(4u<<which))){
  /* exp9: this oscillator plays a wavetable. If it was Analog, give the native
     kernel area (+10C..+1CC) back zeroed, so the stock render starts from a
     zero history (as romanjeff/bento_enhanced BE4.40 "forget"). */
  volatile u32 *area=(volatile u32*)((u8*)osc+0x10c);
  if(area[0]==ANALOG_OSC_MAGIC)for(u32 i=0;i<0xc0/4;i++)area[i]=0;
  return 0;
 }
 u32 n=FN(0x080a1d60,u32(*)(void*))(out);
 float oct=(float)(int)W(osc,0xc)/1000.f/12.f+FLOAT(osc,4);
 oct+=FN(0x0809fd80,float(*)(void*))((u8*)osc+0x70);
 u32 note=W(osc,0x10);oct+=FN(0x0804f680,float(*)(void*))(&note);
 bento::AnalogOsc *glider=(bento::AnalogOsc*)(voice+((mode&4u)?0x994:0x7a4)+0x10c);
 if(glider->magic==ANALOG_OSC_MAGIC)oct+=glider->glide;
 float ratio=FN(0x0804f5e0,float(*)(float))(oct);
 float rate=ratio/23.4375f/FLOAT(osc,0x108);
 float pos=FN(0x0809fd80,float(*)(void*))((u8*)osc+0x30)*255.f;
 int position=(int)pos;if(position<0)position=0;if(position>255)position=255;
 float level=FN(0x0804f360,float(*)(float))(FN(0x0809fd80,float(*)(void*))((u8*)osc+0xb0));
 FN(0x08071240,void(*)(void*,float))((u8*)osc+0xf8,level);
 FLOAT(osc,0x1e8)=rate;W(osc,0x20)=(u32)position;
 /* P4: the Analog page draws the shape the oscillator really plays (with
    modulation): {track handle, shape1 | shape2<<8 | counter<<16}, M7-owned
    cache line, cleaned for the UI core. */
 {u32 sh=which*8u,v=K->a_pub[1];v=(v&~(255u<<sh))|((u32)position<<sh);v=(v&0xffffu)|((v+0x10000u)&0xffff0000u);
  K->a_pub[0]=W((void*)K->a_root,12);K->a_pub[1]=v;__asm__ volatile("dsb" ::: "memory");W((void*)0xe000ef68u,0)=(u32)&K->a_pub[0];__asm__ volatile("dsb" ::: "memory");}
 bool silent=level==0 && !W(osc,0x104);
 /* Sync: WT2 restarts on WT1's wraps when both are Analog (exp9: mixed tracks run free). */
 bool sync=(mode&(2u|4u|8u))==2u,master=which==0 && sync;
 /* Glide time 0..100 = 0..about 2 s to 1/1000 of the interval; decay once per
    block in the first Analog oscillator. n counts the oscillator's own samples:
    osc+108 is their rate over 48 kHz (2 on the device, 2N frames at 96 kHz;
    exp9 fix of the double-speed glide, found by romanjeff/bento_enhanced BE4.41 Q0). */
 if(which==((mode&4u)?1u:0u) && glider->glide!=0 && n<=1024){
  float seconds=(float)K->a_glide*.02f,coef=seconds>0?powf(.001f,(float)n/(seconds*48000.f*FLOAT(osc,0x108))):0.f;
  glider->glide*=coef;if(glider->glide<.0005f && glider->glide>-.0005f)glider->glide=0;
 }
 if(silent && !master)return 1;
 if(n>1024)return 1;
 float *samples=FN(0x08052340,float*(*)(void*))(scratch);
 FN(0x08052f00,void(*)(void*,u32))(scratch,n);
 bento::AnalogOsc *self=(bento::AnalogOsc*)((u8*)osc+0x10c),*slave=(bento::AnalogOsc*)(voice+0x994+0x10c);
 /* A 2048-sample cycle at the native rate, as for a standard wavetable. */
 /* exp9: chunked events (n = 256 on the device): 0..127 in WT2's array, 128..255 in WT1's own. */
 for(u32 at=0;at<n;at+=128){
  unsigned char *ev=at?(at==128?glider->events:0):slave->events; /* glider = WT1's state whenever Sync runs */
  bento::AnalogKernel::Render(*self,rate*(1.f/2048.f),(unsigned)position,samples+at,n-at<128?n-at:128,master?ev:0,which==1 && sync?ev:0);
 }
 if(silent)return 1;
 FN(0x08071040,void(*)(void*,float*,u32,u32))((u8*)osc+0xf8,samples,0,n);
 FN(0x080526c0,void(*)(void*,void*))(out,scratch);
 return 1;
}
#else /* BENTO_NO_ANALOG */
/* exp3p (8 Dec): WT1 / WT2 / Sub On-Off on 1.7.1 Wavetable tracks. The UI keeps the Off mask in a KickKnob entry
 * (engine 13, the former Analog marker) keyed by the instrument's handle: values[0] bit 0 WT1, bit 1 WT2, bit 2 Sub,
 * values[1] = 0x57 (kick_ui.c wt_set); no entry = all On. Hooks (m7core sites171): the Wavetable voice render (vtable
 * 080B54A0 slot 0, stock 080A0340, the former analog_enter site) notes the voice and its track's mask; the two level
 * conversions (bl 08050180 at 08084A4A in the WT oscillator render 08084980, r4 = oscillator; at 080A63CC in the sub
 * render 080A63A0, r4 = sub) return gain 0 for an Off oscillator. Stock then does what it does at Level 0 (WT: ramps the
 * gain to 0 and stops rendering; sub: ramps to 0), and On gives the stored Level again (ramp from 0). */
#define WT_SW_ENGINE 13u
static u32 wt_mask(void *root){
 invalidate(0x24043500u,0x24043520u);
 if(KNOBS->magic!=KNOBS_MAGIC)return 0;
 u32 serial=KNOBS->serial,handle=W(root,12);
 if(serial && K->a_root==(u32)root && K->a_serial==serial)return K->a_mode;
 if(!K->ui_serial || K->ui_serial!=serial){invalidate(0x24043520u,0x24043d20u);K->ui_serial=serial;}
 u32 mask=0;
 for(u32 i=0;i<128;i++){
  KickKnob *e=&KNOBS->entries[i];u32 seq=e->sequence;
  if(!seq || (seq&1) || e->handle!=handle || MOD_ENGINE(e->reserved)!=WT_SW_ENGINE)continue;
  u32 off=e->values[0],mark=e->values[1];__asm__ volatile("dmb" ::: "memory");
  if(seq!=e->sequence)continue;
  if(mark==0x57u)mask=off&7u;break;
 }
 K->a_root=(u32)root;K->a_serial=serial;K->a_mode=mask;return mask;
}
extern "C" __attribute__((used)) void wt_enter(void *root,void *voice){
 init();K->a_voice=(u32)voice;K->a_now=root && voice?wt_mask(root):0;
}
extern "C" __attribute__((used)) float wt_gain(void *osc,float gain){
 u32 m=K->a_now;u8 *v=(u8*)K->a_voice;
 if(!m || !v || K->magic!=MAGIC)return gain;
 u32 bit=(u8*)osc==v+0x7a4?1u:(u8*)osc==v+0x994?2u:(u8*)osc==v+0x4c?4u:0u; /* voice layout: 1.7.1 080A0412/080A0426 */
 return (m&bit)?0.f:gain;
}
#endif /* BENTO_NO_ANALOG */

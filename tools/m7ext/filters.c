/* Playground M7 extension: voice filters (exp36 Part B, docs/m7ext/DESIGN.md section 3). GPL-3.0-or-later.
 *
 * Hook 0 replaces the synth filter module's process (stock 0805BA00, vtable 080AC6F4 slot 3; object 0xD8 bytes:
 * coefficients +08, state L +1C / R +2C (biquad words at +8 / +C of each), cutoff smoother +44, resonance smoother +8C,
 * last cutoff +CC / resonance +D0, last designed type +D4, dirty +D5, settings record pointer +04 = instrument +C8 + 12n
 * (+8 DSP type 5 LP / 1 HP / 6 BP / 7 Notch, +9 enable)).
 *  - Low Pass / High Pass, 12 dB: the stock function, untouched (bit-identical).
 *  - Low Pass / High Pass, 24 dB: the stock function (stage A: the user's resonance), then stage B: the stock biquad
 *    once more with its own coefficients from the stock designer at the same cutoff and Q = 0.7071 (Butterworth), so
 *    the slope is 24 dB/oct and the resonant peak stays about the 12 dB one (stage B is -3 dB at the cutoff).
 *  - Band Pass / Notch (12 and 24 dB): the stock flow (silent / enable checks, both smoothers stepped once, recompute
 *    only on change) with our resonance mapping: bandwidth BW = 3 * 2^(-5 r) octaves (r 0 -> 3 oct, 1 -> 0.094 oct, about Q 15),
 *    passed to the stock designer as its bandwidth argument; Band Pass gain (3 / BW)^0.4 (0 .. +12 dB at the centre,
 *    so a narrow band rings without thinning out: broadband level falls by at most 3 dB). 24 dB: a second identical
 *    section without the gain (steeper skirts, narrower). +D4 holds type | 0x80 for our designs, so a change back to
 *    Low/High Pass always makes the stock code redesign.
 * Stage B state lives in a 128-slot table keyed by the filter object (the stock reset clears only stage A, which stock
 * also keeps across notes); a slot is zeroed when it is taken, the least recently used one is reused.
 * Sampler-family Filter 24 dB: hook 1 (below, section 3b).
 * Slopes come from the M4 table M7_SLOPES (per track handle). No table / no entry / bit clear: 12 dB = stock.
 *
 * Lit keys (section 2): Filter 1 of every rendering synth voice also publishes its instrument's key-down table into
 * M7_KEYS, once per audio block per instrument (block = the stock render counter 2401D9D8), only when it changed. */
#include "m7ext_api.h"
#define W(o,x) (*(volatile u32*)((u8*)(o)+(x)))
#define B(o,x) (*(volatile u8*)((u8*)(o)+(x)))
#define F(o,x) (*(volatile float*)((u8*)(o)+(x)))
typedef void (*Proc)(void*,void*);
#define STOCK_SYNTH ((Proc)0x0805ba01u)
#define SMOOTH NFN(0x080a09a0,float(*)(void*))
#define CUTMAP NFN(0x080516a0,float(*)(float))
#define DESIGN NFN(0x0804e5e0,void(*)(u32,float*,float,float,float,float))
#define BIQUAD NFN(0x0804f2e0,void(*)(float*,u32,const float*,void*))
#define SILENT NFN(0x08052f20,u32(*)(void*))
#define RESMAP NFN(0x0804f7e0,float(*)(float))
#define FRAMES NFN(0x080a2500,u32(*)(void*))
#define STEREO NFN(0x08052f40,void(*)(void*,float**,float**))
#define MONO NFN(0x08052ec0,float*(*)(void*))
#define FS (*(const float*)0x0805bb58u)              /* the stock process's own 48000.0 literal */
#define GENERIC_VT 0x080acb00u                       /* generic instrument object (of the filter records) */
#define LP 5u
#define HP 1u
#define BP 6u
#define NOTCH 7u
#define QB 0.70710678f
/* ---- small maths (no libm): 2^x for x in [-8, 1] ---- */
static float exp2f_(float x){
 int i=(int)x;if(x<(float)i)i--;float f=x-(float)i;              /* f in [0,1) */
 float p=1.f+f*(0.6931472f+f*(0.2402265f+f*(0.0555041f+f*(0.0096181f+f*0.0013334f))));
 union{float f;u32 u;}v;v.f=p;v.u+=(u32)i<<23;return v.f;
}
/* exp36 hardware follow-up: counters the M4 logs ("m7: calls ...", m7ext_api.h M7_DIAG) */
static struct {u32 magic,synth,sampler,s24,bpres,keys,last_synth,last_sampler;} diag;
/* ---- slopes from the M4 ---- */
static struct {u32 serial,n;M7Slope e[M7_SLOPE_TRACKS];} slopes;
static void dc_invalidate(u32 a,u32 n){
 __asm__ volatile("dsb":::"memory");
 if(*(volatile u32*)0xe000ed14u&(1u<<16))for(u32 e=a+n;a<e;a+=32)*(volatile u32*)0xe000ef5cu=a;
 __asm__ volatile("dsb":::"memory");
}
static void slopes_refresh(void){
 M7Slopes *t=(M7Slopes*)M7_SLOPES;dc_invalidate(M7_SLOPES,32);
 u32 s=t->serial;if(t->magic!=M7_SLOPES_MAGIC||(s&1u)){if(t->magic!=M7_SLOPES_MAGIC)slopes.n=0;return;}
 if(s==slopes.serial&&slopes.n)return;
 dc_invalidate(M7_SLOPES,sizeof(M7Slopes));
 for(u32 i=0;i<M7_SLOPE_TRACKS;i++){slopes.e[i].handle=t->e[i].handle;slopes.e[i].bits=t->e[i].bits;slopes.e[i].r[0]=t->e[i].r[0];slopes.e[i].r[1]=t->e[i].r[1];}
 __asm__ volatile("dmb":::"memory");
 if(t->serial!=s)return;               /* written meanwhile: next call */
 slopes.serial=s;slopes.n=M7_SLOPE_TRACKS;
}
static const M7Slope *slope_of(u32 handle){
 for(u32 i=0;i<slopes.n;i++)if(slopes.e[i].handle==handle)return &slopes.e[i];
 return 0;
}
/* the slope entry of this filter's track and which filter it is (0 / 1); 0 = not a generic instrument's record or no entry */
/* exp42 (owner's exp41 log, "m7: probe vt=80ac700 rec=2000e0d4 c8=9a d4=80acf68"): on the device the synth's filter records
   sit in instruments of other classes than the emulator's generic instrument (vtables 080ACF68, 080ACF08 seen): the word
   at record -C8 was the track handle itself, i.e. the instrument starts at record -D4 (Filter 2's place) with its
   vtable there and the handle at +0C. The instrument is now found by its shape, not by one vtable: an object start
   (a vtable in the application flash) at record -C8 (Filter 1) or -D4 (Filter 2), the handle at +0C (never a flash
   address, so the two places cannot be confused). */
static int ram(u32 a){return (a>=0x24000400u&&a<0x24080000u)||(a>=0xc0000400u&&a<0xc8000000u)||(a>=0x20000400u&&a<0x20020000u);}
static int vt(u32 v){return v>=0x08040000u&&v<0x081e0000u;}
static u8 *inst_of(void *o,u32 *filter){
 u32 rec=W(o,4);if(!ram(rec))return 0;
 if(vt(W(rec-0xc8u,0))){*filter=0;return (u8*)(rec-0xc8u);}
 if(vt(W(rec-0xd4u,0))){*filter=1;return (u8*)(rec-0xd4u);}
 return 0;
}
static struct {u32 magic,m[2],s24[2],bp[2],h;} match;
static const M7Slope *synth_entry(void *o,u32 *filter){
 u8 *inst=inst_of(o,filter);if(!inst)return 0;const M7Slope *e=slope_of(W(inst,0x0c));if(e)match.m[*filter&1u]++;return e;
}
/* ---- stage B slots ---- */
#define SLOTS 128u
typedef struct {u32 key,used;float coef[5];u32 st[2][4];float cut,res;u32 type;float g;float pk[5];u32 pst[2][4];float pkc,pka;} Slot; /* g: sampler stage-B wet (fade); pk: Band Pass resonance peak */
static Slot slot[SLOTS];static u32 clock;
static Slot *slot_of(void *o){
 u32 k=(u32)o,h=(k>>3)*2654435761u>>25,i,old=0,age=0;
 for(i=0;i<8u;i++){Slot *s=&slot[(h+i)&(SLOTS-1)];if(s->key==k){s->used=clock;return s;}}
 for(i=0;i<8u;i++){Slot *s=&slot[(h+i)&(SLOTS-1)];u32 a=s->key?clock-s->used:0xffffffffu;if(a>=age){age=a;old=(h+i)&(SLOTS-1);}}
 Slot *s=&slot[old];u32 *w=(u32*)s;for(i=0;i<sizeof(Slot)/4;i++)w[i]=0;
 s->key=k;s->used=clock;s->type=0xffu;return s;
}
static void run(void *buf,const float *coef,void *stL,void *stR){
 u32 n=FRAMES(buf);
 if(B(buf,0x11)){float *l=0,*r=0;STEREO(buf,&l,&r);BIQUAD(l,n,coef,stL);BIQUAD(r,n,coef,stR);}
 else BIQUAD(MONO(buf),n,coef,stL);
}
static void stage_b(void *o,void *buf,u32 type){
 Slot *s=slot_of(o);float c=F(o,0xcc),r=F(o,0xd0);
 if(s->type!=type||s->cut!=c||(type>=BP&&s->res!=r)){
  if(type>=BP)DESIGN(type,s->coef,FS,CUTMAP(c),RESMAP(r),0.f);   /* a second stock Band Pass / Notch section (stock Width) */
  else DESIGN(type,s->coef,FS,CUTMAP(c),QB,0.f);
  s->type=type;s->cut=c;s->res=r;
 }
 run(buf,s->coef,s->st[0],s->st[1]);
}
/* ---- sounding keys ---- */
static struct {u32 handle,block,bits[4];} keys[M7_KEY_TRACKS];
static void dc_clean(u32 a,u32 n){
 __asm__ volatile("dsb":::"memory");
 if(*(volatile u32*)0xe000ed14u&(1u<<16))for(u32 e=a+n;a<e;a+=32)*(volatile u32*)0xe000ef68u=a;
 __asm__ volatile("dsb":::"memory");
}
static void keys_publish(void *o){
 u32 f=0;u8 *inst=inst_of(o,&f);if(!inst)return;                       /* exp42: any filter record (once per block per handle) */
 u32 h=W(inst,0x0c),blk=*(volatile u32*)0x2401d9d8u,i,free_=M7_KEY_TRACKS;
 for(i=0;i<M7_KEY_TRACKS;i++){if(keys[i].handle==h)break;if(free_==M7_KEY_TRACKS&&!(keys[i].bits[0]|keys[i].bits[1]|keys[i].bits[2]|keys[i].bits[3]))free_=i;}
 if(i==M7_KEY_TRACKS){if(free_==M7_KEY_TRACKS)return;i=free_;keys[i].handle=h;keys[i].block=blk-1u;}
 if(keys[i].block==blk)return;keys[i].block=blk;
 u32 b[4]={0,0,0,0};for(u32 p=0;p<127u;p++)if(inst[0x1f8+p])b[p>>5]|=1u<<(p&31u);
 M7Keys *t=(M7Keys*)M7_KEYS;
 if(t->magic==M7_KEYS_MAGIC&&t->e[i].handle==h&&b[0]==keys[i].bits[0]&&b[1]==keys[i].bits[1]&&b[2]==keys[i].bits[2]&&b[3]==keys[i].bits[3])return;
 for(u32 j=0;j<4;j++)keys[i].bits[j]=b[j];
 u32 s=(t->serial+2u)&~1u;t->serial=s|1u;__asm__ volatile("dmb":::"memory");dc_clean(M7_KEYS,32);
 if(t->magic!=M7_KEYS_MAGIC){for(u32 j=0;j<M7_KEY_TRACKS;j++){t->e[j].handle=0;for(u32 k=0;k<4;k++)t->e[j].bits[k]=0;}t->count=M7_KEY_TRACKS;t->magic=M7_KEYS_MAGIC;}
 t->e[i].handle=h;for(u32 j=0;j<4;j++)t->e[i].bits[j]=b[j];diag.keys++;
 __asm__ volatile("dmb":::"memory");t->serial=s;dc_clean(M7_KEYS,sizeof(M7Keys));
}
/* exp36 hardware follow-up: counters the M4 logs ("m7: calls ..."), so a device test shows which paths really run */
static void diag_publish(void){
 if((diag.synth+diag.sampler)&255u)return;
 volatile u32 *d=(volatile u32*)M7_DIAG;u32 *s=(u32*)&diag;diag.magic=M7_DIAG_MAGIC;for(u32 i=0;i<8;i++)d[i]=s[i];dc_clean(M7_DIAG,32);
}
/* Band Pass resonance (30 Nov): the stock Band Pass (its Width = the stock resonance knob, untouched), then a
   peak at its centre: the stock designer's peaking section (type 3) at the cutoff, gain 15 dB x a, Q 1.5 + 10.5 a
   (a = amount / 100). Linear, so it rings but never self-oscillates; amount 0 = nothing added (stock). */
static void bp_peak(void *o,void *buf,u32 amount){
 Slot *s=slot_of(o);float c=F(o,0xcc),a=(float)(amount>100u?100u:amount)*0.01f;
 if(s->pkc!=c||s->pka!=a||s->pkc==0.f){DESIGN(3,s->pk,FS,CUTMAP(c),1.5f+10.5f*a,15.f*a);s->pkc=c;s->pka=a;}
 run(buf,s->pk,s->pst[0],s->pst[1]);
}
static u32 probe_n;
static void probe(void *o){
 if((++probe_n)&4095u)return;
 volatile u32 *p=(volatile u32*)M7_PROBE;u32 rec=W(o,4),at=0,h=0;
 p[1]=W(o,0);p[2]=rec;p[3]=ram(rec)?W(rec-0xc8u,0):0;p[4]=ram(rec)?W(rec-0xd4u,0):0;
 if(ram(rec))for(u32 k=4;k<=0x400u;k+=4)if(W(rec-k,0)==GENERIC_VT){at=k;h=W(rec-k,0x0c);break;}
 p[5]=at|h<<16;p[6]=slopes.n?slopes.e[0].handle:0xffffffffu;p[7]=probe_n;p[0]=M7_PROBE_MAGIC;dc_clean(M7_PROBE,32);
}
__attribute__((used)) void m7_synth_filter(void *o,void *buf){
 diag.synth++;slopes_refresh();keys_publish(o);
 u8 *rec=(u8*)W(o,4);u32 type=rec?rec[8]:0,f=0;const M7Slope *e=synth_entry(o,&f);
 STOCK_SYNTH(o,buf);                                  /* every type, every slope: the stock filter first (12 dB = stock) */
 {u32 g=0;u8 *in=inst_of(o,&g);diag.last_synth=in?W(in,0x0c):0;}
 if(!e)probe(o);   /* exp40 */
 if(e&&!SILENT(buf)&&rec[9]&&type){
  if(e->bits>>f&1u){clock++;diag.s24++;match.s24[f&1u]++;stage_b(o,buf,type);}
  if(type==BP&&e->r[f]){clock++;diag.bpres++;match.bp[f&1u]++;bp_peak(o,buf,e->r[f]);}
  match.h=e->handle;
 }
 diag_publish();
 if(!(diag.synth&255u)){volatile u32 *p=(volatile u32*)M7_MATCH;u32 *w=(u32*)&match;match.magic=M7_MATCH_MAGIC;for(u32 i=0;i<8;i++)p[i]=w[i];dc_clean(M7_MATCH,32);}   /* exp42 */
}
/* ---- Sampler-family Filter 24 dB (hook 1, section 3b) ----
 * The stock sampler filter (08082400) runs first, unchanged (12 dB, its own coefficient smoothing and bypass fade).
 * For a pad listed in M7_PADS a stage B follows: the stock biquad with stock-designer coefficients at the knob's
 * cutoff (knob < 0: Low Pass at map(v + 1), knob > 0: High Pass at map(v); the stock's own last knob value +88),
 * Q 0.7071, redesigned once per block on change; mixed in with a per-sample linear fade over one block whenever it
 * turns on or off (knob through the centre = stock bypass, the pad switched 12 <-> 24, a new voice), so it never steps.
 * Fully off: its state is cleared, so the next fade-in starts clean. */
#define STOCK_SAMPLER ((Proc)0x08082401u)
#define SAMPLER_VT 0x080ace3cu                       /* sampler root (pad) object */
#define GETLR NFN(0x08052500,void(*)(void*,float**,float**))
static struct {u32 serial,n;u32 h[M7_PADS_MAX];} pads;
static float scratch[512];
static void pads_refresh(void){
 M7Pads *t=(M7Pads*)M7_PADS;dc_invalidate(M7_PADS,32);
 u32 s=t->serial;if(t->magic!=M7_PADS_MAGIC){pads.n=0;return;}
 if(s&1u||(s==pads.serial&&pads.n))return;
 dc_invalidate(M7_PADS,sizeof(M7Pads));
 for(u32 i=0;i<M7_PADS_MAX;i++)pads.h[i]=t->handle[i];
 __asm__ volatile("dmb":::"memory");if(t->serial!=s)return;
 pads.serial=s;pads.n=M7_PADS_MAX;
}
/* owners of a sampler filter: sampler root (kit pads etc., 080ACE3C), generic instrument (080ACB00), the third sample
   instrument class (080ACEC4); handle +0C (port/m7x_168.py) */
static u32 pad_24(u32 root){
 u32 vt=root?W(root,0):0;if(vt!=SAMPLER_VT&&vt!=GENERIC_VT&&vt!=0x080acec4u)return 0;
 u32 h=W(root,0x0c);if(!h)return 0;
 for(u32 i=0;i<pads.n;i++)if(pads.h[i]==h){diag.s24++;return 1;}
 return 0;
}
static void fade_mix(float *x,u32 n,const float *coef,void *st,float g0,float g1){
 for(u32 i=0;i<n;i++)scratch[i]=x[i];
 BIQUAD(scratch,n,coef,st);
 float d=(g1-g0)/(float)n,g=g0;
 for(u32 i=0;i<n;i++){g+=d;x[i]+=g*(scratch[i]-x[i]);}
}
static void s24(void *o,void *buf,u32 root){
 STOCK_SAMPLER(o,buf);
 pads_refresh();
 u32 on=pad_24(root);
 Slot *s=0;
 if(!on){ /* 12 dB: nothing unless a stage B of this object is still fading out */
  for(u32 i=0;i<8u;i++){Slot *t=&slot[(((u32)o>>3)*2654435761u>>25)+i&(SLOTS-1)];if(t->key==(u32)o){s=t;break;}}
  if(!s||s->g==0.f)return;
 }
 if(SILENT(buf))return;
 u32 n=FRAMES(buf);if(!n||n>512u)return;
 clock++;if(!s)s=slot_of(o);else s->used=clock;
 float v=F(o,0x88);u32 want=on&&v!=0.f;
 if(want){u32 type=v<0.f?LP:HP;
  if(type!=s->type||v!=s->cut){DESIGN(type,s->coef,FS,CUTMAP(v<0.f?v+1.f:v),QB,0.f);s->type=type;s->cut=v;}}
 float g0=s->g,g1=want?1.f:0.f;
 if(g0==0.f&&g1==0.f){u32 *w=&s->st[0][0];for(u32 i=0;i<8;i++)w[i]=0;return;}
 if(s->type==0xffu)return;
 float *l=0,*r=0;GETLR(buf,&l,&r);
 if(l)fade_mix(l,n,s->coef,s->st[0],g0,g1);
 if(r)fade_mix(r,n,s->coef,s->st[1],g0,g1);
 s->g=g1;
}
/* ---- muted pads (exp49c, Arrange view pad mutes) ----
 * A listed pad's voices are faded out over one block (linear gain on the voice buffer after its filter) and stay silent;
 * unlisted again, they fade back in. The gain per voice object lives in a small table, an entry exists only while
 * its gain is below 1. */
static struct {u32 serial,n;u32 h[M7_MUTES_MAX];} mutes;
#define MSLOTS 64u
static struct {u32 o;float g;} mg[MSLOTS];
static void mutes_refresh(void){
 M7Pads *t=(M7Pads*)M7_MUTES;dc_invalidate(M7_MUTES,32);
 u32 s=t->serial;if(t->magic!=M7_MUTES_MAGIC){mutes.n=0;return;}
 if(s&1u||(s==mutes.serial&&mutes.n))return;
 dc_invalidate(M7_MUTES,sizeof(M7Pads));
 for(u32 i=0;i<M7_MUTES_MAX;i++)mutes.h[i]=t->handle[i];
 __asm__ volatile("dmb":::"memory");if(t->serial!=s)return;
 mutes.serial=s;mutes.n=M7_MUTES_MAX;
}
static void mute(void *o,void *buf,u32 root){
 mutes_refresh();
 u32 on=0;if(mutes.n&&root){u32 v=W(root,0);if(v==SAMPLER_VT||v==GENERIC_VT||v==0x080acec4u){u32 h=W(root,0x0c);if(h)for(u32 i=0;i<mutes.n;i++)if(mutes.h[i]==h){on=1;break;}}}
 u32 k=MSLOTS;for(u32 i=0;i<MSLOTS;i++)if(mg[i].o==(u32)o){k=i;break;}
 if(!on&&k==MSLOTS)return;
 if(k==MSLOTS){for(u32 i=0;i<MSLOTS;i++)if(!mg[i].o){k=i;break;}if(k==MSLOTS)k=(u32)o>>4&(MSLOTS-1u);mg[k].o=(u32)o;mg[k].g=1.f;}
 float g0=mg[k].g,g1=on?0.f:1.f;
 u32 n=FRAMES(buf);
 if(n&&n<=512u&&!(g0==1.f&&g1==1.f)){float *l=0,*r=0;GETLR(buf,&l,&r);float d=(g1-g0)/(float)n;
  if(l){float g=g0;for(u32 i=0;i<n;i++){g+=d;l[i]*=g;}}
  if(r&&r!=l){float g=g0;for(u32 i=0;i<n;i++){g+=d;r[i]*=g;}}}
 if(g1==1.f){mg[k].o=0;}else mg[k].g=g1;
}
__attribute__((used)) void m7_sampler_filter(void *o,void *buf){
 u32 root=M7_SAMPLER_ROOT;diag.sampler++;diag.last_sampler=root?W(root,0x0c):0;
 s24(o,buf,root);
 mute(o,buf,root);
}
static u32 init(void){
 u32 *w=(u32*)slot;for(u32 i=0;i<sizeof(slot)/4;i++)w[i]=0;
 slopes.n=0;slopes.serial=0;clock=0;pads.n=0;pads.serial=0;mutes.n=0;mutes.serial=0;for(u32 i=0;i<MSLOTS;i++)mg[i].o=0;
 {u32 *w=(u32*)&diag;for(u32 i=0;i<8;i++)w[i]=0;}
 for(u32 i=0;i<M7_KEY_TRACKS;i++){keys[i].handle=0;keys[i].block=0;for(u32 j=0;j<4;j++)keys[i].bits[j]=0;}
 M7Keys *t=(M7Keys*)M7_KEYS;t->magic=0;t->serial=0;dc_clean(M7_KEYS,32);
 return 0;
}
M7_HEADER(init,m7_synth_filter,m7_sampler_filter);

/* Playground SD-card extension: the Stepper view, v2 (approved 30 Nov 2026, docs/berlin/DESIGN_v2.md, mockup
 * mock_berlin/stepper_v14.png). A step sequencer as one more SEQ view of melodic tracks; every native address
 * is a 1.6.8 address. GPL-3.0-or-later. v7 (docs/berlin/DESIGN.md) gave the writer, transpose, pads and footer; v2 replaces
 * its rows, controls and drawing.
 *
 * 16 stages x 8 parameters (Pitch, Velocity, Prob, Octave, Gate, Ratchet, Lock 1, Lock 2), each parameter with its OWN length
 * 1..16 and its own playhead (polymetric). Like the Drummer it writes ordinary notes into the shown clip (one native Undo
 * snapshot per rewrite, new notes before old ones while playing); no On switch: the first touch claims the clip through
 * clip_claim.c (view name "Stepper"), leaving the view ends it.
 * Controls: encoders = Pitch of stages 1-8 (Up / Down: 9-16); a held pad (Seq pad mode) = that stage's 8 values; Left /
 * Right = Values <> Lengths. Resident callers: hook 7 ops >= 20 (berlin_ui), hook 6 (berlin_drum) - as v7. */
#include "ext_api.h"
typedef signed char s8;
#pragma clang attribute push (__attribute__((noinline)), apply_to=function) /* space: no inlining (about 450 B less) */
#define W(p,o) (*(volatile u32*)((u8*)(p)+(o)))
#define H(p,o) (*(volatile u16*)((u8*)(p)+(o)))
#define B(p,o) (*(volatile u8*)((u8*)(p)+(o)))
#define MODEL ((void*)0x30025300u)
#define NOW W((void*)0x3001fe2cu,0)
#define PAGE B(MODEL,0x12c)
#define SHM W((void*)0x3000f65cu,0)
#define PADS ((u8*)MODEL+0x19d0u)
#define GATE (*(volatile u32*)0x3800fffcu)
#define GATE_ON 0x574d5244u           /* the Drummer's Undo gate word (port/ext_ui.c undo_gate) */
#define PIANO_VT 0x081a1678u
#define POST NFN(0x08141ea4,int(*)(void*,void*))
#define ALLOC NFN(0x08104db4,u32(*)(u32))
#define FILL NFN(0x08168d62,void(*)(void*,u32,void*))
#define COLOUR NFN(0x08142a04,u32(*)(u32))
#define GETP NFN(0x08134a70,int(*)(void*,void*,u32,void*))
#define CHILD NFN(0x08134d76,int(*)(void*,void*,u32,void*))
#define TYPE NFN(0x08135490,u32(*)(void*,void*))
#define TRACK NFN(0x08134dbc,int(*)(void*,u32,u32*))
#define POS NFN(0x081336b0,int(*)(void*,u32,int*,int*))
#define N_READ NFN(0x0810d590,int(*)(void*,u32,void*))
#define N_ADD NFN(0x0810d446,void(*)(void*,void*))
#define N_EMPTY NFN(0x0810d43c,void(*)(void*))
#define N_NODE NFN(0x0812eedc,int(*)(void*,u32,void*))
#define N_ID NFN(0x0812ef64,u32(*)(void*,u32,void*))
#define N_BULK_ADD NFN(0x08137adc,void(*)(void*,void*,void*))
#define N_BULK_DEL NFN(0x081386b0,void(*)(void*,void*,void*))
#define N_REFRESH NFN(0x081753d2,void(*)(void*,void*))
#define SNAPSHOT NFN(0x08134d38,void(*)(void*,u32*))
#define L_CTOR NFN(0x08180940,void(*)(void*))
#define L_FONT NFN(0x08180990,void(*)(void*,u32))
#define L_TEXT NFN(0x081809de,void(*)(void*,const char*))
#define L_PAINT NFN(0x081805c8,void(*)(void*,void*,void*))
#define X_ATTR NFN(0x08109fac,void*(*)(void*,const char*))
#define X_SET NFN(0x0810985e,void(*)(void*,u32))
#define X_CHILD NFN(0x08109538,void*(*)(void*,const char*))
#define X_FIND NFN(0x08109f34,void*(*)(void*,const char*))
#define X_GET NFN(0x08109836,int(*)(void*,void*))
#define SNPRINTF NFN(0x081890fa,int(*)(char*,u32,const char*,...))
#define PIANO_HEADER NFN(0x0815b730,void(*)(void*))
#define PAD_BRIGHT NFN(0x08142a38,u32(*)(u32))
#define PAD_DIM NFN(0x08142a98,u32(*)(u32))
#define PAD_FLUSH NFN(0x08125b5c,void(*)(void*))
/* resident (ui.elf) */
int header_fixed_tab(void*,u32,u32,const char*,int);int header_fixed_action(void*,u32,u32,const char*,int);
u32 chord_project_scale(u8*);int chord_view_visible(void);void chord_view_set(int);int piano_custom_view(void);void piano_mode_set(void*,int);
int tr_get(u32,u32);int nav_event(void*);void *tr_block(int);u32 ui_key(u32);void **melodic_lock_state_slot(void);
u32 melodic_lock_pack(u32,u32,u32);u32 locks_ratchet_pack(u32,u32,u32,u32);u32 locks_ratchet_word(u32,u32);

#include "clip_claim.h"
#include "eufreeze.h"   /* exp52d: a playing melodic Euclid clip: the Stepper asks Take first, Take stops the Euclid rows */
#include "ovl.h"   /* exp39: the view code (drawing, touches, encoders, pads, burger) is the overlay OVL_STP; state, writer, claim,
                       persistence and footer stay resident. Every call into overlay code goes through STP (loads it first). */
#define STP ovl_use(OVL_STP)
/* ---- state (one native bump-heap allocation, SDRAM) ------------------------------------------------------------ */
enum{P_PITCH,P_VEL,P_PROB,P_OCT,P_GATE,P_RAT,P_L1,P_L2,NP};
#define CLIPS 16
#define LABELS 140   /* exp46: + Pitch / Velocity as text (32 cells) */
#define MAXN 256
#define SPR 28
#define G_DEF 20u      /* exp41 maintainer: 16th notes are the standard - gate 100 % = the note the piano roll draws (5 % units, 2..20 = 10..100 %) */
#define G_SLIDE 21u
#define LK_OFF 255u    /* exp41: a lock stage that sends nothing (the track's own value plays) */
typedef struct {u32 owner,row,seq,seed,gen,stamp,sum,pend;u32 done[8];u8 rate,scale,root,due,used,ever,on,mine,leave,wrote,ask;u8 mode[NP],len[NP];
 s8 pitch[16];u8 vel[16],prob[16],rprob[16],sprob[16];s8 oct[16];u8 gate[16],rat[16],shape[16],lk[2][16];u16 gon;u8 logged,sentl,lkp[2],edited,pbar,tidx;u32 chk,pass;s8 chr[16];u8 rs;} Clip;   /* exp3m: rs = take the checksum again (after the takeover prompt's Cancel = native Undo) */   /* nav2 (7 Dec): chr = semitones above the scale degree (chromatic Up/Down / keys) */   /* exp45: pass / pbar = drift (the pass now playing, the bar last seen + 1) */   /* exp40: logged (diag lines of this clip), sentl (the Step Count last posted) */
typedef struct {Clip c[CLIPS];u8 lab[LABELS][0xa0];u32 spr[SPR*SPR];u32 old[MAXN*6],add[MAXN*6];u8 used[MAXN];u32 tmp[0xc04],tmp2[0xc04];
 u8 sprok;char cell[8][26];char t[64];char ct[80][8];u16 wn[CLIPS][2][NP];u8 wp[CLIPS][2][NP];} Mem;   /* Walk: last stage index and position per lane, slot 0 screen, 1 writer */
static Mem *M;static u32 mstate;
/* nav2 (7 Dec 2026, docs/port-1.7.1/NAV_V2.md): one cursor stage (cur, always one, starts on stage 1); l2 = the second
   pad layer (2:8, Keys) switched on; seqh = SEQ held on this view (the other pad layer, lane lengths on the header and the
   encoders); seq_at / used = a short unused SEQ press is the next view (go, done by the resident caller) */
static struct {u32 bview,cur,l2,seqh,lstep,seen,seq_at,used,go,turned,pmode,rmode,acc8[8],hist[8][17];} V; /* tests read it (op 30) */
#define bview V.bview
#define lstep V.lstep
#define seen V.seen
#define acc8 V.acc8
#define CHROMA(c) ((c)->scale==12u)   /* burger "Up/Down: Chrom." (the old Scale field; scale / root come from the project now) */
#define ADV(c) ((c)->root==13u)       /* burger "Auto Next: On" (the old Root field) */
static void *SURF;
static void *alloc(u32 n){n=(n+31u)&~31u;u32 p=W((void*)0x3000004cu,0);if(!p||p+n<p||p+n>W((void*)0x30000048u,0))return 0;return (void*)ALLOC(n);}
#pragma clang section text=".ovl.stp"
#pragma clang attribute push (__attribute__((target("long-calls"))), apply_to=function)   /* exp39: no long-branch thunks in the slot */
static u32 isq(u32 v){u32 r=0,b=1u<<30;while(b>v)b>>=2;while(b){if(v>=r+b){v-=r+b;r=(r>>1)+b;}else r>>=1;b>>=2;}return r;}
static u32 ang8(int dx,int dy){int y=-dx,x=dy;u32 ax=x<0?-x:x,ay=y<0?-y:y;if(!ax&&!ay)return 0;u32 mn=ax<ay?ax:ay,mx=ax<ay?ay:ax,t=mn*256u/mx;
 u32 a=(t*32u+t*(256u-t)*11u/256u+128u)>>8;if(ax<ay)a=64u-a;if(x<0)a=128u-a;if(y<0)a=256u-a;return a&255u;}
static void sprite(void){
 for(int y=0;y<SPR;y++)for(int x=0;x<SPR;x++){u32 n=0;
  for(int sy=1;sy<8;sy+=2)for(int sx=1;sx<8;sx+=2){int dx=x*8+sx-112,dy=y*8+sy-112;u32 q=(u32)(dx*dx+dy*dy);n+=q>=82u*82u&&q<=100u*100u;}
  int dx=x*8+4-112,dy=y*8+4-112;M->spr[y*SPR+x]=(n>15?15:n)|ang8(dx,dy)<<4|isq((u32)(dx*dx+dy*dy))*2u<<12;}
}
#pragma clang attribute pop
#pragma clang section text=""
static int mem_ok(void){
 if(M)return 1;if(mstate)return 0;mstate=1;Mem *m=(Mem*)alloc(sizeof(Mem));if(!m)return 0;
 for(u32 i=0;i<sizeof(Mem)/4;i++)((u32*)m)[i]=0;M=m;return 1;
}
/* exp44: the two native note lists for the melodic Steps view's edits (msteps.c; same UI thread, used one at a time) */
u32 *stp_scratch(u32 k){return mem_ok()?(k?M->tmp2:M->tmp):0;}
static u32 row_of(u32 seq){u32 r=99;GETP(MODEL,&seq,0x73,&r);return r;}
static u32 steps_of(u32 seq){u32 n=0;GETP(MODEL,&seq,0x62,&n);return n>256?256:n;}
static void *notes_of(u32 seq){void *root=(void*)W(MODEL,0),*node=0;return seq&&root&&N_NODE(root,seq,&node)&&node?(u8*)node+12:0;}
static u32 seq_of(u32 owner,u32 row){u32 c=0;for(u32 i=0;i<256&&CHILD(MODEL,&owner,i,&c);i++)if(TYPE(MODEL,&c)==0x18&&row_of(c)==row)return c;return 0;} /* exp3r (exp3q hardware: Stepper silent on a multisample; log "stp: no clip"): a multisample has one child per zone before its clips - 64 missed the clips of a big one */
static int track_index(u32 owner){for(u32 t=0;t<8;t++){u32 h=0;if(TRACK(MODEL,t,&h)&&h==owner)return (int)t;}return -1;}
/* exp3r (exp3q hardware: Stepper running on a wavetable, patch changed to a multisample -> no sound): the new patch
   is a new track handle at the same index; a clip whose owner is no track any more follows the track at its index */
static u32 relive(Clip *c){u32 h=0;if(c->tidx&&track_index(c->owner)<0&&TRACK(MODEL,c->tidx-1u,&h)&&h&&h!=c->owner){c->owner=h;c->seq=0;}return seq_of(c->owner,c->row);}
static int play_pos(Clip *c){int t=track_index(c->owner);if(t<0||!SHM)return -1;int r=-1,q=-1,p=POS(MODEL,(u32)t,&r,&q);return p>=0&&r==(int)c->row?p:-1;}
static void defaults(Clip *c){
 for(u32 r=0;r<NP;r++){c->len[r]=16;c->mode[r]=0;}   /* exp42 maintainer: 16 steps are the standard */
 for(u32 i=0;i<16;i++){c->pitch[i]=0;c->chr[i]=0;c->vel[i]=100;c->prob[i]=c->rprob[i]=c->sprob[i]=0;c->oct[i]=0;c->gate[i]=G_DEF;c->rat[i]=0;c->shape[i]=0;c->lk[0][i]=c->lk[1][i]=LK_OFF;}
 c->gon=0xffff;
}
static Clip *clip_of(u32 owner,u32 row,int make){
 Clip *f=0;if(!M)return 0;for(u32 i=0;i<CLIPS;i++){Clip *c=&M->c[i];if(c->used&&c->owner==owner&&c->row==row){if(!c->tidx)for(u32 t=0;t<8;t++){u32 h=0;if(TRACK(MODEL,t,&h)&&h==owner)c->tidx=(u8)(t+1u);}return c;}if(!c->used&&!f)f=c;}
 if(!make)return 0;
 /* exp49c (after loading another patch the Stepper had forgotten its sequence, though it still played): loading a
    patch gives the track a new handle without the copy hook (op 11), so a Stepper clip of the same track index and row
    whose owner is no track any more is taken over */
 {u32 ti=8,live[8];for(u32 t=0;t<8;t++){u32 h=0;live[t]=TRACK(MODEL,t,&h)?h:0;if(live[t]==owner)ti=t;}
  if(ti<8)for(u32 i=0;i<CLIPS;i++){Clip *c=&M->c[i];if(!c->used||c->row!=row||c->tidx!=ti+1u)continue;u32 alive=0;for(u32 t=0;t<8;t++)if(live[t]&&live[t]==c->owner)alive=1;
   if(!alive){c->owner=owner;c->seq=0;return c;}}
  if(!f)for(u32 i=0;i<CLIPS;i++)if(!M->c[i].on&&!M->c[i].ever){f=&M->c[i];break;}if(!f)return 0;
  for(u32 i=0;i<sizeof(Clip)/4;i++)((u32*)f)[i]=0;f->used=1;f->owner=owner;f->row=row;f->rate=1;f->seed=NOW|1u;f->tidx=(u8)(ti<8?ti+1u:0u);defaults(f);return f;}
}
static int shown(void){void *v=(void*)bview;return v&&PAGE==0x17&&W(v,0)==PIANO_VT;}
static Clip *cur(void){if(!shown())return 0;u32 seq=W((void*)bview,0x11cd00),o=W((void*)bview,0x11cd08);return seq?clip_of(o,row_of(seq),1):0;}

/* ---- music ---------------------------------------------------------------------------------------------------- */
static const u16 masks[10]={0xab5,0x5ad,0x6ad,0x5ab,0xad5,0x6b5,0x9ad,0x4a9,0x295,0xfff};
static const char *const sc_names[11]={"Project","Major","Minor","Dorian","Phrygian","Lydian","Mixolyd.","Harm. min","Pent. min","Pent. maj","Chromatic"};
static const char *const note_names[12]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
static const char *const dir_names[5]={"Fwd","Rev","Pend","Rand","Walk"},*const rate_names[4]={"1/32","1/16","1/8","1/4"};
static u32 scale_of(Clip *c,u32 *root){
 u8 rel[7];u32 pr=chord_project_scale(rel)%12u,m=0;for(u32 i=0;i<7;i++)m|=1u<<(rel[i]%12u);if(!(m&1u))m=masks[1];
 (void)c;*root=pr;return m;   /* nav2: the project's scale and root only */
}
static int pitch_of(Clip *c,int d){u32 root,m=scale_of(c,&root),n=0;u8 st[12];for(u32 k=0;k<12;k++)if(m>>k&1u)st[n++]=(u8)k;
 int o=d>=0?d/(int)n:-(((int)n-1-d)/(int)n);int p=48+(int)root+12*o+st[d-o*(int)n];return p<0?0:p>127?127:p;}
static u32 rnd(u32 *s){*s=*s*1664525u+1013904223u;return *s>>8;}
/* per-lane play mode (exp38): 0 Fwd, 1 Rev, 2 Pend (ends not repeated), 3 Rand, 4 Walk (random +-1 stage a step,
   wrapping). Rand / Walk come from the clip seed and the stage index inside the clip, so every pass of the written clip
   is the same (the clip is rewritten only on edits). Walk walks from stage 1 at the clip start; two caches (screen,
   writer) keep it incremental. */
static u32 wslot;
static u32 hash2(u32 a,u32 b);
static u32 period(Clip *c,u32 r){u32 l=c->len[r];return c->mode[r]==2&&l>1?2u*l-2u:l;}
static void walk_reset(Clip *c){u32 k=(u32)(c-M->c);for(u32 s=0;s<2;s++)for(u32 r=0;r<NP;r++){M->wn[k][s][r]=0;M->wp[k][s][r]=0;}}
static u32 stage(Clip *c,u32 r,u32 n){u32 l=c->len[r],p=n%period(c,r),m=c->mode[r];
 if(m==1)return l-1u-p;if(m==2)return p<l?p:2u*l-2u-p;if(m==3)return hash2(c->seed^r*0x27d4eb2du,n)%l;
 if(m==4){n&=0x7fffu;u32 k=(u32)(c-M->c),s=wslot&1u;u16 *wn=&M->wn[k][s][r];u8 *wp=&M->wp[k][s][r];if(n<*wn){*wn=0;*wp=0;}
  while(*wn<n){(*wn)++;*wp=(u8)((*wp+(hash2(c->seed^r*0x165667b1u,*wn)&1u?1u:l-1u))%l);}return *wp%l;}
 return p;}
static u32 gcd(u32 a,u32 b){while(b){u32 t=a%b;a=b;b=t;}return a;}
static u32 cycle(Clip *c){u32 l=1;for(u32 r=0;r<NP;r++){u32 p=period(c,r);l=l/gcd(l,p)*p;if(l>65536u)return 65536u;}return l;}
#define TPS(c) (480u<<(c)->rate)
static u32 clip_steps(Clip *c){
 u32 base=cycle(c)*TPS(c),best=0;if(base>256u*960u)return 256;
 for(u32 k=1;k*base<=256u*960u;k++){u32 t=k*base;if(t%15360u==0)return t/960u;if(!best&&t%960u==0)best=t/960u;}return best?best:256;
}
/* exp42 ("I just want it to be P-Lock 1 and 2"): no preset parameters - a lock lane is unmapped ("P-Lock 1/2")
   until a tap on its row picks the parameter (the melodic lock list of the piano Event encoders 7 / 8, melodic_lock_ui.c:
   synths Level Pan Filter Reso Filter 2 Reso 2 Decay Release Delay Reverb, Multisample all 1..11). Per clip, saved. */
/* exp3n: + the Ladder's Cutoff / Env / Decay (kinds 32..34, step_lock_shared.h; 1.7.1), last in both lists */
static const u8 lk_synth[14]={0,1,3,4,5,30,31,7,9,10,11,32,33,34};
static u32 lk_count(Clip *c){u32 t=c->owner,ty=TYPE(MODEL,&t);return ty==15?15u:ty==18||ty==19?14u:1u;}
static u32 lock_kind(Clip *c,u32 i){u32 p=c->lkp[i&1u],n=lk_count(c);if(!p||p>=n)return 0;return n==15u?(p<12u?p:p+20u):lk_synth[p];}
static u32 kind_count(u32 k){return k==1?1081u:k==2?48001u:k==3||k==4?2001u:k==33?201u:k==34?1000u:1001u;}
static u32 lock_word(u32 k,u32 pct){return k?0x51000000u|k<<16|(kind_count(k)-1u)*pct/100u:0;}
/* conditions (docs/ADDRESS_MAP.md exp?): code 0 Always, 1..99 %, 100..134 A:B, 135 1ST, 136 !1ST, 137 PRE, 138 !PRE; label
   table 081B8F10 (1.6.8; 081B6000 in the 1.6.x sources) in list order (cond_pos, step_lock_shared.h). The note's own probability byte (note +1) holds 0..134 only,
   so the stage prob list stops before 1ST; the ratchet prob takes every code; the slide prob is % only (decided when the
   clip is written: the same stage slides on the same loop pass every time). */
static u32 cpos(u32 c){return !c||c>=139u?99u:c<100?c-1u:c<109?c:c<135?c+4u:c-26u;}
static u32 ccode(u32 li){return li==99u?0:li<99u?li+1u:li<109u?li:li<113u?li+26u:li-4u;}
/* the table holds printf formats ("50%%"): print it as the format */
#ifdef EXT_FW171   /* nav2 (emulator, 7 Dec: Prob encoder crashed in snprintf): the 1.6.8 table address is not translated for 1.7.1 -
   1.7.1 table 081C7B00 (firmware step_lock_ui.c; checked in the image: "1%%", "2%%", ...), written as a sum so make_tree leaves it */
#define COND_LABELS (0x081c0000u+0x7b00u)
#else
#define COND_LABELS 0x081b8f10u
#endif
static const char *clabel(u32 c){return ((const char *const*)COND_LABELS)[cpos(c)];}
static u32 cstep(u32 c,int d,u32 kind){ /* kind 0 stage, 1 ratchet, 2 slide: the next code in list order */
 int li=(int)cpos(c),s=d<0?-1:1;for(int n=d<0?-d:d;n>0;){li+=s;if(li<0||li>138)break;u32 x=ccode((u32)li);if(kind==2?x<100u:kind==0?x<135u:1){c=x;n--;}}return c;}
static u32 hash2(u32 a,u32 b){u32 h=a*0x9e3779b9u^b*0x85ebca6bu;h^=h>>15;h*=0x2c1b3c6du;h^=h>>12;return h;}
/* the note of global stage n (a[6] = native note record), 0 = no note */
/* exp45 Stepper drift (exp41 design): a clip whose full cycle of lane lengths does not fit the Bento's longest clip
   (256 steps) is 256 steps long and drifts: every bar the playhead leaves is written again with what it plays on the next
   pass (stage index = step in the clip + s_off), so the lanes never repeat early. A clip whose cycle fits loops as before.
   An outside edit (checked right before each drift write) stops it as before ("Edited outside"): the 16 bars stay. */
static u32 s_off;
static int drifts(Clip *c){return cycle(c)*TPS(c)>256u*960u;}
static u32 spp(Clip *c){return 256u*960u/TPS(c);}   /* stages per pass */
static int note(Clip *c,u32 n0,u32 end,u32 *a){
 u32 n=n0+s_off,T=TPS(c),tm=n0*T,g=stage(c,P_GATE,n);if(!(c->gon>>g&1u)||tm>=end)return 0;
 u32 pb=stage(c,P_PROB,n),gv=c->gate[g],rt=c->rat[stage(c,P_RAT,n)],rs=stage(c,P_RAT,n);
 int sl=gv==G_SLIDE&&(!c->sprob[pb]||hash2(c->seed,n)%100u<c->sprob[pb]);
 /* exp42 (exp41 on hardware: "extremely short", silent): in a step clip the audio core plays whole steps only (a
    sub-step length ends the note at its start, docs/ADDRESS_MAP.md renderer). A drawn 1/16 note is 960 ticks; the gate
    rounds T x gate to whole 960-tick steps, at least one; Slide = one step more than the stage (legato). */
 u32 len=sl?T+960u:(T*(gv>20u?20u:gv)/20u+480u)/960u*960u;if(len<960u)len=960u;if(tm+len>end)len=end-tm;
 u32 k1=lock_kind(c,0),k2=lock_kind(c,1),w=0;
 {u32 v1=c->lk[0][stage(c,P_L1,n)],v2=c->lk[1][stage(c,P_L2,n)],w1=k1&&v1<=100u?lock_word(k1,v1):0,w2=k2&&k2!=k1&&v2<=100u?lock_word(k2,v2):0;
  if(w1|w2){w=melodic_lock_pack(0,w1,w2);if(w==0xffffffffu)w=0;}}
 if(rt){u32 r=locks_ratchet_word(w,locks_ratchet_pack(rt+1u,c->shape[rs],c->shape[rs]?100u:0u,c->rprob[pb]));if(r!=0xffffffffu)w=r;}
 u32 ps=stage(c,P_PITCH,n);int p=pitch_of(c,c->pitch[ps])+c->chr[ps]+12*c->oct[stage(c,P_OCT,n)];p=p<0?0:p>127?127:p;u32 pr=c->prob[pb];if(pr>134u)pr=0;
 u32 v=c->vel[stage(c,P_VEL,n)];if(v==100u)v=0;   /* exp41: as the piano roll draws it (0 = the renderer's 100) */
 a[0]=1u|pr<<8;a[1]=tm;a[2]=len;a[3]=0;a[4]=(u32)p|v<<16;a[5]=w;return 1;   /* exp41: melodic record - pitch +10, velocity +12, +2 = 0 (exp38..40 put the pitch at +2: a drum-pad note, never shown or played on a synth) */
}

/* exp40 (exp39 on hardware: no notes written, a second Stepper's encoders did nothing; not reproduced in the
   emulator): diagnostics. A few lines for BENTO_DIAG.log, queued on the UI thread, written on the file thread only while
   no clip plays (stp_poll, playground.c poll_all). */
#define F_OPEN NFN(0x081204b4,u32(*)(void*,const char*,u32))
#define F_WRITE NFN(0x08120970,u32(*)(void*,const void*,u32,u32*))
#define F_CLOSE NFN(0x08120ce0,u32(*)(void*))
int pg_playing(void);
static const char *const slog_fmt[9]={"stp: claim r=%d owner=%x row=%d seq=%x\r\n","stp: write put=%d del=%d seq=%x notes=%d\r\n",
 "stp: write failed seq=%x list=%x count=%d row=%d\r\n","stp: summary enc=%d claims=%d writes=%d notes=%d\r\n",
 "stp: view owner=%x row=%d seq=%x track=%d\r\n","stp: no clip owner=%x row=%d seq=%x step=%d\r\n","stp: edited outside owner=%x row=%d seq=%x\r\n","hold: button=%d by code=%x index=%d value=%d\r\n","arr %d %d %d %x\r\n"};   /* exp3v: arranger launch decisions (act 0 keep, 1 launch, 2 stop) */
static struct {u32 id,a,b,c,d;} slog[16];static u32 slog_w,slog_r,s_enc,s_claim,s_write,s_notes,s_sum[4],s_at;
void stp_log(u32 id,u32 a,u32 b,u32 c,u32 d){if(slog_w-slog_r>=16u)return;u32 k=slog_w&15u;slog[k].id=id;slog[k].a=a;slog[k].b=b;slog[k].c=c;slog[k].d=d;__asm__ volatile("dmb":::"memory");slog_w++;}
static void stp_line(u32 id,u32 a,u32 b,u32 c,u32 d){
 char t[80];u32 fil[22],done=0;for(u32 i=0;i<22;i++)fil[i]=0;int n=SNPRINTF(t,sizeof(t),slog_fmt[id],(int)a,(int)b,(int)c,(int)d);
 if(!F_OPEN(fil,"\\BENTO_DIAG.log",0x32u)){F_WRITE(fil,t,(u32)n,&done);F_CLOSE(fil);}
}
/* exp43 (exp42 on hardware: "LAUNCH and MIXER always go back after releasing, also with short taps"): the native
   hold (K16 state 24048CC0 {magic, button 3 LAUNCH / 5 MIXER, used, ..., generation +2C}) returns on release when the
   hold was "used" - an encoder (AB), a pad (AC) or a controller pad action (FE) while held. The emulator keeps a plain
   tap; on the device something counts as use. One line per hold names the first such message (written while stopped). */
void hold_watch(u32 a,const u32 *rec){volatile u32 *k=(volatile u32*)0x24048cc0u;static u32 gen;u32 code=a&0xffffu;
 if(k[0]!=0x354d5442u||(k[1]!=3u&&k[1]!=5u)||(code!=0xabu&&code!=0xacu&&code!=0xfeu)||k[11]==gen)return;
 gen=k[11];stp_log(7,k[1],code,a>>16&0xffffu,rec?rec[4]:0);}
/* file thread */
void stp_poll(void){
 if(pg_playing())return;
 while(slog_r!=slog_w){u32 k=slog_r&15u;stp_line(slog[k].id,slog[k].a,slog[k].b,slog[k].c,slog[k].d);slog_r++;}
 u32 now[4]={s_enc,s_claim,s_write,s_notes};
 if((now[0]!=s_sum[0]||now[1]!=s_sum[1]||now[2]!=s_sum[2]||now[3]!=s_sum[3])&&NOW-s_at>10000u){s_at=NOW;for(u32 i=0;i<4;i++)s_sum[i]=now[i];stp_line(3,now[0],now[1],now[2],now[3]);}
}
/* ---- writer (v7: the Drummer's exp33 order, new notes before old ones) ------------------------------------------- */
static int write_range(Clip *c,u32 seq,u32 s0,u32 s1,int ahead){
 wslot=1;void *nl=notes_of(seq),*root=(void*)W(MODEL,0);if(!nl)return 0;u32 count=W(nl,0x3000);if(count>511)return 0;
 u32 end=clip_steps(c)*960u,e[6],nd=0,na=0,fresh=0;int first=0x7fffffff;
 for(u32 i=0;i<count&&nd<MAXN;i++){if(!N_READ(nl,i,e)||B(e,0)!=1)continue;int tm=(int)e[1];if(ahead>=0&&tm>=ahead&&tm<first)first=tm;
  u32 S=tm<0?0:(u32)(tm+479)/960u;if(S<s0||S>=s1)continue;for(u32 k=0;k<6;k++)M->old[nd*6+k]=e[k];M->used[nd++]=0;}
 u32 T=TPS(c),n0=(s0*960u+T-1u)/T;
 for(u32 n=n0;n*T<s1*960u&&na<MAXN;n++){u32 *a=M->add+na*6;if(!note(c,n,end,a))continue;int tm=(int)a[1],front=ahead>=0&&tm>=ahead&&tm<first;u32 j=MAXN;
  for(u32 k=0;k<nd;k++)if(!M->used[k]&&(int)M->old[k*6+1]==tm){j=k;break;}
  if(j<MAXN){u32 *o=M->old+j*6;M->used[j]=1;if(o[0]==a[0]&&o[2]==a[2]&&o[4]==a[4]&&o[5]==a[5])continue;a[3]=o[3];}
  else if(front)for(u32 k=0;k<nd;k++)if(!M->used[k]&&(u32)((int)M->old[k*6+1]+479)/960u==(u32)(tm+479)/960u){M->used[k]=1;a[3]=M->old[k*6+3];a[1]=M->old[k*6+1];break;}
  fresh+=!a[3];na++;}
 u32 del=0;N_EMPTY(M->tmp2);for(u32 k=0;k<nd;k++)if(!M->used[k]){N_ADD(M->tmp2,M->old+k*6);del++;}
 u32 put=notes_commit(seq,nl,M->add,na,M->tmp,M->tmp2,del,fresh);   /* exp41: shared with the Drummer (clip_claim.c) */
 s_notes=W(nl,0x3000);if(put&&!(c->logged&4u)){c->logged|=4u;stp_log(1,put,del,seq,s_notes);}
 return 1;
}
static u32 csum(u32 seq){return claim_sum(notes_of(seq));}
/* a Stepper value changed: the whole clip is due (one native Undo snapshot when the rewrite starts) */
static void changed(Clip *c){walk_reset(c);c->gen++;c->stamp=NOW;c->ever=1;for(u32 i=0;i<8;i++)c->done[i]=0;
 if(c->on){c->wrote=1;if(!c->due){c->due=1;u32 seq=seq_of(c->owner,c->row);void *nl=notes_of(seq);if(nl&&W(nl,0x3000))SNAPSHOT(MODEL,&seq);}}}
/* exp3m: the Stepper takeover prompt: stq = {0 none / 1 new / 2 shown, the clip's seq, <N> (0 = no such button), clip slot} */
u32 stq[4];char stq_label[16];
const char *stq_text(void){u32 n=stq[2],k=0;char *t=stq_label;if(n>=100u)t[k++]=(char)('0'+n/100u);if(n>=10u)t[k++]=(char)('0'+n/10u%10u);t[k++]=(char)('0'+n%10u);
 const char *x=" steps";while(*x)t[k++]=*x++;t[k]=0;return t;}
/* a = CLAIM_A_CANCEL: the edit goes back (the native Undo of the Seq page, seq_nav_ui.c) and the clip stays the Stepper's;
   CLAIM_A_16 / _32 / _REWRITE (the full cycle <N>): the clip gets that Step Count (model D7, as the writer posts it), the
   edit stays and the Stepper lets the clip go (an ordinary clip now: "Not a Stepper clip") */
void *piano_current_view(void);
/* the Seq page's native Undo (seq_nav_ui.c seq_nav_undo: menu action 1034 with the clip, to the piano view) */
static void undo(void){void *v=piano_current_view();u32 e[5]={0x1034u,W(MODEL,0x144),0,0,0};if(B(MODEL,0x12c)==0x17&&v)NFN(0x0815c304,int(*)(void*,void*))(v,e);}
void stp_answer(int a){
 if(!stq[0]||!M)return;Clip *c=&M->c[stq[3]&15u];u32 q=stq[1];stq[0]=0;
 if(a==CLAIM_A_CANCEL){undo();c->rs=1;c->chk=NOW;return;}
 u32 n=a==CLAIM_A_16?16u:a==CLAIM_A_32?32u:stq[2];if(n){u32 e[5]={EV171(0xd7),q,0x62,n,0};POST(MODEL,e);}
 c->mine=0;c->sum=0;c->edited=0;c->on=0;c->ask=0;
}
static void outside(Clip *c,u32 i,u32 q){
 c->on=0;c->pend=0;s_claim++;stp_log(6,c->owner,c->row,q,0);
 if(B(MODEL,0x12c)==0x17&&W(MODEL,0x144)==q&&!stq[0]){u32 T=cycle(c)*TPS(c),n=T%960u==0?T/960u:0;stq[1]=q;stq[2]=n<=256u&&n!=16u&&n!=32u?n:0;stq[3]=i;stq[0]=1;}
 else c->edited=1;
}
static void writer(void){
 if(!M)return;for(u32 i=0;i<CLIPS;i++){Clip *c=&M->c[i];if(!c->used)continue;
  if(!c->on){   /* exp43: a Stepper clip that is not running (the view was left): an outside edit shows "Edited outside" */
   if(c->rs&&NOW-c->chk>=250u){c->rs=0;c->chk=NOW;u32 q=seq_of(c->owner,c->row);if(q)c->sum=csum(q);continue;}
   if(c->mine&&c->sum&&!c->edited&&!(stq[0]&&stq[3]==i)&&NOW-c->chk>=250u){c->chk=NOW;u32 q=seq_of(c->owner,c->row);if(q&&csum(q)!=c->sum){
     /* exp3m (8 Dec): the first edit of a Stepper clip in its Steps / Seq view asks what to do (stq: msteps.c and
        seqview.c draw it, stp_answer answers); elsewhere (Undo, another page) as before: "Edited outside" */
     outside(c,i,q);}}
   continue;}
  u32 seq=seq_of(c->owner,c->row);if(!seq)seq=relive(c);if(!seq)continue;if(seq!=c->seq){c->seq=seq;for(u32 k=0;k<8;k++)c->done[k]=0;}
  if(!c->due){if(c->wrote){c->wrote=0;c->sum=csum(seq);c->chk=NOW;}
   if(c->on&&!c->leave&&drifts(c)){int pos=pg_playing()?play_pos(c):-1;   /* exp45: drift, one bar behind the playhead */
    if(pos<0)c->pbar=0;else{u32 b=((u32)pos%256u)/16u;
     if(c->pbar&&c->pbar-1u!=b){u32 fb=c->pbar-1u;if(b<fb)c->pass++;
      if(c->sum&&csum(seq)!=c->sum){outside(c,i,seq);continue;}
      s_off=(fb<b?c->pass+1u:c->pass)*spp(c);if(write_range(c,seq,fb*16u,fb*16u+16u,-1)){c->sum=csum(seq);c->chk=NOW;s_write++;}s_off=0;}
     c->pbar=(u8)(b+1u);}}
   if(c->leave){c->leave=0;c->on=0;}
   /* exp43 (exp42 on hardware: "I could add a step in Steps mode and the Stepper pretended nothing happened"): an
      edit made outside the Stepper (Steps / Seq / Undo ...) freezes the clip - the Stepper stops writing, the view says
      "Edited outside" and the next knob turn asks Rewrite / New clip / Cancel (claim_check: mine, sum differs) */
   else if(c->sum&&NOW-c->chk>=250u){c->chk=NOW;if(csum(seq)!=c->sum)outside(c,i,seq);}   /* exp3m: in its Steps / Seq view: the takeover prompt */
   continue;}
  u32 L=clip_steps(c);if(steps_of(seq)!=L&&c->sentl!=(u8)L){c->sentl=(u8)L;u32 e[5]={EV171(0xd7),seq,0x62,L,0};POST(MODEL,e);}   /* exp40: once per length */
  int pos=pg_playing()?play_pos(c):-1;if(pos<0&&NOW-c->stamp<60u)continue;   /* exp40: the play record keeps a step while stopped (hardware, inferred in exp37) */
  u32 p=pos<0?0:((u32)pos+2u)%256u,n=pos<0?64u:16u,s0=256,s1=0;
  for(u32 k=0;k<256&&s1==0;k++){u32 s=(p+k)%256u;if(c->done[s>>5]>>(s&31)&1u)continue;if(pos>=0&&(s==(u32)pos%256u||s==((u32)pos+1u)%256u))continue;
   s0=s;s1=s;while(s1<256&&s1-s0<n&&!(c->done[s1>>5]>>(s1&31)&1u)&&!(pos>=0&&(s1==(u32)pos%256u||s1==((u32)pos+1u)%256u)))s1++;}
  if(s1<=s0){if(pos<0)c->due=0;continue;}
  int ahead=pos<0?-1:(int)(((u32)pos%L+1u)*960u+240u);c->pbar=0;
  s_off=drifts(c)?(pos>=0&&s0<(u32)pos%256u?c->pass+1u:c->pass)*spp(c):0;   /* exp45: drift - the steps behind the playhead play on the next pass */
  int ok=write_range(c,seq,s0,s1,ahead);s_off=0;
  if(ok){for(u32 s=s0;s<s1;s++)c->done[s>>5]|=1u<<(s&31);s_write++;}
  else if(!(c->logged&8u)){c->logged|=8u;void *nl=notes_of(seq);stp_log(2,seq,(u32)nl,nl?W(nl,0x3000):0,c->row);}
  {int all=1;for(u32 k=0;k<8;k++)all&=c->done[k]==~0u;if(all)c->due=0;}
  return;
 }
}
/* the first touch claims the clip (clip_claim.c): 1 = go on now */
static int claim(Clip *c){
 int eu=eu_live(c->owner,c->row);
 if(c->on&&!eu){c->leave=0;return 1;}
 s_claim++;u32 seq=seq_of(c->owner,c->row);if(!seq)seq=relive(c);
 if(!seq){if(!(c->logged&2u)){c->logged|=2u;stp_log(5,c->owner,c->row,bview?W((void*)bview,0x11cd00):0,0);}return 0;}
 void *nl=notes_of(seq);u32 n=nl?W(nl,0x3000):0,now=n?csum(seq):0;
 int k=claim_check(n,c->mine,c->sum?c->sum:now,now);
 if(eu)k=CLAIM_TAKE;   /* exp52d (the prompts consistent): Euclid plays this clip */
 if(!(c->logged&1u)||k!=CLAIM_GO){c->logged|=1u;stp_log(0,(u32)k,c->owner,c->row,seq);}
 if(k!=CLAIM_GO){c->ask=(u8)k;seen=0;return 0;}
 c->logged&=~4u;   /* the next write logs again */
 c->on=1;c->mine=1;c->ever=1;c->leave=0;c->edited=0;changed(c);return 1;
}

/* ---- drawing (mockup stepper_v14.png) ---------------------------------------------------------------------------- */
#define GREY 0xb6u
#define WHITE 0xf2u
#define DOT 0x76u
#define QL 0x56u
#define AMBER 0xfbu
#define X0 196
#define CW 67
#define Y0 140   /* nav2: one header row - the grid moves up, rows 37 px (mockup stepper_v16_einzeilig.png) */
#define RH 37
#ifndef CF
#define CF 0   /* cell text font: regular, as the Drummer lane numbers */
#endif
#pragma clang section text=".ovl.stp" rodata=".ovl.stp.ro"
#pragma clang attribute push (__attribute__((target("long-calls"))), apply_to=function)   /* exp39: no long-branch thunks in the slot */
#include "claim_ui.h"   /* nav2: in the overlay (exp52d: resident) - room for the 2:8 hook; the prompt is drawn by draw() */
static const ClaimGfx cgfx;
static void box(int x,int top,int w,int h,u32 c){if(w>0&&h>0){int r[4]={x,480-top-h,w,h};FILL(r,c,SURF);}}
NAV_HINTS(box)
static void frame(int x,int top,int w,int h,u32 c){box(x+1,top,w-2,1,c);box(x+1,top+h-1,w-2,1,c);box(x,top+1,1,h-2,c);box(x+w-1,top+1,1,h-2,c);}
static void text(void *ctx,u32 i,int x,int top,int w,const char *s,u32 colour,u32 align,u32 font){
 if(i>=LABELS)return;u8 *l=M->lab[i];if(!W(l,0)){L_CTOR(l);B(l,0x55)=0xff;}if(B(l,0x55)!=font)L_FONT(l,font);
 if(B(l,0x53)!=(u8)colour||B(l,0x51)!=(u8)align||W(l,12)!=(u32)w)B(l,0x5c)=1;
 B(l,0x53)=(u8)colour;B(l,0x54)=0xf1;B(l,0x56)=1;B(l,0x51)=(u8)align;L_TEXT(l,s);
 int h=font==3?18:font==1?24:26,r[4]={x,480-top-h,w,h};W(l,4)=(u32)r[0];W(l,8)=(u32)r[1];W(l,12)=(u32)r[2];W(l,16)=(u32)r[3];L_PAINT(l,ctx,r);
}
/* knob: pitch = a short pointer on the ring (dim when the gate is off); lock = the arc fills with the value */
static void knob(int x,int top,int pitch,u32 v,u32 tc,u32 dim){
 u32 A=32u+v*192u/255u;int rx=0,rn=0;u32 rc=0;
 for(int y=0;y<SPR;y++){rn=0;for(int i=0;i<=SPR;i++){u32 col=0;
   if(i<SPR){u32 s=M->spr[y*SPR+i],ra=s&15u,an=s>>4&255u,r=s>>12;
    if(pitch){u32 d=(an-A)&255u;if(d>128u)d=256u-d;u32 pa=0;if(d<40u&&r>=72u&&r<=196u){u32 q=r*d*25u/1024u;pa=q<22u?(22u-q)*15u/22u:0;}
     if(dim)pa=pa*5u/15u;col=pa>=3u?pa<<4|tc:ra?(ra*6u/15u)<<4|6u:0;}
    else{int sw=(int)an-32;col=!ra?0:sw>=0&&(u32)sw<=v*192u/255u?ra<<4|tc:(ra*6u/15u)<<4|6u;}}
   if(rn&&col!=rc){if(rc)box(x+rx,top+y,rn,1,rc);rn=0;}
   if(!rn){rx=i;rc=col;}rn++;}}
}
static void dot(int cx,int cy){box(cx-2,cy-1,4,2,DOT);box(cx-1,cy-2,2,4,DOT);}
static void die(int x,int top){frame(x,top,16,16,GREY);box(x+4,top+4,3,3,GREY);box(x+9,top+9,3,3,GREY);}
static void note_name(char *t,int p){SNPRINTF(t,8,"%s%d",note_names[p%12],p/12-1);}
static int tr_off(Clip *c){return tr_get(c->owner,0)?tr_get(c->owner,2):0;}
static int shown_pitch(Clip *c,u32 i){int d=c->pitch[i],o=tr_off(c);int p=(tr_get(c->owner,1)?pitch_of(c,d+o):pitch_of(c,d)+o)+c->chr[i];return p<0?0:p>127?127:p;}
static const char *const p_names[NP]={"Pitch","Velocity","Prob","Octave","Gate","Ratchet",0,0};
static const char *const lk_names[12]={"Lock 1","Level","Pitch","Pan","Filter","Reso","Attack","Decay","Sustain","Release","Delay","Reverb"};
static const char *pname(Clip *c,u32 r){if(r<P_L1)return p_names[r];u32 k=lock_kind(c,r-P_L1);return k==30?"Filter 2":k==31?"Reso 2":k==32?"Ldr Cut":k==33?"Ldr Env":k==34?"Ldr Dec":k&&k<12?lk_names[k]:r==P_L2?"P-Lock 2":"P-Lock 1";}
static const char *const shapes[3]={"Flat","Fade","Swell"};
/* the value text of parameter r of stage i (header) */
static void vtext(Clip *c,u32 r,u32 i,char *t){
 switch(r){
  case P_PITCH:note_name(t,shown_pitch(c,i));return;
  case P_VEL:SNPRINTF(t,8,"%d",(int)c->vel[i]);return;
  case P_PROB:{u32 v=V.pmode==1?c->rprob[i]:V.pmode==2?c->sprob[i]:c->prob[i];if(!v){SNPRINTF(t,8,"100%%");return;}SNPRINTF(t,8,clabel(v));return;}
  case P_OCT:if(c->oct[i])SNPRINTF(t,8,"%+d",(int)c->oct[i]);else{t[0]='0';t[1]=0;}return;
  case P_GATE:if(!(c->gon>>i&1u))SNPRINTF(t,8,"Off");else if(c->gate[i]==G_SLIDE)SNPRINTF(t,8,"Slide");else SNPRINTF(t,8,"%d%%",(int)c->gate[i]*5);return;
  case P_RAT:if(V.rmode)SNPRINTF(t,8,"%s",shapes[c->shape[i]%3u]);else if(c->rat[i])SNPRINTF(t,8,"%dx",(int)c->rat[i]+1);else SNPRINTF(t,8,"Off");return;
  default:if(lock_kind(c,r-P_L1)&&c->lk[r-P_L1][i]<=100u)SNPRINTF(t,8,"%d%%",(int)c->lk[r-P_L1][i]);else SNPRINTF(t,8,lock_kind(c,r-P_L1)?"Off":"-");
 }
}
static void marks(int cx,int y,u32 n,u32 act){for(u32 j=0;j<n;j++){int x=cx-(int)(n-1u)*9/2+(int)j*9;box(x-2,y,4,4,j==act?WHITE:GREY);}}
static void ring(int cx,int y){box(cx-2,y,4,1,GREY);box(cx-2,y+5,4,1,GREY);box(cx-3,y+1,1,4,GREY);box(cx+2,y+1,1,4,GREY);}
/* gate cell (mockup v14): dot at the default 75 %, otherwise "50%"; Slide = a short slanted track-colour line */
static void gate_cell(void *ctx,u32 li,int cx,int cy,u32 v,u32 tc,char *t){
 if(v==G_SLIDE){for(int j=0;j<36;j+=2)box(cx-18+j,cy+6-j*14/36,2,3,0xf0u|tc);return;}
 if(v==G_DEF){dot(cx,cy);return;}SNPRINTF(t,8,"%d%%",(int)v*5);text(ctx,li,cx-32,cy-13,64,t,0xf0u|tc,2,CF);
}
/* ratchet cell (mockup v14): dot when off, otherwise N short vertical track-colour ticks */
static void ratchet_cell(int cx,int cy,u32 v,u32 tc){if(!v){dot(cx,cy);return;}u32 n=v+1u;for(u32 j=0;j<n;j++)box(cx-(int)(n-1u)*7/2+(int)j*7-1,cy-8,3,17,0xf0u|tc);}
static void draw(void *ctx,Clip *c){
 if(!M->sprok){sprite();M->sprok=1;}
 wslot=0;u32 own=c->on||c->mine;   /* exp40: playheads only while the clip is Stepper's (an empty clip never looks as if it played) */
 u32 tc=COLOUR((u32)track_index(c->owner))&15u;char *t=M->t;int pos=play_pos(c);u32 n=pos<0?0:(u32)pos*960u/TPS(c),hs=V.cur&15u;
 box(0,0,1280,428,0xf1u);
 /* nav2 header: ONE row - the 8 values of the cursor stage; SEQ held: the 8 lane lengths and directions (a tap on an entry =
    that lane's next direction, turning its encoder = its length) */
 for(u32 k=0;k<8;k++){int x=160*(int)k,top=7;
  if(V.seqh){text(ctx,k,x,top,160,pname(c,k),GREY,2,0);SNPRINTF(t,16,"%d %s",(int)c->len[k],dir_names[c->mode[k]%5u]);text(ctx,16+k,x,top+25,160,t,WHITE,2,0);continue;}
  text(ctx,k,x,top,160,k==P_PROB&&V.pmode?(V.pmode==1?"Rat. Prob":"Slide Prob"):k==P_RAT&&V.rmode?"Shape":pname(c,k),GREY,2,0);   /* exp46: the title follows the tap variant */vtext(c,k,hs,t);text(ctx,16+k,x,top+25,160,t,WHITE,2,0);
  if(k==P_PROB)marks(x+80,top+48,3,V.pmode);if(k==P_RAT)marks(x+80,top+48,2,V.rmode);if(k>=P_L1)ring(x+80,top+47);}
 box(0,6,1280,1,WHITE);box(0,68,1280,1,WHITE);
 /* status line: "< Stage 6 >" (Left / Right move the cursor), the play settings, the transpose hint */
 if(V.seqh)text(ctx,32,12,80,160,"Lanes",WHITE,0,0);
 else{nav_tri(12,85,2,GREY);SNPRINTF(t,16,"Stage %d",(int)hs+1);text(ctx,32,26,80,110,t,WHITE,0,0);nav_tri(136,85,3,GREY);}
 {u32 root,m=scale_of(c,&root),s=0,md=c->mode[0];for(u32 i=0;i<10;i++)if(masks[i]==m)s=i+1u;for(u32 r=1;r<NP;r++)if(c->mode[r]!=md)md=9;
  /* exp43: a label holds 31 bytes - the two-part hints are two labels (exp42 showed "Not a Stepper clip . turn a kn") */
  const char *h1=0,*h2=0;if(c->edited&&!c->on){h1="Edited outside \xc2\xb7";h2="turn a knob to resume";}else if(!own){h1="Not a Stepper clip \xc2\xb7";h2="turn a knob to start";}
  if(h1){text(ctx,33,400,80,296,h1,WHITE,3,0);text(ctx,105,704,80,296,h2,WHITE,0,0);}
  else{SNPRINTF(t,48,"%s \xc2\xb7 %s \xc2\xb7 %s %s",md<5?dir_names[md]:"Mixed",rate_names[c->rate],note_names[root],s?sc_names[s]:"scale");text(ctx,33,400,80,600,t,GREY,2,0);}}
 if(tr_get(c->owner,0)){u8 *b=(u8*)tr_block(0);int o=tr_get(c->owner,2),h=b&&(W(b,108)|W(b,112)|W(b,116)|W(b,120));char nn[8];note_name(nn,b?B(b,56)+(tr_get(c->owner,1)?0:o):48);
  if(h||o)SNPRINTF(t,32,"%s: %s %+d",h?"Hold":"Transpose",nn,o);else SNPRINTF(t,32,"Transpose: %s",nn);text(ctx,34,900,80,368,t,AMBER,3,0);}
 if(c->ask){claim_draw(ctx,c->ask,"Stepper",&cgfx);return;}   /* the prompt (claim_draw) takes the grid area. exp3m (hardware exp3l2: "Edited outside", a knob turn, then an empty grid): this return skipped the claim_draw at the end - the prompt was never drawn */
 /* grid */
 for(int q=1;q<4;q++)box(X0+q*4*CW,Y0-18,1,8*RH,QL);
 u32 li=51,VC=0xf0u|tc;
 for(u32 r=0;r<NP;r++){int cy=Y0+(int)r*RH;u32 L=c->len[r],on=r<P_L1||lock_kind(c,r-P_L1);
  text(ctx,35+r,12,cy-13,160,r==P_PROB&&V.pmode?(V.pmode==1?"Rat. Prob":"Slide Prob"):r==P_RAT&&V.rmode?"Shape":pname(c,r),on?WHITE:0x66u,0,0);   /* exp49 (colour mockup 3 Dec): values in the track colour, playhead white; exp49b: the lane names white */SNPRINTF(t,8,"%d",(int)L);text(ctx,43+r,96,cy-13,58,t,GREY,3,0);
  die(164,cy-8);   /* nav2: the lane's die (a tap rolls this lane only) */
  u32 ph=pos<0?99u:stage(c,r,n);
  for(u32 i=0;i<L;i++){int cx=X0+(int)i*CW+CW/2;char *ct=M->ct[(li-51)%80u];
   switch(r){
    case P_PITCH:note_name(ct,shown_pitch(c,i));text(ctx,li++,cx-32,cy-13,64,ct,c->gon>>i&1u?VC:0x66u,2,CF);break;   /* exp46: the note name (gate off = dim) instead of the knob */
    case P_VEL:if(c->vel[i]==100u)dot(cx,cy);else{SNPRINTF(ct,8,"%d",(int)c->vel[i]);text(ctx,li,cx-32,cy-13,64,ct,VC,2,CF);}li++;break;   /* exp46: the value, 100 = dot */
    case P_PROB:{u32 v=V.pmode==1?c->rprob[i]:V.pmode==2?c->sprob[i]:c->prob[i];if(!v)dot(cx,cy);else{SNPRINTF(ct,8,clabel(v));text(ctx,li,cx-32,cy-13,64,ct,VC,2,CF);}li++;break;}
    case P_OCT:if(!c->oct[i])dot(cx,cy);else{SNPRINTF(ct,8,"%+d",(int)c->oct[i]);text(ctx,li,cx-32,cy-13,64,ct,VC,2,CF);}li++;break;
    case P_GATE:if(c->gon>>i&1u)gate_cell(ctx,li,cx,cy,c->gate[i],tc,ct);else text(ctx,li,cx-32,cy-13,64,"Off",0x66u,2,CF);li++;break;
    case P_RAT:ratchet_cell(cx,cy,c->rat[i],tc);break;
    default:{u32 l=c->lk[r-P_L1][i];if(l>100u){dot(cx,cy);break;}u32 v=on?l*255u/100u:0;knob(cx-SPR/2,cy-SPR/2,0,v,on?tc:6u,0);}
   }
   if(i==ph&&own)frame(cx-17,cy-14,34,28,WHITE);}
  if(L<16)box(X0+(int)L*CW-1,cy-12,2,24,VC);}
 if(!V.seqh)frame(X0+(int)hs*CW+2,Y0-20,CW-4,8*RH+2,WHITE);   /* nav2: the cursor stage's column */
 if(c->ask)claim_draw(ctx,c->ask,"Stepper",&cgfx);
}
static void ctext(void *ctx,u32 i,int x,int top,int w,int h,const char *s,u32 col,u32 al){(void)h;text(ctx,99+i,x,top,w,s,col,al,0);}
static void cclear(int top){box(0,top,1280,428-top,0xf1u);}
#pragma clang attribute pop
#pragma clang section text="" rodata=""
static const ClaimGfx cgfx={ctext,frame,cclear};

/* ---- the view ------------------------------------------------------------------------------------------------- */
static void dirty(void){void *v=(void*)bview;if(v)B((u8*)v+0x38,0x4f0)=1;}
/* exp46 (the Prob / Ratchet taps did nothing): the native header bar stays (it takes the header taps and hands them
   to the extension as drum op 17, macro_ui.c), only its 8 cells are hidden - again every frame (native rebuilds show them) */
static void cells(void *v,u32 hide){u8 *bar=(u8*)v+0x55f0;for(u32 i=0;i<8;i++)B(bar+0x38+i*0x468,0x30)=(u8)hide;}
static void show(void *v,int on){
 if(on){if(!v||W(v,0)!=PIANO_VT||B(v,0x125dae)||!mem_ok())return;if(chord_view_visible()){chord_view_set(0);}piano_mode_set(v,0);
  bview=(u32)v;V.cur=V.l2=V.seqh=V.go=0;seen=0;lstep=99;   /* nav2: cursor on stage 1, pads = stages */cells(v,1);dirty();
  {u32 sq=W(v,0x11cd00),o=W(v,0x11cd08);stp_log(4,o,sq?row_of(sq):99u,sq,(u32)track_index(o));}return;}
 if(!bview)return;v=(void*)bview;{Clip *c=cur();if(c){c->ask=0;if(c->on)c->leave=1;}}V.seqh=0;bview=0;
 if(PAGE==0x17&&W(v,0)==PIANO_VT){B((u8*)v+0x55f0,0x30)=0;cells(v,0);B((u8*)v+0x38,0x4f0)=1;PIANO_HEADER(v);}
}
static u32 hash(Clip *c){u32 h=V.cur*7u+V.seqh*131u+V.l2*19u+V.pmode*11u+V.rmode*13u+(u32)play_pos(c)*977u+(u32)tr_get(c->owner,0)*3u+(u32)tr_get(c->owner,2)*17u;
 u8 *b=(u8*)tr_block(0);if(b)h+=W(b,108)|W(b,112);for(u32 i=0;i<sizeof(Clip)/4;i++)h=h*31u+((u32*)c)[i];return h;}
/* footer tab "Stepper": white while the shown clip is Stepper's, grey otherwise (the lit tab = this view: native) */
static void tab_ink(void){
 if(PAGE!=0x17)return;u32 v=W((void*)0x300366e8u,0x2c);if(!v||W((void*)v,0)!=PIANO_VT)return;u32 seq=W((void*)v,0x11cd00);if(!seq)return;
 Clip *c=clip_of(W((void*)v,0x11cd08),row_of(seq),0);u32 mine=c&&(c->mine||c->on);
 for(u32 k=0;k<6;k++)for(u32 t=0;t<2;t++){u8 *wd=(u8*)0x300366e8u+(t?0xa44u:0x564u)+k*0xd0u;if(B(wd,0x30))continue;u8 *l=wd+0x3c;
  const char *d="Stepper";u32 i=0;while(d[i]&&B(l,0x31+i)==(u8)d[i])i++;if(d[i]||B(l,0x31+i))continue;
  if(B(wd,0xac))return;u8 ink=0xf6u;(void)mine;   /* exp52: the same ink as the other footer tabs (native F6), no "owned" grey / white */ if(B(l,0x53)!=ink){B(l,0x53)=ink;B(l,0x5c)=1;}return;}
}
static void frame_tick(void){
 writer();if(M)tab_ink();
 if(!bview)return;
 if(!shown()||chord_view_visible()||piano_custom_view()){show(0,0);return;}
 cells((void*)bview,1);
 Clip *c=cur();if(!c)return;   /* exp46: the bar stays (header taps), its cells are hidden above */
 u32 h=hash(c);if(h!=seen){seen=h;dirty();}
 {wslot=0;int p=(c->on||c->mine)&&pg_playing()?play_pos(c):-1;u32 s=(p<0?99u:stage(c,P_PITCH,(u32)p*960u/TPS(c)))|V.cur<<8|(V.l2^V.seqh)<<16;if(s!=lstep){lstep=s;PAD_FLUSH(PADS);}}   /* nav2: + cursor / pad layer */
}
static void acc_clear(void){for(u32 i=0;i<8;i++){acc8[i]=0;for(u32 j=0;j<17;j++)V.hist[i][j]=0;}}   /* exp42: and the native acceleration history */
static int clampi(int v,int lo,int hi){return v<lo?lo:v>hi?hi:v;}
/* one encoder step d (>0 / <0) on encoder k */
#pragma clang section text=".ovl.stp"
#pragma clang attribute push (__attribute__((target("long-calls"))), apply_to=function)   /* exp39: no long-branch thunks in the slot */
/* nav2: pitch t (semitones) on stage s - the highest scale degree at or below t, + the semitones above it */
static void pset(Clip *c,u32 s,int t){int k=-14;if(t<pitch_of(c,-14))t=pitch_of(c,-14);while(k<28&&pitch_of(c,k+1)<=t)k++;c->pitch[s]=(s8)k;c->chr[s]=(s8)clampi(t-pitch_of(c,k),0,11);}
static void pstep(Clip *c,u32 s,int d){if(CHROMA(c))pset(c,s,pitch_of(c,c->pitch[s])+c->chr[s]+d);else{c->pitch[s]=(s8)clampi(c->pitch[s]+d,-14,28);c->chr[s]=0;}}
static void edit(Clip *c,u32 k,int d){
 if(V.seqh){V.used=1;c->len[k]=(u8)clampi((int)c->len[k]+d,1,16);changed(c);return;}   /* nav2: SEQ held = lane lengths */
 u32 s=V.cur&15u;
 switch(k){
  case P_PITCH:pstep(c,s,d);break;
  case P_VEL:c->vel[s]=(u8)clampi((int)c->vel[s]+d,1,127);break;
  case P_PROB:{u8 *p=V.pmode==1?c->rprob:V.pmode==2?c->sprob:c->prob;p[s]=(u8)cstep(p[s],d,V.pmode);break;}
  case P_OCT:c->oct[s]=(s8)clampi(c->oct[s]+d,-2,2);break;
  case P_GATE:{u16 b=(u16)(1u<<s);int g=(c->gon&b)?(int)c->gate[s]+d:d>0?2:1;   /* nav2: gate on / off only here - below 10 % = Off */
   if(g<2){c->gon&=(u16)~b;c->gate[s]=2;}else{c->gon|=b;c->gate[s]=(u8)clampi(g,2,(int)G_SLIDE);}break;}
  case P_RAT:if(V.rmode)c->shape[s]=(u8)clampi((int)c->shape[s]+d,0,2);else c->rat[s]=(u8)clampi((int)c->rat[s]+d,0,7);break;
  default:{if(!lock_kind(c,k-P_L1))return;u8 *l=&c->lk[k-P_L1][s];int v=*l>100u?(d>0?50+d-1:-1):(int)*l+d;*l=v<0?(u8)LK_OFF:(u8)clampi(v,0,100);}   /* below 0 = Off */
 }
 changed(c);
}
/* exp42 ("not sensitive enough, they should behave as everywhere on the Bento"): the native encoder feel, as the
   Drummer since exp29 - the native acceleration (history 08174454 / factor 08174470, 1..6) and raw units per value as a
   native cell: a list 12800 a step, a number its range in 160000 units (velocity 1..127 1260, lock 0..100 1600, pitch
   in scale degrees 3700 = the native Note cell's share, gate 8000, lengths 10000), Prob 3200 (139 entries). */
static u32 units(u32 k){
 if(V.seqh)return 10000u;
 static const u16 u[NP]={3700,1260,3200,12800,8000,12800,1600,1600};return k==P_RAT&&V.rmode?12800u:u[k];}
#define ACC_PUSH NFN(0x08174454,void(*)(void*,int,u32))
#define ACC_FACTOR NFN(0x08174470,int(*)(void*))
#define ACC_CLOCK W((void*)0x300378f8u,0)
static void moved(void){dirty();PAD_FLUSH(PADS);}
/* nav2 buttons (7 Dec): Left / Right = the cursor stage, Up / Down = its pitch (scale or chromatic, burger); SEQ held =
   the other pad layer + lane lengths, SEQ held + Right / Left = the second layer on / off; a short SEQ press (< 300 ms, nothing
   else done while held) = the next SEQ view (V.go, done by the resident caller after this returns) */
static int hw(u32 code,u32 index,u32 *rec){
 Clip *c=cur();if(!c)return 0;
 if(code==0xab&&index<8){if(c->ask)return 1;
  int d=(int)rec[4];ACC_PUSH(V.hist[index],d,ACC_CLOCK);int f=ACC_FACTOR(V.hist[index]);if(f<1)f=1;if(f>6)f=6;
  int a=(int)acc8[index]+d*f,u=(int)units(index),st=a/u;acc8[index]=(u32)(a-st*u);if(!st)return 1;V.turned=1;
  if(!claim(c)){c->pend=index|(st>0?0x100u:0x200u)|V.seqh<<4;acc8[index]=0;return 1;}
  edit(c,index,st);return 1;}
 if(code!=0xaf&&code!=0xb0)return 0;
 if(index==11){if(code==0xaf){V.seqh=1;V.seq_at=NOW;V.used=0;}else if(V.seqh){V.seqh=0;if(!V.used&&NOW-V.seq_at<500u)V.go=1;}acc_clear();moved();return 1;}
 if(index!=0&&index!=1&&index!=8&&index!=9)return 0;if(code==0xb0)return 1;
 if(V.seqh){V.used=1;if(index==9||index==0)V.l2=index==9;moved();return 1;}
 if(index==0||index==9){V.cur=(u32)clampi((int)V.cur+(index==9?1:-1),0,15);acc_clear();moved();return 1;}
 if(c->ask)return 1;if(!claim(c)){c->pend=P_PITCH|(index==1?0x100u:0x200u);return 1;}
 pstep(c,V.cur&15u,index==1?1:-1);changed(c);PAD_FLUSH(PADS);return 1;
}
/* a pending first change, applied after Overwrite / Rewrite */
static void menu_do(Clip *c,u32 id);static void roll(Clip *c,u32 r);
static void pending(Clip *c){u32 p=c->pend;c->pend=0;if(p>>12)menu_do(c,p>>12);else if(p&0x400u)roll(c,p&15u);else if(p){u32 h=V.seqh;V.seqh=p>>4&1u;edit(c,p&15u,p&0x100u?1:-1);V.seqh=h;}}
#define SELECT_SLOT NFN(0x08138168,int(*)(void*,u32*,u32,u32))   /* select the clip in a slot, make one if it is empty */
/* prompt "New clip": the next empty slot of this track gets a copy of the Stepper settings and is Stepper's at once */
static void new_clip(Clip *c){
 u32 r=16;for(u32 k=1;k<16&&r==16;k++){u32 q=(c->row+k)&15u;if(!seq_of(c->owner,q))r=q;}if(r==16)return;
 u32 owner=c->owner;SELECT_SLOT(MODEL,&owner,r,1);if(!seq_of(owner,r))return;Clip *n=clip_of(owner,r,1);if(!n)return;
 for(u32 i=0;i<sizeof(Clip)/4;i++)((u32*)n)[i]=((u32*)c)[i];n->row=r;n->seq=0;n->on=1;n->mine=1;n->ever=1;n->due=0;n->sum=0;n->ask=0;n->pend=0;n->edited=0;changed(n);
}
static u32 tap_x,tap_y;
static int touch(u32 up,u32 *pt){
 Clip *c=cur();if(!c)return 0;if(!pt)return 1;u32 x=pt[0],y=480u-pt[1];if(!up){tap_x=x;tap_y=y;return 1;}
 int dx=(int)x-(int)tap_x,dy=(int)y-(int)tap_y;if(dx*dx+dy*dy>40*40)return 1;
 if(c->ask){int a=claim_touch(c->ask,x,y);if(a<0)return 1;u32 k=c->ask;c->ask=0;seen=0;
  if(a==CLAIM_A_CANCEL){c->pend=0;return 1;}
  if(a==CLAIM_A_NEW){c->pend=0;new_clip(c);return 1;}
  eu_freeze(c->owner,c->row);c->on=1;c->mine=1;c->ever=1;c->edited=0;(void)k;changed(c);pending(c);return 1;}
 int r=((int)y-Y0+RH/2)/RH;
 if((int)y<Y0-RH/2||r>=NP)return 1;
 if(x>=156u&&x<192u){if(!claim(c)){c->pend=0x400u|(u32)r;return 1;}roll(c,(u32)r);return 1;}   /* nav2: the lane's die */
 if(x>=(u32)X0&&x<(u32)(X0+16*CW)){V.cur=(x-(u32)X0)/(u32)CW;acc_clear();moved();return 1;}   /* nav2 (hardware 7 Dec): a tap on a column = the cursor on that stage */
 if((r==P_L1||r==P_L2)&&x<156u){u8 *p=&c->lkp[r-P_L1];*p=(u8)((*p+1u)%lk_count(c));if(c->on)changed(c);dirty();}   /* exp42: a tap on a lock row's name = its next parameter */
 return 1;
}
/* nav2 pads: first layer = the 16 stages (a press puts the cursor there); second layer (2:8, SEQ held or switched on) = a pitch
   keyboard for the cursor stage - lower row the first 8 notes, upper row the next 8 (scale degrees from the root, or
   semitones with Up/Down: Chrom.); Auto Next moves the cursor on after a key. Gates only with the Gate encoder. */
static u32 kb_pad(u32 p){return p>=8u?p-8u:p+8u;}
static int kb_note(Clip *c,u32 k){return CHROMA(c)?pitch_of(c,0)+(int)k:pitch_of(c,(int)k);}
static int pads(void *e){
 Clip *c=cur();if(!c)return 0;u32 code=H(e,0),p=W(e,8);if((code!=EV171(0xb0)&&code!=EV171(0xb1))||p>15)return 0;
 if(code!=EV171(0xb0))return 1;if(V.seqh)V.used=1;
 if(!(V.l2^V.seqh)){V.cur=p;acc_clear();moved();return 1;}
 if(c->ask||!claim(c))return 1;u32 s=V.cur&15u;pset(c,s,kb_note(c,kb_pad(p)));changed(c);
 if(ADV(c))V.cur=(s+1u)%c->len[P_PITCH];moved();return 1;
}
static int lights(u8 *pads_){
 Clip *c=cur();if(!c)return 0;int t=track_index(c->owner);if(t<0)return 0;u32 br=PAD_BRIGHT((u32)t),dm=PAD_DIM((u32)t),L=c->len[P_PITCH],ls=lstep&255u;
 /* exp42: the native step view's pad record (kit_seq_ui.c kit_seq_lights): +0 the pad, +4 held, +8 playhead, flags
    +12 held / +13 playhead; the native flush picks +4, else +8, else +0. Stages: gate on = the track's dim colour, off = dark,
    beyond the Pitch lane = off, the cursor stage bright, the stage Pitch plays the playhead accent. Keys: the cursor stage's
    note bright, the root notes dim. */
 u32 root;scale_of(c,&root);int cp=pitch_of(c,c->pitch[V.cur&15u])+c->chr[V.cur&15u];
 for(u32 p=0;p<16;p++){u8 *r=pads_+p*16;W(r,12)=0;
  if(V.l2^V.seqh){int nt=kb_note(c,kb_pad(p));u32 v=nt==cp?br:(u32)(nt-(int)root+120)%12u==0?dm:0;W(r,0)=v;W(r,4)=br;W(r,8)=v;continue;}
  u32 on=p<L&&(c->gon>>p&1u);W(r,0)=on?dm:0;W(r,4)=p<L?br:0;W(r,8)=p<L?(on?br:dm):0;
  if(p==V.cur)B(r,12)=1;if(p==ls&&p<L)B(r,13)=1;}return 1;
}
#define ID_VIEW 0x1090u
#define ID_PADS 0x1091u
#define ID_B0 0x1092u
static const char *const onoff[2]={"Off","On"},*const ud[2]={"Scale","Chrom."};
/* nav2 burger (7 Dec): Dir, Rate (1/16 <> 1/8), Up/Down: Scale / Chrom., Auto Next, Clear, Undo (Scale / Root: the project;
   Latch, Randomize and the Pads mode are gone - transpose is on Perform, a die per lane rolls that lane) */
static void menu(u8 *m){
 Clip *c=cur();if(!c)return;u32 md=c->mode[0];for(u32 r=1;r<NP;r++)if(c->mode[r]!=md)md=9;u32 r8=c->rate==2;
 for(u32 i=0;i<9;i++){u8 *cl=m+4+i*20;for(u32 j=0;j<5;j++)W(cl,j*4)=0;if(i>5)continue;
  if(i==5){W(cl,0)=0x1034u;W(cl,4)=(u32)"Undo";W(cl,16)=1;continue;}
  char *s=M->cell[i];
  if(i==0)SNPRINTF(s,26,"Dir: %s > %s",md<5?dir_names[md]:"Mix",dir_names[md<5?(md+1u)%5u:0]);
  else if(i==1)SNPRINTF(s,26,"Rate: %s > %s",rate_names[r8?2:1],rate_names[r8?1:2]);
  /* exp3r (burger audit: "Up/Down: Scale > Chrom." / "Auto Next: Off > On" were cut in their cells): the current state, a tap switches */
  else if(i==2)SNPRINTF(s,26,"Up/Dn: %s",ud[CHROMA(c)]);
  else if(i==3)SNPRINTF(s,26,"Auto Next: %s",onoff[ADV(c)]);
  else s=(char*)"Clear";
  W(cl,0)=ID_B0+i;W(cl,4)=(u32)s;W(cl,16)=1;}
 B(m,0xcc)=6;
}
/* the lane's die: new random values for lane r only */
static void roll(Clip *c,u32 r){
 u32 s=c->seed=c->seed*69069u+NOW;
 for(u32 k=0;k<16;k++)switch(r){
  case P_PITCH:c->pitch[k]=(s8)((int)(rnd(&s)%13u)-3);c->chr[k]=0;break;
  case P_VEL:c->vel[k]=(u8)(60u+rnd(&s)%68u);break;
  case P_PROB:c->prob[k]=rnd(&s)%3u?0:(u8)(25u+rnd(&s)%71u);break;
  case P_OCT:c->oct[k]=rnd(&s)%4u?0:(s8)(rnd(&s)&1u?1:-1);break;
  case P_GATE:c->gate[k]=(u8)(4u+rnd(&s)%17u);if(rnd(&s)%4u)c->gon|=(u16)(1u<<k);else c->gon&=(u16)~(1u<<k);break;
  case P_RAT:c->rat[k]=rnd(&s)%5u?0:(u8)(1u+rnd(&s)%3u);break;
  default:c->lk[r-P_L1][k]=(u8)(rnd(&s)%101u);
 }
 if(r==P_GATE&&!c->gon)c->gon=1;changed(c);dirty();
}
static void menu_do(Clip *c,u32 id){
 u32 i=id-ID_B0;
 if(i==2){c->scale=CHROMA(c)?0:12u;seen=0;return;}   /* settings only: no rewrite */
 if(i==3){c->root=ADV(c)?0:13u;seen=0;return;}
 if(!claim(c)){c->pend=id<<12;return;}
 if(i==0){u32 md=c->mode[0],x=0;for(u32 r=1;r<NP;r++)if(c->mode[r]!=md)md=9;x=md<5?(md+1u)%5u:0;for(u32 r=0;r<NP;r++)c->mode[r]=(u8)x;}else if(i==1)c->rate=c->rate==2?1:2;
 else if(i==4)defaults(c);
 changed(c);
}
/* header tap (drum op 17): SEQ held = that lane's next direction; else Prob / Ratchet cycle their variants (exp46) */
static int hdr_tap(u32 i){
 Clip *c=cur();if(!c||i>=NP)return 1;
 if(V.seqh){V.used=1;if(!claim(c))return 1;c->mode[i]=(u8)((c->mode[i]+1u)%5u);changed(c);dirty();return 1;}
 if(i==P_PROB){V.pmode=(V.pmode+1u)%3u;dirty();}if(i==P_RAT){V.rmode^=1u;dirty();}
 if(i>=P_L1){u8 *p=&c->lkp[i-P_L1];*p=(u8)((*p+1u)%lk_count(c));if(c->on)changed(c);dirty();}   /* nav2 (hardware 7 Dec): tap-to-map in the header, as the tap on the row name */
 return 1;
}
static int event(void *v,void *e){
 u32 code=H(e,0);
 if(!shown()||(u32)v!=bview)return 0;Clip *c=cur();
 if(code==ID_PADS){V.l2^=1u;moved();return 1;}   /* nav2: the footer button = the second pad layer on / off (as SEQ + Right / Left) */
 if(code>=ID_B0&&code<ID_B0+5u){if(c)menu_do(c,code);dirty();return 1;}
 if(code==EV171(0x49)||code==EV171(0x4a)||code==EV171(0x4b)||code==0x1060||code==0x1061)show(0,0);
 return 0;
}
#pragma clang attribute pop
#pragma clang section text=""
static const u16 f_ids[5]={EV171(0x49),EV171(0x4a),0x1060,0x1061,ID_VIEW};
static const char *const f_names[5]={"Steps","Seq","Chord","Euclid","Stepper"};
static int footer(void *out,u32 v,u32 sel){
 u32 ch=0,b=v==9&&shown();for(u32 i=0;i<5;i++)ch|=(u32)header_fixed_tab(out,i,f_ids[i],f_names[i],v==i+2u+(i>1)||(i==1&&v==4)||(i==4&&v==9));
 return 2|(int)(ch|(u32)header_fixed_action(out,5,b?ID_PADS:0x1051u,b?(V.l2?"Stages":"Keys"):"Select",!b&&sel));
}
int berlin_ui(u32 op,u32 a,u32 b,u32 c,u32 d){
 (void)d;
 if(op>=20){if((op!=30&&!ovl_have(OVL_STP))||!mem_ok())return 0;   /* exp39: no overlay = no Stepper (stock footer) */
  switch(op){
   case 20:return footer((void*)a,b,c);
   case 21:return shown()&&a==bview;
   case 22:if(b)show((void*)a,1);else if(a==bview)show(0,0);return 0;
   case 23:return 1;
   case 24:{int n2_lights(u8*);if(n2_lights((u8*)a))return 1;}return shown()&&STP&&lights((u8*)a);   /* exp3m: a gated nav2 level's LEDs first */
   case 25:return shown();
   case 26:return shown()&&a==bview&&STP&&pads((void*)b);
   case 27:case 28:return shown()&&a==bview+0x38u&&STP&&touch(op==28,(u32*)b);
   case 29:return shown()&&a==bview+0x38u;
   case 30:{Clip *k=cur();if(!a)return (int)k;if(a==1)return (int)&V;
    if(a==11){for(u32 i=0;i<8;i++)for(u32 j=0;j<17;j++)V.hist[i][j]=0;return 1;}   /* tests: a slow turn next (native factor 1) */
    if(a==10){extern u32 ovl_cur,ovl_state;return (int)(ovl_cur|ovl_state<<8);}   /* tests: the slot's overlay | the file state << 8 */
    if(!k)return 0;
    if(a==7){int r=claim(k);return r;}            /* tests: the first touch (claim) */
    if(a==9){wslot=1;return (int)stage(k,b&7u,b>>3);}   /* tests: lane b&7's stage at stage index b>>3 */
    return a==2?(int)clip_steps(k):a==3?(int)cycle(k):a==6?(int)M->cell:a==8?(int)k->ask:(int)lock_kind(k,a-4u);}
  }
  return 0;}
 if(op==2&&H((void*)b,0)==ID_VIEW&&ovl_have(OVL_STP)&&mem_ok()){show((void*)a,1);return 1;}
 if(!shown()||a!=bview)return 0;
 switch(op){
  case 0:case 1:return 1;
  case 2:return STP&&event((void*)a,(void*)b);
  case 5:{Clip *k=cur();if(!k||!b||!W((void*)b,4)||!STP)return 0;SURF=(void*)W((void*)b,4);draw((void*)b,k);return 1;}
  case 8:if(STP)menu((u8*)b);return 1;
 }
 return 0;
}
/* persistence (track params): bento_stp_rR_K, K = 0..51 (51 = the lane modes), + bento_stp_rR_cs */
#define NW 52
static void attr(void *params,const char *n,u32 v){void *a=X_ATTR(params,n);if(a)X_SET(a,v);}
static int rd(void *params,const char *n,u32 *v){void *a=params?X_FIND(params,n):0;return a&&!X_GET(a,v);}
static void pack(Clip *c,u32 *w){
 w[0]=1u<<31|c->mine|c->rate<<3|c->scale<<5|c->root<<9|(c->seed&0xffffu)<<16;w[1]=0;for(u32 r=0;r<NP;r++)w[1]|=(u32)(c->len[r]-1u)<<4*r;w[2]=c->gon;
 for(u32 i=0;i<16;i++){u32 *s=w+3+3*i;s[0]=(u8)c->pitch[i]|(u32)c->vel[i]<<8|(u32)c->prob[i]<<16|(u32)c->rprob[i]<<24;
  s[1]=c->sprob[i]|(u32)(u8)c->oct[i]<<8|(u32)c->gate[i]<<16|(u32)(c->rat[i]|c->shape[i]<<4)<<24; s[2]=c->lk[0][i]|(u32)c->lk[1][i]<<8|(u32)(u8)c->chr[i]<<16;}
 w[51]=(u32)(c->lkp[0]&15u)<<24|(u32)(c->lkp[1]&15u)<<28;for(u32 r=0;r<NP;r++)w[51]|=(u32)c->mode[r]<<3*r;
}
static void unpack(Clip *c,const u32 *w){
 c->mine=w[0]&1u;c->lkp[0]=(u8)(w[51]>>24&15u);c->lkp[1]=(u8)(w[51]>>28);for(u32 r=0;r<NP;r++)c->mode[r]=(u8)((w[51]>>3*r&7u)%5u);c->rate=w[0]>>3&3u;c->scale=(w[0]>>5&15u)==12u?12u:0;c->root=(w[0]>>9&15u)==13u?13u:0;c->seed=w[0]>>16|1u;
 for(u32 r=0;r<NP;r++)c->len[r]=(u8)((w[1]>>4*r&15u)+1u);c->gon=(u16)w[2];
 for(u32 i=0;i<16;i++){const u32 *s=w+3+3*i;c->pitch[i]=(s8)clampi((s8)(s[0]&255u),-14,28);c->vel[i]=(u8)clampi((int)(s[0]>>8&255u),1,127);
  c->prob[i]=(u8)(s[0]>>16&255u);if(c->prob[i]>134u)c->prob[i]=0;c->rprob[i]=(u8)(s[0]>>24);if(c->rprob[i]>138u)c->rprob[i]=0;
  c->sprob[i]=(u8)(s[1]&255u);if(c->sprob[i]>99u)c->sprob[i]=0;c->oct[i]=(s8)clampi((s8)(s[1]>>8&255u),-2,2);c->gate[i]=(u8)clampi((int)(s[1]>>16&255u),2,(int)G_SLIDE);
  c->rat[i]=(u8)(s[1]>>24&7u);c->shape[i]=(u8)((s[1]>>28)%3u);for(u32 q=0;q<2;q++){u32 l=s[2]>>8*q&255u;c->lk[q][i]=(u8)(l>100u?LK_OFF:l);}c->chr[i]=(s8)clampi((s8)(s[2]>>16&255u),0,11);}
}
static void save(void *object,void *params){
 if(!object||!params||!M)return;u32 h=ui_key(W(object,0x10));char n[24];u32 w[NW];
 for(u32 i=0;i<CLIPS;i++){Clip *c=&M->c[i];if(!c->used||c->owner!=h||!c->ever||c->row>15)continue;pack(c,w);
  for(u32 k=0;k<NW;k++){SNPRINTF(n,sizeof(n),"bento_stp_r%d_%d",(int)c->row,(int)k);attr(params,n,w[k]);}
  if(c->mine){SNPRINTF(n,sizeof(n),"bento_stp_r%d_cs",(int)c->row);attr(params,n,c->sum);}}
}
static void load(void *node,void *object){
 if(!node||!object||!W(object,0x10)||!mem_ok())return;u32 h=W(object,0x10);void *params=X_CHILD(node,"params");if(!params)return;char n[24];u32 w[NW];
 for(u32 r=0;r<16;r++){u32 ok=1;for(u32 k=0;k<NW&&ok;k++){SNPRINTF(n,sizeof(n),"bento_stp_r%d_%d",(int)r,(int)k);ok=(u32)rd(params,n,&w[k]);}
  if(!ok||!(w[0]>>31))continue;Clip *c=clip_of(h,r,1);if(!c)continue;unpack(c,w);walk_reset(c);c->ever=1;c->on=0;
  u32 cs=0;SNPRINTF(n,sizeof(n),"bento_stp_r%d_cs",(int)r);c->sum=c->mine&&rd(params,n,&cs)?cs:0;}
}
int berlin_drum(u32 op,u32 a,u32 b){
 if(op==1){if(M){u32 mq_t(void);void mq_add(u32,u32);u32 t0=mq_t();frame_tick();mq_add(2,t0);}return 0;}   /* exp3o: timed (mprof.c Q_STP) */
 if(op==4){if(!shown())return 0;if((a&0xffffu)==0xab)s_enc++;int r=STP&&hw(a&0xffffu,a>>16,(u32*)b);
  if(V.go){V.go=0;u32 e[5]={0x1082u,0,0,0,0};nav_event(e);}return r;}   /* nav2: a short SEQ press = the next SEQ view (after Stepper: Steps, as workflow_ui.c nav_seq_button; 1082 = nav_show(V_STEPS)), outside the overlay */
 if(op==17&&shown())return STP&&hdr_tap((a-(u32)bview-0x55f0u-0x38u)/0x468u);   /* exp46 / nav2: header taps (hdr_tap) */
 if(op==6)save((void*)a,(void*)b);
 if(op==7)load((void*)a,(void*)b);
 if(op==11&&M)for(u32 i=0;i<CLIPS;i++)if(M->c[i].used&&M->c[i].owner==a){M->c[i].owner=b;M->c[i].seq=0;}
 return 0;
}
#pragma clang attribute pop

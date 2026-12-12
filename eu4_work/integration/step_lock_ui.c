#include "native_ids.h" /* 1.6.8 port: NKEY/NUI */
/* BENTO_MOD L7: two native spare Event encoders, lossless note-owned locks. */
#include "step_lock_shared.h"
#include "seq_bank.h"
#include "../../chord_work/device.h"
#include "header_actions.h"
#include "kick_knobs.h"
#include "drum_models.h"
#include "kit_seq.h"
#include "ratchet_ui.h"
#include "ui_native.h"
#define RTS __attribute__((section(".text.bank1f")))
static void protect_release(void*);static int matches(void*,u32*);void locks_rt_edit(void*,u32,int);void locks_held_cells(void*,void*,u32*);u32 locks_ratchet_get(u32);
int piano_eu_toolbar(void*,void*);int mod_toolbar(void*,void*);
#define MODEL ((void*)0x30024b00u)
#define PICKER NKEY(0x1dau)
#define PICKER2 NKEY(0x1e4u)
static u32 picker(u32 i){return i?PICKER2:PICKER;}
#define MAGIC 0x47555042u
typedef struct {u32 seq,drum,kind,kind2;} Target;
typedef struct {u32 magic,view,seq,drum,kind,macro_fault,pick,choosing,error,next,selection,kind2,pick2,choosing2;Target targets[64];u32 pool,pool_count,select_mode,selected[8],swallowed;void *chord_state,*melodic_state;u32 auto_eu;void *lane_state,*perf_state,*mod_state;} UI; /* auto_eu: bits 0/1 Euclid view; R6.14 bit 8 ratchet page, bits 9/10 swallowed arrow presses */
/* exp30 (26 Nov) held step: bits 8/9 of auto_eu = what the Prob cell turns (0 step, 1 ratchet, 2 lock condition),
   bit 10 = the Ratchet cell turns Shape (else Count). Back to Step Prob / Count when no step is held or selected.
   (Bits 8..10 were the R6.14 ratchet page and its swallowed arrow presses; that page is gone.) */
#define HS_PROB ((U->auto_eu>>8)&3u)
#define HS_SHAPE ((U->auto_eu>>10)&1u)
#define U ((volatile UI*)0x24048000u)
_Static_assert(sizeof(UI)<=0x480,"Lock UI overlaps choice table");
#define BANK1 __attribute__((section(".text.bank1a")))
#define LOCK_COND_KEY NKEY(0x198u)
#define LOCK_READ_KEY NKEY(0x199u)
const char select_label[] __attribute__((used,retain))="Select";
static const char select_on[]="Select";   /* exp46: no "ON", the lit button says it */
int steps_selected(void *v);
static const char cond_title[]="Lock condition",read_title[]="Lock Prob"; /* exp30: the readout key is the Prob cell's Lock Prob */
static u32 conditional(u32,u32);
int seq_selection_active(void*);
static const char *const native_choices[]={"Remove lock","Level","Pitch","Pan","Filter","Resonance","Attack","Decay","Sustain","Release","Delay Send","Reverb Send"};
static const char *const titles[]={"Lock target","Lock Level","Lock Pitch","Lock Pan","Lock Filter","Lock Resonance","Lock Attack","Lock Decay","Lock Sustain","Lock Release","Lock Delay Send","Lock Reverb Send"};
static const char *const titles2[]={"Lock 2 target","Lock 2 Level","Lock 2 Pitch","Lock 2 Pan","Lock 2 Filter","Lock 2 Resonance","Lock 2 Attack","Lock 2 Decay","Lock 2 Sustain","Lock 2 Release","Lock 2 Delay Send","Lock 2 Reverb Send"};
#define CHOICES ((const char**)0x24048480u)
/* CH12: Tom locks use the Kick kinds 12..18, Clap the Snare kinds 20..24. */
static const char *const tom_names[]={"Tom Tune","Tom Decay","Tom Tone","Tom Impact","Tom Sweep","Tom Sweep Dec","Tom Dirt"};
static const char *const clap_names[]={"Clap Tune","Clap Decay","Clap Tone","Clap Impact","Clap Spread"};
static u32 family(u32 m){return drum_family(m);}
static const char *const synth_names[]={"Kick Tune","Kick Decay","Kick Tone","Kick Impact","Kick Sweep","Kick Sweep Dec","Kick Punch","Kick Click","Snare Tune","Snare Decay","Snare Tone","Snare Impact","Snare Snappy","HiHat Tune","HiHat Decay","HiHat Tone","HiHat Impact","HiHat Noise"};
static u32 engine(void *v,u32 *values){u32 m=NFN(0x081bb080,u32(*)(u32,u32,u32*))(W(v,0x113e8),W(v,0x11400),values);return m==11?0:m;}
static u32 first(u32 m){m=family(m);return m==1?12:m==3?20:m==5?25:0;}
static u32 total(u32 m){return m==1?16:m==9||m==15?15:(m==3||m==5||m==7)?13:12;}
static u32 to_kind(u32 v,u32 m){if(!m)return v;return v<6?v:v<8?v+4:first(m)+v-8;}
static int synth_ok(u32 k,u32 m){return m && synth_model(k)==family(m) && k-first(m)+8<total(m);}
static u32 to_pick(u32 k,u32 m){if(!m)return k<12?k:0;return k<6?k:k==10||k==11?k-4:synth_ok(k,m)?k-first(m)+8:0;}
static u32 kind(u32 i){return i?U->kind2:U->kind;}
static void setkind(u32 i,u32 k){if(i)U->kind2=k;else U->kind=k;}
static u32 pick(u32 i){return i?U->pick2:U->pick;}
static void setpick(u32 i,u32 k){if(i)U->pick2=k;else U->pick=k;}
static u32 choosing(u32 i){return i?U->choosing2:U->choosing;}
/* exp16 (lock targets tappable "like the macros"): a single tap on Lock / Lock 2 target arms it (bits 12..14
   of auto_eu, the UI struct is full: 1/2 drum Lock 1/2, 3/4 melodic Lock 1/2); the next tap on any parameter, on any
   page, makes that parameter the lock target. Turning the target encoder still chooses as before. */
static void init(void);
/* exp20: two more spare bits of that word (16/17) for the drum page's header colour choice (kick_ui.c panel_layout). */
u32 drum_ink_state(int set){init();if(set>=0)U->auto_eu=(U->auto_eu&~(3u<<16))|((u32)set&3u)<<16;return (U->auto_eu>>16)&3u;}
static u32 map_step(u32 a);
u32 locks_arm(int set){init();if(set>=0){u32 was=(U->auto_eu>>12)&7u;U->auto_eu=(U->auto_eu&~(7u<<12))|((u32)set&7u)<<12;
 if(set>=1&&set<=4&&was!=(u32)set){u32 st=map_step((u32)set);U->auto_eu=(U->auto_eu&~(0xffu<<24|0x3fu<<2|1u<<11))|(st<64u?st:0u)<<2|(u32)(set==2||set==4)<<11;} /* exp25 item 2c: footer */
 if(was!=((u32)set&7u))B((u8*)0x30034d48u+NOFF_ROOT(0x1f8u),0)=1;} /* exp24 item 11: Map text grey on / off: a full repaint */
 return (U->auto_eu>>12)&7u;}
static u32 slot_key(u32 i){return choosing(i)?picker(i):native_key(kind(i));}
static void init(void){if(U->magic!=MAGIC){for(u32 i=0;i<sizeof(UI)/4;i++)((volatile u32*)U)[i]=0;U->magic=MAGIC;}}
void **chord_state_slot(void){init();return (void**)&U->chord_state;}
void **piano_eu_slot(void){init();return (void**)&U->melodic_state;}
void **lane_state_slot(void){init();return (void**)&U->lane_state;}
void **perf_state_slot(void){init();return (void**)&U->perf_state;}
void **mod_state_slot(void){init();return (void**)&U->mod_state;}
/* The existing reserved word survives heap exhaustion without another allocation. */
int macro_preservation_fault(int set){init();if(set>=0)U->macro_fault=set!=0;return U->macro_fault!=0;}
/* CH5: arm the default Euclidean view on every navigation into page 27. */
__attribute__((section(".bankdraw"))) void seq_auto_arm(u32 page){init();U->auto_eu=(U->auto_eu&~1u)|(page==0x27);}
int seq_auto_take(void *v){init();if(!(U->auto_eu&1u)||!v)return 0;U->auto_eu&=~1u;return 1;}
int seq_follow(int set){init();if(set>=0)U->auto_eu=(U->auto_eu&~2u)|(set?0u:2u);return !(U->auto_eu&2u);}
int seq_eu_tab(void*);void seq_eu_leave(void*);int seq_eu_mode(void*);
static __attribute__((noinline)) int toolbar_supported(void *v){return v&&W(v,0x113e4)&&W(v,0x113dc)&&W(v,0x11400)<16&&ui_type((u8*)v+0x113e8)==14;}
static int supported(void *v){return v&&(!B(v,0x113e0)||seq_eu_active(v))&&toolbar_supported(v);}
static int snapshot(void *v,u32 *e){return NFN(0x0815ba04,int(*)(void*,void*))(v,e);}
static void remember(void){
 u32 slot=64;for(u32 i=0;i<64;i++)if(U->targets[i].seq==U->seq && U->targets[i].drum==U->drum){slot=i;break;}
 if(slot==64)slot=U->next++&63;
 U->targets[slot].seq=U->seq;U->targets[slot].drum=U->drum;U->targets[slot].kind=U->kind;U->targets[slot].kind2=U->kind2;
}
static void context(void *v){
 init();u32 seq=W(v,0x113e4),drum=W(v,0x11400);
 if(U->view==(u32)v && U->seq==seq && U->drum==drum)return;
 for(u32 m=0;m<20;m++){void *menu=(void*)(0x30030168u+m*0xe0);for(u32 i=0;i<B(menu,0xcc)&&i<9;i++){void *cell=(u8*)menu+4+i*20;if(W(cell,0)==0x1051)W(cell,4)=(u32)select_label;}}U->select_mode=U->swallowed=0;for(u32 i=0;i<8;i++)U->selected[i]=0;U->view=(u32)v;U->seq=seq;U->drum=drum;U->error=0;U->choosing=0;U->choosing2=0;U->selection=0;U->kind=1;U->kind2=4;
 for(u32 i=0;i<64;i++)if(U->targets[i].seq==seq && U->targets[i].drum==drum){U->kind=U->targets[i].kind;U->kind2=U->targets[i].kind2;break;}
 u32 e[6];for(u32 i=0;i<511;i++){
  if(!NFN(0x0810d2c0,int(*)(void*,u32,void*))((void*)W(v,0x113dc),i,e))break;
  if(B(e,0)!=1 || H(e,2)!=drum)continue;
  u32 slots[2];lock_slots(e[5],&slots[0],&slots[1]);if(!slots[0]&&!slots[1])continue;
  for(u32 j=0;j<2;j++){u32 k=lock_kind(slots[j]);if(k)setkind(j,k);}break;
 }
 if(U->kind==U->kind2)U->kind2=U->kind==4?1:4;
 U->pick=U->kind;U->pick2=U->kind2;if(locks_arm(-1)<=2u)locks_arm(0); /* exp16: another pad/clip disarms */
}
static int registry(u32 m){
 u32 reg=*(volatile u32*)0x30031484u;if(!reg)return 0;
 void *cd=(void*)(reg+LOCK_COND_KEY*32);
 if(H(cd,0) && W(cd,4)!=(u32)cond_title)return 0;
 for(u32 i=0;i<8;i++)W(cd,i*4)=0;
 H(cd,0)=LOCK_COND_KEY;B(cd,2)=7;W(cd,4)=(u32)cond_title;W(cd,8)=0x081b6000u;W(cd,12)=COND_OFFERED; /* R6.17: + 1ST !1ST PRE !PRE; exp5: picker order, cond_pos */
 void *rd=(void*)(reg+LOCK_READ_KEY*32);if(H(rd,0) && W(rd,4)!=(u32)read_title)return 0;for(u32 i=0;i<8;i++)W(rd,i*4)=W(cd,i*4);H(rd,0)=LOCK_READ_KEY;W(rd,4)=(u32)read_title;

 for(u32 i=0;i<total(m);i++){u32 k=to_kind(i,m);
#ifdef BENTO_SYNCUSSION
 if(m==15&&k>=12){CHOICES[i]=sync_labels[k-12];continue;}
#endif
 CHOICES[i]=k<12?native_choices[k]:m==9?tom_names[k-12]:m==7?clap_names[k-20]:synth_names[k-12];}
 u32 r=*(volatile u32*)0x30031484u;if(!r)return 0;
 for(u32 j=0;j<2;j++){
  void *d=(void*)(r+picker(j)*32);const char *title=j?titles2[0]:titles[0];
  if(H(d,0) && W(d,4)!=(u32)title)return 0;
  for(u32 i=0;i<8;i++)W(d,i*4)=0;
  H(d,0)=picker(j);B(d,2)=7;W(d,4)=(u32)title;W(d,8)=(u32)CHOICES;W(d,12)=total(m);
 }return 1;
}
static int background(void *v,u32 k){
 if(k>11){u32 values[8];u32 m=engine(v,values);return synth_ok(k,m)?(int)values[synth_index(k)]:0;}
 u32 parent=W(v,0x113e8),cell=0,idx=0,value=0;
 for(u32 i=0;i<128;i++){
  if(!ui_child(&parent,i,&cell))break;
  if(ui_type(&cell)!=1)continue;
  ui_get(&cell,0x73,&idx);if(idx!=W(v,0x11400))continue;
  ui_get(&cell,native_key(k),&value);return (int)value;
 }return 0;
}
static u32 prob_key(void){u32 f=HS_PROB;return f==1?RT_KEY_PROB:f==2?LOCK_READ_KEY:NKEY(0x184u);}
__attribute__((used,retain)) void locks_header_before(void *v){
 H((void*)0x300000bcu,0)=NKEY(0x186);H((void*)0x300000bcu,4)=NKEY(0x184);for(u32 j=4;j<8;j++)H((void*)0x300000bcu,j*2)=0;
 if(toolbar_supported(v))context(v);
 if(!supported(v))return;
 {u32 e[6]={0};int has=snapshot(v,e);u32 id=has?e[3]:0;
  if(id!=U->selection){U->choosing=U->choosing2=0;for(u32 i=0;i<2;i++){u32 k=has?lock_kind(lock_slot(e[5],i)):0;if(k)setkind(i,k);}U->selection=id;
   if(U->kind==U->kind2)U->kind2=U->kind==4?1:4;
  }
 }
 u32 m=engine(v,0);
 for(u32 i=0;i<2;i++)if((kind(i)>11 && !synth_ok(kind(i),m)) || (m && kind(i)>=6 && kind(i)<=9))setkind(i,i?4:1);
 if(U->kind==U->kind2)U->kind2=U->kind==4?1:4;
 if(!registry(m))return;
 /* exp30: a held / selected step: Event | Velocity | Prob (tap) | Offset | - | Ratchet (tap: Shape) | Lock 1 | Lock 2 */
 u32 selected_event[6];if(snapshot(v,selected_event)&&rt_ui_registry()){H((void*)0x300000bcu,0)=RT_KEY_DEPTH;H((void*)0x300000bcu,4)=(unsigned short)prob_key();H((void*)0x300000bcu,10)=HS_SHAPE?RT_KEY_SHAPE:RT_KEY_COUNT;}
 else U->auto_eu&=~0x700u;
 for(u32 i=0;i<2;i++)H((void*)0x300000bcu,12+i*2)=slot_key(i);
}
__attribute__((used,retain)) void locks_grid(void *v){
 if(seq_eu_grid(v,1))return;
 if(!supported(v))return;
 u32 marked=0,e[6],base=W(v,0x113f4),length=W(v,0x113f8);
 for(u32 j=0;j<511;j++){
  if(!NFN(0x0810d2c0,int(*)(void*,u32,void*))((void*)W(v,0x113dc),j,e))break;
  if(B(e,0)!=1 || H(e,2)!=W(v,0x11400) || !has_locks(e[5]))continue;
  int time=(int)e[1],q=time%960;if(q>480)q-=960;int step=(time-q)/960;
  if(step>=(int)base && step-(int)base<32 && step<(int)length)marked|=1u<<(step-base);
 }
 for(u32 i=0;i<32;i++){
  u32 n=base+i+1;char text[12];u32 at=0;
  int selected=NFN(0x0815b9c0,int(*)(void*,u32))(v,base+i) && base+i<length;
  if(selected)text[at++]='[';
  if(n>=1000)text[at++]='0'+n/1000%10;
  if(n>=100)text[at++]='0'+n/100%10;
  if(n>=10)text[at++]='0'+n/10%10;
  text[at++]='0'+n%10;if(marked&(1u<<i))text[at++]='*';if(selected)text[at++]=']';text[at]=0;
  NFN(0x0817e85e,void(*)(void*,const char*))((u8*)v+0x34+i*0x704+0x13c,text);
 }
 /* Never invoke the playback updater with an invented position. */
}

__attribute__((used,retain)) void locks_header_after(void *v){
 seq_eu_header(v);
#if BENTO_FW>=168
 {extern int ext_ui(u32,u32,u32,u32,u32);if(B(v,0x113e0)&&!seq_eu_active(v))ext_ui(10,(u32)v,0,0,0);} /* exp30: one-shot Seq view row (merged Seq view) */
#endif
 if(!supported(v) || U->view!=(u32)v || !H((void*)0x300000bcu,12))return;
 locks_grid(v);void *bar=(u8*)v+0xebf0;u32 e[6]={0},slots[2];int has=snapshot(v,e);lock_slots(e[5],&slots[0],&slots[1]);
 if(has&&H(v,0x113ac)==RT_KEY_DEPTH)locks_held_cells(v,bar,e);

 u32 model=engine(v,0);
 for(u32 i=0;i<2;i++){
  void *slot=(u8*)bar+0x38+(6+i)*0x468;u32 k=kind(i),w=has?slots[i]:0;
  int value=choosing(i)?(int)to_pick(pick(i),model):lock_kind(w)==k?decode_value(w):background(v,k);
  H(v,0x113ac+(6+i)*2)=(unsigned short)slot_key(i);W(v,0x113bc+(6+i)*4)=(u32)value;
  B(slot,0x2c8)=0; /* Clear an old --/error override before native formatting. */
  ui_slot_set(slot,slot_key(i),value);
  ui_slot_title(slot,choosing(i)&&locks_arm(-1)==i+1?"Map" /* exp24 item 5: just "Map" */:choosing(i)?(i?titles2[0]:titles[0]):k>11?(model==9?tom_names[k-12]:model==7?clap_names[k-20]:synth_names[k-12]):i?titles2[k]:titles[k]);
  if(U->error)NFN(0x08170656,void(*)(void*,u32,const char*))(bar,6+i,U->error==2?"Lock memory full":"Target already used");
  else if(!choosing(i)&&k>11){char text[20];u32 n=k==12||k==20||k==25?drum_tune_hz(model,(u32)value):(u32)value,at=0;if(n>=1000)text[at++]='0'+n/1000%10;if(n>=100)text[at++]='0'+n/100%10;if(n>=10)text[at++]='0'+n/10%10;text[at++]='0'+n%10;if(k==12||k==20||k==25){text[at++]=' ';text[at++]='H';text[at++]='z';}else text[at++]='%';text[at]=0;NFN(0x08170656,void(*)(void*,u32,const char*))(bar,6+i,text);}
  else if(!choosing(i)&&lock_kind(w)!=k)NFN(0x08170656,void(*)(void*,u32,const char*))(bar,6+i,"--");
 }
}
static void refresh(void *v){NFN(0x0815c27c,void(*)(void*))(v);}
/* exp30 held-step cells (the native header built them from the template; values and titles are ours): Event = the step
   number, Prob = step / ratchet / lock condition (tap), Ratchet = Count or Shape (tap), shown as a picture (hs_ratchet). */
static int step_of(const u32 *e){int t=(int)e[1],q=t%960;if(q>480)q-=960;return (t-q)/960;}
void locks_held_cells(void *v,void *bar,u32 *e){
 void *s0=(u8*)bar+0x38;int st=step_of(e)+1;W(v,0x113bc)=(u32)st;B(s0,0x2c8)=0;ui_slot(s0,RT_KEY_DEPTH,st,"Event");
 u32 f=HS_PROB;
 if(f){void *s2=(u8*)bar+0x38+2*0x468;u32 k=prob_key();int x=f==1?rt_ui_value(e[5],3):(int)cond_pos(lc_condition(e[5]));
  W(v,0x113bc+8)=(u32)x;B(s2,0x2c8)=0;ui_slot(s2,k,x,f==1?"Ratchet Prob":"Lock Prob");
  NFN(0x08170656,void(*)(void*,u32,const char*))(bar,2,((const char**)0x081b6000u)[x]);}
 void *s5=(u8*)bar+0x38+5*0x468;u32 k5=HS_SHAPE?RT_KEY_SHAPE:RT_KEY_COUNT;int x5=rt_ui_value(e[5],HS_SHAPE);
 W(v,0x113bc+20)=(u32)x5;B(s5,0x2c8)=0;ui_slot(s5,k5,x5,HS_SHAPE?"Ratchet Shape":"Ratchet");
 NFN(0x08170656,void(*)(void*,u32,const char*))(bar,5,U->error==2?"Lock memory full":rt_ui_text(e[5]));
}
/* exp30: Event (encoder 1) moves the selection to the previous / next step with a hit on the shown pad; empty steps are
   skipped. The held finger's step becomes a selected step (as Select mode keeps it). */
static __attribute__((noinline)) void event_move(void *v,int value){
 u32 e[6];if(!snapshot(v,e))return;int sel=0;for(u32 i=0;i<8;i++)if(U->selected[i])sel=1;
 int cur=step_of(e),d=value-(cur+1),dir,best=-1;if(d>128)d-=256;if(d<-128)d+=256;dir=d>0?1:d<0?-1:0; /* the native number wraps 1 <-> 256 */if(!dir){refresh(v);return;}
 for(u32 i=0;i<511;i++){if(!NFN(0x0810d2c0,int(*)(void*,u32,void*))((void*)W(v,0x113dc),i,e))break;if(B(e,0)!=1||H(e,2)!=W(v,0x11400))continue;
  int st=step_of(e);if(dir>0?st>cur&&(best<0||st<best):st<cur&&st>best)best=st;}
 if(best<0||best>=(int)W(v,0x113f8)||best>=256){refresh(v);return;}
 for(u32 i=0;i<32;i++)W(v,0x11420+i*4)=0;
 if(sel){for(u32 i=0;i<8;i++)U->selected[i]=0;U->selected[best/32]|=1u<<(best%32);} /* Select mode: the selection moves */
 else{volatile u32 *S=(volatile u32*)0x24048d80u;u32 base=(u32)best/32u*32u; /* a held / inspected step: the inspected step moves (holdstep.c) */
  if(base!=W(v,0x113f4)){seq_follow(0);W(v,0x113f4)=base;W(v,0x11404)=base;}
  S[0]=0x32495042u;S[1]=(u32)v;S[2]=W(v,0x113e4);S[3]=W(v,0x11400);S[4]=(u32)best;S[5]=1;}
 NFN(0x0815c4b8,void(*)(void*))(v);refresh(v);
}
/* exp30 marks (ratchet_ui.c): dots under Prob (3) and Ratchet (2), a ring under Lock 1/2 (tap maps), the ratchet picture. */
__attribute__((used,retain)) void locks_paint(void *v,void *paint){
 if(U->magic!=MAGIC||U->view!=(u32)v||!supported(v)||B(v,0xebf0+0x30))return;
 void *bar=(u8*)v+0xebf0;u32 e[6];int has=H(v,0x113ac)==RT_KEY_DEPTH&&snapshot(v,e);
 for(u32 i=0;i<8;i++){void *slot=(u8*)bar+0x38+i*0x468;u32 n=9,a=0;
  if(has&&i==2){n=3;a=HS_PROB;}else if(has&&i==5){n=2;a=HS_SHAPE;}else if(i>=6&&H(v,0x113ac+i*2)==slot_key(i-6))n=0;
  hs_marks(slot,paint,n,a);}
 if(has)hs_ratchet((u8*)bar+0x38+5*0x468,paint,e[5],W(v,0x113bc+4));
}
/* All held/selected steps: preflight every new record, one Undo snapshot, commit. */
RTS void locks_rt_edit(void *v,u32 f,int value){
 protect_release(v);*(volatile u32*)0x24048d6cu=1;u32 e[6],changed=0;U->error=0;void *c=(void*)W(v,0x113dc);
 for(u32 i=0;i<511;i++){if(!NFN(0x0810d2c0,int(*)(void*,u32,void*))(c,i,e))break;if(matches(v,e)&&rt_ui_word(e[5],f,value)==0xffffffffu){U->error=2;refresh(v);return;}}
 for(u32 i=0;i<511;i++){if(!NFN(0x0810d2c0,int(*)(void*,u32,void*))(c,i,e))break;if(!matches(v,e))continue;u32 w=rt_ui_word(e[5],f,value);if(w==e[5])continue;
  if(!changed)ui_touch((u8*)v+0x113e4);e[5]=w;NFN(0x0810d1aa,void(*)(void*,void*))(c,e);changed=1;}
 if(changed){NFN(0x08136544,void(*)(void*,void*,void*))(MODEL,(u8*)v+0x113e4,c);NFN(0x0815c4b8,void(*)(void*))(v);}refresh(v);
}
static void edit(void*,u32,u32,u32);
int locks_encoder(void*,u32,int);
u32 melodic_locks_touch_context(void*);
int melodic_locks_touch(void*,int);
static u32 mix_context(u32 h,u32 x){return (h^x)*16777619u;}
static int drum_touch_slot(void *slot){
 if(U->magic!=MAGIC||B(MODEL,0x12c)!=0x27)return -1;
 void *v=(void*)U->view;if(!supported(v)||U->seq!=W(v,0x113e4)||U->drum!=W(v,0x11400)||B(v,0x30)||B(v,0xebf0+0x30))return -1;
 for(u32 i=2;i<8;i++)if(slot==(u8*)v+0xebf0+0x38+i*0x468&&!B(slot,0x30)){
  if(i==2||i==5){u32 e[6],k=H(slot,0x9c);return (i==2?k==prob_key():k==RT_KEY_COUNT||k==RT_KEY_SHAPE)&&H(v,0x113ac)==RT_KEY_DEPTH&&snapshot(v,e)?(int)i:-1;} /* exp30 */
  if(i<6)return -1;
  return H(slot,0x9c)==slot_key(i-6)?(int)i:-1;
 }return -1;
}
/* Parent captures this on first tap and compares it before delayed dispatch.
 * Selection times are booleans: protect_release changes age, not selection. */
__attribute__((used,retain)) u32 locks_touch_context(void *slot){
 int i=drum_touch_slot(slot);if(i<0)return melodic_locks_touch_context(slot);
 void *v=(void*)U->view;u32 h=mix_context(2166136261u,(u32)slot);
 h=mix_context(h,U->seq);h=mix_context(h,U->drum);h=mix_context(h,W(v,0x113e8));h=mix_context(h,W(v,0x113f4));h=mix_context(h,W(v,0x113f8));
 h=mix_context(h,U->kind);h=mix_context(h,U->kind2);h=mix_context(h,engine(v,0));
 for(u32 j=0;j<8;j++)h=mix_context(h,U->selected[j]);
 for(u32 j=0;j<32;j++)h=mix_context(h,W(v,0x11420+j*4)!=0);
 return h?h:1;
}
__attribute__((used,retain)) int locks_touch_supported(void *slot){return locks_touch_context(slot)!=0;}
__attribute__((used,retain)) int locks_touch(void *slot,int twice){
 int i=drum_touch_slot(slot);if(i<0)return melodic_locks_touch(slot,twice);
 void *v=(void*)U->view;context(v);U->error=0;
 if(i==2){u32 f=(HS_PROB+1u)%3u;U->auto_eu=(U->auto_eu&~0x300u)|f<<8;refresh(v);return 1;} /* exp30: Step -> Ratchet -> Lock Prob */
 if(i==5){U->auto_eu^=0x400u;refresh(v);return 1;} /* exp30: Ratchet Count <-> Shape */
 u32 which=(u32)i-6;
 if(twice){if(which)U->choosing2=0;else U->choosing=0;edit(v,0,which,1);refresh(v);return 1;}
 if(!registry(engine(v,0)))return 1;
 if(choosing(which)){if(which)U->choosing2=0;else U->choosing=0;locks_arm(0);if(!pick(which))edit(v,0,which,1);}
 else{setpick(which,kind(which));if(which)U->choosing2=1;else U->choosing=1;locks_arm((int)which+1);}
 refresh(v);return 1;
}
static void protect_release(void *v){u32 now=*(volatile u32*)0x30035f40u,past=now-1001u;if(!past)past=0xffffffffu;for(u32 i=0;i<32;i++)if(W(v,0x11420+i*4))W(v,0x11420+i*4)=past;}
static int matches(void *v,u32 *e){
 if(B(e,0)!=1 || H(e,2)!=W(v,0x11400))return 0;int time=(int)e[1],q=time%960;if(q>480)q-=960;
 return NFN(0x0815b9c0,int(*)(void*,u32))(v,(u32)((time-q)/960));
}
/* which=0/1 edits one lock; 2 clears both. Preflight avoids partial multi-edits. */
static void edit(void *v,u32 word,u32 which,u32 touch_undo){
 if(!NFN(0x0815bab0,int(*)(void*))(v))return;protect_release(v);u32 e[6],changed=0;
 if(word && which<2)for(u32 i=0;i<511;i++){
  if(!NFN(0x0810d2c0,int(*)(void*,u32,void*))((void*)W(v,0x113dc),i,e))break;
  if(matches(v,e) && lock_kind(lock_slot(e[5],1-which))==lock_kind(word)){U->error=1;return;}
 }
 /* Reserve all immutable results before touching notes: full pool is atomic. */
 for(u32 i=0;i<511;i++){
  if(!NFN(0x0810d2c0,int(*)(void*,u32,void*))((void*)W(v,0x113dc),i,e))break;if(!matches(v,e))continue;
  u32 a,b;lock_slots(e[5],&a,&b);if(which==0)a=word;else if(which==1)b=word;u32 p=which==2?0:pack_locks(a,b);
  if(p!=0xffffffffu && conditional(p,lc_meta(e[5]))==0xffffffffu){U->error=2;return;}
 }
 for(u32 i=0;i<511;i++){
  if(!NFN(0x0810d2c0,int(*)(void*,u32,void*))((void*)W(v,0x113dc),i,e))break;if(!matches(v,e))continue;
  u32 a,b;lock_slots(e[5],&a,&b);if(which==0)a=word;else if(which==1)b=word;u32 packed=which==2?0:pack_locks(a,b);
  if(packed==0xffffffffu)continue;packed=conditional(packed,lc_meta(e[5]));if(packed==0xffffffffu){U->error=2;return;}if(packed==e[5])continue;
  if(touch_undo&&!changed)ui_touch((u8*)v+0x113e4);e[5]=packed;
  NFN(0x0810d1aa,void(*)(void*,void*))((void*)W(v,0x113dc),e);changed=1;
 }
 if(changed){NFN(0x08136544,void(*)(void*,void*,void*))(MODEL,(u8*)v+0x113e4,(void*)W(v,0x113dc));NFN(0x0815c4b8,void(*)(void*))(v);}
}
__attribute__((used,retain)) int locks_encoder(void *v,u32 key,int value){
 if(!supported(v))return seq_eu_encoder(v,key,value);context(v);
 if(key==RT_KEY_DEPTH){event_move(v,value);return 1;} /* exp30: Event */
 if(rt_ui_field(key)<4){locks_rt_edit(v,rt_ui_field(key),value);return 1;}
 if(key==LOCK_COND_KEY||key==LOCK_READ_KEY){
  u32 c=cond_code(value);
  protect_release(v);*(volatile u32*)0x24048d6cu=1;u32 e[6],changed=0;U->error=0;
  /* Preflight every immutable payload before changing any selected note. */
  for(u32 i=0;i<511;i++){if(!NFN(0x0810d2c0,int(*)(void*,u32,void*))((void*)W(v,0x113dc),i,e))break;if(matches(v,e)&&conditional(lc_word(e[5]),c|(lc_meta(e[5])&~255u))==0xffffffffu){U->error=2;refresh(v);return 1;}}
  for(u32 i=0;i<511;i++){if(!NFN(0x0810d2c0,int(*)(void*,u32,void*))((void*)W(v,0x113dc),i,e))break;if(!matches(v,e))continue;u32 w=conditional(lc_word(e[5]),c|(lc_meta(e[5])&~255u));if(w==e[5])continue;if(!changed)ui_touch((u8*)v+0x113e4);e[5]=w;NFN(0x0810d1aa,void(*)(void*,void*))((void*)W(v,0x113dc),e);changed=1;}
  if(changed){NFN(0x08136544,void(*)(void*,void*,void*))(MODEL,(u8*)v+0x113e4,(void*)W(v,0x113dc));NFN(0x0815c4b8,void(*)(void*))(v);}refresh(v);return 1;
 }
 if(seq_eu_encoder(v,key,value))return 1;
 if(key==PICKER || key==PICKER2){
  u32 i=key==PICKER2,m=engine(v,0);if(!choosing(i))return 1;if(value<0)value=0;if(value>=(int)total(m))value=(int)total(m)-1;value=(int)to_kind((u32)value,m);U->error=0;protect_release(v);*(volatile u32*)0x24048d6cu=1;
  setpick(i,(u32)value);
  if(value){u32 e[6]={0};snapshot(v,e);
   if((u32)value==kind(1-i)){
    U->error=1;setpick(i,kind(i));refresh(v);return 1;
   }
   setkind(i,(u32)value);remember();
  }refresh(v);return 1;
 }
 for(u32 i=0;i<2;i++)if(!choosing(i)&&key==native_key(kind(i))){U->error=0;edit(v,encode_value(kind(i),value),i,0);refresh(v);return 1;}
 return 0;
}
__attribute__((used,retain)) void locks_proj(void *model,u32 down){
 (void)model;(void)down;
}
__attribute__((used,retain)) BANK1 void locks_save(void *node,const void *e){
 if(B(e,0)!=1)return;
 void *c=NFN(0x08109cdc,void*(*)(void*,const char*))(node,"bento_lock_condition_v1");if(c)NFN(0x0810958e,void(*)(void*,u32))(c,lc_condition(W(e,20)));
 u32 r=lc_ratchet(W(e,20));if(r){c=NFN(0x08109cdc,void*(*)(void*,const char*))(node,"bento_ratchet_v1");if(c)NFN(0x0810958e,void(*)(void*,u32))(c,r&0xffffffu);}
 u32 slots[2];lock_slots(W(e,20),&slots[0],&slots[1]);
 for(u32 i=0;i<2;i++){u32 w=slots[i];
  void *a=NFN(0x08109cdc,void*(*)(void*,const char*))(node,i?"bento_lock2_v1":"bento_lock1_v1");if(a)NFN(0x0810958e,void(*)(void*,u32))(a,w);
 }
}
__attribute__((used,retain)) BANK1 void locks_load(void *node,void *e){
 if(B(e,0)!=1)return;u32 w[2]={0,0};
 for(u32 i=0;i<2;i++){void *a=NFN(0x08109c64,void*(*)(void*,const char*))(node,i?"bento_lock2_v1":"bento_lock1_v1");u32 x=0;
  if(a && !NFN(0x08109566,int(*)(void*,void*))(a,&x) && lock_kind(x))w[i]=x;
 }if(w[0] && lock_kind(w[0])==lock_kind(w[1]))w[1]=0;u32 cond=0;void *a=NFN(0x08109c64,void*(*)(void*,const char*))(node,"bento_lock_condition_v1");if(a && NFN(0x08109566,int(*)(void*,void*))(a,&cond))cond=0;if(cond>=RT_CONDITIONS)cond=0;
 u32 r=0;a=NFN(0x08109c64,void*(*)(void*,const char*))(node,"bento_ratchet_v1");if(a && NFN(0x08109566,int(*)(void*,void*))(a,&r))r=0;if(r>0xffffffu||!rt_ok(RT_TAG|r))r=0; /* R6.11 */
 init();u32 packed=conditional(pack_locks(w[0],w[1]),cond|r<<8);W(e,20)=packed==0xffffffffu?0:packed;
}
__attribute__((used,retain)) void locks_clear(void *model){init();void *v=(void*)U->view;if(B(model,0x12c)!=0x27 || !supported(v))return;context(v);U->error=0;edit(v,0,2,0);refresh(v);}
__attribute__((used,retain)) void locks_pad_clear(void *v,u32 local){
 if(!supported(v) || local>=32 || !*(volatile u32*)0x24048d68u)return;context(v);U->error=0;protect_release(v);*(volatile u32*)0x24048d6cu=1;
 u32 absolute=W(v,0x113f4)+local,e[6],changed=0;
 for(u32 j=0;j<511;j++){
  if(!NFN(0x0810d2c0,int(*)(void*,u32,void*))((void*)W(v,0x113dc),j,e))break;
  if(B(e,0)!=1 || H(e,2)!=W(v,0x11400) || !has_locks(e[5]))continue;
  int time=(int)e[1],q=time%960;if(q>480)q-=960;if((u32)((time-q)/960)!=absolute)continue;
  e[5]=0;NFN(0x0810d1aa,void(*)(void*,void*))((void*)W(v,0x113dc),e);changed=1;
 }
 if(changed){NFN(0x08136544,void(*)(void*,void*,void*))(MODEL,(u8*)v+0x113e4,(void*)W(v,0x113dc));NFN(0x0815c4b8,void(*)(void*))(v);}
}
/* Sequencer owns +13 playhead overlay. +12 belongs to instrument playback
 * feedback, which native 0813C318 normally stops updating on page 27. Clear
 * only the stale instrument layer, including highlights arriving after return. */
__attribute__((used,retain)) void seq_lights_clean(void *model){
 if(B(model,0x12c)!=0x27)return;
 seq_eu_tick(model);
 void *led=(u8*)model+NOFF_MODEL_PADS;u32 changed=0;
 for(u32 i=0;i<16;i++)if(B(led,i*16+12)){B(led,i*16+12)=0;changed=1;}
 if(changed)NFN(0x081257f0,void(*)(void*))(led);
}

/* Codec exports for exact native-code migration/round-trip regression checks. */
__attribute__((used,retain)) u32 locks_pack(u32 a,u32 b){return pack_locks(a,b);}
__attribute__((used,retain)) u32 locks_slot(u32 w,u32 i){return lock_slot(w,i);}

/* Bounded immutable records: 64KiB at first conditional edit, deduplicated.
 * No fixed SRAM/MPU/voice-layout change and no M7 allocation.
 * R6.11: m = condition | ratchet payload << 8 (lc_meta); 0 = plain word. */
/* R6.13: the ratchet playback block (ratchet_shared.h), made with the record
 * pool (no ratchet record can exist without it); amounts default to 100 %. */
#include "ratchet_shared.h"
static BANK1 void rt_alloc(void){
 u32 q=*RT_EC_POINTER;if(q>=0xc0000000u&&q<0xc8000000u&&!(q&31)&&W((void*)q,0)==RT_BLOCK_MAGIC)return;
 u32 n=((sizeof(RtBlock)+31u)&~31u)+32u,p=ui_alloc(n,n);if(!p)return;p=(p+31u)&~31u;
 for(u32 i=0;i<sizeof(RtBlock)/4;i++)W((void*)p,i*4)=0;
 RtBlock *b=(RtBlock*)p;for(u32 i=0;i<RT_TRACKS;i++)b->cfg.amount[i]=100;b->cfg.serial=2;
 __asm__ volatile("dmb" ::: "memory");b->cfg.magic=RT_BLOCK_MAGIC;__asm__ volatile("dmb" ::: "memory");*RT_EC_POINTER=p;
}
static BANK1 u32 conditional(u32 w,u32 m){
 w=lc_word(w);if(!m)return w;u32 c=m&255u,r=m>>8?RT_TAG|m>>8:0;if(c>=RT_CONDITIONS||(r&&!rt_ok(r)))return 0xffffffffu;init();
 if(!U->pool){u32 end=W((void*)0x30000048u,0),next=W((void*)0x3000004cu,0);if(next<0xc0000000u||end>0xc8000000u||next>end||end-next<65568)return 0xffffffffu;
  u32 p=NFN(0x08104c08,u32(*)(u32))(65568);p=(p+31)&~31u;if(p<0xc0000000u||p>0xc7ff0000u)return 0xffffffffu;U->pool=p;U->pool_count=0;rt_alloc();}
 for(u32 i=0;i<U->pool_count;i++){u32 a=U->pool+i*32;if(W((void*)a,4)==w&&W((void*)a,8)==c&&W((void*)a,16)==r)return 0x60000000u|(a&0x0fffffffu);}
 if(U->pool_count>=2048)return 0xffffffffu;u32 a=U->pool+U->pool_count*32;void *p=(void*)a;
 for(u32 i=0;i<8;i++)W(p,i*4)=0;W(p,4)=w;W(p,8)=c;W(p,12)=LC_MAGIC^a^w^c;if(r){W(p,16)=r;W(p,20)=~(W(p,12)^r);}__asm__ volatile("dmb" ::: "memory");W(p,0)=LC_MAGIC;__asm__ volatile("dsb" ::: "memory");U->pool_count++;
 return 0x60000000u|(a&0x0fffffffu);
}
/* Set the condition, keep the ratchet (and the reverse). */
__attribute__((used,retain)) u32 locks_condition_word(u32 w,u32 c){return c<RT_CONDITIONS?conditional(w,c|(lc_meta(w)&~255u)):0xffffffffu;}
__attribute__((used,retain)) u32 locks_condition_get(u32 w){return lc_condition(w);}
/* R6.11 ratchet storage API (no UI/playback yet). count<=1 = off (no word). */
__attribute__((used,retain)) BANK1 u32 locks_ratchet_pack(u32 count,u32 shape,u32 depth,u32 prob){
 if(count<=1)return 0;u32 r=RT_TAG|(count-1)|shape<<3|depth<<8|prob<<16;return count<=8&&shape<3&&depth<=100&&prob<RT_CONDITIONS&&rt_ok(r)?r:0xffffffffu;}
__attribute__((used,retain)) BANK1 u32 locks_ratchet_word(u32 w,u32 r){return (r&&!rt_ok(r))?0xffffffffu:conditional(w,lc_condition(w)|(r&0xffffffu)<<8);}
__attribute__((used,retain)) BANK1 u32 locks_ratchet_get(u32 w){return lc_ratchet(w);}
int seq_any_selected(void){if(U->magic!=MAGIC)return 0;for(u32 i=0;i<8;i++)if(U->selected[i])return 1;return 0;} /* R6 burger label, no model lookups */
__attribute__((used,retain)) int seq_selection_active(void *v){if(U->magic!=MAGIC || U->view!=(u32)v)return 0;if(!supported(v))return 0;context(v);for(u32 i=0;i<8;i++)if(U->selected[i])return 1;return 0;}
__attribute__((used,retain)) int seq_selection_match(void *v,u32 step){return seq_selection_active(v) && step<256 && (U->selected[step/32]>>(step%32)&1);}
__attribute__((used,retain)) int seq_select_event(void *v,void *event){
 u32 code=H(event,0);
 {extern int nav_event(void*);if(nav_event(event))return 1;} /* R6 one-shot Auto crosses to page 17 */
#if BENTO_FW>=168
 {extern int ext_drum(u32,u32,u32);if(ext_drum(5,(u32)v,(u32)event))return 1;} /* exp28: Drummer view (extension) */
 {extern int ext_ui(u32,u32,u32,u32,u32);if(ext_ui(11,(u32)v,(u32)event,0,0))return 1;} /* exp30: one-shot Seq view Lane */
#endif
 if(code==0x1086)code=NUI(0x102c); /* R6 burger Clear, if delivered straight to the view */
 if(code==0x1085&&supported(v)){for(u32 i=0;i<8;i++)U->selected[i]=0;refresh(v);return 1;} /* R6 Select None */
 if(code==NEV(0xcf)&&W(event,8)==0x88&&toolbar_supported(v)&&B(v,0x113e0)){
  seq_follow(W(event,12)!=0);NFN(0x0815bde2,void(*)(void*,int))(v,(int)W(v,0x11408));NFN(0x0815c27c,void(*)(void*))(v);return 1;
 }
 /* exp3m (8 Dec): the Euclid tab tapped again in the one-shot Euclid view = the Seq view (piano roll) of the clip
    (workflow_ui.c nav_event 1083 = V_PIANO); the tab brings the Euclid view back */
 if(code==0x1055&&seq_eu_mode(v)){extern int nav_event(void*);unsigned short e[8]={0x1083u,0,0,0,0,0,0,0};seq_eu_leave(v);nav_event(e);return 1;}
 if(code==0x1055)return seq_eu_tab(v);
 if(code==NEV(0x49)||code==NEV(0x4a)){seq_eu_leave(v);return 0;}
 if(code==NUI(0x102c)&&supported(v)){ /* P20: Clear with selected steps clears only those (plan) */
  context(v);int any=0;for(u32 i=0;i<8;i++)if(U->selected[i])any=1;if(!any)return 0;
  extern int eu_clear_steps(u32,u32,const u32*,void*);eu_clear_steps(U->seq,U->drum,U->selected,MODEL);
  for(u32 i=0;i<8;i++)U->selected[i]=0;refresh(v);return 1;
 }
 if(code==0x1065&&supported(v)){ /* W14 HW3: burger Select All = every hit of the shown pad, all pages */
  context(v);U->select_mode=1;W((void*)0x24048d80u,20)=0;for(u32 i=0;i<32;i++)W(v,0x11420+i*4)=0;for(u32 i=0;i<8;i++)U->selected[i]=0;
  u32 e[6],length=W(v,0x113f8);
  for(u32 j=0;j<511;j++){if(!NFN(0x0810d2c0,int(*)(void*,u32,void*))((void*)W(v,0x113dc),j,e))break;
   if(B(e,0)!=1||H(e,2)!=W(v,0x11400))continue;int t=(int)e[1],q=t%960;if(q>480)q-=960;int st=(t-q)/960;
   if(st>=0&&st<(int)length&&st<256)U->selected[st/32]|=1u<<(st%32);}
  for(u32 m=0;m<20;m++){void *menu=(void*)(0x30030168u+m*0xe0);for(u32 i=0;i<B(menu,0xcc)&&i<9;i++){void *cell=(u8*)menu+4+i*20;if(W(cell,0)==0x1051)W(cell,4)=(u32)select_on;}}
  refresh(v);return 1;
 }
 if(!supported(v)||code!=0x1051)return 0;context(v);
 /* R6.10: with a step selected (held/inspected or picked in Select
    mode and kept after Select mode is off) the button reads Deselect and only
    clears that selection. Select ON still just switches the mode off. */
 /* exp3t (9 Dec): the button no longer deselects (Deselect is in the burger); it only switches Select mode */
 U->select_mode^=1;
 if(U->select_mode){W((void*)0x24048d80u,20)=0;for(u32 i=0;i<32;i++)W(v,0x11420+i*4)=0;}
 /* FA native menu descriptor #1, beside Undo. Native renderer owns the hitbox. */
 for(u32 m=0;m<20;m++){void *menu=(void*)(0x30030168u+m*0xe0);for(u32 i=0;i<B(menu,0xcc)&&i<9;i++){void *cell=(u8*)menu+4+i*20;if(W(cell,0)==0x1051)W(cell,4)=(u32)(U->select_mode?select_on:select_label);}}
 refresh(v);return 1;
}
static int select_step(void *v,u32 local){
 if(!supported(v))return 0;context(v);if(!U->select_mode)return 0;
 u32 n=W(v,0x113f4)+local;if(local<32 && n<W(v,0x113f8)&&n<256 && NFN(0x0815bcb4,int(*)(void*,u32))(v,local))U->selected[n/32]^=1u<<(n%32);
 W((void*)0x24048d80u,20)=0;refresh(v);return 1;
}
__attribute__((used,retain)) int seq_select_press(void *v,u32 pad){
 if(U->magic!=MAGIC || U->view!=(u32)v)return 0;
 if(pad>=16)return 0;int n=(int)(W(v,0x11404)+pad)-(int)W(v,0x113f4);
 if(supported(v) && *(volatile u32*)0x24048d68u){context(v);locks_pad_clear(v,(u32)n);U->swallowed|=1u<<pad;refresh(v);return 1;}
 if(select_step(v,(u32)n)){U->swallowed|=1u<<pad;return 1;}
 if(supported(v)){context(v);for(u32 i=0;i<8;i++)U->selected[i]=0;}return 0;
}
__attribute__((used,retain)) int seq_select_release(void *v,u32 pad){if(U->magic!=MAGIC || U->view!=(u32)v)return 0;if(!supported(v)||pad>=16)return 0;context(v);u32 bit=1u<<pad;if(!(U->swallowed&bit))return 0;U->swallowed&=~bit;return 1;}
__attribute__((used,retain)) int seq_select_touch(void *v,void *point){if(U->magic!=MAGIC || U->view!=(u32)v)return 0;if(!supported(v))return 0;context(v);if(!U->select_mode)return 0;return select_step(v,(u32)NFN(0x0815bd50,int(*)(void*,void*))(v,point));}
__attribute__((used,retain)) int seq_select_touch_end(void *v){if(U->magic!=MAGIC || U->view!=(u32)v)return 0;if(!supported(v))return 0;context(v);return U->select_mode;}

/* W14 HW3 (step 16 framed by itself): an inspected or selected step
 * whose note is gone no longer matches; native held steps keep K16 behaviour. */
__attribute__((used,retain,section(".pad2"))) int seq_step_match(void *v,u32 step){
 int sel=seq_selection_active(v),r=sel?seq_selection_match(v,step):NFN(0x081b6840,int(*)(void*,u32))(v,step);
 if(!r)return 0;
 for(u32 i=0;i<32;i++)if(W(v,0x11420+i*4))return r;
 u32 base=W(v,0x113f4);
 if(step>=base&&step-base<32&&W(v,0x113dc)&&NFN(0x0815bcb4,int(*)(void*,u32))(v,step-base))return r;
 if(!sel)W((void*)0x24048d80u,20)=0;
 return 0;
}
__attribute__((used,retain)) void seq_selection_reset(void *v){if(!supported(v))return;context(v);for(u32 i=0;i<8;i++)U->selected[i]=0;}

/* EU9: persistent header actions are separate from the popup definitions.
 * CH2: Undo is the last native slot on SEQ page 27, so Select takes the
 * rightmost free normal slot; header_sync makes late insertions visible. */
/* P17 (the Euclidean tab overlaps the on-screen pad selector). Undo is
 * gone, so the row moves right: slot 0 stays free for the pad selector;
 * Euclidean, Step, Sequence as tabs in 1..3 and Select in slot 4, directly
 * next to them and Clear in slot 5, lined up with the melodic row. The
 * native tab records are found by group, also when this ran before. */
void seq_location(void *v,void *out){
 if(!toolbar_supported(v)||B(MODEL,0x12c)!=0x27)return;
#if BENTO_FW>=168
 {extern int ext_drum(u32,u32,u32);if(ext_drum(12,0,0))return;} /* exp34 (item 7): the Drummer view keeps the kit name */
#endif
 u32 length=W(v,0x113f8),base=W(v,0x113f4),head=W(v,0x11408);
 if(length<=32||length>256||base>=length)return;
 char title[32];u32 end=base+32;if(end>length)end=length;
 NFN(0x08186ee6,int(*)(char*,u32,const char*,...))(title,sizeof(title),"%u-%u/%u P%u %s",base+1,end,length,head<length?head+1:0,seq_follow(-1)?"F":"M");
 if(W((void*)0x30034d48u,0)==0x081b3680u){B((void*)0x30034f84u,0x53)=0xff;if(B((void*)0x30034f84u,0x55)){B((void*)0x30034f84u,0x55)=0;B((void*)0x30034f84u,0x5c)=1;}} /* exp34 (item 4: the line above "Seq 1" too small): the location line in the normal footer font 0, not font 3 */
 if(out){for(u32 i=0;i<32;i++){B(out,i)=(u8)title[i];if(!title[i])break;}}
 else if(W((void*)0x30034d48u,0)==0x081b3680u){
  NFN(0x0817e85e,void(*)(void*,const char*))((void*)0x30034f84u,title);
 }
}
__attribute__((noinline,section(".steptext"))) int steps_selected(void *v){
 if(W((void*)0x24048d80u,20))return 1;for(u32 i=0;i<32;i++)if(W(v,0x11420+i*4))return 1;
 for(u32 i=0;i<8;i++)if(U->selected[i])return 1;return 0;
}
static int drum_seq_layout(void *out){
 seq_location((void*)U->view,out);
 /* R6: the shared one-shot footer (Euclid, Steps, Piano, Auto, Select). */
 extern int nav_footer(void*,int,unsigned,unsigned,int,const char*);extern unsigned nav_view(void);
 void *v=(void*)U->view;int any=!U->select_mode&&v&&steps_selected(v);
#if BENTO_FW>=168
 {extern int ext_drum(u32,u32,u32);const char *d=(const char*)ext_drum(12,0,0);if(d){int c=nav_footer(out,1,nav_view(),0x27,0,d);u8 *r=(u8*)out+NOFF_HDR(0x74)+5*48;if(B(r,0x22)!=1){B(r,0x22)=1;c=1;}return c;}} /* exp29: Drummer memory Store / Back; exp31: drawn as a plain unlit button (the tab look without its lines), not as the boxed action that read as lit */
#endif
 (void)any;return nav_footer(out,1,nav_view(),0x27,U->select_mode!=0,U->select_mode?select_on:select_label);   /* exp3t: never "Deselect" */
}
/* W14 HW3: a native light request for Step/Sequence that contradicts the drum view's tab state. */
__attribute__((section(".pad2"))) int drum_tab_mismatch(u32 id){if(B(MODEL,0x12c)!=0x27||U->magic!=MAGIC||!U->view||(id!=0x49&&id!=0x4a)||seq_eu_mode((void*)U->view))return 0;
 u32 dac=B((void*)U->view,0x113e0);return dac<=1&&(id==0x49)!=(dac==0);}
__attribute__((used,retain)) int drum_seq_toolbar(void *model,void *out){return B(model,0x12c)==0x27&&U->magic==MAGIC&&toolbar_supported((void*)U->view)?drum_seq_layout(out):0;}
__attribute__((used,retain)) int seq_toolbar(void *model,void *out,int native_changed){
 /* exp33 (A10: the footer text stayed small on every page after the Drummer had played; reproduced in the
    emulator): seq_location gives the footer title font 3 for a one-shot clip longer than 32 steps (every Drummer clip of
    2+ bars); this put font 0 back only while the title still had our colour FF, but during playback the native recolours
    the title, so leaving page 27 while playing kept font 3 on every page until a restart. Font 3 off page 27 is always
    ours (the native titles use font 0), so it goes back on any other page too. */
 if(W((void*)0x30034d48u,0)==0x081b3680u&&B((void*)0x30034f84u,0x55)==3&&(B((void*)0x30034f84u,0x53)==0xff||B(MODEL,0x12c)!=0x27)){if(B((void*)0x30034f84u,0x53)==0xff)B((void*)0x30034f84u,0x53)=0;B((void*)0x30034f84u,0x55)=0;B((void*)0x30034f84u,0x5c)=1;}
 int native=native_changed;(void)native;
#if BENTO_FW>=168
 {extern void diag_tick(void);diag_tick();extern int ext_drum(u32,u32,u32);ext_drum(1,0,0);} /* exp28: Drummer (extension): bar writer, every frame on every page */ /* run 22: CPU Log sampling, once per second while On (port/diag_ui.c) */
#endif
 {extern void pg_double_tick(void);pg_double_tick();} /* exp10: Double Seq automation copy (playground_ui.c) */
 native_changed=chord_toolbar(model,out,native_changed);
 native_changed|=piano_eu_toolbar(model,out);
 native_changed|=mod_toolbar(model,out); /* P8 MOD / MATRIX on synth pages */
 native_changed|=drum_seq_toolbar(model,out);
#if BENTO_FW>=168
 /* Run 20 (Track FX "never felt right"; whole-UI emulation): the root header's tick builds this snapshot every
    frame and compares it with the applied record (root+0x34, 08181A7A); a difference re-applies it (08181C7C), and
    every apply asks for a paint pass (root+0x210), which clears and redraws the whole screen (081701E8). Our apply-time additions
    (device_header_prepare: the TRACKS/FX view toggles, Perform/Mixer/Launch/one-shot footers, readouts, burger) were
    missing here, so on almost every page the snapshot never matched: one header apply and one full repaint per frame
    with nothing changed (the SEQ page alone matched). Building the same record here lets the native compare see
    "unchanged" again, as on stock; the apply-time call stays (some native callers bypass this hook). Its periodic
    parts (macro_periodic: workflow/XY/macro ticks) ran with every one of those applies; they now run here, every
    frame, on every page. Idempotent: the apply-time call reproduces the same record. */
 extern void device_header_prepare(void*) __attribute__((weak)); /* weak: partial test builds (LOCK_TOUCH, RATCHET_UI) link this file without header_actions.c */
 if(native&&out&&device_header_prepare)device_header_prepare(out);
 else{native_changed|=header_remove_undo(out);header_sync(out);}
#else
 native_changed|=header_remove_undo(out);header_sync(out);
#endif
 return native_changed;
}

int melodic_lock_registry(int limited){
 if(!registry(0))return 0;
 #if BENTO_FW>=171
 static const char *const choices[]={"Remove lock","Level","Pan","Filter","Resonance","Filter 2","Resonance 2","Env 1 Decay","Env 1 Release","Delay Send","Reverb Send","Ladder Cutoff","Ladder Env","Ladder Decay"};   /* exp3n: + the Ladder */
#define LIM_N 14
#else
 static const char *const choices[]={"Remove lock","Level","Pan","Filter","Resonance","Filter 2","Resonance 2","Env 1 Decay","Env 1 Release","Delay Send","Reverb Send"};
#define LIM_N 11
#endif
 if(limited){
  static const u32 keys[]={0xb4u,0xb5u};static const u8 types[]={12,10};
  static const char *const titles[]={"Filter 2","Resonance 2"};
  u32 r=W((void*)0x30031484u,0);
  for(u32 i=0;i<2;i++){void *d=(void*)(r+keys[i]*32);if(H(d,0)&&W(d,4)!=(u32)titles[i])return 0;}
  for(u32 i=0;i<2;i++){void *d=(void*)(r+keys[i]*32);for(u32 j=0;j<8;j++)W(d,j*4)=0;H(d,0)=keys[i];B(d,2)=types[i];W(d,4)=(u32)titles[i];W(d,16)=0;W(d,20)=1000;}
  for(u32 i=0;i<2;i++){void *d=(void*)(r+picker(i)*32);W(d,8)=(u32)choices;W(d,12)=LIM_N;}
 }
#if BENTO_FW>=171
 else{static const char *const all[]={"Remove lock","Level","Pitch","Pan","Filter","Resonance","Attack","Env 1 Decay","Sustain","Env 1 Release","Delay Send","Reverb Send","Ladder Cutoff","Ladder Env","Ladder Decay"};
  u32 r=W((void*)0x30031484u,0);for(u32 i=0;i<2;i++){void *d=(void*)(r+picker(i)*32);W(d,8)=(u32)all;W(d,12)=15;}}   /* exp3n: Multisample: + the Ladder */
#endif
#if BENTO_FW>=171
 {extern int ld_registry(u32);ld_registry(W((void*)0x30031484u,0));}   /* exp3n: the Ladder keys' ranges (Hz, +-100, ms) for a Ladder lock's value cell, also before Track FX was ever shown */
#endif
 return 1;
}
u32 melodic_lock_pack(u32 previous,u32 a,u32 b){u32 p=pack_locks(a,b);return p==0xffffffffu?p:conditional(p,lc_meta(previous));}

void *step_current_view(void){return U->magic==MAGIC&&toolbar_supported((void*)U->view)?(void*)U->view:0;} /* R6: Step and Sequence (Piano) modes alike */

/* Direct sound-editor locks share the frozen codec and native note APIs.
 * No selected-slot state or base-sound event is involved. */
u32 locks_direct_kind(u32 key,u32 model){
 for(u32 k=1;k<=11;k++)if(native_key(k)==key)return model&&k>=6&&k<=9?0:k;
 u32 f=first(model);
 if(f)for(u32 i=0;i<drum_count(model);i++)if(native_key(f+i)==key)return f+i;
 return model==1&&key==NKEY(0x1b0)?19:0;
}
KIT_LOCK void *locks_direct_scratch(void){
 extern u32 *eu_shared_scratch(void);u32 *slot=eu_shared_scratch();
 if(*slot)return *slot>=0xc0000000u&&*slot<=0xc7ffcfe0u? (void*)*slot:0;
 u32 got=ui_alloc(0x3004,0x3020);if(!got)return 0;*slot=got;return (void*)got;
}
static KIT_LOCK void *direct_notes(u32 seq){
 void *node=0;return W(MODEL,0)&&NFN(0x0812dfe8,int(*)(void*,u32,void*))((void*)W(MODEL,0),seq,&node)&&node&&W((u8*)node+12,0x3000)<=511?(u8*)node+12:0;
}
static u32 direct_bit(u32 *e,u32 pad,u32 base,u32 mask){ /* exp19: out of the full .kitlock cave (3 B over after the outliner's choices moved) */
 if(B(e,0)!=1||H(e,2)!=pad)return 0;
 int t=(int)e[1],q=t%960;if(q>480)q-=960;int at=(t-q)/960-(int)base;
 return at>=0&&at<16?mask&(1u<<at):0;
}
/* mode 0 writes, 1 removes the matching target, 2 only preflights. */
int locks_direct_edit(u32 seq,u32 pad,u32 base,u32 mask,u32 target,int value,int mode){
 if(!target||target>29||!mask||pad>=16||base>=256)return 4;
 void *c=direct_notes(seq);if(!c)return 4;
 u32 count=W(c,0x3000),e[6],seen=0,changed=0,word=encode_value(target,value);
 for(u32 i=0;i<count;i++){
  if(!NFN(0x0810d2c0,int(*)(void*,u32,void*))(c,i,e))return 4;
  u32 bit=direct_bit(e,pad,base,mask);if(!bit)continue;seen|=bit;
  u32 a,b;lock_slots(e[5],&a,&b);
  if(mode!=1&&lock_kind(a)!=target&&lock_kind(b)!=target&&a&&b)return 2;
 }
 if(seen!=mask)return 7; /* An inspected empty step never creates a hit. */
 if(mode==2)return 0;
 void *temp=locks_direct_scratch();if(!temp)return 3;NFN(0x0810d16c,void(*)(void*))(temp);
 for(u32 i=0;i<count;i++){
  if(!NFN(0x0810d2c0,int(*)(void*,u32,void*))(c,i,e))return 4;
  if(!direct_bit(e,pad,base,mask))continue;
  u32 a,b;lock_slots(e[5],&a,&b);
  if(mode==1){if(lock_kind(a)==target)a=0;if(lock_kind(b)==target)b=0;}
  else if(lock_kind(a)==target)a=word;else if(lock_kind(b)==target)b=word;else if(!a)a=word;else b=word;
  u32 packed=pack_locks(a,b);if(packed==0xffffffffu)return 2;
  packed=conditional(packed,lc_meta(e[5]));if(packed==0xffffffffu)return 3;
  if(packed!=e[5]){e[5]=packed;NFN(0x0810d176,void(*)(void*,void*))(temp,e);changed++;}
 }
 if(!changed)return 0;
 ui_touch(&seq);
 NFN(0x08136544,void(*)(void*,void*,void*))(MODEL,&seq,temp);
 W(MODEL,NOFF_MODEL_CHANGED)=1;u32 ev[5]={NEV(0xc7),seq,0,0,0};NFN(0x08173272,void(*)(void*,void*))((u8*)MODEL+0x160,ev);
 return 1;
}
int locks_direct_value(u32 seq,u32 pad,u32 base,u32 mask,u32 target,int inherited,int *value,u32 *used){
 void *c=direct_notes(seq);u32 e[6],seen=0,first=1,status=1;*value=inherited;*used=0;
 if(!c||!mask)return 5;
 for(u32 i=0;i<W(c,0x3000);i++){
  if(!NFN(0x0810d2c0,int(*)(void*,u32,void*))(c,i,e))return 5;
  u32 bit=direct_bit(e,pad,base,mask);if(!bit)continue;seen|=bit;
  u32 a,b;lock_slots(e[5],&a,&b);u32 n=(a!=0)+(b!=0),w=target&&lock_kind(a)==target?a:target&&lock_kind(b)==target?b:0;
  int v=w?decode_value(w):inherited;u32 st=w?2:1;
  if(first){*used=n;*value=v;status=st;first=0;}
  else{if(*used!=n)*used=3;if(*value!=v||status!=st)status=3;}
 }
 return seen!=mask?5:(int)status;
}

static STEP_NOTE int note_offset(u32 time){
 int q=(int)time%960;if(q>480)q-=960;return q;
}
int locks_step_snapshot(u32 seq,u32 pad,u32 base,u32 mask,KitStep *out){
 void *c=direct_notes(seq);u32 e[6],seen=0,first=1;
 for(u32 i=0;i<sizeof(*out)/4;i++)((u32*)out)[i]=0;
 out->pad=pad;
 if(!mask){out->empty=1;return 0;}
 u32 at=0;while(!(mask&(1u<<at)))at++;out->first=base+at+1;
 if(!c){out->empty=1;return 0;}
 for(u32 i=0;i<W(c,0x3000);i++){
  if(!NFN(0x0810d2c0,int(*)(void*,u32,void*))(c,i,e))return 0;
  u32 bit=direct_bit(e,pad,base,mask);if(!bit)continue;seen|=bit;
  u32 a,b;lock_slots(e[5],&a,&b);
  int v[5]={H(e,18)?H(e,18):100,note_offset(e[1])/10,
   B(e,1)?B(e,1)<100?B(e,1)-1:B(e,1):99,(int)a,(int)b};
  u32 used=(a!=0)+(b!=0),condition=lc_condition(e[5]);
  if(first){for(u32 j=0;j<5;j++)out->value[j]=v[j];out->used=used;out->condition=condition;first=0;}
  else{
   for(u32 j=0;j<5;j++)if(out->value[j]!=v[j])out->mixed|=1u<<j;
   if(out->used!=used)out->used=3;
   if(out->condition!=condition)out->condition=~0u;
  }
 }
 out->empty=seen!=mask;return 1;
}
int locks_step_edit(u32 seq,u32 pad,u32 base,u32 mask,u32 field,int value,int undo){
 if(field>5||!mask||pad>=16||base>=256)return 4;
 void *c=direct_notes(seq);if(!c)return 4;
 u32 seen=0,e[6],count=W(c,0x3000);
 for(u32 i=0;i<count;i++){
  if(!NFN(0x0810d2c0,int(*)(void*,u32,void*))(c,i,e))return 4;
  if(direct_bit(e,pad,base,mask)){
   seen|=direct_bit(e,pad,base,mask);
   if(field>=4&&value&&lock_kind(lock_slot(e[5],5-field))==lock_kind((u32)value))return 2;
  }
 }
 if(seen!=mask)return 7;
 if(field<4){
  int low=field==0?1:field==1?-47:0,high=field==0?127:field==1?47:(int)COND_OFFERED-1; /* exp5: picker positions (cond_code), the note's own condition offers 1ST/PRE too */
  if(value<low)value=low;if(value>high)value=high;
 }
 void *temp=locks_direct_scratch();if(!temp)return 3;
 NFN(0x0810d16c,void(*)(void*))(temp);u32 changed=0;
 for(u32 i=0;i<count;i++){
  if(!NFN(0x0810d2c0,int(*)(void*,u32,void*))(c,i,e))return 4;
  if(!direct_bit(e,pad,base,mask))continue;
  u32 before=field==0?H(e,18):field==1?e[1]:field==2?B(e,1):e[5],after;
  if(field==0){after=(u32)value;H(e,18)=after;}
  else if(field==1){
   u32 time=e[1]-note_offset(e[1]);int offset=value*10;
   if(!time&&offset<0)offset=0; /* The native first step cannot precede zero. */
   after=time+offset;e[1]=after;
  }else if(field<4){
   after=cond_code(value);
   if(field==2)B(e,1)=after;
   else{after=conditional(lc_word(e[5]),after|(lc_meta(e[5])&~255u));if(after==~0u)return 3;e[5]=after;}
  }else{
   u32 a,b;lock_slots(e[5],&a,&b);if(field==4)a=(u32)value;else b=(u32)value;
   after=pack_locks(a,b);if(after==~0u)return 2;
   after=conditional(after,lc_meta(e[5]));if(after==~0u)return 3;e[5]=after;
  }
  if(after!=before){NFN(0x0810d176,void(*)(void*,void*))(temp,e);changed++;}
 }
 if(!changed)return 0;
 if(undo)ui_touch(&seq);
 NFN(0x08136544,void(*)(void*,void*,void*))(MODEL,&seq,temp);
 W(MODEL,NOFF_MODEL_CHANGED)=1;u32 ev[5]={NEV(0xc7),seq,0,0,0};NFN(0x08173272,void(*)(void*,void*))((u8*)MODEL+0x160,ev);
 return 1;
}
int locks_step_registry(u32 model){return registry(model);}
u32 locks_step_choice(u32 model,u32 value,int decode){
 if(!decode)return to_pick(value,model);
 if(value>=total(model))value=total(model)-1;return to_kind(value,model);
}

/* exp16: the armed lock takes the tapped parameter (macro_ui.c macro_bar_up, every page). 1 = handled. */
int melodic_locks_map(u32 which,u32 key);
/* exp24 items 10/11: the key a melodic lock takes for a tapped cell (Wavetable / Multisample INST keys translated). */
static u32 mel_map_key(void *slot,u32 key){
 /* exp24 item 10: Wavetable / Multisample INST keys onto the existing melodic kinds the M7 already applies
    (melodic_lock_audio.cpp): Osc Level C4 -> Level (native_key 2), Filter Cutoff CE/CF -> Filter (32) or, in the
    Filter 2 block (its cell 5 is Mode D3), Filter 2 (B4), and Resonance 33 there -> Resonance 2 (B5). Envelope
    Decay / Release (1F / 21) and the sends already use the sample keys. */
 void *bar=(void*)W(slot,0x2c);int f2=bar&&H((u8*)bar+0x38+4*0x468,0x9c)==0xd3;
 return key==0xc4?2u:key==0xce||key==0xcf?(f2?0xb4u:0x32u):key==0x33&&f2?0xb5u:key;
}
/* exp24 item 11: in Map mode every cell a tap would map gets a white frame (playground_ui.c sg_children). */
int melodic_locks_lockable(u32 key);
int locks_map_lockable(void *slot){
 u32 a=locks_arm(-1);if(!a||a>4||!slot||B(slot,0x30))return 0;u32 key=H(slot,0x9c);if(!key)return 0;
 if(a>=3)return melodic_locks_lockable(mel_map_key(slot,key));
 void *v=(void*)U->view;u32 model=toolbar_supported(v)?engine(v,0):0,k=locks_direct_kind(key,model);
 return k&&!(model&&k>11&&!synth_ok(k,model))&&k!=kind(2-a);
}
/* exp25 item 2c (the footer says that Map is on and for what). exp26 item 1: a mapping sets the lock slot's
   parameter per PAD (drum / one-shot tracks: the kind is kept per pad, remember() / U->targets) or per TRACK (melodic:
   MelUI kind[] follows the track), never per step. Footer "Map: Pad 3" + "Lock 1" / "Map: Track 2" + "Lock 1" while armed,
   then "Pad 3 · Lock 1" + "Decay" for about three seconds after the tap (two lines: see locks_footer). auto_eu spare bits: 2..7 pad / track + 1 (0 = not
   known), 11 Lock 2, 15 melodic kind, 18..23 kind, 24..31 frames left. */
static u32 map_step(u32 a){
 if(a>=3){extern u32 melodic_locks_track(void);return melodic_locks_track();}
 void *v=(void*)U->view;return toolbar_supported(v)?W(v,0x11400)+1u:0;
}
void locks_mapped(u32 k,u32 melodic){U->auto_eu=(U->auto_eu&~(0xffu<<24|0x3fu<<18|1u<<15))|(k&0x3fu)<<18|(melodic&1u)<<15|180u<<24;}
static char *put(char *d,const char *a){while(*a)*d++=*a++;*d=0;return d;}
/* The footer title column holds about 15 characters beside the step-page clip map / the piano-roll tabs, so the text uses
   its two lines (title, and the second line at +60 that otherwise shows "Seq 1" / "Auto A"): armed "Map: Pad 3" over
   "Lock 1", after the tap "Pad 3 · Lock 1" over "Decay". The second line holds 31 characters on 1.6.8, 7 on 1.6.1. */
#if BENTO_FW>=168
#define LINE2 31u
#else
#define LINE2 7u
#endif
void locks_footer(char *out){
 if(U->magic!=MAGIC)return;u32 w=U->auto_eu,a=(w>>12)&7u,left=w>>24,st=(w>>2)&0x3fu,armed=a&&a<=4;
 if(!armed&&!left)return;
 char t[32],*p=t;const char *lock=(w>>11)&1u?"Lock 2":"Lock 1",*n=lock;
 if(armed)p=put(p,"Map: ");
 if(st){p=put(p,(armed?a>=3:(w>>15)&1u)?"Track ":"Pad ");if(st>=10)*p++=(char)('0'+st/10);*p++=(char)('0'+st%10);*p=0;if(!armed)p=put(p," \xb7 ");}
 if(!armed||!st)p=put(p,lock);
 if(!armed){U->auto_eu=w-(1u<<24);u32 k=(w>>18)&0x3fu;
  if((w>>15)&1u){extern const char *melodic_lock_title(u32);n=melodic_lock_title(k);}
  else{u32 m=toolbar_supported((void*)U->view)?engine((void*)U->view,0):0;n=k<12?native_choices[k]:m==9?tom_names[k-12]:m==7?clap_names[k-20]:k<30?synth_names[k-12]:"";}}
 put(out,t);
 if(armed&&!st)return;
 u32 i=0;while(n[i]&&i<LINE2){out[0x60+i]=n[i];i++;}out[0x60+i]=0;
}
int locks_map_tap(void *slot){
 u32 a=locks_arm(-1);if(!a||!slot)return 0;u32 key=H(slot,0x9c);if(!key)return 0;
 if(a>=3)return melodic_locks_map(a-3,mel_map_key(slot,key));
 void *v=(void*)U->view;u32 model=toolbar_supported(v)?engine(v,0):0,which=a-1,k=locks_direct_kind(key,model);
 if(!k||(model&&k>11&&!synth_ok(k,model))){NFN(0x08104c00,void(*)(const char*))("Lock: not lockable");return 1;}
 if(k==kind(1-which)){NFN(0x08104c00,void(*)(const char*))("Lock: target already used");return 1;}
 setkind(which,k);setpick(which,k);if(which)U->choosing2=0;else U->choosing=0;locks_mapped(k,0);locks_arm(B(MODEL,0x12c)==0x27?0:5);remember(); /* exp23: 5 = go back to the step page */
 if(toolbar_supported(v)&&B(MODEL,0x12c)==0x27)refresh(v);
 return 1;
}
/* exp23 (23 Nov: tap the lock cell, go to INST, pick the parameter): after the pick the step page the tap came
   from is shown again (deferred to the 10 Hz tick: not from inside the touch handler of the page that goes away), and
   leaving for any other main page while armed cancels the mapping. Arm values 5 / 6 = return to the drum step page /
   the piano roll. */
void melodic_locks_cancel(void);
void locks_nav_tick(void){
 u32 a=locks_arm(-1);if(!a)return;u32 page=B(MODEL,0x12c);
 if(a>=5){locks_arm(0);u32 target=a==5?0x27u:0x17u;if(a<=6&&page!=target)NFN(0x081420ec,void(*)(void*,u32,u32,u32,u32))(MODEL,target,0,0,0);return;}
 if(page==2||page==0x1e||page==0x21||page==0x20||page==0x1f||page==0xb||page==0xc||page==0x13||page==0x1a){
  if(a<=2){U->choosing=0;U->choosing2=0;}else melodic_locks_cancel();
  locks_arm(0);
 }
}
/* exp24 item 4 (a step tapped on the screen appears late, pads are fast). Cause: the native step cell commits a
   tap on touch UP (1.6.8 0815F1F0: held < 1 s -> toggle 0815EEB8; down 0815F048 only remembers the cell, +114A4, and
   its press time, +11420), to tell a tap from a drag (paint across cells, +114A0) and a 1 s hold (no toggle); stock does
   the same. Pads add on press. Ours: an EMPTY step under a held finger is added at the next UI tick, and the gesture
   becomes the native paint with "on" (+114A1), so the release adds nothing and a drag keeps adding. A step that is on
   still goes off on release (hold + encoder edits it). Select mode consumes the touch before the native down. */
void step_tap_early(void){
 if(B(MODEL,0x12c)!=0x27)return;void *v=step_current_view();if(!v)return;
 u32 i=W(v,0x114a4);if(i>31u||B(v,0x114a0)||!W(v,0x11420+i*4))return;
 if(NFN(0x0815bcb4,int(*)(void*,u32))(v,i)&255)return;
 W(v,0x11420+i*4)=0;B(v,0x114a1)=1;B(v,0x114a0)=1;
 NFN(0x0815d114,void(*)(void*,u32))(v,i);
}

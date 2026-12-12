#include "native_ids.h" /* 1.6.8 port: NKEY/NUI */
/* P14 note-owned p-locks in melodic Event encoders 7 and 8. */
#include "fx_shared.h"
#include "step_lock_shared.h"
#include "ratchet_ui.h"
#include "ui_native.h"
#define MRT __attribute__((section(".text.bank1e")))
#define PK1 NKEY(0x1dau)
#define PK2 NKEY(0x1e4u)
#define AUTO_ACTION 0x1059u
void **melodic_lock_state_slot(void);int mel_audio_prepare(u32);
int melodic_lock_registry(int);u32 melodic_lock_pack(u32,u32,u32);
int melodic_locks_choose(void*,u32,u32);u32 locks_ratchet_get(u32);int seq_merged(void*);
typedef struct {u32 view,seq,owner,kind[2],pick[2],shift,changed,selection,scratch,error,track_type,hs;} MelUI; /* exp30 hs: bits 0/1 what the Prob cell turns (0 step, 1 ratchet, 2 lock condition), bit 2 the Ratchet cell turns Shape */
#define zero ui_zero
__attribute__((weak,noinline,section(".text.sls"))) void ui_zero(void *p,u32 n){for(u32 i=0;i<n;i++)((u8*)p)[i]=0;}
static MelUI *state(int create){void **slot=melodic_lock_state_slot();if(!slot)return 0;if(*slot)return *slot;if(!create)return 0;
 u32 n=(sizeof(MelUI)+31)&~31u,p=ui_alloc(n,n+32);if(!p)return 0;zero((void*)p,n);*slot=(void*)p;return *slot;}
static u32 type(u32 owner){return ui_type(&owner);}
static int limited(MelUI *s){return s->track_type!=15;}
#if BENTO_FW>=171
/* exp3n: the Ladder's Cutoff / Env / Decay (kinds 32..34) on every pitched track, last in both lists */
static int allowed(MelUI *s,u32 k){return k&&((k<=11&&(!limited(s)||k==1||k==3||k==4||k==5||k==7||k>=9))||(limited(s)&&(k==30||k==31))||(k>=32&&k<=34));}
static u32 to_kind(MelUI *s,u32 pick){static const u8 ks[14]={0,1,3,4,5,30,31,7,9,10,11,32,33,34};return limited(s)?ks[pick<14?pick:0]:pick<12?pick:pick<15?pick+20u:0;}
static u32 to_pick(MelUI *s,u32 k){if(!limited(s))return k>=32?k-20u:k;for(u32 i=0;i<14;i++)if(to_kind(s,i)==k)return i;return 0;}
static u32 ld_kind(u32 key){return key==0x20du?32u:key==0x210u?33u:key==0x211u?34u:0u;}   /* the Track FX page's Ladder encoders (tap-to-map) */
#else
static int allowed(MelUI *s,u32 k){return k&&((k<=11&&(!limited(s)||k==1||k==3||k==4||k==5||k==7||k>=9))||(limited(s)&&(k==30||k==31)));}
static u32 to_kind(MelUI *s,u32 pick){static const u8 ks[11]={0,1,3,4,5,30,31,7,9,10,11};return limited(s)?ks[pick<11?pick:0]:pick<12?pick:0;}
static u32 to_pick(MelUI *s,u32 k){if(!limited(s))return k;for(u32 i=0;i<11;i++)if(to_kind(s,i)==k)return i;return 0;}
#define ld_kind(key) 0u
#endif
/* R6.7b: seq=1 also accepts the Seq view (native Sequence tab 1) of pitched tracks, for transpose. */
static int ctx(MelUI *s,void *v,int seq){
 u32 owner=W(v,0x11cd08),current=0,t=type(owner),tab=B(v,0x125dac);
 if(B(MODEL,0x12c)!=0x17||B(v,0x125dae)||(tab!=0&&!(t==14&&tab==1)&&!(seq&&tab==1&&t!=14))||!(t==14||t==15||t==18||t==19)||!W(v,0x11cd00)||W(MODEL,0x144)!=W(v,0x11cd00)||!ui_owner(&current)||current!=owner)return 0;
 if(s->seq!=W(v,0x11cd00)||s->owner!=owner){s->seq=W(v,0x11cd00);s->owner=owner;s->kind[0]=4;s->kind[1]=5;s->selection=0;s->shift=s->changed=s->error=0;}
 s->view=(u32)v;s->track_type=t;if(t==18||t==19)mel_audio_prepare(owner);return 1;
}
static int context(MelUI *s,void *v){return ctx(s,v,0);}
static void *container(MelUI *s){void *node=0;if(!NFN(0x0812dfe8,int(*)(void*,u32,void*))((void*)W(MODEL,0),s->seq,&node)||!node)return 0;void *c=(u8*)node+12;return W(c,0x3000)<=511?c:0;}
static int selected(void *v,u32 id){void *g=(u8*)v+0x38;u32 n=W(g,0x1254);if(n>511)return 0;for(u32 i=0;i<n;i++){u32 x=0;if(NFN(0x08174d70,int(*)(void*,u32,void*))(g,i,&x)&&id==x)return 1;}return 0;}
static int first(MelUI *s,void *v,u32 *out){void *c=container(s);if(!c)return 0;for(u32 i=0;i<W(c,0x3000);i++){if(!NFN(0x0810d2c0,int(*)(void*,u32,void*))(c,i,out))break;if(B(out,0)==1&&selected(v,out[3]))return 1;}return 0;}
static void refresh(void *v){NFN(0x081599bc,void(*)(void*))(v);}
static int scratch(MelUI *s){if(s->scratch)return 1;u32 p=ui_alloc(0x3004,0x3020);if(!p)return 0;s->scratch=p;return 1;}
static void edit(MelUI *s,void *v,u32 which,u32 word){
 void *c=container(s);if(!c||!scratch(s)){s->error=2;return;}void *temp=(void*)s->scratch;NFN(0x0810d16c,void(*)(void*))(temp);u32 n=W(c,0x3000),e[6],count=0;
 for(u32 i=0;i<n;i++){if(!NFN(0x0810d2c0,int(*)(void*,u32,void*))(c,i,e))return;if(B(e,0)!=1||!selected(v,e[3]))continue;
  u32 packed;
  if(which==2){extern u32 locks_condition_word(u32,u32);packed=locks_condition_word(e[5],word);}
  else if(which>=3)packed=rt_ui_word(e[5],which-3,(int)word); /* R6.14 ratchet field */
  else{u32 a,b;lock_slots(e[5],&a,&b);if(which==0)a=word;else b=word;
   if(lock_kind(a)&&lock_kind(a)==lock_kind(b)){s->error=1;return;}packed=melodic_lock_pack(e[5],a,b);}
  if(packed==0xffffffffu){s->error=2;return;}if(packed==e[5])continue;e[5]=packed;NFN(0x0810d176,void(*)(void*,void*))(temp,e);count++;
 }
 if(!count)return;
 ui_touch(&s->seq);NFN(0x08136544,void(*)(void*,void*,void*))(MODEL,&s->seq,temp);
 W(MODEL,NOFF_MODEL_CHANGED)=1;u32 ev[5]={EV171(0xc7),s->seq,0,0,0};NFN(0x08173272,void(*)(void*,void*))((u8*)MODEL+0x160,ev);
}
static const char *const titles[12]={"Target","Level","Pitch","Pan","Filter","Resonance","Attack","Env 1 Decay","Sustain","Env 1 Release","Delay Send","Reverb Send"};
static const char *target_title(u32 k){return k==30?"Filter 2":k==31?"Resonance 2":k==32?"Ladder Cut":k==33?"Ladder Env":k==34?"Ladder Dec":k<=11?titles[k]:titles[0];}
static __attribute__((noinline,section(".pad"))) void parameter(MelUI *s,void *v,u32 i,u32 key,int value){
 H(v,0x11bcc0+2*i)=key;W(v,0x11bcd0+4*i)=(u32)value;W(v,0x11bca0+4*i)=s->seq;
 void *bar=(u8*)v+0x55f0,*slot=(u8*)bar+0x38+i*0x468;
 NFN(0x08170656,void(*)(void*,u32,const char*))(bar,i,0);ui_slot_set(slot,key,value);
}
/* R6.6 Berlin-school transpose: Transpose (Off/On) and Mode (Chromatic/Diatonic), keys 9D/9E. exp29:
 * they moved to the Perform page's pad row (perf_ui.c); the Seq view's encoders 7/8 are empty for now. */
/* R6.8b: a new transposition (or Transpose on/off) rebuilds the Seq view's encoder row. */
__attribute__((noinline,section(".pad5"))) void tr_changed(void){
 MelUI *s=state(0);void *v=s?(void*)s->view:0;
 if(v&&ctx(s,v,1)&&B(v,0x125dac)==1&&s->track_type!=14)refresh(v);
}
/* exp30 (26 Nov) note selected, Event tab: Note | Velocity | Prob (tap) | Start | Length | Ratchet (tap: Shape) | Lock 1 | Lock 2.
 * The native header built Event, Start, Note, Length, Velocity, Prob in slots 0..5 (Event goes: Left/Right step through
 * the notes); the native keys keep their values and handles, only their place changes. Prob turns the step probability,
 * the ratchet probability or the lock condition (tap); Ratchet turns Count or Shape (tap) and shows a picture. */
#define MEL_COND NKEY(0x199) /* the lock condition readout key (title Lock Prob); 198 stays the Auto-view condition */
static u32 mel_prob_key(MelUI *s,u32 native){u32 f=s->hs&3u;return f==1?RT_KEY_PROB:f==2?MEL_COND:native;}
static __attribute__((noinline)) void mel_held_cells(MelUI *s,void *v){
 u32 e[6]={0};int has=first(s,v,e);if(!has)s->hs=0;
 if(!rt_ui_registry()||H(v,0x11bcc0)==H(v,0x11bcc0+4))return;
 u32 r=W((void*)0x30031484u,0);static const u8 from[5]={2,4,5,1,3};u32 k[6],x[6],h[6],lo[6],hi[6],n[6];void *bar=(u8*)v+0x55f0;
 for(u32 i=1;i<6;i++){void *sl=(u8*)bar+0x38+i*0x468;k[i]=H(v,0x11bcc0+2*i);x[i]=W(v,0x11bcd0+4*i);h[i]=W(v,0x11bca0+4*i);lo[i]=W(sl,0x450);hi[i]=W(sl,0x454);n[i]=W(sl,0x90);if(!k[i])return;}
 for(u32 i=0;i<5;i++){u32 j=from[i],key=k[j];int val=(int)x[j];const char *t=(const char*)W((void*)(r+key*32),4);void *sl=(u8*)bar+0x38+i*0x468;
  if(i==2&&(s->hs&3u)){key=mel_prob_key(s,key);val=(s->hs&3u)==1?rt_ui_value(e[5],3):(int)cond_pos(lc_condition(e[5]));t=(s->hs&3u)==1?"Ratchet Prob":"Lock Prob";}
  parameter(s,v,i,key,val);W(v,0x11bca0+4*i)=h[j];ui_slot_title(sl,t);
  if(key==k[j]&&B(sl,0x9e)==2){W(sl,0x450)=lo[j];W(sl,0x454)=hi[j];W(sl,0x90)=n[j];} /* the native header's clip ranges (Start, Length), not the registry's */
  if(i==2&&(s->hs&3u))NFN(0x08170656,void(*)(void*,u32,const char*))(bar,2,has?((const char**)0x081b6000u)[val]:"Select note");}
 u32 sh=(s->hs>>2)&1u;parameter(s,v,5,sh?RT_KEY_SHAPE:RT_KEY_COUNT,rt_ui_value(e[5],sh));ui_slot_title((u8*)bar+0x38+5*0x468,sh?"Ratchet Shape":"Ratchet");
 NFN(0x08170656,void(*)(void*,u32,const char*))(bar,5,s->error==2?"No lock memory":!has?"Select note":rt_ui_text(e[5]));
}
/* exp30 marks (ratchet_ui.c), from the piano view's child paint (melodic_eu_glyph_paint). */
void melodic_hs_paint(void *v,void *paint){
 MelUI *s=state(0);
 {extern int seq_merged_paint(void*,void*);if(seq_merged_paint(v,paint))return;} /* exp30 merged Seq view: Length dots, Lane ring */
#if BENTO_FW==171
 /* p171 s17 (exp3j: no dots under Chord type): a tap there switches Chord type <-> Progression; in Chord mode the
    native slot shows the two tap dots (Progression mode hides the slots and the Chord view draws its own) */
 u32 cvdots=0;{extern int chord_view_visible(void);if(chord_view_visible()&&B(MODEL,0x12c)==0x17&&!B(v,0x55f0+0x30)){void *sl=(u8*)v+0x55f0+0x38;if(!B(sl,0x30)){hs_marks(sl,paint,2,0x100u);cvdots=1;}}}
#endif
 if(!s||s->view!=(u32)v||s->track_type==14||B(MODEL,0x12c)!=0x17||B(v,0x125dac)||B(v,0x125dae)||s->seq!=W(v,0x11cd00)||B(v,0x55f0+0x30))return;
 void *bar=(u8*)v+0x55f0;u32 e[6];int has=first(s,v,e);
 for(u32 i=0;i<8;i++){void *slot=(u8*)bar+0x38+i*0x468;u32 n=9,a=0,k=H(v,0x11bcc0+2*i);
  if(i==2&&has){n=3;a=s->hs&3u;}else if(i==5&&has&&(k==RT_KEY_COUNT||k==RT_KEY_SHAPE)){n=2;a=(s->hs>>2)&1u;}else if(i>=6&&k==(((s->shift>>(i-6))&1u)?(i==7?PK2:PK1):native_key(s->kind[i-6])))n=0;
#if BENTO_FW==171
  if(i==0&&cvdots)continue;
#endif
  hs_marks(slot,paint,n,a|0x100u);} /* tight: page 17 */
 if(has&&H(v,0x11bcc0+10)==RT_KEY_COUNT||has&&H(v,0x11bcc0+10)==RT_KEY_SHAPE)hs_ratchet((u8*)bar+0x38+5*0x468,paint,e[5],W(v,0x11bcd0+4));
}
void melodic_locks_header(void *v){
 MelUI *s=state(1);if(!s||!ctx(s,v,1)||!melodic_lock_registry(s->track_type!=14&&limited(s)))return;
 if(B(v,0x125dac)==1&&s->track_type!=14)rt_ui_publish(s->owner,(int)rt_ui_grid_ticks(W(v,0x11cd14)),-1); /* R6.14: Step Len = one ratchet step */
 /* exp29: Transpose / Mode moved to the Perform page; the Seq view's encoders 7/8 stay empty for now. */
 if(B(v,0x125dac)==1&&s->track_type!=14){for(u32 j=0;j<2;j++){parameter(s,v,6+j,0,0);ui_slot_title((u8*)v+0x55f0+0x38+(6+j)*0x468,"");}return;}
 if(s->track_type==14){
  if(B(v,0x125dac)==1){parameter(s,v,7,NKEY(0x1df),(int)W(v,0x125da8));return;}
  u32 e[6]={0};int has=first(s,v,e);u32 c=lc_condition(e[5]),value=cond_pos(c);
  void *bar=(u8*)v+0x55f0;parameter(s,v,7,NKEY(0x198),(int)value);
  NFN(0x08170656,void(*)(void*,u32,const char*))(bar,7,s->error?"No lock memory":has?0:"Select note");return;
 }
 u32 e[6]={0},slots[2];int has=first(s,v,e);lock_slots(e[5],&slots[0],&slots[1]);if(s->selection!=(has?e[3]:0)){s->shift=0;for(u32 j=0;j<2;j++){u32 k=lock_kind(slots[j]);if(allowed(s,k))s->kind[j]=k;}if(s->kind[0]==s->kind[1])s->kind[1]=s->kind[0]==5?4:5;s->selection=has?e[3]:0;}
 for(u32 j=0;j<2;j++){
  u32 choosing=(s->shift>>j)&1u,k=s->kind[j],key=choosing?(j?PK2:PK1):native_key(k),w=has?slots[j]:0;
  int value=choosing?(int)to_pick(s,s->pick[j]):lock_kind(w)==k?decode_value(w):k==4?1000:0;
  void *bar=(u8*)v+0x55f0,*slot=(u8*)bar+0x38+(6+j)*0x468;
  parameter(s,v,6+j,key,value);
  char label[32];u32 at=0;extern u32 locks_arm(int);int mapping=choosing&&locks_arm(-1)==3+j;const char *p=mapping?"":j?"Lock 2 ":"Lock 1 ";while(*p)label[at++]=*p++;{p=mapping?"Map" /* exp24 item 5: the cell shows just "Map" */:target_title(choosing?0:k);}while(*p&&at<30)label[at++]=*p++;if(!choosing&&has&&lock_kind(w)==k&&at<30)label[at++]='*';label[at]=0;
  ui_slot_title(slot,label);
  if(s->error)NFN(0x08170656,void(*)(void*,u32,const char*))(bar,6+j,s->error==1?"Target already used":"No lock memory");
  else if(!choosing&&(!has||lock_kind(w)!=k))NFN(0x08170656,void(*)(void*,u32,const char*))(bar,6+j,has?"--":"Select note");
 }
 if(!B(v,0x125dac))mel_held_cells(s,v); /* exp30 */
}
int melodic_locks_event(void *v,void *event){
 if(H(event,0)==AUTO_ACTION){u32 seq=W(v,0x11cd00),value=!W(v,0x125da8),e[5]={EV171(0xcf),seq,NKEY(0x1df),value,0};return NFN(0x0815a598,int(*)(void*,void*))(v,e),1;}
 MelUI *s=state(0);if(!s||!ctx(s,v,1)||H(event,0)!=EV171(0xcf))return 0;u32 key=W(event,8);int value=(int)W(event,12);
 if(rt_ui_field(key)<4&&rt_ui_field(key)!=2&&s->track_type!=14){if(!B(v,0x125dac)){s->error=0;edit(s,v,3+rt_ui_field(key),(u32)value);refresh(v);}return 1;}
 if(key==MEL_COND&&s->track_type!=14&&!B(v,0x125dac)&&(s->hs&3u)==2){s->error=0;edit(s,v,2,cond_code(value));refresh(v);return 1;} /* exp30: Lock Prob */
 if(B(v,0x125dac)==1&&s->track_type!=14)return 0; /* exp29: Transpose / Mode are on the Perform page now */
 if(s->track_type==14){if(key!=NKEY(0x198)||B(v,0x125dac))return 0;s->error=0;edit(s,v,2,cond_code(value));refresh(v);return 1;}
 if(key==PK1||key==PK2)return melodic_locks_choose(v,key,(u32)value);
 for(u32 j=0;j<2;j++)if(!(s->shift&(1u<<j))&&key==native_key(s->kind[j])){s->error=0;edit(s,v,j,encode_value(s->kind[j],value));refresh(v);return 1;}
 return 0;
}
int melodic_locks_choose(void *v,u32 key,u32 value){
 MelUI *s=state(0);if(!s||!context(s,v)||(key!=PK1&&key!=PK2))return 0;
 {u32 j=key==PK2,k=to_kind(s,value);s->error=0;
  if(!(s->shift&(1u<<j)))return 1;
  if(k&&!allowed(s,k))return 1;
  if(k&&k==s->kind[1-j]){s->error=1;refresh(v);return 1;}
  s->pick[j]=k;if(k)s->kind[j]=k;refresh(v);return 1;}
}
void melodic_locks_proj(void *model,u32 down){
 (void)model;(void)down;
}
extern void *piano_current_view(void);
static int touch_slot(MelUI *s,void *slot){
 {extern int seq_merged_length_slot(void*,void*);void *pv=piano_current_view();if(seq_merged_length_slot(pv,slot))return 4;} /* exp30: merged Seq view Length; exp37: also a drum clip's (no melodic state, pv 0: the extension takes the page's view) */
 if(!s||!s->view||!ctx(s,(void*)s->view,1))return -1;void *v=(void*)s->view;   /* exp3u: also the merged Seq view's note row (tab 1) - tap-to-map from there */
 if(B(v,0x30)||B(v,0x55f0+0x30))return -1;
 if(s->track_type!=14&&!B(slot,0x30)){u32 e[6];u32 k=H(slot,0x9c); /* exp30: Prob and Ratchet switch on a tap (a note selected) */
  if(slot==(u8*)v+0x55f0+0x38+2*0x468&&H(v,0x11bcc0)!=H(v,0x11bcc0+4)&&H(v,0x11bcc0+10)==(((s->hs>>2)&1u)?RT_KEY_SHAPE:RT_KEY_COUNT)&&first(s,v,e))return 2;
  if(slot==(u8*)v+0x55f0+0x38+5*0x468&&(k==RT_KEY_COUNT||k==RT_KEY_SHAPE)&&first(s,v,e))return 5;}
 for(u32 j=0;j<2;j++)if(slot==(u8*)v+0x55f0+0x38+(6+j)*0x468&&!B(slot,0x30)&&H(slot,0x9c)==((s->shift&(1u<<j))?(j?PK2:PK1):native_key(s->kind[j])))return (int)j;
 return -1;
}
u32 melodic_locks_touch_context(void *slot){
 MelUI *s=state(0);int j=touch_slot(s,slot);if(j<0)return 0;if(j==4)return ((2166136261u^(u32)slot)*16777619u^W(slot,0xa0))|1u;
 void *v=(void*)s->view,*g=(u8*)v+0x38;u32 n=W(g,0x1254);
 if(n>511)return 0;u32 h=((2166136261u^(u32)slot)*16777619u^s->seq)*16777619u;
 h=(h^s->owner)*16777619u;h=(h^s->kind[0])*16777619u;h=(h^s->kind[1])*16777619u;h=(h^n)*16777619u;
 for(u32 j=0;j<n;j++){u32 id=0;if(!NFN(0x08174d70,int(*)(void*,u32,void*))(g,j,&id))return 0;h=(h^id)*16777619u;}
 return h?h:1;
}
int melodic_locks_touch(void *slot,int twice){
 MelUI *s=state(0);int j=touch_slot(s,slot);if(j<0)return 0;
 if(j==4){extern int seq_merged_length_tap(void*);return seq_merged_length_tap(piano_current_view());} /* exp30: Length bars <-> steps */
 void *v=(void*)s->view;s->error=0;
 if(j==2){s->hs=(s->hs&~3u)|(((s->hs&3u)+1u)%3u);refresh(v);return 1;} /* exp30: Step -> Ratchet -> Lock Prob */
 if(j==5){s->hs^=4u;refresh(v);return 1;} /* exp30: Ratchet Count <-> Shape */
 if(twice){s->shift&=~(1u<<j);edit(s,v,(u32)j,0);refresh(v);return 1;}
 if(!melodic_lock_registry(limited(s)))return 1;
 extern u32 locks_arm(int);
 if(s->shift&(1u<<j)){s->shift&=~(1u<<j);locks_arm(0);if(!s->pick[j])edit(s,v,(u32)j,0);}
 else{s->pick[j]=s->kind[j];s->shift|=1u<<j;locks_arm(3+j);} /* exp16: armed: the next tapped parameter is the target */
 refresh(v);
 return 1;
}
void melodic_locks_menu(int pitched){
 MelUI *s=state(0);int event_page=pitched&&s&&s->view&&!B((void*)s->view,0x125dac);
 for(u32 m=0;m<20;m++){u8 *menu=(u8*)0x30030168u+m*0xe0;if(W(menu,0)!=0xf9)continue;u32 n=B(menu,0xcc);if(n>9)continue;
  for(u32 i=0;i<n;i++){void *cell=menu+4+i*20;u32 code=W(cell,0);
   if(code==NUI(0x102d)||code==AUTO_ACTION){W(cell,0)=event_page?AUTO_ACTION:NUI(0x102d);W(cell,4)=(u32)(event_page?"Show/Hide Automation":"Clear Auto");}
  }
 }
}
/* Register loaded synth tracks before PLAY, including projects whose SEQ page
   has not been visited. Only UI-side lookups/allocation, never on the M7. */
void melodic_register_tracks(void){
 if(!W(MODEL,0))return; /* no project tree during startup/empty-session navigation */
 for(u32 i=0;i<8;i++){u32 owner=0;if(NFN(0x08133960,u32(*)(void*,u32,void*))(MODEL,i,&owner)&&owner){u32 t=type(owner);if(t==18||t==19)mel_audio_prepare(owner);}}
}

/* exp16: the armed melodic lock takes the tapped parameter (step_lock_ui.c locks_map_tap). */
int melodic_locks_map(u32 j,u32 key){
 extern u32 locks_arm(int);extern u32 locks_direct_kind(u32,u32);MelUI *s=state(0);if(!s||j>1){locks_arm(0);return 0;}
 u32 k=locks_direct_kind(key,0);if(!k)k=key==0xb4?30u:key==0xb5?31u:ld_kind(key);
 if(!k||!allowed(s,k)){NFN(0x08104c00,void(*)(const char*))("Lock: not lockable");return 1;}
 if(k==s->kind[1-j]){NFN(0x08104c00,void(*)(const char*))("Lock: target already used");return 1;}
 {extern void locks_mapped(u32,u32);locks_mapped(k,1);} /* exp25 item 2c: footer */
 s->kind[j]=k;s->pick[j]=k;s->shift&=~(1u<<j);locks_arm(B(MODEL,0x12c)==0x17?0:6);if(s->view&&B(MODEL,0x12c)==0x17)refresh((void*)s->view); /* exp23: 6 = go back to the piano roll */
 return 1;
}

int melodic_locks_lockable(u32 key){extern u32 locks_direct_kind(u32,u32);MelUI *s=state(0);if(!s)return 0;u32 k=locks_direct_kind(key,0);if(!k)k=key==0xb4?30u:key==0xb5?31u:ld_kind(key);return k&&allowed(s,k);} /* exp24 item 11 */
void melodic_locks_cancel(void){MelUI *s=state(0);if(s)s->shift&=~3u;} /* exp23: leaving for another main page while armed */
const char *melodic_lock_title(u32 k){return target_title(k);} /* exp25 item 2c: footer "Step 5: Env 1 Decay" */
/* exp26 item 1: the track (1..8) whose melodic locks the mapping sets (kinds are per track), 0 = not known. */
u32 melodic_locks_track(void){MelUI *s=state(0);if(!s||!s->owner)return 0;for(u32 i=0;i<8;i++){u32 o=0;if(NFN(0x08133960,u32(*)(void*,u32,void*))(MODEL,i,&o)&&o==s->owner)return i+1u;}return 0;}
/* exp30: the native piano page handles encoder 1 itself (its Event encoder never reaches the slot; on the Auto tab also
   encoders 5/6 under its Targets area); with Note / Length / Quant there, the
   turn goes to the slot's native increment (08171E44, as for encoders 2..8: acceleration, range) and the new value to the
   view as the 0xCF record the page posts for the other encoders. */
int melodic_note_turn(u32 index,int delta){
 if(!delta||B(MODEL,0x12c)!=0x17||index>7)return 0;void *v=piano_current_view();if(!v||B(v,0x55f0+0x30))return 0;
 if(index==0&&B(v,0x125dac)==1&&seq_merged(v)){extern int seq_merged_event_turn(void*,int);if(seq_merged_event_turn(v,delta))return 1;} /* exp30: Lane Off Event = the next / previous note; exp33: one per native list unit (seqview.c); exp3p: 0 = the note row shows (Note: the slot below) */
 else if(index==0){MelUI *s=state(0);if(!s||(void*)s->view!=v||s->track_type==14||B(v,0x125dac)||B(v,0x125dae)||s->seq!=W(v,0x11cd00))return 0;
  u32 k=H(v,0x11bcc0+10);if(k!=RT_KEY_COUNT&&k!=RT_KEY_SHAPE)return 0;}
 else if(!((index==4||index==5)&&B(v,0x125dac)==2&&seq_merged(v)))return 0; /* exp30: Length / Quant under the native Auto tab's Targets area */
 void *sl=(u8*)v+0x55f0+0x38+index*0x468;u32 before=W(sl,0xa0);NFN(0x08171e44,void(*)(void*,int))(sl,delta);u32 after=W(sl,0xa0);
 if(after!=before){u32 e[5]={EV171(0xcf),W(v,0x11bca0+index*4),H(v,0x11bcc0+index*2),after,0}; /* what the page posts for its other encoders */
  extern int piano_event(void*,void*);if(!piano_event(v,e))NFN(0x0815a598,int(*)(void*,void*))(v,e);}
 return 1;
}

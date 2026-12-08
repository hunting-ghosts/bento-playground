/* exp54 (6 Dec 2026: move our drum synth edit pages out of the firmware image, flash room for the 1.7.1 port): the
 * drum synth edit page (Kick, Snare, HiHat, Clap, Tom, Metal on a one-shot pad) as code overlay OVL_DSY. The code is the
 * 1.6.8 firmware code unchanged (translated copy of eu4_work/integration/kick_ui.c and playground_ui.c's drum page picture,
 * build of exp47..exp52d), only renamed where it was a firmware entry: kick_ui_before -> before, kick_ui_after -> after,
 * kick_ui_event -> event, drum_panel_rows -> arrow, drum_panel_focus_fix -> focus_fix,
 * playground_ui.c panel_paint -> panel_paint. The firmware keeps the entries as stubs (the old K16 forwarders and hook
 * sites stay), the sound side (KNOBS, drum_panel's values, save / load, Undo copies, engine assign, the M7 engines), the
 * descriptor registry (its titles must stay in flash) and the footer rule drum_panel_toolbar (every frame's header pass; panel_header_refresh uses a copy here), and calls this through hook 8 (port/ext_ui.c ext_pg; ovl.c pages):
 *   op 32 before(view)              kick_ui_before, after kit_seq_bind + init
 *   op 35 focus_fix()               drum_panel_focus_fix, after its view / page check
 *   op 36 arrow(code, index)        drum_panel_rows, Up / Down pressed with the page shown
 *   op 37 after(view)               kick_ui_after with the page active (1 = done, kit_seq_after included)
 *   op 38 event(view, event, model) kick_ui_event, CF message on a drum synth pad, after kit_seq_event + init
 *   op 39 panel_paint(PG, bar, ctx) playground_ui.c panel_paint, after its checks and the focus fix
 * Without the overlay every op answers 0: the pad shows the native sample page (U->active is never set).
 * Headers come from the firmware build this ext.bin is linked against (build_ext.py: translated eu4_work/integration).
 * GPL-3.0-or-later. */
#include "native_ids.h"
#include "step_lock_shared.h"
#include "kick_knobs.h"
#include "drum_models.h"
#include "kit_seq.h"
#include "../drums/syncussion_attack.h"
#include "../drums/mod_matrix.h"
/* the image's own copies of these (exported, build_fx.py UI_EXPORTS), never a second one in an overlay */
#define ui_post pgx_ui_post
#define ui_get pgx_ui_get
#define ui_type pgx_ui_type
#define ui_commit pgx_ui_commit
#define ui_owner pgx_ui_owner
#define ui_child pgx_ui_child
#define ui_touch pgx_ui_touch
#define ui_name pgx_ui_name
#define ui_slot_set pgx_ui_slot_set
#define ui_slot_title pgx_ui_slot_title
#define ui_slot pgx_ui_slot
#define ui_alloc pgx_ui_alloc
#include "ui_native.h"
#undef ui_post
#undef ui_get
#undef ui_type
#undef ui_commit
#undef ui_owner
#undef ui_child
#undef ui_touch
#undef ui_name
#undef ui_slot_set
#undef ui_slot_title
#undef ui_slot
#undef ui_alloc
int ui_get(void*,unsigned,void*);void ui_commit(void);void ui_slot_set(void*,unsigned,int);void ui_slot(void*,unsigned,int,const char*);
typedef unsigned short u16;
#include "pg_state.h"
#include "pgpaint.h"
#define MODEL ((void*)0x30025300u)
#define PAD_KEY NKEY(0x1aau)
#define LOAD_KEY NKEY(0x1adu)
#define U ((volatile ViewState*)0x24043d20u)
typedef struct {u32 magic,view,active,third,wave;} ViewState;
#define DIAG(t,a,b,c,e) ((void)0)
/* firmware helpers (kick_ui.c, exported for this overlay) */
void kick_init(void);int kick_registry(u32);KickKnob *kick_entry(u32,u32);void kick_update(KickKnob*,u32,u32);
u32 kick_attack_value(KickKnob*);u32 kick_motion_value(KickKnob*,u32,u32);int kick_drum_stale(void*);
#define init kick_init
#define registry kick_registry
#define entry kick_entry
#define update kick_update
#define attack_value kick_attack_value
#define motion_value kick_motion_value
#define drum_stale kick_drum_stale
int kick_ui_supported(void*);int drum_assign(u32,u32*,u32);int drum_panel(void*,u32*);u32 pg_drum_header(int);
int kit_seq_toolbar(void*);void kit_seq_header_reset(void*);
#pragma clang section text=".ovl.dsy" rodata=".ovl.dsy.ro"
#pragma clang attribute push (__attribute__((target("long-calls"))), apply_to=function)
/* kick_ui.c's names and small helpers (same text) */
static const char attack_name[]="Attack";
static const char *const model_names[]={"Kick","Snare","HiHat","Clap","Tom","Metal"};
static u32 model_slot(u32 m){return m==15?5:m==3?1:m==5?2:m==7?3:m==9?4:0;}
static const char click_name[]="Click";
static const char *const names[7]={"Tune","Decay","Tone","Impact","Sweep","Sweep Dec","Punch"};
static const char *label(u32 m,u32 i){
 if(m==15)return sync_labels[i];
 return m==3?snare_labels[i]:m==5?hat_labels[i]:m==7?clap_labels[i]:m==9?tom_labels[i]:names[i];}
static const unsigned short top[8]={2,NKEY(0x1a0),NKEY(0x1a1),NKEY(0x1a2),NKEY(0x1a4),NKEY(0x1a5),NKEY(0x1a6),NKEY(0x1a9)};
static const unsigned short bottom[8]={2,3,4,0xe5,0x36,0x37,0x32,0x33};
static int panel_model(u32 m){return (m>=1&&m<=9&&(m&1u))||m==15;}
static u32 panel_mix(void){return (U->active>>8)&1u;}
static u32 panel_engine_row(void){return !panel_mix()&&kit_seq_holding()&&kit_seq_step_focus(-1);}
static u32 panel_strip(void){return !panel_mix()&&kit_seq_holding();}
static int panel_visible(void){
 void *v=(void*)U->view;
 return U->magic==0x3756494bu&&panel_model(U->active>>16)&&v&&
  B(MODEL,0x12c)==8&&W(v,0)==0x081a14ecu&&!B(v,0x30)&&kick_ui_supported(v)==(int)(U->active>>16);
}
static int toolbar(void*);static void focus_fix(void);
static void panel_header_refresh(void){
 void *root=(void*)0x300366e8u;
 if(W(root,0)!=0x081b6560u||!panel_visible())return;
 u8 snapshot[NSIZE_HDR];u8 *current=(u8*)root+0x34;
 /* The native header may be applied before this editor has bound its pad. */
 if(current[NOFF_HDR(0x1c2)]!=8)return;
 for(u32 i=0;i<sizeof(snapshot);i++)snapshot[i]=current[i];
 toolbar(snapshot);kit_seq_toolbar(snapshot);
 {extern int oneshot_footer(void*);oneshot_footer(snapshot);} /* exp14: the footer label follows the selected pad (it stayed on "01 Kick") */
 int changed=0;for(u32 i=0;i<sizeof(snapshot);i++)if(snapshot[i]!=current[i]){changed=1;break;}
 if(!changed)return;
 B(root,NOFF_ROOT_LAYOUT)=1;
 NFN(0x08181c7c,void(*)(void*,void*))(root,snapshot);
}


/* drum_panel_toolbar (a copy for panel_header_refresh; the firmware keeps its own for every frame's header pass) */
static int toolbar(void *out){
 if(!out||!panel_visible())return 0;
 kit_seq_header_reset(out);
 int changed=B(out,0)!=0;B(out,0)=0;
 /* These existing FX tab actions are reused only on the sample editor. */
 for(u32 i=0;i<4;i++)if(B(out,NOFF_HDR(0x74)+i*48+0x21)){B(out,NOFF_HDR(0x74)+i*48+0x21)=0;changed=1;}
 /* R6.3: the native WAV tab in slot 5 gives way to Motion (Synth · Mix · Motion). */
 if(!B(out,NOFF_HDR(0x74)+5*48+0x20)){B(out,NOFF_HDR(0x74)+5*48+0x20)=1;changed=1;}
 /* exp10: one page - the Synth/Mix tabs go, the footer is the title + Motion. */
 for(u32 i=3;i<5;i++){u8 *r=(u8*)out+NOFF_HDR(0x74)+i*48;if(!r[0x20]){for(u32 j=0;j<48;j++)r[j]=j==0x20;changed=1;}}
 return changed;
}

static u32 pad(void *v){u32 n=0;ui_get((u8*)v+0x87bc,0x73,&n);return n<16?n:0;}

static void rows(void *v,int custom){
 u32 handle=W(v,0x87bc);u32 model=custom?kick_ui_supported(v):0;
 for(u32 row=0;row<3;row++)for(u32 i=0;i<8;i++){
  W(v,0x701c+row*0x50+i*4)=handle;
  H(v,0x703c+row*0x50+i*2)=custom?(row==0?(drum_count(model)<7&&i>=6?0:top[i]):row==1?bottom[i]:model==1&&i==0?CLICK_KEY:0):H(v,0x6fdc+row*16+i*2);
#ifdef BENTO_SYNCUSSION
  if(custom&&model==15&&row==0&&i<2)H(v,0x703c+i*2)=i==0?kick_keys[0]:CLICK_KEY;
  if(custom&&model<=9&&row==0)H(v,0x703c+i*2)=i<drum_count(model)?kick_keys[i]:model==1&&i==7?CLICK_KEY:0;
  if(custom&&model<=9&&row==2)H(v,0x703c+row*0x50+i*2)=i==0?LOAD_KEY:0;
#endif
 }
}

#ifdef BENTO_SYNCUSSION
static const unsigned short panel_hidden[]={0x7f30,0x7e60,0x8000,0x803c,0x8078,0x715c,0x710c,0x8284,0x8244,0x8204,0x8194,0x8124};
#endif

/* kick_ui_before after kit_seq_bind and init (resident stub) */
static void before(void *v){
#ifdef BENTO_DRUM_DIAG
 init(); /* a stale reset clears the log pointer: run it first */
 {DiagLog *d=diag_log(1);u32 h=W(v,0x87bc),m=kick_ui_supported(v),o=h^(m<<24)^((u32)v<<4);if(d&&d->last_o!=o){d->last_o=o;KickKnob *x=existing(h);diag(4,(u32)v,h,m|(B(MODEL,0x12c)<<8)|(B(v,0x87cc)<<16),(x?MOD_ENGINE(x->reserved):0xffu)|(diag_slot(h)<<8));}}
#endif
 u32 model=kick_ui_supported(v);
#ifdef BENTO_SYNCUSSION
 if(U->view==(u32)v&&panel_model(U->active>>16)&&model!=(U->active>>16)){
  void *group=(void*)W((u8*)v+0x38,0x2c);
  if(group)NFN(0x08172cdc,void(*)(void*))(group);
  B((u8*)v+0x38,0x30)=0;B((u8*)v+0x2430,0x30)=0;
  B(v,0x4828+0x30)=(u8)U->third;B(v,0x71c0+0x30)=(u8)U->wave;
  for(u32 i=0;i<12;i++)B(v,panel_hidden[i]+0x30)=(U->wave>>(8+i))&1u;
  extern void drum_panel_cancel_touch(void);drum_panel_cancel_touch();
 }
 u32 keep=0;
 if(model&&(U->active>>16)!=model)U->active=0;
#else
 u32 keep=0;
#endif
 int active=model && registry(model);
 if(active){
  if(!U->active || U->view!=(u32)v){
   U->view=(u32)v;U->active=1u|(model<<16)|keep|(pg_drum_header(-1)<<8); /* exp10: first open = synth, then the last choice */U->third=B(v,0x4828+0x30);U->wave=B(v,0x71c0+0x30);
#ifdef BENTO_SYNCUSSION
   for(u32 i=0;i<12;i++)U->wave|=(u32)(B(v,panel_hidden[i]+0x30)!=0)<<(8+i);
#endif
  }
  entry(W(v,0x87bc),model);rows(v,1);
  /* Key zero does not clear native text overrides left by the previous model. */
  for(u32 row=0;row<3;row++)for(u32 i=0;i<8;i++)if(!H(v,0x703c+row*0x50+i*2)){
   void *bar=(u8*)v+0x38+row*0x23f8,*slot=(u8*)bar+0x38+i*0x468;
   NFN(0x081727b6,void(*)(void*,u32,const char*))(bar,i,0);
   ui_slot(slot,0,0,"");
  }
  B(v,0x4828+0x30)=model==1||model==15?0:1;B(v,0x71c0+0x30)=1;
#ifdef BENTO_SYNCUSSION
  if(panel_model(model))B(v,0x4828+0x30)=0;
#endif
 }else if(U->active && U->view==(u32)v){rows(v,0);
 for(u32 row=0;row<3;row++)for(u32 i=0;i<8;i++){
  void *bar=(u8*)v+0x38+row*0x23f8;u32 key=H(v,0x703c+row*0x50+i*2),value=0;
  NFN(0x081727b6,void(*)(void*,u32,const char*))(bar,i,0);
  ui_get((u8*)v+0x87bc,key,&value);
  ui_slot_set((u8*)bar+0x38+i*0x468,key,(int)value);
 }
 B(v,0x4828+0x30)=(u8)U->third;B(v,0x71c0+0x30)=(u8)U->wave;U->active=0;
 /* Only the native constructor (08153560) places this label; restore its
  * rect and text so the drum title is not left in the sample footer. */
 void *title=(u8*)v+0x80b4;if(!W(title,0))return; /* not constructed yet */
 if(W(title,8)!=50||W(title,16)!=216){int r[4]={6,50,318,216};FN(W((void*)W(title,0),0x20),void(*)(void*,void*))(title,r);}
 NFN(0x081809de,void(*)(void*,const char*))(title,"Filename");}
}

static void text_value(void *bar,u32 index,u32 value,int percent){
 char text[16];u32 at=0;if(value>=1000)text[at++]='0'+value/1000%10;if(value>=100)text[at++]='0'+value/100%10;if(value>=10)text[at++]='0'+value/10%10;text[at++]='0'+value%10;
 if(percent)text[at++]='%';else{text[at++]=' ';text[at++]='H';text[at++]='z';}text[at]=0;
 NFN(0x081727b6,void(*)(void*,u32,const char*))(bar,index,text);
}

static const char *drum_panel_label(u32 model,u32 index){return index==7?click_name:index==8?attack_name:label(model,index);} /* run 15: 8 = Metal's Attack column */

static void panel_layout(void *v){
 for(u32 row=0;row<3;row++)if(W((u8*)v+0x38+row*0x23f8,0)!=0x081b5718u)return;
 for(u32 row=0;row<3;row++){
  void *bar=(u8*)v+0x38+row*0x23f8;
  /* Mix takes the switch row's place at its full height. */
  int r[4]={6,row==0?49:row==1?407:382,1268,row==0?333:row==1?73:90}; /* R6.5: Mix strip at the native header strip position (top, 73 px) */
  B(bar,0x30)=(u8)(row&&(row==1)==panel_strip()); /* exp10: the Mix row is the header; a held step's strip takes its place */
  if(W(bar,8)!=(u32)r[1]||W(bar,16)!=(u32)r[3])
   FN(W((void*)W(bar,0),0x20),void(*)(void*,void*))(bar,r);
 }
 void *title=(u8*)v+0x80b4;
 if(W(title,8)!=8||W(title,16)!=39){
  int r[4]={6,8,780,39};
  FN(W((void*)W(title,0),0x20),void(*)(void*,void*))(title,r);
 }
 focus_fix();
}

/* drum_panel_focus_fix */
static void focus_fix(void){
 void *v=(void*)U->view;if(!v||U->magic!=0x3756494bu||B(MODEL,0x12c)!=8)return;
 void *group=(void*)W((u8*)v+0x38,0x2c);if(!group||W(group,0x204)!=3)return;
 /* exp10: the Mix row is the header; a held step's strip (row 2) takes its place while the synth row is active. */
 for(u32 row=0;row<3;row++){u8 *b=(u8*)v+0x38+row*0x23f8,hide=(u8)(row&&(row==1)==panel_strip());if(B(b,0x30)!=hide){B(b,0x30)=hide;B(v,0x31)=1;}}
 u32 want=panel_mix()?1u:panel_engine_row()?2u:0u;
 if(W(group,0x39c)!=want){NFN(0x08172de6,void(*)(void*,u32))(group,want);B(v,0x31)=1;}
 /* exp10 (drum_mix.png): the active header gets open-sided white lines (the SectionGroup draws its box +208 as
  * lines, playground_ui.c sg_children); the synth body has none (box hidden with 1, which no other rule changes). The
  * header labels are dimmed while the synth row is active. R6.5: the box covers the whole selected row. */
 u8 *box=(u8*)group+0x208;void *bar=(u8*)v+0x38+want*0x23f8;
 if(!want)B(box,0x30)=1;else if(B(box,0x30)==1)B(box,0x30)=0;
 int r[4]={(int)W(bar,4),(int)W(bar,8)-(want==1?4:0),(int)W(bar,12),(int)W(bar,16)}; /* header lines at y 4 and 76 (the device cuts rows 0-3, fxv_ui.c) */
 if(W(box,8)!=(u32)r[1]||W(box,16)!=(u32)r[3]||W(box,4)!=(u32)r[0]||W(box,12)!=(u32)r[2]){
  FN(W((void*)W(box,0),0x20),void(*)(void*,void*))(box,r);B(v,0x31)=1;}
 u8 *mix=(u8*)v+0x2430;u8 ink=want==1?0xf2u:UI_LABEL;
 /* exp20 (the screen tears while a Snare sounds, since exp10 - the build this loop came in): the loop compared
    our colour with what the label holds NOW and asked for a repaint of the whole header on every difference. Whenever
    the native bar puts its own colour back on a label (it restyles a slot whose value it refreshes), that became a
    repaint on every UI tick. The colour is still corrected, but a repaint is asked only when OUR choice changed
    (drum_ink_state = the choice last applied); a label the native code restyled is picked up by the next normal
    paint. */
 u32 now=want==1?2u:1u,changed=0;
 for(u32 k=0;k<8;k++)for(u32 j=0;j<2;j++){u8 *l=mix+0x38+k*0x468+(j?0x3c8:0xa8);if(B(l,0x53)!=ink){B(l,0x53)=ink;B(l,0x5c)=1;changed=1;}}
 {extern u32 drum_ink_state(int);if(changed&&drum_ink_state(-1)!=now)B(mix,0x31)=1;drum_ink_state((int)now);}
}

/* drum_panel_rows: Up / Down press (the resident stub checked the message and panel_visible) */
static int arrow(u32 index){
 if(!panel_mix()&&kit_seq_holding()){kit_seq_step_focus(index==1);return 1;}
 /* exp10: Up = the Mix header, Down = the synth body; the choice is remembered (pg_drum_header). */
 u32 mix=index==1;if(mix!=panel_mix()){kit_seq_step_focus(0);U->active=(U->active&~256u)|(mix<<8);pg_drum_header((int)mix);}
 {extern void drum_panel_cancel_touch(void);drum_panel_cancel_touch();}
 void *v=(void*)U->view;panel_layout(v);
 B(v,0x31)=1;B(v,0x38+0x31)=1;B(v,0x4828+0x31)=1;B((void*)0x300366e8u,NOFF_ROOT_LAYOUT)=1;
 return 1;
}

/* kick_ui_after with the drum page active (resident stub); 1 = done (kit_seq_after included, as before) */
static int after(void *v){
 u32 model=kick_ui_supported(v);if(!model)return 1;
 KickKnob *e=entry(W(v,0x87bc),model);void *bar=(u8*)v+0x38;
#ifdef BENTO_SYNCUSSION
 if(panel_model(model)){
  panel_layout(v);
  /* Native sample-info/range widgets otherwise erase cached fader pixels. */
  for(u32 i=0;i<12;i++)B(v,panel_hidden[i]+0x30)=1;
 }
#endif
 for(u32 i=0;i<drum_count(model);i++){
  void *slot=(u8*)bar+0x38+(i+1)*0x468;
#ifdef BENTO_SYNCUSSION
  if(model<=9)slot=(u8*)bar+0x38+i*0x468;
  if(model==15&&i==0)slot=(u8*)bar+0x38;
  if(model==15&&i==0){
   void *mode=(u8*)bar+0x38+0x468;
   u32 attack=motion_value(e,CLICK_KEY,attack_value(e));
   ui_slot(mode,CLICK_KEY,attack,attack_name);
   text_value(bar,1,attack,1);
  }
#endif
  u32 value=motion_value(e,kick_keys[i],e->values[i]);
  ui_slot(slot,kick_keys[i],value,label(model,i));
  u32 column=i+1;
#ifdef BENTO_SYNCUSSION
  if(model<=9||(model==15&&i==0))column=i;
#endif
  text_value(bar,column,i==0?drum_tune_hz(model,value):value,i!=0);
 }
 if(model==1){
  void *third=(u8*)v+0x4828;
  u32 column=0;
#ifdef BENTO_SYNCUSSION
  if(model==1){third=bar;column=7;}
#endif
  void *slot=(u8*)third+0x38+column*0x468;
  u32 value=motion_value(e,CLICK_KEY,CLICKS[e-KNOBS->entries]);
  ui_slot(slot,CLICK_KEY,value,click_name);
  text_value(third,column,value,1);
 }
#ifdef BENTO_SYNCUSSION
 if(panel_model(model)&&model!=15)ui_slot_set((u8*)v+0x4828+0x38,LOAD_KEY,(int)model_slot(model));
#endif
 char title[56];const char *prefix=model_names[model_slot(model)];u32 at=0;while(prefix[at]){title[at]=prefix[at];at++;}const char *pad_text=" / Pad ";for(u32 c=0;pad_text[c];c++)title[at++]=pad_text[c];u32 n=pad(v)+1;if(n>=10)title[at++]='1';title[at++]='0'+n%10;
 title[at]=0;
 NFN(0x081809de,void(*)(void*,const char*))((u8*)v+0x80b4,title);
#ifdef BENTO_SYNCUSSION
 if(panel_model(model))panel_header_refresh();
#endif
 /* Illustrative envelope in the existing native envelope widget. Audio's own
  * amplitude envelope is untouched; pitch-sweep drawing is deferred. */
 NFN(0x0816a9f8,void(*)(void*,u32,u32,u32,u32))((u8*)v+0x710c,0,e->values[1]*10,0,0);
 kit_seq_after(v);return 1;
}

/* kick_ui_event after kit_seq_event, for a CF value message of a drum synth pad (resident stub: model, init) */
static int event(void *v,const void *event,u32 model){
 u32 key=W(event,8);int value=(int)W(event,12);
 for(u32 i=0;i<8;i++)if(key==(i==7?CLICK_KEY:kick_keys[i])){
#ifdef BENTO_SYNCUSSION
  if(panel_model(model)){
   if(i>=drum_count(model)&&!(i==7&&(model==1||model==15)))return 1;
   extern int motion_capture_event(void*);if(motion_capture_event((void*)event)){B(v,0x31)=1;return 1;}
   KickKnob *e=entry(W(v,0x87bc),model);
   int lo=i==0&&drum_family(model)==1?25:0,hi=i==0&&drum_family(model)==1?180:100;
   if(value<lo)value=lo;if(value>hi)value=hi;update(e,i==7&&model==15?8:i,(u32)value);
   ui_commit();
   /* Native turn handling retains its accumulator and updates the slot itself. */
   void *bar=(u8*)v+0x38;
   B(bar,0x31)=1;if(model!=15)B(v,0x4828+0x31)=1;B(v,0x31)=1;return 1;
  }
#endif
  if(i==7&&model!=1)return 1;
  int lo=i==0&&drum_family(model)==1?25:0,hi=i==0&&drum_family(model)==1?180:100;if(value<lo)value=lo;if(value>hi)value=hi;
  update(entry(W(v,0x87bc),model),i,(u32)value);ui_commit();NFN(0x08153df4,void(*)(void*))(v);return 1;
 }
 if(key==PAD_KEY){if(value<1)value=1;if(value>16)value=16;NFN(0x081547e4,void(*)(void*,u32))(v,(u32)value-1);return 1;}
 /* D1: Engine (was Browse) swaps the pad's synth; the pad keeps its place. */
 if(key==LOAD_KEY){if(value<0)value=0;
#ifdef BENTO_SYNCUSSION
 if(value>5)value=5;
 if(panel_model(model)&&panel_engine_row()&&value>4)value=4;
#else
 if(value>4)value=4;
#endif
 if((u32)value!=model_slot(model)||drum_stale(v)){u32 cell=W(v,0x87bc);DIAG(5,cell,model,(u32)value,pad(v));if(!drum_assign(pad(v),&cell,(u32)value))NFN(0x08104dac,void(*)(const char*))("Drum: assign failed");NFN(0x08153df4,void(*)(void*))(v);}return 1;}
 return 0;
}

/* playground_ui.c: the drum page picture (exp13 "drum option D") */
static void step_strip_paint(PG *s,void *ctx,void *bar,u32 model,u32 colour,const KitStep *step){
 (void)s;(void)model;(void)colour;(void)step;
 for(u32 i=0;i<8;i++){
  void *slot=(u8*)bar+0x38+i*0x468;
  if(B(slot,0x30))continue;
  FN(W((void*)W(slot,0),8),void(*)(void*,void*,void*))(slot,ctx,(u8*)bar+4);
 }
}
extern unsigned kit_seq_signature(void);extern int kit_seq_value(unsigned,int,int*);
/* Fader readout: number, unit (1 " Hz", 2 "%"), then the lock-state prefix. */
static int panel_value(char *value,u32 n,u32 unit,u32 key,int raw){
 number(value,n);u32 at=0;while(value[at])at++;
 if(unit==1){value[at++]=' ';value[at++]='H';value[at++]='z';}else if(unit==2)value[at++]='%';
 value[at]=0;
 int status=0;kit_seq_value(key,raw,&status);
 if(status==1||status==2){for(u32 j=at+1;j;j--)value[j]=value[j-1];value[0]=status==2?'*':'=';}
 return status;
}
/* exp13 drum page D pictures ("less hungry" than before, curved like the mockup). One routine: n points 2 px
   apart, gaps closed vertically, amounts a, b 0..100. Envelope e(i) in Q15 by one multiply per point; sine = parabolic, period 256. */
static int dsin(u32 p){int t=(int)(p&127u),y=t*(128-t)>>2;return p&128u?-y:y;} /* +-1024 */
static void drum_tile(void *SURF,int x,int top,int w,int h,u32 kind,int a,int b,u32 colour){
 short y[424];int n=w/2;if(n>424)n=424;if(n<2)return; /* exp14: finer curves, a point every 2 px */
 int mid=top+h/2,amp=h*45/100,base=top+h-4;
 u32 k=32768u-32768u/(u32)(kind==1?4+b*n/400:kind==7?6+b*n/250:8+b*n/180); /* decay per point from b */
 u32 e=32768u,ph=0,step=(u32)((kind==6?1+b/20:3+a/9)*256*256/n),r=0x1234567u;
 for(int i=0;i<n;i++){
  int v;int env=(int)(e>>3); /* Q12 */
  switch(kind){
   case 0:v=mid-amp*env/4096*dsin(ph>>8)/1024;break;                                       /* ringing tone, pitch a, decay b */
   case 1:v=base-(h-8)*(20+a*80/100)/100*env/4096;break;                                    /* sweep: depth a, time b */
   case 2:{int s=n/14;v=i<s?base:i<s+2?base-(h-8)*(30+a*7/10)/100:base-(h-8)*b/160*env/4096;if(i==s+2)e=32768u;break;} /* click a, body b */
   case 3:r=r*1664525u+1013904223u;v=mid-amp*a/100*env/4096*((int)(r>>22)-512)/512;break;  /* noise burst */
   case 4:{int gap=n/(8+(100-a)/8),j=i%gap;if(i/gap>3)j=i-3*gap;v=base-(h-8)*7/10*(i/gap>3?env:j<gap/3?4096-j*4096*3/gap:0)/4096;break;} /* claps: spread a */
   case 5:{int t=(i*2-n)*1024/n,g=1+a/12,q=t*g;v=mid-amp*(q*1024/(1024+(q<0?-q:q)))*(1+g)/g/1024;break;} /* drive curve */
   case 6:v=mid-amp*(10+a*9/10)/100*dsin(ph>>8)/1024;break;                                   /* LFO: depth a, rate b */
   default:{int at=n*(5+a/3)/100;v=i<at?base-(h-8)*i/at:base-(h-8)*env/4096;if(i==at)e=32768u;} /* envelope: attack a, decay b */
  }
  y[i]=(short)v;ph+=step;if(kind!=7||i>=n*(5+a/3)/100)e=e*k>>15;
 }
 for(int i=0;i<n;i++){int c=y[i],d=i?y[i-1]:c,lo=c<d?c:d,hi=c>d?c:d;fill(x+i*2,lo,2,hi-lo+2,colour);} /* as pg_curve (1.6.8 only) */
}
/* playground_ui.c panel_paint after its checks and the focus fix (resident stub) */
static void panel_paint(PG *s,void *bar,void *ctx){
 u32 values[11];int row=drum_panel(bar,values);if(!row)return;
 u32 model=values[10];
 /* 0x131 is the native selected-track property key, not a model byte offset. */
 u32 track=NFN(0x0812eb68,u32(*)(void*,u32))((u8*)MODEL+4,0x131);
 u32 colour=track<8?NFN(0x08142a04,u32(*)(u32))(track):TEXT;
 /* exp10 (drum_mix.png): with the Mix header active the synth body is dimmed. */
 int dim=row==1&&((W((void*)0x24043d20u,8)>>8)&1u);u32 ink=dim?MUTED:TEXT;if(dim)colour=MUTED;
 u32 hash=snapshot_hash(values,sizeof(values))^(u32)bar^(colour<<24)^kit_seq_signature()^(u32)dim;
 if(s->sync_view!=W(bar,0x2c)){s->sync_view=W(bar,0x2c);s->sync_valid=0;}
 u32 bit=1u<<(row-1);
 if(!B(ctx,0)&&(s->sync_valid&bit)&&s->sync_hash[row-1]==hash)return;
 void *SURF=(void*)W(ctx,4);int x=(int)W(bar,4),top=480-(int)W(bar,8)-(int)W(bar,16);
 fill(x,top,W(bar,12),W(bar,16),BG);s->ground=0;
 if(row==2&&top>0)fill(x,0,W(bar,12),top,BG); /* R6.5: the Mix strip (top, 73 px) leaves nothing above the engine row */
 if(row==1){fill(x,74,W(bar,12),top-74,BG);fill(x,SEL_TOP_MIN,W(bar,12),1,BG);} /* exp10: where the header's upper line was drawn (exp14: y 7) */
 KitStep step;if(row==2&&kit_seq_strip_snapshot(bar,&step)){step_strip_paint(s,ctx,bar,model,colour,&step);goto painted;}
 if(row==1){
  /* exp13 (18 Nov, canvas "Drum option D"): the one-shot Pad structure. The engine's controls are one label /
     value row at the encoder positions (selection: white lines above and below, open sides; none while the Mix header
     is active), picture tiles below, aligned with the encoders they belong to, curves in the selected track's colour.
     Section index<<4 | span in columns, consecutive from column 0; the last tile reaches the right edge. One small
     integer curve routine for every engine (drum_tile); the page repaints only when a value changes (hash above). */
  static const char *const heads[]={"Body","Sweep","Transient","Snappy","Noise","Spread","Drive","Tune","Envelope / Filter","Pitch Sweep","Pitch LFO + S&H","Shells"};
  static const u8 groups[6][4]={{0x04,0x12,0x22},{0xb4,0x31},{0x04,0x41},{0x04,0x51},{0x04,0x12,0x61},{0x71,0x83,0x92,0xa2}};
  static const u8 shape[12]={0,1,2,3,3,4,5,0,7,1,6,0}; /* per heading: 0 ringing tone, 1 sweep, 2 transient, 3 noise, 4 claps, 5 drive, 6 LFO, 7 envelope */
  const u8 *g=groups[model==15?5:(model-1)>>1] /* panel models 1,3,5,7,9,15 */;
  int metal=model==15;u32 count=model==1||metal?8:drum_count(model);int amount[8];
  if(!dim){fill(x,80,W(bar,12),1,TEXT);fill(x,146,W(bar,12),1,TEXT);}
  for(u32 i=0;i<8;i++){
   u32 index=metal&&i?(i==1?8:i-1):i; /* Metal: Tune, Attack, then its six controls */
   int a=(int)values[index];if(!i&&drum_family(model)==1)a=(a-25)*100/155;amount[i]=a<0?0:a>100?100:a;
   if(i>=count)continue;int col=x+159*(int)i;
   text_cached(s,ctx,i*2,col+4,84,150,26,drum_panel_label(model,index),MUTED,BIG,CENTRE);
   char value[24];int status=panel_value(value,i?values[index]:drum_tune_hz(model,values[0]),i?(metal?0:2):1,(metal?i==1:i==7)?NKEY(0x1b0u):kick_keys[index],(int)values[index]);
   text_cached(s,ctx,i*2+1,col+4,112,150,26,status==3?"Mixed":status==5?"Empty":status==4&&metal?"No lock":value,ink,BIG,CENTRE);
  }
  for(u32 i=0,at=0;i<4&&g[i];at+=g[i]&15u,i++){
   u32 span=g[i]&15u,last=i==3||!g[i+1];int tx=x+(int)at*159,tw=last?x+(int)W(bar,12)-tx:(int)span*159-4;
   frame(tx,162,tw,258,1,RULE);
   text_cached(s,ctx,50+i,tx,388,tw,26,heads[g[i]>>4],MUTED,BIG,CENTRE);
   drum_tile(SURF,tx+10,176,tw-20,200,shape[g[i]>>4],amount[at],span>1?amount[at+1]:amount[1],colour);
  }
  s->ground=0;
 }
painted:
 s->sync_hash[row-1]=hash;s->sync_valid|=bit;
}
__attribute__((used,noinline)) int dsy_o(u32 op,u32 a,u32 b,u32 c,u32 d){
 (void)d;
 switch(op){
  case 32:before((void*)a);return 1;
  case 35:focus_fix();return 1;
  case 36:return arrow(b);
  case 37:return after((void*)a);
  case 38:return event((void*)a,(const void*)b,c);
  case 39:panel_paint((PG*)a,(void*)b,(void*)c);return 1;
 }
 return 0;
}
#pragma clang attribute pop
#pragma clang section text="" rodata=""

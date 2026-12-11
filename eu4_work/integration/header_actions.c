#include "native_ids.h" /* 1.6.8 port: NKEY/NUI */
/* CH2: custom actions in the native persistent header.
 *
 * The header snapshot (0x1C4 bytes) holds six 48-byte action records at +0x74:
 *   +0x00 label (<=31 chars)  +0x20 empty  +0x21 active tab  +0x22 tab group
 *   +0x2C action id
 * Native apply 0817FAF8 always copies label/id, but it only applies the
 * per-slot visibility while the header root's layout flag (+0x117C) is set.
 * Page navigation (0818012C) arms that flag; the first apply clears it.
 * An action added on a later tick therefore keeps the hidden state of the
 * empty slot it replaced. header_sync re-arms the flag when the set of our
 * actions differs from the header that is currently applied (root+0x34).
 */
#include <stdint.h>
#include "header_actions.h"
#include "kit_seq.h"
#define ROOT ((uint8_t*)0x30034d48u)
#define ROOT_VTABLE 0x081b3680u
#define REC(p,i) ((uint8_t*)(p)+NOFF_HDR(0x74u)+(unsigned)(i)*48u)
static unsigned rid(const uint8_t *r){return (unsigned)r[44]|((unsigned)r[45]<<8);}
static int custom(unsigned id){return id>=0x1051u&&id<=KIT_SEQ_ACTION;}
static int free_slot(const uint8_t *r){return !rid(r)&&!r[0]&&!r[0x22];}
int header_action_lit(void *out,unsigned id,const char *label,int lit){
 for(unsigned i=0;i<6;i++){
  uint8_t *d=REC(out,i);if(rid(d)!=id)continue;
  int change=d[0x20]!=0||d[0x21]!=(lit?1:0);d[0x20]=0;d[0x21]=lit?1:0;unsigned n=0;
  do{if(d[n]!=(uint8_t)label[n])change=1;d[n]=(uint8_t)label[n];}while(label[n++]&&n<31);
  d[31]=0;return change;
 }
 /* Rightmost free normal slot: directly left of Undo on SEQ pages. */
 for(int i=5;i>=0;i--){
  uint8_t *d=REC(out,i);if(!free_slot(d))continue;
  for(unsigned j=0;j<48;j++)d[j]=0;unsigned n=0;
  do{d[n]=(uint8_t)label[n];}while(label[n++]&&n<31);
  d[31]=0;d[0x21]=lit?1:0;d[44]=(uint8_t)id;d[45]=(uint8_t)(id>>8);return 1;
 }
 return 0;
}
int header_action(void *out,unsigned id,const char *label){return header_action_lit(out,id,label,0);}
/* CH5: a custom view tab in slot 0, left of the native tab group (Step,
   Sequence). While it is active the native tabs are shown inactive. */
int header_tab(void *out,unsigned id,const char *label,int active){
 uint8_t *d=REC(out,0);int change=0;
 if(rid(d)!=id){if(rid(d)||d[0])return 0;for(unsigned j=0;j<48;j++)d[j]=0;d[44]=(uint8_t)id;d[45]=(uint8_t)(id>>8);change=1;}
 unsigned n=0;do{if(d[n]!=(uint8_t)label[n])change=1;d[n]=(uint8_t)label[n];}while(label[n++]&&n<31);d[31]=0;
 if(d[0x20]||d[0x22]!=1||d[0x21]!=(active?1:0))change=1;d[0x20]=0;d[0x22]=1;d[0x21]=active?1:0;
 if(active)for(unsigned i=1;i<6;i++){uint8_t *t=REC(out,i);if(t[0x22]&&t[0x21]){t[0x21]=0;change=1;}}
 return change;
}
/* P17 (on P16: Step/Seq stay lit while Chord or Euclid is selected).
 * The native apply sets each button's selected state (+AC, 0816A5E6) only
 * while the layout flag is armed, and a tap on a native tab changes that state
 * by itself. Comparing records with the applied snapshot therefore misses it;
 * compare with the buttons' actual state (normal +54C, tab +A2C, 0xD0 each). */
static int stale_buttons(const uint8_t *out){
 int ours=0,stale=0;for(unsigned i=0;i<6;i++)if(custom(rid(REC(out,i))))ours=1;if(!ours)return 0;
 for(unsigned i=0;i<6;i++){
  const uint8_t *a=REC(out,i);if(!rid(a)||a[0x20])continue;
  const uint8_t *w=ROOT+(a[0x22]?NOFF_ROOT_TABS:NOFF_ROOT_SLOTS)+i*0xd0u;
  if(*(volatile const uint8_t*)(w+0xac)!=(a[0x21]?1:0)){
   /* P18 (on P17: Seq stayed lit beside Chord/Euclid): set the widget's
      selected state directly too (0816A5E6, the native apply's own setter). */
   ((void(*)(const uint8_t*,unsigned))0x0816a5e7u)(w,a[0x21]?1u:0u);stale=1;
  }
 }
 return stale;
}
void header_sync(const void *out){
 if(*(volatile uint32_t*)ROOT!=ROOT_VTABLE)return;
 if(stale_buttons((const uint8_t*)out)){*(volatile uint8_t*)(ROOT+NOFF_ROOT_LAYOUT)=1;return;}
 const uint8_t *cur=ROOT+0x34u;
 if(((const uint8_t*)out)[NOFF_HDR(0x194)]!=cur[NOFF_HDR(0x194)]||((const uint8_t*)out)[NOFF_HDR(0x195)]!=cur[NOFF_HDR(0x195)]){*(volatile uint8_t*)(ROOT+NOFF_ROOT_LAYOUT)=1;return;} /* P17 burger */
 int tab=0;for(unsigned i=0;i<6;i++)if(rid(REC(out,i))==0x1055u||rid(REC(cur,i))==0x1055u||rid(REC(out,i))==0x1054u||rid(REC(cur,i))==0x1054u)tab=1;
 for(unsigned i=0;i<6;i++){
  const uint8_t *a=REC(out,i),*b=REC(cur,i);
  if(tab&&a[0x22]&&a[0x21]!=b[0x21]){*(volatile uint8_t*)(ROOT+NOFF_ROOT_LAYOUT)=1;return;}
  if(!custom(rid(a))&&!custom(rid(b))&&rid(a)!=NUI(0x1032u)&&rid(b)!=NUI(0x1032u))continue;
  if(rid(a)!=rid(b)||a[0x20]!=b[0x20]||a[0x21]!=b[0x21]||a[0x22]!=b[0x22]){*(volatile uint8_t*)(ROOT+NOFF_ROOT_LAYOUT)=1;return;}
 }
}

/* P12: slot 0 overlaps the native pad selector on hardware. Use an explicit
 * visible slot and normal button, independently of the native tab group. */
static __attribute__((noinline)) int header_fixed(void *out,unsigned slot,unsigned id,const char *label,int lit,unsigned group){
 if(slot>=6)return 0;uint8_t *d=REC(out,slot);int changed=rid(d)!=id||d[0x20]||d[0x22]!=group||d[0x21]!=(lit?1:0);
 unsigned n=0;do{if(d[n]!=(uint8_t)label[n])changed=1;d[n]=(uint8_t)label[n];}while(label[n++]&&n<31);d[31]=0;
 d[0x20]=0;d[0x21]=lit?1:0;d[0x22]=(uint8_t)group;d[44]=(uint8_t)id;d[45]=(uint8_t)(id>>8);return changed;
}
/* exp29: out of the full .kitevent cave (12 B over after outliner changes) */ int header_fixed_action(void *out,unsigned slot,unsigned id,const char *label,int lit){return header_fixed(out,slot,id,label,lit,0);}
/* R6 (spec): sequencer footers mirror the SEQ cycle, right-aligned,
   current view lit. One-shot pages 27 and 17 show the identical buttons; ids
   that live on the other page are cross-page navigation actions 1081..1084.
   Views: 1 Euclid, 2 Steps, 3 Piano, 4 Auto, 5 Chord, 6 melodic Euclid. */
__attribute__((section(".pad3"))) int nav_footer(void *out,int one_shot,unsigned cur,unsigned page,int select_lit,const char *select_text){
#ifdef BENTO_NO_CHORD_EDITOR
 /* exp8 build switch (13 Nov): no Chord view; melodic Steps, Seq, Auto, Euclid right-aligned in slots 1-4 */
 static const uint16_t ids[3][5]={{0x1081,0x1082,0x1083,EV171(0x4b),0},{0x1055,EV171(0x49),EV171(0x4a),0x1084,0},{EV171(0x49),EV171(0x4a),EV171(0x4b),0x1061,0}};
 static const char *const labels[2][5]={{"Euclid","Steps","Seq","Auto",0},{"Steps","Seq","Auto","Euclid",0}};
#else
 static const uint16_t ids[3][5]={{0x1081,0x1082,0x1083,EV171(0x4b),0},{0x1055,EV171(0x49),EV171(0x4a),0x1084,0},{EV171(0x49),EV171(0x4a),EV171(0x4b),0x1060,0x1061}};
 static const char *const labels[2][5]={{"Euclid","Steps","Seq","Auto",0},{"Steps","Seq","Auto","Chord","Euclid"}}; /* R6.3: Piano renamed Seq */
#endif
 /* R6.3: no Pads/Seq button (Left+Right toggles it); right-aligned,
  * Select rightmost; one-shot views take slots 1-4, slot 0 stays empty. */
#ifdef BENTO_NO_CHORD_EDITOR
 int c=0;unsigned row=one_shot?(page==0x27):2;
 {uint8_t *d=REC(out,0);for(unsigned j=0;j<48;j++){uint8_t v=j==0x20;if(d[j]!=v)c=1;d[j]=v;}}
 for(unsigned i=0;i<4;i++)c|=header_fixed(out,1+i,ids[row][i],labels[!one_shot][i],cur==i+(one_shot?1:i==3?3:2),1); /* melodic Euclid = view 6 */
#else
 int c=0;unsigned row=one_shot?(page==0x27):2,n=one_shot?4:5,first=one_shot?1:0;
 if(one_shot){uint8_t *d=REC(out,0);for(unsigned j=0;j<48;j++){uint8_t v=j==0x20;if(d[j]!=v)c=1;d[j]=v;}}
#if BENTO_FW>=168
 /* exp28: one-shot footer Steps | Seq | Euclid | Drummer (Select stays in slot 5); the Drummer comes from the
    SD-card extension - without it slot 4 is Auto as before (Auto is also reached with the SEQ button). */
 if(one_shot){extern int ext_drum(unsigned,unsigned,unsigned);static const uint8_t order[3]={1,2,0},view[4]={2,3,1,4};int drum=ext_drum(10,0,0);
  for(unsigned i=0;i<4;i++){unsigned k=i<3?order[i]:3;c|=header_fixed(out,1+i,i==3&&drum?0x1087u:ids[row][k],i==3&&drum?"Drummer":labels[0][k],cur==(i==3&&drum?8u:view[i]),1);}}
 else
#endif
 if(!one_shot){ /* exp30: melodic Steps | Seq | Chord | Euclid, right-aligned; Seq = the merged Seq/Auto view (lit on tab 1 and 2) */
  static const uint8_t mk[4]={0,1,3,4};uint8_t *d=REC(out,0);for(unsigned j=0;j<48;j++){uint8_t v=j==0x20;if(d[j]!=v)c=1;d[j]=v;}
  for(unsigned i=0;i<4;i++){unsigned k=mk[i];c|=header_fixed(out,1+i,ids[row][k],labels[1][k],cur==k+2||(k==1&&cur==4),1);}}
 else
 for(unsigned i=0;i<n;i++)c|=header_fixed(out,first+i,ids[row][i],labels[!one_shot][i],cur==i+(one_shot?1:2),1);
#endif
 c|=header_fixed(out,5,0x1051,select_text,select_lit,0);
 return c;
}
/* Final native apply boundary: some device callers bypass the model snapshot
 * hook. Prepare the exact snapshot that is about to become visible. */
int header_remove_undo(void *out){int changed=0;for(unsigned i=0;i<6;i++){uint8_t *r=REC(out,i);if(rid(r)!=NUI(0x1032u))continue;for(unsigned j=0;j<48;j++)r[j]=0;r[0x20]=1;changed=1;}return changed;}
extern int mod_toolbar(void*,void*);extern int piano_eu_toolbar(void*,void*);extern int drum_seq_toolbar(void*,void*);extern int perf_toolbar(void*,void*);
__attribute__((used,retain)) void device_header_prepare(void *out){
 kit_seq_header_reset(out);
 void *model=(void*)0x30024b00u;extern void macro_periodic(void*);macro_periodic(out);extern void perf_readout(void*);perf_readout(out);mod_toolbar(model,out);piano_eu_toolbar(model,out);drum_seq_toolbar(model,out);perf_toolbar(model,out);
 extern int pg_mixer_toolbar(void*,void*);pg_mixer_toolbar(model,out);
 extern int pg_launch_toolbar(void*,void*);pg_launch_toolbar(model,out);
 extern int fx_toolbar(void*,void*);fx_toolbar(model,out);
#ifdef BENTO_SYNCUSSION
 extern int drum_panel_toolbar(void*,void*);drum_panel_toolbar(model,out);
#endif
 extern void macro_readout(void*);macro_readout(out);
 kit_seq_toolbar(out);
 extern int oneshot_footer(void*);oneshot_footer(out); /* run 18: one-shot INST Kit | Pad | Recording/WAV | Mute/Motion */
#if BENTO_FW>=168
 extern int ms_toolbar(void*);ms_toolbar(out); /* exp12: Multisample MATRIX + Motion */
#endif
 {extern void locks_footer(char*) __attribute__((weak));if(locks_footer)locks_footer((char*)out);} /* exp25 item 2c: "Map: Step 5", then "Step 5: Decay" (step_lock_ui.c) */
#if BENTO_FW>=168
 {extern void *piano_current_view(void);extern int seq_merged(void*);char *o2=(char*)out+0x60;   /* exp47: no "Auto A" under the clip name in the SEQ views - only the merged Seq view with a lane on keeps it */
  if(*(__attribute__((aligned(1))) uint32_t*)o2==0x6f747541u){unsigned pg=*(volatile uint8_t*)((uint8_t*)model+0x12c);  /* "Auto" as one unaligned word (space) */
   if(pg==0x1bu)o2[0]=0;else if(pg==0x17u){void *pv=piano_current_view();if(!(pv&&*(volatile uint8_t*)((uint8_t*)pv+0x125dac)==2&&seq_merged(pv)))o2[0]=0;}}}
#endif
 header_remove_undo(out);
 /* P17: Projects / Settings / Date-Time live only in the Performance page burger. */
 extern int burger_mode(void);unsigned page=*(volatile uint8_t*)((uint8_t*)model+0x12c);
 int mode=burger_mode();{extern int fx_screen_active(void);if(fx_screen_active())mode=3;} /* exp3r: Track FX */
 if(mode>=2&&page==0x1a){((uint8_t*)out)[NOFF_HDR(0x194)]=mode==3?0xf2u:(uint8_t)EV171(0xf9u); /* exp3r (9 Dec): Track FX (mode 3) = the stock Tracks menu (1.7.1 F2) */ /* exp3r (burger audit 2): 1.7.1 numbers its menus +2 - F9 is the Multisample menu there */((uint8_t*)out)[NOFF_HDR(0x195)]=0;}
 extern void seq_nav_menus(int);seq_nav_menus(mode);header_sync(out);
}

__attribute__((section(".stepstrings"))) int header_fixed_tab(void *out,unsigned slot,unsigned id,const char *label,int active){
 return header_fixed(out,slot,id,label,active,1);
}

/* P20 (on P18/P19: Step flickered beside Chord; plain buttons rejected).
 * Root vtable slot 13 (0817FFB8) handles header events 68/69/6A {id at +8,
 * on at +C}; 68 lights the tab with that id (0817FEEC). The piano view posts
 * 68 {49/4A/4B, on} for its own tab when it rebuilds. While Chord or Euclid is
 * shown those requests are dropped, so the native tab lights stay off. */
extern int piano_custom_view(void);extern int drum_eu_view(void);
__attribute__((used,retain)) void header_root_event(void *root,void *event){
 const uint8_t *e=(const uint8_t*)event;unsigned code=e[0]|(e[1]<<8),id=e[8]|(e[9]<<8);
 unsigned on=e[12]|e[13]|e[14]|e[15];
 extern int pg_mixer_compressor(void);
 if(code==NEV(0x68u)&&on&&id>=NHID(0x108u)&&id<=NHID(0x10bu)&&pg_mixer_compressor())return;
 if(code==NEV(0x68u)&&on&&(id==NEV(0x49u)||id==NEV(0x4au)||id==NEV(0x4bu))&&(piano_custom_view()||drum_eu_view()))return; /* P21: also the one-shot Euclidean view (on P20) */
 extern int drum_tab_mismatch(unsigned);if(code==NEV(0x68u)&&on&&drum_tab_mismatch(id))return; /* W14 HW3 Sequence flicker */
 /* R6.6 (Auto stripes flicker on one-shot tracks): on page 17 a one-shot's
    footer is ours (nav_footer lights Auto via record +21); the native piano
    view's own tab-light events would fight it. */
 {extern int nav_one_shot(void);if(code==NEV(0x68u)&&id>=NEV(0x49u)&&id<=NEV(0x4bu)&&*(volatile uint8_t*)(0x30024b00u+0x12cu)==0x17u&&nav_one_shot())return;}
 /* exp37 (the Seq footer button blinked when Lane was turned on / off, open since exp32; emulator: one frame unlit
    on a melodic track): Lane switches the native piano tab (Off = Seq tab 1, A-D = Auto tab 2) and the view posts 68 for
    its own tab id (4A / 4B), which unlit our "Seq" for a frame until nav_footer lit it again. While the merged Seq view is
    shown the footer is ours: those events are dropped (as for one-shots above). */
 {extern void *piano_current_view(void);extern int seq_merged(void*);if(code==NEV(0x68u)&&id>=NEV(0x49u)&&id<=NEV(0x4bu)&&*(volatile uint8_t*)(0x30024b00u+0x12cu)==0x17u&&seq_merged(piano_current_view()))return;}
 ((void(*)(void*,void*))0x0817ffb9u)(root,event);
}

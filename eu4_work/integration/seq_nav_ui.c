#include "native_ids.h" /* 1.6.8 port: NKEY/NUI */
/* P16: native-style melodic tabs, selection, global Undo/settings access. */
#include "fx_shared.h"
#include "kit_seq.h"
#include "../../chord_work/device.h"
int chord_view_visible(void);void chord_view_set(int);
void piano_mode_set(void*,int);int piano_custom_view(void);int piano_select_toggle(void*);int piano_selecting(void*);
#define PROJECTS 0x1062u
#define SETTINGS 0x1063u
#define DATETIME 0x1064u
#define DELETE_SEL 0x108fu   /* exp3r: burger Delete = the selected steps / notes only (ours; no stock id) */
#if BENTO_FW==171
#define SDCARD (0x1000u|0x0au)   /* exp3r (burger audit): the stock 1.7.1 microSD Mode id 100A (NUI(101D) sent 1021); written so the
                                    1.7.1 constant table does not shift it */
#else
#define SDCARD NUI(0x101d)
#endif
/* R6 burger actions, routed once from the model to the visible editor:
   1086 Clear (piano: the former footer Clear 4D; one-shot: Clear 102C, which
   clears only selected steps when there are any), 1085 Select None. */
void *piano_current_view(void);void *step_current_view(void);
static int nav_menu_action(u32 code){
#if BENTO_FW>=168
 if(code==0x1088u){extern int ext_ui(u32,u32,u32,u32,u32);ext_ui(9,(u32)(B(MODEL,0x12c)==0x17?piano_current_view():step_current_view()),0,0,0);return 1;} /* exp30: burger Step Len (merged Seq view) */
#endif
 u32 page=B(MODEL,0x12c);
 if(code>=0x10b0u&&code<=0x10b6u){extern int ext_ui(u32,u32,u32,u32,u32);ext_ui(17,code,page,0,0);return 1;}   /* exp3s: Duplicate, the Seq burger's pages, lane actions (seqview.c) */
 if(code!=0x1085u&&code!=0x1086u&&code!=DELETE_SEL)return 0;
 /* exp3r (burger audit: Clear emptied the Euclid row's notes, Hits still read 16): in Euclid, Clear = Hits 0 (the generator
    removes the row's notes with Undo, and the header follows) */
 if(code==0x1086u){extern int seq_eu_clear(void*);extern int piano_eu_clear(void);
  if(page==0x27?seq_eu_clear(step_current_view()):piano_custom_view()&&!chord_view_visible()&&piano_eu_clear())return 1;}
 /* exp3r (9 Dec): Clear = the whole clip whatever is selected (the selection is dropped first); Delete = the selected
    steps / notes only, nothing without a selection */
 if(page==0x17){void *v=piano_current_view();if(!v)return 1;
  int sel=(int)W((u8*)v+0x38,0x1254)>0;if(code==DELETE_SEL&&!sel)return 1;
  if(code==0x1085u){extern int piano_select_none(void*);if(sel)piano_select_none(v);return 1;}
  /* Clear = the native Clear Seq (stock Launch menu 1030: every note of the clip, emulator); Delete = 4D (the selected notes) */
  u32 e[5]={code==DELETE_SEL?NEV(0x4d):NUI(0x102cu),W(MODEL,0x144),0,0,0};NFN(0x0815a598,int(*)(void*,void*))(v,e);return 1;}
 if(page==0x27){void *v=step_current_view();if(!v)return 1;
  extern int seq_any_selected(void);int sel=seq_any_selected();if(code==DELETE_SEL&&!sel)return 1;
  if(code!=DELETE_SEL&&sel){u32 n[5]={0x1085u,0,0,0,0};NFN(0x0815d600,int(*)(void*,void*))(v,n);}
  if(code==0x1085u)return 1;
  u32 e[5]={NUI(0x102cu),0,0,0,0};NFN(0x0815d600,int(*)(void*,void*))(v,e);return 1;}
 return 1;
}
__attribute__((section(".steptext"))) int seq_nav_global(void *model,void *event){
 {extern int ext_ui(u32,u32,u32,u32,u32);if(H(event,0)==0x1051u&&ext_ui(18,0,0,0,0))return 1;} /* exp3s: the Select release after Select + Left / Right (Shift) */
 if(kit_seq_event(0,event))return 1;
 extern int native_fx_event(void*,void*);if(native_fx_event(model,event))return 1;
 extern int oneshot_event(void*);if(oneshot_event(event))return 1; /* run 18: one-shot Pad -> Kit */
#if BENTO_FW>=168
 extern int ms_matrix(void*);if(ms_matrix(event))return 1; /* exp12: Multisample MATRIX */
#endif
 extern int perf_navigation(void*);if(perf_navigation(event))return 1;
 extern int nav_event(void*);if(nav_event(event))return 1;
 if(nav_menu_action(H(event,0)))return 1;
 u32 code=H(event,0),page=code==PROJECTS?0x13:code==SETTINGS?0x1a:code==DATETIME?0x19:0;
 if(!page)return 0;
 NFN(0x081420ec,void(*)(void*,u32,u32,u32,u32))(model,page,0,0,1);return 1;
}
/* exp3m (8 Dec): the Euclid tab tapped again in the melodic Euclid view = the piano roll (Seq) of the same clip;
   from there the tab brings the Euclid view back. Not in .pad3 (full). */
static __attribute__((noinline)) int eu_retap(void *v){
 if(!piano_custom_view()||chord_view_visible())return 0;u32 e[5]={NEV(0x4a),0,0,0,0};piano_mode_set(v,0);NFN(0x0815a598,int(*)(void*,void*))(v,e);return 1;}
__attribute__((section(".pad3"))) int seq_nav_event(void *v,void *event){
 if(seq_nav_global(MODEL,event))return 1;
 u32 code=H(event,0);
 /* P22 (no way out of the automation view). Chord/Euclid draw over
    the Step editor, so leave the native Automation tab (2) first. */
#ifdef BENTO_NO_CHORD_EDITOR
 if(code==0x1061&&B(v,0x125dac)==2){u32 e[5]={NEV(0x49),0,0,0,0};NFN(0x0815a598,int(*)(void*,void*))(v,e);}
#else
 if((code==0x1060||code==0x1061)&&B(v,0x125dac)==2){u32 e[5]={NEV(0x49),0,0,0,0};NFN(0x0815a598,int(*)(void*,void*))(v,e);}
#endif
#ifndef BENTO_NO_CHORD_EDITOR /* exp8 build switch: no Chord view */
 if(code==0x1060){if(!chord_view_visible()){piano_mode_set(v,0);chord_view_set(1);NFN(0x081599bc,void(*)(void*))(v);}return 1;}
#endif
 if(code==0x1061&&eu_retap(v))return 1;
 if(code==0x1061){chord_view_set(0);piano_mode_set(v,1);return 1;}
 {extern int chord_clear_current(void);if(code==NEV(0x4d)&&chord_view_visible()&&chord_clear_current())return 1;} /* P24: Clear in chord mode = the whole selected chord */
 if(code==0x1051)return piano_select_toggle(v);
 {extern int piano_select_all(void*);if(code==0x1065)return piano_select_all(v);} /* W14 HW3 Select All */
 if(code==NEV(0x49)||code==NEV(0x4a)||code==NEV(0x4b)){chord_view_set(0);piano_mode_set(v,0);return 0;}
 return 0;
}
/* Rebuild F9 on every header apply. mode 0: native sequence actions;
 * 1: pitched SEQ (sequence actions, Automation, Chord Bank on the chord view);
 * 2 (P17, owner plan): the Performance page burger holds Projects, Settings and
 * Date / Time, and nothing else does. At most 9 cells. */
int chord_bank(void);
static __attribute__((noinline,section(".steptext"))) void cells(u8 *menu,const u32 *keys,const char *const *names,u32 n){ /* R6.10: .text full */
 for(u32 i=0;i<n;i++){void *c=menu+4+i*20;for(u32 j=0;j<5;j++)W(c,j*4)=0;W(c,0)=keys[i];W(c,4)=(u32)names[i];W(c,16)=1;}B(menu,0xcc)=(u8)n;
}
void seq_nav_menus(int mode){
 /* R6 (spec): one burger for every sequencer, F9 (page 17) and FA
    (page 27): Double, Halve, Cut, Copy, Paste, Clear, Clear Auto,
    Select All / Select None, Undo. Chord view: Chord Bank replaces Clear Auto. */
 static const char *const perf_names[]={"Projects","Settings","SD-card mode"};
 static const u32 perf_keys[]={PROJECTS,SETTINGS,SDCARD}; /* R6.7: native SD-card menu key (stock menus 0814FC68/08150026/08150542); 100A was unhandled */
 u32 page=B(MODEL,0x12c),id=page==0x27?EV171(0xfau):EV171(0xf9u); /* p171 s16: native menu ids +2 in 1.7.1 (FB/FC; menu table dump) */int any=0;
 if(mode==1){
  if(page==0x17){void *v=piano_current_view();any=v&&(int)W((u8*)v+0x38,0x1254)>0;} /* native selected-note count */
  else{extern int seq_any_selected(void);any=seq_any_selected();}
 }
 for(u32 m=0;m<20;m++){
  u8 *menu=(u8*)0x30030168u+m*0xe0;u32 n=B(menu,0xcc);if(n>10)continue;u32 mid=W(menu,0);
  if(mode==1&&mid==id){
   /* exp3s (9 Dec): the Stepper (ext op 8) and the Drummer (drum op 8) fill the burger while shown; otherwise the
      tables live in the extension (seqview.c sk_menu, op 16: Steps / Seq Notes+Auto pages / Chord / Euclid; the menu's
      index rides along for the page switch's reopen) */
   {extern int ext_ui(u32,u32,u32,u32,u32);extern int ext_drum(u32,u32,u32);
    if(!ext_ui(8,(u32)(page==0x17?piano_current_view():step_current_view()),(u32)menu,0,0)&&!ext_drum(8,(u32)menu,0))ext_ui(16,(u32)menu,page|m<<8,(u32)any,0);}
   continue;
  }
  if(mid==EV171(0xf4u)&&n>2&&!W(menu,4+2*20)){W(menu,4+2*20)=EV171(0x3fu);W(menu,8+2*20)=(u32)"Load";W(menu,20+2*20)=1;continue;} /* run 18: bank burger Load (native 3F, the empty cell) */
  if(mid==EV171(0xf5u)&&mode==2){
   /* exp19: Load left the footer (only Save stays there); it is the first burger entry (native action 8B). */
   /* exp3r (burger audit 2): no "Projects" entry on the Projects view itself */
   /* exp3r (9 Dec): Pack and Plugins back, stock 1.7.1 ids (menu F7: Pack 101A, Plugins 100C; native confirmations) */
   static const u32 keys[]={EV171(0x8bu),NUI(0x1014),NUI(0x1013),NUI(0x1018),SETTINGS,SDCARD,(0x1000u|0x1au)};
   static const char *const names[]={"Load","Save As","New","Delete","Settings","SD-card mode","Pack"};
   cells(menu,keys,names,7);continue; /* exp3r: Plugins (100C) left again - the port cuts the plugin page (PLUGIN_CUT.md variant A: 100C runs the default branch) */
  }
  /* R6.10 (Seq burger on the Proj page): F9 is the stock burger of the
     Proj/Settings/Perform pages too; outside the sequencers it gets its stock
     entries back (Projects, Settings, SD-card mode). */
  if(mid==EV171(0xf9u)&&mode==2&&page==0x1a){extern int perf_mview(void);int v=perf_mview(); /* exp14: Perform / Macro burgers */
   static const char *const pn[]={"Clear Motion","Reset Chord/Arp","Undo"},*const mn[]={"Clear Macro","Clear All Macros","Copy Macro","Paste Macro","Undo"};
   static const u32 pk[]={0x10a0u,0x10a1u,0x10a2u},mk[]={0x10a3u,0x10a4u,0x10a5u,0x10a6u,0x10a7u};
   if(v==0){if(W(menu,4)!=pk[0])cells(menu,pk,pn,3);continue;}
   if(v==1){if(W(menu,4)!=mk[0])cells(menu,mk,mn,5);continue;}}
  if(mid==EV171(0xf9u)&&mode!=1&&!(B(menu,0xcc)==3&&W(menu,4)==PROJECTS&&W(menu,24)==SETTINGS&&W(menu,44)==NUI(0x101du)))cells(menu,perf_keys,perf_names,3);
 }
}
/* R5 (the piano-roll burger showed Projects/Settings/SD-card mode on
 * the device). F9 is one native menu shared by the piano roll and the
 * Performance page; the header-apply rewrite evidently does not run on every
 * device path. Re-assert the page's contents on every UI message as well. */
__attribute__((section(".stepnote"))) int burger_mode(void){
 extern int perf_page_active(void);u32 page=B(MODEL,0x12c);
 return (page==0x1a||page==0x13)&&perf_page_active()?2:page==0x17||page==0x27?1:0;
}
/* P168 exp3 (the SEQ burger showed the PROJ burger): the native header binds a
 * menu's cells to the popup only when the menu INDEX differs from the one it bound last
 * (root +FE0, 0817FFF8: ldrsh [root,#FE0]; cmp; bne bind -> 0817818C copies the cells).
 * F9 is shared by the Perform page and the sequencers and is rewritten per page, so a
 * second opening of F9 showed the cells of the first. Forget the bound index whenever
 * the menus are (re)written: the next opening binds the current cells. Native code in
 * both firmware versions; nothing happens while a popup is open (binding runs on open). */
__attribute__((section(".stepstrings"))) void seq_nav_menus_tick(void){
 seq_nav_menus(burger_mode());
 {extern int ext_ui(u32,u32,u32,u32,u32);ext_ui(19,0,0,0,0);} /* exp3s: the Seq burger's page switch reopens it */
 if(W((void*)0x30034d48u,0)==0x081b3680u)H((void*)0x30034d48u,NOFF_ROOT(0xfe0u))=0xffffu;
}
void seq_nav_undo(void *model){
 extern void *piano_current_view(void);extern void *step_current_view(void);
 u32 e[5]={NUI(0x1032),W(model,0x144),0,0,0};void *v=0;
 if(B(model,0x12c)==0x17&&(v=piano_current_view()))NFN(0x0815a598,int(*)(void*,void*))(v,e);
 else if(B(model,0x12c)==0x27&&(v=step_current_view()))NFN(0x0815d600,int(*)(void*,void*))(v,e);
 else NFN(0x081403ec,int(*)(void*,void*))(model,e);
}

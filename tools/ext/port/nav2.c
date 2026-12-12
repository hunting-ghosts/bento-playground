/* nav2 part A (decision 7 Dec 2026, docs/port-1.7.1/NAV_V2.md): the 2:8 second level of the grid.
 *
 * Holding the button of the page that is shown = the other grid level (the second level, or the first while the second is
 * switched on); held + Right = switch the second level on, held + Left = off; a short press (< 300 ms, nothing else used)
 * = the next view as before. Lower left in the footer, on every page that has a second level: line 1 "Track · Clip",
 * line 2 "[2:8] <function>" (same font as the track name, no state mark); ">" / "<" for a moment when it switches.
 * A tap on the two lines switches too. The levels:
 *   SEQ, one-shot track (Steps / Seq / Euclid / Drummer): the pads are steps 1-16 of the selected sound - the firmware's
 *        Kit/Seq gate (kit_seq_ui.c, event KIT_SEQ_ACTION; the M7 gate owns the pads), per track;
 *   INST, one-shot Kit page: mute per sound = the native footer toggle "Mute" (coupled: it IS the second level);
 *   MIXER: top row Solo, bottom row Mute = the native footer toggle "Solo / Mute" (coupled; holding MIXER = K16's hold);
 *   TRACKS: top row INST, bottom row SEQ of the pad's track (held: K16 hold + M7 pad actions 1/2, unchanged; switched on:
 *           exp3m, the M7 gate below) - the only level that navigates;
 *   Stepper: its own layers (berlin_view.c: SEQ held, SEQ + Right / Left, footer Keys / Stages) - shown here;
 *   exp3m (8 Dec): LAUNCH: top row Stop (red: the track's running clip stops), bottom row Start (green: the clip in the
 *           Launch cursor row starts, as the pads' own launch); FX: top row Mod FX per track (the track output "with Mod FX",
 *           as the Mod FX page's squares), bottom row XY routing per track (as the Tracks page's square); SEQ, melodic
 *           track (Steps / Seq / Chord / Euclid): the pads are 16 steps (msteps.c mst_pad: tap = set the armed note / C3,
 *           or clear), Up / Down move the 16 steps while it is switched on. PERFORM: no second level.
 *   The M7 owns the pads for LAUNCH, FX, TRACKS (switched on) and melodic SEQ: gate byte +14 = 2 of the K16 input state
 *   24048CA0 (m7core sites171 input_body), tail byte +15 = our tag; the pad records (FE "KSQ1", 12 press / 13 release)
 *   come to n2_drum before anything else. The pad LEDs of these levels: n2.led, copied by n2_lights (berlin_ui op 24 =
 *   the pad flush, play_mute_ui.c -> kit_seq_lights -> ext_ui 24).
 * Arrows (exp3m, owner 8 Dec, rule: Left / Right = track or steps / notes, Up / Down = level / row / pitch): melodic piano
 * roll (Seq view, Lane Off): Left / Right = previous / next note (the Event encoder, seqview.c), Up / Down = the selected
 * notes' pitch (the Note encoder); Chord Up / Down = octave (part C, exp3m).
 * Code: overlay OVL_NAV (exp3m: own overlay, out of the Track FX one); state in .bss (SDRAM). Resident: the label's paint,
 * the hook-6 entry, the pad records, the LED copy and the deferred calls the overlay asks for (n2_do: anything that needs
 * another overlay or navigates runs after nav2's code returned). GPL-3.0-or-later. */
#include "ext_api.h"
#include "ovl.h"
#define W(p,o) (*(volatile u32*)((u8*)(p)+(o)))
#define H(p,o) (*(volatile u16*)((u8*)(p)+(o)))
#define B(p,o) (*(volatile u8*)((u8*)(p)+(o)))
#define MODEL ((void*)0x30025300u)
#define NOW W((void*)0x3001fe2cu,0)
#define PAGE B(MODEL,0x12c)
#define ROOTH ((u8*)0x300366e8u)
#define LABEL (ROOTH+0x254u)
#define SUB (ROOTH+0x2c4u)    /* the native second label under the title (one-shot SEQ: the clip name) */
#define K16 ((volatile u32*)0x24048cc0u)       /* K16 hold state {magic, button, used, ...} (controls.c) */
#define K16_MAGIC 0x354d5442u
#define GATE ((volatile u8*)0x24048ca0u)       /* K16 input state: +14 pad gate (1 Kit/Seq, 2 nav2), +15 its tag */
#define MIXER_PAD_MODE NFN(0x0813d418,void(*)(void*,void*))   /* K16 NATIVE_MIXER_PAD_MODE (1.6.8) */
#define FLUSH_PADS NFN(0x08125b5c,void(*)(void*))              /* K16 NATIVE_FLUSH_PAD_LIGHTS */
#define PADS ((u8*)MODEL+0x19d0u)
#define TRACK NFN(0x08134dbc,int(*)(void*,u32,u32*))          /* K16 NATIVE_FIND_TRACK */
#define GETPROP NFN(0x0812eb68,u32(*)(void*,u32))              /* K16 NATIVE_GET_PROPERTY */
#define RESOLVE NFN(0x0812e6fe,u32(*)(void*,u32,void**))       /* K16 NATIVE_RESOLVE_OBJECT */
#define PLAYING NFN(0x081336b0,int(*)(void*,u32,int*,int*))    /* K16 NATIVE_PLAYING_STATUS */
#define ENGINE_PROP NFN(0x0810b898,void(*)(void*,u32,u32,u32)) /* K16 NATIVE_ENGINE_PROPERTY */
#define SELECT_TRACK NFN(0x0813d430,void(*)(void*,u32))        /* K16 NATIVE_SELECT_TRACK */
#define SELECT_SEQ NFN(0x08138168,void(*)(void*,u32*,u32,u32)) /* K16 NATIVE_SELECT_SEQUENCE */
#define PAD_LAUNCH NFN(0x08137ec0,void(*)(void*,u32*,u32,u32,u32))   /* the pads' own clip launch (playground_ui.c launch_group_action) */
#define MODEL_POST NFN(0x08141ea4,void(*)(void*,void*))        /* model post (port/fxv_ui.c output_set) */
#define PAD_BRIGHT NFN(0x08142a38,u32(*)(u32))
#define PAD_DIM NFN(0x08142a98,u32(*)(u32))
#define TRACK_INK NFN(0x08142a04,u32(*)(u32))   /* the track's palette ink (playground_ui.c footer_colour, 1.7.1 08145CFE) */
#define GETP NFN(0x08134a70,int(*)(void*,void*,u32,void*))
#define N_READ NFN(0x0810d590,int(*)(void*,u32,void*))
#define ENGINE W((void*)0x3000f65cu,0)
#define PIANO_VT 0x081a1678u
enum {K_NONE,K_SEQD,K_INST,K_MIX,K_TRK,K_STP,K_LAU,K_FX,K_SEQM,K_ARR};   /* exp3o: K_ARR = the Song page's Arrange view (line 2 "Select/Clip", no second level) */
#define GATED(k) ((k)==K_LAU||(k)==K_FX||(k)==K_SEQM||(k)==K_TRK||(k)==K_INST)   /* exp3m: + INST Kit Mute (hardware exp3l2: the footer lit, the pads still played) */   /* exp3m: the M7 gate owns the pads */
typedef struct {
 void *vt0;u32 vt[16];u8 c1[0x80],c2[0x80];   /* the title label's vtable, our copy (paint slots 1 / 2), the two lines (label copies) */
 u8 two,kind,held,hon;u32 at,flash_at;u8 used,flash,seqd,pend;   /* exp3o: hon = the hold took effect (HOLD_MS or a hold function used) */   /* seqd: per track, Steps on the pads (Kit/Seq gate) */
 u8 replay,tdown,tmoved,mix_want,l0;u16 tx,ty;u32 tat;
 u16 lat;u8 gpage,ledon,pw,lpg,tfix,tpg,tcnt;u32 led[16],lsum,pwseq;   /* tpg/tcnt: exp3y title shift per page */   /* exp3m: switched-on levels (bit = kind), the gate's page, the pad LEDs, melodic pad window (16 steps) and its clip */
} Nav2;
Nav2 n2;u8 n2_fast;   /* drum() ticks every frame while a page with a second level is shown */
int nav2_o(u32,u32,u32,u32,u32);
/* resident: the title label's and the label under it's paint slots (our vtable copy) - with a second level the two lines
   are painted in the title's place and the label under it is not painted */
typedef void (*Paint1)(void*,void*);   /* slot 1 = the paint pass; it calls the label's clipped paint (slot 2's function) directly */
static void n2_paint1(void *l,void *ctx){Paint1 f=(Paint1)((u32*)n2.vt0)[1];if(!n2.two){f(l,ctx);return;}if(l==LABEL){f(n2.c1,ctx);f(n2.c2,ctx);}}
int drum(u32,u32,u32);int ovl_use_top(u32);
/* our overlay calls leave return addresses into the slot below sp; the next ovl_use's stack scan would take them for
   running overlay code and refuse its swap - zeroed here (exp3l: 1,792 B, the UI task's stack is used 2.3 KB deep) */
static __attribute__((noinline)) void scrub(void){volatile u32 z[448];for(u32 i=0;i<448u;i++)z[i]=0;}
/* while nav2's overlay code runs, no other overlay may take the slot (ovl.c checks n2_busy) */
u8 n2_busy;
static int call(u32 op,u32 a,u32 b){n2_busy=1;int r=nav2_o(op,a,b,0,0);n2_busy=0;scrub();return r;}
int fx_dispatch(void*,u32,u32,u32,const u32*);
/* a short press of a page button held back (nav2_o answers 0x100 | button): press and release as they would have gone -
   our firmware's dispatcher first, the native button press when it passes (K16's button(): NATIVE_BUTTON_EVENT with model
   event 73). Resident: what the button opens may need its own overlay. */
static void replay(u32 i){u32 r[6]={0xafu,0,0,i,0,0};n2.replay=1;
 if(!fx_dispatch(MODEL,0xafu,0,i,r)){u32 e[5]={EV171(0x73u),0,i,0,0};NFN(0x08144750,void(*)(void*,void*))(MODEL,e);}
 r[0]=0xb0u;fx_dispatch(MODEL,0xb0u,0,i,r);n2.replay=0;}
extern u32 ovl_cur;
static void back(u32 p){if(p&&p!=OVL_NAV)ovl_use_top(p);}
void mst_pad(u32);void seq_note_row(void*);void *piano_current_view(void);int piano_note_step(void*,int);int piano_event(void*,void*);
/* exp3m: what the overlay asks for after it returned (it may need another overlay, or navigate): 0x100 | b replay button b,
   0x200 | s melodic step s on / off (msteps.c), 0x300 | d the previous (0) / next (1) note (piano_note_step, the Event encoder's step), 0x400 | d
   the selected notes a semitone down (0) / up (1) (the Note encoder 183 of the note header, as melodic_lock_ui.c turns) */
#define KEY_PADOCT 0x176u   /* "Pad Row Offset" (Perform: Pad Octave; perf_ui.c KEY_OCTAVE = NKEY(178)) */
#define PAD_REBUILD NFN(0x0813a880,void(*)(void*))
#define UI_ROOT ((void*)0x30025ae0u)
int tracks_hold_active(void);   /* exp3x: perf_ui.c (image) - TRACKS held, no track picked yet */
void ui_commit(void);   /* exp3w: the image's own wrapper (ui_native.h), as perf_ui.c */
u8 n2_rebind;
int chord_view_visible(void);int chord_get(void*,void*,unsigned,void*);int chord_live_event(void*,void*);
static void chord_octave(u32 up){
 u32 r=0;void *v=piano_current_view();if(!v||!chord_view_visible()||!chord_get(MODEL,0,0x128u,&r))return;
 int n=(int)r+(up?12:-12);if(n<0||n>127)return;u32 e[5]={EV171(0xcfu),0,0x128u,(u32)n,0};chord_live_event(v,e);
 /* exp3w (hardware exp3s: the chord still PLAYED in the old octave): as the Perform page's Pad Row Offset
    (perf_ui.c KEY_OCTAVE): post, then the UI model's commit (ui_commit, image) and the pad rebind 0813D8F0 on the UI model */
 u32 h=0,o=0;if(!TRACK(MODEL,GETPROP((u8*)MODEL+4,0x131)&7u,&h)||!h)return;GETP(MODEL,&h,KEY_PADOCT,&o);
 int p=(int)o+(up?1:-1);if(p<-5||p>5)return;u32 f[5]={EV171(0xcfu),h,KEY_PADOCT,(u32)p,0};MODEL_POST(MODEL,f);ui_commit();n2_rebind=3;}
static void n2_do(u32 r){
 u32 k=r>>8,a=r&0xffu;
 if(k==1)replay(a);
 else if(k==2)mst_pad(a);
 else if(k==5)chord_octave(a);
 else if(k==3){void *v=piano_current_view();if(v){piano_note_step(v,a?1:-1);seq_note_row(v);}}
 else if(k==4){void *v=piano_current_view();if(!v)return;seq_note_row(v);for(u32 i=0;i<8;i++)if(H(v,0x11bcc0+i*2)==0x183u){
  void *sl=(u8*)v+0x55f0+0x38+i*0x468;u32 was=W(sl,0xa0);NFN(0x08173fa4,void(*)(void*,int))(sl,a?12800:-12800);u32 now=W(sl,0xa0);
  if(now!=was){u32 e[5]={EV171(0xcfu),W(v,0x11bca0+i*4),0x183u,now,0};if(!piano_event(v,e))NFN(0x0815c304,int(*)(void*,void*))(v,e);}return;}}
}
u32 mq_t(void);void mq_add(u32,u32);   /* exp3o: mprof.c (Q_FRAME 0, Q_NAV2 1) */
static int n2_drum_b(u32 op,u32 a,u32 b);
int n2_drum(u32 op,u32 a,u32 b){if(op!=1)return n2_drum_b(op,a,b);u32 t0=mq_t();int r=n2_drum_b(op,a,b);mq_add(0,t0);return r;}
static int n2_drum_b(u32 op,u32 a,u32 b){static u8 fr;u32 c=a&0xffffu,p=ovl_cur;
 /* exp3m: the pads of a gated level (M7 records FE "KSQ1" with our tag), before anything else */
 if(op==4&&c==0xfeu&&b){const u32 *r=(const u32*)b;if(r[2]==0x3151534bu&&(r[5]&0xffffff00u)==0x31525400u&&(r[5]&0xf0u)==0xa0u){
   if(!n2_busy&&(r[4]==12u||r[4]==13u)&&ovl_use_top(OVL_NAV)){int x=call(7,(a>>16)|(r[4]==12u?0x100u:0u)|(r[5]&15u)<<12,0);back(p);if(x>0xff)n2_do((u32)x);}
   return 1;}}
 if(op==4&&(c==0xafu||c==0xb0u)&&!n2.replay&&!n2_busy&&ovl_use_top(OVL_NAV)){int r=call(5,a,b);back(p);if(r>0xff)n2_do((u32)r);if(r)return 1;}
 if(op==1){if(GATE[14]==2u&&PAGE!=n2.gpage)GATE[14]=0;if(n2_rebind&&!--n2_rebind)PAD_REBUILD(MODEL);   /* exp3m: never a stale gate after a page change */
  /* exp3o (emulator: the overlay turns nav2 <-> page were the largest share of our per-frame M4 work): every 4th frame on a
     page with a second level, every 2nd while a button is held, a level gates the pads, a mark shows or a finger is down */
  u32 m=n2_fast?(n2.held||GATE[14]==2u||n2.flash||H((void*)0x30018dd8u,0)?1u:3u):7u;
  if(!(++fr&m)&&!n2_busy){u32 t0=mq_t();if(ovl_use_top(OVL_NAV)){call(4,0,0);back(p);}mq_add(1,t0);}}
 return drum(op,a,b);}
/* exp3m: the pad LEDs of a gated level (berlin_ui op 24 = every pad flush): +0 the pad, +4 held, +8 playhead (kit_seq_lights) */
int n2_lights(u8 *pads){if(!n2.ledon||GATE[14]!=2u||PAGE!=n2.gpage)return 0;
 for(u32 p=0;p<16;p++){u8 *r=pads+p*16;W(r,0)=W(r,4)=W(r,8)=n2.led[p];W(r,12)=0;}return 1;}
int kit_seq_dispatch(u32,u32,const u32*);int seq_eu_arrows(void*,void*);void *step_current_view(void);int chord_view_visible(void);int chord_get(void*,void*,unsigned,void*);int chord_live_event(void*,void*);int kit_seq_event(void*,void*);int berlin_ui(u32,u32,u32,u32,u32);
int piano_one_shot(void*);int piano_custom_view(void);int ui_get(void*,unsigned,void*);u32 xy_state(void);void xy_toggle_track(u32);int pg_playing(void);void *notes_of(u32);
void **playground_existing_slot(void);int arr_shown(void);

#pragma clang section text=".ovl.nav" rodata=".ovl.nav.ro"
#pragma clang attribute push (__attribute__((target("long-calls"))), apply_to=function)
/* the name (key 82) of the object *h: the native string getter always writes 256 bytes (ui_native.h ui_name) */
static void name_of(u32 *h,char *out){char full[256];full[0]=0;NFN(0x08134d6a,int(*)(void*,void*,u32,char*))(MODEL,h,0x82u,full);u32 i=0;for(;i<31u&&full[i];i++)out[i]=full[i];out[i]=0;}
static int same(const char *a,const char *b){u32 i=0;while(a[i]&&a[i]==b[i])i++;return a[i]==b[i];}
/* the footer button with this text: its widget (0 = none shown) */
static u8 *button(const char *t){for(u32 k=0;k<6;k++)for(u32 s=0;s<2;s++){u8 *wd=ROOTH+(s?0xa44u:0x564u)+k*0xd0u;if(!B(wd,0x30)&&same((const char*)wd+0x3c+0x31,t))return wd;}return 0;}
static int lit(const char *t){u8 *w=button(t);return w&&B(w,0xac);}
static u32 track(void){return GETPROP((u8*)MODEL+4,0x131)&7u;}
static int stepper(void){return berlin_ui(25,0,0,0,0);}
static void *piano(void){void *v=piano_current_view();return v&&W(v,0)==PIANO_VT?v:0;}
static u32 kind(void){
 u32 p=PAGE;
 if(button("Cancel")||button("Load"))return K_NONE;   /* exp3o (coordinator): a browser / file page: no pad level line */
 if(p==0x27u||p==0x17u){if(stepper())return K_STP;if(button("Drummer"))return K_SEQD;
  if(p==0x17u&&button("Stepper")){void *v=piano();if(v&&!piano_one_shot(v))return K_SEQM;}return K_NONE;}
 if(p==7u)return button("Mute")?K_INST:K_NONE;
 if(p==0x1eu)return K_LAU;
 if(p==0x21u)return arr_shown()?K_ARR:K_NONE;
 if(p==0x0bu||p==0x0cu||button("XY Pads"))return K_FX;   /* FX views: Mod FX 0B, Send FX 0C, the 1010 XY page (its footer) */
 return p==0x1fu?K_MIX:p==2u?K_TRK:K_NONE;
}
static u32 btn(u32 k){static const u8 b[]={0,11,10,5,2,11,3,6,11,0xff};return b[k];}
/* exp3n (hardware exp3m): line 2 names what the pads do NOW - the first level's function, or the second's while it
   is on (held or switched on); the same rule on every page */
static const char *fn(u32 k,u32 sec){
 static const char *const t1[]={"","Play","Play","Play","Play","Stages","Launch","Play","Play","Select/Clip"};
 static const char *const t2[]={"","Steps","Mute","Solo/Mute","INST/SEQ","Pitch","Stop/Start","Mod FX/XY","Steps","Select/Clip"};
 return sec?t2[k]:t1[k];}
/* the second level of page kind k: on (switched on, without holding) */
static int latched(u32 k){
 if(k==K_SEQD)return n2.seqd>>track()&1u;
 if(k==K_INST)return lit("Mute");
 if(k==K_MIX)return lit("Solo / Mute")||B(MODEL,0x45e8u)==1u;   /* exp3n: or the native pad mode itself (1.7.1 offset: the tree keeps raw offsets here; 1.6.8 45CC) (the footer lights only at its next apply) */
 if(k==K_STP){u32 *v=(u32*)berlin_ui(30,1,0,0,0);return v&&v[2];}
 return n2.lat>>k&1u;
}
/* exp3m: the level the pads are on now for a gated kind (TRACKS held = K16's hold, never the gate) */
static int second(u32 k);
static int active(u32 k){if(k==K_TRK)return latched(k)&&!n2.held;if(k==K_INST)return latched(k);   /* the footer Mute already follows the hold */
return latched(k)^(n2.hon&&n2.kind==k);}
/* exp3n: the second level is what the pads do now (the display's rule): held = the other level, except where the hold
   itself already switched (INST: the footer Mute at the press; Stepper: its own layers); TRACKS / MIXER held = K16's
   hold, which is the second level */
static int second(u32 k){
 u32 h=n2.held&&n2.kind==k;
 if(k==K_INST||k==K_STP)return latched(k);
 if(k==K_TRK||k==K_MIX)return latched(k)||h;
 return latched(k)^(n2.hon&&n2.kind==k);}
/* exp3o: the pads' gate follows the button at once (a pad during the hold is a hold), the display / LEDs / the footer toggles
   only after HOLD_MS (hon) */
static int gact(u32 k){if(k==K_TRK)return latched(k)&&!n2.held;u32 h=n2.held&&n2.kind==k;if(k==K_INST)return latched(k)^(h&&!n2.hon);return latched(k)^h;}
static void gate(u32 k){
 u32 on=GATED(k)&&gact(k);
 if(on){if(GATE[14]!=2u||GATE[15]!=(0xa0u|k)){GATE[14]=0;__asm__ volatile("dmb":::"memory");GATE[15]=(u8)(0xa0u|k);__asm__ volatile("dmb":::"memory");GATE[14]=2;}n2.gpage=PAGE;}
 else if(GATE[14]==2u)GATE[14]=0;
}
static int seq_toggle(void){u16 e[8]={0x107eu,0,0,0,0,0,0,0};return kit_seq_event(0,e);}   /* kit_seq.h KIT_SEQ_ACTION: Pads <> Steps */
/* the Kit page's footer "Mute", as its tap: the root header hands the id to the shown view's event slot (vtable +30) */
static void inst_toggle(void){void *v=(void*)W(ROOTH,0x2c);if(!v)return;u32 e[5]={EV171(0x45u),0,0,EV171(0x45u),0};((int(*)(void*,void*))W((void*)W(v,0),0x30))(v,e);}
static void mix_set(u32 on){u32 e[5]={EV171(0x10cu),0,on,0,0};MIXER_PAD_MODE(MODEL,e);FLUSH_PADS(PADS);}
static void flash(u32 on){n2.flash=on?'>':'<';n2.flash_at=NOW;}
/* the second level of kind k on / off (held + Right / Left, a tap on the footer lines). While the page button is held the
   choice waits for the release (n2.pend = on | 2): the held level is the other one until then. */
static void set(u32 k,u32 on){
 if(k==K_TRK&&n2.held){K16[2]=1;}   /* TRACKS: K16's release must not cycle */
 if(n2.held){n2.pend=(u8)(on|2u);if(k==K_MIX)K16[2]=1;flash(on);return;}   /* MIXER: K16's release must not tap the tabs */
 if(latched(k)==(int)on)return;
 if(k==K_SEQD){n2.seqd^=(u8)(1u<<track());seq_toggle();}
 else if(k==K_INST)inst_toggle();
 else if(k==K_MIX)mix_set(on);
 else if(k==K_STP){u32 *v=(u32*)berlin_ui(30,1,0,0,0);if(v)v[2]=on;}
 else n2.lat=(u16)((n2.lat&~(1u<<k))|on<<k);
 flash(on);gate(k);
}
/* part C (7 Dec; exp3m, owner 8 Dec: OCTAVE instead of the inversion): in the Chord view Up / Down = the selected
   chord one octave up / down (Left / Right stay the chord), through the Chord view's own Root value (event CF on key 128,
   chord_work/device.c edit index 10: the MIDI root; one chord: generate() gives the selected chord this root) */
#define KEY_ROOT 0x128u
#define KEY_INV 0x198u
/* exp3n (hardware exp3m: "Up / Down does nothing"): the chord pads play the chord on the PAD's pitch (the M7, chord_pad_pitch)
   and a pad press makes that pitch the chord's root - so the selected chord moved an octave, but the next pad press took
   it back to the pad's octave. Now both move: the selected chord AND the track's Pad Octave (key 176, as the Perform page's
   Pad Octave; the pads are rebound a few ticks later, perf_ui.c exp19). Done resident after the overlay returned (n2_do 5). */
static int chord_oct(u32 code,u32 index){
 if((index!=1&&index!=8)||!chord_view_visible())return 0;
 return code==0xafu?0x500|(index==1):1;
}
/* part B (7 Dec), one-shot Steps view with the pads as steps (second level on): Up / Down = the next / previous 16
   steps (the Kit/Seq gate's paging, kit_seq_ui.c steps_page - it pages on Left / Right, so they are handed over as those),
   Left / Right = the previous / next active step of the shown sound (seq_eu_arrows, as in the Pads level). The Drummer
   view (same page) keeps its own arrows (drum op 0). */
static int steps_arrows(u32 code,u32 index){
 if(PAGE!=0x27u||n2.held||kind()!=K_SEQD||!(n2.seqd>>track()&1u)||drum(0,0,0))return 0;
 if(index==1||index==8){u32 r[6]={code,0,0,index==8?9u:0u,0,0};kit_seq_dispatch(code,r[3],r);return 1;}
 if(index!=0&&index!=9)return 0;
 void *v=step_current_view();if(code==0xafu&&v){u32 e[4]={EV171(0x68u),0,index,1};seq_eu_arrows(v,e);}return 1;
}
/* exp3m (8 Dec): the melodic piano roll (Seq view = piano tab 1, Lane Off, no Euclid / Chord look / Stepper / Steps):
   Left / Right = the previous / next note (the Event encoder: seqview.c, selects it), Up / Down = the selected notes'
   pitch (the Note encoder); nothing selected: Up / Down as before. Melodic SEQ switched on: Up / Down = the 16 pad steps. */
static u32 seqm_len(void){u32 q=W(MODEL,0x144),n=0;if(!q)return 16;GETP(MODEL,&q,0x62,&n);return n<1?16u:n>256u?256u:n;}
static int piano_arrows(u32 code,u32 index){
 if(PAGE!=0x17u||n2.held)return 0;
 u32 k=kind();if(k!=K_SEQM)return 0;
 void *v=piano();if(!v||B(v,0x125dac)!=1u||piano_custom_view()||chord_view_visible())return 0;
 if(index==0||index==9)return code==0xafu?0x300|(index==9):1;
 if((index==1||index==8)&&W((u8*)v+0x38,0x1254))return code==0xafu?0x400|(index==1):1;
 return 0;
}
/* exp3o: the hold takes effect (the other level): after HOLD_MS held, or at once when a hold function is used */
#define HOLD_MS 500u
static void hold_on(void){
 if(!n2.held||n2.hon)return;u32 k=n2.kind;n2.hon=1;
 if(k==K_SEQD)seq_toggle();else if(k==K_INST)inst_toggle();
 if(k==K_SEQD||k==K_INST||k==K_LAU||k==K_FX||k==K_SEQM)gate(k);
 flash(!n2.l0);   /* exp3u: the momentary layer flashes in the line too */
}
/* buttons (op 5: every press / release before the firmware): 1 = taken, > 0xFF = taken + a deferred call (n2_do) */
/* exp3s (9 Dec): Select held (the footer cell: the root's action widget 5 pressed) + Left / Right = Shift < / >, done
   from the UI tick in the Multisample overlay (seqview.c sqb_o 19); the Select release after it is no Select tap */
extern u8 sh_used,sh_pend;
static int seq_shift_key(u32 code,u32 index){
 u32 p=PAGE;if((index!=0&&index!=9)||(p!=0x17&&p!=0x27)||!(B((u8*)0x300366e8u,0x564u+5u*0xd0u+0xb0u)||B((u8*)0x300366e8u,0xa44u+5u*0xd0u+0xb0u)))return 0;
 if(code==0xafu){sh_used=1;sh_pend=(u8)(index==9?2:1);}return 1;
}
static int hw(u32 code,u32 index){
 if(n2.replay)return 0;
 if((code==0xafu||code==0xb0u)&&!n2.held&&seq_shift_key(code,index))return 1;
 /* exp3n: melodic SEQ with the pads as steps (held or switched on, also in the Chord / Euclid look): Up / Down =
    the pads' previous / next 16 steps, before anything else (the Chord view's octave, the piano roll's pitch) */
 /* exp3p (hardware exp3n: Up / Down in the Chord view did not move the octave): switched on (not held), the Chord view keeps
    Up / Down = octave (with a 16-step clip the page change did nothing visible) */
 if((code==0xafu||code==0xb0u)&&(index==1||index==8)&&PAGE==0x17u&&kind()==K_SEQM&&((second(K_SEQM)&&!chord_view_visible())||(n2.held&&n2.kind==K_SEQM))){
  if(code==0xafu){if(n2.held)hold_on();u32 n=seqm_len(),w=n2.pw;if(index==1&&w)w--;if(index==8&&(w+1u)*16u<n)w++;n2.pw=(u8)w;if(n2.held)n2.used=1;}return 1;}
 if((code==0xafu||code==0xb0u)&&!n2.held){int r;if((r=chord_oct(code,index)))return r;if(steps_arrows(code,index))return 1;if((r=piano_arrows(code,index)))return r;}
 u32 k=kind();
 if(code==0xafu&&k&&k!=K_STP&&index==btn(k)){n2.l0=(u8)latched(k);n2.held=(u8)index;n2.kind=(u8)k;n2.at=NOW;n2.used=0;n2.pend=0;n2.hon=0;
  /* exp3o (hardware exp3n: his taps last 300..320 ms, so a short INST / SEQ press counted as a hold): SEQ / INST /
     LAUNCH / FX / melodic SEQ are held back; the other level comes only after HOLD_MS (tick: hold_on) or when a hold
     function is used (held + Right / Left, Up / Down) - a short press shows and switches nothing but the next view */
  if(k==K_SEQD||k==K_INST||k==K_LAU||k==K_FX||k==K_SEQM){gate(k);return 1;}
  gate(k);return 0;}                                 /* MIXER / TRACKS: the firmware's press handling goes on (K16 hold) */
 if(code==0xb0u&&n2.held==index&&index){u32 kk=n2.kind,on=n2.hon,brief=!n2.used&&!on&&NOW-n2.at<HOLD_MS,fin=n2.pend?n2.pend&1u:n2.l0;n2.held=0;n2.pend=0;n2.hon=0;
  if(on&&fin==n2.l0)flash(fin);   /* exp3u: back from the momentary layer */
  if(kk==K_SEQD){if((n2.l0^on)!=fin)seq_toggle();n2.seqd=(u8)((n2.seqd&~(1u<<track()))|fin<<track());
   return brief?0x100|11:1;}
  if(kk==K_INST){if((n2.l0^on)!=fin)inst_toggle();return brief?0x100|10:1;}
  if(kk==K_MIX)n2.mix_want=(u8)(fin|2u);   /* after K16 put the old mode back (tick); exp3q (bench): also a short press - the native tab cycle onto
                                              Level switched the pads to Solo / Mute (mode 1) without a hold, Pan back to Play */
  if(kk>=K_LAU||kk==K_TRK){n2.lat=(u16)((n2.lat&~(1u<<kk))|fin<<kk);gate(kk);if(kk!=K_TRK)return brief?(int)(0x100|index):1;}
  return 0;}
 if((index==0||index==9)&&n2.held&&kind()==n2.kind&&(code==0xafu||code==0xb0u)){
  if(code==0xafu){n2.used=1;hold_on();set(n2.kind,index==9);}
  return 1;}
 return 0;
}
/* exp3m: a pad of a gated level (op 7: a = pad | press << 8 | kind << 12) */
static void *object(u32 h,u32 *type){void *o=0;if(!h||!RESOLVE((void*)W(MODEL,0),h,&o)||!o)return 0;*type=((u32(*)(void*))W((void*)W(o,0),0))(o);return o;}
/* the clip of the track object in clip row `row` (K16 controls.c clip(): typed native enumeration, creates nothing) */
static int has_clip(void *o,u32 type,u32 row){u32 kd=type==0x11u?0x2eu:0x18u;
 for(u32 i=0;i<256;i++){void *c=0;if(!((u32(*)(void*,u32,u32,void**))W((void*)W(o,0),0x1c))(o,kd,i,&c))return 0;if(c&&GETPROP(c,kd==0x2eu?0x6fu:0x73u)==row)return 1;}return 0;}
/* the Launch clip cursor row (playground_ui.c exp10, pg_state.h PG.launch_cur_r at +0x5E8 in the 1.7.1 build: offsetof
   measured on the translated header; test_nav2_171 Nav2Gated checks it against the arrows) */
#define PG_LAUNCH_ROW 0x5e8u
static u32 cursor_row(void){void **s=playground_existing_slot();u8 *pg=s?(u8*)*s:0;return pg&&W(pg,0)==0x31475042u?W(pg,PG_LAUNCH_ROW):0u;}
static u32 handle(u32 t){u32 h=0;return TRACK(MODEL,t,&h)?h:0;}
static u32 cursor_t(void){void **s=playground_existing_slot();u8 *pg=s?(u8*)*s:0;u32 t=pg&&W(pg,0)==0x31475042u?W(pg,PG_LAUNCH_ROW-4u):0u;return t<8u?t:0u;}
/* exp3o: the handle of the clip in row `row` of track t (0 = none), as has_clip enumerates */
static u32 launch_clip(u32 t,u32 row){u32 ty=0;void *o=object(handle(t),&ty);if(!o)return 0;u32 kd=ty==0x11u?0x2eu:0x18u;
 for(u32 i=0;i<256;i++){void *c=0;if(!((u32(*)(void*,u32,u32,void**))W((void*)W(o,0),0x1c))(o,kd,i,&c))return 0;if(c&&GETPROP(c,kd==0x2eu?0x6fu:0x73u)==row)return W(c,0x10);}return 0;}
/* exp3m: the Kit sound on pad p (K16 controls.c drum_mute: a one-shot child, type 1 / 2, key 73 = its pad): toggle = its
   mute (key 1E0) as the touchscreen does (NATIVE_PROPERTY_EVENT, model event CF); 0 = only read: 1 muted, 2 not, 0 none */
#define KEY_MUTE 0x1dfu   /* exp3n: the sound's "Mute" in 1.6.8 / 1.7.1 (registry_171.json); K16's 1E0 is 1.6.1 numbering (NKEY) - 1E0 is
   "Pad" now: exp3m toggled the sound's pad, which is why the pads never muted on the device */
static u32 kit_mute(u32 p,u32 toggle){
 u32 ty=0;void *o=object(handle(track()),&ty);if(!o||ty!=0x0eu)return 0;
 for(u32 i=0;i<128;i++){void *c=0;if(!((u32(*)(void*,u32,void**))W((void*)W(o,0),0x18))(o,i,&c))return 0;if(!c)continue;
  u32 ct=((u32(*)(void*))W((void*)W(c,0),0))(c);if((ct!=1u&&ct!=2u)||GETPROP(c,0x73)!=p)continue;u32 m=GETPROP(c,KEY_MUTE);
  if(toggle){u32 e[5]={EV171(0xcfu),W(c,0x10),KEY_MUTE,!m,0};NFN(0x0813d7b0,void(*)(void*,void*))(MODEL,e);n2.lsum^=1u;}return m?1u:2u;}
 return 0;
}
static int pad(u32 a){
 u32 p=a&15u,press=a>>8&1u,k=a>>12&15u;if(!press)return 1;
 if(k!=kind()||!gact(k))return 1;
 if(n2.held&&n2.kind==k&&!n2.hon){n2.used=1;hold_on();}   /* exp3o: a pad while the button is held = the hold */
 u32 t=p&7u,h=handle(t),ty=0;void *o=object(h,&ty);
 if(k==K_SEQM){u32 s=n2.pw*16u+p;return s<seqm_len()?(int)(0x200|s):1;}
 if(k==K_INST){kit_mute(p,1);return 1;}
 if(!o)return 1;
 if(k==K_LAU){int row=-1,q=-1,pos=PLAYING(MODEL,t,&row,&q);
  if(p<8){if(pos!=-1||q>=0)ENGINE_PROP((void*)ENGINE,h,0x64,0);}
  else{u32 r=cursor_row();if(has_clip(o,ty,r)&&!(pg_playing()&&((pos!=-1&&row==(int)r)||q==(int)r))){u32 id=h;PAD_LAUNCH(MODEL,&id,r,0,1);}}}   /* not again while it plays */
 else if(k==K_FX){if(p<8){u32 v=9;if(ui_get(&h,0x2du,&v)&&v<2u){u32 e[5]={EV171(0xd3u),h,0x2du,v^1u,0};MODEL_POST(MODEL,e);}}else xy_toggle_track(t);}
 else if(k==K_TRK){SELECT_TRACK(MODEL,t);
  if(p<8||ty==0x11u)return 0x100|10;
  int row=-1,q=-1;if(PLAYING(MODEL,t,&row,&q)!=-1&&row>=0&&row<16){u32 hh=h;SELECT_SEQ(MODEL,&hh,(u32)row,0);}return 0x100|11;}
 n2.lsum^=1u;return 1;
}
/* the LEDs of a gated level (every tick); a change flushes the pads */
#define RED 0x00c00000u
#define RED_DIM 0x00280000u
#define GREEN 0x0000c000u
#define GREEN_DIM 0x00003000u
static void leds(u32 k){
 u32 L[16];for(u32 i=0;i<16;i++)L[i]=0;
 if(k==K_SEQM){u32 q=W(MODEL,0x144),n=seqm_len(),base=n2.pw*16u,t=track();u32 br=PAD_BRIGHT(t),dm=PAD_DIM(t);
  if(q!=n2.pwseq){n2.pwseq=q;n2.pw=0;base=0;}
  if(base&&base>=n){n2.pw=(u8)((n-1u)/16u);base=n2.pw*16u;}   /* exp3u: a shorter clip (Halve, Seq Len) pulls the pad page back */
  void *nl=notes_of(q);u32 cnt=nl?W(nl,0x3000):0,e[6];if(cnt>511)cnt=0;
  for(u32 i=0;i<cnt;i++)if(N_READ(nl,i,e)&&B(e,0)==1){int tm=(int)e[1];u32 s=tm<0?0u:(u32)(tm+479)/960u;if(s>=base&&s<base+16u)L[s-base]=dm;}
  int row=-1,qq=-1,pos=pg_playing()?PLAYING(MODEL,t,&row,&qq):-1;u32 r=99;GETP(MODEL,&q,0x73,&r);
  if(pos>=0&&row==(int)r){u32 s=(u32)pos%n;if(s>=base&&s<base+16u)L[s-base]=br;}
  for(u32 i=0;i<16;i++)if(base+i>=n)L[i]=0;}
 else if(k==K_INST){u32 t=track(),br=PAD_BRIGHT(t);for(u32 p=0;p<16;p++){u32 m=kit_mute(p,0);L[p]=m==2u?br:0;}}   /* exp3n: playing sounds bright, muted ones unlit (as PLAY + pad on track 1) */
 else for(u32 t=0;t<8;t++){u32 h=handle(t),ty=0;void *o=object(h,&ty);if(!o)continue;u32 br=PAD_BRIGHT(t),dm=PAD_DIM(t);
  if(k==K_LAU){int row=-1,q=-1,pos=pg_playing()?PLAYING(MODEL,t,&row,&q):-1;u32 r=cursor_row();L[t]=pos!=-1||q>=0?RED:RED_DIM;   /* stopped transport: all dim */
   if(has_clip(o,ty,r))L[8+t]=(pos!=-1&&row==(int)r)||q==(int)r?GREEN:GREEN_DIM;}
  else if(k==K_FX){u32 v=9;ui_get(&h,0x2du,&v);L[t]=v==1u?br:dm;L[8+t]=xy_state()>>t&1u?dm:br;}
  else if(k==K_TRK){L[t]=br;L[8+t]=ty==0x11u?0:dm;}}
 u32 sum=0x9e3779b9u;for(u32 i=0;i<16;i++){n2.led[i]=L[i];sum=(sum^L[i])*16777619u;}
 if(!n2.ledon||sum!=n2.lsum){n2.ledon=1;n2.lsum=sum;FLUSH_PADS(PADS);}
}
/* every frame on a page with a second level (else every 8th): the footer lines, the label's paint, a tap on them */
static void copy(char *d,const char *s,u32 n){u32 i=0;for(;i<n-1&&s[i];i++)d[i]=s[i];d[i]=0;}
/* exp3n: a line as wide as the room up to the first footer button (hardware exp3m: "[2:8] Mod FX / X" was cut at 156 px),
   in the selected track's colour (everything track-related is in the track colour) */
static u32 room(void){u32 m=640;for(u32 k=0;k<6;k++)for(u32 s=0;s<2;s++){u8 *wd=ROOTH+(s?0xa44u:0x564u)+k*0xd0u;u32 x=W(wd,4);if(!B(wd,0x30)&&x>=60u&&x<m)m=x;}
 m=m>20u?m-14u:6u;if(PAGE==0x27u&&m>182u)m=182u;   /* exp3o (coordinator, hardware exp3n): the one-shot SEQ page's pad grid starts at x 190 */
 return m<156u?156u:m>400u?400u:m;}
static u32 line(u8 *c,const char *t,int y,u32 w,u32 ink){
 u32 ch=0;if(W(c,8)!=(u32)y||W(c,12)!=w){W(c,4)=6;W(c,8)=(u32)y;W(c,12)=w;W(c,16)=24;ch=1;}
 if(!same((const char*)c+0x31,t)){copy((char*)c+0x31,t,32);W(c,0x60)=0;ch=1;}
 if(B(c,0x53)!=(u8)ink){B(c,0x53)=(u8)ink;ch=1;}
 if(ch)B(c,0x5c)=1;return ch;
}
/* the two lines: copies of the title label (native class, font, colour), painted by our vtable copy's paint slots in
   its place. show(1) = the vtable is ours (0 = no label), show(0) / show(2) = the title / the two lines. */
static u32 n2_w;   /* the title box's width (= the lines') */
static int show(u32 m){
 u8 *l=LABEL;u32 v=W(l,0);
 if(m==1){if(v!=(u32)n2.vt){if((v>>24)!=0x08u)return 0;n2.vt0=(void*)v;for(u32 i=0;i<16;i++)n2.vt[i]=((u32*)v)[i];
   n2.vt[1]=(u32)n2_paint1;for(u32 i=4;i<0x80u;i+=4){W(n2.c1,i)=W(l,i);W(n2.c2,i)=W(l,i);}
   W(n2.c1,0)=W(n2.c2,0)=v;W(n2.c1,0x60)=W(n2.c2,0x60)=0;B(n2.c1,0x31)=B(n2.c2,0x31)=0;W(l,0)=(u32)n2.vt;}
  if(W(SUB,0)==(u32)n2.vt0)W(SUB,0)=(u32)n2.vt;
  return 1;}
 u32 on=m==2;if(n2.two!=on){n2.two=(u8)on;B(l,0x5c)=1;B(l,0x64)=1;B(SUB,0x5c)=1;B(SUB,0x64)=1;}
 if(on&&(W(l,8)!=4u||W(l,12)!=n2_w||W(l,16)!=58u)){W(l,4)=6;W(l,8)=4;W(l,12)=n2_w;W(l,16)=58;B(l,0x5c)=1;}   /* the title's box holds both lines (the walk clips to it) */
 return 1;
}
static u32 dec(char *d,u32 v){char t[4];u32 n=0;do{t[n++]=(char)('0'+v%10u);v/=10u;}while(v&&n<4u);for(u32 i=0;i<n;i++)d[i]=t[n-1u-i];return n;}
/* the lines' boxes (y from the bottom, 24 px high; exp3n emulator ink rows): two lines Y1 / Y2 - line 1 as high as the footer's clip allows (ink from row 430), line 2 19 px below it, 2 px under the tabs' text line; one line Y0 = on the Tracks page's footer texts ("C Minor", "CPU") */
#define Y1 23   /* exp3s (9 Dec: the two lines sat at the top limit): the pair centred on the tabs' text line, 18 px apart */
#define Y2 5
#define Y0 18
#define Y0M 12   /* exp3x (10 Dec): the one line on the tabs' text line on EVERY page (emulator: cap top 445 / baseline 461 = the tab texts) */
void mq_build(void);
/* exp3u (9 Dec, hardware exp3s: Launch Copy/Paste did nothing): the stock Launch burger actions act on the native
   selected clip (MODEL +144, set by a cell tap: 08138168 with make), our arrows move only our cursor (playground_ui.c
   launch_cur_t/_r). When the burger opens, the cursor's cell becomes the native selection, as a tap would make it. The
   menu (1.7.1 id FE) gets "Duplicate Seq" (10B6, seqview.c sk_dup_launch) in its empty third cell. */
static u8 lau_open;
static void lau_menu(void){
 for(u32 m=0;m<20;m++){u8 *mn=(u8*)805511880u+m*0xe0u;   /* the 1.7.1 menu table 300322C8, decimal: the tree translation maps hex tokens */
  if(W(mn,0)==254u&&B(mn,0xcc)==6u&&!W(mn,4+2*20)){W(mn,4+2*20)=0x10b6u;W(mn,8+2*20)=(u32)"Duplicate Seq";W(mn,20+2*20)=1;}}
 void *pp=(void*)W((void*)0x300366e8u,0xfdcu+0x18u);u32 open=pp&&!B(pp,0x30);
 if(open&&!lau_open){u32 t=cursor_t(),h=handle(t);if(h){SELECT_TRACK(MODEL,t);u32 o=h;SELECT_SEQ(MODEL,&o,cursor_row(),1);}}
 lau_open=(u8)open;
}
/* exp3x/exp3y (hardware exp3x: the title stayed 4 px high): the native title on pages without our line sits on the
   tabs' text line (box y 16 -> 12); +0x64 too - the label keeps its laid-out text position until it re-lays out (hardware) */
/* exp3y (hardware exp3x: the label jittered on Multisample - 1010 re-lays it out every frame there): one writer -
   the shift is made at most twice per page visit; where 1010 keeps moving the title back we leave it (no per-frame fight) */
static void tshift(void){u8 *l=LABEL;u8 pg=(u8)PAGE;if(n2.tpg!=pg){n2.tpg=pg;n2.tcnt=0;}
 if(W(l,8)==16u&&W(l,16)==42u&&n2.tcnt<2u){n2.tcnt++;W(l,8)=12u;B(l,0x5c)=1;B(l,0x64)=1;}}
static void tick(void){
 mq_build();   /* exp3o: mprof.c (in this overlay) */
 u32 k=kind();
 if(n2.held&&!n2.hon&&NOW-n2.at>=HOLD_MS&&k==n2.kind)hold_on();
 gate(k);if(!(GATED(k)&&active(k))&&n2.ledon){n2.ledon=0;FLUSH_PADS(PADS);}else if(GATED(k)&&active(k))leds(k);
 if(!show(1)){tshift();return;}   /* exp3y: also while the title is not ours (project load) */
 if(n2.mix_want&&!n2.held){u32 on=n2.mix_want&1u;n2.mix_want=0;
  /* exp3q (bench): after the native tab cycle K16 did not always see MIXER's release - its hold state stayed 'MIXER held' and its
     pad flush kept forcing Solo / Mute (play_mute_ui.c mixer_hold_pads). MIXER is up (nav2 saw the release): end that stale hold. */
  if(K16[0]==K16_MAGIC&&K16[1]==5u){K16[1]=0;K16[2]=0;W((void*)0x24048d40u,0)=0;}
  if(PAGE==0x1fu)mix_set(on);}

 /* exp3x (10 Dec, hardware: LAUNCH -> TRACKS kept Launch's pad colours): TRACKS pressed from another page saves that
    page's pads and, released without a pick, gives them back (perf_ui.c tracks_button) - Launch's clip colours stay on the
    Tracks page. After entering Tracks, once the TRACKS hold is over, the pads are rebuilt natively (as stock does). */
 {u8 pg=(u8)PAGE;if(pg==2u&&n2.lpg!=2u)n2.tfix=1;else if(pg!=2u)n2.tfix=0;n2.lpg=pg;
  if(n2.tfix&&!tracks_hold_active()){n2.tfix=0;n2_rebind=3;}}
 n2_fast=k!=K_NONE;
 if(!k){show(0);tshift();return;}   /* exp3x (10 Dec): the native title on pages without a pad level line sits on the tabs' text line too (native box y 16 -> 12) */
 if(k==K_LAU)lau_menu();
 /* line 1: the selected track's name and its selected clip's (model +144) - not the page title (Mixer: none, INST: pad) */
 char a[32],nm[32];u32 h=0,j=0,q=W(MODEL,0x144);nm[0]=0;u32 lt=track();
 if(k==K_LAU){lt=cursor_t();q=launch_clip(lt,cursor_row());}   /* exp3o (coordinator, hardware exp3n): Launch = the clip cursor's track and cell */
 if(TRACK(MODEL,lt,&h)&&h)name_of(&h,nm);
 for(u32 i=0;nm[i]&&j<28;i++)a[j++]=nm[i];nm[0]=0;if(q)name_of(&q,nm);
 if(!j){copy(a,"Track ",8);j=6;a[j++]=(char)('1'+(lt&7u));}   /* exp3y: an empty slot shows "Track N" like 1010's title, never the pad function */
 if(nm[0]&&j){a[j++]=' ';a[j++]=(char)0xb7;a[j++]=' ';}for(u32 i=0;nm[i]&&j<31;i++)a[j++]=nm[i];a[j]=0;
 char b[32];j=0;u32 fl=n2.flash&&NOW-n2.flash_at<1000u;if(fl){b[j++]=(char)n2.flash;b[j++]=' ';}else n2.flash=0;
 copy(b+j,"[2:8] ",8);j+=6;u32 sec=second(k);copy(b+j,fn(k,sec),26);
 if(k==K_SEQM&&sec){u32 n=seqm_len(),lo=n2.pw*16u+1u,hi=lo+15u;if(hi>n)hi=n;while(b[j])j++;b[j++]=' ';j+=dec(b+j,lo);b[j++]='-';j+=dec(b+j,hi);b[j]=0;}   /* the pad page */
 /* the column pages (Tracks, Mixer): their columns reach down to the footer - line 2 alone, on the footer's text line
    (hardware exp3m: line 1 touched the selected column's frame) */
 /* exp3u (9 Dec, final): ONE line - the track / instrument and its clip (track colour); on every layer switch
    (latch, unlatch, momentary hold) the new pad function flashes there for ~1 s. The column pages (Tracks, Mixer) keep their
    single pad-function line. No tap-to-switch on the line any more (switching: hold the page button + Right / Left, or hold). */

 u32 w=room(),ink=TRACK_INK(lt)&0xffu;n2_w=w;const char *t1=fl||!a[0]?b:a;   /* owner 10 Dec: Tracks / Mixer show the track name too */
 if(line(n2.c1,"",Y1,w,ink)|line(n2.c2,t1,Y0M,w,ink)){B(LABEL,0x5c)=1;B(LABEL,0x64)=1;}   /* the title's repaint paints the lines (they are not in the widget tree) */
 show(2);
}
/* ops (resident callers; ovl.c pages for tests): 4 tick, 5 a button record (a = code | index << 16), 7 a gated pad,
   6 tests (a: 0 two | kind << 8 | held << 16 | seqd << 24, 1 kind, 2 switched on, 3 / 4 the line labels, 7 Kit/Seq toggle,
   8 chord inversion, 9 gate byte | tag << 8 | ledon << 16 | pw << 24, 10..25 the pad LEDs, 26 latched mask) */
__attribute__((used,noinline)) int nav2_o(u32 op,u32 a,u32 b,u32 c,u32 d){
 (void)c;(void)d;
 if(op==4){tick();return 0;}
 if(op==5)return hw(a&0xffffu,a>>16);   /* 1 taken, 0x100 | button: taken, the resident caller replays the press */
 if(op==7)return pad(a);
 if(op==6&&a==7)return seq_toggle();
 if(op==6&&a==8){u32 i=99;chord_get(MODEL,0,KEY_INV,&i);return (int)i;}
 if(op==6&&a==27){u32 i=999;chord_get(MODEL,0,KEY_ROOT,&i);return (int)i;}
 if(op==6&&a==9)return (int)(GATE[14]|(u32)GATE[15]<<8|(u32)n2.ledon<<16|(u32)n2.pw<<24);
 if(op==6&&a>=10&&a<26)return (int)n2.led[a-10];
 if(op==6&&a==26)return n2.lat;
 if(op==6&&a==29){u32 h=handle(track()),o=99;GETP(MODEL,&h,KEY_PADOCT,&o);return (int)o;}   /* exp3n tests: Pad Octave */
 if(op==6&&a==28)return (int)kit_mute(b,0);   /* exp3n tests: the Kit sound on pad b: 1 muted, 2 not, 0 none */
 if(op==6)return a==1?(int)kind():a==2?latched(kind()):a==3?(int)(u32)n2.c1:a==4?(int)(u32)n2.c2:(int)(n2.two|n2.kind<<8|(u32)n2.held<<16|(u32)n2.seqd<<24);
 return 0;
}
#pragma clang attribute pop
#pragma clang section text="" rodata=""

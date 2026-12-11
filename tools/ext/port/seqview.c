/* exp30 (26 Nov 2026) SD-card extension part: the merged Seq view of the piano page and the drawn marks of the
 * held step / selected note (moved here for flash room, approved). Every native address is a 1.6.8 address.
 * GPL-3.0-or-later. Resident callers: port/ext_ui.c ext_ui (hook 7); without ext.bin the piano page keeps its native
 * Seq and Auto tabs and the held step has no dots, rings or ratchet picture (the Ratchet cell then shows "3x").
 *
 * Merged Seq view (/tmp/exp30/SEQ_AUTO_DESIGN.md): Seq (tab 1) and Auto (tab 2) share ONE encoder row in the native
 * Auto order: Event / Step | Amount | Targets (2-3) | Length | Quant | Slide | Lane.
 *   Lane = Off, A, B, C, D. Off = tab 1 (notes; recorded automation keeps playing, Off only hides it), A-D = tab 2 on that
 *   lane. Length = Bars (stops at useful values, bars_ui.c) or, after a tap, single steps (native Step Count; at most 256
 *   steps = 16 bars of 1/16, the native clip limit). Quant = Quant Size with Snap; the lowest value Off = snap off.
 *   Keys 91 (Quant) and 92 (Lane): empty after native registry construction and unused in the repo.
 *   exp31 (the drum-kit Seq view showed the 2x8 step cells, not the piano roll): a one-shot track's Seq view IS
 *   its piano roll on page 17 (the resident navigation opens it for footer Seq, workflow_ui.c) with the same row; Lane
 *   Off = notes (tab 1), Lane A-D = that lane (tab 2), all in this view. The native piano view marks a one-shot owner
 *   with +125DAE = 1 (0815CD86: owner type not 15..22), which exp30's "merged?" test refused - so the row never came.
 *   Follow (the step views' page-follows-playhead switch) sits in the Targets place while Lane is Off.
 * Marks (plan section 3): tap switches function = small filled dots under the value (active white, others grey);
 *   tap maps = one hollow ring; Ratchet = one white bar per hit at that hit's velocity (Euclid velocity glyph style). */
#include "ext_api.h"
#define W(p,o) (*(volatile u32*)((u8*)(p)+(o)))
#define H(p,o) (*(volatile u16*)((u8*)(p)+(o)))
#define B(p,o) (*(volatile u8*)((u8*)(p)+(o)))
#define MODEL ((void*)0x30025300u)
#define REGISTRY (*(volatile u32*)0x30032de4u)
#define SET_TEXT NFN(0x081727b6,void(*)(void*,u32,const char*))
#define PIANO_EVENT NFN(0x0815c304,int(*)(void*,void*))
#define PIANO_HEADER NFN(0x0815b730,void(*)(void*))
#define SLOT_SET NFN(0x08173d7c,void(*)(void*,u32,int,u32))
#define SLOT_TITLE(s,t) NFN(0x081809de,void(*)(void*,const char*))((u8*)(s)+0x3c8,(t))
#define GET NFN(0x08134a70,int(*)(void*,void*,u32,void*))
#define FILL NFN(0x08168d62,void(*)(const int*,u32,u32))
#define QUANT_KEY 0x91u
#define LANE_KEY 0x92u
#define BARS_KEY 0x175u
#define K_QSIZE 0x68u
#define K_SNAP 0x61u
#define K_COUNT 0x62u
#define K_EVENT 0x17cu
#define K_LANE 0x1dbu
int bars_registry(void*);void bars_bind(void*,u32);unsigned bars_index(void*,int*);int piano_one_shot(void*);u32 locks_ratchet_get(u32);int nav_event(void*);int seq_follow(int);
int piano_note_step(void*,int);int piano_selecting(void*);int piano_custom_view(void);
#define K_STEPLEN 0x60u
#define N_NODE NFN(0x0812eedc,int(*)(void*,u32,void*))
#define N_READ NFN(0x0810d590,int(*)(void*,u32,void*))
#define SEL_GET NFN(0x08176ed0,int(*)(void*,u32,void*))
int drum(u32,u32,u32);
static u32 flags; /* bit 0: Length turns single steps */
static u32 busy;  /* a tab change of ours is running (the native header calls back) */
static u8 nr_want,nr_hold; /* exp52: the note row is shown (Select on or a note held, and a note selected); frames held */
static u8 nr_arrow;  /* exp3p (hardware exp3n/o): a note chosen with Left / Right (or pitched with Up / Down) keeps the note row
                        until the next touch on the grid */
void seq_note_row(void *v){nr_arrow=1;if(!nr_want&&v&&W((u8*)v+0x38,0x1254)){nr_want=1;PIANO_HEADER(v);}}   /* nav2.c n2_do 3 / 4 */
static const char *quant_names[14];
static const char t_quant[]="Quant",t_lane[]="Lane",t_length[]="Seq Len",t_dash[]="-"; /* exp34: "Seq Len", like Step Len next to it */
/* exp34 (item 2): the Seq Len values read "1 bar", "2 bars" ... (turn) or "16 steps" (after a tap); the resident
   Bars descriptor takes this title and these names in the merged view (op 13), so no repaint shows anything else. */
static char len_text[64][9],step_text[12];static const char *len_names[65];static u32 len_desc[3];
static const u32 *len_table(void *v){
 if(!len_names[0]){len_names[0]="Open";for(u32 i=1;i<=64;i++){NFN(0x081890fa,int(*)(char*,u32,const char*,...))(len_text[i-1],9,i==1?"%d bar":"%d bars",(int)i);len_names[i]=len_text[i-1];}}
 len_desc[0]=(u32)t_length;len_desc[1]=(u32)len_names;len_desc[2]=0;return len_desc;
}
static const char *const lane_names[5]={"Off","A","B","C","D"};
char pg_note_nn[128][6];const char *pg_note_np[128]; /* exp52: notenames.h */
static int registry(void){
 u32 r=REGISTRY;if(!r)return 0;
 void *dq=(void*)(r+QUANT_KEY*32),*dl=(void*)(r+LANE_KEY*32),*d68=(void*)(r+K_QSIZE*32);
 if((H(dq,0)&&W(dq,4)!=(u32)t_quant)||(H(dl,0)&&W(dl,4)!=(u32)t_lane)||B(d68,2)!=7||W(d68,12)>13)return 0;
 u32 n=W(d68,12);const char *const *nat=(const char*const*)W(d68,8);quant_names[0]="Off";for(u32 i=0;i<n;i++)quant_names[i+1]=nat[i];
 for(u32 j=0;j<8;j++){W(dq,j*4)=W(d68,j*4);W(dl,j*4)=0;}
 H(dq,0)=QUANT_KEY;W(dq,4)=(u32)t_quant;W(dq,8)=(u32)quant_names;W(dq,12)=n+1;
 H(dl,0)=LANE_KEY;B(dl,2)=7;W(dl,4)=(u32)t_lane;W(dl,8)=(u32)lane_names;W(dl,12)=5;
 /* exp34 (item 2: one stable title): the native Step Count descriptor (62) is titled "Seq Len" too - with the
    extension every place that shows it is a Seq view (merged piano Seq view after a tap, one-shot Seq row) */
 {void *dc=(void*)(r+K_COUNT*32);if(H(dc,0)==K_COUNT)W(dc,4)=(u32)t_length;}
 return 1;
}
static void cell(void *v,u32 i,u32 key,int value,const char *title,const char *text){
 void *bar=(u8*)v+0x55f0,*sl=(u8*)bar+0x38+i*0x468;
 H(v,0x11bcc0+i*2)=(u16)key;W(v,0x11bcd0+i*4)=(u32)value;W(v,0x11bca0+i*4)=W(v,0x11cd00);
 SET_TEXT(bar,i,0);SLOT_SET(sl,key,value,1);SLOT_TITLE(sl,title?title:"");B(sl,0x30)=0; /* never hidden: a hidden slot stays hidden on the other tabs */
 if(text)SET_TEXT(bar,i,text);
}
static u32 prop(void *v,u32 key){u32 h=W(v,0x11cd00),x=0;GET(MODEL,&h,key,&x);return x;}
/* exp33 (item 15: the Event encoder moved through the notes but showed no value): the selected note's place in
   time order (melodic_eu.c note_key_less: time, then pitch) of the clip's notes, "3/12"; "-" with no note selected */
static char event_text[12];
static const char *event_value(void *v){
 void *g=(u8*)v+0x38,*root=(void*)W(MODEL,0),*node=0;u32 id=0,e[6],sel[6],n=0,k=0,have=0;
 if(W(g,0x1254))SEL_GET(g,0,&id);
 if(!root||!N_NODE(root,W(v,0x11cd00),&node)||!node)return t_dash;void *c=(u8*)node+12;u32 cnt=W(c,0x3000);if(cnt>511)return t_dash;
 for(u32 i=0;i<cnt;i++)if(N_READ(c,i,e)&&B(e,0)==1&&id&&e[3]==id){for(u32 j=0;j<6;j++)sel[j]=e[j];have=1;}
 for(u32 i=0;i<cnt;i++)if(N_READ(c,i,e)&&B(e,0)==1){n++;if(have&&(e[1]<sel[1]||(e[1]==sel[1]&&(e[4]&0xffffu)<(sel[4]&0xffffu))))k++;}
 if(!have)return t_dash;NFN(0x081890fa,int(*)(char*,u32,const char*,...))(event_text,sizeof(event_text),"%d/%d",(int)k+1,(int)n);return event_text;
}
static int merged(void *v){if(!v)return 0;u32 tab=B(v,0x125dac);return B(MODEL,0x12c)==0x17&&(tab==1||tab==2)&&(!B(v,0x125dae)||piano_one_shot(v))&&W(v,0x11cd00);}
void groove_save(void*); /* drummer_view.c (exp37) */
#define ID_GROOVE 0x108cu /* exp37: burger "Save as Groove" (extension only; 1088 is the resident one-shot Kit action) */
#include "ovl.h"
/* exp45 (space): the merged Seq view header and its events run only on the piano page Seq / Auto tabs (or a one-shot
   tab 0): code in the Euclid + Steps overlay (OVL_EUC), reached through ovl_use (no other overlay is used there) */
#pragma clang section text=".ovl.euc" rodata=".ovl.euc.ro"
#pragma clang attribute push (__attribute__((target("long-calls"))), apply_to=function)
#include "notenames.h"
void seq_header_o(void *v){
 note_names();
 /* exp31: a one-shot track has no Event tab of its own here (its steps are edited on page 27): tab 0 -> the Seq tab */
 if(v&&!busy&&B(MODEL,0x12c)==0x17&&B(v,0x125dac)==0&&W(v,0x11cd00)&&piano_one_shot(v)){busy=1;u32 a[5]={EV171(0x4a),0,0,0,0};PIANO_EVENT(v,a);busy=0;return;}
 if(!merged(v)||!registry()||!bars_registry(v))return;u32 tab=B(v,0x125dac);
 /* exp52 (4 Dec, "major flaw": selecting a note in the melodic Seq view left the Seq row on the encoders): Lane Off
    with a selected note shows the native note row (Note | Velocity | Prob | Start | Length | Ratchet | Lock 1 | Lock 2,
    the Event tab's own header, built by the native header with the tab byte at 0 for that one call); no note selected =
    the Seq row again (the native view rebuilds its header on every selection change) */
 if(tab==1&&!busy&&nr_want){busy=1;B(v,0x125dac)=0;PIANO_HEADER(v);B(v,0x125dac)=1;busy=0;return;}
 u32 q=prop(v,K_QSIZE),snap=prop(v,K_SNAP),lane=tab==2&&H(v,0x11bcc0+14)==K_LANE?W(v,0x11bcd0+28)+1u:0u;
 /* exp33 (item 19): Lane Off: encoder 4 = Step Len (the native setting, 1/32 ... 1/4; the burger entry is gone),
    encoder 3 empty (a one-shot track keeps its Follow there, exp31); Lane A-D: encoders 3-4 are the Targets */
 if(tab==1){cell(v,0,K_EVENT,0,"Event",event_value(v));cell(v,1,0,0,0,0);cell(v,2,0,0,0,0);cell(v,6,0,0,0,0);   /* exp46: no Slide while no lane is shown; exp3u (9 Dec, fixed slots): no Amount either - empty, not "-" */
  cell(v,3,K_STEPLEN,(int)W(v,0x11cd14),"Step Len",0);
  if(piano_one_shot(v))cell(v,2,0x88u,seq_follow(-1),"Follow",0);}
 {u32 n=W(v,0x11cd18);if(n)NFN(0x081890fa,int(*)(char*,u32,const char*,...))(step_text,sizeof(step_text),n==1?"%d step":"%d steps",(int)n);
  if(flags&1u)cell(v,4,K_COUNT,(int)n,t_length,n?step_text:"Open");
  else{bars_bind(v,4);SLOT_TITLE((u8*)v+0x55f0+0x38+4*0x468,t_length);
   int rel=0;bars_index(v,&rel);if(rel&&n)SET_TEXT((u8*)v+0x55f0,4,step_text);}} /* not whole bars: the exact steps */
 cell(v,5,QUANT_KEY,snap?(int)q+1:0,t_quant,0);
 cell(v,7,LANE_KEY,(int)lane,t_lane,0);
 if(tab==2){ /* the native Targets button (view +7D64, its text +7DA0) and the target names (+7A2C, 318 px over slots 4-5)
    move one slot left: button in slot 3's place (2-3 = Targets), names in slot 4's - Length and Quant are visible again */
  u8 *bt=(u8*)v+0x7d64,*bl=(u8*)v+0x7da0,*nm=(u8*)v+0x7a2c;
  if(W(bt,4)==491u&&W(bt,12)==143u)W(bt,4)=332u;if(W(bl,4)==524u&&W(bl,12)==76u)W(bl,4)=365u;
  if(W(nm,4)==642u&&W(nm,12)==318u){W(nm,4)=483u;W(nm,12)=159u;}}
}
/* exp52: Select lit (melodic_eu.c piano_selecting) or a touch held on the grid (+9BC) for 20 ticks, with a note selected (+1254) = the note
   row; a change rebuilds the header (Select's footer toggle and a hold do not rebuild it natively). Seq tab only. */
/* exp52 (4 Dec): the audio core ends a clip's last step on its Quant Size grid (stock M7 0806074E), so 15 steps
   with Quant 1 bar loop every 16. When Seq Len changes (turn or steps) to a length that is not a whole number of Quant
   units, Quant follows the Step Len (1/16 steps -> 1/16); whole-bar lengths keep their Quant (launch on the bar). Only on
   a length change, so a Quant chosen afterwards stays. Units: 1/48 quarter (triplets exact). */
static const u16 q48[13]={384,192,96,64,48,32,24,16,12,8,6,4,3};   /* Quant Size 2 bars .. 1/64 (Step Len index - 2) */
static u32 lc_clip,lc_count;
static void quant_follow(void *v){
 u32 clip=W(v,0x11cd00),n=W(v,0x11cd18),j=W(v,0x11cd14);
 if(clip!=lc_clip){lc_clip=clip;lc_count=n;return;}
 if(n==lc_count)return;lc_count=n;if(!n||j>14)return;
 u32 st=j>=2?q48[j-2]:j?768u:1536u,qi=prop(v,K_QSIZE),snap=prop(v,K_SNAP);if(qi>12||!snap)return;
 if((n*st)%q48[qi]==0)return;
 u32 to=j>=2?j-2:0;u32 b[5]={EV171(0xcf),0,K_QSIZE,to,0};PIANO_EVENT(v,b);PIANO_HEADER(v);
}
void nr_tick_o(u8 *g){void *v=g-0x38;
 quant_follow(v);
 nr_hold=B(g,0x9bc)?(nr_hold<99?nr_hold+1:99):0;
 static u8 nr_lat;if(nr_hold==1)nr_lat=nr_arrow=0;if(nr_hold>20&&W(g,0x1254))nr_lat=1;if(!W(g,0x1254))nr_lat=0;   /* the next touch ends it */   /* exp52d (a note selected by touch keeps the note encoders, as with Select) */
 u8 w=W(g,0x1254)&&(piano_selecting(v)||nr_hold>20||nr_lat||nr_arrow||W(g,0x1254)>1u);   /* exp3m (hardware exp3l2: one-shot touch selection kept the Seq row; a lasso): one-shot too, and more than one selected note (a lasso) */
 if(w!=nr_want){nr_want=w;PIANO_HEADER(v);}}
/* exp52 (4 Dec): Euclid freeze in the melodic Seq view. While the clip's melodic Euclid rows play (eufreeze.h), the
   first touch on the piano grid (Seq tab) or the first note-encoder turn asks "Freeze Euclid into notes?" - the prompt
   of the Stepper / Drummer (clip_claim.c claim_draw), drawn over the grid (op 29 paints it instead of the native grid).
   Freeze clears the rows' enable bits (the clip then plays its notes); Cancel leaves the clip as it is. sq_ask: 1 = set
   by a touch down (its own lift is not an answer), 2 = waiting for an answer. */
#include "clip_claim.h"
#include "eufreeze.h"
#include "claim_ui.h"   /* exp52d */
#define L_CTOR NFN(0x08180940,void(*)(void*))
#define L_FONT NFN(0x08180990,void(*)(void*,u32))
#define L_TEXT NFN(0x081809de,void(*)(void*,const char*))
#define L_PAINT NFN(0x081805c8,void(*)(void*,void*,void*))
static u32 sq_ask;static void *sq_surf;static u8 sq_lab[3][0xa0] __attribute__((aligned(8)));
static void sq_box(int x,int top,int w,int h,u32 c){if(w>0&&h>0){int r[4]={x,480-top-h,w,h};FILL(r,c,(u32)sq_surf);}}
static void sq_text(void *ctx,u32 i,int x,int top,int w,int h,const char *t,u32 c,u32 al){u8 *l=sq_lab[i>2?2:i];if(!W(l,0)){L_CTOR(l);L_FONT(l,0);}
 B(l,0x53)=(u8)c;B(l,0x54)=0xf1u;B(l,0x51)=(u8)al;B(l,0x5c)=1;L_TEXT(l,t);int r[4]={x,480-top-h,w,h};W(l,4)=(u32)r[0];W(l,8)=(u32)r[1];W(l,12)=(u32)w;W(l,16)=(u32)h;L_PAINT(l,ctx,r);}
static void sq_button(int x,int top,int w,int h,u32 c){sq_box(x,top,w,2,c);sq_box(x,top+h-2,w,2,c);sq_box(x,top,2,h,c);sq_box(x+w-2,top,2,h,c);}
static void sq_clear(int top){sq_box(0,top,1280,429-top,0xf1u);}
static int sq_live(void *v){return !piano_one_shot(v)&&!piano_custom_view()&&eu_live(W(v,0x11cd08),prop(v,0x73));}
int seq_grid_o(u32 op,u8 *g,u32 b){
 void *v=g-0x38;if(!merged(v)||B(v,0x125dac)!=1||piano_custom_view())return 0;
 if(stq[0]&&stq[1]==W(v,0x11cd00)){   /* exp3m: the Stepper takeover prompt (berlin_view.c stq) */
  if(op==29){if(!b||!W((void*)b,4))return 0;sq_surf=(void*)W((void*)b,4);sq_box(0,64,1280,365,0xf1u);static const ClaimGfx cs={sq_text,sq_button,sq_clear};claim_draw((void*)b,CLAIM_STEPS,stq_text(),&cs);return 1;}
  if(op==28){u32 *pt=(u32*)b;if(pt){int a=claim_touch(CLAIM_STEPS,pt[0],480u-pt[1]);if(a>=0){stp_answer(a);B(g,0x4f0)=1;}}}
  return 1;}
 if(op==29){if(!sq_ask||!b||!W((void*)b,4))return 0;sq_surf=(void*)W((void*)b,4);sq_box(0,64,1280,365,0xf1u);
  static const ClaimGfx cg={sq_text,sq_button,sq_clear};claim_draw((void*)b,CLAIM_FREEZE,eu_cycle_label(W(v,0x11cd08),prop(v,0x73)),&cg);return 1;}
 if(op==27){if(sq_ask)return 1;if(sq_live(v)){sq_ask=1;B(g,0x4f0)=1;return 1;}return 0;}
 if(op==28){if(!sq_ask)return 0;if(sq_ask==1){sq_ask=2;return 1;}u32 *pt=(u32*)b;if(!pt)return 1;
  int a=claim_touch(CLAIM_FREEZE,pt[0],480u-pt[1]);if(a<0)return 1;if(a!=CLAIM_A_CANCEL){u32 own=W(v,0x11cd08),row=prop(v,0x73);eu_freeze_to(v,row,a==CLAIM_A_16?16u:a==CLAIM_A_32?32u:eu_cycle(own,row));PIANO_HEADER(v);}sq_ask=0;B(g,0x4f0)=1;return 1;}
 return 0;
}
/* exp52 (4 Dec): the melodic Euclid view on a clip that is not (or no longer) Euclid's - notes in the clip and no
   enabled row (frozen, or never Euclid) - says "Not a Euclid clip" (eucview.c) and the first value turn (any encoder but
   Row) asks "Euclid will rewrite this clip." Rewrite / Cancel (eucview.c draws it, its touches answer); Rewrite sends the
   held turn on to the native Euclid code and lets this clip through until another clip is shown. */
u32 euc_ask,euc_grant,euc_ev[5];void *euc_v;
static u32 clip_notes(void *v){void *root=(void*)W(MODEL,0),*node=0;u32 c=W(v,0x11cd00);if(!root||!c||!N_NODE(root,c,&node)||!node)return 0;u32 n=W((u8*)node+12,0x3000);return n>511?0:n;}
int euc_foreign(void *v){return !piano_one_shot(v)&&clip_notes(v)&&!eu_live(W(v,0x11cd08),prop(v,0x73));}
static int euc_gate(void *v,void *e){
 if(H(e,0)!=EV171(0xcf))return 0;if(euc_grant==W(v,0x11cd00))return 0;if(W(e,8)==H(v,0x11bcc0))return 0;   /* Row: just picks a row */
 if(!euc_foreign(v))return 0;
 /* exp3u (9 Dec): no prompt - as on a one-shot, the first value turn writes the pattern; one Undo brings the notes back */
 {u32 c=W(v,0x11cd00);NFN(0x08134d38,void(*)(void*,u32*))(MODEL,&c);euc_grant=W(v,0x11cd00);}return 0;
}
int seq_event_o(void *v,void *e){
 {u32 piano_eu_row(void*);if(piano_eu_row(v))return euc_gate(v,e);}   /* the Euclid view (it runs on the Seq tab) */
 if(!merged(v))return 0;
 if(H(e,0)==ID_GROOVE){if(merged(v)&&B(v,0x125dac)==1&&piano_one_shot(v))groove_save(v);return 1;}
 if(H(e,0)!=EV171(0xcf)||!merged(v))return 0;u32 key=W(e,8);int x=(int)W(e,12);
 if(nr_want&&B(v,0x125dac)==1&&sq_live(v)&&key!=K_STEPLEN&&key!=K_COUNT&&key!=QUANT_KEY&&key!=LANE_KEY&&key!=BARS_KEY){sq_ask=2;B((u8*)v+0x38,0x4f0)=1;return 1;}   /* exp52: a note encoder on a playing Euclid clip asks first */
 /* exp3p (hardware exp3n/o: with a note selected the note row's encoders did nothing, Velocity jumped back): the note row is
    the native Event tab's header shown on the Seq tab (tab byte 1), and the native view applies note edits only on its Event tab -
    the CF of a note cell runs with the tab byte at 0 for that one call (as the header is built), then the row is rebuilt */
 if(nr_want&&B(v,0x125dac)==1&&key!=K_STEPLEN&&key!=K_COUNT&&key!=QUANT_KEY&&key!=LANE_KEY&&key!=BARS_KEY&&key!=K_EVENT){
  busy=1;B(v,0x125dac)=0;PIANO_EVENT(v,e);B(v,0x125dac)=1;busy=0;PIANO_HEADER(v);return 1;}
 if(key==K_STEPLEN&&B(v,0x125dac)==1&&(x<6||x>13)){u32 a[5]={EV171(0xcf),W(e,4),K_STEPLEN,(u32)(x<6?6:13),0};PIANO_EVENT(v,a);PIANO_HEADER(v);return 1;} /* 1/4 ... 1/32T */
 if(key==0x88u&&piano_one_shot(v)){seq_follow(x!=0);PIANO_HEADER(v);return 1;}
 /* exp34 (item 1b): single steps: a quick turn down (native acceleration) never lands on Open (Step Count 0, the
    clip then loops after its Quant Size: silence); Open only from exactly 1 step with one plain detent */
 /* exp37 (Seq Len down while playing changed only the display): the view's CF reaches the audio core as a CLIP
    handle, which its router drops; the model post D7 {clip, 62, steps} gives it track handle + row (as bars_ui.c) */
 if(key==K_COUNT){int fv=(flags&1u)&&x<1&&!(x==0&&W(v,0x11cd18)==1u)?1:x;u32 clip=W(v,0x11cd00);
  if(clip&&fv>=0&&fv<=256){u32 d[5]={EV171(0xd7),clip,K_COUNT,(u32)fv,0};NFN(0x08141ea4,int(*)(void*,void*))(MODEL,d);}}
 if(key==K_COUNT&&(flags&1u)&&x<1&&!(x==0&&W(v,0x11cd18)==1u)){u32 a[5]={EV171(0xcf),W(e,4),K_COUNT,1,0};PIANO_EVENT(v,a);PIANO_HEADER(v);return 1;}
 if(key==QUANT_KEY){u32 a[5]={EV171(0xcf),0,K_SNAP,x>0,0};PIANO_EVENT(v,a);
  if(x>0){u32 b[5]={EV171(0xcf),0,K_QSIZE,(u32)x-1u,0};PIANO_EVENT(v,b);}
  PIANO_HEADER(v);return 1;}
 if(key!=LANE_KEY)return 0;
 if(x>4)x=4; /* exp31: a turn past D asked the native view for a fifth lane (the slot does not clamp our key) */
 u32 tab=B(v,0x125dac);
 if(x<=0){if(tab!=1){u32 a[5]={EV171(0x4a),0,0,0,0};PIANO_EVENT(v,a);}return 1;}
 if(tab!=2){u32 a[5]={EV171(0x4b),0,0,0,0};PIANO_EVENT(v,a);}
 u32 b[5]={EV171(0xcf),W(v,0x11cd00),K_LANE,(u32)x-1u,0};PIANO_EVENT(v,b);PIANO_HEADER(v);return 1;
}
#pragma clang attribute pop
#pragma clang section text="" rodata=""
static int hdr_need(void *v){return v&&B(MODEL,0x12c)==0x17&&W(v,0x11cd00)&&(merged(v)||(B(v,0x125dac)==0&&piano_one_shot(v)));}
static u32 hdr_retry;   /* the overlay could not come in (another one was running): build the header again next frame */
static void header(void *v){if(hdr_need(v)){if(ovl_use(OVL_EUC))seq_header_o(v);else hdr_retry=1;}}
static int event(void *v,void *e){return (merged(v)||piano_custom_view())&&ovl_use(OVL_EUC)?seq_event_o(v,e):0;}   /* exp52: + the melodic Euclid view (rewrite prompt) */
/* ---- marks: native UI rectangles (x from the left, y from the bottom); only the strip below the value is ours */
#define HFILL(x,y,w,h,c) {int r_[4]={(int)(x),(int)(y),(int)(w),(int)(h)};FILL(r_,(c),surface);}
static void marks(void *slot,void *paint,u32 n,u32 active){
 if(!paint||(!B(paint,0)&&!B(paint,1))||!W(paint,4)||B(slot,0x30))return;u32 surface=W(paint,4);
 int sx=(int)W(slot,4),sy=(int)W(slot,8),sw=(int)W(slot,12),tight=(int)(active>>8);active&=255u;if(sw<100||sw>320)return;
 /* tight (piano page 17: its grid starts right under the header): 6 px between the value and the grid */
 int y=tight?sy+10:sy+2,h=tight?6:8;
 HFILL(sx,tight?y:sy,sw,tight?6:12,0xf1u);if(n>3)return; /* cleared on every paint: a mark that went away goes */
 int cx=sx+sw/2;
 /* exp33 (item 18): the ring sits centred under the value TEXT: the value label's rendered width (+58) and
    alignment (+51: 2 centre, 3 right, else left) give the text's own centre */
 if(!n){void *l=(u8*)slot+0xa8;int lx=(int)W(l,4),lw=(int)W(l,12),tw=(int)W(l,0x58);u32 al=B(l,0x51);
  if(lw>0&&lw<=sw+8&&tw>0&&tw<=lw)cx=al==2?lx+lw/2:al==3?lx+lw-tw/2:lx+tw/2;}
 if(!n){static const u8 ring[8][2]={{2,4},{1,6},{0,8},{0,8},{0,8},{0,8},{1,6},{2,4}},small[6][2]={{1,4},{0,6},{0,6},{0,6},{0,6},{1,4}};
  for(int i=0;i<h;i++){int a=tight?small[i][0]:ring[i][0],w=tight?small[i][1]:ring[i][1],x=cx-h/2+a;
   if(i==0||i==h-1){HFILL(x,y+i,w,1,0xf2u);}else{HFILL(x,y+i,1,1,0xf2u);HFILL(x+w-1,y+i,1,1,0xf2u);}}
  return;}
 static const u8 dot[6]={2,4,6,6,4,2},dot5[5]={2,4,4,4,2};
 for(u32 k=0;k<n;k++){int x=cx-(int)(n-1)*7+(int)k*14;for(int i=0;i<(tight?5:6);i++){int w=tight?dot5[i]:dot[i];HFILL(x-w/2,y+(tight?0:1)+i,w,1,k==active?0xf2u:0xf6u);}}
}
/* ratchet_shared.h rt_velocity: flat = v; fade falls by depth % to the last hit; swell rises by depth % to the last hit */
static u32 hit_velocity(u32 v,u32 k,u32 n,u32 shape,u32 depth){
 if(!shape||n<2||!depth||k>=n)return v;u32 steps=n-1,pos=shape==1?k:steps-k;
 return (v*(100u*steps-depth*pos)+50u*steps)/(100u*steps);
}
static void ratchet(void *slot,void *paint,u32 word,u32 vel){
 if(!paint||(!B(paint,0)&&!B(paint,1))||!W(paint,4)||B(slot,0x30))return;u32 surface=W(paint,4);
 u32 r=locks_ratchet_get(word);if(!r)return;u32 n=(r&7u)+1u,d=(r>>8)&127u;if(n<2)return;if(d>100)d=100;
 void *l=(u8*)slot+0xa8;int lx=(int)W(l,4),ly=(int)W(l,8),lw=(int)W(l,12),lh=(int)W(l,16);if(lw<70||lw>320||lh<16||lh>48)return;
 HFILL(lx,ly,lw,lh,0xf1u);if(!vel||vel>127)vel=100;
 int x=lx+(lw-(int)n*9+3)/2;
 for(u32 k=0;k<n;k++){u32 h=(hit_velocity(vel,k,n,(r>>3)&3u,d)*20u+126u)/127u;if(!h)h=1;HFILL(x+(int)k*9,ly+3,6,h,0xf2u);}
}
/* the merged view's marks: Length dots (bars / steps), Lane ring (tap maps) */
static int paint(void *v,void *pt){
 /* exp37: the piano page's encoder names in the Drummer grey (#757C7B; its bar is not painted through
    playground_ui.c pg_bar_paint, which greys the other Seq / INSTR bars); values stay white */
 if(v&&B(MODEL,0x12c)==0x17&&!B(v,0x55f0+0x30)){static u32 forced;u32 now=W((void*)0x3001fe2cu,0),re=now-forced>500u;
  /* a label is made to render again at most twice a second (a native slot that keeps putting its colour back must not
     turn into a repaint every frame, DEVICE168 Repaint); otherwise it takes the grey at its next render. p171 exp3l2 (gestures 30/31/38e/58, emulator): +0x5c alone left the label unpainted until the bar's next repaint (white after footer Seq; grey at once only after nav2's Kit/Seq toggle relaid the root) - +0x64 paints it now */
  for(u32 k=0;k<8;k++){u8 *l=(u8*)v+0x55f0+0x38+k*0x468+0x3c8;if(!B(l,0x30)&&B(l,0x53)!=0xb6u){B(l,0x53)=0xb6u;if(re){B(l,0x5c)=1;B(l,0x64)=1;forced=now;}}}}
 if(!merged(v)||B(v,0x55f0+0x30))return 0;void *bar=(u8*)v+0x55f0;u32 k4=H(v,0x11bcc0+8);
 /* the native Auto tab paints nothing in its Targets area beyond the button and the names (encoders 3-6): Length and
    Quant (encoders 5/6) are painted again here, after the view, with the native label paint */
 if(B(v,0x125dac)==2&&pt&&(B(pt,0)||B(pt,1)))for(u32 i=4;i<6;i++){u8 *sl=(u8*)bar+0x38+i*0x468;
  NFN(0x08180900,void(*)(void*,void*))(sl+0xa8,pt);NFN(0x08180900,void(*)(void*,void*))(sl+0x3c8,pt);}
 for(u32 i=0;i<8;i++)marks((u8*)bar+0x38+i*0x468,pt,i==4&&(k4==BARS_KEY||k4==K_COUNT)?2u:i==7&&H(v,0x11bcc0+14)==LANE_KEY?0u:9u,(flags&1u)|0x100u);
 return 1;
}
/* One-shot Seq view (page 27, the step view's Sequence mode): the same row where it applies -
   Event - | Amount - | Follow (the native switch, kept: the Targets place is empty on Lane Off) | - | Length (native Step
   Count) | Quant (native Quant Size) | Slide - | Lane Off. Lane A-D opens the track's Auto view (page 17, nav action 1084)
   on that lane; Step Len moves to the burger. */
#define STEP_EVENT NFN(0x0815f3ac,int(*)(void*,void*))
#define STEP_HEADER NFN(0x0815dffc,void(*)(void*))
static int drum_seq(void *v){return v&&B(MODEL,0x12c)==0x27&&B(v,0x113e0)&&W(v,0x113e4);}
/* exp46 (space): the one-shot Seq row (page 27 step view) is built in the Drummer overlay (OVL_DRM): no other overlay
   runs on that page outside the Drummer view itself */
#pragma clang section text=".ovl.drm" rodata=".ovl.drm.ro"
#pragma clang attribute push (__attribute__((target("long-calls"))), apply_to=function)
static void cell27(void *v,u32 i,u32 key,int value,const char *title,const char *text){
 void *bar=(u8*)v+0xebf0/*@cell27*/,*sl=(u8*)bar+0x38+i*0x468;
 H(v,0x113ac+i*2)=(u16)key;W(v,0x113bc+i*4)=(u32)value;
 SET_TEXT(bar,i,0);SLOT_SET(sl,key,value,1);SLOT_TITLE(sl,title?title:"");B(sl,0x30)=0; /* never hidden: a hidden slot stays hidden on the other tabs */
 if(text)SET_TEXT(bar,i,text);
}
void drum_header_o(void *v){
 if(!drum_seq(v)||!registry()||H(v,0x113ac)!=K_QSIZE||H(v,0x113ac+6)!=K_COUNT||H(v,0x113ac+12)!=0x88u)return; /* the native row, once per build */
 u32 q=W(v,0x113bc),n=W(v,0x113bc+12),f=W(v,0x113bc+24);
 cell27(v,0,0,0,"Event",t_dash);cell27(v,1,0,0,0,0);   /* exp3u: empty, not "-" */
 cell27(v,2,0x88u,(int)f,"Follow",0);cell27(v,3,0,0,0,0);
 cell27(v,4,K_COUNT,(int)n,t_length,0);cell27(v,5,K_QSIZE,(int)q,t_quant,0);cell27(v,6,0,0,0,0);cell27(v,7,LANE_KEY,0,t_lane,0);
}
#pragma clang attribute pop
#pragma clang section text="" rodata=""
static void drum_header(void *v){if(drum_seq(v)&&ovl_use(OVL_DRM))drum_header_o(v);}
static int drum_event(void *v,void *e){
 /* exp31: footer Seq on page 27 (native id 4A = the 2x8 Sequence cells) opens the Seq view = the piano roll (page 17) */
 if(v&&H(e,0)==EV171(0x4au)&&B(MODEL,0x12c)==0x27){u16 n[8]={0x1083u};nav_event(n);return 1;}
 if(!drum_seq(v)||H(e,0)!=EV171(0xcf)||W(e,8)!=LANE_KEY)return 0;int x=(int)W(e,12);
 if(x>0){u16 n[8]={0x1083u};nav_event(n);}else STEP_HEADER(v);return 1; /* exp31: the lanes live in the Seq view (page 17) */
}
/* burger (F9, rebuilt with every header): cell 7 is "Step Len 1/16" (a tap: the next step length) on Lane Off and
   "Clear Lane" (native Clear Auto, which on the Auto tab clears only the shown lane) on Lane A-D */
static char steplen_label[24];
static const u8 steplens[8]={10,11,12,13,6,7,8,9}; /* 1/16 1/16T 1/32 1/32T 1/4 1/4T 1/8 1/8T */
static void menu(void *v,u8 *m){
 return; /* exp3s: op 16 (sk_menu) fills the sequencer burgers */
 if(drum_seq(v))return; /* exp33 (item 19): no Step Len entry (it is encoder 4 of the Seq view) */
 if(0){u32 r=REGISTRY;u8 *c=m+4+6*20;const char *const *names=r?(const char*const*)W((void*)(r+0x60*32),8):0;u32 h=W(v,0x113e4),i=0;GET(MODEL,&h,0x60,&i);
  const char *n=names&&i<15?names[i]:"",*p="Step Len ";u32 k=0;while(*p)steplen_label[k++]=*p++;while(*n&&k<23)steplen_label[k++]=*n++;steplen_label[k]=0;
  W(c,0)=0x1088u;W(c,4)=(u32)steplen_label;return;}
 if(!merged(v))return;u32 r=REGISTRY;u8 *c=m+4+6*20;
 if(B(v,0x125dac)==2){W(c,0)=0x102fu;W(c,4)=(u32)"Clear Lane";return;}
 if(piano_one_shot(v)){W(c,0)=ID_GROOVE;W(c,4)=(u32)"Save as Groove";return;} /* exp37 (plan C item 2): drum clip, Lane Off; replaces Clear Auto there (Clear Lane on Lane A-D stays) */
 return; /* exp33 (item 19): no Step Len entry on Lane Off */
 const char *const *names=r?(const char*const*)W((void*)(r+0x60*32),8):0;u32 i=W(v,0x11cd14);const char *n=names&&i<15?names[i]:"";
 const char *p="Step Len ";u32 k=0;while(*p)steplen_label[k++]=*p++;while(*n&&k<23)steplen_label[k++]=*n++;steplen_label[k]=0;
 W(c,0)=0x1088u;W(c,4)=(u32)steplen_label;
}
/* exp35 (plan item 1): the piano roll's keyboard lights the keys of the notes held on the pads, in the track
   colour, as the Perform piano does (same M7 publication: chord_keys_snapshot, written by the audio core's keyboard-pad
   press / release wrappers; roots + chord tones, not the arp's moving note). Back to normal on release. Grid notes are
   unchanged; sequenced notes and MIDI input do not go through this publication and do not light (keys only).
   The keyboard strip is painted by the native grid paint (1.6.8 08178F60..08179310, one row per visible pitch: key fill
   F2 - black[pc] at (x + 10, row y, +A28 - 10, row height), the note name "C3" in font 0 (row >= 24 px) or font 3
   (13..22 px) on C keys (every key while the grid folds to used rows, +5276; pitch then 08178AE4(row)), a line F3 at
   the row's lower edge). keys_row repeats exactly that for one row, lit or not. Redraw cost (exp34: the vertical scroll
   is sluggish): a change of the held set asks only a PARTIAL grid repaint (+4F1, the playhead path) and repaints only
   the rows whose state changed; a full repaint (scroll, zoom, edits) draws the lit rows over the native ones. */
#define KB_VIEW 0x081a1678u
#define KB_LINE NFN(0x08168e4e,void(*)(const int*,const int*,u32,u32))
#define KB_TEXT NFN(0x0816972c,void(*)(const char*,const int*,u32,u32,u32,u32))
#define KB_FOLD_PITCH NFN(0x08178ae4,u32(*)(void*,u32))
#define KB_CHILD NFN(0x08134d76,int(*)(void*,void*,u32,void*))
int chord_keys_snapshot(u32,u32*,u32*,u32*);u32 chord_keys_track(void);int m7x_keys(u32,u32*); /* m7x.c */
static u32 kb_grid,kb_shown[4],kb_lit[4],kb_first,kb_rows,kb_pub,kb_owner,kb_alias;
static const u8 kb_black[12]={0,1,0,1,0,0,1,0,1,0,1,0};
static int kb_ok(u8 *g){return W(g-0x38,0)==KB_VIEW&&!B(g,0x30)&&!B(g,0xa10);} /* the pitched piano roll (one-shot rows keep the native strip) */
static u32 kb_pitch(u8 *g,u32 k){return B(g,0x5276)?KB_FOLD_PITCH(g,k):W(g,0x4f4)+k;}
static int kb_on(const u32 *m,u32 p){return p<128&&(m[p>>5]>>(p&31u)&1u);}
/* the held notes of the piano view's track (a Multisample track publishes under an object inside the track, as on
   Perform, playground_ui.c keys_poll: accepted when it is a child or grandchild of the track; checked once per pair) */
static void kb_poll(u8 *g){
 u32 owner=W(g-0x38,0x11cd08),notes[4],held=0,root=0,pub=chord_keys_track();
 if(pub&&owner&&pub!=owner){
  if(pub!=kb_pub||owner!=kb_owner){u32 ok=0,c=0,gc=0,h=owner;
   for(u32 i=0;i<255&&!ok;i++){h=owner;c=0;if(!KB_CHILD(MODEL,&h,i,&c)||!c)break;if(c==pub)ok=1;
    for(u32 j=0;j<32&&!ok;j++){u32 hc=c;gc=0;if(!KB_CHILD(MODEL,&hc,j,&gc)||!gc)break;if(gc==pub)ok=1;}}
   kb_pub=pub;kb_owner=owner;kb_alias=ok;}
  if(kb_alias)owner=pub;}
 u32 track=W(g-0x38,0x11cd08),m7[4]={0,0,0,0};
 if(!owner||!chord_keys_snapshot(owner,notes,&held,&root))return; /* being written: keep the last one */
 if(!m7x_keys(track,m7))return; /* exp36 Part B: + the keys sounding on a synth track (sequencer, MIDI, pads; M7 extension) */
 for(u32 i=0;i<4;i++)kb_lit[i]=(held?notes[i]:0u)|m7[i];
}
static void keys_row(u8 *g,u32 k,u32 lit,u32 surface){
 int x=(int)W(g,4)+10,y=(int)W(g,0x4fc+4*k),h=(int)W(g,0x4fc+4*(k+1))-y,w=(int)W(g,0xa28)-10;if(h<=0||w<=0)return;
 u32 p=kb_pitch(g,k),pc=p%12u,col=lit?B(g,0x5274):0xf2u-kb_black[pc];
 int r[4]={x,y,w,h};FILL(r,col,surface);
 if((pc==0||B(g,0x5276))&&h>12&&h!=23){char t[12];NFN(0x081890fa,int(*)(char*,u32,const char*,...))(t,12,"%s%d",(const char*[]){"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"}[pc],(int)(p/12u)-1);
  int big=h>=24,a[4]={x+3,y+(h-(big?20:15))/2,40,20};KB_TEXT(t,a,0xf3u-kb_black[pc],surface,big?0u:3u,1u);}
 int p0[2]={x,y},p1[2]={x+w,y};KB_LINE(p0,p1,0xf3u,surface);
}
static void keys_tick(u8 *g){
 if(!kb_ok(g))return;kb_poll(g);u32 any=0,diff=0;
 for(u32 i=0;i<4;i++){any|=kb_lit[i]|kb_shown[i];diff|=kb_lit[i]^kb_shown[i];}
 if((u32)g!=kb_grid||kb_first!=W(g,0x4f4)||kb_rows!=W(g,0x44))diff=any; /* another grid / scrolled without our paint yet */
 if(diff)B(g,0x4f1)=1; /* a partial repaint only (the native playhead path): keys_paint repaints the changed rows */
}
static void keys_paint(u8 *g,void *ctx){
 if(!kb_ok(g)||!ctx)return;u32 full=B(ctx,0),surface=W(ctx,4);if(!surface||(!full&&!B(ctx,1)))return;
 u32 rows=W(g,0x44);if(rows>64)return;
 if(full||(u32)g!=kb_grid||kb_first!=W(g,0x4f4)||kb_rows!=rows){
  kb_grid=(u32)g;kb_first=W(g,0x4f4);kb_rows=rows;for(u32 i=0;i<4;i++)kb_shown[i]=0;
  if(!full){for(u32 k=0;k<rows;k++)keys_row(g,k,kb_on(kb_lit,kb_pitch(g,k)),surface);for(u32 i=0;i<4;i++)kb_shown[i]=kb_lit[i];return;}}
 for(u32 k=0;k<rows;k++){u32 p=kb_pitch(g,k),now=kb_on(kb_lit,p);if(now!=(u32)kb_on(kb_shown,p))keys_row(g,k,now,surface);}
 for(u32 i=0;i<4;i++)kb_shown[i]=kb_lit[i];
}
/* exp3s (9 Dec): the sequencer burgers, one table per view, filled here (resident seq_nav_menus asks op 16):
   Steps = Double, Halve, Copy, Paste, Duplicate, Clear, Select All / Deselect, Delete, Undo; Seq = two pages, "Notes" (the
   same + "Auto >") and "Auto" (Clear Lane, Clear All Auto, Copy Lane, Paste Lane, Undo, "< Notes"), opened on Auto with a
   lane shown; one-shot Seq: Save as Groove in Halve's place; Chord = Seq + View; Euclid = Clear, Undo. Ids: stock 1.7.1
   (Double 1046, Halve 1047, Copy 1032, Paste 1034, Undo 1036, Clear Auto / Clear Lane 1031 - written as sums: this file's
   constant map turns one stock token into another), ours 1086 Clear, 1065 Select All, 1085 Deselect, 108F Delete, 10B0.. */
#define S_DOUBLE (0x1000u+0x46u)
#define S_HALVE (0x1000u+0x47u)
#define S_COPY (0x1000u+0x32u)
#define S_PASTE (0x1000u+0x34u)
#define S_UNDO (0x1000u+0x36u)
#define S_CLRAUTO (0x1000u+0x31u)
#define ID_DUP 0x10b0u
#define ID_PG_AUTO 0x10b1u
#define ID_PG_NOTES 0x10b2u
#define ID_CLR_ALL 0x10b3u
#define ID_LCOPY 0x10b4u
#define ID_LPASTE 0x10b5u
void *piano_current_view(void);void *step_current_view(void);int seq_eu_mode(void*);int chord_view_visible(void);int mst_ui(u32,u32,u32);
#define ROOT171 ((u8*)0x300366e8u)
#define POPUP W(ROOT171,0xfdcu+0x18u)
#define SELECT_DOWN (B(ROOT171,0x564u+5u*0xd0u+0xb0u)||B(ROOT171,0xa44u+5u*0xd0u+0xb0u))
#define MENU_OPEN NFN(0x08182234,void(*)(void*,void*,u32))   /* 1.7.1 0818DCEC (root, header record: +1C8 = menu index, 1 = open) */
#define SNAPSHOT_ NFN(0x08134d38,void(*)(void*,u32*))
#define SELECT_SLOT_ NFN(0x08138168,void(*)(void*,u32*,u32,u32))
#define CHILD_ NFN(0x08134d76,int(*)(void*,void*,u32,void*))
#define KIND_ NFN(0x08135490,u32(*)(void*,void*))
#define POST_ NFN(0x08141ea4,int(*)(void*,void*))
#define NAV_ NFN(0x08143d44,void(*)(void*,u32,u32,u32,u32))
#define LANE_RD_ NFN(0x081336fa,u32(*)(void*,u32*,u32,u32))
#define LANE_WR_ NFN(0x08138798,void(*)(void*,u32*,u32,u32,u32,u32))
u32 *stp_scratch(u32 k);u32 notes_commit(u32 seq,void *nl,u32 *add,u32 na,void *tmp,void *tmp2,u32 del,u32 fresh);
static u8 pg_over=0xffu,pg_reopen,pg_mi=0xffu;u8 sh_used,sh_pend;   /* sh_*: nav2.c seq_shift_key */
static u8 *pg_m;static u32 sk_sig,sk_k0,sk_t;
int sqb_o(u32,u32,u32,u32);
#pragma clang section text=".ovl.msd" rodata=".ovl.msd.ro"   /* exp3s: in the Multisample dashboard's overlay (only page 8 uses it; room) */
#pragma clang attribute push (__attribute__((target("long-calls"))), apply_to=function)
enum {SK_NONE,SK_STEPS,SK_SEQ,SK_CHORD,SK_EUCLID};
static u32 sk_kind(u32 page,void **pv){
 if(page==0x27){void *v=step_current_view();*pv=v;return !v?SK_NONE:seq_eu_mode(v)?SK_EUCLID:SK_STEPS;}
 if(page!=0x17)return SK_NONE;void *v=piano_current_view();
 if(!v){u32 r=W(ROOT171,0x2c);if(r&&W((void*)r,0)==0x081a1678u)v=(void*)r;}   /* a one-shot maintainer: the page's piano view */
 *pv=v;if(!v)return SK_NONE;if(chord_view_visible())return SK_CHORD;if(piano_custom_view())return SK_EUCLID;
 return !piano_one_shot(v)&&!B(v,0x125dac)?SK_STEPS:SK_SEQ;
}
static void sk_cells(u8 *m,const u32 *k,const char *const *n,u32 c){for(u32 i=0;i<c;i++){u8 *x=m+4+i*20;W(x,0)=k[i];W(x,4)=(u32)n[i];W(x,8)=0;W(x,12)=0;W(x,16)=1;}B(m,0xcc)=(u8)c;}
static int sk_menu(u8 *m,u32 page,u32 any){
 if(page>>8){pg_m=m;pg_mi=(u8)(page>>8);page&=0xffu;}
 void *v=0;u32 k=sk_kind(page,&v);if(k==SK_NONE)return 0;
 static const u32 ek[2]={0x1086u,S_UNDO};static const char *const en[2]={"Clear","Undo"};
 if(k==SK_EUCLID){sk_cells(m,ek,en,2);return 1;}
 int auto_pg=0;if(k==SK_SEQ||k==SK_CHORD){auto_pg=pg_over!=0xffu?pg_over:(k==SK_SEQ&&B(v,0x125dac)==2);}
 /* exp3s (9 Dec): at most 9 cells per popup. Page "Notes": Double, Duplicate, Copy, Paste, Clear, Select All /
    Deselect, Delete, Undo, "More >"; page "More": Halve + the lane items (Seq; one-shot also Save as Groove) or Halve +
    View (Chord), Undo, "< Notes". Steps has no lanes: one page with Halve in it. */
 if(auto_pg){
  if(k==SK_CHORD){u32 ck[4]={S_HALVE,0x1052u,S_UNDO,ID_PG_NOTES};const char *cn[4]={"Halve Seq",mst_ui(33,0,0)?"View: Piano roll":"View: Chords","Undo","< Notes"};
   sk_cells(m,ck,cn,4);return 1;}
  static const u32 ak[8]={S_HALVE,S_CLRAUTO,ID_CLR_ALL,ID_LCOPY,ID_LPASTE,S_UNDO,ID_PG_NOTES,ID_GROOVE};
  static const char *const an[8]={"Halve Seq","Clear Lane","Clear All Auto","Copy Lane","Paste Lane","Undo","< Notes","Save as Groove"};
  sk_cells(m,ak,an,piano_one_shot(v)?8u:7u);return 1;}
 if(k==SK_STEPS){
  static const u32 sk[9]={S_DOUBLE,S_HALVE,S_COPY,S_PASTE,ID_DUP,0x1086u,0x1065u,0x108fu,S_UNDO};
  static const char *const sn[9]={"Double Seq","Halve Seq","Copy Seq","Paste Seq","Duplicate","Clear","Select All","Delete","Undo"};
  sk_cells(m,sk,sn,9);if(any){W(m,4+6*20)=0x1085u;W(m,8+6*20)=(u32)"Deselect";}return 1;}
 static const u32 nk[9]={S_DOUBLE,ID_DUP,S_COPY,S_PASTE,0x1086u,0x1065u,0x108fu,S_UNDO,ID_PG_AUTO};
 static const char *const nn[9]={"Double Seq","Duplicate","Copy Seq","Paste Seq","Clear","Select All","Delete","Undo","More >"};
 sk_cells(m,nk,nn,9);if(any){W(m,4+5*20)=0x1085u;W(m,8+5*20)=(u32)"Deselect";}
 return 1;
}
/* the clip shown: seq, owner, row */
static u32 sk_clip(u32 page,void *v,u32 *owner){
 if(page==0x27){*owner=W(v,0x113e4+4u);return W(v,0x113e4);}
 *owner=W(v,0x11cd08);return W(v,0x11cd00);
}
static u32 sk_row(u32 seq){u32 s=seq,r=99;GET(MODEL,&s,0x73,&r);return r;}
static u32 sk_seq_at(u32 owner,u32 row){for(u32 i=0;i<256;i++){u32 hh=owner,c=0;if(!CHILD_(MODEL,&hh,i,&c)||!c)break;u32 cc=c;if(KIND_(MODEL,&cc)!=0x18u)continue;if(sk_row(c)==row)return c;}return 0;}
static u32 sk_steps(u32 seq){u32 s=seq,n=16;GET(MODEL,&s,0x62,&n);return n<1?16u:n>256u?256u:n;}
static void *sk_notes(u32 seq){void *root=(void*)W(MODEL,0),*node=0;return seq&&root&&N_NODE(root,seq,&node)&&node?(u8*)node+12:0;}
static u32 sk_add[256*6],lbuf[256],lbuf_n;
/* Duplicate to new clip: notes (new ids), length, step length and lanes A-D into the next free row after this one, which
   the native slot call selects (and makes) as a Launch tap does; the view stays */
static int sk_dup2(u32 page,void *v,u32 owner,u32 src);
static int sk_dup(u32 page,void *v){u32 owner=0,src=sk_clip(page,v,&owner);return sk_dup2(page,v,owner,src);}
/* exp3u (9 Dec): Launch burger "Duplicate Seq" = the clip at the Launch cursor (playground_ui.c launch_cur_t/_r) */
void **playground_existing_slot(void);
static int sk_dup_launch(void){
 void **sl=playground_existing_slot();u8 *pg=sl?(u8*)*sl:0;if(!pg||W(pg,0)!=0x31475042u)return 1;
 u32 t=W(pg,0x5e8u-4u),row=W(pg,0x5e8u),h=0;if(t>7u||row>15u)return 1;
 if(!NFN(0x08134dbc,int(*)(void*,u32,u32*))(MODEL,t,&h)||!h)return 1;u32 src=sk_seq_at(h,row);if(!src)return 1;
 sk_dup2(0x1e,0,h,src);NAV_(MODEL,0x1e,0,0,0);   /* our cell does not close the popup natively: the page entry again rebuilds the view (popup shut) */
 u32 q=W(MODEL,0x144);if(q&&q!=src){u32 r=sk_row(q);if(r<8u)W(pg,0x5e8u)=r;}   /* the cursor moves to the copy (rows 1-8 shown) */
 return 1;
}
static int sk_dup2(u32 page,void *v,u32 owner,u32 src){
 if(!src||!owner)return 0;u32 row=sk_row(src);if(row>15)return 0;
 u32 r=16;for(u32 k=1;k<16&&r==16;k++){u32 q=(row+k)&15u;if(!sk_seq_at(owner,q))r=q;}
 if(r==16)return 1;   /* no free row: nothing happens (a visible hint: open, see STATUS) */
 u32 tab=page==0x17?B(v,0x125dac):0;u32 o=owner;SELECT_SLOT_(MODEL,&o,r,1);u32 dst=sk_seq_at(owner,r);
 if(B(MODEL,0x12c)!=page)NAV_(MODEL,page,0,0,0);
 if(!dst)return 1;
 u32 steps=sk_steps(src),sl=0;{u32 s=src;GET(MODEL,&s,0x61,&sl);}
 {u32 e[5]={EV171(0xd7u),dst,0x62,steps,0};POST_(MODEL,e);}if(sl){u32 e[5]={EV171(0xd7u),dst,0x61,sl,0};POST_(MODEL,e);}
 void *ns=sk_notes(src),*nd=sk_notes(dst);u32 *t0=stp_scratch(0),*t1=stp_scratch(1);
 if(ns&&nd&&t0&&t1){u32 cnt=W(ns,0x3000),e[6],na=0;if(cnt>256)cnt=256;
  for(u32 i=0;i<cnt;i++){if(!N_READ(ns,i,e))continue;for(u32 k=0;k<6;k++)sk_add[na*6+k]=e[k];sk_add[na*6+3]=0;na++;}
  if(na){u32 d=dst;SNAPSHOT_(MODEL,&d);notes_commit(dst,nd,sk_add,na,t0,t1,0,na);}}
 for(u32 l=0;l<4;l++)for(u32 s=0;s<steps;s++){u32 a=src,x=LANE_RD_(MODEL,&a,l,s);if(x){u32 d=dst;LANE_WR_(MODEL,&d,l,s,x,1);}}
 if(page==0x17&&tab==1){void *pv=piano_current_view();if(pv&&B(pv,0x125dac)!=1){u32 a[5];a[0]=EV171(0x4a);a[1]=a[2]=a[3]=a[4]=0;PIANO_EVENT(pv,a);}}
 return 1;
}
static u32 sk_lane(void *v){return B(v,0x125dac)==2&&H(v,0x11bcc0+14)==K_LANE?W(v,0x11bcd0+28):0xffu;}
static void sk_reopen(void){
 u32 page=B(MODEL,0x12c);if(page!=0x17)return;
 if(!pg_m||pg_mi>19)return;
 void *v=0;u32 any=0;sk_kind(page,&v);if(v)any=(int)W((u8*)v+0x38,0x1254)>0;
 sk_menu(pg_m,page,any);
 H(ROOT171,0xfe0u+0x18u)=0xffffu;static u8 hdr[0x1d0];H(hdr,0x1c0u+8u)=(u16)pg_mi;MENU_OPEN(ROOT171,hdr,1);
}
static int sk_action(u32 code,u32 page){
 if(code==0x10b6u)return sk_dup_launch();
 void *v=0;u32 k=sk_kind(page,&v);if(k==SK_NONE)return 0;
 if(code==ID_DUP)return sk_dup(page,v);
 if(code==ID_PG_AUTO||code==ID_PG_NOTES){pg_over=code==ID_PG_AUTO;sk_t=0;sk_reopen();return 1;}   /* the popup stays open after a cell of ours (natively a view refresh closes it): new cells bound and shown at once */
 if(page!=0x17)return 1;u32 seq=W(v,0x11cd00);if(!seq)return 1;u32 n=sk_steps(seq),l=sk_lane(v);
 if(code==ID_CLR_ALL){u32 d=seq;SNAPSHOT_(MODEL,&d);for(u32 a=0;a<4;a++)for(u32 s=0;s<n;s++){u32 q=seq;if(LANE_RD_(MODEL,&q,a,s)){q=seq;LANE_WR_(MODEL,&q,a,s,0,1);}}PIANO_HEADER(v);return 1;}
 if(l>3)return 1;   /* Copy / Paste Lane: a lane shown */
 if(code==ID_LCOPY){for(u32 s=0;s<n;s++){u32 q=seq;lbuf[s]=LANE_RD_(MODEL,&q,l,s);}lbuf_n=n;return 1;}
 if(code==ID_LPASTE&&lbuf_n){u32 d=seq;SNAPSHOT_(MODEL,&d);for(u32 s=0;s<n;s++){u32 q=seq,x=lbuf[s%lbuf_n];if(x)LANE_WR_(MODEL,&q,l,s,x,1);}   /* only the copied points (a written 0 makes a point: emulator) */PIANO_HEADER(v);return 1;}
 return 1;
}
/* the page switch reopens the burger: once the popup has closed after the tap, the cells are rewritten (op 16 through the
   resident tick) and the native open (as the burger tap: bind the menu index, show) runs. A closed popup ends the override. */
/* Shift < / > (9 Dec): Select held (the footer cell, pressed flag of the root's action widget 5) + Left / Right turns
   the whole clip by one step (wraps): every note moves with what it carries (velocity, length, locks, condition, ratchet:
   the note record); automation lanes stay. One native Undo snapshot. Steps / Seq / Chord, melodic and one-shot. */
static int sk_shift(u32 index){
 u32 page=B(MODEL,0x12c);void *v=0;u32 k=sk_kind(page,&v);if(k!=SK_STEPS&&k!=SK_SEQ&&k!=SK_CHORD)return 0;
 u32 owner=0,seq=sk_clip(page,v,&owner);void *nl=sk_notes(seq);u32 *t0=stp_scratch(0),*t1=stp_scratch(1);if(!nl||!t0||!t1)return 1;
 u32 L=sk_steps(seq)*960u,cnt=W(nl,0x3000),e[6],na=0;if(cnt>256)cnt=256;
 for(u32 i=0;i<cnt;i++){if(!N_READ(nl,i,e)||B(e,0)!=1)continue;for(u32 j=0;j<6;j++)sk_add[na*6+j]=e[j];
  u32 t=e[1]%L;sk_add[na*6+1]=index==9?(t+960u)%L:(t+L-960u)%L;na++;}
 if(!na)return 1;{u32 d=seq;SNAPSHOT_(MODEL,&d);}notes_commit(seq,nl,sk_add,na,t0,t1,0,0);
 if(page==0x17){PIANO_HEADER(v);B((u8*)v+0x38,0x4f0)=1;}else STEP_HEADER(v);
 return 1;
}
/* exp3s (hardware exp3q, bench test red: melodic Steps, Note encoder: the header showed D3, the step kept C3): on the Steps
   view (piano tab 0 under msteps) the native Note cell does not reach the notes; the turn moves every selected note by the
   difference between the new value (the slot holds pitch - 1) and the first selected note, one Undo snapshot */
static int sk_note(void *v,u8 *ev){
 if(B(MODEL,0x12c)!=0x17||H(ev,0)!=EV171(0xcf)||piano_one_shot(v)||piano_custom_view()||chord_view_visible())return 0;void *g=(u8*)v+0x38;u32 n=W(g,0x1254);if(!n||n>64u)return 0;u32 ids[64];for(u32 i=0;i<n;i++){ids[i]=0;SEL_GET(g,i,&ids[i]);}
 u32 seq=W(v,0x11cd00);void *nl=sk_notes(seq);u32 *t0=stp_scratch(0),*t1=stp_scratch(1);if(!nl||!t0||!t1)return 0;
 u32 cnt=W(nl,0x3000),e[6],na=0;int d=0x7fff;if(cnt>256)cnt=256;
 for(u32 i=0;i<cnt;i++){if(!N_READ(nl,i,e)||B(e,0)!=1)continue;u32 j=0;while(j<n&&ids[j]!=e[3])j++;if(j==n)continue;
  if(d==0x7fff)d=(int)(W(ev,12)+1u)-(int)(e[4]&127u);int p=(int)(e[4]&127u)+d;if(p<0)p=0;if(p>127)p=127;
  for(u32 k=0;k<6;k++)sk_add[na*6+k]=e[k];sk_add[na*6+4]=(e[4]&~127u)|(u32)p;na++;}
 if(!na)return 0;if(d){u32 q=seq;SNAPSHOT_(MODEL,&q);notes_commit(seq,nl,sk_add,na,t0,t1,0,0);}B(g,0x4f0)=1;return 1;
}
__attribute__((used,noinline)) int sqb_o(u32 op,u32 a,u32 b,u32 c){
 if(op==18){if(!sh_used||SELECT_DOWN)return 0;sh_used=0;return 1;}   /* the Select release after a Shift is no Select tap */
 if(op==16)return sk_menu((u8*)a,b,c);if(op==17)return sk_action(a,b);if(op==21)return sk_note((void*)a,(u8*)b);
 if(op==19){if(sh_pend){u32 d=sh_pend;sh_pend=0;sk_shift(d==2?9u:0u);}if(a){sk_t=0;if(pg_reopen){pg_reopen=0;sk_reopen();}else pg_over=0xffu;}}
 return 0;}
#pragma clang attribute pop
#pragma clang section text="" rodata=""
/* resident: the cell tables are rewritten only when what decides them changed (the overlay swap is not free) */
static int sk_menu_r(u8 *m,u32 pm,u32 any){   /* at most every 200 ms (5 overlay swaps a second on the sequencer pages) */
 void *pp=(void*)POPUP;if(pp&&!B(pp,0x30))return 1;   /* never while the popup is open: it reads the cells on release */
 u32 now=W((void*)0x3001fe2cu,0);if(pm==sk_sig&&W(m,4)==sk_k0&&now-sk_t<200u)return 1;
 if(!ovl_use(OVL_MSD)||!sqb_o(16,(u32)m,pm,any))return 0;sk_sig=pm;sk_t=now;sk_k0=W(m,4);return 1;
}
void sk_tick_r(void){void *p=(void*)POPUP;u32 closed=p&&B(p,0x30);
 if(sh_pend||(closed&&(pg_reopen||pg_over!=0xffu)))if(ovl_use(OVL_MSD))sqb_o(19,closed,0,0);}
/* hook 7: 0 merged(v), 1 header(v), 2 event(v, e), 3 is `b` the Length slot of the merged view v, 4 Length tap (v),
   5 paint(v, ctx), 6 marks(slot, ctx, n, active), 7 ratchet picture(slot, ctx, word, velocity), 8 burger(v, menu),
   9 burger Step Len tap(v), 10 one-shot Seq view header(v), 11 its event(v, e), 12 Lane Off Event turn, 13 Seq Len
   descriptor, 14 / 15 (exp35) piano grid tick(grid) / paint(grid, ctx): lit keys */
int berlin_ui(u32,u32,u32,u32,u32) __attribute__((weak)); /* Berlin view (berlin_view.c, build_ext.py --berlin): ops >= 20 and, while it is shown, 0 / 1 / 2 / 5 / 8 */
int ui30(u32 op,u32 a,u32 b,u32 c,u32 d){
 {int arr_lights(u8*);if(op==24&&arr_lights((u8*)a))return 1;}   /* exp48: the Arrange view's drum block pad mutes on the pads */
int euc_ui(u32,u32,u32,u32,u32);if(op==31||op==32)return euc_ui(op,a,b,c,d);   /* exp43: the melodic Euclid rows (eucview.c) */
int mst_ui(u32,u32,u32);if(op==14||(op-27u<3u)||op==33){int r=mst_ui(op,a,b);if(r||op==33)return r;}   /* exp44: the melodic Steps cells (msteps.c) */
 if(op>=20&&!berlin_ui)return 0;
 if(berlin_ui){int r=berlin_ui(op,a,b,c,d);if(r||op>=20)return r;}
 void *v=(void*)a;
 /* exp37: the resident burger callers pass piano_current_view(), which is 0 for a one-shot (drum) owner; the page-17 view
    is then the root header's view (300366E8 +2C) when it is a piano view (vtable 081A1678) */
 if(!v&&(op==3||op==4||op==8||op==9)&&B(MODEL,0x12c)==0x17){u32 r=W((void*)0x300366e8u,0x2c);if(r&&W((void*)r,0)==0x081a1678u)v=(void*)r;}
 switch(op){
 case 0:return merged(v);
 case 1:header(v);return 1;
 case 2:if(v&&W((void*)b,8)==0x183u&&!B(v,0x125dac)&&ovl_use(OVL_MSD)&&sqb_o(21,(u32)v,b,0))return 1;   /* exp3s: Steps Note */
  return event(v,(void*)b);
 case 3:return merged(v)&&!B((void*)b,0x30)&&b==(u32)v+0x55f0+0x38+4*0x468&&   /* p171 s17 (hardware exp3j: Seq Len tap did nothing on a one-shot clip): v, not a - for a one-shot owner a is 0 and v the page's view */
  (H((void*)b,0x9c)==BARS_KEY||H((void*)b,0x9c)==K_COUNT);
 case 4:if(!merged(v))return 0;flags^=1u;PIANO_HEADER(v);return 1;
 case 5:return paint(v,(void*)b);
 case 6:{int macro_overlay(void);if(!macro_overlay())marks(v,(void*)b,c,d);}return 1;   /* exp45: no tap marks under the macro row */
 case 7:ratchet(v,(void*)b,c,d);return 1;
 case 8:return 0;   /* exp3s: the sequencer burgers are op 16 (sk_menu); 1 here = the Stepper (berlin_ui) took it */
 case 10:drum_header(v);return 1;
 case 11:return drum_event(v,(void*)b);
 case 14:sk_tick_r();{void *pv=(u8*)a-0x38;if(W(pv,0)==0x081a1678u&&merged(pv)&&B(pv,0x125dac)==1&&ovl_use(OVL_EUC))nr_tick_o((u8*)a);}if(hdr_retry){hdr_retry=0;void *pv=(u8*)a-0x38;if(W(pv,0)==0x081a1678u&&hdr_need(pv))PIANO_HEADER(pv);}keys_tick((u8*)a);return 1; /* exp35: piano grid tick (lanes_ui.c lane_tick) */
 case 15:keys_paint((u8*)a,(void*)b);return 1;
 case 16:return sk_menu_r((u8*)a,b,c);
 case 17:return ovl_use(OVL_MSD)&&sqb_o(17,a,b,0);
 case 18:return sh_used&&ovl_use(OVL_MSD)&&sqb_o(18,0,0,0);
 case 19:sk_tick_r();return 1; /* exp35: piano grid paint, after the native one (lane_paint) */
 case 13:{const u32 *t=len_table(v);len_desc[2]=(u32)merged(v);return (int)t;}
 case 12:if(nr_want)return 0;{ /* exp3p: with the note row shown encoder 1 is Note (melodic_lock_ui.c: the slot's own increment) */
 /* exp33 (item 15: "overly sensitive"): the Lane Off Event encoder moves one note per native list unit
    (12800 after the native acceleration, as a native list cell), then the row shows the note's place */
  static int acc;if((acc>0&&(int)b<0)||(acc<0&&(int)b>0))acc=0;acc+=(int)b;int n=acc/6000;if(n>1||n<-1){n=n>0?1:-1;acc=0;}else acc-=n*6000; /* exp46 (severe input lag): 6000 units per note (a list cell as the Stepper's), a turn back starts fresh */ /* as Lane / Quant (perf_ui.c octave_delta): at most one per turn record */
  /* exp47 (the playhead stands still, then jumps; the arrows are smooth): the arrows' path only - piano_note_step
     already rebuilds the view, the extra PIANO_HEADER per step froze the UI */
  for(;n>0;n--)piano_note_step(v,1);for(;n<0;n++)piano_note_step(v,-1);return 1;}
 }
 return 0;
}

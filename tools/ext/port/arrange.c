/* exp48 (2/3 Dec 2026; design note Bento_Song_Arrange_Design_2026-12-02.md, online demo song46.js): the Song
 * page's Arrange view. Tracks are lanes, clips are blocks on a bar ruler; one arrangement per project.
 *   - SONG opens the Song page on Arrange; the footer tabs Arrange | Scenes (or SONG again) switch to the native page.
 *   - Encoders: 1 Bar (cursor) | 2 Clip (turn below the first clip = delete the block) | 3 Length | 4 Gain (stored, not
 *     played: the track Level is the Mixer's own value, a separate gain needs the audio core) | 5 Position (where PLAY
 *     starts) | 6 Zoom | 7 Loop On/Off (tap the cell: Loop Len 1..32 bars) | 8 Arrange Off / Play / Rec.
 *   - Touch: tap a lane = cursor; tap the cursor bar again on an empty bar = the track's clip, 4 bars (as the last block
 *     of that track had it). Tap the ruler = loop start there. Hold a block (0.5 s) = its menu: Split at Cursor, Make
 *     Unique, Duplicate, Delete, Clear All. Drum blocks: 16 small squares = the pads (filled plays, hollow muted), a tap
 *     toggles; with the cursor in a drum block the pads show and toggle them too.
 *   - Arrows: Left / Right = the loop (and the cursor) by the loop length; Up / Down = lanes.
 *   - Play + transport running: per bar, the clips of the next bar are launched (native launch, quantised by the audio core
 *     to the bar) and tracks without a block are stopped; drum blocks mute their pads at the bar (exp49c: in the audio
 *     core, m7.bin filters.c mute - no pad parameter is changed).
 *   - Rec + transport running: every bar, what plays (each track's playing clip, or none) is written into the arrangement.
 *   - Saved with the project: track params bento_arn (count), bento_arNNa / bento_arNNb (block words), bento_arg (view).
 * Resident (no firmware change): drummer_view.c hands op 1 (every frame), op 4 (M7 hardware records), op 18 (an encoder
 * bar painted, playground_ui.c pg_bar_paint), ops 6 / 7 / 11 (track save / load / adopt); seqview.c ui30 op 24 (pad
 * lights). The Song page's native scene columns and header cells are hidden while Arrange shows; the extension paints the
 * page inside the header strip's paint (full repaint on change). Drawing, input and the scheduler live in the overlay
 * OVL_ARR (UI thread); save / load are resident (file thread); the arrangement itself in SDRAM (.bss).
 * GPL-3.0-or-later. */
#include "ext_api.h"
#include "ovl.h"
#define W(p,o) (*(volatile u32*)((u8*)(p)+(o)))
#define H(p,o) (*(volatile u16*)((u8*)(p)+(o)))
#define B(p,o) (*(volatile u8*)((u8*)(p)+(o)))
#define MODEL ((void*)0x30025300u)
#define ROOT ((void*)0x300366e8u)
#define NOW W((void*)0x3001fe2cu,0)
#define PAGE B(MODEL,0x12c)
#define PADS ((u8*)MODEL+0x19d0u)
#define SONG_PAGE 0x21u
#define SONG_COL_VT 0x081b5da8u   /* 1.6.8 (playground_ui.c names the 1.6.1 address 081B2EC8, translated there; the extension is not) */
#define SHM W((void*)0x3000f65cu,0)
#define FILL NFN(0x08168d62,void(*)(void*,u32,void*))
#define COLOUR NFN(0x08142a04,u32(*)(u32))
#define PAD_BRIGHT NFN(0x08142a38,u32(*)(u32))
#define PAD_DIM NFN(0x08142a98,u32(*)(u32))
#define PAD_FLUSH NFN(0x08125b5c,void(*)(void*))
#define TRACK NFN(0x08134dbc,int(*)(void*,u32,u32*))
#define GETP NFN(0x08134a70,int(*)(void*,void*,u32,void*))
#define GETS NFN(0x08134d6a,int(*)(void*,void*,u32,char*))
#define CHILD NFN(0x08134d76,int(*)(void*,void*,u32,void*))
#define KIND NFN(0x08135490,u32(*)(void*,void*))
#define POST NFN(0x08141ea4,int(*)(void*,void*))
#define LAUNCH NFN(0x08137ec0,void(*)(void*,u32*,u32,u32,u32))
#define STOP NFN(0x0810b898,void(*)(u32,u32,u32,u32))
#define PLAYST NFN(0x081336b0,int(*)(void*,u32,int*,int*))
#define SLOT_MAKE NFN(0x08138168,void(*)(void*,u32*,u32,u32))
#define NAV NFN(0x08143d44,void(*)(void*,u32,u32,u32,u32))
#define N_READ NFN(0x0810d590,int(*)(void*,u32,void*))
#define N_NODE NFN(0x0812eedc,int(*)(void*,u32,void*))
#define SNAPSHOT NFN(0x08134d38,void(*)(void*,u32*))
#define LANE_RD NFN(0x081336fa,u32(*)(void*,u32*,u32,u32))
#define LANE_WR NFN(0x08138798,void(*)(void*,u32*,u32,u32,u32,u32))
#define L_CTOR NFN(0x08180940,void(*)(void*))
#define L_FONT NFN(0x08180990,void(*)(void*,u32))
#define L_TEXT NFN(0x081809de,void(*)(void*,const char*))
#define L_PAINT NFN(0x081805c8,void(*)(void*,void*,void*))
#define X_ATTR NFN(0x08109fac,void*(*)(void*,const char*))
#define X_SET NFN(0x0810985e,void(*)(void*,u32))
#define X_CHILD NFN(0x08109538,void*(*)(void*,const char*))
#define X_FIND NFN(0x08109f34,void*(*)(void*,const char*))
#define X_GET NFN(0x08109836,int(*)(void*,void*))
u32 ui_key(u32);
#include "clip_claim.h"
u32 *stp_scratch(u32 k);
#define BG 0xf1u
#define TEXT 0xf2u
#define MUTED 0xb6u
#define FAINT 0x62u
#define RULE 0x32u
#define RED 0xf4u
#define RAISED 0x22u
#define DETENT 12800
#define NB 128          /* blocks */
#define MAXBAR 256
#define TOP 62          /* below the header strip */
#define RULER 30
#define LANE 42
#define NAMEW 190
#define GRIDX 196   /* exp49b: the names column as wide as the Stepper's parameter column (grid X0 196) */
#define GRIDW 1084
#define HOLD_MS 500u
#define TPL ((u8*)MODEL+0x4338u)   /* the header description the native footer is applied from (1.6.1 model+3A00, native_ids.py) */
#define REC(i) (TPL+0x8cu+(u32)(i)*48u)   /* six 48-byte records: label, +20 empty, +21 active, +22 tab group, +2C id */
#define ROOT_LAYOUT 0x1194u   /* root header layout flag: visibility is applied only while it is armed (docs/DISPLAY.md) */
#define SELECT NFN(0x0816c62e,void(*)(void*,u32))   /* the button's selected state (header_actions.c stale_buttons, 1.6.8) */
#define ID_ARR 0x10c0u   /* 10C0..10C3: Arranger, Scenes, Arranger On, Rec (ids no native handler knows) */
#define CHANGED() (B(MODEL,0x14d)=1u)   /* the project changed flag (emulator: MODEL+14D 0 -> 1 is what lets Save write the project) */
typedef signed char s8;
typedef struct {u32 h;u16 start,mute;u8 len,row,track;s8 gain;} Blk;   /* h = the track (UI handle); track = its index (info) */
typedef struct {u32 handle,pad[16];u8 n,rows[16],bars[16];char names[16][12];char name[12];u8 colour,last_row,last_len,drum;u16 user,cur;} Trk;
typedef struct {
 Blk b[NB];u32 nb;
 u32 shown,mode,loop,llen,lstart,zoom,first,cur_bar,cur_trk,pos,dirty,seen;
 int acc[8];u32 hist[8][17];
 u32 view,bar,hidden,info_at,load_at,pads_key;   /* the Song view seen in the last paint; its bar */
 u32 tdown,tx,ty,t0,nx,ny,menu,menu_x,menu_y,menu_b,menu_just;   /* touch, the block menu */
 u32 last_t_lo,t_at,playing,pbar,done_bar,rec_bar,abar,mutes,drive;   /* exp3o: drive = the transport started with Arrange on screen */
 u8 tpl[6][48];u32 sel_key;
 Trk t[8];
} Arr;
static Arr A;
static u8 lab[64][0xa0] __attribute__((aligned(8)));   /* exp49b: native label objects need word alignment (exp49 crash: a label at C7FE25BD, pc 081805DA in the label paint) */
static void *SURF;
int ovl_use(u32);

/* ---- resident: cheap checks, then the overlay ---- */
int arr_tick_o(void);int arr_hw_o(u32 code,u32 index,u32 *rec);int arr_paint_o(void *bar,void *ctx);int arr_lights_o(u8 *pads);
static u32 ttick(void){u32 m=SHM;if(!m)return 0;return W((void*)m,0x7a70u);}   /* transport ticks (low word of the 64-bit count the header's bar:beat comes from, 08135E54): 960 a beat */
void arr_tick(void){
 A.load_at=0;
 if(PAGE!=SONG_PAGE){A.view=0;A.bar=0;A.hidden=0;}
 if(PAGE==SONG_PAGE||A.mutes||(A.mode&&A.nb&&ttick()!=A.last_t_lo)||(A.playing&&NOW-A.t_at>300u))if(ovl_use(OVL_ARR))arr_tick_o();
}
int arr_hw(u32 a,u32 *rec){
 u32 code=a&0xffffu,index=a>>16;
 if((code==0x10c0u||code==0x10c1u)&&PAGE!=SONG_PAGE)return 0;   /* exp3m: the native footer post of our tabs (workflow_ui.c nav_event) */
 if(!(index==4u&&(code==0xafu||code==0xb0u))&&!(code==0x10c0u||code==0x10c1u)&&!(A.shown&&PAGE==SONG_PAGE&&A.view))return 0;
 return ovl_use(OVL_ARR)&&arr_hw_o(code,index,rec);
}
int arr_paint(void *bar,void *ctx){return A.shown&&PAGE==SONG_PAGE&&ovl_use(OVL_ARP)&&arr_paint_o(bar,ctx);}
int arr_shown(void){return A.shown&&PAGE==SONG_PAGE;}   /* exp3o: nav2's footer line "Select/Clip" */
int arr_lights(u8 *pads){return A.shown&&PAGE==SONG_PAGE&&A.view&&ovl_use(OVL_ARR)&&arr_lights_o(pads);}
__attribute__((used)) Arr *arr_state(void){return &A;}   /* tests */
/* persistence (file thread: resident). Per block two words, bit 30 set: a = start | len-1 << 8 | row << 14 | gain+24 << 18,
   b = pad mutes; bento_arg = mode | loop << 2 | Loop Len << 3 | zoom << 6 | Position << 8 | loop start << 16 */
static void aname(char *n,u32 i,char k){const char *s="bento_ar";u32 j=0;while(s[j]){n[j]=s[j];j++;}if(k=='n'||k=='g'){n[j++]=k;n[j]=0;return;}
 n[j++]=(char)('0'+i/10u%10u);n[j++]=(char)('0'+i%10u);n[j++]=k;n[j]=0;}
static void put_attr(void *params,const char *n,u32 v){void *a=X_ATTR(params,n);if(a)X_SET(a,v);}
static int get_attr(void *params,const char *n,u32 *v){void *a=params?X_FIND(params,n):0;return a&&!X_GET(a,v)&&(*v>>30)==1u;}
void arr_save(void *object,void *params){
 if(!object||!params||!A.nb||B(object,4)<14u||B(object,4)>22u)return;u32 h=ui_key(W(object,0x10)),k=0;char n[16];   /* tracks only (the hook sees every object) */
 for(u32 i=0;i<A.nb&&k<99u;i++){Blk *b=&A.b[i];if(b->h!=h&&!(b->track==0xfeu&&ui_key(b->h)==h))continue;   /* loaded but not mapped yet: by its key */
  aname(n,k,'a');put_attr(params,n,1u<<30|b->start|(u32)(b->len-1u)<<8|(u32)(b->row&15u)<<14|(u32)(b->gain+24)<<18);
  aname(n,k,'b');put_attr(params,n,1u<<30|b->mute);k++;}
 aname(n,0,'g');put_attr(params,n,1u<<30|(A.mode==1u?1u:0u)|A.loop<<2|(A.llen%6u)<<3|(A.zoom&3u)<<6|(A.pos&255u)<<8|(A.lstart&255u)<<16);
 if(k){aname(n,k,'n');put_attr(params,n,1u<<30|k);}
}
void arr_load(void *node,void *object){
 if(!node||!object||!W(object,0x10)||B(object,4)<14u||B(object,4)>22u)return;
 if(!A.load_at){A.nb=0;A.mode=0;A.loop=0;A.pos=0;A.lstart=0;A.first=0;A.cur_bar=0;A.mutes=0;}   /* a project load: the old arrangement goes */
 A.load_at=1;A.dirty=1;A.info_at=0;   /* load_at: set while the loader runs (cleared by the next UI frame) */
 void *params=X_CHILD(node,"params");u32 v=0,n=0;char nm[16];if(!params)return;
 aname(nm,0,'g');if(get_attr(params,nm,&v)){A.mode=v&1u;A.loop=v>>2&1u;A.llen=(v>>3&7u)%6u;A.zoom=v>>6&3u;A.pos=v>>8&255u;A.lstart=v>>16&255u;}
 aname(nm,0,'n');if(!get_attr(params,nm,&n))return;n&=0xffu;
 for(u32 k=0;k<n&&A.nb<NB;k++){u32 a=0,m=0;aname(nm,k,'a');if(!get_attr(params,nm,&a))continue;aname(nm,k,'b');if(!get_attr(params,nm,&m))m=0;
  Blk *b=&A.b[A.nb++];b->h=W(object,0x10);b->track=0xfeu;b->start=(u16)(a&255u);b->len=(u8)((a>>8&63u)+1u);b->row=(u8)(a>>14&15u);b->gain=(s8)((int)(a>>18&31u)-24);b->mute=(u16)m;b->track=0xffu;}
}
void arr_adopt(u32 from,u32 to){for(u32 i=0;i<A.nb;i++)if(A.b[i].h==from)A.b[i].h=to;A.info_at=0;}   /* a track copied / loaded onto another handle (Undo) */

#pragma clang section text=".ovl.arr" rodata=".ovl.arr.ro"
#pragma clang attribute push (__attribute__((target("long-calls"))), apply_to=function)
/* the native page under Arrange: scene columns and the header strip's eight cells hidden (a hidden cell takes no tap:
   Scene Hold / Song Loop would otherwise flip under our cells, macro_ui.c bar_switch_tap) */
static void native(u32 hide){
 if(A.view)for(u8 *c=(u8*)W(A.view,0x18);c;c=(u8*)W(c,0x20))if(W(c,0)==SONG_COL_VT||W(c,0)==0x081b5fdcu)B(c,0x30)=(u8)hide;   /* + the scenes' mini pad grid in the footer (exp49c) */
 if(A.bar)for(u32 k=0;k<8;k++)B((u8*)A.bar+0x38+k*0x468u,0x30)=(u8)hide;
 A.hidden=hide;}
enum {M_SPLIT,M_UNIQUE,M_DUP,M_DEL,M_CLEAR,M_N};
static u32 vis(void){return 8u<<(A.zoom&3u);}   /* 8 / 16 / 32 / 64 bars (both overlays: no shared tables) */
static u32 loop_len(void){u32 l=A.llen%6u;return 1u<<l;}   /* 1 .. 32 bars */
static char nbuf[512];
static void name_of(u32 *h,char *d){char *t=nbuf;t[0]=0;GETS(MODEL,h,0x82,t);u32 i=0;for(;i<11&&t[i];i++)d[i]=t[i];d[i]=0;}   /* the getter writes a whole buffer */
/* the tracks' clips (sequence children: row = celldisppos 0x73, steps 0x62, name 0x82) and kit pads (children of type 1 / 2,
   pad = 0x73), refreshed every 500 ms; blocks get their track index from their track handle */
static void info(void){
 if(A.info_at&&NOW-A.info_at<500u)return;A.info_at=NOW|1u;
 for(u32 t=0;t<8;t++){Trk *k=&A.t[t];u32 h=0;k->n=0;if(!TRACK(MODEL,t,&h)||!h){k->handle=0;k->name[0]=0;k->drum=0;continue;}
  if(k->handle!=h){k->drum=0;k->user=k->cur=0;}k->handle=h;
  {u32 hh=h;name_of(&hh,k->name);}k->colour=(u8)(COLOUR(t)&15u);{u32 hh=h;k->drum=KIND(MODEL,&hh)==14u;}
  for(u32 p=0;p<16;p++)k->pad[p]=0;
  for(u32 i=0;i<256;i++){u32 hh=h,c=0;if(!CHILD(MODEL,&hh,i,&c)||!c)break;u32 cc=c,ty=KIND(MODEL,&cc),row=99;cc=c;GETP(MODEL,&cc,0x73,&row);
   if(ty==1u||ty==2u){if(k->drum&&row<16&&!k->pad[row])k->pad[row]=c;continue;}   /* exp49b: the FIRST match, as slope.c pad_cell (exp49 on hardware: a mute silenced the whole kit) */
   if(ty!=0x18u||row>15||k->n>=16)continue;
   u32 steps=16,j=k->n++;cc=c;GETP(MODEL,&cc,0x62,&steps);k->rows[j]=(u8)row;k->bars[j]=(u8)((steps+15u)/16u?(steps+15u)/16u:1u);cc=c;name_of(&cc,k->names[j]);}
  for(u32 a=1;a<k->n;a++)for(u32 b=a;b>0&&k->rows[b-1]>k->rows[b];b--){   /* by row */
   u8 r=k->rows[b];k->rows[b]=k->rows[b-1];k->rows[b-1]=r;r=k->bars[b];k->bars[b]=k->bars[b-1];k->bars[b-1]=r;
   char tmp[12];for(u32 q=0;q<12;q++){tmp[q]=k->names[b][q];k->names[b][q]=k->names[b-1][q];k->names[b-1][q]=tmp[q];}}}
 for(u32 i=0;i<A.nb;i++){Blk *b=&A.b[i];u32 fresh=b->track==0xfeu;b->track=0xffu;for(u32 t=0;t<8;t++)if(A.t[t].handle&&A.t[t].handle==b->h)b->track=(u8)t;
  if(fresh&&b->track==0xffu){u32 k=ui_key(b->h);for(u32 t=0;t<8;t++)if(A.t[t].handle&&A.t[t].handle==k){b->track=(u8)t;b->h=k;}if(b->track==0xffu)b->track=0xfeu;}}   /* loaded: the file's object handle -> the track's */
}
static int clip_index(u32 t,u32 row){Trk *k=&A.t[t];for(u32 j=0;j<k->n;j++)if(k->rows[j]==row)return (int)j;return -1;}
static int block_at(u32 t,u32 bar){for(u32 i=0;i<A.nb;i++){Blk *b=&A.b[i];if(b->track==t&&bar>=b->start&&bar<(u32)b->start+b->len)return (int)i;}return -1;}
static u32 room(u32 t,u32 bar,int self){u32 r=MAXBAR-bar;for(u32 i=0;i<A.nb;i++){Blk *b=&A.b[i];if((int)i==self||b->track!=t||b->start<=bar)continue;if(b->start-bar<r)r=b->start-bar;}return r;}
static void del(u32 i){A.nb--;for(;i<A.nb;i++)A.b[i]=A.b[i+1];}
static int raw(u32 t,u32 bar,u32 row,u32 len,u16 mute){
 if(A.nb>=NB||t>7||!A.t[t].handle)return -1;Blk *b=&A.b[A.nb];b->h=A.t[t].handle;b->track=(u8)t;b->start=(u16)bar;b->len=(u8)len;b->row=(u8)row;b->gain=0;b->mute=mute;return (int)A.nb++;}
static int add(u32 t,u32 bar,u32 row,u32 len){
 if(block_at(t,bar)>=0)return -1;u32 r=room(t,bar,-1);if(len>r)len=r;if(len>64)len=64;if(!len)return -1;
 u32 empty=A.nb==0u;int i=raw(t,bar,row,len,0);if(i>=0){A.t[t].last_row=(u8)row;A.t[t].last_len=(u8)len;
  if(empty){u32 l=0;while(l<5u&&(1u<<l)<len)l++;A.llen=l;A.lstart=bar;}}   /* exp3w: the first block sets the loop length (next power of two, 1..32 bars) and start */
 return i;}
/* cut block i at bar `at` (inside it): the part from `at` on becomes its own block (same clip, gain, mutes) */
static int split(u32 i,u32 at){Blk *b=&A.b[i];if(at<=b->start||at>=(u32)b->start+b->len||A.nb>=NB)return -1;
 Blk c=*b;b->len=(u8)(at-b->start);c.len=(u8)(c.start+c.len-at);c.start=(u16)at;A.b[A.nb]=c;return (int)A.nb++;}
/* Rec: bar `bar` of track t plays clip `row` (-1 = nothing); joins the block before it when that one plays the same clip */
static void set_bar(u32 t,u32 bar,int row){
 int i=block_at(t,bar);
 if(i>=0){if((int)A.b[i].row==row)return;split((u32)i,bar);i=block_at(t,bar);if(i>=0&&A.b[i].len>1)split((u32)i,bar+1u);i=block_at(t,bar);if(i>=0)del((u32)i);}
 if(row<0)return;
 int p=bar?block_at(t,bar-1u):-1;if(p>=0&&(int)A.b[p].row==row&&(u32)A.b[p].start+A.b[p].len==bar&&A.b[p].len<64){A.b[p].len++;return;}
 raw(t,bar,(u32)row,1,p>=0?A.b[p].mute:0);
}
static void follow(void){u32 v=vis();if(A.cur_bar<A.first)A.first=A.cur_bar;if(A.cur_bar>=A.first+v)A.first=A.cur_bar-v+1u;if(A.first+v>MAXBAR)A.first=MAXBAR-v;}
static void show_bar(u32 b){if(b<A.first||b>=A.first+vis()){A.first=b;if(A.first+vis()>MAXBAR)A.first=MAXBAR-vis();}}
/* arrangement bar for transport bar n (Position, then the loop) */
static u32 abar_of(u32 n){u32 a=A.pos+n;if(A.loop){u32 s=A.lstart,l=loop_len();if(A.pos<s+l&&a>=s+l)a=s+(a-s)%l;}return a;}
void stp_log(u32 id,u32 a,u32 b,u32 c,u32 d);   /* berlin_view.c: BENTO_DIAG.log line 8 "arr a b c d" */
static u32 alog;   /* exp3v (hardware exp3s: "Arranger On, PLAY, the clips do not play"): BENTO_DIAG.log lines for the first two bars */
static void schedule(u32 a){
 for(u32 t=0;t<8;t++){u32 h=A.t[t].handle;if(!h)continue;int i=block_at(t,a),want=i<0?-1:(int)A.b[i].row;
  if(want>=0&&clip_index(t,(u32)want)<0)want=-1;int row=-1,q=-1;int p=PLAYST(MODEL,t,&row,&q);u32 act=0;
  if(want>=0){if(!(q==want||(q<0&&p!=-1&&row==want))){u32 id=h;LAUNCH(MODEL,&id,(u32)want,0,1);act=1;}}
  else if(p!=-1||q>=0){if(SHM)STOP(SHM,h,0x64,0);act=2;}
  if(alog&&(act||want>=0))stp_log(8,a,t,(u32)want,act|(u32)(p!=-1)<<4|(u32)(row&0xff)<<8|(u32)(q&0xff)<<16);}
 if(alog)alog--;
}
/* pad mutes (exp49c): the audio core silences the muted pads' voices (m7.bin, filters.c mute: table M7_MUTES 2404FF00,
   the pad cells as the 24 dB filter table uses them). No pad parameter changes (exp49 key 1DF and exp49b Level both
   silenced the whole kit on hardware). Needs m7.bin loaded; the table is written whenever the muted set changes. */
#ifdef M7X_CORE
#define MUTES ((volatile u32*)0x2404a300u)   /* port 1.7.1: m7core_api.h M7C_MUTES */
#else
#define MUTES ((volatile u32*)0x2404ff00u)
#endif
static u32 mutes_fresh;
static void mutes_publish(void){
 volatile u32 *t=MUTES;
 if(t[0]!=0x554d4750u||!mutes_fresh){t[1]=1u;__asm__ volatile("dmb":::"memory");for(u32 i=2;i<64;i++)t[i]=0;t[2]=60u;t[0]=0x554d4750u;mutes_fresh=1;}
 u32 s=t[1];t[1]=s|1u;__asm__ volatile("dmb":::"memory");u32 n=0;
 for(u32 tr=0;tr<8;tr++){Trk *k=&A.t[tr];if(!k->drum)continue;for(u32 p=0;p<16&&n<60u;p++)if((k->cur>>p&1u)&&k->pad[p])t[4+n++]=k->pad[p];}
 for(u32 i=n;i<60u;i++)t[4+i]=0;
 __asm__ volatile("dmb":::"memory");t[1]=(s|1u)+1u;__asm__ volatile("dsb":::"memory");
}
static void mutes_begin(void){for(u32 t=0;t<8;t++)A.t[t].cur=0;A.mutes=1;}
#if 0   /* exp3r */
static void mutes_to(u32 t,u16 want){Trk *k=&A.t[t];if(!k->drum)want=0;if(k->cur!=want){k->cur=want;mutes_publish();}}
#endif
#if 0   /* exp3r: pad mutes removed for now */
static void mutes_apply(u32 a){if(!A.mutes)return;for(u32 t=0;t<8;t++){int i=block_at(t,a);mutes_to(t,i>=0?A.b[i].mute:0);}}
#endif
static void mutes_end(void){if(!A.mutes)return;for(u32 t=0;t<8;t++)A.t[t].cur=0;mutes_publish();A.mutes=0;}
/* the cursor's track and clip become the Bento's selected track and Seq (INST / SEQ then open them): the track
   as a tap on its strip (perf_ui.c perf_track_select, model post 37), the Seq through the track's selseqpos 133
   (emulator: SEQ then opens that row) */
static void select_native(void){
 u32 t=A.cur_trk;if(t>7||!A.t[t].handle)return;int bi=block_at(t,A.cur_bar);u32 key=t<<8|(bi<0?0xffu:A.b[bi].row);
 if(key==A.sel_key)return;A.sel_key=key;
 if(bi>=0){u32 e[5]={EV171(0xcfu),A.t[t].handle,0x133u,A.b[bi].row,0};POST(MODEL,e);}
 {u32 e[5]={EV171(0x37u),0,t,0,0};POST(MODEL,e);}   /* as perf_track_select's ui_post(37, 0, t, 0) */
}
static void record(u32 a){CHANGED();for(u32 t=0;t<8;t++){if(!A.t[t].handle)continue;int row=-1,q=-1;int p=PLAYST(MODEL,t,&row,&q);set_bar(t,a,p!=-1&&row>=0&&row<16?row:-1);}A.dirty=1;}
/* Make Unique: the block's clip is copied (notes, length, automation lanes A-D) into the track's first free row and the
   block plays the copy. The native slot call makes the clip (as a Launch tap on an empty slot); notes go in with the
   shared note commit (one native Undo snapshot), the length as model post D7, the lanes through the native lane writer. */
static void *notes(u32 seq){void *root=(void*)W(MODEL,0),*node=0;return seq&&root&&N_NODE(root,seq,&node)&&node?(u8*)node+12:0;}
static u32 seq_at(u32 t,u32 row){u32 h=A.t[t].handle;for(u32 i=0;i<256;i++){u32 hh=h,c=0;if(!CHILD(MODEL,&hh,i,&c)||!c)break;u32 cc=c,r=99;if(KIND(MODEL,&cc)!=0x18u)continue;cc=c;GETP(MODEL,&cc,0x73,&r);if(r==row)return c;}return 0;}
static int unique(Blk *b){
 u32 t=b->track;if(t>7)return 0;u32 used=0;for(u32 j=0;j<A.t[t].n;j++)used|=1u<<A.t[t].rows[j];u32 row=0;while(row<8&&(used>>row&1u))row++;if(row>=8)return 0;
 u32 src=seq_at(t,b->row);if(!src)return 0;u32 page=PAGE;u32 h=A.t[t].handle;SLOT_MAKE(MODEL,&h,row,1);u32 dst=seq_at(t,row);
 if(PAGE!=page)NAV(MODEL,page,0,0,0);   /* the slot call may open the step view: back to the Song page */
 if(!dst)return 0;
 u32 steps=16,sl=0;{u32 s=src;GETP(MODEL,&s,0x62,&steps);s=src;GETP(MODEL,&s,0x61,&sl);}
 {u32 e[5]={EV171(0xd7u),dst,0x62,steps,0};POST(MODEL,e);}if(sl){u32 e[5]={EV171(0xd7u),dst,0x61,sl,0};POST(MODEL,e);}
 void *ns=notes(src),*nd=notes(dst);u32 *t0=stp_scratch(0),*t1=stp_scratch(1);
 if(ns&&nd&&t0&&t1){u32 cnt=W(ns,0x3000),e[6];static u32 add_[256*6];u32 na=0;if(cnt>256)cnt=256;
  for(u32 i=0;i<cnt;i++){if(!N_READ(ns,i,e))continue;for(u32 k=0;k<6;k++)add_[na*6+k]=e[k];na++;}
  if(na){u32 d=dst;SNAPSHOT(MODEL,&d);notes_commit(dst,nd,add_,na,t0,t1,0,na);}}
 for(u32 l=0;l<4;l++)for(u32 s=0;s<steps&&s<256;s++){u32 a=src,v=LANE_RD(MODEL,&a,l,s);if(v){u32 d=dst;LANE_WR(MODEL,&d,l,s,v,1);}}
 b->row=(u8)row;A.info_at=0;return 1;
}
static void menu_do(u32 m){
 CHANGED();
 int bi=(int)A.menu_b;Blk *b=bi>=0&&(u32)bi<A.nb?&A.b[bi]:0;
 switch(m){
  case M_SPLIT:if(b)split((u32)bi,A.cur_bar);break;
  case M_UNIQUE:if(b)unique(b);break;
  case M_DUP:if(b){u32 at=b->start+b->len,t=b->track;Blk c=*b;int i=add(t,at,c.row,c.len);if(i>=0){A.b[i].gain=c.gain;A.b[i].mute=c.mute;A.cur_bar=at;follow();}}break;
  case M_DEL:if(b)del((u32)bi);break;
  default:A.nb=0;break;}
}
static int menu_hit(int x,int y){int mx=(int)A.menu_x,my=(int)A.menu_y;if(x<mx||x>=mx+260||y<my)return -1;int k=(y-my)/44;return k<M_N?k:-1;}
static u32 bar_at(int x){return x>=GRIDX?A.first+(u32)(x-GRIDX)*vis()/GRIDW:A.cur_bar;}
/* the 16 pad squares of a drum block: x of pad p (two rows of 8, 9 px apart) */
static int sq_x(int bx,u32 p){return bx+6+(int)(p&7u)*9;}
static int sq_y(int by,u32 p){return by+17+(int)(p>>3)*9;}
#if 0   /* exp3r: pad mutes removed for now */
static int pads_hit(int x,int y,u32 *tr,int *bi,u32 *pad){
 if(y<TOP+RULER)return 0;u32 t=(u32)(y-TOP-RULER)/LANE;if(t>7||!A.t[t].drum)return 0;int i=block_at(t,bar_at(x));if(i<0)return 0;Blk *b=&A.b[i];
 int pw=(int)(GRIDW/vis()),s=(int)b->start-(int)A.first;if(s<0)return 0;int bx=GRIDX+s*pw+1,by=TOP+RULER+(int)t*LANE+3;
 for(u32 p=0;p<16;p++){int px=sq_x(bx,p),py=sq_y(by,p);if(x>=px-2&&x<px+9&&y>=py-2&&y<py+9){*tr=t;*bi=i;*pad=p;return 1;}}return 0;}
#endif
#if 0   /* exp3r: pad mutes removed for now */
static void toggle_mute(u32 bi,u32 p){Blk *b=&A.b[bi];b->mute^=(u16)(1u<<p);if(A.mutes&&A.playing&&block_at(b->track,A.abar)==(int)bi)mutes_to(b->track,b->mute);A.pads_key=0;A.dirty=1;}
#endif
/* the footer: Arranger | Scenes tabs in slots 2 / 3, in Arranger the buttons Arranger On / Rec in 4 / 5 (the native mini
   pad grid under slot 1 is hidden); Scenes shows Play Count / Song again (Play Count in slot 4). The template is copied from flash at every page change, so the
   native records are kept the first time ours are missing; a change re-arms the layout flag. */
static void set_shown(u32 on){
 if(A.shown==on)return;A.shown=on;A.dirty=1;A.menu=0;A.pads_key=0;
 if(!on){if(A.view)native(0);B(ROOT,0x210)=1;PAD_FLUSH(PADS);}}
static u32 rid(const u8 *r){return (u32)r[44]|(u32)r[45]<<8;}
static void footer(void){
 if(rid(REC(2))!=ID_ARR)for(u32 i=0;i<6;i++)for(u32 j=0;j<48;j++)A.tpl[i][j]=REC(i)[j];
 int ch=0;
 for(u32 i=0;i<6;i++){u8 w[48];for(u32 j=0;j<48;j++)w[j]=0;
  if(i==2||i==3||(A.shown&&i>=4)){static const char L[5][14]={"Arranger","Scenes","Arranger: Off","Rec","Arranger: On"};const char *l=L[i==4&&A.mode==1u?4:i-2];   /* exp3u: the state in the text */u32 n=0;while(l[n]){w[n]=(u8)l[n];n++;}
   w[0x21]=(u8)(i==2?A.shown:i==3?!A.shown:i==4?A.mode==1u:A.mode==2u);w[0x22]=(u8)(i<4);u32 id=ID_ARR+i-2u;w[44]=(u8)id;w[45]=(u8)(id>>8);}
  else if(A.shown||i<2)w[0x20]=1;
  else for(u32 j=0;j<48;j++)w[j]=A.tpl[i==4?2:i][j];   /* Scenes: Play Count moves to slot 4, Song stays in 5 */
  u8 *r=REC(i);for(u32 j=0;j<48;j++)if(r[j]!=w[j]){r[j]=w[j];ch=1;}}
 if(ch)B(ROOT,ROOT_LAYOUT)=1;
 /* the native apply keeps the buttons' visibility from the page change (emulator: re-arming did not show the tabs), so
    the buttons are set here too: normal +564 / tab +A44, 0xD0 each, +30 hidden, +AC selected */
 int rp=0;
 for(u32 i=0;i<6;i++){u8 *r=REC(i),*nw=(u8*)ROOT+0x564u+i*0xd0u,*tw=(u8*)ROOT+0xa44u+i*0xd0u;u32 vis_=!r[0x20]&&(r[0]||rid(r)),tab=r[0x22]!=0;
  u8 hn=(u8)!(vis_&&!tab),ht=(u8)!(vis_&&tab);if(B(nw,0x30)!=hn){B(nw,0x30)=hn;rp=1;}if(B(tw,0x30)!=ht){B(tw,0x30)=ht;rp=1;}
  u8 *sw=tab?tw:nw;if(vis_&&B(sw,0xac)!=r[0x21]){SELECT(sw,r[0x21]);rp=1;}}
 if(rp)B(ROOT,0x210)=1;
}
static void set_mode(u32 m){if(A.mode==m)m=0;A.mode=m;A.done_bar=A.rec_bar=0xffffffffu;A.dirty=1;CHANGED();}
static int footer_tap(int x,int y){if(y<428)return 0;int k=(x-163)/159;if(x<163)return 1;
 if(k==2)set_shown(1);else if(k==3)set_shown(0);else if(A.shown&&k==4)set_mode(1);else if(A.shown&&k==5)set_mode(2);return 1;}   /* Arranger On / Rec: buttons in the footer (exp49b test) */
static void tap(int x,int y){
 if(footer_tap(x,y))return;
 if(y>=TOP)CHANGED();
 if(A.menu){int k=menu_hit(x,y);A.menu=0;if(k>=0)menu_do((u32)k);A.dirty=1;return;}
 if(y<TOP){if(x>=960&&x<1120){A.loop=!A.loop;A.dirty=1;}return;}   /* the Loop cell: On / Off (exp49c) */
 if(y<TOP+RULER){if(x>=GRIDX){A.lstart=bar_at(x);A.loop=1;A.dirty=1;}return;}
 if(y>=TOP+RULER+8*LANE)return;
 /* exp3r: the pad squares of a drum block take no taps (pad mutes removed for now) */
 u32 tr=(u32)(y-TOP-RULER)/LANE,bar=bar_at(x);
 if(tr==A.cur_trk&&bar==A.cur_bar&&block_at(tr,bar)<0&&A.t[tr].n){Trk *k=&A.t[tr];u32 row=clip_index(tr,k->last_row)>=0?k->last_row:k->rows[0];add(tr,bar,row,k->last_len?k->last_len:4u);}
 A.cur_trk=tr;A.cur_bar=bar;A.dirty=1;
}
__attribute__((used,noinline)) int arr_tick_o(void){
 info();
 u32 t=ttick();
 if(t!=A.last_t_lo){A.last_t_lo=t;A.t_at=NOW;if(!A.playing){A.playing=1;A.done_bar=A.rec_bar=0xffffffffu;A.drive=1u;   /* exp3w: Arranger On = the arrangement plays on every transport start, from any page */
 if(A.mode){stp_log(8,0xffffu,A.drive|A.mode<<4,A.pos,A.nb);alog=4;}if(A.mode==1u&&A.drive)mutes_begin();}}
 else if(A.playing&&NOW-A.t_at>300u){A.playing=0;A.dirty=1;mutes_end();}
 /* exp3o (hardware exp3n: clips stopped at their end, the Stepper's clip did not play): Arrange Play is a project
    setting and drove EVERY transport start - it stopped the tracks without a block and launched its own clips. Now it
    plays the arrangement only when PLAY was pressed with the Arrange view on screen; elsewhere the clips play natively.
    exp3w (9 Dec): reverted - Arranger On drives every transport start (A.drive = 1). */
 if(A.mode!=1u||!A.drive)mutes_end();
 if(A.playing){u32 n=t/3840u;   /* 960 ticks a beat, 4 beats a bar */
  if(A.mode==1u&&A.drive&&n!=A.done_bar){if(!A.mutes)mutes_begin();if(A.done_bar==0xffffffffu)schedule(abar_of(n));schedule(abar_of(n+1u));/* exp3r: pad mutes off for now */A.done_bar=n;}
  if(A.mode==2u&&n!=A.rec_bar&&t-n*3840u>=240u){record(abar_of(n));A.rec_bar=n;}
  u32 ab=abar_of(n);if(ab!=A.abar){A.abar=ab;if(A.mode)show_bar(ab);A.dirty=1;}
  u32 beat=t/960u;if(beat!=A.pbar){A.pbar=beat;A.dirty=1;}}
 if(PAGE!=SONG_PAGE)return 0;
 footer();
 if(A.shown&&A.view&&A.bar&&!A.hidden){native(1);A.dirty=1;}
 /* touch (raw GT911 points as the gestures read them): a tap acts on release, a hold opens the block menu */
 {const u8 *tp=(const u8*)0x30018dd8u;u32 n=H(tp,0);
  if(n>=1&&n<=5){int x=*(volatile short*)(tp+4),y=480-*(volatile short*)(tp+6);
   if(!A.tdown){A.tdown=1;A.tx=A.nx=(u32)x;A.ty=A.ny=(u32)y;A.t0=NOW;}else{A.nx=(u32)x;A.ny=(u32)y;}
   int dx=x-(int)A.tx,dy=y-(int)A.ty;
   if(A.shown&&!A.menu&&!A.menu_just&&NOW-A.t0>=HOLD_MS&&dx*dx+dy*dy<400&&y>=TOP+RULER&&y<TOP+RULER+8*LANE){
    u32 tr=(u32)(y-TOP-RULER)/LANE;A.cur_trk=tr;A.cur_bar=bar_at(x);int bi=block_at(tr,A.cur_bar);A.menu_b=bi<0?0xffffffffu:(u32)bi;
    A.menu=1;A.menu_just=1;int mx=x+10,my=y-40;if(mx>1280-270)mx=1280-270;if(my<TOP)my=TOP;if(my>480-60-M_N*44)my=480-60-M_N*44;A.menu_x=(u32)mx;A.menu_y=(u32)my;A.dirty=1;}}
  else if(A.tdown){A.tdown=0;if(A.menu_just)A.menu_just=0;else{int dx=(int)A.nx-(int)A.tx,dy=(int)A.ny-(int)A.ty;if(dx*dx+dy*dy<1600){if(A.shown)tap((int)A.tx,(int)A.ty);else footer_tap((int)A.tx,(int)A.ty);}}}}
 if(!A.shown)return 0;
 select_native();
 /* the pads follow the cursor block (drum tracks) */
 {int bi=block_at(A.cur_trk,A.cur_bar);u32 key=0x40000000u|A.cur_trk<<8|(bi<0?0xffu:A.b[bi].row)|(u32)A.t[A.cur_trk].n<<12;if(key!=A.pads_key){A.pads_key=key;PAD_FLUSH(PADS);}}
 if(A.dirty){A.dirty=0;B(ROOT,0x210)=1;}   /* a full repaint: the header strip's paint draws the page */
 return 0;
}
/* the native encoder feel (as the Stepper, berlin_view.c): acceleration history 08174454 / factor 08174470, raw units a step */
#define ACC_PUSH NFN(0x08174454,void(*)(void*,int,u32))
#define ACC_FACTOR NFN(0x08174470,int(*)(void*))
#define ACC_CLOCK W((void*)0x300378f8u,0)
static int steps(int i,int d){ACC_PUSH(A.hist[i],d,ACC_CLOCK);int f=ACC_FACTOR(A.hist[i]);if(f<1)f=1;if(f>6)f=6;
 int u=i==3?5000:12800;A.acc[i]+=d*f;int s=A.acc[i]/u;A.acc[i]-=s*u;return s;}
__attribute__((used,noinline)) int arr_hw_o(u32 code,u32 index,u32 *rec){
 /* exp3m (hardware exp3h: Arranger <> Scenes needed several taps): the native footer posts the tab's id (10C0 / 10C1)
    to the model on every tap (emulator: always, also when the raw touch poll misses it) - the switch follows it */
 if(code==0x10c0u||code==0x10c1u){set_shown(code==0x10c0u);return 1;}
 if(index==4u&&(code==0xafu||code==0xb0u)){
  if(PAGE!=SONG_PAGE){if(code==0xafu){A.shown=1;A.dirty=1;}return 0;}   /* SONG: the page opens on Arrange */
  if(code==0xb0u)return 1;
  set_shown(!A.shown);return 1;}
 info();
 if(code==0xacu&&index<16u){int bi=block_at(A.cur_trk,A.cur_bar);
  /* exp3r (9 Dec, exp3q hardware: muting pads here broke the loop): no pad mutes for now - the pads are the clip
     palette on every track, one-shot kits included (top row Select, bottom row the clip at the cursor) */
  /* exp50 (3 Dec): the clip palette - top row = tracks 1-8, bottom row = Seq 1-8 of the cursor's track. A clip pad sets
     that clip at the cursor: on a block its clip is swapped; on an empty bar a block is added and the cursor moves to its
     end, so tapping again lays the next one behind it */
  if(index<8u){if(A.t[index].handle){A.cur_trk=index;A.menu=0;A.dirty=1;A.pads_key=0;}return 1;}
  u32 row=index-8u;Trk *k=&A.t[A.cur_trk];if(clip_index(A.cur_trk,row)<0)return 1;
  if(bi>=0){A.b[bi].row=(u8)row;k->last_row=(u8)row;}
  else add(A.cur_trk,A.cur_bar,row,k->last_len?k->last_len:4u);   /* exp3o: the cursor stays - the next clip pad replaces this block (no appending) */
  A.menu=0;A.dirty=1;CHANGED();A.pads_key=0;return 1;}
 if(code==0xabu&&index<8u){int s=steps((int)index,(int)rec[4]);if(!s)return 1;A.dirty=1;A.menu=0;CHANGED();
  int bi=block_at(A.cur_trk,A.cur_bar);Blk *b=bi<0?0:&A.b[bi];Trk *k=&A.t[A.cur_trk];
  switch(index){
   case 0:{int v=(int)A.cur_trk+s;A.cur_trk=v<0?0u:v>7?7u:(u32)v;break;}   /* exp49c: Track */
   case 1:if(b){int j=clip_index(A.cur_trk,b->row)+s;if(j<0){del((u32)bi);break;}if(j>=k->n)j=k->n-1;if(j>=0){b->row=k->rows[j];k->last_row=b->row;}}
     else if(s>0&&k->n){add(A.cur_trk,A.cur_bar,k->rows[0],k->last_len?k->last_len:4u);}break;
   case 2:if(b){int l=(int)b->len+s;u32 r=room(A.cur_trk,b->start,bi);if(l<1)l=1;if((u32)l>r)l=(int)r;if(l>64)l=64;b->len=(u8)l;k->last_len=(u8)l;}break;
   case 3:if(b){int g=b->gain+s;b->gain=(s8)(g<-24?-24:g>6?6:g);}break;
   case 4:{int z=(int)A.zoom-s;A.zoom=z<0?0u:z>3?3u:(u32)z;follow();break;}   /* right = closer */
   case 5:{int v=(int)A.lstart+s;u32 l=loop_len();A.lstart=v<0?0u:(u32)v+l>MAXBAR?MAXBAR-l:(u32)v;show_bar(A.lstart);break;}   /* Loop Start */
   case 6:{int v=(int)(A.llen%6u)+s;A.llen=v<0?0u:v>5?5u:(u32)v;break;}   /* Loop: the length; a tap on the cell = On / Off */
   default:{int v=(int)A.pos+s;A.pos=v<0?0u:v>=MAXBAR?MAXBAR-1u:(u32)v;if(A.playing)A.done_bar=0xffffffffu;show_bar(A.pos);break;}}   /* Position */
  return 1;}
 if(code==0xafu&&(index==0u||index==9u)){u32 l=loop_len();if(index==0){A.lstart=A.lstart>=l?A.lstart-l:0u;}else if(A.lstart+2u*l<=MAXBAR)A.lstart+=l;
  A.cur_bar=A.lstart;follow();if(A.lstart<A.first||A.lstart+l>A.first+vis())show_bar(A.lstart);A.dirty=1;return 1;}
 if(code==0xafu&&(index==1u||index==8u)){if(index==1u&&A.cur_trk)A.cur_trk--;if(index==8u&&A.cur_trk<7u)A.cur_trk++;A.dirty=1;return 1;}
 if((code==0xb0u)&&(index==0u||index==9u||index==1u||index==8u))return 1;
 return 0;
}
__attribute__((used,noinline)) int arr_lights_o(u8 *pads){
 info();int bi=block_at(A.cur_trk,A.cur_bar);
 /* the clip palette: the selected track and the clip under the cursor bright, the others dim, nothing where there is nothing */
 for(u32 p=0;p<16;p++){u8 *r=pads+p*16;u32 t=p<8u?p:A.cur_trk,lit=0,show=0;
  if(p<8u){show=A.t[p].handle!=0;lit=p==A.cur_trk;}else{show=clip_index(t,p-8u)>=0;lit=show&&bi>=0&&A.b[bi].row==p-8u;}
  u32 br=show?PAD_BRIGHT(t):0,dm=show?PAD_DIM(t):0;W(r,0)=lit?dm:0;W(r,4)=br;W(r,8)=lit?br:dm;W(r,12)=0;}
 return 1;
}
#pragma clang attribute pop
#pragma clang section text="" rodata=""
/* the drawing: its own overlay (OVL_ARP), so each part fits the slot */
#pragma clang section text=".ovl.arp" rodata=".ovl.arp.ro"
#pragma clang attribute push (__attribute__((target("long-calls"))), apply_to=function)
static void box(int x,int top,int w,int h,u32 c){if(w>0&&h>0){int r[4]={x,480-top-h,w,h};FILL(r,c,SURF);}}
static void frame(int x,int top,int w,int h,u32 c){box(x,top,w,1,c);box(x,top+h-1,w,1,c);box(x,top,1,h,c);box(x+w-1,top,1,h,c);}
static void text(void *ctx,u32 i,int x,int top,int w,int h,const char *s,u32 colour,u32 ground,u32 font,u32 align){
 u8 *l=lab[i&63u];if(!W(l,0)){L_CTOR(l);B(l,0x55)=0xff;}if(B(l,0x55)!=(u8)font)L_FONT(l,font);
 if(B(l,0x53)!=(u8)colour||B(l,0x54)!=(u8)ground||B(l,0x51)!=(u8)align||W(l,12)!=(u32)w)B(l,0x5c)=1;
 B(l,0x53)=(u8)colour;B(l,0x54)=(u8)ground;B(l,0x56)=1;B(l,0x51)=(u8)align;L_TEXT(l,s);
 int r[4]={x,480-top-h,w,h};W(l,4)=(u32)r[0];W(l,8)=(u32)r[1];W(l,12)=(u32)r[2];W(l,16)=(u32)r[3];L_PAINT(l,ctx,r);
}
static u32 song_view(void *bar){u32 v=W(bar,0x2c);if(!v)return 0;for(u8 *c=(u8*)W(v,0x18);c;c=(u8*)W(c,0x20))if(W(c,0)==SONG_COL_VT)return v;return 0;}
static u32 put(char *d,const char *s){u32 i=0;while(s[i]){d[i]=s[i];i++;}d[i]=0;return i;}
static u32 num(char *d,int v){u32 i=0;if(v<0){d[i++]='-';v=-v;}char t[8];u32 n=0;do{t[n++]=(char)('0'+v%10);v/=10;}while(v);while(n)d[i++]=t[--n];d[i]=0;return i;}
static const char ST[12][8]={"-"," bar"," bars"," dB","+","On","Off","?","Play","Rec","Saved",""};   /* overlay rodata (string literals would be resident) */
enum {S_DASH,S_BAR,S_BARS,S_DB,S_PLUS,S_ON,S_OFF,S_Q,S_PLAY,S_REC};
static const char MENU[5][16]={"Split at Cursor","Make Unique","Duplicate","Delete","Clear All"};
static u32 p_vis(void){return 8u<<(A.zoom&3u);}
static u32 p_llen(void){u32 l=A.llen%6u;return 1u<<l;}
static int p_block(u32 t,u32 bar){for(u32 i=0;i<A.nb;i++){Blk *b=&A.b[i];if(b->track==t&&bar>=b->start&&bar<(u32)b->start+b->len)return (int)i;}return -1;}
static const char *clip_name(u32 t,u32 row){Trk *k=&A.t[t];for(u32 j=0;j<k->n;j++)if(k->rows[j]==row)return k->names[j];return ST[S_Q];}
static int sq_xp(int bx,u32 p){return bx+6+(int)(p&7u)*9;}
static int sq_yp(int by,u32 p){return by+17+(int)(p>>3)*9;}
__attribute__((used,noinline)) int arr_paint_o(void *bar,void *ctx){
 {u32 sv=song_view(bar);if(!sv)return 0;if(A.view!=sv||A.bar!=(u32)bar){A.view=sv;A.bar=(u32)bar;A.hidden=0;A.dirty=1;}}
 SURF=(void*)W(ctx,4);if(!SURF)return 0;u32 v=p_vis(),li=0;
 /* the header strip: our eight cells (name grey, value white) */
 box(0,0,1280,TOP,BG);
 static const char names[8][11]={"Track","Clip","Length","Gain","Zoom","Loop Start","Loop","Position"};
 int bi=p_block(A.cur_trk,A.cur_bar);Blk *b=bi<0?0:&A.b[bi];
 for(u32 i=0;i<8;i++){char s[24];s[0]=0;u32 k;
  switch(i){
   case 0:put(s,A.t[A.cur_trk].handle?A.t[A.cur_trk].name:ST[S_DASH]);break;
   case 1:put(s,b?clip_name(A.cur_trk,b->row):ST[S_DASH]);break;
   case 2:if(b){k=num(s,b->len);put(s+k,b->len==1?ST[S_BAR]:ST[S_BARS]);}else put(s,ST[S_DASH]);break;
   case 3:if(b){k=b->gain>0?put(s,ST[S_PLUS]):0;k+=num(s+k,b->gain);put(s+k,ST[S_DB]);}else put(s,ST[S_DASH]);break;
   case 4:k=num(s,(int)v);put(s+k,ST[S_BARS]);break;
   case 5:num(s,(int)A.lstart+1);break;
   case 6:k=put(s,A.loop?ST[S_ON]:ST[S_OFF]);s[k++]=' ';k+=num(s+k,(int)p_llen());put(s+k,p_llen()==1?ST[S_BAR]:ST[S_BARS]);break;
   default:if(A.playing){k=num(s,(int)A.abar+1);s[k++]='.';num(s+k,(int)(A.pbar&3u)+1);}else num(s,(int)A.pos+1);}
  int x=(int)i*160;text(ctx,li++,x,4,160,26,names[i],MUTED,BG,0,2);text(ctx,li++,x,31,160,28,s,TEXT,BG,0,2);
 }
 /* ruler with the loop region (brighter while Loop is On) */
 int top=TOP;box(0,top,1280,480-50-top,BG);
 int pw=(int)(GRIDW/v);
 u32 lg=A.loop?0x46u:RAISED;   /* exp3v ("black numbers through the loop bar look cheap"): the numbers sit on the loop band's own colour */
 {u32 s=A.lstart,l=p_llen();if(s+l>A.first&&s<A.first+v){int x0=GRIDX+((int)s-(int)A.first)*pw,x1=x0+(int)l*pw;if(x0<GRIDX)x0=GRIDX;if(x1>GRIDX+(int)GRIDW)x1=GRIDX+(int)GRIDW;
   box(x0,top+2,x1-x0,RULER-6,lg);}}
 u32 every=v<=16?1u:v==32?2u:4u;
 for(u32 i=0;i<v;i++){u32 bn=A.first+i;int x=GRIDX+(int)i*pw;box(x,top,1,RULER,RULE);
  if(bn%every==0&&li<40){char s[6];num(s,(int)bn+1);u32 in=bn>=A.lstart&&bn<A.lstart+p_llen();text(ctx,li++,x+3,top+4,40,22,s,in?TEXT:MUTED,in?lg:BG,3,0);}}
 /* lanes */
 int lt=top+RULER;
 for(u32 t=0;t<8;t++){Trk *k=&A.t[t];int y=lt+(int)t*LANE;u32 c=k->colour;
  if(t==A.cur_trk)box(0,y,GRIDX,LANE,RAISED);
  box(0,y+LANE-1,1280,1,RULE);
  if(k->handle&&li<59)text(ctx,li++,8,y+8,NAMEW-12,26,k->name,0xf0u|c,t==A.cur_trk?RAISED:BG,0,0);
 }
 for(u32 i=1;i<v;i++)box(GRIDX+(int)i*pw,lt,1,8*LANE-1,RULE);   /* exp3v (as the mockup): the bar lines run through the lanes */
 for(u32 i=0;i<A.nb;i++){Blk *bk=&A.b[i];if(bk->track>7||bk->start>=A.first+v||(u32)bk->start+bk->len<=A.first)continue;u32 c=A.t[bk->track].colour;
  int s=(int)bk->start-(int)A.first,e=s+(int)bk->len;int cut=s<0;if(s<0)s=0;if(e>(int)v)e=(int)v;
  int x=GRIDX+s*pw+1,w=(e-s)*pw-2,y=lt+(int)bk->track*LANE+3,h=LANE-7;
  box(x,y,w,h,0x40u|c);box(x,y,w,2,0xf0u|c);   /* exp49c: a softer fill, as the demo's */
  int drum=A.t[bk->track].drum&&!cut&&w>=80;
  if(drum)for(u32 p=0;p<16;p++){int px=sq_xp(x,p),py=sq_yp(y,p);if(!A.t[bk->track].pad[p])continue;if(bk->mute>>p&1u)frame(px,py,7,7,TEXT);else box(px,py,7,7,TEXT);}
  if(w>40&&li<59&&!cut)text(ctx,li++,x+(drum?82:4),y+(drum?10:7),w-(drum?86:8),24,clip_name(bk->track,bk->row),TEXT,0x40u|c,3,0);}
 for(u32 i=1;i<v;i++)if((A.first+i)%every==0u)box(GRIDX+(int)i*pw,lt,1,8*LANE-1,0x52u);   /* ... and through the blocks (at the numbered bars) */
 /* cursor */
 if(A.cur_bar>=A.first&&A.cur_bar<A.first+v){int x=GRIDX+(int)(A.cur_bar-A.first)*pw,y=lt+(int)A.cur_trk*LANE;
  box(x,y,pw,2,TEXT);box(x,y+LANE-3,pw,2,TEXT);box(x,y,2,LANE-1,TEXT);box(x+pw-2,y,2,LANE-1,TEXT);}
 /* playhead: grey = where PLAY starts, white while playing, red while recording */
 {u32 ph=A.playing?A.abar:A.pos;int frac=A.playing?(int)(A.pbar&3u)*pw/4:0;
  if(ph>=A.first&&ph<A.first+v){int x=GRIDX+(int)(ph-A.first)*pw+frac;u32 c=!A.playing?MUTED:A.mode==2u?RED:TEXT;box(x,top,2,RULER+8*LANE,c);box(x-5,top,12,4,c);}}
 /* the block menu */
 if(A.menu){int mx=(int)A.menu_x,my=(int)A.menu_y;u32 any=A.menu_b<A.nb;box(mx,my,260,M_N*44,RAISED);frame(mx,my,260,M_N*44,TEXT);
  for(u32 k=0;k<M_N;k++){u32 on=any||k==M_CLEAR;if(k)box(mx+8,my+(int)k*44,244,1,RULE);text(ctx,59u+k,mx+14,my+(int)k*44+9,232,26,MENU[k],on?TEXT:MUTED,RAISED,0,0);}}
 return 1;
}
#pragma clang attribute pop
#pragma clang section text="" rodata=""

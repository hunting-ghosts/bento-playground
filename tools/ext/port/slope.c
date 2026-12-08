/* exp36 Part A (29 Nov 2026): filter slope tap on synth tracks. A TAP on the Cutoff encoder of Filter 1 or Filter 2
 * (native key CE; the same key on both filter rows, the slot's node tells the filter) toggles 12 dB <-> 24 dB: two dots by
 * the name (12 / 24, the active one white), a small "12 dB" / "24 dB" by the value. Default 12 dB (stock). The audio side is
 * Part B's M7 extension (feature/m7-ext, tools/ext/port/m7x.c): m7x_filter_slope(track handle, bits), bit 0 Filter 1,
 * bit 1 Filter 2 (bit 2 unused: the sampler family's Filter is per pad, m7x_filter_slope_pad, see below).
 * The tap UI is there only while the M7 extension runs with its synth-filter hook (m7x_status: loaded, hook 0); without it
 * (no m7 file on the card, or the stub of this branch) a tap does what it did before and nothing is drawn.
 * Saved per track with the project (track param bento_fslope = 1 << 30 | pad mask << 8 | synth bits), sent again after a project or track load and
 * at the first frame of a boot (the M7 table is RAM only). Every native address is a 1.6.8 address. GPL-3.0-or-later.
 * Resident callers (through drum(), port/ext_ui.c ext_drum): op 17 macro_ui.c macro_bar_up (a tap on a header cell, before
 * the native switch tap), op 18 playground_ui.c pg_bar_paint (after the native paint of an encoder bar). */
#include "ext_api.h"
#define W(p,o) (*(volatile u32*)((u8*)(p)+(o)))
#define H(p,o) (*(volatile u16*)((u8*)(p)+(o)))
#define B(p,o) (*(volatile u8*)((u8*)(p)+(o)))
#define MODEL ((void*)0x30025300u)
#define CHILD NFN(0x08134d76,int(*)(void*,void*,u32,void*))
#define TYPE NFN(0x08135490,u32(*)(void*,void*))
#define TRACK NFN(0x08134dbc,int(*)(void*,u32,u32*))
#define FILL NFN(0x08168d62,void(*)(void*,u32,void*))
#define L_CTOR NFN(0x08180940,void(*)(void*))
#define L_FONT NFN(0x08180990,void(*)(void*,u32))
#define L_TEXT NFN(0x081809de,void(*)(void*,const char*))
#define L_PAINT NFN(0x081805c8,void(*)(void*,void*,void*))
#define X_ATTR NFN(0x08109fac,void*(*)(void*,const char*))
#define X_SET NFN(0x0810985e,void(*)(void*,u32))
#define X_CHILD NFN(0x08109538,void*(*)(void*,const char*))
#define X_FIND NFN(0x08109f34,void*(*)(void*,const char*))
#define X_GET NFN(0x08109836,int(*)(void*,void*))
#define K_CUTOFF 0xceu
u32 m7x_status(u32 *hooks);void m7x_filter_slope(u32 handle,u32 bits);   /* feature/m7-ext m7x.c (stub: m7x_stub.c) */
/* exp36 (coordinator 29 Nov): the sampler family's Filter (key 32) PER PAD - final Part B API (feature/m7-ext
   581afa8): m7x_filter_slope_pad(sound handle, on) (1 = 24 dB; returns 0 when its table of 60 pads is full); the sound
   handle is the pad page view's +87BC (= the pad cell object's handle for kit pads); Multisample / Slicer / Loop: their
   sound object (Part B: mapping inferred, maybe no audible effect yet). Stubbed in m7x_stub.c. */
int m7x_filter_slope_pad(u32 sound,u32 on);
#define K_SFILTER 0x32u
u32 ui_key(u32);
typedef struct {u32 h,bits,pads,pend,snd;u16 res[2];u8 resmode;} Slope;   /* exp37: res = Band Pass Resonance 0..100 per filter (0 = stock), resmode bit f = the Width cell shows Resonance */   /* snd: Multisample / Slicer / Loop / Grain Chop: the sound handle last seen on its page */   /* pads: bit p = kit pad p at 24 dB; pend: loaded, pad cells not sent yet */
static u32 snd[64],nsnd;   /* sound handles at 24 dB (sampler family) */
static Slope tab[16];
static u32 sent_once;
static int active(void){u32 hk=0;return m7x_status(&hk)==2u&&(hk&1u);}
static int active_s(void){u32 hk=0;return m7x_status(&hk)==2u&&(hk&2u);}   /* hook 1: the sampler filter */
static Slope *find(u32 h,int make){
 for(u32 i=0;i<16;i++)if(tab[i].h==h&&h)return &tab[i];
 if(!make)return 0;for(u32 i=0;i<16;i++)if(!tab[i].h||(!tab[i].bits&&!tab[i].pend&&!tab[i].res[0]&&!tab[i].res[1]&&!tab[i].resmode)){tab[i].h=h;tab[i].bits=0;tab[i].pads=0;tab[i].pend=0;tab[i].res[0]=tab[i].res[1]=0;tab[i].resmode=0;return &tab[i];}return 0;
}
static int snd_on(u32 h){for(u32 i=0;i<nsnd;i++)if(snd[i]==h)return 1;return 0;}
static int snd_set(u32 h,u32 on){
 for(u32 i=0;i<nsnd;i++)if(snd[i]==h){if(!on){snd[i]=snd[--nsnd];m7x_filter_slope_pad(h,0);}return 1;}
 if(!on)return 1;if(nsnd>=64||!m7x_filter_slope_pad(h,1))return 0;snd[nsnd++]=h;return 1;}
/* the kit pads of a track: cb(pad, cell handle) for each pad cell (child type 1 / 2 with 73 = pad) */
#define GETP3 NFN(0x08134a70,int(*)(void*,void*,u32,void*))
static u32 pad_cell(u32 track,u32 pad){u32 c=0,h=track;
 for(u32 i=0;i<128&&CHILD(MODEL,&h,i,&c);i++){u32 ty=TYPE(MODEL,&c),p=99;if(ty!=1&&ty!=2)continue;GETP3(MODEL,&c,0x73,&p);if(p==pad)return c;}return 0;}
static void send(Slope *s){if(!s||!s->h)return;if(active())m7x_filter_slope(s->h,0);   /* exp52d: synth filters always 12 dB (stock); a saved 24 dB bit is ignored */
 if(active_s()&&s->pend){u32 left=0;for(u32 p=0;p<16;p++)if(s->pend>>p&1u){u32 c=pad_cell(s->h,p);if(c)snd_set(c,1);else left|=1u<<p;}s->pend=left|(s->pend&1u<<16);}}
/* the selected track (native project property 131 on the project object 30031AC4, as perf_ui.c track_index) */
#define PROJECT ((void*)0x30031ac4u)
#define GETP1 NFN(0x08134a70,int(*)(void*,void*,u32,void*))
static u32 cur_track(void){u32 i=0,h=0;GETP1(MODEL,PROJECT,0x131,&i);return i<8&&TRACK(MODEL,i,&h)?h:0;}
/* exp36: both filter rows of a synth page bind the SAME Cutoff cell (key CE, no node in the slot); the page view (the
   bar's parent) marks the selected tile: +2878 = 2 while Filter 1 is selected, +28B8 = 2 while Filter 2 is (measured on
   the Wavetable page, two projects, by tapping the tiles; other synth pages unverified). Neither: not a filter row. */
static int filter_of(void *slot,u32 *track){
 for(u32 k=0;k<8;k++){u8 *bar=(u8*)slot-0x38-k*0x468u;if(W(bar,0)!=0x081b5718u)continue;
  u8 *v=(u8*)W(bar,0x2c);if(!v)return -1;int f=W(v,0x2878)==2u?0:W(v,0x28b8)==2u?1:-1;if(f<0)return -1;
  *track=cur_track();return *track?f:-1;}
 return -1;
}
static int is_pad_cell(u32 track,u32 c){for(u32 p=0;p<16;p++)if(c&&pad_cell(track,p)==c)return 1;return 0;}
/* the sampler Filter cell: its sound handle = the page view's +87BC (kit: the pad cell of the selected pad - checked
   against the track's pad cells; Multisample / Slicer / Loop / Grain Chop: the sound object the page shows, which should
   be the owner +0C sound object Part B keys on - INFERRED, a plain read, no lookup that could fault; the model root's find
   slot used in a first try is empty on 1.6.8 and faulted). The one filter's slope is saved as bit 16 and, after a load,
   sent when its page shows the sound handle again (no handle is known before). 0 = none. */
static u32 sampler_cell(void *slot){
 if(!slot||B(slot,0x30)||H(slot,0x9c)!=K_SFILTER)return 0;
 for(u32 k=0;k<8;k++){u8 *bar=(u8*)slot-0x38-k*0x468u;if(W(bar,0)!=0x081b5718u)continue;u8 *v=(u8*)W(bar,0x2c);if(!v)return 0;
  u32 h=W(v,0x87bc),t=cur_track();if(!h||!t)return 0;
  if(!is_pad_cell(t,h)){Slope *s=find(t,1);if(s){if(s->snd!=h&&s->pend>>16&1u){s->snd=h;snd_set(h,1);s->pend&=~(1u<<16);}s->snd=h;}} /* the one filter */
  return h;}
 return 0;
}
/* exp36 (plan item 8): the Tracks page's BPM cell (slot 6, the project tempo, native key 8C) has Swing (the project
   swing, 8F, same settings node) as its tap variant: a tap switches the cell between them (two dots by the name, the
   active one white); back to BPM when the page is left. The native header may bind the cell again: the paint (op 18)
   binds it back to Swing while the variant is chosen. */
#define PAGE B(MODEL,0x12c)
#define SLOT_SET NFN(0x08173d7c,void(*)(void*,u32,int,u32))
#define SLOT_TITLE(s,t) NFN(0x081809de,void(*)(void*,const char*))((u8*)(s)+0x3c8,(t))
#define GETP NFN(0x08134a70,int(*)(void*,void*,u32,void*))
static u32 swing_on;
static void bind(void *slot,u32 key){u32 h=W(slot,0x34),v=0;GETP(MODEL,&h,key,&v);SLOT_SET(slot,key,(int)v,1);SLOT_TITLE(slot,key==0x8fu?"Swing":"BPM");
 B(slot,0x5c)=1;B((u8*)slot+0xa8,0x5c)=1;B((u8*)slot+0x3c8,0x5c)=1;}
static int tempo_cell(void *slot){u32 k=slot&&!B(slot,0x30)?H(slot,0x9c):0;return PAGE==2&&(k==0x8cu||k==0x8fu);}
/* exp37 (exp36 on hardware: keep the stock Band Pass "Width" and ADD a resonance): on a synth filter row in Band Pass
   (the native Width cell, key F3) a TAP switches the cell between Width and Resonance (two dots under the value, the active
   one white). Resonance (0..100 %, our own value per track and filter; 0 = stock, no resonance added) is turned on the
   same encoder (drum op 4: the encoder record is taken while the cell shows Resonance) and goes to the audio core through
   m7x_bp_res(track handle, filter, value 0..100) - Part B's M7 extension (feature/m7-ext 71e74c4). Band Pass only (the
   bar's Type cell, key D0, shows value 2 "Band Pass"; Notch also has Width: pending maintainer decision, no tap there).
   Saved per track: bento_bpres = 1 << 30 | f2 << 10 | f1. */
#define K_WIDTH 0xf3u
void m7x_bp_res(u32 track,u32 filter,u32 value);   /* m7x.c (feature/m7-ext 71e74c4): value 0..100 */
static u8 *bp_bar;                                     /* the encoder bar last painted (op 18) */
/* the Type cell (key D0) of the same bar shows Band Pass (value 2 of Low Pass / High Pass / Band Pass / Notch) */
static int band_pass(void *slot){
 for(u32 k=0;k<8;k++){u8 *bar=(u8*)slot-0x38-k*0x468u;if(W(bar,0)!=0x081b5718u)continue;
  for(u32 i=0;i<8;i++){u8 *t=bar+0x38+i*0x468;if(!B(t,0x30)&&H(t,0x9c)==0xd0u)return W(t,0x8c)==2u;}return 0;}
 return 0;
}
static int width_cell(void *slot,u32 *track){if(!slot||B(slot,0x30)||H(slot,0x9c)!=K_WIDTH||!active()||!band_pass(slot))return -1;   /* only while the M7 extension runs (as the 24 dB tap) */return filter_of(slot,track);}
static void res_send(Slope *s){if(s&&s->h)for(u32 f=0;f<2;f++)m7x_bp_res(s->h,f,s->res[f]);}
/* exp45 (decided 2 Dec: "Only Low Pass 24" as a new Type entry; High Pass / Band Pass stay 12 dB): the Type cell
   (key D0) of a synth filter row lists Low Pass · Low Pass 24 · High Pass · Band Pass · Notch. Low Pass 24 = native Low
   Pass (value 0) + this filter's 24 dB bit (m7x_filter_slope, as the exp36 Cutoff tap, which is gone for synth filters).
   The native list is never told about the extra entry: a turn up from Low Pass sets the bit and is taken; up from Low
   Pass 24 clears it and goes on to the native list (-> High Pass); a turn down from High Pass goes to the native list
   (-> Low Pass) and sets the bit (lands on Low Pass 24); down from Low Pass 24 clears it and is taken. At most one entry
   per turn record (as seqview.c op 12). Any other native type clears the bit (no High Pass 24 any more). */
static int type_cell(void *slot,u32 *track){(void)slot;(void)track;return -1;}   /* exp52d (5 Dec): the Low Pass 24 entry is off; the Type cell is the stock list again */
static u8 *lp_slot;static u32 lp_track;static int lp_f=-1;   /* a turn down from High Pass: the bit is set once native shows Low Pass */
static void bit_set(u32 t,int f,u32 on){Slope *s=find(t,on);if(!s)return;u32 b=1u<<f;if(!(s->bits&b)==!on)return;s->bits^=b;send(s);}
static int type_turn(u8 *slot,int d){
 u32 t=0;int f=type_cell(slot,&t);if(f<0)return 0;
 static int acc;acc+=d;int n=acc/12800;if(n){acc=0;}else return 1;   /* below one entry: taken, nothing moves */
 Slope *s=find(t,0);u32 nt=W(slot,0x8c),on=s&&(s->bits>>f&1u);
 if(n>0){if(nt==0&&!on){bit_set(t,f,1);B(slot+0xa8,0x5c)=1;B(slot,0x5c)=1;return 1;}
  if(nt==0&&on)bit_set(t,f,0);acc=0;return 0;}
 if(nt==0&&on){bit_set(t,f,0);B(slot+0xa8,0x5c)=1;B(slot,0x5c)=1;return 1;}
 if(nt==1){lp_slot=slot;lp_track=t;lp_f=f;}
 return 0;
}
/* op 4 (every M7 record, fx_dispatch): an encoder turn on the Width cell while it shows Resonance; 1 = taken */
int slope_turn(u32 a,u32 *rec){
 if((a&0xffffu)!=0xabu||!bp_bar||!rec||W(bp_bar,0)!=0x081b5718u||B(bp_bar,0x30))return 0;u32 i=a>>16;if(i>7)return 0;
 u8 *slot=bp_bar+0x38+i*0x468;u32 t=0;if(H(slot,0x9c)==0xd0u&&!B(slot,0x30))return type_turn(slot,(int)rec[4]);int f=width_cell(slot,&t);if(f<0)return 0;Slope *s=find(t,0);if(!s||!(s->resmode>>f&1u))return 0;
 static int acc;acc+=(int)rec[4];int steps=acc/1600;acc-=steps*1600;   /* the whole range in 160000 units, as a native percent cell */
 int v=(int)s->res[f]+steps;if(v<0)v=0;if(v>100)v=100;if((u32)v!=s->res[f]){s->res[f]=(u16)v;m7x_bp_res(t,(u32)f,(u32)v);}
 B(slot+0xa8,0x5c)=1;B(slot,0x5c)=1;return 1;
}
/* op 17: a tap on a header cell (macro_ui.c macro_bar_up, not armed, no overlay); 1 = taken */
void m7x_note(u32 kind,u32 h,u32 w);
int slope_tap(void *slot){
 /* exp46: the exp42 diagnostic line per filter-cell tap (Band Pass Width search, done) removed for space */
 if(tempo_cell(slot)){swing_on^=1u;bind(slot,swing_on?0x8fu:0x8cu);return 1;}
 {u32 t=0;int f=width_cell(slot,&t);if(f>=0){Slope *s=find(t,1);if(!s)return 0;s->resmode^=(u8)(1u<<f);
  SLOT_TITLE(slot,s->resmode>>f&1u?"Resonance":"Width");B((u8*)slot+0xa8,0x5c)=1;B(slot,0x5c)=1;return 1;}}
 {u32 h=active_s()?sampler_cell(slot):0;
  if(h){snd_set(h,!snd_on(h));B((u8*)slot+0xa8,0x5c)=1;B(slot,0x5c)=1;return 1;}}
 return 0;   /* exp45: the synth filters' 24 dB is the Type entry "Low Pass 24" (no Cutoff tap any more) */
}
/* op 18: after the native walk of an encoder bar: two dots right of the Cutoff name, "12 dB" / "24 dB" right of its value */
static u8 lab[2][0xa0] __attribute__((aligned(8)));
static void box(void *surf,int x,int y,int w,int h,u32 c){int r[4]={x,y,w,h};FILL(r,c,surf);}
/* exp37 (exp36 on hardware: the dots sat right of the name; on the Tracks page none were seen): two dots UNDER the
   value, exactly as the Playground marks of the merged Seq view (seqview.c marks, non-tight: the slot's lower strip is
   cleared, dots 14 px apart centred in the cell, the active one white) */
static void name_dots(void *surf,u8 *slot,u32 which){
 int sx=(int)W(slot,4),sy=(int)W(slot,8),sw=(int)W(slot,12);if(sw<100||sw>320)return;
 box(surf,sx,sy,sw,12,0xf1u);static const u8 dot[6]={2,4,6,6,4,2};int cx=sx+sw/2;
 for(u32 k=0;k<2;k++){int x=cx-7+(int)k*14;for(int i=0;i<6;i++)box(surf,x-dot[i]/2,sy+3+i,dot[i],1,k==which?0xf2u:0xf6u);}
}
int macro_overlay(void);   /* macro_ui.c: the macros hold the header row (exp45 Macros anywhere) */
/* exp48 (space for the Arrange view): the painting lives in the FX overlay; op 18 runs on the UI thread only */
__attribute__((used,noinline,section(".ovl.fx"),target("long-calls"))) void slope_paint_o(void *bar,void *ctx){
 if(!bar||!ctx||!W(ctx,4)||B(bar,0x30)||macro_overlay())return;   /* exp45: no tap marks / Low Pass 24 text over the macro row */void *surf=(void*)W(ctx,4);
 if(PAGE!=2)swing_on=0;
 else for(u32 i=0;i<8;i++){u8 *slot=(u8*)bar+0x38+i*0x468;if(!tempo_cell(slot))continue;
  if(swing_on!=(H(slot,0x9c)==0x8fu)){bind(slot,swing_on?0x8fu:0x8cu);B(ctx,0)=1;}name_dots(surf,slot,swing_on);}
 bp_bar=(u8*)bar;
 for(u32 i=0;i<8;i++){u8 *slot=(u8*)bar+0x38+i*0x468;u32 t=0;int f=width_cell(slot,&t);if(f<0)continue;Slope *s=find(t,0);
  u32 on=s&&(s->resmode>>f&1u);name_dots(surf,slot,on);if(!on)continue;
  /* Resonance shown: the value label gets our text (only when it differs: no render loop) and is painted again */
  char txt[12];u32 v=s->res[f];NFN(0x081890fa,int(*)(char*,u32,const char*,...))(txt,sizeof(txt),"%d%%",(int)v);
  u8 *val=slot+0xa8;u32 same=1;for(u32 k=0;k<12;k++){if(B(val,0x31+k)!=(u8)txt[k]){same=0;break;}if(!txt[k])break;}
  if(!same){L_TEXT(val,txt);B(val,0x5c)=1;}
  u32 same2=1;const char *rn="Resonance";u8 *nm=slot+0x3c8;for(u32 k=0;k<10;k++){if(B(nm,0x31+k)!=(u8)rn[k]){same2=0;break;}if(!rn[k])break;}
  if(!same2)SLOT_TITLE(slot,rn);
  int r[4]={(int)W(val,4),(int)W(val,8),(int)W(val,12),(int)W(val,16)};if(!same||!same2)L_PAINT(val,ctx,r);}
 int ac=active(),as=active_s();if(!ac&&!as)return;
 if(ac)for(u32 i=0;i<8;i++){u8 *slot=(u8*)bar+0x38+i*0x468;u32 t=0;int f=type_cell(slot,&t);if(f<0)continue;   /* exp45: Low Pass 24 */
  u32 nt=W(slot,0x8c);
  if(lp_slot==slot&&lp_f==f&&lp_track==t){if(nt==0){bit_set(t,f,1);lp_slot=0;}else if(nt!=1)lp_slot=0;}   /* down from High Pass landed */
  Slope *s=find(t,0);u32 on=s&&(s->bits>>f&1u);if(on&&nt!=0){bit_set(t,f,0);on=0;}   /* 24 dB only with Low Pass */
  const char *txt=on?"Low Pass 24":"Low Pass";u8 *val=slot+0xa8;
  if(!on){if(nt!=0||B(val,0x31+8)!=' '||B(val,0x31+9)!='2')continue;}   /* our "Low Pass 24" left after the bit went off */u32 same=1;for(u32 k=0;k<12;k++){if(B(val,0x31+k)!=(u8)txt[k]){same=0;break;}if(!txt[k])break;}
  if(same)continue;L_TEXT(val,txt);B(val,0x5c)=1;int r[4]={(int)W(val,4),(int)W(val,8),(int)W(val,12),(int)W(val,16)};L_PAINT(val,ctx,r);}
 for(u32 i=0;i<8;i++){u8 *slot=(u8*)bar+0x38+i*0x468;u32 on;
  {u32 h=as?sampler_cell(slot):0;if(!h)continue;on=snd_on(h);}   /* exp45: only the sampler Filter keeps the 12 / 24 dB tap marks */
  u8 *name=slot+0x3c8,*val=slot+0xa8;
  /* label rectangles: x from the left, y from the bottom; +58 = the rendered text width, +51 alignment (2 centre) */
  int nx=(int)W(name,4),ny=(int)W(name,8),nw=(int)W(name,12),nh=(int)W(name,16),ntw=(int)W(name,0x58);
  int vx=(int)W(val,4),vy=(int)W(val,8),vw=(int)W(val,12),vh=(int)W(val,16),vtw=(int)W(val,0x58);
  if(nw<=0||vw<=0||ntw<=0||ntw>nw||vtw<=0||vtw>vw)continue;
  int ne=B(name,0x51)==2?nx+(nw+ntw)/2:B(name,0x51)==3?nx+nw:nx+ntw;
  name_dots(surf,slot,on);
  int ve=B(val,0x51)==2?vx+(vw+vtw)/2:B(val,0x51)==3?vx+vw:vx+vtw;
  u8 *l=lab[i&1u];if(!W(l,0)){L_CTOR(l);B(l,0x55)=0xff;}
  if(B(l,0x55)!=3)L_FONT(l,3);                      /* font 3: the small Rajdhani (14) */
  B(l,0x53)=0xf6u;B(l,0x54)=0xf1u;B(l,0x56)=1;B(l,0x51)=0;B(l,0x5c)=1;L_TEXT(l,on?"24 dB":"12 dB");
  int r[4]={ve+6,vy+2,56,vh>18?18:vh};W(l,4)=(u32)r[0];W(l,8)=(u32)r[1];W(l,12)=(u32)r[2];W(l,16)=(u32)r[3];L_PAINT(l,ctx,r);
 }
}
#include "ovl.h"
void slope_paint(void *bar,void *ctx){if(ovl_use(OVL_FX))slope_paint_o(bar,ctx);}
/* persistence (track params, as the Drummer's): bento_fslope = 1 << 8 | bits; absent = 12 dB on both */
void slope_save(void *object,void *params){
 if(!object||!params)return;u32 h=W(object,0x10);Slope *s=find(h,0);if(!s)s=find(ui_key(h),0);u32 bits=s?s->bits&3u:0,pads=0,t=s?s->h:h;
 for(u32 p=0;p<16;p++){u32 c=pad_cell(t,p);if(c&&snd_on(c))pads|=1u<<p;}
 if(s&&s->snd&&snd_on(s->snd))pads|=1u<<16;   /* bit 16: the one filter of Multisample / Slicer / Loop / Grain Chop */
 else if(s&&s->pend>>16&1u)pads|=1u<<16;
 if(s&&(s->res[0]||s->res[1])){void *r=X_ATTR(params,"bento_bpres");if(r)X_SET(r,1u<<30|(u32)s->res[1]<<10|s->res[0]);}   /* exp37 */
 if(!bits&&!pads)return;
 void *a=X_ATTR(params,"bento_fslope");if(a)X_SET(a,1u<<30|pads<<8|bits);   /* bit 30 | kit pads << 8 | synth bits */
}
void slope_load(void *node,void *object){
 if(!node||!object||!W(object,0x10))return;u32 h=W(object,0x10),v=0;
 void *params=X_CHILD(node,"params"),*a=params?X_FIND(params,"bento_fslope"):0;
 Slope *s=find(h,0);
 if(a&&!X_GET(a,&v)&&(v>>30)==1u){if(!s)s=find(h,1);if(s){s->bits=v&3u;s->pend=v>>8&0x1ffffu;}}
 else if(s){s->bits=0;s->pend=0;}
 {void *r=params?X_FIND(params,"bento_bpres"):0;u32 w=0;   /* exp37: Band Pass Resonance */
  if(r&&!X_GET(r,&w)&&(w>>30)==1u){if(!s)s=find(h,1);if(s){s->res[0]=(u16)((w&1023u)>100u?100u:w&1023u);s->res[1]=(u16)((w>>10&1023u)>100u?100u:w>>10&1023u);res_send(s);}}
  else if(s){s->res[0]=s->res[1]=0;s->resmode=0;}}
 send(s);
}
/* a track was copied / loaded onto another handle (drum op 11): the slope follows and is sent again */
void slope_adopt(u32 from,u32 to){Slope *s=find(from,0);if(s){s->h=to;send(s);res_send(s);}}
/* every frame (UI thread): once the M7 extension runs, send the whole table (after boot / ext init) */
/* every frame (UI thread): once the M7 extension runs, the whole table once (after boot / ext init); then every 500 ms
   the kit pads still waiting for their cells after a load */
static u32 tick_at;
void slope_tick(void){u32 now=W((void*)0x3001fe2cu,0);
 if(!active()&&!active_s())return;
 if(!sent_once){sent_once=1;for(u32 i=0;i<16;i++)if(tab[i].h&&(tab[i].bits||tab[i].pend))send(&tab[i]);return;}
 if(now-tick_at<500u)return;tick_at=now;for(u32 i=0;i<16;i++)if(tab[i].h&&tab[i].pend)send(&tab[i]);}

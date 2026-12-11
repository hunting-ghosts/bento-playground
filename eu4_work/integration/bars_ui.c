#include "native_ids.h" /* 1.6.8 port: NKEY/NUI */
/* CH8 Bars encoder: clip length in whole bars. Turning it sets the
 * native Step Count (property 62) through the piano view's own encoder path;
 * Step Len (property 60) decides the steps per bar. The value shows the bar
 * count at or below the clip, with "+" or "-" when the clip is not exactly that.
 *
 * P10 ("set to one bar it's actually four bars"): Step Len is an index
 * into table 081A01F4, which holds the step length in quarter notes; the
 * firmware's own names for it (descriptor 60) are 8 bars, 4 bars, 2 bars,
 * 1 bar, 1/2, 1/2T, 1/4, 1/4T, 1/8, 1/8T, 1/16, 1/16T, 1/32, 1/32T, 1/64, so
 * 1/16 is index 10 (0.25 quarter). unit_q = quarters x 960, so a bar (4
 * quarters) is 3840 of these units: 16 steps at 1/16. CH8 had this right;
 * CH10 multiplied the bar by 4 on a wrong reading of the table, which made
 * "1 bar" four bars. Also ("not the right resolution") the encoder now
 * steps in whole bars, 1, 2, 3 ... up to what 256 steps allow (64 at most),
 * instead of 1, 2, 4, 8 ...
 * Registry key 177 was empty in the stock registry; preflight like other keys. */
#include "fx_shared.h"
#include "ui_native.h"
#define BARS_KEY NKEY(0x177u)
#define BAR 3840u
#define MAX_BARS 64u
static const char bars_title_text[]="Bars";
static const char *const names[MAX_BARS+1]={"Open","1","2","3","4","5","6","7","8","9","10","11","12","13","14","15","16","17","18","19","20","21","22","23","24","25","26","27","28","29","30","31","32","33","34","35","36","37","38","39","40","41","42","43","44","45","46","47","48","49","50","51","52","53","54","55","56","57","58","59","60","61","62","63","64"};
static const char *const plus[MAX_BARS]={"1+","2+","3+","4+","5+","6+","7+","8+","9+","10+","11+","12+","13+","14+","15+","16+","17+","18+","19+","20+","21+","22+","23+","24+","25+","26+","27+","28+","29+","30+","31+","32+","33+","34+","35+","36+","37+","38+","39+","40+","41+","42+","43+","44+","45+","46+","47+","48+","49+","50+","51+","52+","53+","54+","55+","56+","57+","58+","59+","60+","61+","62+","63+","64+"};
static const char *const minus[1]={"1-"};
static const u16 unit_q[15]={30720,15360,7680,3840,1920,1280,960,640,480,320,240,160,120,80,60};
const char *bars_title(void){return bars_title_text;}
const char *const *bars_names(void){return names+1;}
/* exp25 item 8: steps for a new clip of `bars` bars on the units the Bars encoder uses (Snap Mode on: 960 a step). */
/* exp33 (item 16: "shortening 4 -> 2 bars drops some notes"): with Snap Mode On (the default) a step was counted as
   960 units (a quarter note), so a 16-step clip at 1/16 read as "4" bars and every Length / New Clip value was 4x too
   short. Stock draws 16 steps at Step Len 1/16 as ONE bar with Snap Mode On (emulator screen of the stock image, 28 Nov),
   and lanes_ui.c (confirmed CH8 fix) already counts a step as the Step Len with Snap Mode On and 960 with it Off:
   the two cases were swapped here. */
/* exp34 (item 2: "1" shown while the piano roll showed 4 bars): the length is Step Count x Step Len in BOTH Snap
   Modes. Stock 1.6.8 (emulator screens of the stock image, 28 Nov) draws Step Count columns of one Step Len each with Snap
   Mode On and Off (Off: a note at 960 ticks sits 4 columns in at 1/16, 1 column in at 1/4), and the audio core loops a
   clip after Step Count x the Step Len table value whatever Snap Mode says (M7 renderer 08060644..0806071A, 1.6.8). exp33
   counted 960 per step with Snap Off: 16 steps of 1/16 read "4 bars". */
u32 bars_new_clip_steps(u32 bars,u32 snap,u32 len){(void)snap;u32 st=bars*BAR/(len<15?unit_q[len]:240u);return st<1?1:st>256?256:st;}
u32 step_unit(void *v){u32 i=W(v,0x11cd14);return i<15?unit_q[i]:240u;} /* Raw Step Len table; the lane renderer also uses this. */
#define duration_unit step_unit /* exp34: the Step Len in both Snap Modes (bars_new_clip_steps) */
static u32 max_bars(void *v){u32 m=256u*duration_unit(v)/BAR;return m<1?1:m>MAX_BARS?MAX_BARS:m;}
unsigned bars_count(void *v){return max_bars(v);}
/* Index (bars - 1) of the largest whole bar count not above the clip; rel = +1/-1 when not exact. */
u32 bars_index(void *v,int *rel){
 u32 t=W(v,0x11cd18)*duration_unit(v),b=t/BAR,m=max_bars(v);
 if(!b){*rel=-1;return 0;}if(b>m)b=m;
 *rel=t==b*BAR?0:t>b*BAR?1:-1;return b-1;
}
const char *bars_text(void *v){int rel;u32 i=bars_index(v,&rel);return rel>0?plus[i]:rel<0?minus[0]:names[i+1];}
static u32 bars_encoder_index(void *v,int *rel){
 if(!W(v,0x11cd18)){*rel=0;return 0;}
 u32 i=bars_index(v,rel);return i+1;
}
/* exp34 (item 2: the title flickered between "Length" and "Bars"): in the merged Seq view (extension) the
   descriptor itself carries the view's title and values ("Seq Len", "Open", "1 bar", "2 bars" ...: ext op 13 gives
   {title, names, merged}), so every native repaint, bars_bind and bars_tick show the same; elsewhere (Chord view) "Bars". */
#if BENTO_FW>=168
int ext_ui(u32,u32,u32,u32,u32);
#else
static int ext_ui(u32 op,u32 a,u32 b,u32 c,u32 d){(void)op;(void)a;(void)b;(void)c;(void)d;return 0;}
#endif
int bars_registry(void *v){
 u32 r=W((void*)0x30031484u,0);if(!r)return 0;void *d=(void*)(r+BARS_KEY*32);
 const u32 *x=(const u32*)ext_ui(13,(u32)v,0,0,0);u32 t=x?x[0]:0,mg=x&&x[2];
 if(H(d,0)&&W(d,4)!=(u32)bars_title_text&&(!t||W(d,4)!=t))return 0;u32 m=v?max_bars(v):MAX_BARS;
 for(u32 j=0;j<32;j++)B(d,j)=0;H(d,0)=BARS_KEY;B(d,2)=7;W(d,4)=mg?t:(u32)bars_title_text;W(d,8)=mg?x[1]:(u32)names;W(d,12)=m+1;W(d,16)=0;W(d,20)=m;return 1;
}
static const char *slot_title(void){u32 r=W((void*)0x30031484u,0);return r&&W((void*)(r+BARS_KEY*32),4)?(const char*)W((void*)(r+BARS_KEY*32),4):bars_title_text;}
/* Chord-editor and other existing callers use zero-based whole-bar indices. */
/* exp37 (exp36 / exp33: Seq Len turned down while playing changed only the display, the clip kept looping its old
   length; "1 bar" played 4 bars): the view's CF {clip, 62, steps} stores Step Count in the model and sends the audio core
   3E {CLIP handle, ...}, which its router drops (exp31: the audio core addresses a clip as TRACK handle + row). The model
   post D7 {clip, 62, steps} - what the native one-shot Step Count encoder posts - sends 3E {track handle, 62, steps, row};
   it follows the view event, so the audio core gets the length at once (its loop wraps at the next step once the step is
   past the new length, M7 08061B60). */
static void seq_len_post(void *v,u32 steps){
 u32 e[5]={NEV(0xcf),0,0x62,steps,0};NFN(0x0815a598,int(*)(void*,void*))(v,e);
 u32 clip=W(v,0x11cd00);if(clip)ui_post(0xd7u,clip,0x62u,steps);
}
void bars_set(void *v,int index){
 u32 m=max_bars(v),bars=index<0?1:(u32)index+1>m?m:(u32)index+1,steps=bars*BAR/duration_unit(v);if(!steps)steps=1;if(steps>256)steps=256;
 seq_len_post(v,steps);
}
static void bars_open_set(void *v,int index){
 if(index<=0){seq_len_post(v,0);return;}
 u32 m=max_bars(v),bars=(u32)index>m?m:(u32)index,steps=bars*BAR/duration_unit(v);if(!steps)steps=1;if(steps>256)steps=256;
 seq_len_post(v,steps);
}
/* exp23 (23 Nov): both Bars encoders (Sequence tab, Chord view) stop at the useful lengths 1, 2, 4, 8, 16, 32, 64
   (128 is beyond this control's range of 64): arriving at one of them, the next two detents in the same direction are
   swallowed, the third moves on. A turn that would jump over a stop lands on it. No stop while the clip is open or not
   a whole number of bars. The counter lives in the Playground state (no .bss here): bars<<8 | direction<<7 | count. */
extern u32 *pg_bars_word(void);
static int bars_stop(u32 b){return b&&!(b&(b-1))&&b<=64u;}
/* exp34 (item 1b: turning Length in the Seq view made the sound drop out for seconds): a quick turn down arrives
   with the native acceleration (up to 6 values per record), and every value <= 0 was taken as "Open" (Step Count 0).
   An Open clip loops after its Quant Size (M7 08060644: Step Count 0 -> length +30 = key 68 Quant Size, 08062B9A, 1.6.8),
   so only its first bar (Quant 1 bar) kept playing. Now Open comes only from exactly 1 bar, after its stop (two detents
   held, the third goes on) and only with a plain detent (native acceleration factor 1: the value arrives as exactly 0),
   never from a fast turn or a jump; a jump lands on the next stop as before. */
static void bars_open_set(void *v,int index);
void bars_turn(void *v,int want){
 int rel;u32 cur=bars_index(v,&rel)+1,*w=pg_bars_word(),m=max_bars(v);int open=!want&&cur==1u&&!rel; /* exactly one value below 1 bar: a plain detent (an accelerated turn arrives as < 0) */
 if(want<1)want=1;if((u32)want>m)want=(int)m;
 if(W(v,0x11cd18)&&!rel&&w&&((u32)want!=cur||open)){
  u32 up=(u32)want>cur;
  /* exp3m (hardware exp3l2: "back to 1 bar stays at 2 bars"): the stops hold only on the way UP (and at 1 bar on
     the way down, before Open); turning down goes straight through 2, 4, 8 ... */
  /* exp3n (hardware exp3m: "1 -> 2 bars twitches back to 1 bar twice before 2 stays"): the held detents showed the
     slot's own next value and the 10 Hz tick put the old one back - no hold on the way up any more (a fast turn still
     lands on the next stop, below); the only hold left is at 1 bar on the way down, before Open */
  if(bars_stop(cur)&&!up&&cur==1u){
   u32 key=cur<<8|up<<7,n=(*w&0x7fffff80u)==key?(*w&0x7fu)+1u:1u;
   if(n<3u){*w=key|n|0x80000000u;return;} /* held; bit 31: put the clip's value back on the encoder (bars_tick) */
   if(open){*w=0;bars_open_set(v,0);return;}
   want=(int)(up?cur+1:cur-1);
  }else for(u32 b=up?cur+1:cur-1;b!=(u32)want;b=up?b+1:b-1)if(bars_stop(b)){want=(int)b;break;}
 }
 if(w)*w=0;
 bars_set(v,want-1);
}
/* The encoder slot counts on by itself after the event, so a held turn would show a number the clip does not have:
   the 10 Hz tick puts the clip's own value back (workflow_ui.c nav_tick). */
void bars_tick(void){
 u32 *w=pg_bars_word();if(!w||!(*w&0x80000000u))return;*w&=0x7fffffffu;
 extern void *piano_current_view(void);extern int chord_view_visible(void);void *v=piano_current_view();if(!v||B((void*)0x30024b00u,0x12c)!=0x17)return;
 int rel;u32 cur=bars_index(v,&rel)+1,value=chord_view_visible()?cur-1:cur;
 for(u32 slot=0;slot<8;slot++)if(H(v,0x11bcc0+slot*2)==BARS_KEY){W(v,0x11bcd0+slot*4)=value;ui_slot((u8*)v+0x55f0+0x38+slot*0x468,BARS_KEY,(int)value,slot_title());}
}
/* Bind one encoder slot of the piano bar to Bars (after the native header). */
void bars_bind(void *v,u32 slot){
 if(slot>7||!bars_registry(v))return;int rel;u32 value=bars_encoder_index(v,&rel);void *bar=(u8*)v+0x55f0,*s=(u8*)bar+0x38+slot*0x468;
 H(v,0x11bcc0+slot*2)=BARS_KEY;W(v,0x11bcd0+slot*4)=value;W(v,0x11bca0+slot*4)=W(v,0x11cd00);
 NFN(0x08170656,void(*)(void*,u32,const char*))(bar,slot,0);ui_slot(s,BARS_KEY,(int)value,slot_title());
 if(rel)NFN(0x08170656,void(*)(void*,u32,const char*))(bar,slot,bars_text(v));
}
/* Sequence tab (view +125DAC == 1): Bars goes right of Step Count (slot 5).
   Index zero is Open, matching native Step Count's open-length setting. */
void bars_header(void *v){if(B(v,0x125dac)==1&&!H(v,0x11bcc0+4*2))bars_bind(v,4);}
int bars_event(void *v,void *e){
 if(H(e,0)!=EV171(0xcf)||W(e,8)!=BARS_KEY)return 0;
 extern int chord_view_visible(void);
 int x=(int)W(e,12);if(chord_view_visible()){x++;if(x<1)x=1;}bars_turn(v,x); /* exp34: Open only through bars_turn (item 1b), never in the Chord view (as before) */
 NFN(0x081599bc,void(*)(void*))(v);return 1;
}

/* exp30 (26 Nov) merged Seq view of the piano page (Seq + Auto, one encoder row, Lane Off..D, Length, Quant): in
 * the SD-card extension (tools/ext/port/seqview.c, hook 7); without ext.bin the native Seq and Auto tabs stay. */
int seq_merged(void *v){return ext_ui(0,(u32)v,0,0,0);}
void seq_merged_header(void *v){ext_ui(1,(u32)v,0,0,0);}
int seq_merged_event(void *v,void *e){return ext_ui(2,(u32)v,(u32)e,0,0);}
int seq_merged_length_slot(void *v,void *slot){return ext_ui(3,(u32)v,(u32)slot,0,0);}
int seq_merged_length_tap(void *v){return ext_ui(4,(u32)v,0,0,0);}
int seq_merged_paint(void *v,void *paint){return ext_ui(5,(u32)v,(u32)paint,0,0);}
int seq_merged_event_turn(void *v,int delta){return ext_ui(12,(u32)v,(u32)delta,0,0);} /* exp33: the Lane Off Event encoder (item 15) */

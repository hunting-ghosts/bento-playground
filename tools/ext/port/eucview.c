/* exp43 (2 Dec 2026: "i want the melodic euclid design in my actual firmware", from the online demo): the melodic
 * Euclid page as four rows instead of the piano-roll grid. The header (Row, Note, Length, Hits, Rotate, Gate, Vel Mode,
 * Vel Depth) and the encoders stay native (melodic_eu.c); this file only draws the grid area and maps taps to rows.
 *   row  = "Row n" + its note on the left, then the steps: a hit = a block in the track colour, as long as its Gate
 *          (one line) / a square (two lines), an empty step = a dot; 17..32 steps continue on a second line inside the row
 *; a white mark where the row ends (< 16 / < 32, rows with hits); the row's playhead = a white frame;
 *   exp43b (2 Dec): bar lines every 4 steps as in the Stepper; an empty row shows 16 dots and no end mark;
 *          a hit's brightness = its velocity after Vel Mode / Vel Depth (like the Stepper's Vel row);
 *   the selected row = two open-sided white lines (Playground selection); a row without hits shows "Off".
 * Resident (eu4_work/integration): lane_paint ext op 31 (grid, ctx, EuRows*), grid touches op 32 (grid, point | 0).
 * Drawing lives in the overlay OVL_EUC (ovl.c); the labels stay in the extension's .bss. GPL-3.0-or-later. */
#include "ext_api.h"
#include "ovl.h"
typedef struct {u32 pattern,velocity;} EuPad;
typedef struct {EuPad pads[16];u8 pitch[16];u32 mel,step,row,owner;} EuRows;   /* = lanes_ui.c */
#define W(p,o) (*(volatile u32*)((u8*)(p)+(o)))
#define B(p,o) (*(volatile u8*)((u8*)(p)+(o)))
#define MODEL ((void*)0x30025300u)
#define FILL NFN(0x08168d62,void(*)(void*,u32,void*))
#define COLOUR NFN(0x08142a04,u32(*)(u32))
#define TRACK NFN(0x08134dbc,int(*)(void*,u32,u32*))
#define L_CTOR NFN(0x08180940,void(*)(void*))
#define L_FONT NFN(0x08180990,void(*)(void*,u32))
#define L_TEXT NFN(0x081809de,void(*)(void*,const char*))
#define L_PAINT NFN(0x081805c8,void(*)(void*,void*,void*))
#define GREY 0xb6u
#define WHITE 0xf2u
#define DOT 0x76u
#define BG 0xf1u
#define ROWS 4
#define Y0 120          /* the first row's centre (screen y from the top) */
#define RH 78           /* row pitch */
#define X0 196          /* step 1's left edge */
#define CW 67           /* step pitch */
static u8 lab[ROWS*2+1][0xa0] __attribute__((aligned(8)));   /* "Row n" and the note of each row (state stays out of the overlay) */
static void *SURF;

#pragma clang section text=".ovl.euc" rodata=".ovl.euc.ro"
#pragma clang attribute push (__attribute__((target("long-calls"))), apply_to=function)
static void box(int x,int top,int w,int h,u32 c){if(w>0&&h>0){int r[4]={x,480-top-h,w,h};FILL(r,c,SURF);}}
static void dot(int cx,int cy){box(cx-2,cy-1,4,2,DOT);box(cx-1,cy-2,2,4,DOT);}
static void text(void *ctx,u32 i,int x,int top,int w,const char *s,u32 colour,u32 align){
 u8 *l=lab[i];if(!W(l,0)){L_CTOR(l);B(l,0x55)=0xff;}if(B(l,0x55)!=1)L_FONT(l,1);
 if(B(l,0x53)!=(u8)colour||B(l,0x51)!=(u8)align||W(l,12)!=(u32)w)B(l,0x5c)=1;
 B(l,0x53)=(u8)colour;B(l,0x54)=BG;B(l,0x56)=1;B(l,0x51)=(u8)align;L_TEXT(l,s);
 int r[4]={x,480-top-24,w,24};W(l,4)=(u32)r[0];W(l,8)=(u32)r[1];W(l,12)=(u32)r[2];W(l,16)=(u32)r[3];L_PAINT(l,ctx,r);
}
static u32 vh(u32 x){x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;return x^(x>>16);}
/* = eu4_work/integration/velocity.h velocity_value: the Vel Mode shapes a hit's velocity (first loop, random modes with the
   seed the one-shot Euclid view uses) - shown as brightness (2 Dec) */
static u32 vel(u32 base,u32 mode,u32 depth,u32 hit,u32 hits,u32 step,u32 seed){
 if(base<1)base=100;if(base>127)base=127;if(!mode||!depth)return base;if(depth>100)depth=100;int shape=0;
 if(mode==1)shape=hit%2?-100:100;else if(mode==2||mode==3)shape=hit%(mode==2?3:4)?-100:100;else if(mode==4)shape=step%4?-100:100;
 else if(mode==5||mode==6){if(hits)hit%=hits;shape=hits>1?(int)(hit*200/(hits-1))-100:0;if(mode==6)shape=-shape;}
 else if(mode==7){if(hits)hit%=hits;u32 ph=hits>1?hit*200/hits:50;shape=ph<=100?(int)ph*2-100:300-(int)ph*2;}
 else if(mode==8)shape=(int)(vh(seed^hit)%61)-30;else if(mode==9)shape=vh(seed^hit)%4?-40:100;
 int range=shape>=0?127-(int)base:(int)base-1,r=(int)base+range*shape*(int)depth/10000;return r<1?1u:r>127?127u:(u32)r;
}
static int hit(u32 step,u32 steps,u32 hits,u32 rot){return steps&&hits<=steps&&step<steps&&(((step+steps-rot%steps)%steps)*hits)%steps<hits;}   /* = euclidean.c eu_hit */
static const char nn[12][3]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
static void note(char *d,u32 p){const char *n=nn[p%12];while(*n)*d++=*n++;int o=(int)p/12-1;if(o<0){*d++='-';o=-o;}*d++=(char)('0'+o);*d=0;}   /* C3 = 48 */
/* exp52: "Not a Euclid clip" and the rewrite prompt (seqview.c euc_gate), the Stepper / Drummer prompt look */
#include "claim_ui.h"   /* exp52d */
extern u32 euc_ask,euc_grant,euc_ev[5];extern void *euc_v;int euc_foreign(void*);
#define PIANO_EVENT NFN(0x0815c304,int(*)(void*,void*))
static void ct(void *ctx,u32 i,int x,int top,int w,int h,const char *t,u32 c,u32 al){(void)h;text(ctx,i,x,top,w,t,c,al);}
static void cb(int x,int top,int w,int h,u32 c){box(x,top,w,2,c);box(x,top+h-2,w,2,c);box(x,top,2,h,c);box(x+w-2,top,2,h,c);}
static void cc(int top){(void)top;box(0,64,1280,365,BG);}
__attribute__((used,noinline)) void euc_draw(void *ctx,const EuRows *in){
 SURF=(void*)W(ctx,4);u32 tc=0xa;for(u32 t=0;t<8;t++){u32 h=0;if(TRACK(MODEL,t,&h)&&h==in->owner){tc=COLOUR(t)&15u;break;}}
 box(0,64,1280,365,BG);
 for(int q=1;q<4;q++)box(X0+q*4*CW,Y0-RH/2+4,1,ROWS*RH-8,0x56u);   /* bar lines as in the Stepper (2 Dec) */
 for(u32 k=0;k<ROWS;k++){
  EuPad p=in->pads[k];u32 len=(p.pattern&255u)+1u,hits=(p.pattern>>8)&511u,rot=(p.pattern>>17)&255u,g=(p.velocity>>24)&63u;
  if(!hits&&len<2u)len=16u;   /* an empty row shows its 16 dots (2 Dec) */
  if(len>32u)len=32u;u32 gs=g?(g+3u)/4u:1u,sel=k==in->row,two=len>16u;int y=Y0+(int)k*RH,hh=two?16:28;
  char t[8]={'R','o','w',' ',(char)('1'+k),0};text(ctx,k,20,y-12,110,t,sel?WHITE:GREY,0);
  if(hits){char n[8];note(n,in->pitch[k]);text(ctx,ROWS+k,100,y-12,80,n,WHITE,3);}else text(ctx,ROWS+k,100,y-12,80,"Off",GREY,3);
  for(u32 s=0;s<len;s++){int cx=X0+(int)(s&15u)*CW+CW/2,cy=two?y-12+(int)(s>>4)*24:y;
   if(hits&&hit(s,len,hits,rot)){u32 span=two?1u:(gs<16u-s?gs:16u-s),rank=0;for(u32 j=0;j<s;j++)rank+=(u32)hit(j,len,hits,rot);
    u32 v=vel(p.velocity&127u,(p.velocity>>8)&15u,(p.velocity>>16)&127u,rank,hits,s,vh(in->pitch[k]*0x9e3779b9u)),sh=4u+v*11u/127u;
    box(cx-14,cy-hh/2,two?28:(int)span*CW-38,hh,sh<<4|tc);}
   else dot(cx,cy);}
  if(hits&&len%16u){int ly=two?y-12+24:y;box(X0+(int)(len%16u)*CW,ly-hh/2-2,2,hh+4,WHITE);}
  if(in->step!=~0u&&hits){u32 s=in->step%len;int x=X0+(int)(s&15u)*CW+14,cy=two?y-12+(int)(s>>4)*24:y,h=hh+10;
   box(x,cy-h/2,38,1,WHITE);box(x,cy+h/2-1,38,1,WHITE);box(x,cy-h/2,1,h,WHITE);box(x+37,cy-h/2,1,h,WHITE);}
  if(sel){box(8,y-34,1264,1,WHITE);box(8,y+34,1264,1,WHITE);}
 }
 if(euc_ask){static const ClaimGfx g={ct,cb,cc};claim_draw(ctx,CLAIM_REWRITE,"Euclid",&g);return;}
 {void *pv=(void*)W((void*)0x300366e8u,0x2c);if(pv&&W(pv,0)==0x081a1678u&&euc_grant!=W(pv,0x11cd00)&&euc_foreign(pv))text(ctx,ROWS*2,0,400,1280,"Not a Euclid clip",GREY,2);}
}
__attribute__((used,noinline)) int euc_row(void *pt){
 if(euc_ask){if(W(pt,0)>1280u)return -1;int a=claim_touch(CLAIM_REWRITE,W(pt,0),480u-W(pt,4));if(a<0)return -1;euc_ask=0;
  if(a==CLAIM_A_REWRITE&&euc_v){u32 ev[5];for(u32 i=0;i<5;i++)ev[i]=euc_ev[i];euc_grant=W(euc_v,0x11cd00);PIANO_EVENT(euc_v,ev);}
  else if(euc_v)NFN(0x0815b730,void(*)(void*))(euc_v);   /* Cancel: the header shows the row's real values again */
  if(euc_v)B((u8*)euc_v+0x38,0x4f0)=1;return -1;}int y=480-(int)W(pt,4);   /* native points count from the bottom */
 for(u32 k=0;k<ROWS;k++){int cy=Y0+(int)k*RH;if(y>=cy-RH/2&&y<cy+RH/2)return (int)k+1;}return -1;}
#pragma clang attribute pop
#pragma clang section text="" rodata=""

/* resident: lanes_ui.c lane_paint op 31, melodic_eu.c grid touches op 32 (point 0 = up / move: swallow) */
int euc_row(void*);
int euc_ui(u32 op,u32 a,u32 b,u32 c,u32 d){
 (void)d;
 if(op==31){if(!ovl_use(OVL_EUC))return 0;euc_draw((void*)b,(const EuRows*)c);return 1;}
 if(op==32){if(!b)return ovl_have(OVL_EUC)?-1:0;if(!ovl_use(OVL_EUC))return 0;return euc_row((void*)b);}
 (void)a;return 0;
}

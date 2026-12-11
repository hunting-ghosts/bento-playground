/* exp51 (3 Dec 2026; online demo ui50.js msPage, scope narrowed by the owner the same day): the Multisample
 * Dashboard (INST page 8, view class 081A14EC) keeps EVERYTHING native - header rows, footer, burger, encoders - except
 * its graph area:
 *   - the sample tile is twice as wide (x 6..636), the Envelope and LFO tiles share the rest (640..956, 960..1278);
 *   - Beat Sync and Restart move INTO the LFO tile and are drawn as the Playground switch (pg_switch, switch style A)
 *     with the native button's own caption above it; a tap still goes to the native button (it toggles the native value).
 * How (extension only, no firmware change): the view's own native children are moved (their rectangles in RAM), never
 * replaced - the native widgets keep drawing the real values (sample, envelope, LFO) and keep their touch handling.
 *   - The native sample widget (class 081B6950) renders its zones into 320-px off-screen surfaces (08185200: fixed width
 *     0x140), so it cannot simply be made wider: it keeps a 314-px rectangle and its paint is wrapped - before the native
 *     paint the tile is folded back (every second screen column, i.e. exactly what the native drew last time), after it
 *     every column is doubled into the 628-px tile. Folding + doubling is the identity on an unchanged picture, so a
 *     partial native redraw stays right. On the panel a screen column is one 480-byte framebuffer row (glass[Y][X] =
 *     fb[1279-X][Y], device168.screen), so both are row copies.
 *   - The two buttons (class 081B4DCC) get a RAM copy of their vtable with paint (slot 1) = the switch + caption; their
 *     native caption child (+3C) is hidden (flag 2 = by us); hit test, tick and events stay native (lit = +AC).
 * Every override checks that the widget still has OUR rectangle; a rectangle the native code set to anything else (e.g.
 * another tab) is left alone and painted natively. The layout is applied only over the exact native dashboard rectangles.
 * Resident: drummer_view.c op 1 (every frame) -> msd_tick; the vtable slots below. Code in overlay OVL_MSD.
 * GPL-3.0-or-later. */
#include "ext_api.h"
#include "ovl.h"
#define W(p,o) (*(volatile u32*)((u8*)(p)+(o)))
#define H(p,o) (*(volatile u16*)((u8*)(p)+(o)))
#define B(p,o) (*(volatile u8*)((u8*)(p)+(o)))
#define MODEL ((void*)0x30025300u)
#define ROOT ((u8*)0x300366e8u)
#define VIEW_VT 0x081a14ecu
typedef short s16;
int msd_o(u32 op,void *a,void *b);
/* resident (.bss in SDRAM): the vtable copies, the caption labels (8-byte aligned, exp49b) */
u32 msd_vt_w[20],msd_vt_b[20];   /* [0..1] = the ABI words before a vtable (offset to top, type info: 0), the vtable from [2] */
u8 msd_lab[2][0xa0] __attribute__((aligned(8)));
void *msd_surf;
u32 msd_zsum;   /* exp3o: the sample zones' loaded / pending flags at the last frame */
u32 mq_t(void);void mq_add(u32,u32);
void msd_wpaint(void *w,void *c){u32 t0=mq_t();int m=ovl_use(OVL_MSD)&&msd_o(1,w,c);NFN(0x08185a78,void(*)(void*,void*))(w,c);if(m&&ovl_use(OVL_MSD))msd_o(2,w,c);mq_add(3,t0);}   /* exp3o: timed (Q_WAVE) */
void msd_bpaint(void *b,void *c){if(!(ovl_use(OVL_MSD)&&msd_o(3,b,c)))NFN(0x0816c9c4,void(*)(void*,void*))(b,c);}
void msd_tick(void){if(B(MODEL,0x12c)!=8u)return;void *v=(void*)W(ROOT,0x2c);if(v&&W(v,0)==VIEW_VT&&ovl_use(OVL_MSD))msd_o(0,v,0);}

#pragma clang section text=".ovl.msd" rodata=".ovl.msd.ro"
#pragma clang attribute push (__attribute__((target("long-calls"))), apply_to=function)
#define FILL NFN(0x08168d62,void(*)(void*,u32,void*))
#define L_CTOR NFN(0x08180940,void(*)(void*))
#define L_FONT NFN(0x08180990,void(*)(void*,u32))
#define L_TEXT NFN(0x081809de,void(*)(void*,const char*))
#define L_PAINT NFN(0x081805c8,void(*)(void*,void*,void*))
void pg_switch(void *surf,int x,int top,int on);   /* playground_ui.c (firmware ui.elf): switch style A, 45 x 21 */
#define GREY 0xb6u
#define BG 0xf1u
/* widgets of the view (offsets from the view, 1.6.8, measured in the emulator: test_msdash.py) */
enum {N_WID=14};
#ifdef EXT_FW171
/* p171 s17 (hardware exp3j: the INST sample page showed the native dashboard): every child moved by +0xC0 in 1.7.1
   (constructor 0815C3EC vs 1.6.8 081554A4); the translation table moved all but the frame at +8000 (a round number it
   does not map) -> +80C0, written in decimal so that no table entry rewrites it. Class check of w[9] failed -> no layout. */
static const u16 off[N_WID]={0x80b4,0x8124,0x8194, 0x8204,0x8244,0x8284, 0x71c0,0x710c,0x715c, 32960,0x803c,0x8078, 0x7e60,0x7f30};
#else
static const u16 off[N_WID]={0x80b4,0x8124,0x8194, 0x8204,0x8244,0x8284, 0x71c0,0x710c,0x715c, 0x8000,0x803c,0x8078, 0x7e60,0x7f30};
#endif
static const u32 cls[N_WID]={0x081b64a0,0x081b64a0,0x081b64a0, 0x081b5ce8,0x081b5ce8,0x081b5ce8, 0x081b6950,0x081b4bf8,0x081b6190,
 0x081b4d8c,0x081b4d8c,0x081b4d8c, 0x081b4dcc,0x081b4dcc};
/* {x, y (from the bottom), w, h}: native dashboard, then ours */
static const s16 nat[N_WID][4]={{6,50,318,216},{324,50,318,216},{642,50,318,216}, {6,50,318,216},{324,50,318,216},{642,50,318,216},
 {6,78,318,188},{324,78,318,188},{642,78,318,188}, {6,78,318,188},{324,78,318,188},{642,78,318,188}, {961,205,158,61},{1119,205,159,61}};
/* exp3w (9 Dec: waveform back to the stock size - load, blurred native loading picture): the tiles keep the NATIVE
   rectangles (no wide sample tile, no fold / double); only Beat Sync / Restart keep the switch drawing, at their native place */
static const s16 our[N_WID][4]={{6,50,318,216},{324,50,318,216},{642,50,318,216}, {6,50,318,216},{324,50,318,216},{642,50,318,216},
 {6,78,318,188},{324,78,318,188},{642,78,318,188}, {6,78,318,188},{324,78,318,188},{642,78,318,188}, {961,205,158,61},{1119,205,159,61}};
static int is(void *w,const s16 *r){return (int)W(w,4)==r[0]&&(int)W(w,8)==r[1]&&(int)W(w,12)==r[2]&&(int)W(w,16)==r[3];}
static void box(int x,int top,int w,int h,u32 c){if(w>0&&h>0){int r[4]={x,480-top-h,w,h};FILL(r,c,msd_surf);}}
static u8 *row(void *s,int x){return (u8*)W(s,0)+(u32)(1279-x)*480u;}   /* screen column x */
static void cp(u8 *d,const u8 *s,int n){for(int i=0;i<n;i++)d[i]=s[i];}
__attribute__((used,noinline)) int msd_o(u32 op,void *a,void *b){
 if(!op){   /* every frame on page 8: our layout over the native dashboard rectangles, the two vtables */
  u8 *v=(u8*)a;void *w[N_WID];int ch=0;
  u32 vw=(u32)(msd_vt_w+2),vb=(u32)(msd_vt_b+2);
  for(u32 i=0;i<N_WID;i++){w[i]=v+off[i];u32 t=W(w[i],0);if(t!=cls[i]&&!(i==6&&t==vw)&&!(i>=12&&t==vb))return 0;}
  if(!msd_vt_w[3]){for(u32 i=0;i<20;i++){msd_vt_w[i]=W((void*)0x081b6948u,4*i);msd_vt_b[i]=W((void*)0x081b4dc4u,4*i);}   /* 14 / 17 slots used */
   msd_vt_w[3]=(u32)msd_wpaint;msd_vt_b[3]=(u32)msd_bpaint;}
  for(u32 i=0;i<N_WID;i++)if(is(w[i],nat[i])&&!is(w[i],our[i])){int r[4];for(u32 k=0;k<4;k++)r[k]=our[i][k];((void(*)(void*,int*))W(W(w[i],0),0x20))(w[i],r);ch=1;}   /* the widget's own set-rectangle (vtable slot 8: the LFO / frames / buttons derive inner rectangles there) */
  if(W(w[6],0)==0x081b6950u)W(w[6],0)=vw;
  for(u32 i=12;i<14;i++)if(W(w[i],0)==0x081b4dccu)W(w[i],0)=vb;
  for(u32 i=12;i<14;i++){u8 *l=(u8*)w[i]+0x3c;int o=is(w[i],our[i]);if(o&&!B(l,0x30))B(l,0x30)=2;else if(!o&&B(l,0x30)==2)B(l,0x30)=0;}   /* the native caption child: hidden (2 = by us) while ours draws it */
#ifdef EXT_FW171
  /* exp3o (coordinator, hardware exp3n photos 0013_07 / 0043_08: the sample tile stayed black): the native widget renders its
     zones when they have loaded (1.7.1 paint 08191530: 24 zone records, stride 0x28, +0x60 present, +0x61 pending) but
     nothing asks for a repaint when a zone finishes loading - a change of these flags repaints the page once */
  {u32 z=0;for(u32 i=0;i<24;i++){u8 *r=(u8*)w[6]+i*0x28u;z=z*3u+B(r,0x60)+2u*B(r,0x61);}if(z!=msd_zsum){msd_zsum=z;ch=1;}}
#endif
  if(ch)B(ROOT,0x210)=1;   /* full repaint (root header flag, as its apply does) */
  return 1;
 }
 void *s=b?(void*)W(b,4):0;
 if(!s||H(s,4)!=480u||H(s,6)!=1280u||B(s,0xe)!=1u)return 0;   /* the 8-bit panel surface only */
 msd_surf=s;
 if(op==1||op==2)return 0;   /* exp3w: stock-size sample tile, no fold / double */
 if(0){
  if(!is(a,our[6]))return 0;int x=our[6][0],h=our[6][3],top=480-our[6][1]-h,n=our[6][2];
  if(op==1)for(int i=1;i<n;i++)cp(row(s,x+i)+top,row(s,x+2*i)+top,h);
  else for(int i=n-1;i>=0;i--){const u8 *q=row(s,x+i)+top;cp(row(s,x+2*i+1)+top,q,h);if(i)cp(row(s,x+2*i)+top,q,h);}
  return 1;
 }
 if(op==3){   /* Beat Sync / Restart: caption + switch */
  u32 k=is(a,our[12])?0u:is(a,our[13])?1u:2u;if(k>1u)return 0;
  const s16 *r=our[12+k];int x=r[0],top=480-r[1]-r[3];box(x,top,r[2],r[3],BG);
  u8 *l=msd_lab[k];if(!W(l,0)){L_CTOR(l);B(l,0x55)=0xff;}if(B(l,0x55)!=0)L_FONT(l,0);
  B(l,0x53)=GREY;B(l,0x54)=BG;B(l,0x56)=1;B(l,0x51)=2;L_TEXT(l,(const char*)a+0x3c+0x31);   /* the native button's own caption */
  int q[4]={x,480-top-26,r[2],26};for(u32 j=0;j<4;j++)W(l,4+4*j)=(u32)q[j];L_PAINT(l,b,q);
  pg_switch(s,x+r[2]/2-22,top+31,B(a,0xac)!=0);
  return 1;
 }
 return 0;
}
#pragma clang attribute pop
#pragma clang section text="" rodata=""

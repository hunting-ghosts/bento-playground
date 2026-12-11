/* P168 exp8 (FX views; run 16 rework to design/native/native_modfx.png and native_sendfx.png): the FX button views
 * "Mod FX | Send FX | XY Pads". 1.6.8 only.
 *
 * This directory is not translated by tools/port/make_tree.py: every native address here is a 1.6.8 address
 * (docs/port-1.6.8/FXVIEWS_PROGRESS.md has the evidence). The 1.6.1 build compiles an empty unit.
 *
 * The native FX Settings page (model page 0B, view ctor 08149014, vtable 081A0A20) is one SectionGroup
 * (view+9180) with the sections Mod FX (0), Delay (1), Reverb (2) and, in Shimmer mode, Shimmer (3); native Up/Down
 * move the active section (+39C). The views are projections of that one native page, no new parameters:
 *   Mod FX view  = the Mod FX section only: its native encoder row at the top in the thin frame, NO effect list
 *                  (correction 13 Nov: Left/Right switch the type, shown only in encoder 1 and the picture),
 *                  a full-width picture computed live from the native values (type, amount, rate, feedback,
 *                  distortion; see modfx_picture), 8 track toggles just above the footer that switch the native
 *                  track output "1" <-> "1 w/ Mod FX" (key 2D), with the track names at the native 24 px;
 *   Send FX view = Delay row at the top, Reverb row right under it (exp25; was above the footer), Shimmer (when
 *                  present) two cells on encoders 7/8 over the right of the pictures (exp25, keys moved by fxv_168.py),
 *                  "Delay"/"Reverb" titles over the picture area; the native active-section frame and Up/Down
 *                  (the v3 delay/reverb pictures are a later run);
 *   XY Pads      = the native XY page 0C.
 * The rows are moved after every native layout (tick): the bar subtree is shifted, the frame follows the active row.
 * State: 240416BC = 'FV' << 16 | pending section + 1 (bits 8-9) | shown view (bit 0: 0 Mod FX, 1 Send FX);
 *        240416B8 = hash of the values the Mod FX picture/toggles show (a change asks for a full repaint). Both in
 *        the unused tail of the Track FX mailbox line (FxMail ends at +26C, XY uses +26C..+277). M4 only; absent
 *        tag = Mod FX view.
 * GPL-3.0-or-later. */
#include "../native_ids.h"
#include "../fx_shared.h"
#include "../ui_native.h"
#if BENTO_FW>=168
#define FV W((void*)0x240416bcu,0)
#define FV_SEEN W((void*)0x240416b8u,0)  /* hash of the picture values + track outputs last shown */
#define FV_TAG 0x46560000u
#define SG(v) ((u8*)(v)+0x9180u)
#define BAR(g,i) ((u8*)W(g,0x34u+4u*(i)))
#define TITLE(g,i) ((u8*)(g)+0x44u+(i)*0x70u)
#define CELL(bar,c) (int)W(bar,0x38u+(c)*0x468u+0xa0u)
#define HIDE(w,h) B((w),0x30)=(u8)(h)
#define TABS ((u8*)0x300366e8u+0xa44u+0xceu) /* root tab widgets, +CE: left divider (fx_nav sets it back) */
#define TRACK_HANDLE(t,h) NFN(0x08134dbc,u32(*)(void*,u32,u32*))(MODEL,t,h)
#define PIC_X 256 /* run 21 (choice B): centred, 60 % of the width */
#define PIC_W 768
#define PIC_TOP 92
#define PIC_H 216
#define PIC_MID (PIC_TOP+PIC_H/2)
#define SQ_TOP 334
int header_fixed_tab(void*,unsigned,unsigned,const char*,int);
u32 *native_fx_view_slot(int);
void pg_text(void*,u32,int,int,int,const char*,u32);
void pg_curve(void*,int,int,int,const short*,u32);
static u32 fv(void){u32 w=FV;return (w&0xffff0000u)==FV_TAG?w:FV_TAG;}
static u32 modview(void *g){return !(W(g,0x39c)&3u);} /* native active section 0 = Mod FX */
static __attribute__((unused)) u32 type_sel(void *g){return ((u32)CELL(BAR(g,0),0)+2u)%3u;} /* native type 1/2/0 -> Chorus/Phaser/Flanger 0/1/2 */
static const char *const tab_name[3]={"Mod FX","Send FX","XY Pads"};
/* Footer (mixing-desk order, right-aligned, no dividers): Mod FX | Send FX | XY Pads (ids 1066..1068). */
int fxv_toolbar(void *out,u32 page){
 u32 sel=page==0x0cu?2u:fv()&1u,c=0;
#if BENTO_FW==171
 /* p171 s15 (FX footer as in the 1.6.8 line): 1.7.1's template adds X/Y Grid and FX Settings in slots 0..2 - hidden */
 for(u32 i=0;i<3;i++){u8 *r=(u8*)out+NOFF_HDR(0x74u)+i*48u;for(u32 j=0;j<48u;j++)if(r[j]!=(j==0x20u)){r[j]=(u8)(j==0x20u);c=1;}}
#endif
 for(u32 i=0;i<3;i++){c|=(u32)header_fixed_tab(out,3+i,0x1066u+i,tab_name[i],sel==i);B(TABS,(3+i)*0xd0u)=(u8)(i>0);} /* run 21: dividers between the toggles, always */
 /* Run 21: the footer label shows the selected track's name in its colour (native size), not "FX". */
 {u32 t=NFN(0x0812eb68,u32(*)(void*,u32))((u8*)0x30025304u,0x131),h=0;char name[32];name[0]=0;u8 *lab=(u8*)0x300366e8u+0x254u;
  if(t<8&&W((void*)0x30025300u,0)){TRACK_HANDLE(t,&h);if(h&&ui_type(&h))ui_name(&h,name);} /* a project is loaded and the track resolves */
  if(name[0]){u32 i=0;for(;i<31&&name[i];i++)B(out,i)=(u8)name[i];B(out,i)=0;
   (void)lab;}
  else W(out,0)=0x5846u;}
 return (int)c;
}
/* c = 0 Mod FX, 1 Send FX, 2 XY Pads (footer taps 1066..1068 via native_fx_event), 3 = FX button (the next view). */
int fxv_go(void *m,u32 c){
 u32 page=B(m,0x12c);if(c>3||(page!=0x0bu&&page!=0x0cu))return 0;
 if(c==3)c=page==0x0cu?0:(fv()&1u)?2:1;
 u32 *last=native_fx_view_slot(1),to=c==2?0x0cu:0x0bu;if(last)*last=to;
 if(c<2)FV=(fv()&~0x301u)|(c+1u)<<8|c; /* pending section: Mod FX = 0, Send FX = Delay (1) */
 NFN(0x08143d44,void(*)(void*,u32,u32,u32,u32))(m,to,0,0,0);return 1;
}
static void setrect(void *w,int x,int top,int width,int h){int r[4]={x,480-top-h,width,h};((void(*)(void*,int*))W(W(w,0),0x20))(w,r);}
/* Move a widget subtree down by 'down' screen pixels (rects are bottom-up; children +18, siblings +20). */
static void shift(u8 *w,int down){W(w,8)-=(u32)down;for(u8 *c=(u8*)W(w,0x18);c;c=(u8*)W(c,0x20))shift(c,down);}
static int row_top(u32 i,u32 mod){return mod||i==1?5:i==2?80:i==3?150:272;} /* exp25 item 13 (mockup /tmp/sfx/mk.py): Reverb right under Delay, Shimmer (two cells, right) over the pictures */ /* run 21 (item 10a): top row names at the native ink y 11 */ /* first cell top: Delay top, Reverb above the footer */
static u32 outputs(void){u32 bits=0;for(u32 t=0;t<8;t++){u32 h=0,v=9;TRACK_HANDLE(t,&h);if(h)ui_get(&h,0x2du,&v);bits|=(v>1?2u:v)<<2*t;}return bits;}
static u32 seen(void *g,u32 n){u32 h=outputs()*31u+n;for(u32 i=0;i<n;i++){u8 *b=BAR(g,i);for(u32 c=0;c<8;c++)h=h*31u+(u32)CELL(b,c);}return h;} /* run 17: every row (Send FX pictures) */
/* View tick (slot 0): native tick, then the pending section; per view the rows are shown/hidden and moved, the
   frame follows the active row; the Mod FX view asks for a full repaint when a picture value or an output changes. */
__attribute__((used)) void fxv_tick(void *v,void *ctx){
 NFN(0x08149426,void(*)(void*,void*))(v,ctx);
 u8 *g=SG(v);u32 w=fv(),n=W(g,0x204);if(n<3||n>4)return;
 if(w&0x300u)NFN(0x08172de6,void(*)(void*,u32))(g,(w>>8&3u)-1u);
 u32 mod=modview(g),a=W(g,0x39c)&3u;FV=(w&~0x301u)|!mod;
 HIDE(g+0x358,1); /* bottom separator box */
 for(u32 i=0;i<n;i++){
  u8 *bar=BAR(g,i),*title=TITLE(g,i);
  HIDE(bar,mod?i!=0:i==0);HIDE(g+0x248u+i*0x44u,1); /* no grey section title boxes */
  HIDE(title,mod||i==0||i==3); /* Send FX: "Delay" / "Reverb" over the picture area */
  if(!mod&&(i==1||i==2)&&((int)W(title,4)!=(i==1?96:680)||480-(int)W(title,8)-(int)W(title,16)!=150))setrect(title,i==1?96:680,150,200,26); /* run 21 (item 10c): left edge of each picture, ~50 px above its ink; exp25: pictures from y 150 */
  if(!mod&&i==3){W(bar,4)=960;W(bar,12)=320;for(u32 c=0;c<6;c++)HIDE(bar+0x38+c*0x468,1);} /* exp25: the Shimmer row is cells 7/8 only (keys moved there, fxv_168.py) */
  u8 *c0=bar+0x38;int down=row_top(i,mod)-(480-(int)W(c0,8)-(int)W(c0,16));if((mod?!i:i)&&down)shift(bar,down);
  /* run 21 (item 10a): value 26 px under the name as in the native header (the cell lays it out 30 px under) */
  for(u32 c=0;c<8;c++){u8 *cell=bar+0x38+c*0x468,*nl=cell+0x3c8,*vl=cell+0xa8;int y=(int)W(nl,8)-26+(int)W(nl,16)-(int)W(vl,16);if((int)W(vl,8)!=y)W(vl,8)=(u32)y;}
 }
 u8 *f=g+0x208;W(f,4)=6;W(f,8)=(u32)(480-(row_top(a,mod)-1)-70); /* run 21: lines at row top - 1 (>= y 4: the device cuts the top rows) */W(f,12)=1272;W(f,16)=70; /* thin frame A, active row */
 if(!mod&&a>1){int top=a==2?73:146,h=a==2?74:67;W(f,8)=(u32)(480-top-h);W(f,16)=(u32)h;if(a==3){W(f,4)=966;W(f,12)=308;}} /* exp25: Reverb lines 73/146, Shimmer 146/212 over x 966..1274 */
 if(mod)HIDE(f,2);else if(B(f,0x30)==2)HIDE(f,0); /* run 19 (rule): no frame in the Mod FX view - one row, nothing to choose (2 = hidden by the rule, see pg_sg_tick) */
 /* run 21: the footer label (selected track name, fxv_toolbar) in the track's colour; kept here, every frame, because
    a header apply sets the native style again (a repaint is asked when it had to change) */
 {u32 t=NFN(0x0812eb68,u32(*)(void*,u32))((u8*)0x30025304u,0x131);u8 *lab=(u8*)0x300366e8u+0x254u;
  if(t<8&&W((void*)0x300366e8u,0)==0x081b6560u){u32 col=NFN(0x08142a04,u32(*)(u32))(t)&0xffu;if(B(lab,0x53)!=col){B(lab,0x53)=(u8)col;B(lab,0x5c)=1;if(ctx)B(ctx,1)=1;}}}
 {u32 h=seen(g,n)^mod;if(mod&&CELL(BAR(g,0),2)>0)h^=W((void*)0x3001fe2cu,0)/50u*0x9e3779b9u; /* run 17: Flanger/Phaser animate (<= 20 fps); exp44: Chorus too (its time picture stood still between other repaints: the stutter) */
  if(h!=FV_SEEN){FV_SEEN=h;if(ctx)B(ctx,1)=1;}} /* run 17: both views' pictures are live */
}
static void box(void *surf,int x,int top,int w,int h,u32 c){if(w>0&&h>0){int r[4]={x,480-top-h,w,h};NFN(0x08168d62,void(*)(void*,u32,void*))(r,c,surf);}}
static void outline(void *surf,int x,int top,int w,int h,int t,u32 c){box(surf,x,top,w,t,c);box(surf,x,top+h-t,w,t,c);box(surf,x,top,t,h,c);box(surf,x+w-t,top,t,h,c);}
/* Mod FX view extras: the 8 track toggles with their names (native 24 px). exp28: the live picture moved to the SD-card
   extension (tools/ext/port/fxpic.c, hook 5) to make room for the Drummer hooks (approved): without \\Playground\\ext.bin
   the views show no pictures, everything else is unchanged. */
static void modfx(u8 *g,void *ctx){
 void *surf=(void*)W(ctx,4);u32 bits=outputs();
 for(u32 t=0;t<8;t++){
  u32 c=NFN(0x08142a04,u32(*)(u32))(t),o=bits>>2*t&3u;int x=56+160*(int)t;char name[32];name[0]=0;u32 h=0;
  box(surf,x,SQ_TOP,48,48,0xf1u);outline(surf,x,SQ_TOP,48,48,2,o>1?(c&15u)|0x60u:c);if(o==1)box(surf,x+8,SQ_TOP+8,32,32,(c&15u)|0xb0u);
  TRACK_HANDLE(t,&h);if(h)ui_name(&h,name); /* run 19: ui_name (the raw getter writes 256 bytes) */
  pg_text(ctx,t,160*(int)t,SQ_TOP+60,160,name,o==1?c:(c&15u)|0x80u);
 }
}

/* exp28: the Mod FX / Send FX pictures come from the SD-card extension (hook 5, port/ext_ui.c ext_fx_picture). */
void ext_fx_picture(void*,void*,u32);
/* View paint (slot 1): native children, then the Mod FX extras or (run 17) the Send FX pictures. */
__attribute__((used)) void fxv_paint(void *v,void *ctx){
 NFN(0x08171c4c,void(*)(void*,void*))(v,ctx);
 if(ctx&&W(ctx,4)){u32 mod=modview(SG(v));if(mod)modfx(SG(v),ctx);ext_fx_picture(SG(v),ctx,mod);}
}
/* View events (slot 13). Run 21: on 1.6.8 an arrow PRESS reaches the view as event AE (button 0 Left, 9 Right, 1 Up,
   8 Down; measured in the whole-UI emulation) - exp8 tested AA, so Left/Right never switched the type on the device.
   Mod FX view: Up/Down switch the type (exp13; before: Left/Right). Send FX view (exp8b): Up/Down move
   only between the send rows top to bottom - Delay, (Shimmer,) Reverb - no wrap and never into the hidden Mod FX
   section (native Up from Delay selected Mod FX). Everything else native. */
/* exp3n: the Mod FX types in the order Chorus -> Flanger+Dist -> Phaser (native values 1, 0, 2), no wrap - for
   Up / Down and encoder 1. A step = native encoder events AD of one value each (as Left / Right did, exp13), so the
   model commits it as a turn; Chorus <-> Phaser is never a step. */
static const u8 fx_pos[3]={1,0,2},fx_val[3]={1,0,2};
static __attribute__((noinline)) void type_go(void *v,u8 *g,int dir){
 int cur=CELL(BAR(g,0),0);if(cur<0||cur>2)return;int p=(int)fx_pos[cur]+dir;if(p<0||p>2)return;int n=(int)fx_val[p]-cur;u8 *cell=BAR(g,0)+0x38;
 while(n){int s=n>0?1:-1;u32 e[5]={EV171(0xad),0,0,(u32)(s*12800),0};NFN(0x0817442c,void(*)(void*))(cell+0x38);NFN(0x08149390,void(*)(void*,void*))(v,e);n-=s;}
}
int *pg_fx_acc(void);
__attribute__((used)) void fxv_arrows(void *v,void *event){
 u32 b=W(event,8),c=H(event,0);u8 *g=SG(v);
 if(c==EV171(0xadu)&&b==0&&modview(g)&&W(event,12)){int *a=pg_fx_acc();if(!a)return;*a+=(int)W(event,12);
  while(*a>=12800){*a-=12800;type_go(v,g,1);}while(*a<=-12800){*a+=12800;type_go(v,g,-1);}return;}   /* exp3n: encoder 1 = the Type, Chorus first */
 if(c==EV171(0xaeu)||c==EV171(0xaau)){ /* p171 s16: raw 1.6.8 numbers (1.7.1 B0/AC) - Up/Down fell through to native = Send FX */
  /* Left/Right = encoder 1 turned exactly one native step down/up: the view gets the native encoder event AD {0, 0,
     +-12800} (the encoder's own path: quantiser, model commit, the audio core's echo; a bare cell increment 08173FA4
     was reverted by the model ~36 frames later), with the Type cell's turn history cleared first
     (0817442C) so the native acceleration counts this as a single slow step and can never skip a type. Native order
     Flanger+Dist (0), Chorus (1), Phaser (2), no wrap (the cell clamps). exp8 sent D4 from the view (ignored). */
  /* exp13 (18 Nov): Up/Down switch the type now (Up = previous, Down = next); Left/Right select tracks
     (fx_dispatch, before the view sees them). */
  if((b==1||b==8)&&modview(g)){type_go(v,g,b==8?1:-1);return;} /* exp13: not passed on - native Up/Down would move the active section away from Mod FX */
  if((b==1||b==8)&&!modview(g)){
   u32 n=W(g,0x204),a=W(g,0x39c)&3u,rows[3]={1,2,3},k=n>3?3u:2u,p=0; /* exp25: top to bottom Delay, Reverb, Shimmer */
   for(u32 i=0;i<k;i++)if(rows[i]==a)p=i;
   if(b==1?p>0:p+1<k)NFN(0x08172de6,void(*)(void*,u32))(g,rows[b==1?p-1:p+1]);
   return;
  }
 }
 NFN(0x08149390,void(*)(void*,void*))(v,event);
}
__attribute__((used)) int fxv_accept(void){return 1;}
/* Run 21 (exp8b: "the toggles do not switch the output to w/ Mod FX"): the track output is set exactly as the
   native Config Track page sets it (Output cell, measured on stock 1.6.8 in the whole-UI emulation): event D3
   {handle, key 2D, value} into the native model post 08141EA4 on 30025300. Its M7 message goes to the mixer (node -2)
   with the track's index, which switches the audio route. exp8 posted CF through 081403EC: the model value (and our
   picture) changed, but the M7 message went to the track's own node, which ignores key 2D - no audible change until
   the project was saved and loaded again. */
static void output_set(u32 h,u32 v){u32 e[5]={EV171(0xd3u),h,0x2du,v,0};NFN(0x08141ea4,void(*)(void*,void*))((void*)0x30025300u,e);}
/* Touch release (slot 6; slot 7 lets the view take touches outside its children): the track toggles (square or name). */
__attribute__((used)) void fxv_up(void *v,void *point,u32 id){
 (void)id;if(!modview(SG(v)))return;int x=(int)W(point,0),top=480-(int)W(point,4);
 if(top>=SQ_TOP-6&&top<SQ_TOP+88){u32 t=(u32)x/160u,h=0,o=9;TRACK_HANDLE(t,&h);if(h&&ui_get(&h,0x2du,&o)&&o<2)output_set(h,o^1u);}
}
#endif

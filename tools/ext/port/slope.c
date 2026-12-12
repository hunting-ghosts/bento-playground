/* exp36/37: Tracks page tempo cell - a TAP on the BPM cell switches it to Swing and back (two dots under the value, the
 * active one white). nav2 (7 Dec 2026): the 24 dB filter switch (Low Pass 24, sampler 12/24 dB tap) and the Band
 * Pass Resonance on Width are REMOVED - the ladder comes as a Track FX. The M7 slope table (m7x.c m7x_filter_slope /
 * m7x_filter_slope_pad / m7x_bp_res) is never written any more, so the M7 stays at 0 = 12 dB = stock; old projects with a
 * saved bento_fslope / bento_bpres load as 12 dB (the attributes are ignored and dropped at the next save).
 * Resident callers (drum(), port/ext_ui.c ext_drum): op 17 macro_ui.c macro_bar_up (a tap on a header cell), op 18
 * playground_ui.c pg_bar_paint (after the native paint of an encoder bar). Every native address is a 1.6.8 address.
 * GPL-3.0-or-later. */
#include "ext_api.h"
#define W(p,o) (*(volatile u32*)((u8*)(p)+(o)))
#define H(p,o) (*(volatile u16*)((u8*)(p)+(o)))
#define B(p,o) (*(volatile u8*)((u8*)(p)+(o)))
#define MODEL ((void*)0x30025300u)
#define FILL NFN(0x08168d62,void(*)(void*,u32,void*))
#define PAGE B(MODEL,0x12c)
#define SLOT_SET NFN(0x08173d7c,void(*)(void*,u32,int,u32))
#define SLOT_TITLE(s,t) NFN(0x081809de,void(*)(void*,const char*))((u8*)(s)+0x3c8,(t))
#define GETP NFN(0x08134a70,int(*)(void*,void*,u32,void*))
static u32 swing_on;
static void bind(void *slot,u32 key){u32 h=W(slot,0x34),v=0;GETP(MODEL,&h,key,&v);SLOT_SET(slot,key,(int)v,1);SLOT_TITLE(slot,key==0x8fu?"Swing":"BPM");
 B(slot,0x5c)=1;B((u8*)slot+0xa8,0x5c)=1;B((u8*)slot+0x3c8,0x5c)=1;}
static int tempo_cell(void *slot){u32 k=slot&&!B(slot,0x30)?H(slot,0x9c):0;return PAGE==2&&(k==0x8cu||k==0x8fu);}
int slope_tap(void *slot){if(tempo_cell(slot)){swing_on^=1u;bind(slot,swing_on?0x8fu:0x8cu);return 1;}return 0;}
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
 /* exp3t (turning Swing, the cell showed Tempo for a moment): the native refresh after a value change binds the cell
    back to BPM; ctx 0 = the call BEFORE the row paints (playground_ui.c pg_bar_paint): only the binding, so no frame ever
    shows BPM while Swing is chosen */
 if(!bar||B(bar,0x30)||macro_overlay())return;
 if(PAGE!=2){swing_on=0;return;}
 void *surf=ctx?(void*)W(ctx,4):0;if(ctx&&!surf)return;
 for(u32 i=0;i<8;i++){u8 *slot=(u8*)bar+0x38+i*0x468;if(!tempo_cell(slot))continue;
  if(swing_on!=(H(slot,0x9c)==0x8fu)){bind(slot,swing_on?0x8fu:0x8cu);if(ctx)B(ctx,0)=1;}if(surf)name_dots(surf,slot,swing_on);}
}
#include "ovl.h"
void slope_paint(void *bar,void *ctx){if(ovl_use(OVL_FX))slope_paint_o(bar,ctx);}

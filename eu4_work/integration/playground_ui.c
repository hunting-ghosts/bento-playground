#include "native_ids.h" /* 1.6.8 port: NKEY/NUI */
/* Bento Playground design: one-shot Step cells (owner's Playground mockup).
 *
 * The native cell class (vtable 0819E814) keeps all its data and behaviour:
 * number (+6F0), trigger (+6ED), track colour (+6EC), playhead (+EC == 0),
 * selection (0815B9C0), touches and hit testing are untouched. Only the cell's
 * two paint entries (slot 1, slot 2) are replaced, so the cell is drawn as:
 *   step number top left, playhead dot top centre, a 56 px square outlined in
 *   the track colour and filled by the selected pad's velocity, a white outline
 *   when selected, two lock rails under the square (lock 1, lock 2 values) and
 *   the probability under the step number (lower left).
 * Velocity, probability (note byte 1, 0 = always) and lock values come from the
 * selected pad's native note on that step (0810D2C0), once per frame.
 * GPL-3.0-or-later.
 */
#include "step_lock_shared.h"
#include "macro_display.h"
#include "velocity.h"
#ifdef BENTO_SYNCUSSION
#include "../drums/syncussion_controls.h"
#include "../drums/kick_knobs.h"
#include "../drums/drum_models.h"
#include "ui_native.h"
#endif
u32 seq_eu_dynamics(void*);
int perf_macro_targets(void);
unsigned perf_macro_target(int);
unsigned perf_macro_focus(int);
typedef unsigned short u16;
#define MODEL ((void*)0x30024b00u)
#define TICK W((void*)0x3001fe2cu,0)
#define VIEW_VT 0x0819e854u
#define CELL_STRIDE 0x704u
#define PG_MAGIC 0x31475042u
#define LABEL_BYTES 0x80u
#define TRACK_ICON_CACHED (1u<<30)
#define TRACK_ICON_VERTICAL (1u<<31)

#include "pg_state.h" /* exp54: TrackPaint .. PG */
#if BENTO_FW>=168
/* exp54: the Track FX page picture and the drum synth page picture run from the SD-card extension's code overlays
 * (tools/ext/port/trackfx.c OVL_TFX, drumsyn.c OVL_DSY; hook 8, ext_pg); they call these painting helpers by name. */
int ext_pg(u32,u32,u32,u32,u32);
#define fill_ pg_fill_
#define frame_ pg_frame_
#define text_cached_ pg_text_cached_
#define snapshot_hash pg_snapshot_hash
#define number pg_number
#define PGX __attribute__((used,retain,noinline))
#else
#define PGX static
#endif
void **playground_state_slot(void);
void **playground_existing_slot(void);
#define zero ui_zero
__attribute__((weak,noinline,section(".text.sls"))) void ui_zero(void *p,u32 n){for(u32 i=0;i<n;i++)((u8*)p)[i]=0;}
static PG *state(void){
 void **slot=playground_state_slot();if(!slot)return 0;PG *s=*slot;
 if(s)return s->magic==PG_MAGIC?s:0;
 u32 bytes=(sizeof(PG)+31u)&~31u;s=(void*)ui_alloc(bytes,bytes+32);if(!s)return 0;zero(s,sizeof(*s));s->magic=PG_MAGIC;
 for(u32 i=0;i<4;i++)s->outputs[i][0]=s->outputs[i][1]=0xc2700000u;
 s->output_stamp=TICK-1u;*slot=s;return s;
}
static PG *existing(void){
 void **slot=playground_existing_slot();PG *s=slot?*slot:0;
 return s&&s->magic==PG_MAGIC?s:0;
}

/* Native fills/outlines take logical rects (x, y from the bottom, w, h). */
/* SURF: the paint surface of the current draw call (no writable globals in flash code). */
/* Space (1.6.8 port): coordinate pairs travel packed as two signed 16-bit halves
   (screen values are far inside +-32767), style as colour|font<<8|align<<16 (the
   callees only ever use the low byte of each), so most calls pass in registers. */
#define PK(a,b) ((u32)(u16)(int)(a)|(u32)(int)(b)<<16)
#define PLO(p) ((int)(short)(p))
#define PHI(p) ((int)(p)>>16)
#define STYLE(c,f,a) ((u32)(u8)(c)|(u32)(u8)(f)<<8|(u32)(u8)(a)<<16)
#define fill(x,top,w,h,c) fill_(SURF,PK(x,top),PK(w,h),c)
#define frame(x,top,w,h,t,c) frame_(SURF,PK(x,top),PK(w,h),t,c)
PGX void fill_(void *SURF,u32 at,u32 size,u32 c){int x=PLO(at),top=PHI(at),w=PLO(size),h=PHI(size);if(w<=0||h<=0)return;int r[4]={x,480-top-h,w,h};NFN(0x08166ef6,void(*)(void*,u32,void*))(r,c,SURF);}
/* Run 21 (decision, exp8b): EVERY selection frame is a thin WHITE line above and below with OPEN SIDES - the
   language of the footer view toggles. */
#define SEL_TOP_MIN 7 /* exp14 (exp13 photos): the header's upper selection line at y 4 was not visible on the device */
#define sel_lines(x,top,w,h) (fill((x),(top),(w),1,TEXT),fill((x),(top)+(h)-1,(w),1,TEXT))
/* Run 22 (14 Nov: the selection line follows the axis of the group): COLUMNS (Tracks columns, Mixer strips,
   Track FX sections) get two 2 px vertical lines left and right in the FULL track colour; rows keep sel_lines. */
#define col_lines(x,top,w,h,c) (fill((x),(top),2,(h),(c)),fill((x)+(w)-2,(top),2,(h),(c)))
/* The very faint track-colour tint between the column lines (option B): palette shade 2 of 15 of the colour. */
#define TINT(c) (((c)&15u)|0x20u)
PGX void frame_(void *SURF,u32 at,u32 size,int t,u32 c){int x=PLO(at),top=PHI(at),w=PLO(size),h=PHI(size);fill(x,top,w,t,c);fill(x,top+h-t,w,t,c);fill(x,top+t,t,h-2*t,c);fill(x+w-t,top+t,t,h-2*t,c);}
/* Font index 3 = Rajdhani Medium 14 (heights per index: 26 27 63 15 20 14). */
#define SMALL 3u
#define BIG 0u /* Rajdhani Medium 24 */
#define CENTRE 2u /* label +51: 0/1 left, 2 centred */
/* Run 13 (space): text size and style share one word, TSPEC: w 12 bits | h 7 | colour 8 | font 3 | align 2.
   Every caller's width is below 1,280 and its height below 64 (screen geometry; the launch cell rect is ours). */
#define TSPEC(w,h,c,f,a) (((u32)(w)&4095u)|((u32)(h)&127u)<<12|(u32)(u8)(c)<<19|((u32)(f)&7u)<<27|((u32)(a)&3u)<<30)
#define textf(s,ctx,x,top,w,h,str,colour,font,align) textf_(s,ctx,PK(x,top),TSPEC(w,h,colour,font,align),str)
static void textf_(PG *s,void *ctx,u32 at,u32 spec,const char *str){
 int x=PLO(at),top=PHI(at),w=(int)(spec&4095u),h=(int)(spec>>12&127u);u32 colour=spec>>19&255u,font=spec>>27&7u,align=spec>>30;
 void *l=s->label;
 if(!s->label_ready){NFN(0x0817e7c0,void(*)(void*))(l);s->label_ready=1;s->font=0xffu;}
 if(s->font!=font){NFN(0x0817e810,void(*)(void*,u32))(l,font);s->font=font;}
 B(l,0x53)=(u8)colour;B(l,0x54)=(u8)(s->ground?s->ground:0xf1u);B(l,0x56)=1;B(l,0x51)=(u8)align;
 NFN(0x0817e85e,void(*)(void*,const char*))(l,str);
 int r[4]={x,480-top-h,w,h};W(l,4)=r[0];W(l,8)=r[1];W(l,12)=r[2];W(l,16)=r[3];
 NFN(0x0817e448,void(*)(void*,void*,void*))(l,ctx,r);
}
static void text(PG *s,void *ctx,int x,int top,int w,int h,const char *str,u32 colour){textf(s,ctx,x,top,w,h,str,colour,SMALL,1);}

#define CACHED_LABELS 56u
void **playground_label_slot(void);
static void *cached_label(u32 index){
 if(index>=CACHED_LABELS||!W((void*)0x30035f40u,0))return 0;
 void **slot=playground_label_slot();if(!slot||*slot==(void*)1)return 0;
 if(!*slot){
  u32 bytes=CACHED_LABELS*LABEL_BYTES,cursor=ui_alloc(bytes,bytes+32u);
  if(!cursor){
   *slot=(void*)1;NFN(0x08104c00,void(*)(const char*))("PG text: no memory");return 0;
  }
  zero((void*)cursor,bytes);*slot=(void*)cursor;
 }
 void *label=(u8*)*slot+index*LABEL_BYTES;
 if(!W(label,0))NFN(0x0817e7c0,void(*)(void*))(label);
 return label;
}
#define text_cached(s,ctx,index,x,top,w,h,str,colour,font,align) text_cached_(s,ctx,index,PK(x,top),TSPEC(w,h,colour,font,align),str)
PGX void text_cached_(PG *s,void *ctx,u32 index,u32 at,u32 spec,const char *str){
 void *l=cached_label(index);if(!l){textf_(s,ctx,at,spec,str);return;}
 int x=PLO(at),top=PHI(at),w=(int)(spec&4095u),h=(int)(spec>>12&127u);u32 colour=spec>>19&255u,font=spec>>27&7u,align=spec>>30;
 u32 ground=s->ground?s->ground:0xf1u;
 if(B(l,0x55)!=font)NFN(0x0817e810,void(*)(void*,u32))(l,font);
 if(B(l,0x53)!=(u8)colour||B(l,0x54)!=(u8)ground||B(l,0x51)!=(u8)align||
    W(l,12)!=(u32)w||W(l,16)!=(u32)h)B(l,0x5c)=1;
 B(l,0x53)=(u8)colour;B(l,0x54)=(u8)ground;B(l,0x56)=1;B(l,0x51)=(u8)align;
 NFN(0x0817e85e,void(*)(void*,const char*))(l,str);
 int r[4]={x,480-top-h,w,h};W(l,4)=r[0];W(l,8)=r[1];W(l,12)=r[2];W(l,16)=r[3];
 NFN(0x0817e448,void(*)(void*,void*,void*))(l,ctx,r);
}

static u32 frac1000(u32 w){u32 k=lock_kind(w);if(!k)return 0;u32 n=value_count(k);return n>1?(w&65535u)*1000u/(n-1):0;}
__attribute__((noinline,section(".pad2"))) static void refresh(PG *s,void *v){
 u32 container=W(v,0x113dc),pad=W(v,0x11400),base=W(v,0x113f4);
 if(s->stamp==TICK&&s->view==(u32)v&&s->container==container&&s->pad==pad&&s->base==base)return;
 s->stamp=TICK;s->view=(u32)v;s->container=container;s->pad=pad;s->base=base;
 for(u32 i=0;i<32;i++){s->vel[i]=s->prob[i]=s->note[i]=s->locked[i]=s->cond[i]=s->rt[i]=0;s->off[i]=0;s->l1[i]=s->l2[i]=0;}
 if(!container)return;
 u32 e[6],dyn=seq_eu_dynamics(v),n=dyn>>16,hits[8]={0};
 for(u32 j=0;j<511;j++){
  if(!NFN(0x0810d2c0,int(*)(void*,u32,void*))((void*)container,j,e))break;
  if(B(e,0)!=1||H(e,2)!=pad)continue;
  int t=(int)e[1],q=t%960;if(q>480)q-=960;int abs=(t-q)/960,at=abs-(int)base;
  if(dyn&&abs>=0&&(u32)abs<n)hits[abs/32]|=1u<<(abs%32);
  if(at<0||at>=32)continue;
  u32 vel=e[4]>>16;s->vel[at]=(u8)(vel>127?127:vel);s->prob[at]=B(e,1);s->note[at]=1;
  s->off[at]=(signed char)(q/40);s->cond[at]=(u8)lc_condition(e[5]); /* W14 HW3: offset nudge, ratio condition */
  {extern u32 locks_ratchet_get(u32);u32 r=locks_ratchet_get(e[5]);s->rt[at]=(u8)((r&7u)|(r>>3&3u)<<3|((r>>8&127u)*7u/100u)<<5);} /* R6.14; exp33: hits - 1 | shape << 3 | depth (0..7) << 5 */
  u32 a,b;lock_slots(e[5],&a,&b);
  if(a||b){s->locked[at]=1;s->l1[at]=(unsigned short)frac1000(a);s->l2[at]=(unsigned short)frac1000(b);}
 }
 /* W14 HW3: Vel Mode shapes the fill like playback (first loop; random modes use a fixed seed). */
 if(dyn){u32 total=0;for(u32 k=0;k<n;k++)total+=hits[k/32]>>(k%32)&1u;
  for(u32 i=0;i<32;i++){u32 a=base+i;if(!s->note[i]||a>=n)continue;u32 rank=0;for(u32 k=0;k<a;k++)rank+=hits[k/32]>>(k%32)&1u;
   s->vel[i]=(u8)velocity_value(s->vel[i]?s->vel[i]:100,dyn&255u,(dyn>>8)&255u,rank,total,a,vel_hash(pad*0x9e3779b9u));}}
}
static void *view_of(void *cell,u32 *index){
 for(u32 i=0;i<32;i++){u8 *v=(u8*)cell-0x34-i*CELL_STRIDE;if(W(v,0)==VIEW_VT){*index=i;return v;}}
 return 0;
}
PGX void number(char *out,u32 n){char t[6];u32 k=0;do{t[k++]=(char)('0'+n%10);n/=10;}while(n&&k<5);u32 j=0;if(k==1)out[j++]='0';while(k)out[j++]=t[--k];out[j]=0;}

#define BG 0xf1u
#define RULE 0xf3u
#define MUTED UI_LABEL /* run 21: the shared label grey (ui_native.h) */
#define TEXT 0xf2u
#define FAINT 0x62u  /* white at alpha 6 over the ground: #626c6c */
#define RAISED 0x22u /* white at alpha 2: rail ground */

static void draw(void *cell,void *ctx){
 u32 i=0;void *v=view_of(cell,&i);PG *s=v?state():0;if(!s)return;
 void *SURF=(void*)W(ctx,4);if(!SURF)return;
 s->ground=0;
 refresh(s,v);
 B(v,0xe0b4+0x30)=1; /* native 16-step frame: not part of the Playground grid */
 int x=(int)W(cell,4),w=(int)W(cell,12),h=(int)W(cell,16),top=480-(int)W(cell,8)-h;
 if(w<100||h<60)return;
 u32 colour=B(cell,0x6ec),on=B(cell,0x6ed)!=0,head=B(cell,0xec)==0;
 u32 step=s->base+i;int sel=NFN(0x0815b9c0,int(*)(void*,u32))(v,step);
 fill(x,top,w,h,BG);
 if((i&7)==0||(i&7)==4)fill(x+2,top+8,1,71,RULE);
 char num[8];number(num,W(cell,0x6f0));text(s,ctx,x+12,top+8,34,16,num,sel?TEXT:MUTED);
 /* playhead dot */
 int dx=x+74,dy=top+4;
 if(head){fill(dx+1,dy,3,5,TEXT);fill(dx,dy+1,5,3,TEXT);}
 else {fill(dx+1,dy,3,1,FAINT);fill(dx+1,dy+4,3,1,FAINT);fill(dx,dy+1,1,3,FAINT);fill(dx+4,dy+1,1,3,FAINT);}
 /* square, velocity fill */
 int bx=x+48,by=top+17,bw=56,bh=56;
 /* exp33 (item 13): a ratchet is drawn inside the box like velocity and offset: one bar per hit, its height that
    hit's velocity (ratchet Shape / Depth as the audio core plays them); the small top-left ticks are gone.
    exp34 (item 4): a selected step has no extra frame (exp33's white frame outside the box is gone): the box's own
    outline (track colour / faint) turns white; the step number is white as before. */
 if(on){frame(bx,by,bw,bh,2,sel?TEXT:colour);u32 vel=s->note[i]?s->vel[i]:100;int o=s->note[i]?s->off[i]:0,ax=bx+4+(o>0?o:0),aw=bw-8-(o<0?-o:o);
  u32 r=s->note[i]?s->rt[i]:0u,n=(r&7u)+1u,sh=r>>3&3u,dp=(r>>5)*100u/7u,gw=n>1?(u32)(aw-2*(int)(n-1))/n:(u32)aw;
  for(u32 k=0;k<n;k++){u32 v=vel;if(sh&&n>1&&dp){u32 st=n-1u,ps=sh==1u?k:st-k;v=(vel*(100u*st-dp*ps)+50u*st)/(100u*st);}
   int fh=(int)((bh-8)*v/127);if(fh<2)fh=2;fill(ax+(int)(k*(gw+2u)),by+bh-4-fh,(int)gw,fh,colour);}}
 else frame(bx,by,bw,bh,1,sel?TEXT:FAINT);
 /* rounded corners: knock the four corner pixels */
 for(u32 k=0;k<4;k++)fill(bx+(k&1u?bw-1:0),by+(k&2u?bh-1:0),1,1,BG); /* same order as before */
 if(head)fill(bx,by-3,bw,2,TEXT);
 /* lock rails: two bars under the square, filled to each lock's value */
 fill(bx,top+78,bw,2,RAISED);fill(bx,top+84,bw,2,RAISED);
 if(on&&s->locked[i]){int a=(int)(bw*s->l1[i]/1000),b=(int)(bw*s->l2[i]/1000);if(a<2)a=2;if(b<2)b=2;fill(bx,top+78,a,2,colour);fill(bx,top+84,b,2,colour);}
 /* probability, lower left under the step number */
 u32 p=s->prob[i];
 if(on&&s->note[i]&&s->cond[i]>=100&&s->cond[i]<RT_CONDITIONS)text(s,ctx,x+12,top+62,34,16,((const char**)0x081b6000u)[cond_pos(s->cond[i])],MUTED);
 else if(on&&s->note[i]&&p&&p<100){char t[6];u32 k=0;if(p>=10)t[k++]=(char)('0'+p/10);t[k++]=(char)('0'+p%10);t[k++]='%';t[k]=0;text(s,ctx,x+12,top+62,34,16,t,MUTED);}
}
/* slot 1 (paint pass) and slot 2 (clipped walk) both draw the whole cell and
   never recurse into the native children. */
__attribute__((used,retain)) void pg_cell_paint(void *cell,void *ctx){if(ctx&&(B(ctx,0)||B(ctx,1)))draw(cell,ctx);}
__attribute__((used,retain)) void pg_cell_walk(void *cell,void *ctx,void *clip){(void)clip;if(ctx&&(B(ctx,0)||B(ctx,1)))draw(cell,ctx);}


/* Tracks uses native children/model state; Mixer remains native. */
#define TRACKS_VT 0x0819eac8u
#define TRACKS_PAGE 2u
#define COLUMN_STRIDE 0x4c4u
#define SELECTED 0xa3u /* native scene-header grey at 10/15 intensity */
#define TRACK_FONT 0u
#define TRACK_BOLD 1u
#define COLUMN_END 431 /* upper edge of the native footer buttons */
#define MIX_METER_END 329
#define MIX_ROWS 362
#define MIX_ROW 23
#define MIX_METER_TOP 140
#define MIX_METER_INSET 4
#if BENTO_FW>=168
#define MIX_RAIL 205      /* run 22: rail 140..345 (was a 181 px meter + the rails below) */
#define MIX_RAIL_END (MIX_METER_TOP+MIX_RAIL)
#define MIX_F_TOP 192     /* exp23: fader 192..408 */
#define MIX_F 216
#define MIX_F_END (MIX_F_TOP+MIX_F)
#define MIX_SENDS 381     /* Delay bar 385, Reverb bar 396, pan line 412 / marker 408..416 */
#endif
static void *tracks_view(void *col,u32 *index){
 void *v=(void*)W(col,0x2c);
 if(!v||W(v,0)!=TRACKS_VT)return 0;
 u32 off=(u32)col-(u32)v-0x34u;
 if(off%COLUMN_STRIDE||off/COLUMN_STRIDE>=8)return 0;
 *index=off/COLUMN_STRIDE;return v;
}
static int equal(const void *a,const void *b,u32 n){
 for(u32 i=0;i<n;i++)if(((const u8*)a)[i]!=((const u8*)b)[i])return 0;
 return 1;
}
static void track_snapshot(void *col,void *v,u32 i,TrackPaint *next,const TrackPaint *old){
 zero(next,sizeof(*next));next->handle=W(col,0x2dc);
 next->bitmap=W(col,0x4b4);
 next->flags=(B(v,0x4aa4)==i)|((u32)B(col,0x2e0)<<1)|((u32)B(col,0x2e1)<<2)|((u32)B(col,0x2e2)<<3)|((u32)B(col,0x2d9)<<8);
 if(old->bitmap==next->bitmap)next->flags|=old->flags&(TRACK_ICON_CACHED|TRACK_ICON_VERTICAL);
#if BENTO_FW>=168
 {extern u32 xy_state(void) __attribute__((weak));if(xy_state)next->flags|=(xy_state()>>i&1u)<<4;} /* P168 exp8: XY send off (bit 4) */
#endif
 for(u32 j=0;j<31;j++)next->name[j]=B(col,0xa1+j);
}
/* Native meter samples are dB, not linear amplitude: -60..0 maps to the rail.
 * Decode IEEE bits to Q8 without soft-float helpers on the M4. */
static u32 meter_width(u32 bits,u32 width){
 u32 exponent=(bits>>23)&255u;
 if(exponent==255u)return 0;
 if(!(bits>>31))return width;
 if(exponent>=133u)return 0;
 u32 shift=142u-exponent;
 u32 magnitude=shift>=32u?0:((bits&0x7fffffu)|0x800000u)>>shift;
 return magnitude>=15360u?0:width*(15360u-magnitude)/15360u;
}
static const char *track_type(u32 type){
 static const char *const names[]={"One-shot","Multisample","Slicer","Loop","Wavetable","Granular","Grain chop","Master","External"};
 return type==23?"Virtual Analog":type>=14&&type<=22?names[type-14]:"";
}
/* Track and mixer columns share this head: ground, colour rule, number, name; then M/S marks. */
/* Run 20 (14 Nov, version 3 "even rhythm", design/exp8/tracks_footer/owner_choice_v3.png): on 1.6.8 the
   instrument symbol and type word 14 px up, the two level rails 12 px up, the XY square 14 px up. */
#if BENTO_FW>=168
#define COL_ICON (-14)
#define COL_RAIL (-12)
#define COL_SQUARE (-14)
#else
#define COL_ICON 0
#define COL_RAIL 0
#define COL_SQUARE 0
#endif
static void column_head(PG *s,void *ctx,void *SURF,u32 i,int x,u32 ground,u32 colour,const char *name,int dim){
 s->ground=ground; /* only text reads it */
 fill(x,73,159,COLUMN_END-73,ground);fill(x+14,73,125,1,colour);
 char num[4];number(num,i+1);text_cached(s,ctx,i*5,x+14,77,40,28,num,colour,TRACK_FONT,1);
 if(name)text_cached(s,ctx,i*5+1,x+8,106,143,30,name,dim?FAINT:TEXT,TRACK_BOLD,CENTRE);
}
static void column_marks(PG *s,void *ctx,u32 i,int x,u32 flags){
 if(flags&2u)text_cached(s,ctx,i*5+3,x+110,77,22,28,"M",MUTED,TRACK_FONT,CENTRE);
 if(flags&4u)text_cached(s,ctx,i*5+4,x+135,77,22,28,"S",TEXT,TRACK_FONT,CENTRE);
}
static void track_column(void *col,void *ctx){
 u32 i;void *v=tracks_view(col,&i);if(!v||B(col,0x30)||!ctx||(!B(ctx,0)&&!B(ctx,1)))return;
 PG *s=state();if(!s)return;void *SURF=(void*)W(ctx,4);if(!SURF)return;
 if(s->tracks_view!=(u32)v){s->tracks_view=(u32)v;s->tracks_valid=0;s->outputs_valid=0;}
 TrackPaint *old=&s->tracks[i],next;track_snapshot(col,v,i,&next,old);
 void *icon=(u8*)col+0x480;
 int full=B(ctx,0)||!(s->tracks_valid&(1u<<i));
 if(full||old->handle!=next.handle||((old->flags^next.flags)&0xff00u)){
  next.type=next.handle?ui_type(&next.handle):0;
  extern int analog_track(u32);
  if(next.type==18&&analog_track(next.handle))next.type=23;
 }else next.type=old->type;
 int redraw=full||!equal(old,&next,__builtin_offsetof(TrackPaint,meter));
 int x=6+159*(int)i,selected=next.flags&1u,muted=next.flags&10u;
#if BENTO_FW>=168
 u32 colour=NFN(0x08140ebc,u32(*)(u32))(i),ground=selected?TINT(colour):BG; /* run 22: tint + vertical lines, no grey */
#else
 u32 ground=selected?SELECTED:BG,colour=NFN(0x08140ebc,u32(*)(u32))(i);
#endif
 if(redraw){
  column_head(s,ctx,SURF,i,x,ground,colour,next.handle?next.name:0,muted);
#if BENTO_FW>=168
  if(selected)col_lines(x,73,159,COLUMN_END-73,colour);
#endif
  if(next.handle){
   u32 bw=H(icon,0x38),bh=H(icon,0x3a);
   if(next.type==23){
    for(int ramp=0;ramp<3;ramp++)for(int k=0;k<=13;k++)
     fill(x+58+13*ramp+k,223+COL_ICON-2*k,2,2,muted?FAINT:colour);
    for(int ramp=1;ramp<3;ramp++)fill(x+58+13*ramp,197+COL_ICON,2,28,muted?FAINT:colour);
   }else if(!B(icon,0x30)&&next.bitmap&&bw<=64&&bh<=64){
    const signed char *bitmap=(const signed char*)next.bitmap;
    if(!(next.flags&TRACK_ICON_CACHED)){
     u32 horizontal=0,vertical=0;
     for(u32 row=0;row<bh;row++)for(u32 at=0;at<bw;at++)if(bitmap[row*bw+at]<0){
      horizontal+=!at||bitmap[row*bw+at-1]>=0;vertical+=!row||bitmap[(row-1)*bw+at]>=0;
     }
     next.flags|=TRACK_ICON_CACHED;if(vertical<horizontal)next.flags|=TRACK_ICON_VERTICAL;
    }
    /* runs of set pixels, column by column (vertical) or row by row, in that order */
    int vertical=!!(next.flags&TRACK_ICON_VERTICAL);
    u32 outer=vertical?bw:bh,inner=vertical?bh:bw,so=vertical?1u:bw,si=vertical?bw:1u;
    for(u32 o=0;o<outer;o++)for(u32 at=0;at<inner;){
     if(bitmap[o*so+at*si]>=0){at++;continue;}
     u32 first=at++;while(at<inner&&bitmap[o*so+at*si]<0)at++;
     int a=(int)o,b=(int)first,run=(int)(at-first);
     fill(x+62+(vertical?a:b),197+COL_ICON+(vertical?b:a),vertical?1:run,vertical?run:1,muted?FAINT:colour);
    }
   }
   text_cached(s,ctx,i*5+2,x+4,231+COL_ICON,149,30,track_type(next.type),muted?FAINT:MUTED,TRACK_FONT,CENTRE);
#if BENTO_FW>=168
   /* P168 exp8 (design C2): the square is the track's XY send. 2 px outline in the track colour;
      ON (default, through the XY effects) adds a fill inset 5 px at 80 % of the track colour (alpha 12/15). */
   frame(x+66,378+COL_SQUARE,24,24,2,colour);
   if(!(next.flags&16u))fill(x+71,383+COL_SQUARE,14,14,(colour&15u)|0xc0u);
#else
   frame(x+66,378,24,24,1,selected?FAINT:RULE);
#endif
  }else{
   fill(x+69,209+COL_ICON,18,2,FAINT);fill(x+77,201+COL_ICON,2,18,FAINT);
  }
  column_marks(s,ctx,i,x,next.flags);
 }
 for(u32 k=0;k<2;k++){
  u32 width=next.handle?meter_width(W(col,0x31c+k*0x4c),92):0;
  next.meter[k]=(u16)width;
  if(redraw||width!=old->meter[k]){
   fill(x+32,311+COL_RAIL+(int)k*7,92,2,selected?0x32u:RAISED);
   fill(x+32,311+COL_RAIL+(int)k*7,(int)width,2,colour);
  }
 }
 *old=next;s->tracks_valid|=1u<<i;s->ground=0;
}
__attribute__((used,retain)) void pg_column_paint(void *col,void *ctx){track_column(col,ctx);}
__attribute__((used,retain)) void pg_column_walk(void *col,void *ctx,void *clip){(void)clip;track_column(col,ctx);}

static void *output_view(void *bar){
 extern int macro_overlay(void);
 if(macro_overlay()){PG *s=existing();if(s)s->outputs_valid=0;return 0;}
 void *v=(void*)W(bar,0x2c);
 return v&&W(v,0)==TRACKS_VT&&(u32)bar==(u32)v+0x2658u?v:0;
}
static int output_cell(PG *s,void *ctx,u32 i,const char *lines,u32 left,u32 right,int audio){
 void *SURF=(void*)W(ctx,4);if(!SURF)return 0;
 s->ground=0;
 int x=6+159*(int)i;
 int full=B(ctx,0)||!(s->outputs_valid&(1u<<i))||!equal(lines,s->output_text[i],64);
 if(full){
  fill(x,0,159,73,BG);
  text_cached(s,ctx,40+2*i,x+4,4,149,28,lines,UI_LABEL,TRACK_FONT,CENTRE); /* run 21: name grey, value white */
  text_cached(s,ctx,41+2*i,x+4,32,149,28,lines+32,TEXT,BIG,CENTRE);
  for(u32 j=0;j<64;j++)s->output_text[i][j]=lines[j];
 }
 if(audio&&lines[0]){
  u32 width=meter_width(left,135),w2=meter_width(right,135);if(w2>width)width=w2;
  if(full||width!=s->output_meter[i][0]){
   fill(x+10,62,135,1,RAISED);fill(x+10,62,(int)width,1,MUTED);
  }
  s->output_meter[i][0]=s->output_meter[i][1]=(u16)width;
 }
 s->outputs_valid|=1u<<i;return full;
}
static void output_row(void *bar,void *ctx){
 PG *s=state();if(!s||!ctx||(!B(ctx,0)&&!B(ctx,1)))return;
 for(u32 i=0;i<8;i++){
  void *slot=(u8*)bar+0x38+i*0x468;
  char lines[64];zero(lines,sizeof(lines));
  if(H(slot,0x9c)&&!B(slot,0x30)){
   for(u32 j=0;j<31;j++){lines[j]=B(slot,0x3f9+j);lines[32+j]=B(slot,0xd9+j);}
  }
  u32 key=H(slot,0x9c);
  int audio=key>=0x135u&&key<=0x138u;u32 meter=audio?0x138u-key:0;
  output_cell(s,ctx,i,lines,s->outputs[meter][0],s->outputs[meter][1],audio);
 }
}
PGX u32 snapshot_hash(const void *p,u32 n){
 const u8 *b=p;u32 h=2166136261u;for(u32 i=0;i<n;i++)h=(h^b[i])*16777619u;return h;
}
static const signed char ring_points[37][2]={
 {-71,71},{-79,61},{-87,50},{-92,38},{-97,26},{-99,13},{-100,0},
 {-99,-13},{-97,-26},{-92,-38},{-87,-50},{-79,-61},{-71,-71},
 {-61,-79},{-50,-87},{-38,-92},{-26,-97},{-13,-99},{0,-100},
 {13,-99},{26,-97},{38,-92},{50,-87},{61,-79},{71,-71},
 {79,-61},{87,-50},{92,-38},{97,-26},{99,-13},{100,0},
 {99,13},{97,26},{92,38},{87,50},{79,61},{71,71}
};
static void ring_point(int at,int r,int *x,int *y){
 int i=at/10,f=at%10,j=i<36?i+1:i;
 *x=(ring_points[i][0]*10+(ring_points[j][0]-ring_points[i][0])*f)*r/1000;
 *y=(ring_points[i][1]*10+(ring_points[j][1]-ring_points[i][1])*f)*r/1000;
}
static void ring_run(void *SURF,int vertical,int fixed,int first,int last,u32 colour){
 if(first>last){int t=first;first=last;last=t;}
 if(vertical)fill(fixed,first,2,last-first+2,colour);
 else fill(first,fixed,last-first+2,2,colour);
}
static __attribute__((used,noinline)) void ring(void *SURF,int cx,int cy,int r,int from,int to,u32 colour){
 if(from<0||to<0)return;if(from>to){int t=from;from=to;to=t;}
 while(from<to){
  int next=(from/10+1)*10;if(next>to)next=to;
  int x,y,endx,endy;ring_point(from,r,&x,&y);ring_point(next,r,&endx,&endy);
  x+=cx;y+=cy;endx+=cx;endy+=cy;
  int dx=endx-x,dy=endy-y,sx=dx<0?-1:1,sy=dy<0?-1:1;
  if(dx<0)dx=-dx;if(dy<0)dy=-dy;int err=dx-dy;
  int vertical=dy>dx,fixed=vertical?x:y,first=vertical?y:x,last=first;
  for(;;){
   int next_fixed=vertical?x:y,along=vertical?y:x;
   if(next_fixed!=fixed){ring_run(SURF,vertical,fixed,first,last,colour);fixed=next_fixed;first=along;}
   last=along;
   if(x==endx&&y==endy)break;int e=2*err;if(e>-dy){err-=dy;x+=sx;}if(e<dx){err+=dx;y+=sy;}
  }
  ring_run(SURF,vertical,fixed,first,last,colour);
  from=next;
 }
}
static int macro_percent(int value,int low,int high){
 if(high<=low)return 0;long long n=((long long)value-low)*100/(high-low);
 if(n<0)n=0;if(n>100)n=100;return (int)n;
}
static int macro_bar_x(int value,int low,int high,int x,int width){
 if(high<=low)return x;long long n=((long long)value-low)*width/(high-low);
 if(n<0)n=0;if(n>width)n=width;return x+(int)n;
}
static void macro_percent_label(char *out,const char *prefix,int value,int low,int high){
 u32 k=0;while(prefix[k]&&k<20){out[k]=prefix[k];k++;}
 {u32 p=(u32)macro_percent(value,low,high),n=0;char t[4];do{t[n++]=(char)('0'+p%10u);p/=10u;}while(p&&n<4u);while(n)out[k++]=t[--n];}   /* exp3n: "0%", not "00%" (number() pads one digit for the clock) */
 out[k++]='%';out[k]=0;
}
/* exp3r (9 Dec, mockup macro_mockup_A / A2, "Variante A"): header = M1..M8 with the value and a thin white bar
   (empty macros grey "-"); main area = one column per macro, up to 3 targets: "0t Param" in the track colour, Min / Max in
   grey, the range bar in the track colour with a white tick at the current value; no grey fill anywhere. Selection: the
   header = white lines above / below it; a TARGET (perf_macro_target) = 2 px lines left / right of its cell in the track
   colour, and the header then shows only that target's "Param Min" / "Param Max" (name in the track colour) and the
   macro value (macro_ui.c range_slot / range_turn: encoders 1, 2, 3). */
static void macro_dec(char *o,u32 v){char t[4];u32 n=0;do{t[n++]=(char)('0'+v%10u);v/=10u;}while(v&&n<3u);while(n)*o++=t[--n];*o=0;}
static u32 macro_colour(const MacroTargetDisplay *t){return t->track<8?NFN(0x08140ebc,u32(*)(u32))(t->track):MUTED;}
static void macro_name(char *out,const MacroTargetDisplay *t,const char *suffix){
 u32 k=0;for(u32 n=0;t->name[n]&&n<11;n++)out[k++]=t->name[n];while(*suffix)out[k++]=*suffix++;out[k]=0;}
static void macro_editor(PG *s,void *bar,void *ctx){
 if(!ctx||(!B(ctx,0)&&!B(ctx,1)))return;
 void *SURF=(void*)W(ctx,4);if(!s||!SURF)return;
 int selected=(int)perf_macro_focus(-1),controls=perf_macro_targets();
 u32 tg=perf_macro_target(-1);
 MacroDisplay focused;macro_snapshot((u32)selected,&focused);
 if(controls&&tg>=focused.count)controls=0;
 const MacroTargetDisplay *ft=&focused.targets[tg<3?tg:0];
 s->ground=BG;fill(0,8,1280,423,BG);
 for(u32 i=0;i<8;i++){
  int x=6+159*(int)i;MacroDisplay d;
  macro_snapshot(i,&d);
  char label[32]={'M',(char)('1'+i),0};
  char value[24];macro_dec(value,d.value);   /* "0", not "00" */
  u32 lc=TEXT,vc=TEXT;
  if(controls){
   label[0]=value[0]=0;
   if(i<2){macro_name(label,ft,i?" Max":" Min");lc=macro_colour(ft);macro_percent_label(value,"",i?ft->to:ft->from,ft->low,ft->high);}
   else if(i==2){label[0]='M';label[1]=(char)('1'+selected);label[2]=0;macro_dec(value,focused.value);}
  }else if(!d.count){lc=vc=MUTED;value[0]='-';value[1]=0;}
  else if(d.armed){value[0]='M';value[1]='A';value[2]='P';value[3]=0;}
  textf(s,ctx,x+4,8,151,28,label,lc,BIG,CENTRE);
  textf(s,ctx,x+4,36,151,28,value,vc,BIG,CENTRE);
  if(!controls){fill(x+14,72,131,2,RULE);if(d.count)fill(x+14,72,(int)d.value*131/127,2,TEXT);}
  for(u32 j=0;j<3&&j<d.count;j++){
   const MacroTargetDisplay *t=&d.targets[j];int top=MACRO_TARGET_TOP+(int)j*MACRO_TARGET_PITCH;
   u32 colour=macro_colour(t);
   /* "Tn Param" in the track colour (the number tells the track; Rajdhani 24 as every Playground label), Min / Max grey */
   {u32 k=0;if(t->track<8){label[k++]=(char)('1'+t->track);label[k++]=' ';}for(u32 j=0;j<11&&t->name[j];j++)label[k++]=t->name[j];label[k]=0;}
   textf(s,ctx,x+8,top,147,28,label,colour,BIG,0);
   macro_percent_label(label,"",t->from,t->low,t->high);textf(s,ctx,x+8,top+28,70,28,label,MUTED,BIG,0);
   macro_percent_label(label,"",t->to,t->low,t->high);textf(s,ctx,x+80,top+28,71,28,label,MUTED,BIG,1);
   int bx=x+10,bw=129,by=top+62;
   fill(bx,by,bw,2,RULE);
   if(t->high>t->low){
    int from=macro_bar_x(t->from,t->low,t->high,bx,bw),to=macro_bar_x(t->to,t->low,t->high,bx,bw);
    int left=from<to?from:to,right=from>to?from:to;if(right==left)right++;
    fill(left,by,right-left,2,colour);
    if(t->valid){int c=macro_bar_x(t->current,t->low,t->high,bx,bw);if(c<left)c=left;if(c>right)c=right;fill(c-1,by-5,2,12,TEXT);}
   }
   if(controls&&(int)i==selected&&j==tg)col_lines(x,top-6,159,76,colour);
  }
 }
 if(!controls)sel_lines(4,SEL_TOP_MIN,1272,MACRO_BODY_TOP-SEL_TOP_MIN-3);
 s->ground=0;(void)bar;
}
int fx_screen_active(void);
u32 fx_screen_bar(void);
int fx_screen_snapshot(u32*,u32*,int*);
int fx_screen_meter_snapshot(float*);
int fx_screen_select(void*,int,int);
static void segment(void *SURF,int x,int y,int ex,int ey,u32 colour){
 int dx=ex-x,dy=ey-y,sx=dx<0?-1:1,sy=dy<0?-1:1;
 if(dx<0)dx=-dx;if(dy<0)dy=-dy;int err=dx-dy;
 for(;;){fill(x,y,2,2,colour);if(x==ex&&y==ey)break;int e=2*err;if(e>-dy){err-=dy;x+=sx;}if(e<dx){err+=dx;y+=sy;}}
}
#if BENTO_FW<168
static void fx_decimal(char *out,int value){
 char digits[12];u32 n=0,k=0;unsigned v;
 if(value<0){out[k++]='-';v=(unsigned)(-(value+1))+1u;}else v=(unsigned)value;
 do{digits[n++]=(char)('0'+v%10u);v/=10u;}while(v&&n<sizeof(digits));
 while(n)out[k++]=digits[--n];out[k]=0;
}
static void fx_db(char *out,int value){
 u32 k=0;if(value>0)out[k++]='+';fx_decimal(out+k,value);while(out[k])k++;out[k++]=' ';out[k++]='d';out[k++]='B';out[k]=0;
}
static void fx_value(char *out,int value,const char *suffix){
 fx_decimal(out,value);u32 k=0;while(out[k])k++;
 while(*suffix&&k<23)out[k++]=*suffix++;out[k]=0;
}
#endif
static __attribute__((noinline,section(".text.bank1b"))) u32 fx_gr_tenths(u32 bits){ /* R6.14: moved from .pad2 (bank-1 cave) */
 u32 exponent=(bits>>23)&255u;
 if((bits>>31)||!exponent||exponent>=134u)return exponent>=134u?1000u:0u;
 if(exponent<123u)return 0;
 u32 shift=150u-exponent;
 return ((((bits&0x7fffffu)|0x800000u)*10u+(1u<<(shift-1)))>>shift);
}
#if BENTO_FW<168
static __attribute__((noinline,section(".stepstrings"))) void fx_gr_text(char *out,u32 bits){
 u32 exponent=(bits>>23)&255u;
 if(exponent>=134u){out[0]='>';out[1]='9';out[2]='9';out[3]=' ';out[4]='d';out[5]='B';out[6]=0;return;}
 u32 value=fx_gr_tenths(bits),k=0;fx_decimal(out,value/10u);while(out[k])k++;
 out[k++]='.';out[k++]=(char)('0'+value%10u);out[k++]=' ';out[k++]='d';out[k++]='B';out[k]=0;
}
static void fx_knobs(PG *s,void *bar,void *ctx){
 void *SURF=(void*)W(ctx,4);
 for(u32 i=0;i<8;i++){
  int x=6+159*(int)i;void *slot=(u8*)bar+0x38+i*0x468;
  char name[32],value[32];for(u32 j=0;j<31;j++){name[j]=B(slot,0x3f9+j);value[j]=B(slot,0xd9+j);}name[31]=value[31]=0;
  fill(x,8,159,68,BG);
  textf(s,ctx,x+4,8,151,28,name,TEXT,BIG,CENTRE);
  textf(s,ctx,x+4,34,151,30,value,TEXT,BIG,CENTRE);
 }
}
static void fx_section(PG *s,void *ctx,int x,int width,const char *name,int enabled,int active){
 void *SURF=(void*)W(ctx,4);
 u32 colour=enabled?TEXT:FAINT;
 textf(s,ctx,x+10,92,width-86,27,name,active?TEXT:MUTED,1,1);
 textf(s,ctx,x+width-72,92,62,28,enabled?"ON":"OFF",colour,BIG,2);
}
static int fx_eq_y(int top,int height,int db){
 if(db>12)db=12;if(db<-12)db=-12;
 return top+height/2-db*(height/2-8)/12;
}
static void fx_eq(PG *s,void *ctx,const int *v,u32 colour){
 void *SURF=(void*)W(ctx,4);int x=42,top=145,width=560,height=144,base=top+height/2;
 for(int i=-12;i<=12;i+=6){int y=fx_eq_y(top,height,i);fill(x,y,width,1,i?RULE:FAINT);}
 static const int offsets[7]={0,144,315,362,459,482,560};
 static const char *const freq[]={"20","120","1k","1.8k","6k","8k","20k"};
 int db[7]={v[2],v[2],0,v[4],0,v[7],v[7]};
 for(u32 i=0,qx=0,qy=0;i<7;i++){ /* q: the previous point */
  int px=x+offsets[i],py=fx_eq_y(top,height,db[i]);fill(px,top,1,height,RULE);
  if(i!=3&&i!=5)textf(s,ctx,px-30,296,60,28,freq[i],TEXT,BIG,CENTRE);
  if(i)segment(SURF,(int)qx,(int)qy,px,py,colour);
  qx=(u32)px;qy=(u32)py;
 }
 textf(s,ctx,14,top,24,28,"+",TEXT,BIG,CENTRE);
 textf(s,ctx,14,base-14,24,28,"0",TEXT,BIG,CENTRE);
 textf(s,ctx,14,top+height-28,24,28,"-",TEXT,BIG,CENTRE);
 static const int starts[3]={34,226,418},indices[3]={1,3,6},gains[3]={2,4,7};
 static const char *const bands[3]={"Low Shelf","Mid Peak","High Shelf"};
 for(u32 i=0;i<3;i++){
  char value[24];fx_value(value,v[indices[i]]," Hz");
  textf(s,ctx,starts[i],332,184,28,bands[i],TEXT,BIG,CENTRE);
  textf(s,ctx,starts[i],362,184,28,value,TEXT,BIG,CENTRE);
  fx_db(value,v[gains[i]]);textf(s,ctx,starts[i],392,184,28,value,colour,BIG,CENTRE);
 }
}
static void fx_compressor(PG *s,void *ctx,const int *v,u32 colour,int meter_valid,u32 meter_bits){
 void *SURF=(void*)W(ctx,4); int x=664,top=148,width=210,height=132,ratio=v[10]<1?1:v[10];
 for(int db=-60;db<=0;db+=20){int y=top+height-(db+60)*height/60;fill(x,y,width,1,db?RULE:FAINT);}
 for(int db=-60;db<=0;db+=20){int px=x+(db+60)*width/60;fill(px,top,1,height,RULE);}
 for(int i=0,qx=0,qy=0;i<=48;i++){ /* q: the previous point (same formula at i-1) */
  int input=-60+i*60/48,output=input<=v[9]?input:v[9]+(input-v[9])/ratio;
  int px=x+i*width/48,py=top+height-(output+60)*height/60;
  if(i)segment(SURF,qx,qy,px,py,colour);
  qx=px;qy=py;
 }
 textf(s,ctx,884,146,140,28,"GR (dB)",TEXT,BIG,CENTRE);
 fill(942,174,12,100,RAISED);
 if(meter_valid){
  u32 amount=fx_gr_tenths(meter_bits);if(amount>240u)amount=240u;
  u32 height=(amount*100u+120u)/240u;
  if(height)fill(942,274-(int)height,12,(int)height,colour);
  char reduction[24];fx_gr_text(reduction,meter_bits);
  textf(s,ctx,878,280,152,28,reduction,TEXT,BIG,CENTRE);
 }else textf(s,ctx,878,280,152,28,"Unavailable",FAINT,0,CENTRE);
 textf(s,ctx,662,332,172,28,"Threshold",TEXT,BIG,CENTRE);
 textf(s,ctx,844,332,172,28,"Ratio",TEXT,BIG,CENTRE);
 char value[24];fx_db(value,v[9]);textf(s,ctx,662,362,172,28,value,TEXT,BIG,CENTRE);
 fx_value(value,v[10],":1");textf(s,ctx,844,362,172,28,value,TEXT,BIG,CENTRE);
}
static void fx_clip(PG *s,void *ctx,const int *v,u32 colour){
 void *SURF=(void*)W(ctx,4);int x=1070,top=148,width=176,height=122;
 for(int i=0,qx=0,qy=0;i<=60;i++){ /* q: the previous point (same formula at i-1) */
  int input=-300+i*10,abs=input<0?-input:input,output;
  if(abs>30)output=input<0?-10:10;
  else output=input*(2700+input*input)/(2700+9*input*input);
  int px=x+i*width/60,py=top+height/2-output*height/26;
  if(i)segment(SURF,qx,qy,px,py,colour);
  qx=px;qy=py;
 }
 fill(x,top+height/2,width,1,RULE);fill(x+width/2,top,1,height,RULE);
 textf(s,ctx,x,332,width,28,"Ceiling",TEXT,BIG,CENTRE);
 char value[24];fx_db(value,v[17]);textf(s,ctx,x,362,width,28,value,TEXT,BIG,CENTRE);
}
static void track_fx_paint(PG *s,void *bar,void *ctx){
 if(!ctx||(!B(ctx,0)&&!B(ctx,1))||!s)return;
 void *SURF=(void*)W(ctx,4);if(!SURF)return;
 u32 bank=0,track=0;int v[18];if(!fx_screen_snapshot(&bank,&track,v))return;
 s->ground=BG;fill(0,8,1280,423,BG);fx_knobs(s,bar,ctx);
 fx_section(s,ctx,16,610,"EQ",v[0],bank==0);
 fx_section(s,ctx,646,382,"Compressor",v[8],bank==1);
 fx_section(s,ctx,1052,212,"Soft Clip",v[16],bank==2);
 u32 colour=NFN(0x08140ebc,u32(*)(u32))(track); /* R6.9: native track palette */
 union {float value;u32 bits;} reduction={0};
 int meter_valid=fx_screen_meter_snapshot(&reduction.value);
 fx_eq(s,ctx,v,colour);fx_compressor(s,ctx,v,colour,meter_valid,reduction.bits);fx_clip(s,ctx,v,colour);
 s->ground=0;
}
#else
/* Run 17: Track FX v5 (13 Nov; reference design/native/native_trackfx.png, mk34.py = the drawing maths).
   Encoder row on top in the thin frame (dim labels, white values, section On/Off and Auto Makeup as switch A);
   three sections side by side, the selected one (Left/Right, tap) in the thin frame, nothing dimmed; graphs in the
   selected track's colour with dim native-size (24 px) scales and no value text under them:
     EQ          response of the three bands (log 20 Hz..20 kHz, +-12 dB) with a marker on each band,
     Compressor  static transfer curve, input and output on the same -60..0 dB scale, 1:1 reference, knee exactly at
                 Threshold, slope 1/Ratio above it, threshold marker, gain-reduction meter,
     Saturator   a 0 dBFS sine in (dim) and the signal out (track colour) through the real curve: Drive into Soft
                 (DaisySP SoftClip) or Hard (clamp), the automatic compensation (1/Drive) and Level; dim lines at the
                 clip level Drive and Level imply. */
void pg_switch(void*,int,int,int);
#define FX_FRAME 0xa6u /* thin frame A, owner's (110,118,120) */
#define FX_SCALE 0xa6u /* dim scale text and labels */
#define FX_MARK 0xb3u  /* threshold marker, darker than the grid */
/* Shared curve helper (run 17; also the FX views' pictures): y[i] at x+i*step, 2 px wide, gaps closed vertically. */
/* Run 21 (choice B for the Mod FX pictures): colour bit 8 = fade out linearly over the outer quarter on each
   side (the alpha of the colour falls towards both ends; flat middle). */
#if BENTO_FW>=168
/* exp23 (23 Nov: "the curves are steppy", the FX views first): the curve is drawn with soft edges. The samples
   are whole pixels, so the sub-pixel height is rebuilt from the staircase itself: inside a run of equal samples whose
   neighbour run is one pixel higher or lower, the height glides towards the half-way point at the boundary (over half
   the run, 24 samples at most, so long flat stretches stay flat). A column then is: the row above at (1 - fraction) of
   the colour's alpha, one full row, the row below at the fraction - the palette's 16 alpha steps per colour
   (index = alpha<<4 | colour). Steeper parts (more than one pixel per sample) are drawn row by row the same way, sideways. Same 2 px weight. */
static void curve_px(void *SURF,int x,int top,int w,u32 c,int cov){
 int a=((int)(c>>4)*cov+128)>>8;if(a>0)fill(x,top,w,1,(u32)a<<4|(c&15u));
}
__attribute__((used,retain,noinline)) void pg_curve(void *SURF,int x,int n,int step,const short *y,u32 colour){
 int q=colour&0x100u?n/4:0;u32 c=colour&0xffu;int rs=0,re=-1,pv=0,pok=0,nv=0,nok=0;
 for(int i=0;i<n;i++){u32 k=c;
  if(i>re){ /* next run */
   pok=i>0&&(y[i]-y[i-1]==1||y[i-1]-y[i]==1);pv=i?y[i-1]:0;rs=i;re=i;while(re+1<n&&y[re+1]==y[i])re++;
   nok=re+1<n&&(y[re+1]-y[i]==1||y[i]-y[re+1]==1);nv=nok?y[re+1]:0;
  }
  if(q){int d=i<n-1-i?i:n-1-i;if(d<q){int a=((int)(c>>4)*d+q/2)/q;if(a<1)continue;k=(u32)a<<4|(c&15u);}}
  int v=y[i],b=i?y[i-1]:v,px=x+i*step,w=step>2?step:2;
  if(v-b>1||b-v>1){ /* steep: one soft-edged pixel pair per row, the x gliding from the last sample to this one */
   int dy=v-b,x0=px-step;
   for(int r=dy>0?b:v;r<=(dy>0?v:b)+1;r++){int t=r-b;if(dy>0){if(t>dy)t=dy;}else{if(t<dy)t=dy;if(t>0)t=0;}
    int xq=x0*256+t*step*256/dy,xi=xq>>8,f=xq&255;
    if(!f)fill(xi,r,2,1,k);else{curve_px(SURF,xi,r,1,k,256-f);fill(xi+1,r,1,1,k);curve_px(SURF,xi+2,r,1,k,f);}}
   continue;}
  int len=re-rs+1,h=len>48?48:len,dl=2*(i-rs)+1,dr=2*(re-i)+1,yq=v*256;
  if(pok&&dl<h)yq+=(pv-v)*128*(h-dl)/h;else if(nok&&dr<h)yq+=(nv-v)*128*(h-dr)/h;
  int top=yq>>8,f=yq&255;
  if(!f){fill(px,top,w,2,k);continue;}
  curve_px(SURF,px,top,w,k,256-f);fill(px,top+1,w,1,k);curve_px(SURF,px,top+2,w,k,f);
 }
}
#else
__attribute__((used,retain,noinline)) void pg_curve(void *SURF,int x,int n,int step,const short *y,u32 colour){
 int q=colour&0x100u?n/4:0;u32 c=colour&0xffu;
 for(int i=0;i<n;i++){u32 k=c;if(q){int d=i<n-1-i?i:n-1-i;if(d<q){int a=((int)(c>>4)*d+q/2)/q;if(a<1)continue;k=(u32)a<<4|(c&15u);}}
  int a=y[i],b=i?y[i-1]:a,lo=a<b?a:b,hi=a>b?a:b;fill(x+i*step,lo,step>2?step:2,hi-lo+2,k);}
}
#endif
/* exp54 (6 Dec): the Track FX v5 picture (knob row, EQ response, compressor transfer + GR meter, saturator
   curves; run 17..21 and exp13/14, see the history of this file) moved to the SD-card extension's overlay OVL_TFX
   (tools/ext/port/trackfx.c, the same code). Without ext.bin the Track FX page is not offered (fx_open). */
static void track_fx_paint(PG *s,void *bar,void *ctx){
 if(!ctx||(!B(ctx,0)&&!B(ctx,1))||!s||!W(ctx,4))return;
 ext_pg(1,(u32)s,(u32)bar,(u32)ctx,0);
}
#endif
static void track_fx_tick(void *bar,void *ctx){
 PG *s=state();if(!s||!ctx||!fx_screen_active()||(u32)bar!=fx_screen_bar())return;
 if(s->fx_valid&&TICK-s->fx_stamp<33u)return;s->fx_stamp=TICK;
 u32 bank=0,track=0;int v[FX_SNAP];if(!fx_screen_snapshot(&bank,&track,v))return;
 union {float value;u32 bits;} reduction={0};
 u32 meter_valid=(u32)fx_screen_meter_snapshot(&reduction.value);
 u32 words[22];words[0]=bank;words[1]=track;for(u32 i=0;i<18;i++)words[i+2]=(u32)v[i];
 words[20]=meter_valid;words[21]=meter_valid?reduction.bits:0;
 u32 hash=snapshot_hash(words,sizeof(words));
#ifdef TF_LADDER
 hash^=snapshot_hash(v+18,LD_N*sizeof(int))*2654435761u; /* Playground 1.1: a Ladder value repaints too */
#endif
 if(!s->fx_valid||s->fx_hash!=hash){s->fx_hash=hash;s->fx_valid=1;B(ctx,1)=1;}
}
void pg_fx_touch_down(void *bar,void *point){
 PG *s=state();if(!s||!point||(u32)bar!=fx_screen_bar())return;
 s->fx_touch=1;s->fx_x=(int)W(point,0);s->fx_y=480-(int)W(point,4);
}
void pg_fx_touch_up(void *bar,void *point){
 PG *s=existing();if(!s||!s->fx_touch)return;s->fx_touch=0;
 if(!point||(u32)bar!=fx_screen_bar())return;
 int x=(int)W(point,0),top=480-(int)W(point,4);
 int dx=x-s->fx_x,dy=top-s->fx_y;if(dx<0)dx=-dx;if(dy<0)dy=-dy;
 if(dx>30||dy>30)return;
 {extern int bar_switch_tap(void*,int);if(top<76&&bar_switch_tap(bar,x))return;} /* run 21: tappable switches */
 fx_screen_select(bar,x,top);
}
static void macro_editor_tick(void *bar,void *ctx){
 if(!ctx||perf_bar_kind(bar)!=3)return;PG *s=existing();if(!s){B(ctx,1)=1;return;}
 if(TICK-s->perform_stamp<100u)return;s->perform_stamp=TICK;
 u32 selected=perf_macro_focus(-1),edit=(u32)perf_macro_targets();
 if(s->perform_controls!=edit){B(ctx,1)=1;s->perform_controls=edit;}
 for(u32 i=0;i<8;i++){
  MacroDisplay d;macro_snapshot(i,&d);
  u32 h=snapshot_hash(&d,sizeof(d))^(selected==i?0x80000000u|perf_macro_target(-1)<<28:0); /* exp3r: the selected target repaints */
  if(!(s->perform_valid&(1u<<i))||s->perform_hash[i]!=h){B(ctx,1)=1;s->perform_hash[i]=h;s->perform_valid|=1u<<i;}
 }
}
/* Run 18 (13 Nov; reference design/native/native_perform.png, perform/mk29.py): Perform without the macro
   row. Row 0 (no encoders, our drawing): the 8 track names in their colours (selected: bold, full colour, a bar
   under it; tap or Left/Right select, perf_ui.c), the project key, the played chord's name (big, track colour;
   dimmed after release) and its notes, and a two-octave piano at its full height (130 px, held notes in the track
   colour, window follows the played notes; the piano/chord naming of 7b8b128, piano keys from a 12-note pattern).
   Rows 1/2 (Chord, Arp): 8 cells at the native 24 px, dim labels, white values; true two-state cells (and Arp
   Off/On) as switch style A without text; the active row in the thin frame A, the other dimmed. */
void pg_switch(void*,int,int,int);
int chord_keys_snapshot(u32,u32*,u32*,u32*);
int perf_notes_name(u32,const u32*,char*);
#define PERF_FRAME 0xa6u /* thin frame A (owner's ~(110,118,120)) */
#define PIANO_WHITE 0x62u /* run 21 (final): a calm grey, ~60 % of the A2 first tried (held notes stay vivid) */
#define PF_ROW1 5        /* Chord row top (lines 5 / 74; names at the native header ink y 11) */
#define PF_ROW2 77       /* Arp row top */
#define PF_ROW3 77       /* exp44: Play row top (second row; the arp row is gone) */
#define PF_MID 149       /* exp44: key / chord / notes / piano area 149..429 */
#define PF_PIANO 196      /* exp44: centred between the second row (ends 147) and the footer */
#define PF_PIANO_H 183
#define PF_STRIP 386     /* track names */
#define PF_LINE_UP (-3)  /* selection lines around the name, 6 px from its ink (390..406 measured on the render) */
#define PF_LINE_DN 27
static int key_on(const u32 *notes,u32 pitch){return pitch<128&&(notes[pitch>>5]>>(pitch&31u))&1u;}
static void pitch_text(char *out,u32 pitch){
 static const char *const names[12]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
 const char *p=names[pitch%12];u32 n=0;while(*p)out[n++]=*p++;
 int octave=(int)(pitch/12)-1;if(octave<0){out[n++]='-';octave=-octave;}
 out[n++]=(char)('0'+octave);out[n]=0;
}
static const char *desc_name(u32 key,u32 value){ /* a value's name from the native registry descriptor */
 u32 r=W((void*)0x30031484u,0);if(!r)return "";const char *const *t=(const char *const*)W((void*)(r+key*32),8);
 return t&&value<W((void*)(r+key*32),12)?t[value]:"";
}
static u32 perf_project(u32 *root,u32 *scale){
 u32 h=0;*root=*scale=0;if(!NFN(0x08133e54,int(*)(void*,u32*))(MODEL,&h)||!h)return 0;
 NFN(0x08133614,int(*)(void*,void*,u32,void*))(MODEL,&h,0x8eu,root);NFN(0x08133614,int(*)(void*,void*,u32,void*))(MODEL,&h,0x8du,scale);
 return *root|*scale<<8|1u<<16;
}
/* Last held notes stay (dimmed) after the release; a new track forgets them. */
static u32 keys_poll(PG *s){
 u32 owner=0,notes[4],held=0,root=128,any=0;
 /* Run 21 (exp8b: Multisample tracks showed no chord name and no notes): the M7 publishes the held keys under
    the TRACK handle of the pad record; the model owner (08133CFC) is the selected zone/layer on a Multisample track,
    so the compare failed there. The selected track's handle (native 0x131 index) is used on every track type. */
 {u32 t=(perf_display_state(0)>>8)&7u;if(!NFN(0x08133960,int(*)(void*,u32,u32*))(MODEL,t,&owner))owner=0;} /* the track the strip shows selected */
 if(!owner)NFN(0x08133cfc,int(*)(void*,u32*))(MODEL,&owner);
 /* exp15 (exp14: the Perform piano shows nothing for a Multisample track, every other type works): the audio
    core publishes under the handle of the pad record, which on a Multisample track is an object inside the track,
    not the track. Accept a published handle that lies within the selected track (two levels, checked once per pair). */
 {extern u32 chord_keys_track(void);u32 pub=chord_keys_track();
  if(pub&&owner&&pub!=owner){
   if(s->keys_alias_pub!=pub||s->keys_alias_owner!=owner){
    u32 ok=0,c=0,g=0;for(u32 i=0;i<32&&!ok&&ui_child(&owner,i,&c);i++){if(c==pub)ok=1;for(u32 j=0;j<32&&!ok&&ui_child(&c,j,&g);j++)if(g==pub)ok=1;}
    s->keys_alias_pub=pub;s->keys_alias_owner=owner;s->keys_alias_ok=ok;
   }
   if(s->keys_alias_ok)owner=pub;
  }else if(pub==owner)s->keys_alias_ok=0;}
 if(s->keys_owner!=owner){s->keys_owner=owner;s->keys_held=s->keys_valid=0;zero(s->keys_notes,sizeof(s->keys_notes));s->keys_name[0]=s->keys_list[0]=0;}
 if(chord_keys_snapshot(owner,notes,&held,&root)){
  for(u32 i=0;i<4;i++)any|=notes[i];
  if(any)for(u32 i=0;i<4;i++)s->keys_notes[i]=notes[i];
  s->keys_held=held&&any?held:0;s->keys_root=root;s->keys_valid=1;
 }
 u32 r,sc;return snapshot_hash(s->keys_notes,sizeof(s->keys_notes))^s->keys_owner^(s->keys_held*31u)^(s->keys_root<<16)^s->keys_valid^perf_project(&r,&sc)*977u^perf_display_state(0)*7919u;
}
static void perform_top(PG *s,void *ctx){
 void *SURF=(void*)W(ctx,4);u32 sel=(perf_display_state(0)>>8)&7u,colour=NFN(0x08140ebc,u32(*)(u32))(sel);
 /* Run 21 (owner's final layout, RUN21_COORDINATOR.md / design/run21/perform_owner_final.png): Chord and Arp rows at the
    top (perform_controls), key / chord name / notes and the piano in the middle (piano dimmed to ~60 %, 183 px), the
    track strip at the bottom above the footer: unselected names ~30 % dimmer, the selected one bold in its colour
    between two lines in its colour, centred on the text (option B, perform_strip_selection.png). */
 fill(0,PF_MID,1280,430-PF_MID,BG);
 /* exp17: no track strip; the track name is the footer title. */
 /* Key, chord name, notes (left, centred on x 190) */
 u32 root,scale;char line[48];u32 k=0;
 if(perf_project(&root,&scale)){const char *p="Key ";while(*p)line[k++]=*p++;p=desc_name(0x8eu,root);while(*p&&k<20)line[k++]=*p++;line[k++]=' ';p=desc_name(0x8du,scale);while(*p&&k<46)line[k++]=*p++;}
 line[k]=0;text_cached(s,ctx,8,20,PF_PIANO+8,340,28,line,MUTED,BIG,CENTRE);
 u32 first=128,last=0,total=0;
 for(u32 p=0;p<128;p++)if(key_on(s->keys_notes,p)){if(first==128)first=p;last=p;total++;}
 if(total){
  if(s->keys_held){
   u32 n=0;
   for(u32 p=first;p<=last;p++)if(key_on(s->keys_notes,p)){char note[6];pitch_text(note,p);u32 j=0;while(note[j])j++;
    if(n+j+5>=sizeof(s->keys_list)){s->keys_list[n++]=' ';s->keys_list[n++]='.';s->keys_list[n++]='.';break;}
    if(n)s->keys_list[n++]=' ';for(u32 q=0;q<j;q++)s->keys_list[n++]=note[q];}
   s->keys_list[n]=0;zero(s->keys_name,sizeof(s->keys_name));
   if(total==1)pitch_text(s->keys_name,first);
   else if(!(s->keys_held==1&&perf_notes_name(s->keys_root,s->keys_notes,s->keys_name))){const char *p="Notes";for(u32 i=0;p[i];i++)s->keys_name[i]=p[i];}
  }
 }
 u32 live=s->keys_held!=0,c=live?colour:(colour&15u)|0x90u; /* run 21: held notes vivid, released ones still clear */
 text_cached(s,ctx,9,20,PF_PIANO+44,340,64,s->keys_name[0]?s->keys_name:"--",s->keys_name[0]?c:FAINT,2u,CENTRE);
 text_cached(s,ctx,10,20,PF_PIANO+120,340,28,s->keys_list,live?MUTED:FAINT,BIG,CENTRE);
 /* Piano: 14 white keys of 58 px from x 400, top 46, 130 px high; the window starts at the lowest held C. */
 if(total){s->keys_stamp=first/12*12;if(s->keys_stamp>104)s->keys_stamp=104;}else if(!s->keys_stamp)s->keys_stamp=60;
 u32 lo=s->keys_stamp;
 static const u8 white[7]={0,2,4,5,7,9,11},black[5]={1,3,6,8,10},after[5]={0,1,3,4,5};
 for(u32 i=0;i<14;i++){
  u32 pitch=lo+12*(i/7)+white[i%7],on=key_on(s->keys_notes,pitch);int x=400+(int)i*58;
  fill(x,PF_PIANO,55,PF_PIANO_H,on?c:PIANO_WHITE);
  if(i%7==0){char label[6];pitch_text(label,pitch);s->ground=on?c:PIANO_WHITE;text_cached(s,ctx,11+i/7,x+2,PF_PIANO+PF_PIANO_H-24,51,20,label,BG,SMALL,CENTRE);s->ground=0;}
 }
 for(u32 i=0;i<10;i++){
  u32 pitch=lo+12*(i/5)+black[i%5],on=key_on(s->keys_notes,pitch);int x=400+(int)((i/5)*7+after[i%5]+1)*58-17;
  fill(x-1,PF_PIANO,37,PF_PIANO_H*61/100+2,BG);fill(x+1,PF_PIANO,33,PF_PIANO_H*61/100,on?c:0x12u);
 }
}
static void perform_controls(void*,void*,int);
static void perform_row(void *bar,void *ctx){
 if(!ctx||(!B(ctx,0)&&!B(ctx,1)))return;
 PG *s=state();if(!s||!W(ctx,4))return;
perform_controls(bar,ctx,6); /* exp17: the Play row (row 0) on top of the piano */
 s->ground=0;
 u32 h=keys_poll(s); /* a settled partial paint repeats nothing */
 if(!B(ctx,0)&&(s->perform_valid&256u)&&h==s->keys_hash&&s->perform_bar==W(bar,0x2c))return;
 s->perform_bar=W(bar,0x2c);s->keys_hash=h;perform_top(s,ctx);s->perform_valid|=256u;
}
static void perform_controls(void *bar,void *ctx,int kind){
 if(!ctx||(!B(ctx,0)&&!B(ctx,1)))return;
 PG *s=state();void *SURF=(void*)W(ctx,4);if(!s||!SURF)return;
 int top=kind==4?PF_ROW1:kind==5?PF_ROW2:PF_ROW3,active=((perf_display_state(0)>>16)&3u)==(kind==6?0u:(u32)kind-3u); /* exp17: 6 = Play */
 u32 h=snapshot_hash((u8*)bar+0x38,4)^(u32)active;
 for(u32 i=0;i<8;i++)h=h*31u^snapshot_hash((u8*)bar+0x38+i*0x468+0xd9,24)^H((u8*)bar+0x38+i*0x468,0x9c)^B((u8*)bar+0x38+i*0x468,0x30);
 if(!B(ctx,0)&&(s->perform_valid&(1u<<kind))&&s->perform_hash[kind-4]==h)return;
 s->perform_valid|=1u<<kind;s->perform_hash[kind-4]=h;
 s->ground=BG;fill(0,top,1280,70,BG);
 for(u32 i=0;i<8;i++){
  u8 *slot=(u8*)bar+0x38+i*0x468;if(B(slot,0x30)||!H(slot,0x9c))continue;
  char name[32],value[32];
  for(u32 j=0;j<31;j++){name[j]=B(slot,0x3f9+j);value[j]=B(slot,0xd9+j);}name[31]=value[31]=0;
  const char *label=name;if(name[0]=='A'&&name[1]=='r'&&name[2]=='p'&&name[3]==' ')label+=4; /* "Arp Mode" -> "Mode" */
  if(name[0]=='P'&&name[1]=='a'&&name[2]=='d'&&name[4]=='R'&&name[8]=='O')label="Pad Octave"; /* exp19: the native "Pad Row Offset" */
  int x=160*(int)i;u32 cell=13u+(u32)(kind-4)*16u+i; /* run 20: cached labels (kind 4 Chord, 5 Arp: 13..44; exp17 6 Play: 45..60, past 55 uncached) */
  text_cached(s,ctx,cell,x,top-1,160,28,label,active?MUTED:0xa6u,BIG,CENTRE);
  if(B(slot,0x9e)==6||(H(slot,0x9c)==0xa6u&&value[0]=='O'))pg_switch(SURF,x+58,top+31,value[0]=='O'&&value[1]=='n');
  else text_cached(s,ctx,cell+8,x,top+25,160,28,value,active?TEXT:0xb2u,BIG,CENTRE);
  {u32 k=H(slot,0x9c),b=k==0x8fu||k==0xb3u;if(b||k==0x8cu||k==0xaau){fill(x+75,top+58,3,3,b?FAINT:TEXT);fill(x+83,top+58,3,3,b?TEXT:FAINT);}} /* exp44: tap pair dots */
 }
 if(active)sel_lines(4,top,1272,70); /* run 21: open-sided white */
 s->ground=0;
}
/* exp19 (22 Nov: "whenever the instrument name or track name is shown in the footer ... it [should] have the
   respective track colour"): the footer's left text (root label +254) is drawn in the colour of the track whose name it
   starts with (the selected track first; Launch shows the cursor track), white otherwise. Checked ten times a second. */
static u32 footer_colour(const char *txt){
 u32 ink=0xf2u,cur=NFN(0x0812dc74,u32(*)(void*,u32))((u8*)MODEL+4,0x131);
 {extern int perf_macro_ink(void);int c=txt[0]=='M'?perf_macro_ink():-1;if(c>=0)return (u32)c;} /* exp3r: Macro view, target selected */
 if(txt[0])for(u32 k=0;k<9;k++){
  u32 i=k?k-1u:cur,h=0;char n[32];if(i>7||(k&&i==cur))continue;
  if(!NFN(0x08133960,int(*)(void*,u32,u32*))(MODEL,i,&h)||!h)continue;
  ui_name(&h,n);if(!n[0])continue;
  u32 j=0;while(j<23&&n[j]&&txt[j]==n[j])j++;
  if((!n[j]||j==23)&&(!txt[j]||txt[j]==':'||txt[j]==' '||j==23)){ink=NFN(0x08140ebc,u32(*)(u32))(i)&0xffu;break;}
 }
 return ink;
}
static u32 footer_key(const char *txt,u32 ink){u32 key=ink;for(u32 j=0;j<24&&txt[j];j++)key=key*31u+(u8)txt[j];return key;}
/* Right after every native header apply (build_fx.py: the apply hook calls this when the native function returns): the
   apply has just put the native white back on the label, and a changed text is painted after this - so the name is
   never seen in white first. No redraw is asked here. */
__attribute__((used,retain)) void pg_footer_after(void){
 u8 *t=(u8*)0x30034d48u+0x254u;if(W((void*)0x30034d48u,0)!=0x081b3680u)return;
 const char *txt=(const char*)t+0x31;u32 ink=footer_colour(txt);
 if(B(t,0x53)!=ink){B(t,0x53)=(u8)ink;B(t,0x5c)=1;}
 PG *ps=existing();if(ps)ps->footer_key=footer_key(txt,ink);
}
/* Ten times a second: the colour when nothing applied a header (the label's text stayed, its track changed). The label
   is redrawn through the native set-text (0817E85E marks it), once per new text/colour (a label's +31 is its text,
   not a flag). */
/* The native header apply (0817FAF8) is entered here (build_fx.py puts a branch at its start): our header preparation
   first (device_header_prepare, as before), then the native function itself - its displaced prologue and the rest at
   0817FAFC - and the footer colour when it returns. One C function instead of a stub (the stub area is full). */
__attribute__((naked,noinline)) static int header_native(void *root,void *out){__asm__("push.w {r4-r11,lr}\n ldr pc,=(0x0817fafc+1)\n .ltorg");}
__attribute__((used,retain)) int pg_header_apply(void *root,void *out){
 extern void device_header_prepare(void*);device_header_prepare(out);
 int r=header_native(root,out);pg_footer_after();return r;
}
void pg_footer_ink(void){
 PG *ps=existing();if(!ps||TICK-ps->footer_tick<100u)return;ps->footer_tick=TICK; /* (no .bss in the UI image) */
 u8 *t=(u8*)0x30034d48u+0x254u;if(W((void*)0x30034d48u,0)!=0x081b3680u)return;
 const char *txt=(const char*)t+0x31;u32 ink=footer_colour(txt);
 if(B(t,0x53)==ink)return;
 u32 key=footer_key(txt,ink);B(t,0x53)=(u8)ink;B(t,0x5c)=1;
 if(ps->footer_key!=key){ps->footer_key=key;
  char keep[32];u32 j=0;for(;j<31&&txt[j];j++)keep[j]=txt[j];keep[j]=0;
  NFN(0x0817e85e,void(*)(void*,const char*))(t,"");NFN(0x0817e85e,void(*)(void*,const char*))(t,keep);
  B(t,0x53)=(u8)ink;B(t,0x5c)=1;}
}
void pg_perform_tick(void *bar,void *ctx){
 if(!ctx)return;
 if(fx_screen_active()&&(u32)bar==fx_screen_bar()){track_fx_tick(bar,ctx);return;}
 if(!perf_bar_kind(bar))return;
 if(perf_bar_kind(bar)==3){macro_editor_tick(bar,ctx);return;}
 PG *s=existing();if(!s){B(ctx,1)=1;return;}
 if(perf_bar_kind(bar)!=1)return;
 if(TICK-s->perform_stamp<33u)return;s->perform_stamp=TICK;
 if(!(s->perform_valid&256u)||keys_poll(s)!=s->keys_hash)B(ctx,1)=1;
}
#include "kit_seq.h"
#ifdef BENTO_SYNCUSSION
int drum_panel(void*,u32*);
const char *drum_panel_label(u32,u32);
void drum_panel_cancel_touch(void){
 PG *s=existing();if(s)s->sync_valid=0;
}
/* exp10: the drum page remembers its active row (header = Mix, else synth) for the rest of the session. */
u32 pg_drum_header(int set){PG *s=state();if(!s)return 0;if(set>=0)s->drum_header=0x44480000u|(u32)set;return s->drum_header==0x44480001u;}
/* R6.4 (engine taps ignored until the page is re-entered; a touch at the
 * very top lights a white rectangle): the whole engine row belongs to us. Taps
 * off a button are swallowed (fader focus stays pinned), so the native focus
 * never takes the row. */
__attribute__((used,retain)) int drum_panel_point(void *widget,void *point,void **out){
 if(!point||B(widget,0x30)||drum_panel(widget,0)!=2)return 0; /* exp10: row 2 is hidden unless a step is held */
 int x=(int)W(point,0),y=(int)W(point,4),rx=(int)W(widget,4),ry=(int)W(widget,8),rw=(int)W(widget,12),rh=(int)W(widget,16);
 if(x<rx||x>=rx+rw||y<ry||y>=ry+rh)return 0;*out=widget;return 1;
}
void drum_panel_focus_fix(void);
__attribute__((used,retain)) int drum_panel_touch(void *bar,void *point,u32 id,int phase){
 if(kit_seq_holding())return kit_seq_strip_touch(bar,point,id,phase);
 u32 values[11];int row=drum_panel(bar,values);if(row==1&&phase==2)drum_panel_focus_fix(); /* R6.5 */
 if(row!=2)return 0;
 /* R6.5: engine switching on this screen is unreliable on hardware; the row stays visible but
  * untouchable (switch by loading a drum synth from the one-shot INST page). Every touch on the row is
  * swallowed; the press keeps the fader focus pinned. Run 14: the unreachable tap code is gone. */
 (void)id;if(!point)return 0;
 if(!phase)drum_panel_focus_fix();
 return 1;
}
#if BENTO_FW>=168
/* exp54 (6 Dec): the drum synth page picture (exp13 "drum option D": labels / values row, tiles with curves,
   held-step strip) moved to the SD-card extension's overlay OVL_DSY (tools/ext/port/drumsyn.c, the same code). The
   focus box is fixed here first, as before (the overlay code does not call back into the image's overlay stubs). */
static void panel_paint(void *bar,void *ctx){
 if(!ctx||(!B(ctx,0)&&!B(ctx,1))||!W(ctx,4))return;
 PG *s=state();if(!s)return;if(!drum_panel(bar,0))return;
 drum_panel_focus_fix(); /* R6.5: focus box stays on the selected row */
 ext_pg(39,(u32)s,(u32)bar,(u32)ctx,0);
}
#else
static STEP_DRAW void step_strip_paint(PG *s,void *ctx,void *bar,u32 model,u32 colour,const KitStep *step){
 (void)s;(void)model;(void)colour;(void)step;
 for(u32 i=0;i<8;i++){
  void *slot=(u8*)bar+0x38+i*0x468;
  if(B(slot,0x30))continue;
  FN(W((void*)W(slot,0),8),void(*)(void*,void*,void*))(slot,ctx,(u8*)bar+4);
 }
}
extern unsigned kit_seq_signature(void);extern int kit_seq_value(unsigned,int,int*);
/* Fader readout: number, unit (1 " Hz", 2 "%"), then the lock-state prefix. */
static int panel_value(char *value,u32 n,u32 unit,u32 key,int raw){
 number(value,n);u32 at=0;while(value[at])at++;
 if(unit==1){value[at++]=' ';value[at++]='H';value[at++]='z';}else if(unit==2)value[at++]='%';
 value[at]=0;
 int status=0;kit_seq_value(key,raw,&status);
 if(status==1||status==2){for(u32 j=at+1;j;j--)value[j]=value[j-1];value[0]=status==2?'*':'=';}
 return status;
}
/* exp13 drum page D pictures ("less hungry" than before, curved like the mockup). One routine: n points 2 px
   apart, gaps closed vertically, amounts a, b 0..100. Envelope e(i) in Q15 by one multiply per point; sine = parabolic, period 256. */
static int dsin(u32 p){int t=(int)(p&127u),y=t*(128-t)>>2;return p&128u?-y:y;} /* +-1024 */
static __attribute__((noinline)) void drum_tile(void *SURF,int x,int top,int w,int h,u32 kind,int a,int b,u32 colour){
 short y[424];int n=w/2;if(n>424)n=424;if(n<2)return; /* exp14: finer curves, a point every 2 px */
 int mid=top+h/2,amp=h*45/100,base=top+h-4;
 u32 k=32768u-32768u/(u32)(kind==1?4+b*n/400:kind==7?6+b*n/250:8+b*n/180); /* decay per point from b */
 u32 e=32768u,ph=0,step=(u32)((kind==6?1+b/20:3+a/9)*256*256/n),r=0x1234567u;
 for(int i=0;i<n;i++){
  int v;int env=(int)(e>>3); /* Q12 */
  switch(kind){
   case 0:v=mid-amp*env/4096*dsin(ph>>8)/1024;break;                                       /* ringing tone, pitch a, decay b */
   case 1:v=base-(h-8)*(20+a*80/100)/100*env/4096;break;                                    /* sweep: depth a, time b */
   case 2:{int s=n/14;v=i<s?base:i<s+2?base-(h-8)*(30+a*7/10)/100:base-(h-8)*b/160*env/4096;if(i==s+2)e=32768u;break;} /* click a, body b */
   case 3:r=r*1664525u+1013904223u;v=mid-amp*a/100*env/4096*((int)(r>>22)-512)/512;break;  /* noise burst */
   case 4:{int gap=n/(8+(100-a)/8),j=i%gap;if(i/gap>3)j=i-3*gap;v=base-(h-8)*7/10*(i/gap>3?env:j<gap/3?4096-j*4096*3/gap:0)/4096;break;} /* claps: spread a */
   case 5:{int t=(i*2-n)*1024/n,g=1+a/12,q=t*g;v=mid-amp*(q*1024/(1024+(q<0?-q:q)))*(1+g)/g/1024;break;} /* drive curve */
   case 6:v=mid-amp*(10+a*9/10)/100*dsin(ph>>8)/1024;break;                                   /* LFO: depth a, rate b */
   default:{int at=n*(5+a/3)/100;v=i<at?base-(h-8)*i/at:base-(h-8)*env/4096;if(i==at)e=32768u;} /* envelope: attack a, decay b */
  }
  y[i]=(short)v;ph+=step;if(kind!=7||i>=n*(5+a/3)/100)e=e*k>>15;
 }
 for(int i=0;i<n;i++){int c=y[i],d=i?y[i-1]:c,lo=c<d?c:d,hi=c>d?c:d;fill(x+i*2,lo,2,hi-lo+2,colour);} /* as pg_curve (1.6.8 only) */
}
static void panel_paint(void *bar,void *ctx){
 if(!ctx||(!B(ctx,0)&&!B(ctx,1))||!W(ctx,4))return;
 PG *s=state();if(!s)return;u32 values[11];int row=drum_panel(bar,values);if(!row)return;
 drum_panel_focus_fix(); /* R6.5: focus box stays on the selected row */
 u32 model=values[10];
 /* 0x131 is the native selected-track property key, not a model byte offset. */
 u32 track=NFN(0x0812dc74,u32(*)(void*,u32))((u8*)MODEL+4,0x131);
 u32 colour=track<8?NFN(0x08140ebc,u32(*)(u32))(track):TEXT;
 /* exp10 (drum_mix.png): with the Mix header active the synth body is dimmed. */
 int dim=row==1&&((W((void*)0x24043d20u,8)>>8)&1u);u32 ink=dim?MUTED:TEXT;if(dim)colour=MUTED;
 u32 hash=snapshot_hash(values,sizeof(values))^(u32)bar^(colour<<24)^kit_seq_signature()^(u32)dim;
 if(s->sync_view!=W(bar,0x2c)){s->sync_view=W(bar,0x2c);s->sync_valid=0;}
 u32 bit=1u<<(row-1);
 if(!B(ctx,0)&&(s->sync_valid&bit)&&s->sync_hash[row-1]==hash)return;
 void *SURF=(void*)W(ctx,4);int x=(int)W(bar,4),top=480-(int)W(bar,8)-(int)W(bar,16);
 fill(x,top,W(bar,12),W(bar,16),BG);s->ground=0;
 if(row==2&&top>0)fill(x,0,W(bar,12),top,BG); /* R6.5: the Mix strip (top, 73 px) leaves nothing above the engine row */
 if(row==1){fill(x,74,W(bar,12),top-74,BG);fill(x,SEL_TOP_MIN,W(bar,12),1,BG);} /* exp10: where the header's upper line was drawn (exp14: y 7) */
 KitStep step;if(row==2&&kit_seq_strip_snapshot(bar,&step)){step_strip_paint(s,ctx,bar,model,colour,&step);goto painted;}
 if(row==1){
  /* exp13 (18 Nov, canvas "Drum option D"): the one-shot Pad structure. The engine's controls are one label /
     value row at the encoder positions (selection: white lines above and below, open sides; none while the Mix header
     is active), picture tiles below, aligned with the encoders they belong to, curves in the selected track's colour.
     Section index<<4 | span in columns, consecutive from column 0; the last tile reaches the right edge. One small
     integer curve routine for every engine (drum_tile); the page repaints only when a value changes (hash above). */
  static const char *const heads[]={"Body","Sweep","Transient","Snappy","Noise","Spread","Drive","Tune","Envelope / Filter","Pitch Sweep","Pitch LFO + S&H","Shells"};
  static const u8 groups[6][4]={{0x04,0x12,0x22},{0xb4,0x31},{0x04,0x41},{0x04,0x51},{0x04,0x12,0x61},{0x71,0x83,0x92,0xa2}};
  static const u8 shape[12]={0,1,2,3,3,4,5,0,7,1,6,0}; /* per heading: 0 ringing tone, 1 sweep, 2 transient, 3 noise, 4 claps, 5 drive, 6 LFO, 7 envelope */
  const u8 *g=groups[model==15?5:(model-1)>>1] /* panel models 1,3,5,7,9,15 */;
  int metal=model==15;u32 count=model==1||metal?8:drum_count(model);int amount[8];
  if(!dim){fill(x,80,W(bar,12),1,TEXT);fill(x,146,W(bar,12),1,TEXT);}
  for(u32 i=0;i<8;i++){
   u32 index=metal&&i?(i==1?8:i-1):i; /* Metal: Tune, Attack, then its six controls */
   int a=(int)values[index];if(!i&&drum_family(model)==1)a=(a-25)*100/155;amount[i]=a<0?0:a>100?100:a;
   if(i>=count)continue;int col=x+159*(int)i;
   text_cached(s,ctx,i*2,col+4,84,150,26,drum_panel_label(model,index),MUTED,BIG,CENTRE);
   char value[24];int status=panel_value(value,i?values[index]:drum_tune_hz(model,values[0]),i?(metal?0:2):1,(metal?i==1:i==7)?NKEY(0x1b0u):kick_keys[index],(int)values[index]);
   text_cached(s,ctx,i*2+1,col+4,112,150,26,status==3?"Mixed":status==5?"Empty":status==4&&metal?"No lock":value,ink,BIG,CENTRE);
  }
  for(u32 i=0,at=0;i<4&&g[i];at+=g[i]&15u,i++){
   u32 span=g[i]&15u,last=i==3||!g[i+1];int tx=x+(int)at*159,tw=last?x+(int)W(bar,12)-tx:(int)span*159-4;
   frame(tx,162,tw,258,1,RULE);
   text_cached(s,ctx,50+i,tx,388,tw,26,heads[g[i]>>4],MUTED,BIG,CENTRE);
   drum_tile(SURF,tx+10,176,tw-20,200,shape[g[i]>>4],amount[at],span>1?amount[at+1]:amount[1],colour);
  }
  s->ground=0;
 }
painted:
 s->sync_hash[row-1]=hash;s->sync_valid|=bit;
}
#endif
/* R6.4: the drum Mix strip is painted natively, like every other header strip. */
#endif
/* exp37: on the Seq pages (17 piano / Seq / Auto, 27 steps / held step / Euclid) and the INSTR pages (07 08 09 0D 11
   as fx_ui.c inst_page, 14 pad recording) the encoder names are the Drummer view's grey (shade 11 of colour 6, #757C7B),
   values stay native (white). Set before the native paint (+5C: the label renders again once). */
#define SEQ_NAME 0xb6u
static int grey_page(void){u32 p=B(MODEL,0x12c);return p<64&&((p<32?0x122380u>>p:0u)&1u||p==0x27u);}
static void grey_names(void *bar){if(!grey_page())return;
 for(u32 k=0;k<8;k++){u8 *l=(u8*)bar+0x38+k*0x468+0x3c8;if(!B(l,0x30)&&B(l,0x53)!=SEQ_NAME)B(l,0x53)=SEQ_NAME;}}
 /* no +5C here (DEVICE168 Repaint: the native step bar puts its own colour back on a refreshed slot every tick, so a forced
    re-render was a repaint every frame): the label takes the grey whenever it renders anyway (page build, value change) */
/* exp3p (8 Dec): the Wavetable page's WT1 / WT2 / Sub On/Off cells (kick_ui.c wt_page_keys) are drawn as switch
   style A, as every other On/Off cell of ours: their value label is hidden while the native bar paints (or walks), then
   the switch is drawn in its place. Only these three keys: native two-state cells of the header keep their text. */
#ifdef BENTO_NO_ANALOG
int wt_switch_key(u32 key);
static void bar_switches(void *bar,void *ctx,void *clip,u32 native){
 u8 *v[8];u32 n=0;
 /* exp3t (hardware exp3s: a switch shone through on the Tracks page): strictly the Wavetable INST page (9) */
 if(B((void*)0x30024b00u,0x12c)==9)for(u32 k=0;k<8;k++){u8 *c=(u8*)bar+0x38+k*0x468,*l=c+0xa8;if(!B(c,0x30)&&B(c,0x9e)==6&&!B(l,0x30)&&wt_switch_key(H(c,0x9c))){B(l,0x30)=1;v[n++]=l;}}
 if(clip)((void(*)(void*,void*,void*))native)(bar,ctx,clip);else ((void(*)(void*,void*))native)(bar,ctx);
 void *SURF=ctx?(void*)W(ctx,4):0;
 for(u32 i=0;i<n;i++){u8 *l=v[i];B(l,0x30)=0;if(!SURF)continue;
  int lx=(int)W(l,4),lw=(int)W(l,12),lh=(int)W(l,16),ly=480-(int)W(l,8)-lh;
  fill(lx,ly,lw,lh,BG);pg_switch(SURF,lx+lw/2-22,ly+lh/2-10,B(l,0x31)=='O'&&B(l,0x32)=='n');}
}
#else
static void bar_switches(void *bar,void *ctx,void *clip,u32 native){if(clip)((void(*)(void*,void*,void*))native)(bar,ctx,clip);else ((void(*)(void*,void*))native)(bar,ctx);}
#endif
__attribute__((used,retain)) void pg_bar_paint(void *bar,void *ctx){
#ifdef BENTO_SYNCUSSION
 int sync=drum_panel(bar,0);
 if(sync==1||sync==2){panel_paint(bar,ctx);return;}
#endif
 if(fx_screen_active()&&(u32)bar==fx_screen_bar()){track_fx_paint(state(),bar,ctx);return;}
 int kind=perf_bar_kind(bar);if(kind==3){macro_editor(state(),bar,ctx);return;}if(kind==1){perform_row(bar,ctx);return;}
 if(kind>=4){if(kind!=5)perform_controls(bar,ctx,kind);return;} /* exp44: the arp bar is empty */
 if(output_view(bar)){
#if BENTO_FW>=168
  {extern int ext_drum(u32,u32,u32);ext_drum(18,(u32)bar,0);} /* exp3t (Swing flickered to Tempo): the Swing binding back before our row paints */
#endif
  output_row(bar,ctx);
#if BENTO_FW>=168
  {extern int ext_drum(u32,u32,u32);ext_drum(18,(u32)bar,(u32)ctx);} /* exp37 (no BPM/Swing dots on the Tracks page): this row is ours, the slope.c marks were never painted */
#endif
 }
 else{grey_names(bar);bar_switches(bar,ctx,0,(u32)NFN(0x0816faec,void*));
#if BENTO_FW>=168
  {extern int ext_drum(u32,u32,u32);ext_drum(18,(u32)bar,(u32)ctx);} /* exp36: filter slope / BPM-Swing marks (tools/ext/port/slope.c) */
#endif
 }
}
__attribute__((used,retain)) void pg_bar_walk(void *bar,void *ctx,void *clip){
#ifdef BENTO_SYNCUSSION
 int sync=drum_panel(bar,0);if(sync==1||sync==2)return;
#endif
 if(fx_screen_active()&&(u32)bar==fx_screen_bar())return;
 int kind=perf_bar_kind(bar);if(kind)return;
 if(output_view(bar))output_row(bar,ctx);
 else bar_switches(bar,ctx,clip,(u32)NFN(0x0816f9e8,void*));
}
/* Run 15 item C step 2 (13 Nov): the shared native SectionGroup (vtable slots 0 and 2, port/clean_blocks.py)
   in the Clean look. Run 16 (MAINTAINER RULE: no normal text below the native 24 px; design/native/native_settings_drum.png):
   tick (before the native tick, so the labels re-render before the first paint): section titles and cell names keep
   the native 24 px font and their native text, drawn dim (F6); values stay native (white, selection brightness);
   native value sliders keep their visibility (not touched). Walk: two-state cells (type +9E == 6, On/Off) show switch
   style A (design/switch_styles.png: 1 px outline pill 45x21, 13 px knob; On = white, knob right; Off = grey, knob
   left; no fill) instead of the text; the value label is hidden for the native walk only (restored after it).
   Groups whose bars we draw (drum panel, Perform/Macro, Track FX, outputs) stay native. No lines (title bars and the
   bottom separator are off by the step 1 constants). */
#include "port/clean_native.h"
static int sg_own(void *g){
 u32 n=W(g,0x204);if(n>4||B(g,0x30))return 1;
 for(u32 i=0;i<n;i++){void *bar=(void*)W(g,0x34+4*i);if(bar&&(perf_bar_kind(bar)||drum_panel(bar,0)||output_view(bar)||(fx_screen_active()&&(u32)bar==fx_screen_bar())))return 1;}
 return 0;
}
static void sg_ink(u8 *l,u32 ink){if(!B(l,0x30)&&(B(l,0x55)!=BIG||B(l,0x53)!=ink)){NFN(0x0817e810,void(*)(void*,u32))(l,BIG);B(l,0x53)=(u8)ink;B(l,0x5c)=1;}} /* +5C: re-render */
#define sg_dim(l) sg_ink(l,MUTED)
#if BENTO_FW>=168
/* Run 20 (14 Nov, RUN20_COORDINATOR.md): "Sample Pool" leaves the Tracks footer (it showed "Sample Pool: n
   CPU: n%") and is a readout on the Settings page, in the free 8th column of "Global Settings", drawn like the native
   cells beside it (their label/value styles and rows). The value is the native one the Tracks view keeps for its
   footer (view +4AB8, computed by 08162A28; 1.6.8 offset). */
static u8 *settings_pool_bar(void *g){
 if(B(MODEL,0x12c)!=0x1a||!W(g,0x204))return 0;
 const char *want="Global Settings";const u8 *t=(const u8*)g+0x44+0x31;
 for(u32 i=0;want[i];i++)if(t[i]!=(u8)want[i])return 0;
 u8 *bar=(u8*)W(g,0x34);u8 *free=bar?bar+0x38+7*0x468:0;
 if(!bar||B(bar,0x30)||B(bar+0x38+6*0x468,0x30)||(!B(free,0x30)&&(H(free,0x9c)||B(free,0x3c8+0x31))))return 0; /* 8th cell hidden or empty */
 return bar;
}
static u32 settings_pool_value(void){PG *s=existing();return s&&s->pool_view?W((void*)s->pool_view,0x4ab8):0xffffffffu;}
static void settings_pool_paint(void *g,void *ctx){
 u8 *bar=settings_pool_bar(g);PG *s=existing();if(!bar||!s||!ctx||!W(ctx,4))return;
 u32 n=settings_pool_value();s->settings_pool=n;if(n==0xffffffffu)return;
 char text[12];u32 k=0;{char r[11];u32 m=0;do{r[m++]=(char)('0'+n%10);n/=10;}while(n&&m<10);while(m)text[k++]=r[--m];text[k]=0;}
 u8 *ref=bar+0x38+6*0x468; /* the native cell left of the free column: its name label (+3C8) and value label (+A8) */
 const u8 *labels[2]={ref+0x3c8,ref+0xa8};const char *strings[2]={"Sample Pool",text};
 s->ground=0;
 for(u32 i=0;i<2;i++){const u8 *l=labels[i];int x=(int)W(l,4)+160,w=(int)W(l,12),h=(int)W(l,16),top=480-(int)W(l,8)-h;
  text_cached(s,ctx,48+i,x,top,w,h,strings[i],B(l,0x53),B(l,0x55),B(l,0x51));}
}
#endif
__attribute__((used,retain)) void pg_sg_tick(void *g,void *ctx){
 if(!sg_own(g))for(u32 i=0,n=W(g,0x204);i<n;i++){
  u8 *bar=(u8*)W(g,0x34+4*i);sg_dim((u8*)g+0x44+i*0x70);
  /* exp25 item 2a (exp24: the white frames were ugly): while a lock is mapping, the name and value of every cell
     a tap can NOT map are drawn in the grey of muted tracks (FAINT); mappable cells stay as they are. Back to the label
     grey (name) and the native white (value) when the mapping ends. */
  for(u32 k=0;bar&&k<8;k++){u8 *c=bar+0x38+k*0x468,*v=c+0xa8;if(B(c,0x30))continue;
   extern int locks_map_lockable(void*);extern u32 locks_arm(int);u32 a=locks_arm(-1);int grey=a&&a<=4u&&H(c,0x9c)&&!locks_map_lockable(c);
   sg_ink(c+0x3c8,grey?FAINT:grey_page()?SEQ_NAME:MUTED);   /* exp37: the Seq / INSTR pages' grey (else grey_names and this fought: a re-render every frame, DEVICE168 Repaint) */
   if(!B(v,0x30)&&(grey?B(v,0x53)!=FAINT:B(v,0x53)==FAINT)){B(v,0x53)=(u8)(grey?FAINT:TEXT);B(v,0x5c)=1;}}
 }
 ((void(*)(void*,void*))(SG_NATIVE_TICK|1u))(g,ctx); /* not translated: the address comes from port/clean_native.h */
 {extern void motion_display(void*);motion_display(g);} /* exp14: values follow Motion playback */
 /* Run 19 (rule, exp8 hardware): the row frame only shows when there are several rows to choose from. With
    fewer than two visible sections the native selection frame (+208) is hidden (+30 = 2: hidden by this rule, so
    it comes back when a second row appears, e.g. Mod FX -> Send FX). */
 {u32 shown=0;for(u32 i=0,n=W(g,0x204);i<n&&i<8u;i++){u8 *bar=(u8*)W(g,0x34+4*i);if(bar&&!B(bar,0x30))shown++;}
  u8 *f=(u8*)g+0x208;if(shown<2u)B(f,0x30)=2;else if(B(f,0x30)==2)B(f,0x30)=0;}
#if BENTO_FW>=168
 {PG *s=existing();if(ctx&&s&&settings_pool_bar(g)&&settings_pool_value()!=s->settings_pool)B(ctx,1)=1;} /* run 20: Sample Pool readout */
#endif
}
/* Switch style A at (x,top), 45x21: rounded outline (radius 10, row insets) and a 13 px knob. */
__attribute__((used,retain,noinline)) void pg_switch(void *SURF,int x,int top,int on){
 static const u8 ins[11]={7,5,3,2,2,1,1,0,0,0,0},kn[7]={6,6,6,5,5,4,2};
 u32 c=on?TEXT:0xa6u; /* Off grey (106,113,112) ~ owner's (110,116,118) */
 for(int r=0;r<21;r++){
  int d=r<=10?r:20-r,a=ins[d],b=d?(ins[d-1]>a+1?ins[d-1]-1:a):44-a;
  fill(x+a,top+r,b-a+1,1,c);if(d)fill(x+44-b,top+r,b-a+1,1,c);
 }
 for(int j=-6;j<=6;j++){int h=kn[j<0?-j:j];fill((on?x+33:x+11)-h,top+10+j,2*h+1,1,c);}
}
/* Switch A for every two-state cell of a SectionGroup page: the native value label is hidden while the native
   children draw (walk or, on 1.6.8, paint), then the switch is drawn in its place. Run 21: run 20 routed the paint
   pass through slot 1 (pg_sg_paint), which never reached the walk, so Settings showed "On"/"Off" text again
   (exp8b render: Sleep, Fixed Vel). Both slots now share this. */
static void sg_children(void *g,void *ctx,void *clip,u32 native){
 u8 *pills[32];u32 count=0;
 if(!sg_own(g))for(u32 i=0,n=W(g,0x204);i<n;i++){
  u8 *bar=(u8*)W(g,0x34+4*i);if(bar&&B(bar,0x30))continue; /* Run 16: hidden rows (FX views) draw no switch */
  for(u32 k=0;bar&&k<8;k++){
   u8 *c=bar+0x38+k*0x468,*value=c+0xa8;
   if(!B(c,0x30)&&B(c,0x9e)==6&&!B(value,0x30)&&count<32){B(value,0x30)=1;pills[count++]=value;}
  }
 }
 /* Run 21 (decision): the native section frame (+208) becomes thin white lines above and below the active
    row, open sides: hidden while the native children draw, then drawn here from its rectangle. */
 /* The box is not painted through this group's children, so it is kept hidden with our own flag value 3 ("shown,
    drawn as lines here"); the rules that hide it use 1/2 and show it with 0, which becomes 3 again here. */
 u8 *f=(u8*)g+0x208;if(!B(f,0x30))B(f,0x30)=3;
 ((void(*)(void*,void*,void*))native)(g,ctx,clip);
 void *SURF=ctx?(void*)W(ctx,4):0;
 if(B(f,0x30)==3&&SURF){int fx=(int)W(f,4),fw=(int)W(f,12),fh=(int)W(f,16),ft=480-(int)W(f,8)-fh;if(ft<SEL_TOP_MIN){fh-=SEL_TOP_MIN-ft;ft=SEL_TOP_MIN;}sel_lines(fx,ft,fw,fh);} /* exp14: a top line at y 4 is cut off by the panel */
 for(u32 i=0;i<count;i++){
  u8 *v=pills[i];B(v,0x30)=0;if(!SURF)continue;
  int lx=(int)W(v,4),lw=(int)W(v,12),lh=(int)W(v,16),ly=480-(int)W(v,8)-lh;
  fill(lx,ly,lw,lh,BG); /* the value text area (no On/Off text next to the switch) */
  pg_switch(SURF,lx+lw/2-22,ly+lh/2-10,B(v,0x31)=='O'&&B(v,0x32)=='n');
 }
}
__attribute__((used,retain)) void pg_sg_walk(void *g,void *ctx,void *clip){sg_children(g,ctx,clip,(u32)NFN(0x0816f9e8,void*));}
#if BENTO_FW>=168
/* Run 20: SectionGroup vtable slot 1 (port/clean_blocks.py; native 0816FAEC/1.6.8 08171C4C paints the children). */
__attribute__((used,retain)) void pg_sg_paint(void *g,void *ctx){
 sg_children(g,ctx,0,(u32)NFN(0x0816faec,void*));settings_pool_paint(g,ctx);
}
#endif
/* Run 16: native-size (24 px) centred text for the FX views (port/fxv_ui.c), through the cached labels. */
__attribute__((used,retain,noinline)) void pg_text(void *ctx,u32 index,int x,int top,int w,const char *str,u32 colour){
 PG *s=state();if(s&&ctx)text_cached(s,ctx,index,x,top,w,26,str,colour,BIG,CENTRE);
}
__attribute__((used,retain)) void pg_tracks_tick(void *view,void *ctx){
 NFN(0x08160a20,void(*)(void*,void*))(view,ctx);
 PG *s=existing();if(!s)return;
#if BENTO_FW>=168
 s->pool_view=(u32)view;
#endif
 if(ctx)for(u32 i=0;i<8;i++){
  void *col=(u8*)view+0x34+i*COLUMN_STRIDE;TrackPaint next;
  track_snapshot(col,view,i,&next,&s->tracks[i]);next.type=s->tracks[i].type;
  int changed=s->tracks_view!=(u32)view||!(s->tracks_valid&(1u<<i))||
   !equal(&next,&s->tracks[i],__builtin_offsetof(TrackPaint,meter));
  for(u32 k=0;k<2;k++)if((next.handle?meter_width(W(col,0x31c+k*0x4c),92):0)!=s->tracks[i].meter[k])changed=1;
  if(changed)B(ctx,1)=1;
 }
 if(s->output_stamp==TICK)return;s->output_stamp=TICK;
 for(u32 i=0;i<4;i++){
  u16 channel=(u16)(8+i);u32 left=0xc2700000u,right=left; /* -60 dB */
  if(!NFN(0x08138164,int(*)(void*,u16*,u32*,u32*))(MODEL,&channel,&left,&right))left=right=0xc2700000u;
  if(s->outputs[i][0]!=left||s->outputs[i][1]!=right){s->outputs[i][0]=left;s->outputs[i][1]=right;if(ctx)B(ctx,1)=1;}
 }
}
void pg_tracks_nav(void){
 PG *s=existing();if(!s)return;
 /* P168 exp3 (Level flashes while MIXER is held down on the Track view). The native press of MIXER
    navigates to the Mixer page even from itself (08142E58), and every navigation ended the Track overlay,
    so Level showed until the release. While the hold controls have MIXER down (K16 state: button 5) and
    we are on the Mixer page, the overlay survives that navigation; its encoder row is bound again. */
 u32 keep=s->compressor&&B(MODEL,0x12c)==0x1fu&&W((void*)0x24048cc0u,0)==0x354d5442u&&W((void*)0x24048cc0u,4)==5;
 s->tracks_valid=s->outputs_valid=s->tracks_view=0;
 s->touches=s->down_col=s->tap_col=0;
 s->mixer_valid=s->mixer_values=s->mixer_view=s->compressor=s->mixer_config=s->mixer_drag=0;
 s->compressor=keep;
}
__attribute__((used,retain)) void pg_tracks_event(void *view,void *event){
#if BENTO_FW>=168
 {u32 c=H(event,0);if(c==0x1078u){extern int fx_open(void*);fx_open(MODEL);return;}if(c==0x1077u)return;} /* run 17: footer Tracks | Track FX */
#endif
 NFN(0x08160fb4,void(*)(void*,void*))(view,event);
}
static u32 zone(void *col,void *point){
 u32 i;void *v=tracks_view(col,&i);
 if(!v||!point||B(col,0x30)||B(v,0x30)||B(MODEL,0x12c)!=TRACKS_PAGE)return 0;
 int x=(int)W(point,0),top=480-(int)W(point,4),left=10+159*(int)i;
 if(x<left||x>=left+149||top<73||top>=COLUMN_END-7)return 0;
 return top<161?1u:top<268?2u:top<351?3u:4u;
}
__attribute__((used,retain)) int pg_column_hit(void *col,void *point,void **out){
 if(!out||!zone(col,point))return 0;*out=col;return 1;
}
__attribute__((used,retain)) void pg_column_down(void *col,void *point,u32 id){
 u32 z=zone(col,point);if(!z)return;PG *s=state();if(!s)return;
 if(s->touches&&TICK-s->down_tick>1500u)s->touches=0;
 if(s->touches){s->cancelled=1;s->tap_col=0;s->touches++;return;}
 s->touches=1;s->cancelled=0;s->down_col=(u32)col;s->down_id=id;s->down_tick=TICK;
 s->down_x=(int)W(point,0);s->down_y=(int)W(point,4);s->down_zone=z;s->down_project=W(MODEL,0);s->down_handle=W(col,0x2dc);
}
__attribute__((used,retain)) void pg_column_move(void *col,void *point,u32 id){
 PG *s=existing();if(!s||!s->touches||!point)return;
 int dx=(int)W(point,0)-s->down_x,dy=(int)W(point,4)-s->down_y;
 if(s->down_col!=(u32)col||s->down_id!=id||dx>20||dx<-20||dy>20||dy<-20){s->cancelled=1;s->tap_col=0;}
}
__attribute__((used,retain)) void pg_column_up(void *col,void *point,u32 id){
 PG *s=existing();if(!s||!s->touches)return;
 pg_column_move(col,point,id);
 if(--s->touches)return;
 u32 z=zone(col,point),i;void *v=tracks_view(col,&i);
 if(s->cancelled||!z||z!=s->down_zone||TICK-s->down_tick>600u||s->down_project!=W(MODEL,0)||s->down_handle!=W(col,0x2dc)){s->tap_col=0;return;}
 u32 handle=W(col,0x2dc),project=W(MODEL,0);
 /* Run 21: with TRACKS held (K16 hold state 24048CC0, button 2) a tap anywhere on a column only selects that
    track (no mute, no XY toggle, no double tap) and marks the hold as used by a touch (2): the release goes back to
    the page the hold started on (fx_ui.c fx_dispatch, before the K16 release), with the new track selected. */
 {volatile u32 *k=(volatile u32*)0x24048cc0u;
  if(k[0]==0x354d5442u&&k[1]==2u&&v&&i<8){u32 ev[5]={NEV(0x7au),0,i,0,0};NFN(0x0816085c,int(*)(void*,void*))(v,ev);
   if(!k[2])k[2]=2; /* fx_dispatch returns on the release, keeping the new track */
   s->tap_col=0;return;}}
#if BENTO_FW>=168
 /* P168 exp8: a tap on the square (24 px at x+66, top 378, with a 10 px margin) toggles the track's XY send;
    no selection and no double tap into the sequencer there (the rest of the lower zone keeps both). */
 if(z==4&&handle&&i<8){int px=(int)W(point,0)-(6+159*(int)i),py=480-(int)W(point,4);
  if(px>=56&&px<100&&py>=368+COL_SQUARE&&py<412+COL_SQUARE){extern void xy_toggle_track(u32) __attribute__((weak));if(xy_toggle_track){xy_toggle_track(i);s->tap_col=0;return;}}}
#endif
 int twice=s->tap_col==(u32)col&&s->tap_handle==handle&&s->tap_zone==z&&s->tap_project==project&&TICK-s->tap_tick<450u;
 s->tap_col=0;
 if(z==1){
  if(handle){u32 muted=0;
   if(!ui_get(&handle,NKEY(0x13d),&muted)){
    NFN(0x08104c00,void(*)(const char*))("PG: mute read");return;
   }
   ui_post((u32)(0xd3),(u32)(handle),(u32)(NKEY(0x13d)),(u32)(!muted));
   u32 current=muted;
   if(ui_get(&handle,NKEY(0x13d),&current))
    NFN(0x08180b94,void(*)(void*,u32))(col,current!=0);
   else NFN(0x08104c00,void(*)(const char*))("PG: mute refresh");
  }
  return;
 }
 u32 event[5]={twice&&z==2?NEV(0x7bu):NEV(0x7au),0,i,0,0}; /* p171 s15: column tap events were raw 1.6.x numbers */
 NFN(0x0816085c,int(*)(void*,void*))(v,event);
 if(twice){
  if(z==4&&handle){u32 button[5]={NEV(0x73),0,11,0,0};NFN(0x08142afc,void(*)(void*,void*))(MODEL,button);}
  return;
 }
 if(z==2||z==4){s->tap_col=(u32)col;s->tap_handle=handle;s->tap_zone=z;s->tap_tick=TICK;s->tap_project=project;}
}


#define MIXER_VT 0x0819dd20u
#define MIXER_PAGE 0x1fu
#define MIXER_COLUMN 0x750u
#define MIXER_COMP 0x1076u
static const u16 mix_keys[4]={0x134,NKEY(0x13f),NKEY(0x140),NKEY(0x141)};
/* R6.4: Mixer > Track reuses the former compressor overlay: the mixer
   page stays, only the header strip shows the selected track's Level, Pan,
   Delay and Reverb sends (keys 134/13F/140/141 on the real track handle). */
static const u16 comp_keys[8]={0x134,NKEY(0x13f),NKEY(0x140),NKEY(0x141),0,0,0,0};
static void *mix_col(void *v,u32 i){return (u8*)v+0x34+i*MIXER_COLUMN;}
static void *mix_bar(void *v){return (u8*)v+0x7610;}
static int mix_get(u32 h,u32 key,int *value){
 return ui_get(&h,key,value);
}
static PG *mix_state(void *v){
 PG *s=state();if(!s)return 0;
 if(s->mixer_view!=(u32)v){
  s->mixer_view=(u32)v;s->mixer_valid=s->mixer_values=s->outputs_valid=0;
  s->mixer_config=0;s->mixer_overlay=~0u;
 }
 return s;
}
static void mix_values(PG *s,void *v){
 for(u32 i=0;i<8;i++){
  if(s->mixer_values&(1u<<i))continue;
  u32 h=W(mix_col(v,i),0x34);int good=1;
  for(u32 k=0;k<4;k++){
   int value=0;
   if(h&&!mix_get(h,mix_keys[k],&value))good=0;
   s->mix_value[i][k]=value;
  }
  if(good)s->mixer_values|=1u<<i;
  else NFN(0x08104c00,void(*)(const char*))("PG: mixer read");
 }
}
static void mix_snapshot(PG *s,void *v,u32 i,MixerPaint *n){
 void *c=mix_col(v,i);zero(n,sizeof(*n));n->handle=W(c,0x34);
 n->flags=B(c,0x3dd)|((u32)B(c,0x3e0)<<1)|((u32)B(c,0x3df)<<2)|
  ((u32)B(c,0x3e1)<<3)|((u32)B(v,0x9a08)<<4);
 {u32 k=H(v,0x75bc),m=0;if(!s->compressor)for(u32 j=1;j<4;j++)if(mix_keys[j]==k)m=j;n->flags|=m<<8;} /* exp23: the tab (value under the name) */
 for(u32 j=0;j<31;j++)n->name[j]=B(c,0x2a4+j);
 for(u32 k=0;k<4;k++)n->value[k]=s->mix_value[i][k];
 for(u32 k=0;k<2;k++)n->meter[k]=(u16)(n->handle?meter_width(W(c,0x498+k*0x4c),113):0);
}
static u32 digits(char *out,u32 n){
 char rev[12];u32 count=0;do{rev[count++]=(char)('0'+n%10);n/=10;}while(n);
 for(u32 i=0;i<count;i++)out[i]=rev[count-i-1];return count;
}
static void mix_db(char *out,int value){
 u32 at=0;if(value<0){out[at++]='-';value=-value;}
 at+=digits(out+at,(u32)value/1000);out[at++]='.';out[at++]=(char)('0'+(u32)value/100%10);
 out[at++]=' ';out[at++]='d';out[at++]='B';out[at]=0;
}
static int mix_bound(int value,int lo,int hi){return value<lo?lo:value>hi?hi:value;}
static void mix_strip(PG *s,void *v,void *ctx,u32 i){
 void *SURF=(void*)W(ctx,4);MixerPaint n;mix_snapshot(s,v,i,&n);MixerPaint *old=&s->mixer[i];
 int full=B(ctx,0)||!(s->mixer_valid&(1u<<i));
 int identity=full||n.handle!=old->handle||n.flags!=old->flags||!equal(n.name,old->name,32);
 int x=6+159*(int)i,selected=n.flags&1u,dim=n.flags&10u;
#if BENTO_FW>=168
 u32 colour=NFN(0x08140ebc,u32(*)(u32))(i),ground=selected?TINT(colour):BG;
#else
 u32 ground=selected?SELECTED:BG,colour=NFN(0x08140ebc,u32(*)(u32))(i);
#endif
 s->ground=ground;
 if(identity){
  column_head(s,ctx,SURF,i,x,ground,colour,n.handle?n.name:0,dim);
#if BENTO_FW>=168
  if(selected)col_lines(x,73,159,COLUMN_END-73,colour);
#endif
  column_marks(s,ctx,i,x,n.flags);
 }
#if BENTO_FW>=168
 /* exp23 Mixer strip (23 Nov, approved mockup mix_b3): name, the tab's value centred under it (dB on Level and
    Track, pan position on Pan, send amount on the send tabs); left of the strip centre the fader = two meter columns
    (dark above the white handle, a dim tint of the track colour from the foot up to the handle = the setting, the live
    signal bright inside); right of the centre, at the same distance, pan slider (as wide as the rings), Delay ring,
    Reverb ring, the lower ring standing on the fader's foot line. No labels, no marks for the active element. */
 if(n.handle){
  u32 mode=(n.flags>>8)&3u;
  if(identity||n.value[0]!=old->value[0]||n.meter[0]!=old->meter[0]||n.meter[1]!=old->meter[1]){
   int zero=MIX_F_END-MIX_F*60/66,pos=mix_bound(n.value[0],-60000,6000),fy=MIX_F_END-(pos+60000)*MIX_F/66000;
   fill(x+24,MIX_F_TOP-4,50,MIX_F+8,ground);
   /* exp24 item 12 (the "middle" weight, mix_mid.png): fader centre fc = x+48 (cx-32); meter columns 12 px with a 2 px gap
      from fc-14, corners rounded (r 1.5: the corner pixel knocked out); handle fc-19..fc+19, 4 px. */
   for(u32 k=0;k<2;k++){
    int bx=x+34+(int)k*14,height=(int)n.meter[k]*(MIX_F_END-zero)/113;
    fill(bx,MIX_F_TOP,12,fy-MIX_F_TOP,RAISED);fill(bx,fy,12,MIX_F_END-fy,(colour&15u)|0x50u);
    fill(bx,MIX_F_END-height,12,height,colour);
    fill(bx,MIX_F_TOP,1,1,ground);fill(bx+11,MIX_F_TOP,1,1,ground);fill(bx,MIX_F_END-1,1,1,ground);fill(bx+11,MIX_F_END-1,1,1,ground);
   }
   fill(x+29,fy-2,39,4,TEXT);
  }
  if(identity||n.value[mode]!=old->value[mode]){
   char value[20];int w=n.value[mode];
   if(!mode)mix_db(value,w);
   else if(mode==1){u32 at=0;if(w>-5&&w<5)value[at++]='C';else{value[at++]=w<0?'L':'R';value[at++]=' ';at+=digits(value+at,(u32)(w<0?-w:w)/10u);}value[at]=0;}
   else{u32 at=digits(value,(u32)mix_bound(w,0,1000)/10u);value[at++]=' ';value[at++]='%';value[at]=0;}
   text_cached(s,ctx,i*5+2,x+4,134,151,28,value,dim?FAINT:TEXT,TRACK_FONT,CENTRE);
  }
  if(identity||n.value[1]!=old->value[1]||n.value[2]!=old->value[2]||n.value[3]!=old->value[3]){
   /* exp24 item 12: rings radius 22, stroke 4 (two 2 px passes at 23 and 21), the lower one on the fader foot; pan
      track 4 px at y 247, centre mark 16 px, marker 6 x 18, all as wide as the rings (rc +-22). */
   int rc=x+112;fill(x+84,230,58,MIX_F_END+2-230,ground);
   fill(rc-22,247,45,4,0x42u);fill(rc,241,1,16,0xa2u);fill(rc+mix_bound(n.value[1],-1000,1000)*22/1000-3,240,6,18,colour);
   for(u32 k=0;k<2;k++){int cy=k?MIX_F_END-22:MIX_F_END-93,to=mix_bound(n.value[k+2],0,1000)*360/1000;
    for(int r=23;r>=21;r-=2){ring(SURF,rc,cy,r,0,360,0x42u);if(to)ring(SURF,rc,cy,r,0,to,colour);}}
  }
 }
#else
 if(n.handle){
  int meter_top=MIX_METER_TOP+MIX_METER_INSET;
  int meter_end=MIX_METER_END-MIX_METER_INSET;
  int span=meter_end-meter_top;
  for(u32 k=0;k<2;k++)if(identity||n.meter[k]!=old->meter[k]){
   u32 height=(u32)n.meter[k]*(u32)span/113u;
   fill(x+40+(int)k*12,meter_top,8,span,RAISED);
   fill(x+40+(int)k*12,meter_end-(int)height,6,(int)height,colour);
  }
  if(identity||n.value[0]!=old->value[0]){
   fill(x+76,meter_top-2,33,span+4,ground);fill(x+91,meter_top,2,span,RULE);
   int pos=mix_bound(n.value[0],-60000,6000);
   int fy=meter_end-(pos+60000)*span/66000-1;fill(x+78,fy,29,3,TEXT);
   char value[20];mix_db(value,n.value[0]);
   text_cached(s,ctx,i*5+2,x+4,MIX_METER_END+4,149,28,value,dim?FAINT:TEXT,TRACK_FONT,CENTRE);
  }
  for(u32 k=1;k<4;k++)if(identity||n.value[k]!=old->value[k]){
   int top=MIX_ROWS+MIX_ROW*((int)k-1);
   fill(x+4,top,149,MIX_ROW,ground);
   if(k==1){
    fill(x+28,top+11,100,1,RULE);fill(x+78,top+9,1,5,FAINT);
    fill(x+78+mix_bound(n.value[k],-1000,1000)/20,top+8,2,7,colour);
   }else{
    fill(x+14,top+11,129,2,RAISED);
    fill(x+14,top+11,mix_bound(n.value[k],0,1000)*129/1000,2,colour);
   }
  }
 }
#endif
 *old=n;s->mixer_valid|=1u<<i;s->ground=0;
}
static int mix_comp_key(u32 key){for(u32 i=0;i<4;i++)if(comp_keys[i]==key)return 1;return key==0x18||key==0xa9;}
/* Compressor keys are Project Settings: native binds them (like the Main
   output strip) to the project node from 08133E54, not global FFFFFFFE. */
extern u32 nav_track_index(void);
static __attribute__((noinline)) u32 mix_comp_handle(void){u32 h=0;return NFN(0x08133960,int(*)(void*,u32,u32*))(MODEL,nav_track_index(),&h)?h:0;}
static void mix_comp_config(PG *s,void *v){
 struct {u32 handles[8];u16 keys[8];int values[8];} config;
 u32 h=mix_comp_handle();
 if(!h){return;}
 for(u32 i=0;i<8;i++){
  config.handles[i]=h;config.keys[i]=comp_keys[i];config.values[i]=0;
#if BENTO_FW>=168
  /* exp23: Metronome and Main on encoders 7 and 8 of the Track tab, the same handles and keys as on the output
     row of the other tabs (mix_target output_keys 18 / A9, the output columns 14 and 15). */
  if(i>=6){u32 oh=W(mix_col(v,8+i),0x34);if(oh){config.handles[i]=oh;config.keys[i]=i==6?0x18:0xa9;}}
  if(config.keys[i]&&!mix_get(config.handles[i],config.keys[i],&config.values[i])){
#else
  if(comp_keys[i]&&!mix_get(h,comp_keys[i],&config.values[i])){
#endif
   NFN(0x08104c00,void(*)(const char*))("PG: comp read");return;
  }
 }
 NFN(0x08170394,void(*)(void*,void*))(mix_bar(v),&config);s->mixer_config=1;
}
static void mix_output(void *v,u32 i,char *lines){
 void *c=mix_col(v,8+i);zero(lines,64);
 if(i==4||i==5)return;
 for(u32 j=0;j<31;j++){lines[j]=B(c,0x2a4+j);lines[32+j]=B(c,0x1f5+j);}
}
/* Native setPage (0816E2A0) re-parents the footer root, popups and overlays
   under the active page; generic page paint/walk reach them as children. */
static void mix_foreign(void *v,void *ctx,void *clip,u32 slot){
 for(u32 c=W(v,0x1c);c;c=W((void*)c,0x24)){
  if(c-(u32)v<0x10000u||W((void*)c,0x2c)!=(u32)v||B((void*)c,0x30))continue;
  u32 f=W((void*)W((void*)c,0),slot*4);
  if(slot==2)FN(f,void(*)(void*,void*,void*))((void*)c,ctx,clip);
  else FN(f,void(*)(void*,void*))((void*)c,ctx);
 }
}
static void mix_paint_own(void *v,void *ctx){
 if((!B(ctx,0)&&!B(ctx,1))||!W(ctx,4))return;
 PG *s=mix_state(v);if(!s)return;mix_values(s,v);
 extern int macro_overlay(void);
 u32 overlay=macro_overlay()?2u:s->compressor?1u:0u;
 if(overlay){
  u8 full=B(ctx,0);int reset=full||s->mixer_overlay!=overlay;
  if(reset){void *SURF=(void*)W(ctx,4);fill(6,0,1272,73,BG);B(ctx,0)=1;}
  s->outputs_valid=0;NFN(0x0816faec,void(*)(void*,void*))(mix_bar(v),ctx);
  B(ctx,0)=full;
 }
 else{int drawn=s->mix_up!=(W(v,0x75b4)!=0);
  for(u32 i=0;i<8;i++){
  void *c=mix_col(v,8+i);char lines[64];zero(lines,sizeof(lines));
  /* The encoder binding buffer follows focus; output identity does not. */
  mix_output(v,i,lines);
  drawn|=output_cell(s,ctx,i,lines,W(c,0x498),W(c,0x4e4),i<4||i==7);
  }
  /* run 18: thin frame A on the active output row, after the cells (they fill their own ground) */
  /* run 21: open-sided thin white lines (decision); 3 px lower (top 5, bottom 72): on the device the top line at
     row 2 was cut off */
  /* exp23 (on the device only the lower line shows): while the row is selected both lines are drawn on EVERY
     paint pass, not only when a cell was redrawn, so nothing that repaints the top of the page can leave the upper one
     missing; leaving the row clears them once. */
  u32 up=W(v,0x75b4)!=0;if(up||(drawn&&s->mix_up)){void *SURF=(void*)W(ctx,4);u32 c=up?TEXT:BG;fill(4,SEL_TOP_MIN,1272,1,c);fill(4,72,1272,1,c);}s->mix_up=up; /* exp23: the upper line at 7 (rows above are not visible on the device, see SEL_TOP_MIN) */
 }
 s->mixer_overlay=overlay;
 for(u32 i=0;i<8;i++)mix_strip(s,v,ctx,i);
}
__attribute__((used,retain)) void pg_mixer_paint(void *v,void *ctx){
 if(!ctx)return;
 mix_paint_own(v,ctx);mix_foreign(v,ctx,0,1);
}
__attribute__((used,retain)) void pg_mixer_walk(void *v,void *ctx,void *clip){
 PG *s=existing();extern int macro_overlay(void);
 if(s&&s->mixer_view==(u32)v&&(s->compressor||macro_overlay()))
  NFN(0x0816f9e8,void(*)(void*,void*,void*))(mix_bar(v),ctx,clip);
 mix_foreign(v,ctx,clip,2);
}
static void mix_layout(void *v){
 int r[4]={6,407,1268,73};void *bar=mix_bar(v);
 FN(W((void*)W(bar,0),0x20),void(*)(void*,void*))(bar,r);
}
__attribute__((used,retain)) void pg_mixer_tick(void *v,void *ctx){
 NFN(0x081b5000,void(*)(void*,void*))(v,ctx);
 {extern void fx_tab_frame(void);if(B(MODEL,0x12c)==MIXER_PAGE)fx_tab_frame();} /* exp31: MIXER opens on Track without waiting for an M7 record */
 PG *s=existing();if(!s||s->mixer_view!=(u32)v||!ctx)return;
 extern int macro_overlay(void);
 int overlay=macro_overlay();
 if(s->compressor&&!overlay){
  void *slot=(u8*)mix_bar(v)+0x38;
  if(H(slot,0x9c)!=comp_keys[0]||W(slot,0x34)!=mix_comp_handle())s->mixer_config=0;
  if(!s->mixer_config)mix_comp_config(s,v);
 }
 if(!overlay&&(W(v,0x75b4)!=0)!=s->mix_up){s->outputs_valid=0;B(ctx,1)=1;} /* run 18: Up/Down or an output/strip tap moved the encoders */
 for(u32 i=0;i<8;i++){
  if(W(mix_col(v,i),0x34)!=s->mixer[i].handle)s->mixer_values&=~(1u<<i);
  if(!(s->mixer_values&(1u<<i)))B(ctx,1)=1;
  MixerPaint n;mix_snapshot(s,v,i,&n);
  if(!(s->mixer_valid&(1u<<i))||!equal(&n,&s->mixer[i],sizeof(n)))B(ctx,1)=1;
  if(!s->compressor&&!overlay){
   char lines[64];mix_output(v,i,lines);void *c=mix_col(v,8+i);
   if(!(s->outputs_valid&(1u<<i))||!equal(lines,s->output_text[i],64)||
      ((i<4||i==7)&&(meter_width(W(c,0x498),135)!=s->output_meter[i][0]||
                        meter_width(W(c,0x4e4),135)!=s->output_meter[i][1])))B(ctx,1)=1;
  }
 }
}
__attribute__((used,retain)) void pg_mixer_event(void *v,void *event){
 NFN(0x0814b98c,void(*)(void*,void*))(v,event);
 u32 code=H(event,0);if(B(MODEL,0x12c)!=MIXER_PAGE)return;
 PG *s=mix_state(v);if(!s)return;
 if(code==NEV(0x78)){mix_layout(v);s->mixer_values=s->mixer_valid=s->outputs_valid=0;s->mixer_overlay=~0u;}
 if(code==NEV(0xa8)||code==NEV(0xaa))s->mixer_values=0;
 if(code==NEV(0xc3)){
  u32 h=W(event,4),key=W(event,8);
  for(u32 i=0;i<8;i++)if(W(mix_col(v,i),0x34)==h)
   for(u32 k=0;k<4;k++)if(mix_keys[k]==key)s->mix_value[i][k]=(int)W(event,12);
  if(mix_comp_key(key))s->mixer_config=0;
 }
}
__attribute__((used,retain)) int pg_mixer_receive(void *v,void *event){
 if(B(MODEL,0x12c)!=MIXER_PAGE)return NFN(0x0814baea,int(*)(void*,void*))(v,event);
 PG *s=mix_state(v);if(!s)return 1;u32 code=H(event,0);
 #if BENTO_FW>=168
 /* exp24 item 6 (Solo / Mute lit on the first Mixer open after a new project, unlit afterwards). The native
    view starts with its Solo / Mute toggle on (ctor 0814CB28: +9A08 = 1, as stock shows it); our footer change on
    leaving sends the toggle once (root 7A -> 10D), so every later open was off. Each open (CD) now starts it off,
    through the native toggle (0814D838: flips +9A08 and posts the footer light). */
 if(code==NEV(0xcd)&&B(v,0x9a08)){u32 e[5]={NHID(0x10c),0,0,NHID(0x10c),0};NFN(0x0814baea,int(*)(void*,void*))(v,e);}
 #endif
 if(code==0x1087||code==MIXER_COMP){ /* R6.4: Track = overlay on the Mixer page */
  extern void mix_track_lights(int);
  s->compressor=1;s->mixer_config=s->outputs_valid=0;mix_comp_config(s,v);
  mix_track_lights(1);
  return 0;
 }
 if(s->compressor&&code==NEV(0xcf)&&mix_comp_key(W(event,8))){
  u32 h=mix_comp_handle();if(!h)return 0;
  /* P168 exp3 (old bug: the Track view encoders change the display but not the sound). The native
     Mixer view turns a slot's CF into D3 before it goes to the model (0814BB86), and the model's D3
     handler 08131AE0 updates the mixer strip of that track in the audio engine (0810B650 with the track
     index); CF (0813BFB0) only stores the value and addresses the engine by node handle. Send D3. */
  /* exp23: Metronome and Main live on the output columns. The native output row binds Metronome to the global node
     (FFFFFFFE, key 18) and Main to the project node (key A9); a global is written with CF (as the Settings page does),
     Main takes the D3 below with its own handle. */
  if(W(event,8)==0x18){ui_post(0xcf,0xfffffffeu,0x18,W(event,12));s->mixer_config=0;return 0;}
  if(W(event,8)==0xa9){h=W(mix_col(v,15),0x34);if(!h)return 0;}
  u32 e[5]={NEV(0xd3),h,W(event,8),W(event,12),0};
  NFN(0x081403ec,int(*)(void*,void*))(MODEL,e);s->mixer_config=0;return 0;
 }
 if(code>=NHID(0x108)&&code<=NHID(0x10b)&&s->compressor){extern void mix_track_lights(int);s->compressor=0;s->outputs_valid=0;mix_track_lights(0);}
 u32 strips=code>=NHID(0x108)&&code<=NHID(0x10b)&&W(v,0x75b4); /* exp12: a Level/Pan/Delay/Reverb tap after Up left the encoders on the outputs */
 if(strips)W(v,0x75b4)=0;
 int result=NFN(0x0814baea,int(*)(void*,void*))(v,event);
 if(strips){NFN(0x0814b814,void(*)(void*))(v);s->outputs_valid=0;}
 if(s->compressor)s->mixer_config=0;
 return result;
}
int pg_mixer_toolbar(void *model,void *out){
 if(B(model,0x12c)!=MIXER_PAGE)return 0;PG *s=existing();
 extern int header_fixed_tab(void*,unsigned,unsigned,const char*,int);
 for(u32 i=0;i<6;i++){
  void *record=(u8*)out+NOFF_HDR(0x74)+i*48;u32 id=H(record,44);
  if(id<NHID(0x108)||id>NHID(0x10c)||B(record,0x20))continue;
  if(s&&s->compressor){if(id<=NHID(0x10b))B(record,0x21)=0;continue;}
  /* Native 0x68 lights these widgets after the snapshot was taken; a stale
     record would make header_sync re-arm a relayout forever (W7 black footer). */
  /* exp22: the widget is found by its id in the applied footer (the snapshot from the native page still has the
     native order, the screen has Track first) */
  if(W(0x30034d48u,0)==0x081b3680u)for(u32 j=0;j<6;j++)if(H((u8*)0x30034d48u+0x34+NOFF_HDR(0x74)+j*48,44)==id){
   B(record,0x21)=B(0x30034d48u+(B(record,0x22)?NOFF_ROOT_TABS:NOFF_ROOT_SLOTS)+j*0xd0u,0xac)?1:0;break;}
 }
 void *removed=(u8*)out+NOFF_HDR(0x74)+4*48;int changed=0;
 if(H(removed,44)==MIXER_COMP){zero(removed,48);B(removed,0x20)=1;changed=1;}
 /* R6.2 (spec): Level, Track, Pan, Delay, Reverb, Solo / Mute. Track is
    the selected track's mix on one page (Mixer > Track, fx_ui MIX_VIEW). */
 u8 *r=(u8*)out+NOFF_HDR(0x74);
 /* exp22 (23 Nov): Track is the first tab: Track, Level, Pan, Delay Send, Reverb Send, Solo / Mute. */
 if(H(r,44)==NHID(0x108)&&H(r+48,44)==NHID(0x109)&&H(r+2*48,44)==NHID(0x10a)&&H(r+3*48,44)==NHID(0x10b)){
  for(u32 i=4;i>=1;i--)for(u32 j=0;j<48;j++)r[i*48+j]=r[(i-1)*48+j];
  header_fixed_tab(out,0,0x1087,"Track",0);changed=1;
 }
 if(H(r,44)==0x1087)changed|=header_fixed_tab(out,0,0x1087,"Track",s&&s->compressor);
 return changed;
}
/* R6.5 (Track lit briefly, Level relit, cycle broken): the footer
 * snapshot the MIXER cycle reads is rebuilt and applied at once, and the native
 * tab lights follow (68 off for the native tabs / on for Track, and back). */
__attribute__((noinline,section(".mixstrip"))) void mix_track_lights(int on){
 void *root=(void*)0x30034d48u;if(W(root,0)!=0x081b3680u)return;
 u32 e[5]={NEV(0x68),0,0x1087,(u32)on,0};FN(0x0817ffb9&~1u,void(*)(void*,void*))(root,e);
 if(on)for(u32 id=NHID(0x108);id<=NHID(0x10b);id++){e[2]=id;e[3]=0;FN(0x0817ffb9&~1u,void(*)(void*,void*))(root,e);}
 u8 snap[NSIZE_HDR];u8 *cur=(u8*)root+0x34;if(cur[NOFF_HDR(0x1c2)]!=MIXER_PAGE)return;
 for(u32 i=0;i<sizeof(snap);i++)snap[i]=cur[i];
 pg_mixer_toolbar(MODEL,snap);
 int changed=0;for(u32 i=0;i<sizeof(snap);i++)if(snap[i]!=cur[i]){changed=1;break;}
 if(!changed)return;B(root,NOFF_ROOT_LAYOUT)=1;NFN(0x0817faf8,void(*)(void*,void*))(root,snap);
}
u32 *pg_bars_word(void){PG *s=existing();return s?&s->bars_sticky:0;}
#if BENTO_FW>=168
int *pg_fx_acc(void){PG *s=existing();return s?&s->fx_type_acc:0;} /* exp3n: fxv_ui.c */
#endif /* exp23: the Bars encoders' stop counter */
int pg_mixer_compressor(void){PG *s=existing();return B(MODEL,0x12c)==MIXER_PAGE&&s&&s->compressor;}
/* Run 18 (approved design/mixer_updown.png, native_mixer_up.png): on the Mixer page Up puts the encoders on the
   output row, Down back on the strips (the footer mode, as a tap on an output / a strip does natively: view +75B4,
   rebind 0814B814); Left/Right select the previous/next track as a strip tap does (model event 37), no wrap. Natively
   the Mixer view ignores the arrow message (0814B98C handles A8/AD/C0/C3/C4 only). Track overlay: Up/Down stay with
   it (its strip is the selected track); Left/Right still pick the track. Press and release are consumed. */
int pg_mixer_arrow(u32 code,u32 index){
 PG *s=existing();void *v=s?(void*)s->mixer_view:0;
 if(!v||W(v,0)!=MIXER_VT||B(MODEL,0x12c)!=MIXER_PAGE||B(v,0x30))return 0;
 if(code!=0xaf)return 1;
 if(index==1||index==8){if(!s->compressor){W(v,0x75b4)=index==1;NFN(0x0814b814,void(*)(void*))(v);ui_commit();}return 1;}
 u32 cur=0;while(cur<8&&!B(mix_col(v,cur),0x3dd))cur++;if(cur>7)cur=0; /* exp12: the selected strip's own flag (+3DD, as drawn); MODEL+13C is not the selection on 1.6.8, so Right stuck on track 2 */
 int t=(int)cur+(index==9?1:-1);
 if(t>=0&&t<8){u32 h=W(mix_col(v,(u32)t),0x34);if(h){ui_post(0x37,h,(u32)t,0);if(s->compressor)mix_comp_config(s,v);ui_commit();}}
 return 1;
}
/* P168 exp5 (the MIXER cycle skips Delay). The cycle read the lit footer record, which the native
   header rebuild refreshes on its own schedule (stale between a tap and the next rebuild). The native
   Mixer view keeps its own mode (the shown property key at view+75BC); 1..4 = Level, Pan, Delay, Reverb. */
u32 pg_mixer_mode(void){PG *s=existing();void *v=s?(void*)s->mixer_view:0;
 if(!v||W(v,0)!=MIXER_VT||B(MODEL,0x12c)!=MIXER_PAGE)return 0;
 u32 k=H(v,0x75bc);for(u32 i=0;i<4;i++)if(mix_keys[i]==k)return i+1;return 0;}
static u32 mix_context(PG *s,void *v){return H(v,0x75bc)|((u32)B(v,0x9a08)<<16)|(s->compressor<<24);}
static u32 mix_zone(void *v,void *point,u32 *index){
 if(!point||B(v,0x30)||B(MODEL,0x12c)!=MIXER_PAGE)return 0;
 int x=(int)W(point,0)-6,top=480-(int)W(point,4);
 if(x<0||x>=1272)return 0;*index=(u32)x/159u;
 if(top>=0&&top<73)return 6;
 if(top>=COLUMN_END)return 0;
#if BENTO_FW<168
 if(top<MIX_METER_TOP-8)return 1;
#endif
#if BENTO_FW>=168
 /* run 22: the drags follow the new drawing - rail and value = Level, then the Delay bar, the Reverb bar, the pan line */
 /* exp23: head = number and name as before; below it the value and the left half are Level, the right half from 216
    down is pan (to 271), Delay (to 346), Reverb */
 if(top<MIX_METER_TOP-8)return 1; /* the head (number, name) as before: a tap toggles there */
 return (u32)x%159u<80u||top<216?2u:top<272?3u:top<347?4u:5u;
#else
 return top<MIX_ROWS?2u:top<MIX_ROWS+MIX_ROW?3u:top<MIX_ROWS+2*MIX_ROW?4u:top<MIX_ROWS+3*MIX_ROW?5u:9u;
#endif
}
__attribute__((used,retain)) int pg_mixer_hit(void *v,void *point,void **out){
 u32 i,z=mix_zone(v,point,&i);if(!out)return 0;
 /* Footer root is a native-parented child below the columns (see mix_foreign);
    the generic child hit-test that ends native 0814A7BC routes it. */
 if(!z)return point&&B(MODEL,0x12c)==MIXER_PAGE&&480-(int)W(point,4)>=COLUMN_END?
  NFN(0x0816fa10,int(*)(void*,void*,void**))(v,point,out):0;
 PG *s=existing();*out=z==6&&s&&s->compressor?mix_bar(v):v;return 1;
}
static u32 mix_target(void *v,u32 i,u32 z,u32 *key){
 static const u16 output_keys[8]={0x138,0x137,0x136,0x135,0,0,0x18,0xa9};
 *key=z==6?output_keys[i]:z==1?NKEY(0x13du):z>=2&&z<=5?mix_keys[z-2]:0;
 return z==6?(*key?W(mix_col(v,8+i),0x34):0):W(mix_col(v,i),0x34);
}
__attribute__((used,retain)) void pg_mixer_down(void *v,void *point,u32 id){
 u32 i,z=mix_zone(v,point,&i);if(!z)return;PG *s=mix_state(v);if(!s)return;
 if(s->touches&&TICK-s->down_tick>1500u)s->touches=0;
 if(s->touches){s->cancelled=1;s->touches++;return;}
 s->touches=1;s->cancelled=0;s->down_col=(u32)v;s->down_id=id;s->down_tick=TICK;
 s->down_x=(int)W(point,0);s->down_y=(int)W(point,4);s->down_zone=z;
 s->down_project=W(MODEL,0);u32 key;u32 h=mix_target(v,i,z,&key);s->down_handle=h;
 if(!h)return;
 if(z>=3&&z<=5){
  if(!mix_get(h,key,&s->drag_value)){
   s->cancelled=1;NFN(0x08104c00,void(*)(const char*))("PG: drag start");return;
  }
  s->drag_sent=s->drag_value;
 }
 if(z!=1){
  W(v,0x75b4)=z==6?1u:0u;
  NFN(0x0814b814,void(*)(void*))(v);
  if(z!=6){ui_post((u32)(0x37),(u32)(h),(u32)(i),(u32)(0));}
  if(s->compressor)mix_comp_config(s,v);
 }
 s->drag_context=mix_context(s,v);
}
__attribute__((used,retain)) void pg_mixer_move(void *v,void *point,u32 id){
 PG *s=existing();if(!s||!s->touches||!point||s->cancelled)return;
 u32 initial=(u32)(s->down_x-6)/159u,key=0;
 u32 h=mix_target(v,initial,s->down_zone,&key);
 if(s->down_col!=(u32)v||s->down_id!=id||W(MODEL,0)!=s->down_project||h!=s->down_handle||
    B(MODEL,0x12c)!=MIXER_PAGE||s->drag_context!=mix_context(s,v)){s->cancelled=1;return;}
 int dx=(int)W(point,0)-s->down_x,dy=(int)W(point,4)-s->down_y;
 if(s->down_zone==1){
  if(dx>20||dx<-20||dy>20||dy<-20)s->cancelled=1;return;
 }
 if(!h||s->down_zone==2||s->down_zone==6||s->down_zone==9)return;
 u32 registry=W((void*)0x30031484u,0);void *d=(void*)(registry+key*32u);
 if(!registry||H(d,0)!=key){s->cancelled=1;NFN(0x08104c00,void(*)(const char*))("PG: no bounds");return;}
 int delta=s->down_zone==3?mix_bound(dx,-100,100)*2000/100:mix_bound(dx,-129,129)*1000/129;
 int value=mix_bound(s->drag_value+delta,(int)W(d,16),(int)W(d,20));
 if(value==s->drag_sent)return;
 ui_post((u32)(0xd3u),(u32)(h),(u32)(key),(u32)((u32)value));
 if(!mix_get(h,key,&value)){s->cancelled=1;NFN(0x08104c00,void(*)(const char*))("PG: drag refresh");return;}
 s->drag_sent=value;
 s->mix_value[initial][s->down_zone-2]=value;
}
__attribute__((used,retain)) void pg_mixer_up(void *v,void *point,u32 id){
 PG *s=existing();if(!s||!s->touches)return;pg_mixer_move(v,point,id);
 if(--s->touches)return;
 u32 i,z=mix_zone(v,point,&i);
 if(s->cancelled||!z||z!=s->down_zone||TICK-s->down_tick>600u||
    i!=(u32)(s->down_x-6)/159u)return;
 if(z!=1)return;
 u32 key,h=mix_target(v,i,z,&key);int value=0;
 if(!h)return;
 if(!mix_get(h,key,&value)){NFN(0x08104c00,void(*)(const char*))("PG: m/s read");return;}
 ui_post((u32)(0xd3),(u32)(h),(u32)(key),(u32)(!value));
 if(!mix_get(h,key,&value)){NFN(0x08104c00,void(*)(const char*))("PG: m/s refresh");return;}
 NFN(0x08173a68,void(*)(void*,u32))(mix_col(v,i),value!=0);
 NFN(0x0814a828,void(*)(void*))(v);
}
int pg_mixer_bar_drag(void *bar,void *point,u32 id,int phase){
 void *v=(void*)W(bar,0x2c);PG *s=existing();
 if(!v||W(v,0)!=MIXER_VT||!s||s->compressor)return 0;
 extern int macro_overlay(void);
 if(phase==0){
  s->mixer_drag=0;if(macro_overlay())return 0;
  pg_mixer_down(v,point,id);return 0;
 }
 if(phase==2)s->touches=0;
 return 0;
}

/* ---------------------------------------------------------------------------
 * Piano grid (class 081B2BCC; Chord, Melodic Step, Sequence, Melodic Euclid and
 * the one-shot piano view). Native notes take their colour from grid+5274
 * (0817524E; muted one-shot rows use F6). Playground: notes in the current
 * track's colour (native 08140EBC(track number), as the Step view does).
 * Bar lines are made faint in build_fx.py (08176EE2 F6 -> 62).
 * ------------------------------------------------------------------------- */
#define MODEL_ ((void*)0x30024b00u)
void pg_grid_prepare(void *grid){
 u32 h=0,idx=0;
 if(!NFN(0x08133cfc,int(*)(void*,void*))(MODEL_,&h)||!h)return;
 NFN(0x08133614,int(*)(void*,void*,u32,void*))(MODEL_,&h,0x73,&idx);
 if(idx>7)return;
 u8 c=(u8)NFN(0x08140ebc,u32(*)(u32))(idx);
 u8 *g=(u8*)grid;
 if(g[0x5274]!=c){g[0x5274]=c;NFN(0x0817527e,void(*)(void*))(grid);g[0x4f0]=1;}
}

#define LAUNCH_VT 0x0819dce0u
#define LAUNCH_COLUMN_VT 0x081b298cu
#define LAUNCH_CELL_VT 0x081b2944u
#define LAUNCH_LABEL_VT 0x081b35c0u
#define LAUNCH_COLUMN_STRIDE 0x15c0u
#define LAUNCH_CELL_STRIDE 0x28cu
#define LAUNCH_SELECTED 0xa3u
#define LAUNCH_OUTLINE 0x22u
#define LAUNCH_MUTED 0x62u
#define LAUNCH_QUEUED 0x44cu
#define LAUNCH_WAITING 0xffffff38u
#define LAUNCH_SELECT 0x107au
#define LAUNCH_PLAY 0x107bu
#define LAUNCH_STOP 0x107cu

static void *launch_column(void *view,u32 track){
 return (u8*)view+0x34+track*LAUNCH_COLUMN_STRIDE;
}
static void *launch_cell(void *view,u32 track,u32 row){
 return (u8*)launch_column(view,track)+0x12c+row*LAUNCH_CELL_STRIDE;
}
static int launch_has_group(PG *s){
 for(u32 t=0;t<8;t++)if(s->launch_group[t])return 1;return 0;
}
static void launch_group_check(PG *s,void *view){
 u32 project=W(MODEL,0);
 if(s->launch_project!=project){
  s->launch_project=project;s->launch_select=0;s->launch_cur_t=s->launch_cur_r=0;
  zero(s->launch_group,sizeof(s->launch_group));
  s->launch_cells_valid[0]=s->launch_cells_valid[1]=0;B(view,0x39)=1;
 }
 for(u32 t=0;t<8;t++)if(s->launch_group[t]){
  void *col=launch_column(view,t);
  if(s->launch_row[t]>=8||W(col,0x124)!=s->launch_track[t]||
     W(launch_cell(view,t,s->launch_row[t]),0x278)!=s->launch_group[t])
   {s->launch_group[t]=0;s->launch_cells_valid[0]=s->launch_cells_valid[1]=0;B(view,0x39)=1;}
 }
}
int pg_launch_toolbar(void *model,void *out){
 if(B(model,0x12c)!=0x1e)return 0;
 extern int header_fixed_action(void*,unsigned,unsigned,const char*,int);
 PG *s=existing();int lit=s&&s->launch_project==W(model,0)&&s->launch_select;
 /* exp10 (launch.png): the footer title names the cursor clip, "<track>: <clip>" (the track alone on an empty cell). */
 void *v=s?(void*)s->launch_view:0;
 if(v&&W(v,0)==LAUNCH_VT){
  const char *a=(const char*)launch_column(v,s->launch_cur_t)+0x78+0x31,*c=(const char*)launch_cell(v,s->launch_cur_t,s->launch_cur_r)+0xe5;
  char t[32];u32 n=0;while(*a&&n<15)t[n++]=*a++;if(*c){t[n++]=':';t[n++]=' ';while(*c&&n<31)t[n++]=*c++;}t[n]=0;
  for(u32 i=0;i<=n;i++)B(out,i)=(u8)t[i];
 }
 int change=header_fixed_action(out,2,LAUNCH_SELECT,"Select",lit);
 change|=header_fixed_action(out,3,LAUNCH_PLAY,"Play",0);
 change|=header_fixed_action(out,4,LAUNCH_STOP,"Stop",0);return change;
}
/* Stock 08137F30..48 uses this exact native queue pair; 0813D02C uses
   64=0. The audio core retains ownership of launch/stop quantization. */
static void launch_group_action(PG *s,void *view,int play){
 launch_group_check(s,view);
 void *engine=(void*)W((void*)0x3000f650u,0);if(!engine)return;
 /* exp10: without a Select group, Play starts the cursor clip and Stop stops the cursor's track. */
 int group=launch_has_group(s);
 for(u32 t=0;t<8;t++)if(group?s->launch_group[t]!=0:t==s->launch_cur_t){
  if(!group){
   void *column=launch_column(view,t);s->launch_track[t]=W(column,0x124);s->launch_row[t]=s->launch_cur_r;
   if(!s->launch_track[t]||(play&&!W(launch_cell(view,t,s->launch_cur_r),0x278)))continue;
  }
  int row=-1,queued=-1;
  int pos=NFN(0x081322ac,int(*)(void*,u32,void*,void*))(MODEL,t,&row,&queued);
  if(play){
   if(queued==(int)s->launch_row[t]||(pos!=-1&&row==(int)s->launch_row[t]&&queued<0))continue;
   /* exp17 ("when a clip is playing it should look the same whether it got started via the touchscreen
      play or via the pads"): the pads' own launch (1.6.8 08137EC0, called by the pad handler 0813B514 with the
      model, &track id, row, 0, 1): the engine start for that row plus the model's own launch bookkeeping. */
   u32 id=s->launch_track[t];
   NFN(0x08136928,void(*)(void*,u32*,u32,u32,u32))(MODEL,&id,s->launch_row[t],0,1);
  }else if(pos!=-1||queued>=0)
   NFN(0x0810b5c8,void(*)(void*,u32,u32,u32))(engine,s->launch_track[t],0x64,0);
 }
}
/* P168 exp3 (the pad area marker is gone). Native 1.6.8 lights the pads from two clip rows:
 * row MODEL+2540 on pads 1-8 and the row below on pads 9-16 (08136AD6: ldr [model+2540]; row+1 -> pad
 * bit +8; set by the native pad handler 0813B4E8). Our cell painter replaces the native cell drawing,
 * so the cells of those two rows get a white outline here. 1.6.1 has no such rows. */
#if BENTO_FW>=168
static u32 launch_pad_row(u32 row){u32 top=W(MODEL,0x2540);return row==top?1u:row==top+1u?2u:0;}
#else
#define launch_pad_row(row) 0u
#endif
/* exp10 (launch.png): the arrows move a clip cursor, Left/Right = track, Up/Down = row (no wrap); on 1.6.8 the
   16-pad window (rows MODEL+2540 and the one below it, see launch_pad_row) follows when the cursor leaves it. Press
   and release are consumed (natively the Launch page has no arrow function of its own that we keep). */
int pg_launch_arrow(u32 code,u32 index){
 PG *s=existing();void *v=s?(void*)s->launch_view:0;
 if(!v||W(v,0)!=LAUNCH_VT||B(MODEL,0x12c)!=0x1e||B(v,0x30))return 0;
 if(code!=0xaf)return 1;
 launch_group_check(s,v);
 u32 t=s->launch_cur_t,r=s->launch_cur_r;
 if(index==0&&t)t--;if(index==9&&t<7)t++;if(index==1&&r)r--;if(index==8&&r<7)r++;
 s->launch_cur_t=t;s->launch_cur_r=r;
#if BENTO_FW>=168
 /* exp17 ("the pads only trigger seq1 and seq2 and dont update when i move the white rectangle"): the native
    window change (0813B4E8: store +2540, then 0813A880) also rebinds the pads; ours only stored the row.
    exp26 (on exp25: still only Seq 1 / Seq 2): the pad rows are the project property 71, and the native Launch
    scroll (1.6.1 0814A67E) changes it with the event {D4, project, 71, row} posted from the view (0816FC34); the model's
    handler (1.6.8 0813B4E8) then stores +2540, rebinds the pads AND sets the property and tells the audio core, which
    plays the pads. Storing +2540 ourselves only moved the lights. Now the same event, as the native scroll posts it. */
 u32 top=W(MODEL,0x2540),nt=r<top?r:r>top+1?r-1:top;
 if(nt!=top){W(v,0xe434)=nt;u32 ev[5]={NEV(0xd4),W((void*)0x30030164u,0),0x71,nt,0};NFN(0x0816fc34,void(*)(void*,void*))(v,ev);}
#endif
 s->launch_cells_valid[0]=s->launch_cells_valid[1]=0;B(v,0x39)=1;
 B((void*)0x30034d48u,NOFF_ROOT_LAYOUT)=1;ui_commit();return 1;
}
__attribute__((used,retain)) int pg_launch_event(void *view,void *event){
 u32 code=H(event,0);
 if(code<LAUNCH_SELECT||code>LAUNCH_STOP)
  return NFN(0x0814a0d0,int(*)(void*,void*))(view,event);
 PG *s=state();if(!s)return 0;
 launch_group_check(s,view);
 if(code==LAUNCH_SELECT){
  s->launch_select=!s->launch_select;
  ui_commit();
 }
 else launch_group_action(s,view,code==LAUNCH_PLAY);
 s->launch_cells_valid[0]=s->launch_cells_valid[1]=0;
 B(view,0x39)=1;return 0;
}
__attribute__((used,retain)) int pg_launch_column_event(void *column,void *event){
 void *view=(void*)W(column,0x2c);PG *s=existing();
 u32 code=H(event,0),row=W(event,8),track=W(column,0x14);
 if(view&&W(view,0)==LAUNCH_VT&&s&&s->launch_select&&track<8&&row<8&&
    (code==NEV(0x79)||code==NEV(0x7b))){
  launch_group_check(s,view);
  if(s->launch_select&&code==NEV(0x79)){
   void *cell=launch_cell(view,track,row);
   if(W(cell,0x278)&&W(column,0x124)){
    /* exp22 (23 Nov): a tap toggles the mark - the marked clip again = unmarked, another clip of the track = the mark moves */
    if(s->launch_group[track]==W(cell,0x278)&&s->launch_row[track]==row)s->launch_group[track]=0;
    else{s->launch_group[track]=W(cell,0x278);s->launch_track[track]=W(column,0x124);s->launch_row[track]=row;}
    s->launch_cells_valid[0]=s->launch_cells_valid[1]=0;
    B(view,0x39)=1;
   }
  }
 /* exp17 ("select should only make multiple sequences selectable via touchscreen and not change anything
    about the native behaviour"): the tap only adds the marking; single and double tap always go on to the native column. */
 }
 return NFN(0x08172a08,int(*)(void*,void*))(column,event);
}

static void launch_rect(void *widget,int x,int y,int w,int h){
 W(widget,4)=(u32)x;W(widget,8)=(u32)y;W(widget,12)=(u32)w;W(widget,16)=(u32)h;
}
static void *launch_view_for_cell(void *cell){
 if(W(cell,0)!=LAUNCH_CELL_VT)return 0;
 void *column=(void*)W(cell,0x2c);
 if(!column||W(column,0)!=LAUNCH_COLUMN_VT)return 0;
 void *view=(void*)W(column,0x2c);
 return view&&W(view,0)==LAUNCH_VT?view:0;
}
static void launch_prepare_state(PG *s,void *view){
 if(s->launch_view==(u32)view)return;
 s->launch_view=(u32)view;
 s->launch_cells_valid[0]=s->launch_cells_valid[1]=0;
 s->launch_headers_valid=0;
}
static int launch_set_rect(void *widget,int x,int y,int w,int h){
 if((int)W(widget,4)==x&&(int)W(widget,8)==y&&(int)W(widget,12)==w&&(int)W(widget,16)==h)return 0;
 launch_rect(widget,x,y,w,h);return 1;
}
/* P168 exp3 (the footer Play/Stop do nothing on 1.6.8; why they did not arrive at the view's
 * handler there is not established). The three footer actions are also taken at the model event
 * entry, where every header action passes before it is routed to a view, and consumed there, so they
 * run exactly once whichever way the native header delivers them. */
__attribute__((used,retain,noinline)) int pg_launch_action(void *event){
 u32 code=H(event,0);PG *s=existing();
 if(code<LAUNCH_SELECT||code>LAUNCH_STOP||B(MODEL,0x12c)!=0x1e||!s||!s->launch_view||W((void*)s->launch_view,0)!=LAUNCH_VT)return 0;
 pg_launch_event((void*)s->launch_view,event);return 1;
}
/* Same grid as Tracks/Mixer: 159 px columns from x6, header directly under the
   native top row (y73), eight 36 px clip rows ending above the footer. Every
   widget is checked each tick because native relayouts touch single columns. */
#define LAUNCH_HEAD 68
#define LAUNCH_ROW 36
static int launch_apply_layout(void *view){
 void *first=(u8*)view+0x34;
 if(W(view,0)!=LAUNCH_VT||W(first,0)!=LAUNCH_COLUMN_VT)return 0;
 int changed=0,cells=73+LAUNCH_HEAD+1;
 for(u32 track=0;track<8;track++){
  void *column=(u8*)view+0x34+track*LAUNCH_COLUMN_STRIDE;
  if(W(column,0)!=LAUNCH_COLUMN_VT)continue;
  int x=6+159*(int)track,head=480-73-LAUNCH_HEAD;
  changed|=launch_set_rect(column,x,480-COLUMN_END,159,COLUMN_END-73);
  changed|=launch_set_rect((u8*)column+0x34,x,head,0,0); /* native colour tile: paint only */
  changed|=launch_set_rect((u8*)column+0x78,x,head,159,LAUNCH_HEAD);
  changed|=launch_set_rect((u8*)column+0xe8,x,head,159,LAUNCH_HEAD);
  for(u32 row=0;row<8;row++){
   void *cell=(u8*)column+0x12c+row*LAUNCH_CELL_STRIDE;
   int y=480-cells-LAUNCH_ROW*((int)row+1);
   changed|=launch_set_rect(cell,x,y,159,LAUNCH_ROW);
   changed|=launch_set_rect((u8*)cell+0x34,x+2,y+2,155,LAUNCH_ROW-4);
   changed|=launch_set_rect((u8*)cell+0x68,x+2,y+2,155,LAUNCH_ROW-4);
   changed|=launch_set_rect((u8*)cell+0x1fc,x,y,159,LAUNCH_ROW);
   changed|=launch_set_rect((u8*)cell+0x238,x+2,y+2,155,LAUNCH_ROW-4);
  }
 }
 if(changed){PG *s=existing();if(s&&s->launch_view==(u32)view)s->launch_cells_valid[0]=s->launch_cells_valid[1]=s->launch_headers_valid=0;}
 return changed;
}
void pg_header_names(void *view);
__attribute__((used,retain)) void pg_launch_tick(void *view,void *ctx){
 pg_header_names(view);
 NFN(0x0814a7a4,void(*)(void*,void*))(view,ctx);
 PG *s=state();if(s){
  launch_group_check(s,view);
  for(u32 i=0;i<64;i++){
   LaunchCellPaint *c=&s->launch_cells[i];
   if((s->launch_cells_valid[i>>5]&(1u<<(i&31u)))&&((c->selected>>2)&3u)!=launch_pad_row(i&7u)){B(view,0x39)=1;if(ctx)B(ctx,1)=1;break;} /* exp3: the pad rows moved */
  }
  /* exp17: the native selection (cell+288) moves without asking a hidden cell to repaint; when it differs from what a
     cell shows (empty: the frame; filled, outside Select/group: the ground), every cell is offered a repaint and the
     paint cache redraws the changed ones. */
  int native=!s->launch_select&&!launch_has_group(s);
  for(u32 i=0;i<64;i++){
   if(!(s->launch_cells_valid[i>>5]&(1u<<(i&31u))))continue;
   void *cell=launch_cell(view,i>>3,i&7u);LaunchCellPaint *c=&s->launch_cells[i];u32 sel=B(cell,0x288)!=0;
   if(W(cell,0x278)!=c->clip||(!c->clip&&((c->selected>>4)&1u)!=sel)||(c->clip&&native&&(c->selected&1u)!=sel)){
    B(view,0x39)=1;if(ctx)B(ctx,1)=1;break;
   }
  }
 }
 if(launch_apply_layout(view)&&ctx)B(ctx,1)=1;
}
static int launch_should_paint(void *ctx){
 if(!ctx||(!B(ctx,0)&&!B(ctx,1)))return 0;
 return 1;
}
__attribute__((used,retain)) void pg_launch_cell_paint(void *cell,void *ctx){
 void *view=launch_view_for_cell(cell);
 if(!view||!launch_should_paint(ctx)){
  NFN(0x0816faec,void(*)(void*,void*))(cell,ctx);return;
 }
 PG *s=state();if(!s){NFN(0x0816faec,void(*)(void*,void*))(cell,ctx);return;}
 launch_prepare_state(s,view);
 void *SURF=(void*)W(ctx,4);
 if(!SURF){s->launch_view=0;NFN(0x0816faec,void(*)(void*,void*))(cell,ctx);return;}
 u32 track=W(W(cell,0x2c),0x14),row=W(cell,0x14),index=track*8+row;
 if(track>=8||row>=8){NFN(0x0816faec,void(*)(void*,void*))(cell,ctx);return;}
 void *status=(u8*)cell+0x34;LaunchCellPaint next;zero(&next,sizeof(next));
 /* exp10 (launch.png): playing = faint track-colour fill + white name; queued = 1 px track-colour outline +
    white name; stopped = grey name; empty = blank; the cursor = white 2 px frame. No triangles, bars or progress line:
    the status is kept as a state (0 stopped, 1 playing, 2 queued), so the moving play position repaints nothing. */
 next.clip=W(cell,0x278);u32 st=W(status,0xa8);
 next.status=st<=1000u?1u:st==LAUNCH_QUEUED||st==LAUNCH_WAITING?2u:0u;
 /* exp22 (23 Nov: "i am not sure if it doesnt work or just doesnt show"): a Select mark is bit 5 and is drawn as
    the same white 2 px frame as the arrow cursor, on every marked clip; bit 0 stays the native selection (Select off). */
 {int grp=s->launch_select||launch_has_group(s);
  next.selected=grp?0:B(cell,0x288)!=0;
  if(grp&&s->launch_group[track]&&s->launch_group[track]==next.clip&&s->launch_row[track]==row)next.selected|=32u;}
 next.colour=NFN(0x08140ebc,u32(*)(u32))(track);
 next.selected|=(track==s->launch_cur_t&&row==s->launch_cur_r)<<1;
 next.selected|=launch_pad_row(row)<<2;
 /* exp17 ("i definitly need to see if an empty cell is selected"): the native selection on an empty cell (the
    paste target) = a 2 px frame in the selection colour inside the cursor frame; the ground stays blank (exp13). */
 next.selected|=(!next.clip&&B(cell,0x288)!=0)<<4;
 for(u32 i=0;i<sizeof(next.name)-1&&B(cell,0xe5+i);i++)next.name[i]=(char)B(cell,0xe5+i);
 u32 mask=1u<<(index&31u),bank=index>>5;
 LaunchCellPaint *old=&s->launch_cells[index];
 int full=B(ctx,0)!=0;
 if(!full&&(s->launch_cells_valid[bank]&mask)&&equal(old,&next,sizeof(next)))return;
 int x=(int)W(cell,4),top=480-(int)W(cell,8)-(int)W(cell,16);
 int w=(int)W(cell,12),h=(int)W(cell,16);
 /* exp13 (photo 18 Nov): the alpha-2 tint was barely visible on the device; playing = alpha 6 of 15. An empty
    cell stays blank (the native selection flag on an empty cell drew the grey selection ground under the cursor). */
 u32 shown=next.clip?next.status:0u,ground=shown==1u?((next.colour&15u)|0x60u):(next.selected&1u)&&next.clip?LAUNCH_SELECTED:BG;
 fill(x,top,w,h,BG);fill(x+3,top+1,w-6,h-2,ground);frame(x+3,top+1,w-6,h-2,1,shown==2u?next.colour:LAUNCH_OUTLINE);
 /* exp24 item 2 (exp23: "Select allows multiple clips per track"): the arrow cursor drew the same frame as a
    mark, so a track showed two framed clips while marking. In Select mode only the marks (one per track) are framed. */
 if((next.selected&32u)||((next.selected&2u)&&!s->launch_select))frame(x+3,top+1,w-6,h-2,2,TEXT);
 if(next.selected&16u)frame(x+5,top+3,w-10,h-6,2,LAUNCH_SELECTED);
 if(next.clip&&next.name[0]){
  s->ground=ground;
  textf(s,ctx,x+8,top+4,w-16,h-8,next.name,shown?TEXT:LAUNCH_MUTED,TRACK_FONT,CENTRE);
  s->ground=0;
 }
 if((next.selected>>2)&3u){ /* exp3: white outline around the two rows the pads launch */
  fill(x,((next.selected>>2)&3u)==1?top:top+h-1,w,1,TEXT); /* run 21: thin white lines, open sides (was 2 px with ends) */
 }
 *old=next;s->launch_cells_valid[bank]|=mask;
}
__attribute__((used,retain)) void pg_launch_cell_walk(void *cell,void *ctx,void *clip){
 (void)clip;
 void *view=launch_view_for_cell(cell);PG *s=existing();
 if(view&&s&&s->launch_view==(u32)view)return;
 NFN(0x0816f9e8,void(*)(void*,void*,void*))(cell,ctx,0);
}
__attribute__((used,retain)) void pg_launch_header_paint(void *label,void *ctx){
 if(W(label,0)!=LAUNCH_LABEL_VT){
  NFN(0x0817e780,void(*)(void*,void*))(label,ctx);return;
 }
 void *column=(void*)W(label,0x2c);
 /* exp17 (photo 22 Nov: a stopped clip showed its name on a tight blue box): every Launch cell holds a stock
    name label (cell -> status widget -> label), normally hidden. When the firmware shows and repaints it, it drew its
    stock selection look over ours. On our Launch view that label never paints; the cell is redrawn our way instead. */
 void *owner=column?(void*)W(column,0x2c):0;
 if(owner&&W(owner,0)==LAUNCH_CELL_VT&&launch_view_for_cell(owner)){
  PG *ps=existing();u32 t=W(W(owner,0x2c),0x14),r=W(owner,0x14);
  if(ps&&ps->launch_view==(u32)launch_view_for_cell(owner)){
   if(t<8&&r<8)ps->launch_cells_valid[(t*8+r)>>5]&=~(1u<<((t*8+r)&31u));
   pg_launch_cell_paint(owner,ctx);return;
  }
 }
 void *view=column&&W(column,0)==LAUNCH_COLUMN_VT?(void*)W(column,0x2c):0;
 if(!view||W(view,0)!=LAUNCH_VT||label!=(u8*)column+0x78){
  NFN(0x0817e780,void(*)(void*,void*))(label,ctx);return;
 }
 if(!launch_should_paint(ctx))return;
 PG *s=state();if(!s)return;launch_prepare_state(s,view);
 void *SURF=(void*)W(ctx,4);if(!SURF)return;
 u32 track=W(column,0x14);if(track>=8)return;
 u32 colour=NFN(0x08140ebc,u32(*)(u32))(track);
 const char *name=(const char*)label+0x31;LaunchHeaderPaint next;zero(&next,sizeof(next));
 next.colour=colour;for(u32 i=0;i<sizeof(next.name)-1&&name[i];i++)next.name[i]=name[i];
 u32 mask=1u<<track;int full=B(ctx,0)!=0;
 if(!full&&(s->launch_headers_valid&mask)&&equal(&s->launch_headers[track],&next,sizeof(next)))return;
 int x=(int)W(label,4),top=480-(int)W(label,8)-(int)W(label,16),h=(int)W(label,16);
 fill(x,top,159,h,BG);fill(x+14,top,125,1,colour);
 char num[8];number(num,track+1);s->ground=BG;
 textf(s,ctx,x+14,top+4,40,28,num,colour,TRACK_FONT,1);
 if(next.name[0])textf(s,ctx,x+8,top+33,143,30,next.name,TEXT,TRACK_BOLD,CENTRE);
 s->ground=0;
 s->launch_headers[track]=next;s->launch_headers_valid|=mask;
}

/* exp14 (17 Nov mockups scene.png / song_v2.png, docs/port-1.6.8/design/exp10_mockups; reskin only - data,
   touches and hit testing stay native). The Scene and Song pages' column widgets draw themselves:
   Scene: Tracks-style header (number in the track colour, bold name, header line), the scene's clips as tinted cells
   with white names (cells moved under the header, 35 px rows), "-" when the track has none; the selected track
   (native white frame) = faint track-colour tint + track-colour lines, as on Tracks.
   Song: bold scene names with a header line (white on the selected scene), play count dim ("1/1" white with a slim
   progress line on the selected scene), faint row lines, selected scene = white left line + faint ground. */
#define SCENE_COL_VT 0x081b313cu
#define SONG_COL_VT 0x081b2ec8u
#define SC_FRAME_VT 0x081b2e08u
#define SC_CELL_VT 0x081b30b4u
#define SC_CELL_FRAME_VT 0x081b1f04u /* 1.6.8 081B4DCC: the cell's outline (in scene: colour at +0x34) */
#define SONG_CELL_VT 0x081b320cu
#define SC_PROG_VT 0x081b2d48u
static int wtop(void *w){return 480-(int)W(w,8)-(int)W(w,16);}
static void wshift(u8 *w,int down){W(w,8)-=(u32)down;for(u8 *c=(u8*)W(w,0x18);c;c=(u8*)W(c,0x20))wshift(c,down);}
static u8 *wlabel(void *w){for(u8 *c=(u8*)W(w,0x18);c;c=(u8*)W(c,0x20)){if(W(c,0)==LAUNCH_LABEL_VT)return c;u8 *l=wlabel(c);if(l)return l;}return 0;}
static void scene_column(PG *s,void *col,void *ctx,void *SURF){
 int x=(int)W(col,4);u32 i=x>6?(u32)(x-6)/159u:0u;if(i>7)i=7;
 const char *name=0;int selected=0;
 for(u8 *c=(u8*)W(col,0x18);c;c=(u8*)W(c,0x20)){
  if(W(c,0)==LAUNCH_LABEL_VT&&wtop(c)==62&&B(c,0x31))name=(const char*)c+0x31;
  if(W(c,0)==SC_FRAME_VT&&W(c,16)>100)selected=B(c,0x34)==TEXT;
  if(W(c,0)==SC_CELL_VT){u32 k=W(c,0x48);if(k<8){int want=146+35*(int)k;if(wtop(c)!=want||W(c,16)!=34){wshift(c,want-wtop(c));W(c,8)=(u32)(480-want-34);W(c,16)=34;}}}
 }
 u32 colour=NFN(0x08140ebc,u32(*)(u32))(i),ground=selected?TINT(colour):BG;
 fill(x,62,159,11,BG);column_head(s,ctx,SURF,i,x,ground,colour,name,0);
 if(selected)col_lines(x,73,159,COLUMN_END-73,colour);
 int any=0;
 for(u8 *c=(u8*)W(col,0x18);c;c=(u8*)W(c,0x20)){
  if(W(c,0)!=SC_CELL_VT||B(c,0x30))continue;u8 *l=wlabel(c);if(!l||B(l,0x30)||!B(l,0x31))continue;
  /* exp15 (exp14 reskin lost it): the clip that is IN the scene = the native cell frame with an outline colour
     (frame +0x34 != 0, emulator 21 Nov: chosen 2C2E, others 0). Only that one is tinted (mockup); the other clips
     of the track stay selectable, drawn dim on black. */
  int in=0;for(u8 *f=(u8*)W(c,0x18);f;f=(u8*)W(f,0x20))if(W(f,0)==SC_CELL_FRAME_VT&&!B(f,0x30)&&H(f,0x34))in=1;
  int top=wtop(c);u32 g=in?(colour&15u)|0x30u:BG;if(in)fill(x+10,top,139,32,g);s->ground=g;
  textf(s,ctx,x+12,top+2,135,28,(const char*)l+0x31,in?TEXT:MUTED,TRACK_FONT,CENTRE);any|=in?2:1;
 }
 if(!any&&name)fill(x+70,162,19,2,FAINT); /* no clip: a grey dash (clips but none in the scene: all dim) */
 s->ground=0;
}
static void song_column(PG *s,void *col,void *ctx,void *SURF){
 int x=(int)W(col,4),w=(int)W(col,12),selected=0,progress=-1;const char *name=0,*count=0;
 for(u8 *c=(u8*)W(col,0x18);c;c=(u8*)W(c,0x20)){
  if(W(c,0)==SC_FRAME_VT&&W(c,16)>100)selected=B(c,0x34)==TEXT;
  if(W(c,0)==LAUNCH_LABEL_VT&&wtop(c)==97)name=(const char*)c+0x31;
  if(W(c,0)==LAUNCH_LABEL_VT&&wtop(c)==68)count=(const char*)c+0x31;
  if(W(c,0)==SC_PROG_VT&&!B(c,0x30))progress=(int)W(c,0x34);
 }
 u32 ground=selected?RAISED:BG;s->ground=ground;
 fill(x,62,w+2,COLUMN_END-62,ground);if(selected)fill(x,62,2,COLUMN_END-62,TEXT);
 if(count&&*count)textf(s,ctx,x+10,68,56,26,count,selected?TEXT:UI_LABEL,TRACK_FONT,1);
 if(selected&&progress>=0){int pw=w-74,p=progress>100?100:progress;fill(x+64,81,pw,3,RULE);fill(x+64,81,pw*p/100,3,TEXT);}
 if(name&&*name)textf(s,ctx,x+8,100,w-12,30,name,TEXT,TRACK_BOLD,CENTRE);
 fill(x+12,133,w-20,1,selected?TEXT:RULE);
 for(u8 *c=(u8*)W(col,0x18);c;c=(u8*)W(c,0x20)){
  if(W(c,0)==SC_FRAME_VT&&W(c,16)==1&&wtop(c)>140&&wtop(c)<COLUMN_END-2)fill(x+4,wtop(c),w-6,1,RAISED);
  if(W(c,0)==SONG_CELL_VT&&!B(c,0x30)){u8 *l=wlabel(c);if(l&&!B(l,0x30)&&B(l,0x31))textf(s,ctx,x+8,wtop(c)+4,w-12,28,(const char*)l+0x31,TEXT,TRACK_FONT,CENTRE);}
 }
 s->ground=0;
}
/* exp22 (23 Nov: "in a lot of headers like oneshot, launch, song and scene our rule that the parameter is
   slightly grey and the value is white was not enforced"). These pages keep 1010's own header strip (an encoder bar
   inside the page view: eight slots of 468 bytes from +38, the name label at slot +3C8, the value at +A8). The strip is
   found by its parent links (bar -> view, slot -> bar, name label -> slot) once per view, so no per-version offset is
   needed; then every shown name gets the shared label grey. Values and fonts are not touched. */
__attribute__((used,retain,noinline)) void pg_header_names(void *view){
 PG *s=existing();if(!s||!view)return;
 if(s->hdr_view!=(u32)view){s->hdr_view=(u32)view;s->hdr_off=0;
  for(u32 off=0x30;off<0x14000u;off+=4){u8 *bar=(u8*)view+off;
   if(W(bar,0x2c)==(u32)view&&W(bar+0x38,0x2c)==(u32)bar&&W(bar+0x38+0x468,0x2c)==(u32)bar&&W(bar+0x38+0x3c8,0x2c)==(u32)(bar+0x38)){s->hdr_off=off;break;}}}
 if(!s->hdr_off)return;u8 *bar=(u8*)view+s->hdr_off;
 u32 ink=grey_page()?SEQ_NAME:MUTED;   /* exp37: the Seq / INSTR pages' grey (same as pg_bar_paint, no fight) */
 for(u32 k=0;k<8;k++){u8 *l=bar+0x38+k*0x468+0x3c8;if(!B(l,0x30)&&B(l,0x53)!=ink){B(l,0x53)=(u8)ink;B(l,0x5c)=1;}}
}
static void sc_column(void *col,void *ctx){
 pg_header_names((void*)W(col,0x2c));
 PG *s=state();void *SURF=ctx?(void*)W(ctx,4):0;if(!s||!SURF||B(col,0x30)||(!B(ctx,0)&&!B(ctx,1)))return;
 if(W(col,0)==SCENE_COL_VT)scene_column(s,col,ctx,SURF);else song_column(s,col,ctx,SURF);
}
__attribute__((used,retain)) void pg_sc_column_paint(void *col,void *ctx){sc_column(col,ctx);}
__attribute__((used,retain)) void pg_sc_column_walk(void *col,void *ctx,void *clip){(void)clip;sc_column(col,ctx);}

/* exp10: Double Seq doubles the automation lanes A-D too. Native 1.6.8 Double (model event, 1.6.8 0813CE5C)
   takes one Undo snapshot of the sequence (event +4 = its handle), doubles the length (at most 256) and the notes, and
   leaves the lane values of the new half as they were (emulator, docs/port-1.6.8/LOCAL_VALIDATION_exp10.md). Motion
   recording writes into these same lanes. The event is noted here at the model entry (before the native handler);
   the next header tick copies steps 0..old-1 of every lane to old..new-1 through the native lane writer without an
   Undo step of its own, so the native Double's snapshot covers it: one Undo restores length, notes and lanes. */
/* exp14: Halve Seq is noted too (dbl_steps bit 31): one-shot pads with their own cycle follow both (live_cycles_follow). */
void pg_double_event(void *event){
 PG *s=state();u32 n=0;if(!s)return;s->dbl_seq=0;u32 halve=H(event,0)==NUI(0x1042u);
 if(ui_get((u8*)event+4,0x62,&n)&&n&&(halve?n>1:n<256)){s->dbl_seq=W(event,4);s->dbl_steps=n|halve<<31;}
}
void pg_double_tick(void){
 PG *s=existing();if(!s)return;
 if(s->steps_fix){u32 now=W((void*)0x3001fe2cu,0);if((int)(s->steps_fix-now)<0)s->steps_fix=0;else if(B(MODEL,0x12c)==0x27){extern void *step_current_view(void);extern void seq_steps_show(void*);void *v=step_current_view();if(v)seq_steps_show(v);}}
 if(!s->dbl_seq)return;
 u32 h=s->dbl_seq,old=s->dbl_steps&0x7fffffffu,halve=s->dbl_steps>>31,n=0;s->dbl_seq=0;
 if(!ui_get(&h,0x62,&n)||(halve?n>=old:n!=(old*2>256?256:old*2)))return;
 {extern void live_cycles_follow(u32,u32);live_cycles_follow(h,!halve);}
 s->steps_fix=W((void*)0x3001fe2cu,0)+1000u; /* the native header writes the sequence length again after the menu closes */
 if(halve)return;
 for(u32 lane=0;lane<4;lane++)for(u32 p=old;p<n;p++){
  int v=NFN(0x081322f6,int(*)(void*,u32*,u32,u32))(MODEL,&h,lane,p-old);
  if(NFN(0x081322f6,int(*)(void*,u32*,u32,u32))(MODEL,&h,lane,p)!=v)NFN(0x0813706c,void(*)(void*,u32*,u32,u32,int,u32))(MODEL,&h,lane,p,v,0);
 }
}

/* CH6/CH7: Euclidean lanes in the native piano roll (owner's Option B).
 *
 * Each active lane is drawn once at its true length: step lines after its last
 * step are removed, and the lane's current step gets its own playhead box.
 *
 * The piano grid is the widget at piano view +38 (class vtable 081B2BCC):
 *   +3C visible columns, +4F8 first column, +564+4i column x (i = 0..visible),
 *   +A20 ticks per column (960 per sixteenth), +44 visible rows, +4F4 first row,
 *   +4FC+4k row y (k = 0..rows), +A10 pad-row mapping (row = 081751EC(pad)),
 *   +34 note widgets (0x48 each: +4 rect, +30 hidden, +31 used, +32/+33 state,
 *   +46 colour), +4F0/+4F1 full/partial repaint requests read by its tick.
 * Geometry always comes from the native note layout 0817566A (CH7: the device
 * folds one-shot rows to used pads, +5276, so row != pad+8 there).
 * Paint gets ctx {full, partial, surface}. Notes are painted inside the grid's
 * own paint, so the overlay drawn after it lies on top of them. A partial paint
 * restores the old box cell (background and notes) before the native playhead
 * is drawn, then draws the new boxes.
 */
#include "native_ids.h" /* exp35: BENTO_FW */
#include "live_ui.h"
#include "ui_native.h"
#pragma clang section text=".pad" rodata=".padr" /* W14 HW3: K16 padding cave, see build_fx.py */
#if BENTO_FW>=168
int ext_ui(u32,u32,u32,u32,u32); /* exp35: lit keys of the notes held on the pads (tools/ext/port/seqview.c ops 14 / 15) */
#else
#define ext_ui(o,a,b,c,d) ((void)0)
#endif
#define PIANO_VTABLE 0x0819e7b0u
#define NATIVE_TICK 0x081773a4u
#define NATIVE_PAINT 0x08176d74u
#define FILL(r,c,s) NFN(0x08166ef6,void(*)(const int*,u32,u32))(r,c,s)
#define OUTLINE(r,c,s) NFN(0x08166e9e,void(*)(const int*,u32,u32))(r,c,s)
#define LANE_MAGIC 0x454e414cu
#define BG 0xf1u
#define BOX 0xf2u
u32 step_unit(void*);
int live_lanes(u32 seq,u32 owner,EuPad *pads,u8 *pitch,u32 *mel,u32 *step);
void **lane_state_slot(void);
void eu_note_name(char*,u32);
typedef struct {u32 magic,grid,sign,shown,unit,tinted;int k[16],s[16];u8 label[0x80];u32 label_ready,font;} Lanes;
typedef struct {u32 on,sign,unit,melodic;int k[16],s[16],end[16];u8 pitch[16],box[16];} Want;
static Lanes *lanes(int create){
 void **slot=lane_state_slot();if(!slot)return 0;Lanes *l=(Lanes*)*slot;
 if(l)return l->magic==LANE_MAGIC?l:0;if(!create)return 0;
 u32 n=(sizeof(Lanes)+31u)&~31u,p=ui_alloc(n,n+32u);if(!p)return 0;
 for(u32 i=0;i<n;i++)((u8*)p)[i]=0;l=(Lanes*)p;l->magic=LANE_MAGIC;*slot=l;return l;
}
/* Rectangle the native layout gives a note (time, length in ticks, row value):
   0817566A handles zoom, scroll and the "used rows only" fold (grid +5276, rows
   listed at +5278) exactly as the notes are drawn. Rows not on screen get h<=3. */
static int rect(u8 *g,u32 t,u32 d,u32 row,int *r){
 NFN(0x0817566a,void(*)(int*,void*,u32,u32,u32))(r,g,t,d,row);return r[2]>0&&r[3]>3;
}
/* Lanes of the sequence the piano view shows: native row values and current steps. */
static int want(u8 *g,Want *w){
 u8 *v=g-0x38;w->on=0;w->sign=0;if(W(v,0)!=PIANO_VTABLE||B(g,0x30))return 0;
 EuPad pads[16];u8 pitch[16];u32 mel=0,step=0;
 u32 unit=W(v,0x11cd10)?step_unit(v):960u; /* CH8: Snap Mode on = one step is step_unit grid ticks (3-step lane drew 4x long) */
 w->melodic=0;
 if(!live_lanes(W(v,0x11cd00),W(v,0x11cd08),pads,pitch,&mel,&step))return 0;
 /* W14 HW3: melodic Euclid notes are written at Step Len ticks in either snap mode. */
 if(mel)unit=step_unit(v);
 w->unit=unit;w->melodic=mel;
 u32 seq=W(v,0x11cd00),clip=0;if(!ui_get(&seq,0x62,&clip))clip=0;
 for(u32 i=0;i<16;i++){
  w->k[i]=-1;w->s[i]=-1;w->end[i]=0;w->pitch[i]=0;w->box[i]=0;EuPad p=pads[i];
  /* W14 HW3: a row without hits is not running: no box, tail or tint. */
  if(!eu_enabled(p)||!eu_pad_valid(p)||!eu_pulses(p))continue;
  u32 r=mel?pitch[i]:i;if(B(g,0xa10))r=NFN(0x081751ec,u32(*)(void*,u32))(g,r);
  u32 n=eu_length(p);w->k[i]=(int)r;w->end[i]=(int)n;w->s[i]=step==~0u?-1:(int)(step%n);w->pitch[i]=pitch[i];w->on|=1u<<i;
  w->box[i]=n!=clip; /* maintainer: own playhead only when the row runs differently from the clip */
  if(!w->box[i])w->s[i]=-1;
  w->sign=w->sign*31u+r*257u+n;
 }
 w->sign=w->sign*31u+W(g,0x4f8)*7u+W(g,0x4f4)+W(g,0xa20)+unit*13u; /* scroll/zoom changes redraw the row tails */
 return w->on!=0;
}
static __attribute__((section(".kitdraw"))) int cell(u8 *g,int k,int s,u32 unit,int *r){return rect(g,(u32)s*unit,unit,(u32)k,r);}
static void box(u8 *g,int k,int s,u32 unit,u32 surface){
 int r[4];if(!cell(g,k,s,unit,r)||r[2]<3)return;OUTLINE(r,BOX,surface);
 r[0]++;r[1]++;r[2]-=2;r[3]-=2;OUTLINE(r,BG,surface);
}
/* Put back what a box covered: background, then the parts of notes inside. */
static __attribute__((noinline)) void paint_notes(u8 *g,int *r,u32 surface){
 u8 *notes=(u8*)W(g,0x34);if(!notes)return;
 for(u32 i=0;i<0x200;i++){
  u8 *n=notes+i*0x48;if(!B(n,0x31)||B(n,0x30))continue;
  int a[4]={(int)W(n,4),(int)W(n,8),(int)W(n,12),(int)W(n,16)};
  int x0=a[0]>r[0]?a[0]:r[0],y0=a[1]>r[1]?a[1]:r[1],x1=a[0]+a[2]<r[0]+r[2]?a[0]+a[2]:r[0]+r[2],y1=a[1]+a[3]<r[1]+r[3]?a[1]+a[3]:r[1]+r[3];
  if(x1<=x0||y1<=y0)continue;int c[4]={x0,y0,x1-x0,y1-y0};
  FILL(c,B(n,0x32)&&!B(n,0x33)?0xf2u:B(n,0x46),surface);
 }
}
static __attribute__((section(".stepnote"))) void restore_rect(u8 *g,int *r,u32 surface,int tinted){
 FILL(r,BG,surface);
 if(tinted)FILL(r,0x22u,surface);
 paint_notes(g,r,surface);
}
static __attribute__((section(".stepdraw"))) void restore(u8 *g,int k,int s,u32 unit,u32 surface,int tinted){
 int r[4];if(cell(g,k,s,unit,r))restore_rect(g,r,surface,tinted);
}
static int row_rect(u8 *g,u32 row,u32 unit,int *r){
 u32 columns=W(g,0x3c);if(!columns)return 0;
 NFN(0x0817566a,void(*)(int*,void*,u32,u32,u32))(r,g,W(g,0x4f8)*W(g,0xa20),columns*W(g,0xa20),row);
 return r[2]>0&&r[3]>3;
}
/* exp43 (space): the melodic row labels / tints in the piano roll are gone - melodic Euclid rows have their own page now
   (eucview.c); in Seq they are plain notes. */
#if BENTO_FW>=168
/* exp43: what the Euclid row view draws - the rows' patterns, pitches, the running step, the selected row */
typedef struct {EuPad pads[16];u8 pitch[16];u32 mel,step,row,owner;} EuRows;
u32 piano_eu_row(void*);
static int eu_rows(u8 *v,EuRows *in,u32 r){in->row=r-1u;in->owner=W(v,0x11cd08);return live_lanes(W(v,0x11cd00),in->owner,in->pads,in->pitch,&in->mel,&in->step);}
#endif
__attribute__((used,retain)) void lane_paint(void *grid,void *ctx){
#if BENTO_FW>=168
 if(ext_ui(29,(u32)grid,(u32)ctx,0,0))return; /* Berlin view shown: the extension draws the page (no native grid) */
 {u32 r=piano_eu_row((u8*)grid-0x38);EuRows in;   /* exp43: the melodic Euclid page = four rows (tools/ext/port/eucview.c) */
  if(r&&eu_rows((u8*)grid-0x38,&in,r)&&ext_ui(31,(u32)grid,(u32)ctx,(u32)&in,0))return;}
#endif
 u8 *g=(u8*)grid;Want w;int have=want(g,&w);Lanes *l=have?lanes(1):lanes(0);
 u32 surface=W(ctx,4),full=B(ctx,0),partial=B(ctx,1);
 if(l&&l->grid!=(u32)g){l->grid=(u32)g;l->shown=0;}
 if(l&&!full&&partial&&l->shown)for(u32 i=0;i<16;i++){
  if(l->k[i]<0||l->s[i]<0)continue;if(have&&w.k[i]==l->k[i]&&w.s[i]==l->s[i])continue;
  restore(g,l->k[i],l->s[i],l->unit?l->unit:960u,surface,(l->tinted>>i)&1u);
 }
 FN(NATIVE_PAINT,void(*)(void*,void*))(grid,ctx);
 {extern void rt_note_ticks(void*,void*);rt_note_ticks(grid,ctx);} /* R6.14 ratchet ticks on notes */
 ext_ui(15,(u32)grid,(u32)ctx,0,0); /* exp35: lit keys */
 if(!l)return;
 if(!have){l->shown=0;return;}
 if(full||(w.melodic&&partial)){
  u32 end=(W(g,0x4f8)+W(g,0x3c))*W(g,0xa20);
  for(u32 i=0;i<16;i++){
   if(w.k[i]<0)continue;
   for(u32 t=(u32)w.end[i]*w.unit;t<end;t+=w.unit){
    int r[4];if(!cell(g,w.k[i],(int)(t/w.unit),w.unit,r))continue;
    if(r[0]>0&&t!=(u32)w.end[i]*w.unit){r[0]--;r[2]++;} /* keep the last step's right line */
    if(r[0]+r[2]<1280)r[2]++;
    if(w.melodic)FILL(r,BG,surface);else restore_rect(g,r,surface,0);
   }
  }
 }
 if(full||partial){
  for(u32 i=0;i<16;i++){l->k[i]=w.k[i];l->s[i]=w.s[i];if(w.k[i]>=0&&w.s[i]>=0)box(g,w.k[i],w.s[i],w.unit,surface);}
  l->sign=w.sign;l->unit=w.unit;l->shown=1;u32 t=0;for(u32 i=1;i<16;i+=2)if(w.k[i]>=0)t|=1u<<i;l->tinted=w.melodic?t:0;
 }
}
void pg_grid_prepare(void *grid); /* G2 Playground: notes in the track colour */
__attribute__((used,retain)) void lane_tick(void *grid,void *flags){
 pg_grid_prepare(grid);ext_ui(14,(u32)grid,0,0,0);
 u8 *g=(u8*)grid;
#if BENTO_FW>=168
 {u32 r=piano_eu_row(g-0x38);EuRows in;Lanes *l;   /* exp43: the row view repaints when the step, the row or its pattern changes (no static: the UI has no .bss) */
  if(r&&eu_rows(g-0x38,&in,r)&&(l=lanes(1))!=0){u32 h=in.step*8u+r+in.pads[r-1u].pattern;if(h!=l->sign){l->sign=h;l->shown=0;B(g,0x4f0)=1;}
   FN(NATIVE_TICK,void(*)(void*,void*))(grid,flags);return;}}
#endif
 Want w;int have=want(g,&w);Lanes *l=lanes(have);
 if(have&&l){
  if(l->grid!=(u32)g||!l->shown||l->sign!=w.sign)B(g,0x4f0)=1; /* lanes appeared or changed: full repaint */
  else for(u32 i=0;i<16;i++)if(w.k[i]!=l->k[i]||w.s[i]!=l->s[i]){B(g,0x4f1)=1;break;}
 }else if(l&&l->grid==(u32)g&&l->shown)B(g,0x4f0)=1; /* lanes gone: repaint without them */
 FN(NATIVE_TICK,void(*)(void*,void*))(grid,flags);
}

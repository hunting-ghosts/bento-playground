/* exp54 (6 Dec 2026: move our Track FX page out of the firmware image, flash room for the 1.7.1 port): the Track
 * FX page's picture and footer, as code overlay OVL_TFX. The code is the 1.6.8 firmware code unchanged (translated copy of
 * eu4_work/integration/playground_ui.c track_fx_paint and its helpers, fx_ui.c fx_toolbar's Track FX part, build of
 * exp47..exp52d); only its home moved. The resident image keeps the page itself (state, Left/Right, encoders, values,
 * save/load, the M7 meter contract, tick) and calls this through hook 8 (port/ext_ui.c ext_pg):
 *   op 1  paint (PG state, the encoder bar, paint context)        playground_ui.c track_fx_paint
 *   op 3  footer (header record, track handle, track index)       fx_ui.c fx_toolbar on the Track FX page
 * Op 0 (resident, ovl.c pages): is this overlay loaded? fx_open does not open Track FX without it.
 * Headers come from the firmware build this ext.bin is linked against (build_ext.py: translated eu4_work/integration).
 * GPL-3.0-or-later. */
#include "native_ids.h"
#include "fx_shared.h"
/* the image's own copies of these (exported, build_fx.py UI_EXPORTS), never a second one in an overlay */
#define ui_post pgx_ui_post
#define ui_get pgx_ui_get
#define ui_type pgx_ui_type
#define ui_commit pgx_ui_commit
#define ui_owner pgx_ui_owner
#define ui_child pgx_ui_child
#define ui_touch pgx_ui_touch
#define ui_name pgx_ui_name
#define ui_slot_set pgx_ui_slot_set
#define ui_slot_title pgx_ui_slot_title
#define ui_slot pgx_ui_slot
#define ui_alloc pgx_ui_alloc
#include "ui_native.h"
#undef ui_post
#undef ui_get
#undef ui_type
#undef ui_commit
#undef ui_owner
#undef ui_child
#undef ui_touch
#undef ui_name
#undef ui_slot_set
#undef ui_slot_title
#undef ui_slot
#undef ui_alloc
int ui_get(void*,unsigned,void*);void ui_commit(void);void ui_slot_set(void*,unsigned,int);void ui_slot(void*,unsigned,int,const char*);
#include "pg_state.h"
#include "pgpaint.h"
#define FX_SCALE 0xa6u /* dim scale text and labels */
#define FX_MARK 0xb3u  /* threshold marker, darker than the grid */
int fx_screen_snapshot(u32*,u32*,int*);
int fx_screen_meter_snapshot(float*);
int header_fixed_tab(void*,unsigned,unsigned,const char*,int);
void ui_zero(void*,u32);
#define zero ui_zero
#pragma clang section text=".ovl.tfx" rodata=".ovl.tfx.ro"
#pragma clang attribute push (__attribute__((target("long-calls"))), apply_to=function)
static void segment(void *SURF,int x,int y,int ex,int ey,u32 colour){
 int dx=ex-x,dy=ey-y,sx=dx<0?-1:1,sy=dy<0?-1:1;
 if(dx<0)dx=-dx;if(dy<0)dy=-dy;int err=dx-dy;
 for(;;){fill(x,y,2,2,colour);if(x==ex&&y==ey)break;int e=2*err;if(e>-dy){err-=dy;x+=sx;}if(e<dx){err+=dx;y+=sy;}}
}
static u32 fx_gr_tenths(u32 bits){
 u32 exponent=(bits>>23)&255u;
 if((bits>>31)||!exponent||exponent>=134u)return exponent>=134u?1000u:0u;
 if(exponent<123u)return 0;
 u32 shift=150u-exponent;
 return ((((bits&0x7fffffu)|0x800000u)*10u+(1u<<(shift-1)))>>shift);
}
/* 10^(-d/20) in Q12 for d = 0..24 dB (Drive's compensation, Level). */
static const u16 db_q12[25]={4096,3651,3254,2900,2584,2303,2053,1830,1631,1453,1295,1154,1029,917,817,728,649,579,516,460,410,365,325,290,259};
static int fx_gain_q12(int db){return db>=0?(db>24?16777216/259:16777216/db_q12[db]):db_q12[-db>24?24:-db];}
static void fx_knobs(PG *s,void *bar,void *ctx){
 void *SURF=(void*)W(ctx,4);
 fill(0,0,1280,72,BG); /* run 21 (item 10a): header at the native y (names 11, values 37 ink), body 4 px up; run 19 (rule): no frame A around the encoder row - it is the only row of this view */
 for(u32 i=0;i<8;i++){
  int x=160*(int)i;u8 *slot=(u8*)bar+0x38+i*0x468;if(B(slot,0x30))continue;
  char name[32],value[32];for(u32 j=0;j<31;j++){name[j]=B(slot,0x3f9+j);value[j]=B(slot,0xd9+j);}name[31]=value[31]=0;
  /* run 20: native cached labels (a label re-renders its glyphs only when its text or style changes; the shared
     textf label rendered every text of the page on every paint: 55 % of a Track FX paint). Indices 0..27 are Track
     FX's while it is shown (other pages use the same cache entries; they re-render once after a page change). */
  text_cached(s,ctx,i,x+4,4,152,28,name,UI_LABEL,BIG,CENTRE); /* run 21: the shared label grey (was FX_SCALE) */
  if(B(slot,0x9e)==6)pg_switch(SURF,x+58,34,value[0]=='O'&&value[1]=='n');
  else text_cached(s,ctx,8+i,x+4,30,152,28,value,TEXT,BIG,CENTRE);
 }
}
static void fx_scale(PG *s,void *ctx,u32 index,int x,int top,int w,const char *t,u32 align){text_cached(s,ctx,index,x,top,w,28,t,FX_SCALE,BIG,align);}
/* EQ: x 56..610, y 132..380 (mk34). Response from the band settings (integer: f steps by 10^(3/554) per pixel). */
#define EQ_X 56
#define EQ_W 554
#define EQ_TOP 128
#define EQ_H 248
static void fx_eq(PG *s,void *ctx,const int *v,u32 colour){
 void *SURF=(void*)W(ctx,4);int mid=EQ_TOP+EQ_H/2;
 frame(EQ_X,EQ_TOP,EQ_W+1,EQ_H+1,1,RULE);fill(EQ_X,mid,EQ_W,1,RULE);
 static const short gx[3]={185,370,554};static const char *const gl[3]={"100","1k","10k"},*const dl[3]={"+12","0","-12"};
 for(u32 i=0;i<3;i++){fill(gx[i],EQ_TOP,1,EQ_H,RULE);fx_scale(s,ctx,19+i,gx[i]-40,382,80,gl[i],CENTRE);fx_scale(s,ctx,22+i,0,EQ_TOP-14+(int)i*EQ_H/2,EQ_X-8,dl[i],2u);}
 /* 1/(1+x^2) in Q16 from x in Q16: low shelf x = f/fl, high shelf 1 - that with x = f/fh, middle peak x = Q(f/fm - fm/f)
    (mk34 shapes); f steps by 10^(3/554) per pixel in Q16, so every ratio is one integer division.
    Run 20: computed only when the band settings change (s->eq_y, s->eq_mark); the drawing below is unchanged. */
 short *y=s->eq_y;u32 key=snapshot_hash(v+1,7*sizeof(int));
 if(!s->eq_ok||s->eq_key!=key){s->eq_key=key;s->eq_ok=1;
 u32 f16=20u<<16;int mark[3]={-1,-1,-1};const int fc[3]={v[1],v[3],v[6]};
 for(int i=0;i<EQ_W;i++){
  unsigned long long w[3];
  for(u32 b=0;b<3;b++){
   unsigned long long r=f16/(u32)fc[b],x=r;if(r>(1u<<24))r=x=1u<<24;
   if(b==1){x=r>65536u?(r*r-(1ull<<32))/r:((1ull<<32)-r*r)/(r?r:1);if(x>(64u<<16))x=64u<<16;x=x*x/10000u*(unsigned)(v[5]*v[5]);}
   else x=x*x;
   w[b]=(1ull<<48)/((1ull<<32)+x);if(b==2)w[b]=65536u-w[b];
   if(mark[b]<0&&f16>>16>=(u32)fc[b])mark[b]=i;
  }
  int db=(int)(((long long)v[2]*(long long)w[0]+(long long)v[4]*(long long)w[1]+(long long)v[7]*(long long)w[2])>>16); /* tenths of a dB */
  y[i]=(short)(mid-db*EQ_H/240);
  f16=(u32)((unsigned long long)f16*66358u>>16);
 }
 for(u32 b=0;b<3;b++)s->eq_mark[b]=(short)mark[b];}
 pg_curve(SURF,EQ_X,EQ_W,1,y,colour);
 static const u8 ring[7]={6,6,6,5,5,4,2}; /* band marker: a 13 px ring (half widths per row) */
 const short *mark=s->eq_mark;
 for(u32 b=0;b<3;b++)if(mark[b]>=0){int mx=EQ_X+mark[b],my=y[mark[b]];
  for(int j=-6;j<=6;j++){int h=ring[j<0?-j:j],in=(j<0?-j:j)>=5?0:h-2;fill(mx-h,my+j,h-in,1,colour);fill(mx+in+1,my+j,h-in,1,colour);if(in>0)fill(mx-in,my+j,2*in+1,1,BG);}}
}
/* Compressor: transfer box x 660..880, y 132..380, both axes -60..0 dB; GR meter 892..912 (0..24 dB from the top). */
static void fx_compressor(PG *s,void *ctx,const int *v,u32 colour,int meter_valid,u32 meter_bits){
 void *SURF=(void*)W(ctx,4);int x=660,w=220,top=128,h=248,thr=v[9],ratio=v[10]<1?1:v[10];
 frame(x,top,w+1,h+1,1,RULE);
 {int tx=x+(thr+60)*w/60;fill(tx,top,1,h,FX_MARK);}
 for(int i=0;i<w;i++)fill(x+i,top+h-i*h/w,1,1,RULE); /* 1:1 reference */
 /* exact corners: two straight runs through the knee at (Threshold, Threshold) */
 {int kx=x+(thr+60)*w/60,ky=top+h-(thr+60)*h/60,ey=top+h-(thr+60+(0-thr)/ratio)*h/60;segment(SURF,x,top+h,kx,ky,colour);segment(SURF,kx,ky,x+w,ey,colour);}
 fx_scale(s,ctx,25,x+4,382,60,"-60",0u);fx_scale(s,ctx,26,x+w-80,382,80,"0 dB",2u);fx_scale(s,ctx,27,886,382,40,"GR",0u);
 frame(892,top,21,h+1,1,RULE);
 if(meter_valid){u32 amount=fx_gr_tenths(meter_bits);if(amount>240u)amount=240u;int gh=(int)(amount*246u/240u);if(gh)fill(894,top+2,17,gh,(colour&15u)|0x90u);}
}
/* Saturator: x 968..1262, y 132..380; two periods of a 0 dBFS sine. Out = Level*k*curve(sin/k), k = 10^(-Drive/20):
   Soft = DaisySP SoftClip (u(27+u^2)/(27+9u^2), +-1 beyond |u| 3), Hard = clamp at +-1. */
#define SAT_X 968
#define SAT_W 294
#define SAT_TOP 128
#define SAT_H 248
static int sat_sine(int i){u32 p=(u32)i*512u/SAT_W&255u;int t=(int)(p&127u),y=t*(128-t);return p&128u?-y:y;} /* parabolic sine +-4096, period SAT_W/2 */
/* Run 21 (exp8b): the automatic compensation keeps the loudness,
   so the picture shows the SHAPE at the same height: out = Level * curve(Drive*sin) / curve(Drive) (the peak of the
   driven curve), i.e. more Drive = squarer, never smaller; only Level changes the height (dim lines at +-Level). */
static int sat_curve(int u,int hard){
 if(hard)return u>4096?4096:u<-4096?-4096:u;
 if(u>3*4096||u<-3*4096)return u<0?-4096:4096;
 long long u2=(long long)u*u>>12;return (int)((long long)u*(27*4096+u2)/(27*4096+9*u2));
}
static void fx_saturator(PG *s,void *ctx,const int *v,u32 colour){
 void *SURF=(void*)W(ctx,4);int mid=SAT_TOP+SAT_H/2,amp=(SAT_H/2-8)*3/4,packed=v[16],hard=packed>>1&1,raw=packed>>2&1,level=(signed char)(packed>>8); /* run 21: raw = Auto Off (taller with Drive) */
 int k=fx_gain_q12(-v[17]),g=fx_gain_q12(level),peak=g; /* Q12 */
 frame(SAT_X,SAT_TOP,SAT_W+1,SAT_H+1,1,RULE);fill(SAT_X,mid,SAT_W,1,RULE);
 if(peak<4096)for(int sgn=-1;sgn<=1;sgn+=2)fill(SAT_X,mid-sgn*amp*peak/4096,SAT_W,1,0x63u);
 int top=sat_curve((int)(16777216LL/k),hard);if(top<1)top=1;
 short yin[SAT_W/2],yout[SAT_W/2];
 for(int i=0;i<SAT_W/2;i++){
  int x=sat_sine(2*i),c=sat_curve((int)((long long)x*4096/k),hard); /* Q12 */
  /* Auto On: the shape at the input's height; Auto Off: the same shape times the gain Auto would take away (1/k),
     clipped at the box (the sine and Auto On use 3/4 of the box height, so the louder curve shows taller). */
  int o=(int)((long long)c*4096/top)*g>>12,lim=4096*(SAT_H/2-2)/amp;if(raw)o=(int)((long long)o*4096/k);if(o>lim)o=lim;if(o<-lim)o=-lim;
  yin[i]=(short)(mid-x*amp/4096);yout[i]=(short)(mid-o*amp/4096);
 }
 pg_curve(SURF,SAT_X,SAT_W/2,2,yin,0x52u);pg_curve(SURF,SAT_X,SAT_W/2,2,yout,colour);
}
static void track_fx_paint(PG *s,void *bar,void *ctx){
 if(!ctx||(!B(ctx,0)&&!B(ctx,1))||!s)return;
 void *SURF=(void*)W(ctx,4);if(!SURF)return;
 u32 bank=0,track=0;int v[18];if(!fx_screen_snapshot(&bank,&track,v))return;
 /* Run 20 (the page "never felt right"). A native paint pass clears the whole screen (08168DBE from 081701E8)
    and every widget draws itself again, so this page must draw everything when it is called; what it no longer does
    is redo work whose result has not changed: the texts are native cached labels (glyphs rendered once) and the EQ
    response is recomputed only when a band setting changes. Paint passes themselves now happen only when something
    changed (step_lock_ui.c seq_toolbar, run 20). */
 s->ground=BG;fill(0,0,1280,431,BG);fx_knobs(s,bar,ctx);
 static const short bx[4]={4,636,944,1276};static const char *const title[3]={"EQ","Compressor","Saturator"};
 for(u32 i=0;i<3;i++)text_cached(s,ctx,16+i,bx[i]+14,78,240,28,title[i],UI_LABEL,BIG,0u); /* run 21 (item 10c): section titles in the label grey */
 u32 colour=NFN(0x08142a04,u32(*)(u32))(track); /* R6.9: native track palette */
 if(bank<3){int w=bx[bank+1]-bx[bank]-(bank<2?7:0);fill(bx[bank],72,w,1,colour);fill(bx[bank],420,w,1,colour);} /* exp13: lines above/below the selected section, open sides; exp14: in the track colour */
 union {float value;u32 bits;} reduction={0};
 int meter_valid=fx_screen_meter_snapshot(&reduction.value);
 fx_eq(s,ctx,v,colour);fx_compressor(s,ctx,v,colour,meter_valid,reduction.bits);fx_saturator(s,ctx,v,colour);
 s->ground=0;
}
/* fx_ui.c fx_toolbar, Track FX shown (1.6.8): footer toggles "Tracks | Track FX", the track's name as the footer text. */
static int toolbar(void *out,u32 h,u32 selected){
 int changed=0;
 for(u32 i=0;i<4;i++){void *r=(u8*)out+NOFF_HDR(0x74)+i*48;zero(r,48);B(r,0x20)=1;}
 for(u32 i=0;i<2;i++)changed|=header_fixed_tab(out,4+i,0x1077u+i,i?"Track FX":"Tracks",i);
 for(u32 i=4;i<6;i++)B((u8*)0x300366e8u+NOFF_ROOT_TABS+0xceu,i*0xd0u)=(u8)(i>4); /* run 21: a thin divider between adjacent toggles, always */
 char name[256];name[0]=0;
 int ok=h&&NFN(0x08134d6a,int(*)(void*,void*,u32,void*))(MODEL,&h,0x82u,name);
 if(ok&&name[0]){u32 i=0;while(i<31&&name[i]){B(out,i)=name[i];i++;}B(out,i)=0;}
 else{char fallback[]="Track 1";fallback[6]=(char)('1'+selected);for(u32 i=0;i<sizeof(fallback);i++)B(out,i)=fallback[i];}
 B(out,0x60)=0;B(out,NOFF_HDR(0x68))=0xf2;W(out,NOFF_HDR(0x6c))=0;B(out,NOFF_HDR(0x1c3))=2;
 return changed;
}
__attribute__((used,noinline)) int tfx_o(u32 op,u32 a,u32 b,u32 c,u32 d){
 (void)d;
 if(op==1){track_fx_paint((PG*)a,(void*)b,(void*)c);return 1;}
 if(op==3)return toolbar((void*)a,b,c);
 return 0;
}
#pragma clang attribute pop
#pragma clang section text="" rodata=""

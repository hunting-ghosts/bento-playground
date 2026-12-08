/* Playground SD-card extension: the FX view pictures (exp28: moved here from the resident port/fxv_ui.c, to
 * make room in flash for the Drummer hooks). Hook 5 (port/fxv_ui.c fxv_paint -> port/ext_ui.c ext_fx_picture): after the
 * native children and the resident track toggles, fx_picture(g, ctx, mod) draws the Mod FX picture (mod = 1) or the
 * Send FX pictures (mod = 0). The code is the resident one of exp27 unchanged (1.6.8 native addresses), so with the
 * extension the views look exactly as before; without it they show no pictures. GPL-3.0-or-later. */
#pragma clang section text=".ovl.fx" rodata=".ovl.fx.ro"   /* exp39: the whole file is the FX overlay (ovl.c) */
#pragma clang attribute push (__attribute__((target("long-calls"))), apply_to=function)   /* exp39: no long-branch thunks in the slot */
#include "ext_api.h"
#define W(p,o) (*(volatile u32*)((u8*)(p)+(o)))
#define H(p,o) (*(volatile u16*)((u8*)(p)+(o)))
#define B(p,o) (*(volatile u8*)((u8*)(p)+(o)))
#define BAR(g,i) ((u8*)W(g,0x34u+4u*(i)))
#define CELL(bar,c) (int)W(bar,0x38u+(c)*0x468u+0xa0u)
#define PIC_X 256
#define PIC_W 768
#define PIC_TOP 92
#define PIC_H 216
#define PIC_MID (PIC_TOP+PIC_H/2)
void pg_curve(void*,int,int,int,const short*,u32);   /* resident (playground_ui.c), linked by name */
static u32 type_sel(void *g){return ((u32)CELL(BAR(g,0),0)+2u)%3u;}
static void box(void *surf,int x,int top,int w,int h,u32 c){if(w>0&&h>0){int r[4]={x,480-top-h,w,h};NFN(0x08168d62,void(*)(void*,u32,void*))(r,c,surf);}}
static int sn(u32 p){int t=(int)(p&127u),y=t*(128-t)>>4;return p&128u?-y:y;} /* parabolic sine, period 256, +-256 */
/* The Mod FX picture, live from the native Mod FX values (0..1000 each), white/grey (neutral).
     Chorus       = three voices (white, grey, dim): amount -> height (8..104 px) and phase spread, rate -> cycles
                    across the width (1..8).
   Run 17 (go-ahead 13 Nov; design/native/flanger_pages_v2.png mk37.py, phaser_pages.png mk38.py): Flanger+Dist
   and Phaser are LIVE, ANIMATED frequency-response curves: the white curve is where the sweep is now, the two dim
   curves mark the sweep range (Amount/Depth); it moves between them at the Rate (a triangle sweep of 4 s .. 0.5 s,
   repainted at most every 50 ms while the view is open).
     Flanger+Dist = a feedback comb |1/(1 - g e^-jwT)| on a log-ish axis, many narrow even peaks/notches; Feedback g
                    sharpens them; Distortion = a separate small waveform strip below that gets squarer at constant
                    height (tanh(g sin)/tanh g, g = 1 + 12 Dist).
     Phaser       = six first-order allpass stages mixed with the dry signal on 20 Hz..20 kHz: only a few BROAD dips
                    (never a dense comb); Feedback adds modest resonance next to them.
   Integer maths: parabolic sine/cosine (4096 per turn), atan(10^v) and log2 mantissa tables. */
static int sn12(u32 p){int t=(int)(p&2047u),y=t*(2048-t)>>8;return p&2048u?-y:y;} /* parabolic sine, 4096 per turn, +-4096 */
static const u8 lg2_m[32]={0,11,22,33,44,54,63,73,82,92,100,109,118,126,134,142,150,157,165,172,179,186,193,200,207,213,220,226,232,238,244,250};
static int lg2(u32 x){if(!x)return 0;int n=31-__builtin_clz(x);u32 m=n>=5?x>>(n-5)&31u:x<<(5-n)&31u;return n*256+lg2_m[m];} /* log2 in Q8 */
/* exp43 (1 Dec 2026, docs/fx/modfx_time_v1.html): TIME runs to the left. Each column is one moment
   (50 ms apart, 4 px wide, the newest on the right), so the picture always moves one way and stays physically right:
     Flanger = the notches of the feedback comb, f_k = (2k + 1) / (2 tau), on a log frequency axis (60 Hz .. 16 kHz),
               tau swept by the LFO (Depth = range of tau, Rate = LFO speed, Feedback = brightness); exp44: Distortion
               squares the sweep (tanh(g s)/tanh g, the old strip's maths) and the strip below is gone (full height);
     Phaser  = four broad notches (allpass stages) moving together on the same axis (Feedback = brightness);
     Chorus  = the pitch deviation of the three voices around the centre line (Amount = how far, Rate = how fast).
   Every line keeps its own grey (f2 / 92 / 52 / 42, brightness ratio as before), capped at 77 %; exp44: no side
   fade (it showed as bands), no age fading, no halo. Stateless: every column is computed from the clock, so
   nothing is kept between paints (overlay rule) - turning Rate or Depth redraws the whole window at the new values. */
#define COLS (PIC_W/4)
#define NL 10   /* exp44: the 10 lowest comb notches (exp43 drew 24: too many fills per paint - stutter) */
static u32 lfo(u32 t,int rate){return (u32)((unsigned long long)t*(u32)rate*2255u>>20);}   /* x 2255 / 2^20 = 0.0021505 (no 64-bit division) */   /* 3.3 rad/s at Rate 100 %: 4096 per turn */
/* exp44 (2 Dec, exp43 on hardware:"weird vertical bright lines" at high Amount): a line moves from
   y0 to y1 over a 4 px column as two 2 px halves, each covering its half of the move, so steep moves are thin diagonals
   instead of one bright 4 px wide bar. */
/* exp52 (4 Dec: the flanger "much too steppy / pixelated"): the Flanger and Phaser curves are computed every 2 px
   (FINE columns) and each 2 px column is drawn as two 1 px halves - twice the samples, 1 px diagonals. */
#define FINE (PIC_W/2)
static void seg1(void *surf,int x,int y0,int y1,u32 a){if(!y0||!y1||a<1u)return;int ym=(y0+y1)/2;u32 c=a<<4|2u;
 for(int h=0;h<2;h++){int u=h?ym:y0,v=h?y1:ym,lo=u<v?u:v,hi=u<v?v:u;box(surf,x+h,lo,1,hi-lo+2,c);}}
static void seg(void *surf,int x,int y0,int y1,u32 a){if(!y0||!y1||a<1u)return;int ym=(y0+y1)/2;u32 c=a<<4|2u;
 for(int h=0;h<2;h++){int u=h?ym:y0,v=h?y1:ym,lo=u<v?u:v,hi=u<v?v:u;box(surf,x+2*h,lo,2,hi-lo+2,c);}}
/* tanh(x)/tanh(g) with tanh ~ x(27+x^2)/(27+9x^2), Q12, |x| clipped at 3: the Distortion shape (run 17's strip maths) */
static int th(int x){if(x>3*4096)x=3*4096;if(x<-3*4096)x=-3*4096;long long x2=(long long)x*x/4096;return (int)((long long)x*(27*4096+x2)/(27*4096+9*x2));}
/* exp49c (3 Dec, mockup "Mod-FX – sanfte Bewegung", variant D chosen): nothing runs to the left any more. ONE
   living curve shows what the effect does to the sound right now: x = frequency (log, 60 Hz .. 16 kHz), y = level.
     Flanger = |1 + a e^(-j 2 pi f tau)| / (1 + a), a = 0.6 + 0.35 Feedback: the comb's notches glide softly as tau
               sweeps (Distortion squares the sweep as before); where the notches are closer than ~2 columns the ripple
               is smoothed towards the mean (no aliasing noise at the top);
     Phaser  = the four allpass notches as soft dips, Feedback = resonant bumps above them;
     Chorus  = the three voices as waves that sway against each other around the centre (Amount = how far,
               Rate = how fast) - no travelling, the waves stay anchored at the centre.
   A dim fill under the curve, small ticks for the notch positions. Greys as before, capped at 77 %. Stateless. */
static u32 isq(u32 v);
static void modfx_picture(void *surf,u32 type,int amount,int rate,int fb,int dist){
 int top=96,h=216,base=top+h-10,hh=h-24,mid=PIC_MID;
 static const int pm[4]={0,323,609,868};
 int gd=4096+12*4096*dist/1000,tg=th(gd);
 u32 now=W((void*)0x3001fe2cu,0);
 int s=sn12(lfo(now,rate));
 if(type==0){   /* Chorus: three waves */
  static const u32 off[3]={1024u,1024u+1369u,1024u+2738u};static const u8 gy[3]={15,9,5};
  int amp=60;box(surf,PIC_X,mid,PIC_W,1,0x32u);
  for(int v=2;v>=0;v--){int dv=sn12(lfo(now,rate)+off[v])*amount/1000;   /* -4096..4096 */
   int cyc=4096*3+v*1600+dv/2;   /* cycles across the picture, Q12 */
   int prev=0;for(int i=0;i<=COLS;i++){int xc=i-COLS/2;int ph=(int)((long long)xc*cyc/COLS)+dv/3+v*1365;
    int y=mid-sn12((u32)ph)*amp*(800+200*(int)v)/4096/1000;if(i)seg(surf,PIC_X+(i-1)*4,prev,y,gy[v]*77u/100u);prev=y;}}
  return;}
 if(type==2&&dist>0)s=(int)((long long)th((int)((long long)gd*s/4096))*4096/(tg?tg:1));
 int tau=500+9*amount*(s+4096)/8192;   /* us */
 int a=(600+350*fb/1000)*4096/1000,ap=4096+a;   /* Q12 */
 int L0=lg2(60u),L1=lg2(16000u),Lp=lg2(300u)+s*3*amount/16000;
 u32 f=60u<<16;   /* Q16 Hz, x 1.014647 per 2 px column (60 Hz .. 16 kHz over 384 columns) */
 int prev=0;
 for(int i=0;i<=FINE;i++){int m;   /* 0..4096 */
  if(type==2){u32 fh=f>>16;u32 ph=(u32)(((unsigned long long)fh*(u32)tau*4398046ull)>>30);   /* f tau in 4096 per turn */
   int c=sn12(ph+1024u);u32 q=ph*121u>>12;   /* turns per 4 px, Q12 (the smoothing keeps its exp49c reach) */
   if(q>2048u)c=0;else if(q>512u)c=c*(int)(2048u-q)/1536;
   long long num=(long long)4096*4096+(long long)a*a+2LL*a*c;if(num<0)num=0;
   m=(int)isq((u32)(num>>4))*4*4096/ap;
   if(dist>0){int x=(int)((long long)(2*m-4096)*gd/4096);m=2048+(int)((long long)th(x)*2048/(tg?tg:1));}}   /* maintainer 3 Dec: Distortion squares the comb's shape (visible in the still picture) */
  else{int Lx=L0+(L1-L0)*i/FINE;long long acc=4096;
   for(int k=0;k<4;k++){int d=(Lx-(Lp+pm[k]))*4096/48,d2=(int)((long long)d*d/4096);int dip=(int)(4096LL*4096/(4096+d2));
    acc=acc*(4096-dip*9/10)/4096;
    int e=(Lx-(Lp+pm[k]+70))*4096/30,e2=(int)((long long)e*e/4096);acc+=(long long)(fb*2/5)*4096/(4096+e2)*4096/1000;}
   m=(int)(acc*3/4);}
  if(m<0)m=0;if(m>4096)m=4096;
  int y=base-m*hh/4096;
  if(i){int x=PIC_X+(i-1)*2;box(surf,x,y<prev?y:prev,2,base-(y<prev?y:prev),0x12u);seg1(surf,x,prev,y,15u*77u/100u);}
  prev=y;f=(u32)(((unsigned long long)f*66495u)>>16);}
 box(surf,PIC_X,base,PIC_W,1,0x52u);
 /* notch ticks */
 if(type==2){int L=lg2(500000u)-lg2((u32)tau);for(u32 k=0;k<NL;k++){int fq=lg2(2u*k+1u)+L;if(fq>L1)break;if(fq<L0)continue;
   box(surf,PIC_X+(fq-L0)*PIC_W/(L1-L0)-1,base+4,2,7,(k==0?11u:7u)<<4|2u);}}
 else for(int k=0;k<4;k++){int fq=Lp+pm[k];if(fq<L0||fq>L1)continue;box(surf,PIC_X+(fq-L0)*PIC_W/(L1-L0)-1,base+4,2,7,7u<<4|2u);}
}
/* ---- Run 17: Send FX v3 pictures (FINAL 13 Nov; design/native/native_sendfx.png, design/native/mk10.py =
 * the reference maths), live from the native cell values; integer only, tables instead of libm.
 * DELAY = rings, one per echo: Time = spacing, Feedback = how slowly they fade (stop below 6 %), Ping Pong = rings
 *   alternate left/right, Filter on = darker rings (Cutoff: the lower, the darker), Width = horizontal stretch,
 *   Beat Sync = grid ticks under the rings.
 * REVERB = tail: early reflections (a few lines) after the Pre Delay gap, then a dense wash every 2nd column; the
 *   Style picks length/shape/reflection count from a 15-row table (exp, slap, notchy, resonant, dark, gated, bloom,
 *   heavy, grain); Time = tail length, Level = height and brightness, Hi Cut = darker towards the end, Low Cut =
 *   thinner towards the end, Freeze = runs to the edge with an end mark; Shimmer mode = rising sparks (Shift = height,
 *   Feedback = how many). Balanced brightness: the tail is drawn sparser and dimmer than the rings (mk10).
 * Colours: the native track palette's blue (Delay) and violet (Reverb) entries (mockup DEL/REV), brightness by alpha,
 * never below 3/15 (MINB 0.2). Bars: 1 Delay, 2 Reverb, 3 Shimmer (only in Shimmer mode). */
#define NORM(b,c) norm((u8*)(b)+0x38u+(c)*0x468u)
/* A cell's value as 0..1000 of its native range, from its registry descriptor (registry pointer 30032DE4 on 1.6.8):
   choices (type 7: Style, Mode, the synced Delay division) by their count, everything else by min/max. */
static int norm(u8 *cell){
 u8 *d=(u8*)W((void*)0x30032de4u,0);if(!d)return 0;d+=H(cell,0x9c)*32u;int v=(int)W(cell,0xa0);
 int lo=B(d,2)==7?0:(int)W(d,16),hi=B(d,2)==7?(int)W(d,12)-1:(int)W(d,20);if(hi<=lo)return 0;if(v<lo)v=lo;if(v>hi)v=hi;return (v-lo)*1000/(hi-lo);
}
static u32 shade(u32 c,int a){if(a<3)a=3;if(a>15)a=15;return (c&15u)|(u32)a<<4;} /* alpha 3..15 */
static u32 isq(u32 v){u32 r=0,b=1u<<30;while(b>v)b>>=2;while(b){if(v>=r+b){v-=r+b;r=(r>>1)+b;}else r>>=1;b>>=2;}return r;}
/* An ellipse outline (rx, ry) through the shared curve helper: upper and lower halves, 2 px steps. */
static void ellipse(void *surf,int cx,int cy,int rx,int ry,u32 c){
 short up[200],dn[200];int n=0;if(rx>398)rx=398;
 for(int dx=-rx;dx<=rx&&n<200;dx+=2,n++){int h=(int)((u32)ry*isq((u32)(65536-(dx*dx*65536)/(rx*rx)))>>8);up[n]=(short)(cy-h);dn[n]=(short)(cy+h-1);}
 pg_curve(surf,cx-rx,n,2,up,c);pg_curve(surf,cx-rx,n,2,dn,c);
}
static void rings(void *surf,int cx,int cy,int rmax,u8 *b){
 int fb=NORM(b,0),filt=CELL(b,1),cut=NORM(b,2),width=NORM(b,3),pp=CELL(b,4),sync=CELL(b,5),tm=NORM(b,6);
 u32 base=NFN(0x08142a04,u32(*)(u32))(0);int step=8+22*tm/1000,a=1000;
 for(int k=0;;k++){
  int r=8+k*step;if(r>rmax||a<60)break;
  int alpha=a*15/1000;if(filt)alpha=alpha*(450+55*cut/100)/1000; /* filter on: darker, the lower the cutoff */
  alpha*=2; /* run 21 ("Stronger"): twice as bright and 2 px thick */
  int ox=pp&&k?(k&1?-12:12):0,rx=r*(13+6*width/1000)/10,ry=r*8/10;ellipse(surf,cx+ox,cy,rx,ry,shade(base,alpha));ellipse(surf,cx+ox,cy,rx+1,ry+1,shade(base,alpha));
  a=a*(150+800*fb/1000)/1000;
 }
 (void)sync; /* run 21: no Beat Sync ticks under the rings */
}
/* Reverb styles: tail length (% of the area), kind, early reflections, tone (0 plain, 1 bright, 2 dark). */
enum{K_EXP,K_SLAP,K_NOTCH,K_RESO,K_GATE,K_BLOOM,K_HEAVY,K_GRAIN};
static const u8 styles[15][4]={{22,K_EXP,3,0},{40,K_EXP,4,1},{60,K_EXP,5,0},{35,K_SLAP,2,0},{40,K_NOTCH,3,0},{50,K_RESO,4,0},{85,K_EXP,6,1},
 {50,K_EXP,6,0},{85,K_EXP,5,2},{55,K_EXP,5,0}, /* Small Hall 55 (mk10: same as Large Room; : a shape per style) */{60,K_GATE,4,0},{100,K_EXP,7,0},{100,K_BLOOM,4,1},{100,K_HEAVY,5,0},{85,K_GRAIN,0,0}};
/* envelopes over the tail (33 points, /255): exp(-3.2x); bloom 0.25+0.75 sin(pi x)^1.2 (1-0.4x); slap exp(-5(x-0.15)) */
static const u8 env_exp[33]={255,231,209,189,171,155,140,127,115,104,94,85,77,69,63,57,51,47,42,38,35,31,28,26,23,21,19,17,16,14,13,11,10};
static const u8 env_bloom[33]={64,75,90,105,121,136,151,165,177,188,198,206,212,216,218,218,217,213,209,202,194,185,175,164,152,140,128,115,103,91,81,71,64};
static const u8 env_slap[33]={0,0,0,0,0,247,211,181,155,132,113,97,83,71,61,52,44,38,32,28,24,20,17,15,13,11,9,8,7,6,5,4,4};
static int env(u32 kind,int f){ /* f 0..1000 */
 int i=f*32/1000;
 switch(kind){case K_GATE:return f<800?217:0;case K_BLOOM:return env_bloom[i];case K_HEAVY:return 255-153*f/1000;case K_SLAP:return env_slap[i];default:return env_exp[i];}
}
static u32 rnd(u32 *r){*r=*r*1103515245u+12345u;return *r>>16&0x7fffu;} /* deterministic: the picture is stable */
/* Run 21 ("Stronger", design/run21/sendfx_options.png): the tail twice as bright and drawn in every column
   (was every 2nd), reflections 3 px. Shimmer (option 2): instead of sparkle dots, smaller and dimmer copies of
   the wash ("octave echoes") stacked upward above it; Shift = how far apart they climb, Shim Fbk = how many (1..3). */
static const u16 echo_h[4]={1000,520,300,170},echo_a[4]={1000,600,380,240};
static void tail(void *surf,int x0,int y0,int w,int h,u8 *b,u8 *shim){
 int mode=CELL(b,0),style=CELL(b,1),tm=NORM(b,2),level=NORM(b,3),hicut=NORM(b,4),lowcut=NORM(b,5),pre=NORM(b,6),freeze=CELL(b,7);
 if(style<0||style>14)style=2;const u8 *st=styles[style];u32 kind=st[1],r=4,base=NFN(0x08142a04,u32(*)(u32))(1);
 int cy=y0+h/2,lv=450+550*level/1000,tone=st[3]==1?2:st[3]==2?-3:0,xs=x0+4+pre*w*18/100000;
 for(int i=0;i<st[2];i++){int x=xs+i*7+(int)(rnd(&r)%5)-2,a=(950-100*i)*lv/1000,hh=h*42*a/100000;box(surf,x,cy-hh,3,2*hh,shade(base,a*30/1000+tone));}
 xs+=st[2]*7+4;int room=w-(xs-x0)-6,tl=freeze?room:room*st[0]/100*(400+900*tm/1000)/1000;if(tl>room)tl=room;
 int ne=0,gap=0;
 if(mode&&shim){int shift=NORM(shim,6),sfb=NORM(shim,7); /* exp25: Shift / Shim Fbk on encoders 7 / 8 */ne=1+2*sfb/1000;gap=(cy-y0-12)*(400+600*shift/1000)/1000/ne;} /* the echoes stay inside the picture; Shift spreads them 40..100 % of the room */
 for(int k=ne;k>=0;k--){ /* the echoes first, the main wash last (in front) */
  int ey=cy-k*gap,ex=xs+k*10,el=tl*(1000-120*k)/1000,hs=echo_h[k],as=echo_a[k];r=4+(u32)k;
  for(int j=0;j<el;j++){
   int f=j*1000/(el>1?el:1),e=freeze?179:env(kind,f),x=ex+j;u32 q=rnd(&r);
   if(kind==K_GRAIN){if(q%10<6){int yy=ey+(int)((int)(q>>4&255)-128)*h*4*(400+600*(1000-f)/1000)/1280000*hs/1000;box(surf,x-1,yy-1,3,3,shade(base,(850-600*f/1000)*lv*30/1000000*as/1000+tone));}continue;}
   if(kind==K_NOTCH&&(j/6)%3==2)e=e*35/100;
   if(kind==K_RESO)e=e*(1000+sn((u32)j*256u/19u)*250/256)/1000;
   int dark=1000-(1000-hicut)*f*8/10000,thin=1000-lowcut*f/2000;
   int amp=(int)((long long)h*42*e*thin/1000*(750+250*(int)(q%1000)/1000)/1000*lv/1000/100/255)*hs/1000;
   if(amp<1)continue;
   box(surf,x,ey-amp,1,2*amp,shade(base,(180+420*e/255)*dark/1000*30/1000*as/1000+tone));
  }
 }
 if(freeze)box(surf,x0+w-8,cy-h*42/100,2,h*84/100,0xf2u);
}
static void sendfx(void *g,void *ctx){
 void *surf=(void*)W(ctx,4);u32 n=W(g,0x204);int shimmer=n>3,h=224;
 /* exp26 (on exp25: switching the reverb to Shimmer moved the pictures up): same position and height with or
    without the Shimmer row; its two cells only overlay. */
 rings(surf,320,182+h/2,118,BAR(g,1)); /* exp25: the pictures 70 px lower (titles at y 150), same heights */
 tail(surf,680,182,570,h,BAR(g,2),shimmer?BAR(g,3):0);
}
__attribute__((noinline)) void fx_picture(void *g,void *ctx,u32 mod){   /* exp39: never inlined into the resident stub */
 void *surf=(void*)W(ctx,4);if(!surf)return;
 if(mod){u8 *b=BAR(g,0);u32 type=type_sel(g);modfx_picture(surf,type,CELL(b,1),CELL(b,2),type?CELL(b,3):0,type==2?CELL(b,4):0);}
 else sendfx(g,ctx);
}
#pragma clang attribute pop

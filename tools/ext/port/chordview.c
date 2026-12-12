/* exp44 (2 Dec, demo mock44.js v4): the Chord view's own look - see the comment below. Its own overlay OVL_CHD (the
 * piano page's other overlay was too big for both). GPL-3.0-or-later. */
#include "ext_api.h"
#include "ovl.h"
#include "clip_claim.h"
#define W(p,o) (*(volatile u32*)((u8*)(p)+(o)))
#define B(p,o) (*(volatile u8*)((u8*)(p)+(o)))
#define MODEL ((void*)0x30025300u)
#define PAGE B(MODEL,0x12c)
#define PIANO_VT 0x081a1678u
#define FILL NFN(0x08168d62,void(*)(void*,u32,void*))
#define COLOUR NFN(0x08142a04,u32(*)(u32))
#define TRACK NFN(0x08134dbc,int(*)(void*,u32,u32*))
#define GETP NFN(0x08134a70,int(*)(void*,void*,u32,void*))
#define POS NFN(0x081336b0,int(*)(void*,u32,int*,int*))
#define N_READ NFN(0x0810d590,int(*)(void*,u32,void*))
#define N_NODE NFN(0x0812eedc,int(*)(void*,u32,void*))
#define L_CTOR NFN(0x08180940,void(*)(void*))
#define L_FONT NFN(0x08180990,void(*)(void*,u32))
#define L_TEXT NFN(0x081809de,void(*)(void*,const char*))
#define L_PAINT NFN(0x081805c8,void(*)(void*,void*,void*))
int chord_view_visible(void);int pg_playing(void);u32 chord_cursor(u32 *end);int chord_tap_tick(u32 tick);   /* resident (chord_work/device.c) */
#ifdef EXT_NO_CHORD_EDITOR
/* p171 (session 9): a firmware built without the chord progression editor (build171 --chord-editor 0) has neither; the
   Chord view is then never shown (chord_view_visible() = 0), these only satisfy the link. */
u32 chord_cursor(u32 *end){(void)end;return ~0u;}int chord_tap_tick(u32 tick){(void)tick;return 0;}
#endif
void *piano_current_view(void);u32 chord_project_scale(u8 *rel);int chord_notes(const void *c,int *p);const char *chord_preset_name(u32 i);u32 chord_preset_count(void);
u32 *stp_scratch(u32 k);
#define N_ADD NFN(0x0810d446,void(*)(void*,void*))
#define N_EMPTY NFN(0x0810d43c,void(*)(void*))
#define SNAPSHOT NFN(0x08134d38,void(*)(void*,u32*))
#define PIANO_HEADER NFN(0x0815b730,void(*)(void*))
#define SLOT_VALUE NFN(0x081727b6,void(*)(void*,u32,const char*))
#define SLOT_TITLE(s,t) L_TEXT((u8*)(s)+0x3c8,(t))
#define BG 0xf1u
#define TEXT 0xf2u
#define MUTED 0xb6u
static u8 clab[48][0xa0] __attribute__((aligned(8)));  /* 16 step numbers, 16 chord names, 8 key names (state stays out of the overlay) */
static u32 cpiano,cseen;   /* 1 = the piano roll (burger View), the repaint hash */
/* exp44 Progression mode (2 Dec, demo mock44.js): a tap on the Chord type cell switches the chord header to
   Progression | Voicing | Inversion | Rhythm | Start | Prog Len / Chord Len | Velocity | Bars (Bars stays native). */
typedef struct {u8 voi,inv,rhy,vel,set;} PgOv;   /* set = which of voi/inv/rhy/vel the chord overrides (bits 0..3) */
typedef struct {u32 on,p,s,T,n,L[8],voi,inv,rhy,vel;int sel;PgOv ov[8];u32 acc[8],shown,seq;char txt[8][16];} Pg;
static Pg PG;   /* .bss (SDRAM); T / vel / sel set when Progression mode first opens */
static void *SURF;
void *notes_of(u32 seq);   /* msteps.c */
#define cnotes_of notes_of
static int cv_active(void *v){return v&&PAGE==0x17&&W(v,0)==PIANO_VT&&chord_view_visible()&&!cpiano;}
void cv_pg_header(void *v);void cv_pg_toggle(void *v);int cv_pg_hw(void *v,u32 code,u32 index,u32 *rec);
#pragma clang section text=".ovl.chd" rodata=".ovl.chd.ro"
#pragma clang attribute push (__attribute__((target("long-calls"))), apply_to=function)
static void box(int x,int top,int w,int h,u32 c){if(w>0&&h>0){int r[4]={x,480-top-h,w,h};FILL(r,c,SURF);}}
static void textl(u8 *l,void *ctx,int x,int top,int w,int h,const char *s,u32 colour,u32 ground,u32 font,u32 align){
 if(!W(l,0)){L_CTOR(l);B(l,0x55)=0xff;}if(B(l,0x55)!=(u8)font)L_FONT(l,font);
 if(B(l,0x53)!=(u8)colour||B(l,0x54)!=(u8)ground||B(l,0x51)!=(u8)align||W(l,12)!=(u32)w)B(l,0x5c)=1;
 B(l,0x53)=(u8)colour;B(l,0x54)=(u8)ground;B(l,0x56)=1;B(l,0x51)=(u8)align;L_TEXT(l,s);
 int r[4]={x,480-top-h,w,h};W(l,4)=(u32)r[0];W(l,8)=(u32)r[1];W(l,12)=(u32)r[2];W(l,16)=(u32)r[3];L_PAINT(l,ctx,r);
}
static u32 seq_of(void *v){u32 s=W(v,0x11cd00);return s?s:W(MODEL,0x144);}
static u32 steps_of(u32 seq){u32 n=0;GETP(MODEL,&seq,0x62,&n);return n<1?16u:n>256?256:n;}
static u32 row_of(u32 seq){u32 r=99;GETP(MODEL,&seq,0x73,&r);return r;}
static int track_of(u32 owner){for(u32 t=0;t<8;t++){u32 h=0;if(TRACK(MODEL,t,&h)&&h==owner)return (int)t;}return -1;}
static u32 colour_of(u32 owner){int t=track_of(owner);return t<0?0xau:COLOUR((u32)t)&15u;}
static int play_step(u32 owner,u32 seq,u32 len){
 if(!pg_playing())return -1;int t=track_of(owner),r=-1,q=-1;if(t<0)return -1;int p=POS(MODEL,(u32)t,&r,&q);
 return p>=0&&r==(int)row_of(seq)?p%(int)len:-1;}
typedef struct {u32 set[4],n,vel,len;} Cell;
extern const char nm_nn[12][3];extern const u16 nm_q[11];extern const char nm_sfx[11][5];   /* msteps.c, resident (exp45) */
#define nn nm_nn
static u32 put(char *d,const char *s){u32 i=0;while(s[i]){d[i]=s[i];i++;}d[i]=0;return i;}
static void name_of(const Cell *c,char *out){
 int lo=-1;for(u32 p=0;p<128&&lo<0;p++)if(c->set[p>>5]>>(p&31)&1u)lo=(int)p;if(lo<0){out[0]=0;return;}
 u32 pc=0;for(u32 p=0;p<128;p++)if(c->set[p>>5]>>(p&31)&1u)pc|=1u<<(p%12u);
 if(c->n>=2){const u16 *q=nm_q;const char (*sfx)[5]=nm_sfx;
  for(u32 k=0;k<11;k++)for(u32 r=0;r<12;r++){if(!(pc>>r&1u))continue;u32 rot=((pc>>r)|(pc<<(12u-r)))&0xfffu;if(rot!=q[k])continue;
   u32 i=put(out,nn[r]);put(out+i,sfx[k]);return;}}
 u32 i=put(out,nn[lo%12]);out[i++]=(char)('0'+(lo/12-1<0?0:lo/12-1));out[i]=0;
 if(c->n>1){out[i++]='+';out[i++]=(char)('0'+(c->n-1>9?9:c->n-1));out[i]=0;}
}

/* ---- exp44 Chord view look (2 Dec, demo mock44.js v4): the current Chord workflow and header unchanged; instead of
   the piano roll: the bar of the cursor chord as a strip (step numbers, beat lines), per chord its name at its start, a
   4 px line in the track colour as long as it sounds (brightness = velocity), a tick at every rhythm hit, overlapping
   chords one lane lower, the cursor chord with open-sided white lines (an empty slot: lines only); below, the cursor
   chord's notes on three octaves (80 px). Chords are read from the clip's notes: notes starting together = one hit,
   back-to-back identical hits = one chord (as the resident chord engine adopts them). Burger View = the piano roll. */
#define CH_N 24
typedef struct {u32 s,e,set[4],n,vel,hits[16],nh,lane;} Ch;
static u32 chords_of(void *nl,u32 t0,u32 t1,Ch *out){
 u32 n=0,cnt=nl?W(nl,0x3000):0,e[6];if(cnt>511)return 0;
 for(u32 i=0;i<cnt;i++){if(!N_READ(nl,i,e)||B(e,0)!=1)continue;u32 t=e[1],end=e[1]+e[2],p=e[4]&127u;if(end<=t0||t>=t1)continue;
  Ch *c=0;for(u32 k=0;k<n;k++)if(out[k].hits[out[k].nh-1u]==t){c=&out[k];break;}
  if(!c){if(n>=CH_N)continue;c=&out[n++];for(u32 k=0;k<4;k++)c->set[k]=0;c->s=t;c->e=end;c->n=0;c->nh=1;c->hits[0]=t;c->lane=0;u32 v=e[4]>>16&127u;c->vel=v?v:100u;}
  if(!(c->set[p>>5]>>(p&31)&1u)){c->set[p>>5]|=1u<<(p&31);c->n++;}if(end>c->e)c->e=end;}
 /* sort by start, then merge back-to-back identical hits into one chord */
 for(u32 a=1;a<n;a++)for(u32 b=a;b>0&&out[b].s<out[b-1u].s;b--){Ch t=out[b];out[b]=out[b-1u];out[b-1u]=t;}
 u32 m=0;for(u32 k=0;k<n;k++){Ch *c=&out[k];
  if(m){Ch *p=&out[m-1u];u32 same=p->n==c->n;for(u32 j=0;j<4;j++)same&=p->set[j]==c->set[j];
   if(same&&c->s<=p->e&&c->s>p->hits[p->nh-1u]&&p->nh<16u){p->hits[p->nh++]=c->s;if(c->e>p->e)p->e=c->e;continue;}}
  if(m!=k)out[m]=*c;m++;}
 for(u32 k=0;k<m;k++){u32 l=0;for(;;l++){u32 free=1;for(u32 j=0;j<k;j++)if(out[j].lane==l&&out[j].s<out[k].e&&out[k].s<out[j].e)free=0;if(free)break;}out[k].lane=l;}
 return m;
}
__attribute__((used,noinline)) void cv_tick(void *g){void *v=(u8*)g-0x38,*nl=cnotes_of(seq_of(v));u32 e=0,h=PG.on*5u+PG.p*11u+(u32)PG.sel*13u+PG.L[0]+PG.L[1]*3u+PG.s+chord_cursor(&e)*7u+e+(nl?claim_sum(nl)+W(nl,0x3000):0u)+(u32)play_step(W(v,0x11cd08),seq_of(v),steps_of(seq_of(v)))*977u;if(h!=cseen){cseen=h;B(g,0x4f0)=1;}if(PG.on)cv_pg_header(v);}
static u32 pg_start(u32 i);
__attribute__((used,noinline)) void cv_draw(void *g,void *ctx){
 void *v=(u8*)g-0x38;SURF=(void*)W(ctx,4);if(!SURF)return;u32 seq=seq_of(v),owner=W(v,0x11cd08),tc=colour_of(owner),cend=0,cur=chord_cursor(&cend),empty=cur>>31;cur&=0x7fffffffu;
 if(cur==0x7fffffffu)cur=0;u32 pm=PG.on&&PG.p,t0=0,t1=steps_of(seq)*960u;   /* exp46: the whole clip on screen, the steps closer as it grows */void *nl=cnotes_of(seq);
 /* x of a tick: the strip is the whole clip */
 #define X(t) (8+(int)(((t)>t0?(t)-t0:0u)*1264u/(t1-t0)))
 if(pm){empty=0;cur=PG.sel>=0?pg_start((u32)PG.sel):0xffffffffu;}
 box(0,64,1280,365,BG);
 if(PG.on){static const char *const tt[7]={"Progression","Voicing","Inversion","Rhythm","Start","Chord Len","Velocity"};   /* exp46: no Prog Len - Bars (encoder 8) is the length */
  for(u32 i=0;i<7;i++){box((int)i*160+2,2,156,24,BG);textl(clab[40+i],ctx,(int)i*160,4,160,22,(i==4||i==5)&&PG.sel<0?"":tt[i],MUTED,BG,0,2);}
  box(80-6,58,2,2,MUTED);box(80+4,58,2,2,TEXT);}   /* the two tap dots under Progression (second = active) */
 {u32 bars=(t1+15359u)/15360u;   /* exp46: 1 bar = step numbers and beat lines; longer = bar numbers, bar lines, faint beats */
  if(bars<=1u)for(u32 i=0;i<16;i++){int x=8+(int)i*79;char num[4];num[0]=(char)('0'+(i+1u)/10u);num[1]=(char)('0'+(i+1u)%10u);num[2]=0;textl(clab[i],ctx,x+8,78,30,16,num,MUTED,BG,3,0);
   if(!(i&3u))box(x,80,1,170,0xf3u);}
  else for(u32 i=0;i<bars&&i<16u;i++){int x=X(i*15360u),w=X((i+1u)*15360u)-x;char num[4];u32 q=i+1u;num[0]=(char)('0'+q/10u);num[1]=(char)('0'+q%10u);num[2]=0;
   textl(clab[i],ctx,x+6,78,30,16,q<10?num+1:num,MUTED,BG,3,0);box(x,80,1,170,0xf3u);if(w>=120)for(u32 k=1;k<4;k++)box(x+w*(int)k/4,96,1,154,0x56u);}}
 Ch cs[CH_N];u32 n=chords_of(nl,t0,t1,cs),shown=0;int ps=play_step(owner,seq,steps_of(seq));
 for(u32 k=0;k<n;k++){Ch *c=&cs[k];int x=X(c->s),x1=X(c->e<t1?c->e:t1),y=(int)c->lane*62;if(y>124)continue;
  u32 sel=!empty&&c->s<=cur&&cur<c->e,sh=(sel||(pm&&PG.sel<0)?10u:7u)+c->vel*5u/127u;if(sh>15u)sh=15u;
  if(shown<16u&&c->s>=t0){Cell cl;for(u32 j=0;j<4;j++)cl.set[j]=c->set[j];cl.n=c->n;char nm[12];name_of(&cl,nm);textl(clab[16+shown],ctx,x+12,y+114,200,28,nm,sel||(pm&&PG.sel<0)?TEXT:MUTED,BG,1,0);shown++;}
  box(x+12,y+151,x1-x-24,4,sh<<4|tc);
  for(u32 h=0;h<c->nh;h++)if(c->hits[h]>=t0&&c->hits[h]<t1)box(X(c->hits[h])+12,y+146,2,15,sh<<4|tc);
  if(sel){box(x+4,y+104,x1-x-8,1,TEXT);box(x+4,y+166,x1-x-8,1,TEXT);}}
 if(pm&&PG.sel<0){box(12,104,1256,1,TEXT);box(12,166,1256,1,TEXT);}   /* nothing selected = the whole progression */
 if(empty&&cend>cur){int x=X(cur),x1=X(cend<t1?cend:t1);box(x+4,104,x1-x-8,1,TEXT);box(x+4,166,x1-x-8,1,TEXT);}
 if(ps>=0&&(u32)ps*960u>=t0&&(u32)ps*960u<t1){int x=X((u32)ps*960u);box(x+4,246,X((u32)ps*960u+960u)-x-8,2,TEXT);}
 if(pm&&PG.sel<0)cur=PG.s;
 /* the cursor chord's notes on three octaves */
 /* exp3w (Up / Down octave looked like nothing happened - the keyboard followed the chord): the 3-octave window
    stays where it is and moves only when the chord leaves it, so an octave change visibly moves the lit keys */
 static int kb_lo1;u32 set[4]={0,0,0,0};int lo=kb_lo1?kb_lo1-1:48;   /* .bss: 0 = not set yet */
 for(u32 k=0;k<n;k++)if(!empty&&cs[k].s<=cur&&cur<cs[k].e){for(u32 j=0;j<4;j++)set[j]=cs[k].set[j];int mn=-1,mx=-1;
  for(u32 p=0;p<128;p++)if(set[p>>5]>>(p&31)&1u){if(mn<0)mn=(int)p;mx=(int)p;}
  if(mn>=0&&(mn<lo||mx>lo+35)){lo=mn/12*12;if(mx>lo+35)lo=mx/12*12-24;if(lo<0)lo=0;kb_lo1=lo+1;}break;}
 static const u8 wk[7]={0,2,4,5,7,9,11};int kw=1232/21,ky=316,kh=80;u32 nl2=0;
 for(int k=0;k<21;k++){int p=lo+12*(k/7)+wk[k%7],x=24+k*kw;u32 on=p<128&&(set[p>>5]>>(p&31)&1u);box(x,ky,kw-2,kh,on?0xf0u|tc:0x62u);
  if(on&&nl2<8u){char nm[6];u32 q=put(nm,nn[p%12]);nm[q++]=(char)('0'+(p/12-1<0?0:p/12-1));nm[q]=0;textl(clab[32+nl2],ctx,x,ky+kh-20,kw-2,16,nm,BG,0xf0u|tc,3,2);nl2++;}}
 for(int k=0;k<21;k++){if(k%7==2||k%7==6)continue;int p=lo+12*(k/7)+wk[k%7]+1,x=24+(k+1)*kw-kw*3/10;u32 on=p<128&&(set[p>>5]>>(p&31)&1u);box(x,ky,kw*6/10,kh*58/100,on?0xf0u|tc:0x12u);}
}
static void pg_tap(void *v,u32 x);
__attribute__((used,noinline)) int cv_touch(void *g,u32 up,u32 *pt){
 if(!pt||!up)return 1;u32 x=pt[0],y=480u-pt[1];if(y<80u||y>250u)return 1;if(PG.on&&PG.p){pg_tap((u8*)g-0x38,x);B(g,0x4f0)=1;return 1;}u32 cend=0,cur=chord_cursor(&cend)&0x7fffffffu;if(cur==0x7fffffffu)cur=0;
 int st=((int)x-8)/79;if(st<0)st=0;if(st>15)st=15;chord_tap_tick(cur/15360u*15360u+(u32)st*960u);B(g,0x4f0)=1;return 1;
}

/* ---- Progression mode ---------------------------------------------------------------------------------------------- */
static const u8 pdeg[12][4]={{0,4,5,3},{5,3,0,4},{1,4,0,0},{0,5,3,4},{0,3,4,3},{0,2,5,3},{0,5,2,6},{0,6,5,6},{0,3,4,0},{0,5,3,4},{0,3,6,2},{0,2,6,3}};   /* = chord_work/chords.c presets */
static const u8 pcnt[12]={4,4,3,4,4,4,4,4,4,4,4,4},pmajv[12]={0,0,0,0,0,0,0,0,1,1,0,0};
static const char rnames[8][9]={"Hold","2 hits","3 hits","4 hits","8ths","16ths","Offbeat","Tresillo"};
static const char vnames[3][7]={"Close","Open","Drop 2"};
static u32 rhits(u32 r,u32 len,u32 *at,u32 *dur){   /* = chord_work/device.c hits() */
 const u32 st=960;u32 n=0;if(r==0||r>=8u||len<2){at[0]=0;dur[0]=len;return 1;}
 if(r<=3){u32 slot=len/(r+1);for(u32 i=0;i<=r;i++){at[n]=i*slot;dur[n]=slot/2?slot/2:1;n++;}return n;}
 if(r==7){static const u8 tr[3]={0,3,6};for(u32 b=0;b<len&&n<16;b+=8*st)for(u32 i=0;i<3&&n<16;i++){u32 t=b+tr[i]*st;if(t<len){at[n]=t;dur[n]=st;n++;}}}
 else{u32 step=r==5?st:2*st,d=r==5?st/2:st;for(u32 t=r==6?st:0;t<len&&n<16;t+=step){at[n]=t;dur[n]=d;n++;}}
 for(u32 i=0;i<n;i++)if(at[i]+dur[i]>len)dur[i]=len-at[i];return n;}
static u32 ov(u32 i,u32 k){PgOv *o=&PG.ov[i];u32 g=k==0?PG.voi:k==1?PG.inv:k==2?PG.rhy:PG.vel;return o->set>>k&1u?(k==0?o->voi:k==1?o->inv:k==2?o->rhy:o->vel):g;}
static void pg_split(void){PG.n=PG.p?pcnt[PG.p-1u]:0;u32 left=PG.T/960u;for(u32 i=0;i<PG.n;i++){u32 l=(left+(PG.n-i)/2u)/(PG.n-i);PG.L[i]=l*960u;left-=l;}}
static u32 pg_start(u32 i){u32 s=PG.s;for(u32 k=0;k<i;k++)s+=PG.L[k];return s;}
/* the chord of progression slot i as resident chord_work Chord (same layout as chords.h) */
typedef struct {u32 start,end;short root,type,voicing,inversion,strum;u8 velocity,degree,seventh,quality_override,manual_inversion,pinned;} Chd;
static u32 pg_pitches(u32 i,int *p){
 u8 rel[7];u32 tonic=chord_project_scale(rel),d=pdeg[PG.p-1u][i],r=rel[d%7u];int third=(int)((rel[(d+2u)%7u]+12u-r)%12u),fifth=(int)((rel[(d+4u)%7u]+12u-r)%12u);
 Chd c={0};c.start=0;c.end=960;c.root=(short)(48+(int)tonic+(int)r);c.type=(short)(pmajv[PG.p-1u]&&d==4u?0:third==4?(fifth==8?3:0):(fifth==6?2:1));
 c.voicing=(short)ov(i,0);c.inversion=(short)ov(i,1);c.velocity=(u8)ov(i,3);int n=chord_notes(&c,p);
 if(n<=0){c.inversion=0;n=chord_notes(&c,p);}return n>0?(u32)n:0u;}
/* exp46 (2 Dec): a note belongs to a chord when another note starts at the same tick; single notes are the melody */
__attribute__((noinline)) static int is_chord(void *nl,u32 cnt,u32 i,u32 t){u32 f[6];for(u32 j=0;j<cnt;j++)if(j!=i&&N_READ(nl,j,f)&&B(f,0)==1&&f[1]==t)return 1;return 0;}
/* exp46 (2 Dec: "when i increase the length i want it to automatically multiply the content"): a new clip length
   (Bars in the Chord view, Prog Len in Progression mode) - the melody repeats to fill it (cut at the end; shorter = cut),
   the chords stretch / shrink in proportion (whole sixteenths), the Chord view's chord list and the progression too;
   one Undo step. Returns 1 when the length changed. */
static u32 radd[320*6];
__attribute__((noinline)) static u32 scl(u32 x,u32 ns,u32 os){return (x*ns/os+480u)/960u*960u;}   /* x ticks x ns / os, whole sixteenths */
static int cv_len_to(void *v,u32 ns){
 u32 seq=seq_of(v);void *nl=cnotes_of(seq);u32 *t0=stp_scratch(0),*t1=stp_scratch(1);if(!seq||!nl||!t0||!t1)return 0;
 u32 cnt=W(nl,0x3000),e[6],os=steps_of(seq);if(cnt>511||ns==os)return 0;
 u32 OL=os*960u,NL=ns*960u,na=0,del=0;N_EMPTY(t1);
 for(u32 i=0;i<cnt;i++){if(!N_READ(nl,i,e)||B(e,0)!=1)continue;int ch=is_chord(nl,cnt,i,e[1]);N_ADD(t1,e);del++;
  if(ch){u32 *a=radd+na*6;if(na>=320)break;for(u32 k=0;k<6;k++)a[k]=e[k];a[3]=0;
   a[1]=scl(e[1],ns,os);a[2]=scl(e[2],ns,os);if(a[2]<960u)a[2]=960u;if(a[1]>=NL)continue;if(a[1]+a[2]>NL)a[2]=NL-a[1];na++;continue;}
  for(u32 k=0;e[1]+k*OL<NL&&na<320;k++){u32 *a=radd+na*6;for(u32 q=0;q<6;q++)a[q]=e[q];a[3]=0;a[1]=e[1]+k*OL;if(a[1]+a[2]>NL)a[2]=NL-a[1];na++;}}
 SNAPSHOT(MODEL,&seq);
 {u32 d[5]={EV171(0xd7),seq,0x62,ns,0};NFN(0x08141ea4,int(*)(void*,void*))(MODEL,d);}   /* the clip's Step Count, audio core included (seqview.c) */
 notes_commit(seq,nl,radd,na,t0,t1,del,na);
 {void **chord_state_slot(void);void **sl=chord_state_slot();u8 *d=sl?(u8*)*sl:0;   /* the Chord view's own chord list (chord_work/device.c Device: phrase.count +240, chords +24C, 24 B each; offsets from chord_cursor) */
  if(d&&W(d,0)==0x31484342u){u32 n=W(d,0x240);if(n>16u)n=16u;for(u32 q=0;q<n;q++){u8 *c=d+0x24c+q*24u;u32 a=scl(W(c,0),ns,os),b=scl(W(c,4),ns,os);W(c,0)=a;W(c,4)=b;}}}
 if(PG.on){PG.s=scl(PG.s,ns,os);PG.T=scl(PG.T,ns,os);for(u32 q=0;q<PG.n;q++){PG.L[q]=scl(PG.L[q],ns,os);if(PG.L[q]<960u)PG.L[q]=960u;}}
 return 1;
}
/* encoder 8 (Bars) of the Chord view, both modes: one bar per detent, 1 .. 16 bars */
static void cv_bars(void *v,int st){u32 seq=seq_of(v),os=steps_of(seq);int nb=(int)((os+15u)/16u)+st;if(nb<1||nb>16)return;
 if(cv_len_to(v,(u32)nb*16u))PIANO_HEADER(v);}   /* the strip repaints on its own (cv_tick: the notes changed) */
static void pg_write(void *v){
 u32 seq=seq_of(v);void *nl=cnotes_of(seq);u32 *t0=stp_scratch(0),*t1=stp_scratch(1);if(!nl||!t0||!t1||!PG.p)return;
 u32 cnt=W(nl,0x3000),e[6],del=0,lo=PG.s,hi=PG.s+PG.T;if(cnt>511)return;N_EMPTY(t1);
 for(u32 i=0;i<cnt;i++){if(!N_READ(nl,i,e)||B(e,0)!=1||e[1]<lo||e[1]>=hi||!is_chord(nl,cnt,i,e[1]))continue;N_ADD(t1,e);del++;}   /* exp46: a melody (single notes) stays */
 static u32 add[96*6];u32 na=0;
 for(u32 i=0;i<PG.n;i++){int p[6];u32 np=pg_pitches(i,p),at[16],du[16],nh=rhits(ov(i,2),PG.L[i],at,du),s0=pg_start(i);
  for(u32 h=0;h<nh;h++)for(u32 k=0;k<np&&na<96;k++){u32 *a=add+na*6;a[0]=1;a[1]=s0+at[h];a[2]=du[h];a[3]=0;u32 vel=ov(i,3);a[4]=(u32)p[k]|(vel==100u?0u:vel)<<16;a[5]=0;na++;}}
 SNAPSHOT(MODEL,&seq);notes_commit(seq,nl,add,na,t0,t1,del,na);
}
static void dur_txt(char *o,u32 t){u32 n=t/960u,b=n/16u,q=n%16u/4u,r=n%4u,i=0;
 if(b){if(b>9){o[i++]=(char)('0'+b/10u);}o[i++]=(char)('0'+b%10u);i+=put(o+i,b>1?" bars":" bar");}
 if(q){if(i)o[i++]=' ';o[i++]=(char)('0'+q);i+=put(o+i,q>1?" beats":" beat");}
 if(r){if(i)o[i++]=' ';o[i++]=(char)('0'+r);i+=put(o+i,"/16");}if(!i)i+=put(o,"0");o[i]=0;}
static void pos_txt(char *o,u32 t){u32 n=t/960u,i=0;o[i++]=(char)('1'+n/16u%9u);i+=put(o+i," / ");o[i++]=(char)('1'+n%16u/4u);o[i++]='.';o[i++]=(char)('1'+n%4u);o[i]=0;}
/* rewrite the chord header's cells 0..6 (titles and values) whenever the native header comes back */
__attribute__((used,noinline)) void cv_pg_header(void *v){
 u8 *bar=(u8*)v+0x55f0;static const char *const tt[7]={"Progression","Voicing","Inversion","Rhythm","Start","Chord Len","Velocity"};
 int sel=PG.sel;char val[7][16];put(val[0],PG.p?chord_preset_name(PG.p-1u):"Off");put(val[1],vnames[sel>=0?ov((u32)sel,0):PG.voi]);
 {u32 x=sel>=0?ov((u32)sel,1):PG.inv;val[2][0]=(char)('0'+x);val[2][1]=0;}put(val[3],rnames[sel>=0?ov((u32)sel,2):PG.rhy]);
 if(sel>=0){pos_txt(val[4],pg_start((u32)sel));dur_txt(val[5],PG.L[sel]);}else{val[4][0]=val[5][0]=0x20;val[4][1]=val[5][1]=0;}   /* exp46: Start / Chord Len only for a selected chord (a space: an empty text means the native one) */{u32 x=sel>=0?ov((u32)sel,3):PG.vel,i=0;if(x>=100)val[6][i++]=(char)('0'+x/100u);if(x>=10)val[6][i++]=(char)('0'+x/10u%10u);val[6][i++]=(char)('0'+x%10u);val[6][i]=0;}
 for(u32 i=0;i<7;i++){u8 *slot=bar+0x38+i*0x468,*lt=slot+0x3c8+0x31;const char *t=i==5&&sel>=0?"Chord Len":tt[i];u32 same=1;
  for(u32 k=0;t[k]||lt[k];k++)if(lt[k]!=(u8)t[k]){same=0;break;}
  u8 *vt=slot+0xa8+0x31;u32 vs=1;for(u32 k=0;k<16&&(val[i][k]||vt[k]);k++)if((u8)val[i][k]!=vt[k]){vs=0;break;}   /* the value label's own text: the native header may have rewritten it */
  (void)same;if(!B(slot+0x3c8,0x30)){B(slot+0x3c8,0x30)=1;B(slot,0x5c)=1;}   /* the native title comes from the registry: hidden, ours is drawn by cv_draw */
  if(!vs){SLOT_VALUE(bar,i,val[i]);for(u32 k=0;k<16;k++)PG.txt[i][k]=val[i][k];B(slot,0x5c)=1;}}
}
/* encoder i turned by st steps */
static void pg_turn(void *v,u32 i,int st){
 int sel=PG.sel;PgOv *o=sel>=0?&PG.ov[sel]:0;
 switch(i){
  case 0:{int p=(int)PG.p+st;if(p<0)p=0;if(p>12)p=12;PG.p=(u32)p;PG.sel=-1;for(u32 k=0;k<8;k++)PG.ov[k].set=0;pg_split();break;}
  case 1:case 2:case 3:case 6:{u32 k=i==1?0u:i==2?1u:i==3?2u:3u,mx=k==0?2u:k==1?2u:k==2?7u:127u,mn=k==3?1u:0u;int x=(int)(o?ov((u32)sel,k):k==0?PG.voi:k==1?PG.inv:k==2?PG.rhy:PG.vel)+st*(k==3?3:1);
   if(x<(int)mn)x=(int)mn;if(x>(int)mx)x=(int)mx;if(o){if(k==0)o->voi=(u8)x;else if(k==1)o->inv=(u8)x;else if(k==2)o->rhy=(u8)x;else o->vel=(u8)x;o->set|=(u8)(1u<<k);}
   else{if(k==0)PG.voi=(u32)x;else if(k==1)PG.inv=(u32)x;else if(k==2)PG.rhy=(u32)x;else PG.vel=(u32)x;}break;}
  case 4:{if(sel<=0)return;int a=(int)PG.L[sel-1]+st*3840,b=(int)PG.L[sel]-st*3840;if(a>=960&&b>=960){PG.L[sel-1]=(u32)a;PG.L[sel]=(u32)b;}break;}
  case 5:{if(sel<0)return;
   /* the selected chord longer / shorter by a beat, the others share the rest in proportion (whole beats when possible) */
   u32 n=PG.n,total=PG.T/960u;int want=(int)(PG.L[sel]/960u)+st*4;if(want<1)want=1;if(want>(int)(total-(n-1u)))want=(int)(total-(n-1u));u32 rest=total-(u32)want,old=0;
   for(u32 q=0;q<n;q++)if((int)q!=sel)old+=PG.L[q]/960u;u32 left=rest,last=0;
   for(u32 q=0;q<n;q++){if((int)q==sel)continue;last=q;u32 l=old?PG.L[q]/960u*rest/old:1u;if(l<1)l=1;PG.L[q]=l*960u;left=left>=l?left-l:0;}
   if(left)PG.L[last]+=left*960u;PG.L[sel]=(u32)want*960u;break;}
 }
 pg_write(v);
}
static void pg_tap(void *v,u32 x){u32 t=PG.s+(x>8u?x-8u:0u)*PG.T/1264u;int k=-1;for(u32 i=0;i<PG.n;i++){u32 s0=pg_start(i);if(t>=s0&&t<s0+PG.L[i])k=(int)i;}
 if(k<0)return;PG.sel=PG.sel==k?-1:k;cv_pg_header(v);}
/* drum op 4 (every hardware message): the encoders belong to Progression mode while it shows (Bars = native) */
__attribute__((used,noinline)) int cv_pg_hw(void *v,u32 code,u32 index,u32 *rec){
 if(code==0xab&&index==7u){int a=(int)PG.acc[7]+(int)rec[4],st=a/12800;PG.acc[7]=(u32)(a-st*12800);if(st)cv_bars(v,st);if(PG.on)cv_pg_header(v);return 1;}   /* exp46: Bars multiplies / stretches */
 if(code!=0xab||index>6u)return 0;int d=(int)rec[4],u=index==6?1260:12800,a=(int)PG.acc[index]+d,st=a/u;PG.acc[index]=(u32)(a-st*u);if(st){pg_turn(v,index,st);cv_pg_header(v);}return 1;}
__attribute__((used,noinline)) void cv_pg_toggle(void *v){PG.on^=1u;if(!PG.vel){PG.vel=100;PG.sel=-1;}if(PG.on){PG.s=0;PG.T=steps_of(seq_of(v))*960u;}   /* exp46: the progression is the whole clip (Bars = its length) */for(u32 i=0;i<8;i++)PG.txt[i][0]=0;
 if(PG.on)cv_pg_header(v);else{u8 *bar=(u8*)v+0x55f0;for(u32 i=0;i<7;i++){B(bar+0x38+i*0x468+0x3c8,0x30)=0;}PIANO_HEADER(v);}B((u8*)v+0x38,0x4f0)=1;}
#pragma clang attribute pop
#pragma clang section text="" rodata=""
/* resident (msteps.c mst_ui first): 33 burger View toggle (a = 1) / read; 14 / 27 / 28 / 29 while the look is shown.
   Returns 0 = not ours, 2 = handled but let the native tick go on, else the op's value. */
int cv_ui(u32 op,u32 a,u32 b){
 if(op==33){if(a)cpiano^=1u;return cpiano?1:2;}
 void *v=(u8*)a-0x38;if(!cv_active(v)||!ovl_use(OVL_CHD))return 0;   /* mst_ui hands only 14 / 27 / 28 / 29 here */
 if(op==14){cv_tick((void*)a);return 2;}
 if(op==29){if(!b||!W((void*)b,4))return 0;cv_draw((void*)a,(void*)b);return 1;}
 return cv_touch((void*)a,op==28,(u32*)b);
}
/* drum op 17 (a tap on a header cell, macro_ui.c) on the Chord type cell = Progression mode on / off; drum op 4 = its encoders */
int cv_pg_drum(u32 op,u32 a,u32 b){
 void *v=piano_current_view();if(!cv_active(v)||!ovl_use(OVL_CHD))return 0;
 if(op==4)return PG.on||((a&0xffffu)==0xabu&&a>>16==7u)?cv_pg_hw(v,a&0xffffu,a>>16,(u32*)b):0;   /* exp46: Bars also in Chord mode */
 if((u8*)a!=(u8*)v+0x55f0+0x38)return 0;cv_pg_toggle(v);return 1;
}

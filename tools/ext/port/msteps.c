/* exp44 (30 Nov + 2 Dec 2026, docs: design note Bento_Melodic_Steps_2026-11-30.md, online demo mock44.js): the melodic
 * Steps view as one-shot step cells instead of the piano roll.
 *   - 32 cells (8 x 4, the one-shot Steps geometry; exp52, maintainer: 32 like the one-shot page, exactly N for N < 32): the step number, a box in the track colour when notes start on that
 *     step (brightness = velocity), the note name or the chord name (read from the notes, so chords from the Chord view,
 *     recordings or the piano roll show the same), a thin bar under steps a held note still sounds on, the playhead bar;
 *   - pads (Pads mode / chord pads) ARM what they play: the audio core publishes the held notes incl. chord tones
 *     (chord_keys_snapshot); tap an empty step = it gets the armed note / chord, tap a filled step = it is cleared
 *     (2 Dec: "tap stays clear");
 *   - hold a step (300 ms) = its notes are selected natively, so the native note header (Note, Velocity, Prob, Start,
 *     Length, Ratchet, Lock 1, Lock 2) edits them; pads while holding = that step gets what they play; release = none;
 *   - Left / Right = previous / next step with notes (selected), Up / Down = previous / next 32 steps (exp3m, owner 8 Dec;
 *     the page follows the playhead while playing); a slide that starts on a set step clears what it crosses (exp3m).
 * Resident (no firmware change): seqview.c ui30 hands ops 14 (grid tick), 27 / 28 (grid touch down / up) and 29 (grid
 * paint: 1 = no native grid) here, drummer_view.c op 4 the arrows. Drawing and edits live in the overlay OVL_EUC (the
 * piano page's views share it). GPL-3.0-or-later. */
#include "ext_api.h"
#include "ovl.h"
#include "clip_claim.h"
#define W(p,o) (*(volatile u32*)((u8*)(p)+(o)))
#define B(p,o) (*(volatile u8*)((u8*)(p)+(o)))
#define MODEL ((void*)0x30025300u)
#define NOW W((void*)0x3001fe2cu,0)
#define PAGE B(MODEL,0x12c)
#define PIANO_VT 0x081a1678u
#define FILL NFN(0x08168d62,void(*)(void*,u32,void*))
#define COLOUR NFN(0x08142a04,u32(*)(u32))
#define TRACK NFN(0x08134dbc,int(*)(void*,u32,u32*))
#define GETP NFN(0x08134a70,int(*)(void*,void*,u32,void*))
#define POS NFN(0x081336b0,int(*)(void*,u32,int*,int*))
#define N_READ NFN(0x0810d590,int(*)(void*,u32,void*))
#define N_NODE NFN(0x0812eedc,int(*)(void*,u32,void*))
#define N_ADD NFN(0x0810d446,void(*)(void*,void*))
#define N_EMPTY NFN(0x0810d43c,void(*)(void*))
#define SNAPSHOT NFN(0x08134d38,void(*)(void*,u32*))
#define PIANO_HEADER NFN(0x0815b730,void(*)(void*))
#define SEL_CLEAR NFN(0x08176d0c,void(*)(void*,u32))
#define SEL_ADD NFN(0x08176dae,void(*)(void*,u32,u32))
#define L_CTOR NFN(0x08180940,void(*)(void*))
#define L_FONT NFN(0x08180990,void(*)(void*,u32))
#define L_TEXT NFN(0x081809de,void(*)(void*,const char*))
#define L_PAINT NFN(0x081805c8,void(*)(void*,void*,void*))
int piano_custom_view(void);int chord_view_visible(void);void *piano_current_view(void);int piano_one_shot(void*);int pg_playing(void);
int chord_keys_snapshot(u32 owner,u32 *notes,u32 *held,u32 *root);u32 chord_keys_track(void);
#define MS_CHILD NFN(0x08134d76,int(*)(void*,void*,u32,void*))
int piano_selecting(void *v);   /* melodic_eu.c: the footer Select is lit */
u32 *stp_scratch(u32 k);   /* berlin_view.c: the Stepper's two native note lists (SDRAM), 0 = none */
int berlin_ui(u32,u32,u32,u32,u32) __attribute__((weak));
#define BG 0xf1u
#define TEXT 0xf2u
#define MUTED 0xb6u
#define FAINT 0x62u
#define RAISED 0x22u
#define HOLD_MS 300u
typedef struct {u32 view,grid,down,dx,dy,t0,cell,held,arm[4],armed,keys[4],page,seen,hid,stamp,sel[8],ask,last,paint,made,moved,mine;} Ms;   /* exp52d: last cell under the finger, paint = a slide adds, made = the down added this cell, moved, mine = a hold selected a step (stays after release) */   /* exp52 ask: the Euclid freeze prompt is up (1 + pending tap: cell | fill << 16) */
static Ms S;
static u8 lab[66][0xa0] __attribute__((aligned(8)));   /* exp52: 32 step numbers, 32 names, the page, 1 spare (state stays out of the overlay) */
static void *SURF;

void *notes_of(u32 seq){void *root=(void*)W(MODEL,0),*node=0;return seq&&root&&N_NODE(root,seq,&node)&&node?(u8*)node+12:0;}
static int active(void *v){
 return v&&PAGE==0x17&&W(v,0)==PIANO_VT&&!B(v,0x125dac)&&!B(v,0x125dae)&&!piano_one_shot(v)&&!piano_custom_view()&&!chord_view_visible()
  &&!(berlin_ui&&berlin_ui(21,(u32)v,0,0,0));}

/* exp45 (exp44 hardware crash: melodic Steps with notes): the chord / note name tables live in the resident part, shared
   by msteps.c and chordview.c. As identical static tables in both overlays, LTO kept ONE copy (in the Chord view
   overlay), so the Steps cells read code bytes as names and overran their 12-byte buffer. build_ext.py now refuses any
   reference from one overlay into another. */
const char nm_nn[12][3]={"C","C#","D","Eb","E","F","F#","G","Ab","A","Bb","B"};
const u16 nm_q[11]={0x091,0x089,0x049,0x085,0x0a1,0x491,0x891,0x489,0x449,0x081,0x111};   /* bits from the root */
const char nm_sfx[11][5]={"","m","dim","sus2","sus4","7","maj7","m7","m7b5","5","+"};
#pragma clang section text=".ovl.mst" rodata=".ovl.mst.ro"
#pragma clang attribute push (__attribute__((target("long-calls"))), apply_to=function)
#include "notenames.h"
#include "eufreeze.h"
#include "claim_ui.h"   /* exp52d */
#define SLOT_SET NFN(0x08173d7c,void(*)(void*,u32,int,u32))
#define SET_TEXT NFN(0x081727b6,void(*)(void*,u32,const char*))
static void box(int x,int top,int w,int h,u32 c){if(w>0&&h>0){int r[4]={x,480-top-h,w,h};FILL(r,c,SURF);}}
static u8 clear_ground;   /* exp47 (no black box behind the note name): +56 = 0 = no background */
static void textl(u8 *l,void *ctx,int x,int top,int w,int h,const char *s,u32 colour,u32 ground,u32 font,u32 align);
static void text(void *ctx,u32 i,int x,int top,int w,int h,const char *s,u32 colour,u32 ground,u32 font){textl(lab[i],ctx,x,top,w,h,s,colour,ground,font,2);}
static void textl(u8 *l,void *ctx,int x,int top,int w,int h,const char *s,u32 colour,u32 ground,u32 font,u32 align){if(!W(l,0)){L_CTOR(l);B(l,0x55)=0xff;}if(B(l,0x55)!=(u8)font)L_FONT(l,font);
 if(B(l,0x53)!=(u8)colour||B(l,0x54)!=(u8)ground||B(l,0x51)!=(u8)align||W(l,12)!=(u32)w)B(l,0x5c)=1;
 B(l,0x53)=(u8)colour;B(l,0x54)=(u8)ground;if(B(l,0x56)!=(u8)!clear_ground)B(l,0x5c)=1;B(l,0x56)=(u8)!clear_ground;B(l,0x51)=(u8)align;L_TEXT(l,s);
 int r[4]={x,480-top-h,w,h};W(l,4)=(u32)r[0];W(l,8)=(u32)r[1];W(l,12)=(u32)r[2];W(l,16)=(u32)r[3];L_PAINT(l,ctx,r);
}
static u32 seq_of(void *v){u32 s=W(v,0x11cd00);return s?s:W(MODEL,0x144);}
static u32 steps_of(u32 seq){u32 n=0;GETP(MODEL,&seq,0x62,&n);return n<1?16u:n>256?256:n;}
static u32 row_of(u32 seq){u32 r=99;GETP(MODEL,&seq,0x73,&r);return r;}
static int track_of(u32 owner){for(u32 t=0;t<8;t++){u32 h=0;if(TRACK(MODEL,t,&h)&&h==owner)return (int)t;}return -1;}
static int step_of(const u32 *e){int tm=(int)e[1];return tm<0?0:(tm+479)/960;}
/* the notes starting on step s: their pitches as a 128-bit set, how many, the first record (velocity), and the longest
   reach in steps */
typedef struct {u32 set[4],n,vel,len;} Cell;
static void cell_of(void *nl,u32 s,Cell *c){
 for(u32 k=0;k<4;k++)c->set[k]=0;c->n=0;c->vel=100;c->len=0;if(!nl)return;u32 cnt=W(nl,0x3000),e[6];if(cnt>511)return;
 for(u32 i=0;i<cnt;i++){if(!N_READ(nl,i,e)||B(e,0)!=1||(u32)step_of(e)!=s)continue;u32 p=e[4]&127u;c->set[p>>5]|=1u<<(p&31);
  if(!c->n){u32 v=e[4]>>16&127u;c->vel=v?v:100u;}c->n++;u32 l=(e[2]+959u)/960u;if(l>c->len)c->len=l;}
}
#define nn nm_nn
static u32 put(char *d,const char *s){u32 i=0;while(s[i]){d[i]=s[i];i++;}d[i]=0;return i;}
/* the chord name of a pitch set (any inversion / octave): root + quality; else the lowest note (+ how many more) */
static void name_of(const Cell *c,char *out){
 int lo=-1;for(u32 p=0;p<128&&lo<0;p++)if(c->set[p>>5]>>(p&31)&1u)lo=(int)p;if(lo<0){out[0]=0;return;}
 u32 pc=0;for(u32 p=0;p<128;p++)if(c->set[p>>5]>>(p&31)&1u)pc|=1u<<(p%12u);
 if(c->n>=2){const u16 *q=nm_q;const char (*sfx)[5]=nm_sfx;
  for(u32 k=0;k<11;k++)for(u32 r=0;r<12;r++){if(!(pc>>r&1u))continue;u32 rot=((pc>>r)|(pc<<(12u-r)))&0xfffu;if(rot!=q[k])continue;
   u32 i=put(out,nn[r]);put(out+i,sfx[k]);return;}}
 u32 i=put(out,nn[lo%12]);out[i++]=(char)('0'+(lo/12-1<0?0:lo/12-1));out[i]=0;
 if(c->n>1){out[i++]='+';out[i++]=(char)('0'+(c->n-1>9?9:c->n-1));out[i]=0;}
}
static u32 colour_of(u32 owner){int t=track_of(owner);return t<0?0xau:COLOUR((u32)t)&15u;}
static int play_step(u32 owner,u32 seq,u32 len){
 if(!pg_playing())return -1;int t=track_of(owner),r=-1,q=-1;if(t<0)return -1;int p=POS(MODEL,(u32)t,&r,&q);
 return p>=0&&r==(int)row_of(seq)?p%(int)len:-1;}
/* exp52: the freeze prompt's drawing (clip_claim.c claim_draw, the look of the Stepper / Drummer prompts) */
static void ask_text(void *ctx,u32 i,int x,int top,int w,int h,const char *t,u32 c,u32 al){textl(lab[i],ctx,x,top,w,h,t,c,BG,0,al);}
static void ask_button(int x,int top,int w,int h,u32 c){box(x,top,w,2,c);box(x,top+h-2,w,2,c);box(x,top,2,h,c);box(x+w-2,top,2,h,c);}
static void ask_clear(int top){box(0,top,1280,429-top,BG);}
__attribute__((used,noinline)) void mst_draw(void *g,void *ctx){
 void *v=(u8*)g-0x38;SURF=(void*)W(ctx,4);if(!SURF)return;u32 seq=seq_of(v),owner=W(v,0x11cd08),len=steps_of(seq),tc=colour_of(owner);
 void *nl=notes_of(seq);int ps=play_step(owner,seq,len);u32 pages=(len+31u)/32u;if(S.page>=pages)S.page=pages-1u;u32 page=ps>=0?(u32)ps/32u:S.page;if(page>=pages)page=pages-1u;   /* exp3v: a shorter clip pulls the remembered page back (taps use it) */
 box(0,64,1280,365,BG);
 if(stq[0]&&stq[1]==seq){static const ClaimGfx cg={ask_text,ask_button,ask_clear};claim_draw(ctx,CLAIM_STEPS,stq_text(),&cg);return;}   /* exp3m: the Stepper takeover prompt */
 if(S.ask){static const ClaimGfx cg={ask_text,ask_button,ask_clear};claim_draw(ctx,CLAIM_FREEZE,eu_cycle_label(W(v,0x11cd08),row_of(seq_of(v))),&cg);return;}   /* exp52: the Euclid freeze prompt */
 /* notes still sounding into a step (held chords): which steps of the page are covered */
 u32 cover=0,cnt=nl?W(nl,0x3000):0,e[6];if(cnt>511)cnt=0;
 /* exp52 (input lag): ONE pass over the notes fills the page's 32 cells (was one pass per cell) */
 static Cell cs[32];for(u32 i=0;i<32;i++){for(u32 k=0;k<4;k++)cs[i].set[k]=0;cs[i].n=0;cs[i].vel=100;cs[i].len=0;}
 for(u32 i=0;i<cnt;i++){if(!N_READ(nl,i,e)||B(e,0)!=1)continue;int s0=step_of(e),s1=(int)((e[1]+e[2]+479u)/960u);
  for(int s=s0+1;s<s1;s++){int k=s-(int)page*32;if(k>=0&&k<32)cover|=1u<<k;}
  int k=s0-(int)page*32;if(k>=0&&k<32){Cell *c=&cs[k];u32 p=e[4]&127u;c->set[p>>5]|=1u<<(p&31);
   if(!c->n){u32 v=e[4]>>16&127u;c->vel=v?v:100u;}c->n++;u32 l=(e[2]+959u)/960u;if(l>c->len)c->len=l;}}
 for(u32 i=0;i<32;i++){u32 s=page*32u+i;int x=6+(int)(i&7u)*159,top=74+(int)(i>>3)*89,bx=x+48,by=top+17;
  if(s>=len){continue;}   /* exp52: exactly N cells, no frame lines past the end */
  if((i&7u)==0||(i&7u)==4)box(x+2,top+8,1,71,0xf3u);
  char num[4];u32 sn=s+1u;num[0]=(char)('0'+sn/100u%10u);num[1]=(char)('0'+sn/10u%10u);num[2]=(char)('0'+sn%10u);num[3]=0;
  int held=S.held&&S.cell==s;text(ctx,i,x+12,top+8,34,16,sn<100?num+1:num,held?TEXT:MUTED,BG,3);
  Cell c=cs[i];
  /* exp46 (mockup OK): the one-shot step look. Outline in the track colour, fill from the bottom = velocity,
     name always white; selected / held = white 2 px outline; empty = faint outline */
  int chosen=held||(S.sel[s>>5]>>(s&31)&1u);u32 oc=chosen?TEXT:c.n?0xf0u|tc:FAINT;
  if(c.n){u32 fh=c.vel*50u/127u,fc=0xa0u|tc;if(fh<4)fh=4;box(bx+3,by+53-(int)fh,50,(int)fh,fc);char nm[12];name_of(&c,nm);
   clear_ground=1;text(ctx,32+i,bx,by+14,56,28,nm,TEXT,fh>=36?fc:BG,0u);clear_ground=0;}
  else if(cover>>i&1u)box(bx-46,by+26,103,4,0x80u|tc);   /* a held note continues through this step */
  box(bx,by,56,1,oc);box(bx,by+55,56,1,oc);box(bx,by,1,56,oc);box(bx+55,by,1,56,oc);
  if(chosen){box(bx+1,by+1,54,1,oc);box(bx+1,by+54,54,1,oc);box(bx+1,by+1,1,54,oc);box(bx+54,by+1,1,54,oc);}
  box(bx,by+60,56,1,FAINT);box(bx,by+64,56,1,FAINT);   /* the lock lanes, as on the one-shot page */
  if(ps>=0&&(u32)ps==s){box(bx-4,by-4,64,1,TEXT);box(bx-4,by+59,64,1,TEXT);box(bx-4,by-4,1,64,TEXT);box(bx+59,by-4,1,64,TEXT);}
 }
 if(pages>1){char t[8];u32 k=put(t,"");t[k++]=(char)('1'+page%9u);t[k++]='/';t[k++]=(char)('0'+pages%10u);t[k]=0;text(ctx,64,1180,66,90,16,t,MUTED,BG,3);}
}
/* write: tap = toggle a step, hold + pads = replace it. Notes as the piano roll draws a 1/16 note (960 ticks,
   velocity 0 = the renderer's 100), one native Undo snapshot per edit. */
static void edit(void *v,u32 s,int fill){
 u32 seq=seq_of(v);void *nl=notes_of(seq);u32 *t0=stp_scratch(0),*t1=stp_scratch(1);if(!nl||!t0||!t1)return;
 u32 cnt=W(nl,0x3000),e[6],del=0;if(cnt>511)return;N_EMPTY(t1);
 for(u32 i=0;i<cnt;i++){if(!N_READ(nl,i,e)||B(e,0)!=1||(u32)step_of(e)!=s)continue;N_ADD(t1,e);del++;}
 u32 add[16*6],na=0;
 if(fill)for(u32 p=0;p<128&&na<16;p++)if(S.arm[p>>5]>>(p&31)&1u){u32 *a=add+na*6;a[0]=1;a[1]=s*960u;a[2]=960;a[3]=0;a[4]=p;a[5]=0;na++;}
 if(!del&&!na)return;SNAPSHOT(MODEL,&seq);notes_commit(seq,nl,add,na,t0,t1,del,na);
}
static void select_step(void *v,u32 s){   /* s<256: just this step; 256: the Select-mode set S.sel */
 void *g=(u8*)v+0x38,*nl=notes_of(seq_of(v));SEL_CLEAR(g,0);if(nl){u32 cnt=W(nl,0x3000),e[6],last=0;if(cnt>511)cnt=0;
  for(u32 i=0;i<cnt;i++){if(!N_READ(nl,i,e)||B(e,0)!=1)continue;u32 k=(u32)step_of(e);if(s<256?k!=s:k>255||!(S.sel[k>>5]>>(k&31)&1u))continue;if(last)SEL_ADD(g,last,0);last=e[3];}
  if(last)SEL_ADD(g,last,1);}
 PIANO_HEADER(v);
}
static u32 hash(void *v){
 void *nl=notes_of(seq_of(v));u32 h=stq[0]*977u+S.ask*3u+S.page*7u+S.held*13u+S.cell*31u+S.sel[0]*5u+S.sel[1]*11u+S.sel[2]*17u+S.sel[3]*23u+(u32)play_step(W(v,0x11cd08),seq_of(v),steps_of(seq_of(v)))*977u+steps_of(seq_of(v))*101u+seq_of(v)*7919u;   /* exp52d: a new length / clip repaints */
 return h+(nl?claim_sum(nl):0u)+W(nl?nl:(void*)MODEL,nl?0x3000:0)*3u;}
__attribute__((used,noinline)) void mst_tick(void *g){
 void *v=(u8*)g-0x38;S.grid=(u32)g;
 if(!active(v)){if(S.view==(u32)v)B(g,0x4f0)=1;if(S.view==(u32)v)S.held=0;S.view=0;return;}
 if(S.view!=(u32)v){S.view=(u32)v;S.page=0;S.held=0;S.down=0;S.seen=0;}
 /* the armed note / chord: what the pads hold now (audio core); a new set replaces the armed one */
 u32 n[4],held=0,own=W(v,0x11cd08),pub=chord_keys_track();
 /* exp47 (hardware: pads did not arm a note): the pads publish under an object inside the track (Multisample, and the
    device's synth tracks), as the piano keyboard handles it (seqview.c kb_poll): accept a child or grandchild */
 if(pub&&own&&pub!=own){u32 ok=0;for(u32 i=0;i<255&&!ok;i++){u32 h=own,c=0;if(!MS_CHILD(MODEL,&h,i,&c)||!c)break;if(c==pub)ok=1;
   for(u32 j=0;j<32&&!ok;j++){u32 hc=c,gc=0;if(!MS_CHILD(MODEL,&hc,j,&gc)||!gc)break;if(gc==pub)ok=1;}}if(ok)own=pub;}
 if(chord_keys_snapshot(own,n,&held,0)&&held){u32 same=1;for(u32 k=0;k<4;k++)same&=n[k]==S.keys[k];
  if(!same){for(u32 k=0;k<4;k++){S.keys[k]=n[k];S.arm[k]=n[k];}S.armed=1;if(S.held){if(eu_live(W(v,0x11cd08),row_of(seq_of(v))))S.ask=1u+0xffffu;else edit(v,S.cell,1);}}}
 else for(u32 k=0;k<4;k++)S.keys[k]=0;
 if(!W(g,0x1254))for(u32 k=0;k<8;k++)S.sel[k]=0;   /* the native selection was cleared: no step stays marked */
 /* exp52: nothing selected = encoder 1 (Note) shows what the pads armed (the lowest note; C3 before any pad), not
    the native header's leftover value (the slot holds pitch - 1, as natively) */
 note_names();
 if(!W(g,0x1254)&&*(volatile u16*)((u8*)v+0x11bcc0)==0x183u){u32 cur=W(v,0x11bcd0),p=48;
  if(S.armed)for(u32 q=0;q<128;q++)if(S.arm[q>>5]>>(q&31)&1u){p=q;break;}
  if(cur+1u!=p){void *bar=(u8*)v+0x55f0;W(v,0x11bcd0)=p-1u;SET_TEXT(bar,0,0);SLOT_SET((u8*)bar+0x38,0x183,(int)p-1,1);}}
 /* exp52d ("act the same whether one-shot or melodic"): the grid reports only down / up, so the finger is followed
    in the raw touch report (drummer_view.c gesture: 30018DD8, count +0, x +4, y +6 from the bottom): a slide adds the
    armed note to every empty step it crosses; holding one step 300 ms selects it, and it STAYS selected after release */
 /* exp3m (hardware exp3l2: a lasso selection did not bring the note encoders, the Select taps did): with Select on, a
    slide marks the cell under the finger; the release selects every set step of the rectangle start..last cell through
    the same path as the Select taps (S.sel -> select_step 256: native selection + note header) */
 if(S.down&&piano_selecting(v)){const u8 *t=(const u8*)0x30018dd8u;if(*(const volatile u16*)t==1){int x=(int)*(const volatile u16*)(t+4),y=480-(int)(short)*(const volatile u16*)(t+6),c=(x-6)/159,r=(y-74)/89;
   if(c>=0&&c<=7&&r>=0&&r<=3&&y>=74){u32 s=S.page*32u+(u32)(r*8+c);if(s<steps_of(seq_of(v))&&s!=S.last){S.last=s;S.moved=1;}}}}
 if(S.down&&!S.held&&!piano_selecting(v)){const u8 *t=(const u8*)0x30018dd8u;u32 n=*(const volatile u16*)t;
  if(n==1){int x=(int)*(const volatile u16*)(t+4),y=480-(int)(short)*(const volatile u16*)(t+6),c=(x-6)/159,r=(y-74)/89;
   /* p171 s17 (exp3j: a slide left -> right over empty steps set nothing, top -> bottom did): a cell is 159 px wide
      but 89 px high, so a horizontal slide stayed longer in the first cell and became a 300 ms hold (select, painting
      stops). A finger that moved 24 px is a slide, not a hold, whatever cell it is in. */
   {int ddx=x-(int)S.dx,ddy=y-(int)S.dy;if(ddx*ddx+ddy*ddy>=24*24)S.moved=1;}
   if(c>=0&&c<=7&&r>=0&&r<=3&&y>=74){u32 s=S.page*32u+(u32)(r*8+c);if(s<steps_of(seq_of(v))&&s!=S.last){S.last=s;S.moved=1;
    if(S.paint==1){Cell k;cell_of(notes_of(seq_of(v)),s,&k);if(!k.n)edit(v,s,1);}
    /* exp3m (8 Dec): a slide that STARTED on a set step clears every set step it crosses (the start step too) */
    else if(S.paint==2){if(!S.made){edit(v,S.cell,0);S.made=1;}Cell k;cell_of(notes_of(seq_of(v)),s,&k);if(k.n)edit(v,s,0);}}}}
  if(!S.moved&&NOW-S.t0>=HOLD_MS){S.held=1;S.mine=1;for(u32 k=0;k<8;k++)S.sel[k]=0;S.sel[S.cell>>5]|=1u<<(S.cell&31);select_step(v,S.cell);}}
 u32 h=hash(v);if(h!=S.seen){S.seen=h;B(g,0x4f0)=1;}
}
__attribute__((used,noinline)) int mst_touch(void *g,u32 up,u32 *pt){
 void *v=(u8*)g-0x38;if(!pt)return 1;u32 x=pt[0],y=480u-pt[1];
 if(stq[0]&&stq[1]==seq_of(v)){S.down=0;if(up){int a=claim_touch(CLAIM_STEPS,x,y);if(a>=0){stp_answer(a);B(g,0x4f0)=1;}}return 1;}   /* exp3m */
 if(S.ask){if(!up)return 1;int a=claim_touch(CLAIM_FREEZE,x,y);if(a<0)return 1;u32 p=S.ask-1u;S.ask=0;B(g,0x4f0)=1;   /* exp52 */
  if(a!=CLAIM_A_CANCEL){u32 seq=seq_of(v),own=W(v,0x11cd08),row=row_of(seq);eu_freeze_to(v,row,a==CLAIM_A_16?16u:a==CLAIM_A_32?32u:eu_cycle(own,row));   /* exp52d */
   if((p&0xffffu)<256u)edit(v,p&0xffffu,(int)(p>>16));}
  return 1;}
 if(!up){S.down=0;int c=((int)x-6)/159,r=((int)y-74)/89;u32 len=steps_of(seq_of(v)),s=S.page*32u+(u32)(r*8+c);
  int out=c<0||c>7||r<0||r>3||(int)y<74||s>=len;
  if(S.mine&&!piano_selecting(v)){S.mine=0;for(u32 k=0;k<8;k++)S.sel[k]=0;SEL_CLEAR(g,0);PIANO_HEADER(v);B(g,0x4f0)=1;   /* exp52d: a touch ends the held selection; on the selected step it only deselects */
   if(out)return 1;}   /* exp3o: no deselect-only stage - a tap on the selected step clears it like any tap */
  if(out)return 1;S.down=1;S.cell=s;S.last=s;S.t0=NOW;S.dx=x;S.dy=y;S.paint=0;S.made=0;S.moved=0;
  if(!piano_selecting(v)&&!eu_live(W(v,0x11cd08),row_of(seq_of(v)))){Cell k;cell_of(notes_of(seq_of(v)),s,&k);
   if(!k.n){if(!S.armed){for(u32 q=0;q<4;q++)S.arm[q]=0;S.arm[1]=1u<<16;}edit(v,s,1);S.paint=1;S.made=1;B(g,0x4f0)=1;}else S.paint=2;}   /* exp52d: an empty step is set on touch (as one-shot); a slide paints on. exp3m: a set step = a slide clears */
  return 1;}
 if(!S.down)return 1;S.down=0;
 if(S.held){S.held=0;B(g,0x4f0)=1;return 1;}   /* exp52d: release keeps the step selected */
 if(piano_selecting(v)&&S.moved){void *nl=notes_of(seq_of(v));u32 a=S.cell<S.last?S.cell:S.last,b=S.cell<S.last?S.last:S.cell,c0=a%32u&7u,c1=b%32u&7u,lo=c0<c1?c0:c1,hi=c0<c1?c1:c0;
  for(u32 k=a;k<=b;k++){u32 cc=k%32u&7u;if(cc<lo||cc>hi)continue;Cell q;cell_of(nl,k,&q);if(q.n)S.sel[k>>5]|=1u<<(k&31);}select_step(v,256);B(g,0x4f0)=1;return 1;}   /* exp3m: the lasso */
 if(S.moved||S.made)return 1;
 Cell c;cell_of(notes_of(seq_of(v)),S.cell,&c);
 if(piano_selecting(v)){if(c.n){S.sel[S.cell>>5]^=1u<<(S.cell&31);select_step(v,256);}B(g,0x4f0)=1;return 1;}   /* exp46: Select on = a tap (de)selects, never deletes */
 if(!S.armed){for(u32 k=0;k<4;k++)S.arm[k]=0;S.arm[1]=1u<<16;}   /* nothing played yet: C3 */
 if(eu_live(W(v,0x11cd08),row_of(seq_of(v)))){S.ask=1u+(S.cell|(u32)!c.n<<16);B(g,0x4f0)=1;return 1;}   /* exp52: Euclid plays this clip: ask first */
 edit(v,S.cell,!c.n);B(g,0x4f0)=1;return 1;
}

/* exp3m (8 Dec): Left / Right = the previous / next step with notes (it is selected as by a hold: the note header
   edits it, the page follows; the whole clip, wrapping), Up / Down = the previous / next 32 steps */
__attribute__((used,noinline)) int mst_hw_o(void *v,u32 code,u32 index){
 if((code!=0xaf&&code!=0xb0)||W((void*)0x24048d60u,8)||!active(v))return 0;
 if(code!=0xaf)return 1;
 u32 seq=seq_of(v),len=steps_of(seq),pages=(len+31u)/32u;void *g=(u8*)v+0x38;
 if(index==1||index==8){if(index==1&&S.page)S.page--;if(index==8&&S.page+1u<pages)S.page++;S.held=0;B(g,0x4f0)=1;return 1;}
 void *nl=notes_of(seq);u32 cnt=nl?W(nl,0x3000):0,e[6],has[8]={0,0,0,0,0,0,0,0};if(cnt>511)cnt=0;
 for(u32 i=0;i<cnt;i++)if(N_READ(nl,i,e)&&B(e,0)==1){u32 k=(u32)step_of(e);if(k<len)has[k>>5]|=1u<<(k&31);}
 int cur=S.mine?(int)S.cell:index==9?(int)(S.page*32u)-1:(int)(S.page*32u+32u);
 for(u32 k=1;k<=len;k++){int i=cur+(index==9?(int)k:-(int)k);i=((i%(int)len)+(int)len)%(int)len;
  if(has[(u32)i>>5]>>((u32)i&31)&1u){u32 s=(u32)i;S.mine=1;S.cell=s;for(u32 j=0;j<8;j++)S.sel[j]=0;S.sel[s>>5]|=1u<<(s&31);S.page=s/32u;select_step(v,s);break;}}
 B(g,0x4f0)=1;return 1;
}
/* exp3m: the 2:8 level of a melodic SEQ page (nav2.c, a pad = step s): an empty step gets the armed note (C3 before any),
   a set one is cleared - as a tap on the Steps cell; a clip Euclid plays is left alone */
__attribute__((used,noinline)) void mst_pad_o(void *v,u32 s){
 u32 seq=seq_of(v);if(s>=steps_of(seq)||eu_live(W(v,0x11cd08),row_of(seq)))return;
 Cell c;cell_of(notes_of(seq),s,&c);if(!S.armed){for(u32 k=0;k<4;k++)S.arm[k]=0;S.arm[1]=1u<<16;}
 edit(v,s,!c.n);B((u8*)v+0x38,0x4f0)=1;
}
#pragma clang attribute pop
#pragma clang section text="" rodata=""

/* resident dispatch (seqview.c ui30): 14 grid tick, 27 / 28 grid touch down / up, 29 grid paint */
int mst_ui(u32 op,u32 a,u32 b){
 void *v=(u8*)a-0x38;
 {int cv_ui(u32,u32,u32);int r=cv_ui(op,a,b);if(r)return r==2?0:r;}   /* exp44: the Chord view look (chordview.c) first */
 if(op>=27&&op<=29&&B(MODEL,0x12c)==0x17&&W(v,0)==PIANO_VT&&B(v,0x125dac)==1){int seq_grid_o(u32,u8*,u32);if(ovl_use(OVL_EUC)){int r=seq_grid_o(op,(u8*)a,b);if(r)return 1;}}   /* exp52: Euclid freeze prompt in the Seq view (seqview.c) */
 if(op==14&&stq[0]==1u&&W(v,0)==PIANO_VT){stq[0]=2;B((u8*)a,0x4f0)=1;}   /* exp3m: a new takeover prompt repaints the grid */
 if(op==14){if(!active(v)&&!S.view)return 0;if(ovl_use(OVL_MST))mst_tick((void*)a);return 0;}
 if(!active(v)||!ovl_use(OVL_MST))return 0;   /* a = a grid: never 0 */
 if(op==29){if(!b||!W((void*)b,4))return 0;mst_draw((void*)a,(void*)b);return 1;}
 if(op==27||op==28)return mst_touch((void*)a,op==28,(u32*)b);
 return 0;
}
/* drummer_view.c op 4: Left / Right page through the clip by 16 steps (both together stay the native pad-mode toggle) */
int mst_hw(u32 a){
 u32 code=a&0xffffu,index=a>>16;void *v=(void*)S.view;
 if(!v||(index!=0&&index!=9&&index!=1&&index!=8)||!ovl_use(OVL_MST))return 0;return mst_hw_o(v,code,index);
}
void mst_pad(u32 s){void *v=piano_current_view();if(v&&W(v,0)==PIANO_VT&&ovl_use(OVL_MST))mst_pad_o(v,s);}   /* exp3m: nav2.c n2_do */

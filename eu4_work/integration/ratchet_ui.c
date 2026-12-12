/* R6.14 ratchet UI (M4), shared helpers. Maintainer spec (8 Nov 2026):
 * - With a step held/inspected in the one-shot Steps view (SEQ page 27), or a
 *   note selected in the melodic piano page (Seq view = Sequence tab 1, or the
 *   Event tab 0), Right switches encoders 5..8 to Count / Shape / Depth / Prob
 *   and Left switches back. Otherwise the arrows keep their behaviour. The page
 *   is remembered until changed (per context state).
 * - Edits apply to every held/selected note through the immutable EU7 record
 *   (preflight, one native Undo snapshot, commit). Count 1 = off and forgets
 *   Shape/Depth/Prob (no ratchet word).
 * - Notes/steps that carry a ratchet get small ticks; pads keep track colour.
 * - The track's Step Len (Seq view) and the Perform Ratchet amount are
 *   published into the RtBlock config (ratchet_shared.h) for the M7 player.
 * All code in the bank-1 M4 sections (needs BENTO_M4_MPU_WIDE=1). */
#include "fx_shared.h"
#include "step_lock_shared.h"
#include "ratchet_shared.h"
#include "ratchet_ui.h"
#define RTUI __attribute__((section(".text.bank1c")))
#define RTUI2 __attribute__((section(".text.bank1d")))
#define RTUI3 __attribute__((section(".text.bank1e")))
u32 locks_ratchet_pack(u32,u32,u32,u32);u32 locks_ratchet_word(u32,u32);u32 locks_ratchet_get(u32);
static const char t_ratchet[]="Ratchet",t_event[]="Event",t_prob[]="Ratchet Prob";
/* exp30 (26 Nov): Shape includes Depth - one encoder 0..8: Flat, Fade 25/50/75/100, Swell 25/50/75/100 (the cell
   shows the picture, not a name). Event (A1): the step number 1..256. */
RTUI u32 rt_ui_key(u32 f){return f==0?RT_KEY_COUNT:f==1?RT_KEY_SHAPE:f==2?RT_KEY_DEPTH:RT_KEY_PROB;}
RTUI u32 rt_ui_field(u32 key){return key==RT_KEY_COUNT?0:key==RT_KEY_SHAPE?1:key==RT_KEY_DEPTH?2:key==RT_KEY_PROB?3:4;}
RTUI const char *rt_ui_title(u32 f){return f==2?t_event:f==3?t_prob:t_ratchet;}
/* Four descriptors (keys found empty after native registry construction and
 * unused in the repo). Never take one someone else owns. Prob reuses the
 * lock-condition labels (081B6000: 1..99 %, Always at 99, A:B after).
 * exp30: A0 = Shape with Depth (0..8), A1 (was Depth) = the Event encoder (step 1..256). */
RTUI int rt_ui_registry(void){
 u32 r=W((void*)0x30031484u,0);if(!r)return 0;
 for(u32 f=0;f<4;f++){void *d=(void*)(r+rt_ui_key(f)*32);if(H(d,0)&&W(d,4)!=(u32)rt_ui_title(f))return 0;}
 for(u32 f=0;f<4;f++){void *d=(void*)(r+rt_ui_key(f)*32);for(u32 j=0;j<8;j++)W(d,j*4)=0;H(d,0)=(unsigned short)rt_ui_key(f);W(d,4)=(u32)rt_ui_title(f);
  if(f==3){B(d,2)=7;W(d,8)=0x081b6000u;W(d,12)=COND_OFFERED;} /* R6.17; exp5 picker order */
  else{B(d,2)=2;W(d,16)=f==1?0:1;W(d,20)=f==2?256:8;} /* whole numbers, one step per detent (perf_ui.c encoder_fx_delta) */
 }
 return 1;
}
/* Encoder value of field f for a note's lock word (no ratchet: Count 1). f 1: Shape with Depth, nearest of the nine. */
RTUI int rt_ui_value(u32 word,u32 f){
 u32 r=locks_ratchet_get(word);if(!r)return f==0?1:f==3?99:0;
 if(f==0)return (int)(r&7u)+1;
 if(f==1){u32 sh=(r>>3)&3u,dp=(r>>8)&127u,q=(dp+12u)/25u;if(!sh||sh>2)return 0;q=q<1?1:q>4?4:q;return (int)((sh-1u)*4u+q);}
 return (int)cond_pos((r>>16)&255u);
}
/* The note's lock word with field f set from encoder value v; ~0 = no record
 * memory. Count 1 removes the ratchet (and its Shape/Prob); other fields
 * do nothing while Count is 1. exp30: a turned Shape snaps an old depth (e.g. 60 %) to 25/50/75/100. */
RTUI u32 rt_ui_word(u32 word,u32 f,int v){
 u32 r=locks_ratchet_get(word),n=r?(r&7u)+1:1,sh=r?(r>>3)&3u:0,dp=r?(r>>8)&127u:0,pr=r?(r>>16)&255u:0;
 if(f==0){n=v<1?1:v>8?8:(u32)v;}
 else{if(n<2)return word;
  if(f==1){u32 i=v<0?0:v>8?8:(u32)v;sh=i?(i-1u)/4u+1u:0;dp=i?((i-1u)%4u+1u)*25u:0;}
  else pr=cond_code(v);}
 u32 nr=locks_ratchet_pack(n,sh,dp,pr);if(nr==0xffffffffu)return 0xffffffffu;
 return nr==r?word:locks_ratchet_word(word,nr);
}
/* RtBlock config slot of a track (M4 owns these lines). */
static RtBlock *rt_block(void){u32 q=*RT_EC_POINTER;return q>=0xc0000000u&&q<0xc8000000u&&!(q&31)&&W((void*)q,0)==RT_BLOCK_MAGIC?(RtBlock*)q:0;}
RTUI2 void rt_ui_publish(u32 owner,int step,int amount){
 RtBlock *b=rt_block();if(!b||!owner)return;int at=-1;
 for(u32 i=0;i<RT_TRACKS;i++)if(b->cfg.owner[i]==owner){at=(int)i;break;}
 if(at<0){if(amount<0?step<=0:amount==100&&step<=0)return; /* defaults need no slot */
  for(u32 i=0;i<RT_TRACKS;i++)if(!b->cfg.owner[i]||(b->cfg.amount[i]==100&&!b->cfg.step[i])){at=(int)i;break;}
  if(at<0)return;b->cfg.amount[at]=100;b->cfg.step[at]=0;__asm__ volatile("dmb" ::: "memory");b->cfg.owner[at]=owner;}
 if(amount>=0)b->cfg.amount[at]=(u8)(amount>100?100:amount);
 if(step>0)b->cfg.step[at]=(unsigned short)(step>65535?65535:step);
}
/* Native step grid scale (float table 080BDBEC) x 960 ticks, without the FPU. */
RTUI2 u32 rt_ui_grid_ticks(u32 grid){
 if(grid>=15)return 0;u32 bits=W((void*)0x080bdbecu,grid*4),e=(bits>>23)&255u;if(!e||e==255||(bits>>31))return 0;
 unsigned long long m=(unsigned long long)((bits&0x7fffffu)|0x800000u)*960u;int s=(int)e-127-23;
 u32 t=s>=0?(u32)(m<<s):(u32)((m+(1ull<<(-s-1)))>>(-s));return t<=30720?t:0;
}
/* Piano-roll ticks: count-1 thin dividers across each note that carries a
 * ratchet, drawn after the native grid paint (full and partial passes). */
#define FILL(r,c,s) NFN(0x08166ef6,void(*)(const int*,u32,u32))(r,c,s)
RTUI3 void rt_note_ticks(void *grid,void *ctx){
 u8 *g=(u8*)grid,*v=g-0x38;if(!ctx||(!B(ctx,0)&&!B(ctx,1))||W(v,0)!=0x0819e7b0u||B(g,0x30))return;
 u32 surface=W(ctx,4),seq=W(v,0x11cd00);void *node=0;
 if(!seq||!W(MODEL,0)||!NFN(0x0812dfe8,int(*)(void*,u32,void*))((void*)W(MODEL,0),seq,&node)||!node)return;
 void *c=(u8*)node+12;u32 n=W(c,0x3000);if(n>511)return;u32 e[6];
 for(u32 i=0;i<n;i++){
  if(!NFN(0x0810d2c0,int(*)(void*,u32,void*))(c,i,e))break;if(B(e,0)!=1)continue;
  u32 r=locks_ratchet_get(e[5]);if(!r)continue;u32 k=(r&7u)+1;
  u32 row=B(g,0xa10)?NFN(0x081751ec,u32(*)(void*,u32))(g,H(e,2)):H(e,16);
  int rc[4];NFN(0x0817566a,void(*)(int*,void*,u32,u32,u32))(rc,g,e[1],e[2],row);if(rc[2]<4||rc[3]<4)continue;
  for(u32 j=1;j<k;j++){int t[4]={rc[0]+(int)((u32)rc[2]*j/k),rc[1]+1,1,rc[3]-2};FILL(t,0xf1u,surface);}
 }
}

/* exp30 (26 Nov) held step / selected note marks (dots: tap switches function; ring: tap maps) and the ratchet
 * picture: drawn by the SD-card extension (tools/ext/port/seqview.c, hook 7 ops 6/7) after the native children. */
#if BENTO_FW>=168
int ext_ui(u32,u32,u32,u32,u32);
void hs_marks(void *slot,void *paint,u32 n,u32 active){ext_ui(6,(u32)slot,(u32)paint,n,active);}
void hs_ratchet(void *slot,void *paint,u32 word,u32 vel){ext_ui(7,(u32)slot,(u32)paint,word,vel);}
#else
void hs_marks(void *slot,void *paint,u32 n,u32 active){(void)slot;(void)paint;(void)n;(void)active;}
void hs_ratchet(void *slot,void *paint,u32 word,u32 vel){(void)slot;(void)paint;(void)word;(void)vel;}
#endif
/* The Ratchet cell's text: "--" without a ratchet; with one, the picture's room (" ") when the extension draws it, else "3x". */
const char *rt_ui_text(u32 word){
 static const char *const n[7]={"2x","3x","4x","5x","6x","7x","8x"};u32 r=locks_ratchet_get(word);if(!r)return "--";
#if BENTO_FW>=168
 extern void *ext_hook(u32);if(ext_hook(7))return " ";
#endif
 u32 c=r&7u;return c>=1&&c<=7?n[c-1]:"--";
}

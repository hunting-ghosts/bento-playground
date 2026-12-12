/* exp37: clip takeover prompt and "edited outside" checksum, shared by generating views (clip_claim.c). GPL-3.0-or-later. */
#pragma once
#include "ext_api.h"
enum {CLAIM_GO=0,CLAIM_TAKE=1,CLAIM_REWRITE=2,CLAIM_FREEZE=3,CLAIM_STEPS=4};   /* exp3m: 4 = a Stepper clip edited in Steps / Seq: 16 / 32 / <N> steps / Cancel (berlin_view.c stq) */   /* exp52: 3 = "Euclid plays this clip" Freeze / Cancel (answer CLAIM_A_REWRITE = Freeze) */
enum {CLAIM_A_CANCEL=0,CLAIM_A_OVERWRITE=1,CLAIM_A_NEW=2,CLAIM_A_REWRITE=3,CLAIM_A_16=4,CLAIM_A_32=5};   /* exp52d: Freeze answers: REWRITE = the full cycle (label in view), 16 / 32 steps */
#define CLAIM_TOP 133
#define CLAIM_BTN_TOP 250
#define CLAIM_BTN_H 56
#define CLAIM_WHITE 0xf2u
#define CLAIM_GREY 0xb6u
/* the caller's drawing: text(ctx, label slot 0..3, x, top, w, h, text, colour, align 0 left / 2 centre), a rounded
   button outline, and clear(top) = the ground from `top` down to the footer */
typedef struct {void (*text)(void*,u32,int,int,int,int,const char*,u32,u32);void (*button)(int,int,int,int,u32);void (*clear)(int);} ClaimGfx;
u32 claim_sum(void *notes);
int claim_check(u32 count,u32 mine,u32 sum,u32 now);
extern u32 stq[4];const char *stq_text(void);void stp_answer(int);   /* exp3m (berlin_view.c) */


/* exp38 navigation hints (variant A): a small filled triangle (dir 0 up, 1 down, 2 left, 3 right; 13 x 7 px, 7 x 13
   left / right) and the Up/Down pair at the right edge between two header rows (the arrow to the active row white).
   exp39: a macro, so each overlay that draws them has its own copy (resident code must not call into the slot). */
#define NAV_HINTS(box) \
static void nav_tri(int x,int top,int dir,unsigned col){ \
 for(int i=0;i<7;i++){ \
  if(dir==0)box(x+6-i,top+i,2*i+1,1,col);else if(dir==1)box(x+6-i,top+6-i,2*i+1,1,col); \
  else if(dir==2)box(x+i,top+6-i,1,2*i+1,col);else box(x+6-i,top+6-i,1,2*i+1,col);} \
}
/* exp42: no Up/Down pair any more (Left/Right hint only) */
u32 notes_commit(u32 seq,void *nl,u32 *add,u32 na,void *tmp,void *tmp2,u32 del,u32 fresh);   /* exp41: the shared write step */

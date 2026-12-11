/* exp52d: the prompt's drawing and touch (moved out of the resident clip_claim.c: the four-button Freeze prompt did not
   fit there). Static: each overlay that shows the prompt includes this inside its overlay section (text and rodata),
   so the look stays one definition. */
#pragma once
#include "clip_claim.h"
/* exp52d: 2, 3 or 4 buttons of 220 px, 60 px apart, centred (2: 390 / 670, 3: 250 / 530 / 810, 4: 110 ... 950) */
static u32 claim_n(int kind){return kind==CLAIM_TAKE?3u:kind==CLAIM_FREEZE?4u:kind==CLAIM_STEPS?(stq[2]?4u:3u):2u;}
static void claim_draw(void *ctx,int kind,const char *view,const ClaimGfx *g){
 static char t[64];g->clear(CLAIM_TOP);u32 c=claim_n(kind),k=0;const char *n[4];
 if(kind==CLAIM_TAKE){n[0]="Overwrite";n[1]="New clip";for(const char *p="This clip already has notes.";*p;)t[k++]=*p++;}
 else if(kind==CLAIM_FREEZE){n[0]=view;n[1]="16 steps";n[2]="32 steps";for(const char *p="Freeze Euclid into notes?";*p;)t[k++]=*p++;}
 else if(kind==CLAIM_STEPS){n[0]="16 steps";n[1]="32 steps";n[2]=view;for(const char *p="Edited outside the Stepper.";*p;)t[k++]=*p++;}   /* exp3m; exp3n: a label holds 31 characters (hardware exp3m: "... Stepper. Cli") - the question is a second line */
 else{n[0]="Rewrite";for(const char *p=view;*p&&k<40;)t[k++]=*p++;for(const char *p=" will rewrite this clip.";*p&&k<63;)t[k++]=*p++;}
 t[k]=0;n[c-1]="Cancel";
 if(kind==CLAIM_STEPS){g->text(ctx,0,0,160,1280,26,t,CLAIM_WHITE,2);g->text(ctx,c+1u,0,194,1280,26,"New clip length?",CLAIM_WHITE,2);}
 else g->text(ctx,0,0,180,1280,26,t,CLAIM_WHITE,2);
 int x0=640-(int)(c*280u-60u)/2;
 for(u32 i=0;i<c;i++){int last=i==c-1;(void)last;g->button(x0+280*(int)i,CLAIM_BTN_TOP,220,CLAIM_BTN_H,CLAIM_WHITE);g->text(ctx,1+i,x0+280*(int)i,CLAIM_BTN_TOP+15,220,26,n[i],CLAIM_WHITE,2);}   /* exp3n: Cancel as legible as the others (was grey) */
}
static int claim_touch(int kind,u32 x,u32 y){
 if(y<CLAIM_BTN_TOP||y>=CLAIM_BTN_TOP+CLAIM_BTN_H)return -1;u32 c=claim_n(kind);int x0=640-(int)(c*280u-60u)/2;
 for(u32 i=0;i<c;i++)if((int)x>=x0+280*(int)i&&(int)x<x0+280*(int)i+220)return i==c-1?CLAIM_A_CANCEL:kind==CLAIM_TAKE?(int)i+1:kind==CLAIM_STEPS?(i==0?CLAIM_A_16:i==1?CLAIM_A_32:CLAIM_A_REWRITE):(int)i+3;
 return -1;
}

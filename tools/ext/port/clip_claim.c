/* exp37 (30 Nov 2026): "a view that writes a clip takes it over only when touched" - shared by the Drummer
 * (drummer_view.c) and, after exp37 merges, the Stepper view on feature/berlin. GPL-3.0-or-later.
 *
 * A generating view keeps, per clip, whether the clip is its own (`mine`) and a checksum of the clip's notes taken right
 * after its last complete write (`sum`). Opening the view writes nothing. The first parameter change asks claim_check():
 *   CLAIM_GO       empty clip, or the view's own clip unchanged since its last write: write at once;
 *   CLAIM_TAKE     the clip has notes that are not the view's: prompt "This clip already has notes."
 *                  Overwrite / New clip / Cancel;
 *   CLAIM_REWRITE  the view's own clip, edited outside since its last write: prompt "<View> will rewrite this clip."
 *                  Rewrite / Cancel.
 * claim_draw() draws the prompt over the area below the encoder rows, claim_touch() maps a tap to an answer.
 * The checksum covers which (pad / pitch, step) cells hold notes (see claim_sum), order-independent, so an unchanged clip
 * gives the same sum after a save / load and after the native views' own tidying.
 *
 * API (all pure except draw):
 *   u32  claim_sum(void *notes)                      notes = native note container (node + 12; count at +3000)
 *   int  claim_check(u32 count, u32 mine, u32 sum, u32 now)
 *   void claim_draw(void *ctx, int kind, const char *view, const ClaimGfx *g)
 *   int  claim_touch(int kind, u32 x, u32 y)         -1 none, else CLAIM_A_OVERWRITE / _NEW / _REWRITE / _CANCEL */
#include "clip_claim.h"
#define W(p,o) (*(volatile u32*)((u8*)(p)+(o)))
#define B(p,o) (*(volatile u8*)((u8*)(p)+(o)))
#define N_READ NFN(0x0810d590,int(*)(void*,u32,void*))
/* exp37: which (pad / pitch, step) cells hold a note - not the exact notes: leaving the piano Seq view for the step view
   makes the native view drop a pad's second note inside one step (emulator, exp36 too: 136 -> 124 notes), which is no edit
   of the maintainer's. Cells go into a 8192-bit set (hashed), the sum is a hash of the set. */
static u32 cells[256];
u32 claim_sum(void *notes){
 if(!notes)return 0;u32 n=W(notes,0x3000),e[6];if(n>511)return 0;for(u32 i=0;i<256;i++)cells[i]=0;
 for(u32 i=0;i<n;i++){if(!N_READ(notes,i,e))continue;int tm=(int)e[1];u32 st=tm<-479?0u:(u32)(tm+479)/960u;
  u32 k=(((e[0]&0xffff00ffu)^st<<20^st^e[4]*0x85ebca6bu^e[2]*0xc2b2ae35u)*2654435761u)>>19;   /* exp45: + pitch / velocity (+10) and length (+8): a pitch edit in the piano roll stops a drifting Stepper clip too */   /* top 13 bits: every input bit counts */cells[k>>5]|=1u<<(k&31u);}
 u32 h=2166136261u;for(u32 i=0;i<256;i++)h=(h^cells[i])*16777619u;return h?h:1u;
}
int claim_check(u32 count,u32 mine,u32 sum,u32 now){
 if(!count)return CLAIM_GO;
 if(!mine)return CLAIM_TAKE;
 return now==sum?CLAIM_GO:CLAIM_REWRITE;
}
/* exp41 ("the stepper notes don't even reach the clip. Since we managed to do this with the drummer..."): the
   write step of both generating views, the Drummer's hardware-proven order (exp33): new notes first (ids from the
   native allocator 0812EF64, which also inserts them into the model), one native bulk add 08137ADC (one M4 -> M7 note
   record each), then the old notes in one native bulk delete 081386B0 - except when both do not fit in the container
   (late: the old ones go first). The Undo gate word keeps the bulk calls from taking their own Undo snapshots (the
   views take one per rewrite). Then the model's changed flag and the native refresh record C7 (as the piano roll after
   a drawn note: its refresh also posts the M7 record type 5). tmp / tmp2 = native note containers (0x3004 bytes);
   tmp2 holds the old notes to remove. Returns the notes put. Melodic notes are the piano roll's own records:
   {1 | prob << 8, time, length, id, pitch | velocity << 16 (0 = 100), lock word}; drum notes carry the pad at +2. */
#define CM ((void*)0x30025300u)
u32 notes_commit(u32 seq,void *nl,u32 *add,u32 na,void *tmp,void *tmp2,u32 del,u32 fresh){
 void *root=(void*)*(volatile u32*)CM;u32 count=*(volatile u32*)((u8*)nl+0x3000);int late=count+fresh>510u;
 volatile u32 *gate=(volatile u32*)0x3800fffcu;*gate=0x574d5244u;
 if(late&&del)NFN(0x081386b0,void(*)(void*,void*,void*))(CM,&seq,tmp2);
 NFN(0x0810d43c,void(*)(void*))(tmp);u32 put=0;
 for(u32 k=0;k<na;k++){u32 *a=add+k*6;if(!a[3]){if(*(volatile u32*)((u8*)nl+0x3000)>=510u)continue;a[3]=NFN(0x0812ef64,u32(*)(void*,u32,void*))(root,seq,a);}
  NFN(0x0810d446,void(*)(void*,void*))(tmp,a);put++;}
 if(put)NFN(0x08137adc,void(*)(void*,void*,void*))(CM,&seq,tmp);
 if(!late&&del)NFN(0x081386b0,void(*)(void*,void*,void*))(CM,&seq,tmp2);
 *gate=0;
 if(del||put){*(volatile u32*)((u8*)CM+0x3ff4)=1;u32 ev[5]={EV171(0xc7),seq,0,0,0};NFN(0x081753d2,void(*)(void*,void*))((u8*)CM+0x160,ev);}
 return put;
}

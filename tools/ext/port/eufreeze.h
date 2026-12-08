/* exp52 (4 Dec): "Freeze" a melodic Euclid clip. A melodic Euclid row is ordinary clip notes at its pitch plus a
   record in the shared EuBank (eu4_work/integration/live_shared.h: EuControl at 24041FC0 {magic "EUL2", pointer, bytes};
   EuBank header 32 B, records[128] of 160 B {serial, owner, row, reserved[5] (reserved[0] bit 0 = melodic), pads[16]
   {pattern, velocity}}; pattern bit 25 = enabled). While a row is enabled the audio core plays it on its own cycle and
   skips the clip's notes at its pitch (live_audio.cpp live_skip). Freezing clears bit 25 of every row with the record's
   seqlock (serial odd while writing, as live_edit): the clip then plays its notes like any clip; the rows' settings stay.
   Static: included by each overlay that needs it (no calls between overlays). */
#pragma once
static volatile u32 *eu_record(u32 owner,u32 row){
 volatile u32 *ec=(volatile u32*)0x24041fc0u;if(ec[0]!=0x324c5545u||!owner||row>=16)return 0;u32 b=ec[1];if(b<0x20000000u)return 0;
 u32 n=*(volatile u32*)(b+8);if(n>128)return 0;
 for(u32 i=0;i<n;i++){volatile u32 *r=(volatile u32*)(b+32u+i*160u);if(r[1]==owner&&r[2]==row)return (r[3]&1u)?r:0;}
 return 0;
}
static int eu_live(u32 owner,u32 row){volatile u32 *r=eu_record(owner,row);if(!r)return 0;for(u32 i=0;i<16;i++)if(r[8+2*i]>>25&1u)return 1;return 0;}
static void eu_freeze(u32 owner,u32 row){
 volatile u32 *r=eu_record(owner,row);if(!r)return;u32 serial=(r[0]+2u)&~1u;if(!serial)serial=2;r[0]=serial|1u;__asm__ volatile("dmb":::"memory");
 for(u32 i=0;i<16;i++)r[8+2*i]&=~(1u<<25);
 __asm__ volatile("dmb":::"memory");r[0]=serial;
}
/* exp52d (5 Dec): Euclid rows have their own lengths (up to 4 rows, 1..32 steps), so a clip of the old length would
   lose the drift. Freeze offers: the full cycle (the least common multiple of the playing rows' lengths, at most 256
   steps - the Bento's longest clip; longer cycles freeze their first 256 steps), 16 steps or 32 steps. The clip's Step
   Count is set first (model post D7, as the Seq Len encoder), then each playing row is written over the whole clip by
   the image's own Euclid writer eu_apply (euclidean.c: a melodic row's cycle repeats across the clip, s % length), then
   the rows stop (eu_freeze). Velocity modes (accents the audio core adds while Euclid plays) are not written: the frozen
   notes keep their row's base velocity. */
typedef struct {u32 seq,owner,pad,steps,hits,rotate,velocity,preview,scratch,valid,context[4],status;} EuFz;   /* euclidean.h Euclid */
int eu_apply(void*,void*);u32 *eu_shared_scratch(void);
static u32 eu_gcd(u32 a,u32 b){while(b){u32 t=a%b;a=b;b=t;}return a;}
static u32 eu_cycle(u32 owner,u32 row){   /* the playing rows' common cycle in steps (0 = no playing row), capped at 256 */
 volatile u32 *r=eu_record(owner,row);if(!r)return 0;u32 n=0;
 for(u32 i=0;i<4;i++){u32 p=r[8+2*i];if(!(p>>25&1u))continue;u32 L=(p&255u)+1u;n=n?n/eu_gcd(n,L)*L:L;if(n>256u){n=256;break;}}
 /* a clip holds at most 511 notes: a dense long cycle is cut to the longest multiple of 16 steps that fits (label "N of M") */
 for(;;){u32 notes=0;for(u32 i=0;i<4;i++){u32 p=r[8+2*i];if(!(p>>25&1u))continue;u32 L=(p&255u)+1u,h=(p>>8)&511u;for(u32 s=0;s<n;s++)notes+=((((s%L)+L-((p>>17)&255u)%L)%L)*h)%L<h;}
  if(notes<=500u||n<=16u)break;n=n>16u&&n%16u?n-n%16u:n-16u;}
 return n;
}
static u32 eu_cycle_full(u32 owner,u32 row){   /* the uncapped cycle (for the label "256 of 1680") */
 volatile u32 *r=eu_record(owner,row);if(!r)return 0;u32 n=0;
 for(u32 i=0;i<4;i++){u32 p=r[8+2*i];if(!(p>>25&1u))continue;u32 L=(p&255u)+1u;n=n?n/eu_gcd(n,L)*L:L;if(n>99999u)return 99999;}
 return n;
}
static void eu_freeze_to(void *v,u32 row,u32 steps){
 u32 seq=W(v,0x11cd00),owner=W(v,0x11cd08);
 volatile u32 *r=eu_record(owner,row);if(!r||!seq||steps<1||steps>256)return;
 {u32 e[5]={EV171(0xd7),seq,0x62,steps,0};NFN(0x08141ea4,void(*)(void*,void*))((void*)MODEL,e);}
 u32 grid=W(v,0x11cd14);
 for(u32 i=0;i<4;i++){u32 p=r[8+2*i],vel=r[9+2*i];if(!(p>>25&1u))continue;
  u32 gate=(vel>>24)&63u;if(!gate)gate=4;u32 pitch=(r[4+i/4]>>((i%4)*8))&127u,base=vel&127u;
  EuFz e={seq,owner,i,(p&255u)+1u,(p>>8)&511u,(p>>17)&255u,base?base:100u,0x10000u|(gate<<8)|pitch,*eu_shared_scratch(),1,{0,0,0,0},0};
  if(!W(v,0x11cd10)&&grid<15)e.preview|=(grid+1u)<<20;
  eu_apply(&e,(void*)MODEL);
 }
 eu_freeze(owner,row);
}
static const char *eu_cycle_label(u32 owner,u32 row){   /* "240 steps", or "256 of 1680" */
 static char t[16];u32 n=eu_cycle(owner,row),f=eu_cycle_full(owner,row),k=0;
 if(n>=100)t[k++]=(char)('0'+n/100);if(n>=10)t[k++]=(char)('0'+n/10%10);t[k++]=(char)('0'+n%10);
 if(f>n){const char *o=" of ";while(*o)t[k++]=*o++;u32 d=10000;while(d>f)d/=10;for(;d;d/=10)t[k++]=(char)('0'+f/d%10);}
 else{const char *o=" steps";while(*o)t[k++]=*o++;}t[k]=0;return t;
}

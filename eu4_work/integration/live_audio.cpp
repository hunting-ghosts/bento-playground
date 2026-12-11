/* EU2: native-clock drum generation. No allocation or UI calls on M7. */
#define _Static_assert static_assert
#include "live_shared.h"
#define LOCK_M7
#include "step_lock_shared.h"
#include "lock_api.h"
#include "velocity.h"
#include "ratchet_api.h" /* R6.16: generated after the ratchet player build */
#include "melodic_lock_api.h"
#include "arp_api.h"
#include "arp_shared.h"
static void invalidate(u32 a,u32 n){__asm__ volatile("dsb" ::: "memory");if(W((void*)0xe000ed14u,0)&(1u<<16))for(u32 end=a+n;a<end;a+=32)W((void*)0xe000ef5cu,0)=a;__asm__ volatile("dsb" ::: "memory");}
static EuBank *bank(){
 invalidate(EU_CONTROL_ADDR,32);if(EC->magic!=EU_MAGIC||EC->bytes!=sizeof(EuBank)||!eu_memory(EC->pointer,sizeof(EuBank)))return 0;
 EuBank *b=(EuBank*)EC->pointer;invalidate((u32)b,32);if(!b->serial||(b->serial&1)||b->count>EU_RECORDS)return 0;return b;
}
/* M7-owned display snapshot, in the existing runtime's reserved first 64 bytes.
   M4 only reads. Publish on grid boundaries or transport stop, never per sample. */
static void phase(EuRuntime *r,u32 step,u32 valid){
 if(!r || (r->reserved[1]==step&&r->reserved[2]==valid))return;
 u32 serial=(r->reserved[3]+2)&~1u;if(!serial)serial=2;
 r->reserved[3]=serial|1;__asm__ volatile("dmb" ::: "memory");
 r->reserved[1]=step;r->reserved[2]=valid;
 __asm__ volatile("dmb" ::: "memory");r->reserved[3]=serial;
 __asm__ volatile("dsb" ::: "memory");
 if(W((void*)0xe000ed14u,0)&(1u<<16))for(u32 a=(u32)r;a<(u32)r+64;a+=32)W((void*)0xe000ef68u,0)=a;
 __asm__ volatile("dsb" ::: "memory");
}
static int rowof(void *s){u32 p=W(s,0x86c0),start=(u32)s+0x240;if(p<start||p>=start+16*0x848||(p-start)%0x848)return -1;return (p-start)/0x848;}
static EuRuntime *runtime(EuBank *b,void *s,int create){
 /* M7 appends entries; individual runtime slots are never deleted. */
 for(u32 i=0;i<16;i++){EuRuntime *r=b->runtime+i;if(r->sequence==(u32)s)return r;
  if(!r->sequence){if(!create)return 0;for(u32 j=0;j<sizeof(*r)/4;j++)((u32*)r)[j]=0;r->sequence=(u32)s;return r;}
 }return 0;
}
static int snapshot(EuBank *b,void *s,u32 row,EuPad *out,u32 *mel,u8 *pitch){
 u32 serial=b->serial,epoch=b->epoch,count=b->count;EuRecord *found=0;
 for(u32 i=0;i<count;i++){EuRecord *r=b->records+i;invalidate((u32)r,32);if(r->owner==W(s,12)&&r->row==row){found=r;break;}}
 if(!found)return 0;invalidate((u32)found,sizeof(*found));u32 rs=found->serial;if(!rs||(rs&1))return 0;
 *mel=(u32)eu_record_melodic(found)|(found->reserved[0]&0xf00u);for(u32 i=0;i<16;i++){EuPad p=found->pads[i];if(!eu_pad_valid(p)){p.pattern=0;p.velocity=0;}out[i]=p;pitch[i]=(u8)eu_record_pitch(found,i);}
 __asm__ volatile("dmb" ::: "memory");invalidate((u32)found,32);invalidate((u32)b,32);
 return rs==found->serial&&serial==b->serial&&epoch==b->epoch;
}
extern "C" __attribute__((used,retain)) void live_restart(void *s){
 if((int)W(s,0x14)>=0)return;EuBank *b=bank();if(!b)return;EuRuntime *r=runtime(b,s,0);if(r){phase(r,0,0);r->ready=0;r->epoch=0;}
}
extern "C" __attribute__((used,retain)) int live_skip(void *s,u32 pad,u32 pitch){
 EuBank *b=bank();if(!b)return 0;EuRuntime *r=runtime(b,s,0);
 if(!r||!r->ready||r->epoch!=b->epoch||r->owner!=W(s,12)||(int)r->row!=rowof(s))return 0;
 if(r->melodic){for(u32 i=0;i<16;i++)if(eu_enabled(r->pads[i])&&eu_pad_valid(r->pads[i])&&r->pitch[i]==pitch)return 1;return 0;} /* P9: rows own their pitch's clip notes */
 if(pad>=16)return 0;return eu_scheduled(r->pads[pad])&&eu_pad_valid(r->pads[pad]);
}
/* Native active-note table (sequence+238 count; entry i at sequence+i*16): byte
   +38 active, H+3A pad, W+3C note, i64 +40 end time. The stock renderer sends
   the note-off when the end time passes, exactly as for its own notes. */
__attribute__((unused)) static void mel_play(void *s,u32 pitch,u32 vel,u32 frame,void *clock,void *router,u32 len_ticks,u32 period,u32 unit){
 u8 *base=(u8*)s;u32 count=W(s,0x238);if(count>32)return;int found=-1;
 for(u32 i=0;i<count;i++){u8 *e=base+i*16;if(e[0x38]&&W(e,0x3c)==pitch&&H(e,0x3a)==0){found=(int)i;break;}}
 if(found>=0)FN(0x0805fe00,void(*)(void*,u32,u32,u32,void*))(s,pitch,frame,0,router);
 FN(0x0805f8e0,void(*)(void*,u32,u32,u32,u32,void*))(s,pitch,vel,frame,0,router);
 i64 now=0;FN(0x080a21c0,void(*)(void*,void*,int))(&now,clock,(int)frame);
 i64 end=now+(i64)(((u64)period*(u64)(len_ticks?len_ticks:unit))/unit);
 if(found<0){if(count>=32)return;found=(int)count;W(s,0x238)=count+1;}
 u8 *e=base+(u32)found*16;W(e,0x3c)=pitch;H(e,0x3a)=0;e[0x38]=1;*(i64*)(e+0x40)=end;
}
extern "C" __attribute__((used,retain)) u32 locks_filter(void *s,u32 w,u32 loop){
 u32 c=lc_condition(w);if(!c)return lc_word(w);
 int pass=1;if(c<100)pass=(u32)FN(0x080a40b8,int(*)())()%100u<=c;
 else pass=(int)FN(RT_COND,u32(*)(void*,u32,u32))(s,c,loop); /* A:B and R6.17 1ST/!1ST/PRE/!PRE (ratchet player) */
 return pass?lc_word(w):0;
}
static u32 loop_of(void *s){for(u32 i=0;i<16;i++){void *c=(void*)(0x24048a60u+i*32);if(W(c,0)==(u32)s && W(c,4)==W(s,12)&&W(c,8)==W(s,0x86c0))return W(c,12);}return 0;}
extern "C" __attribute__((used,retain)) u32 locks_native_filter(void *s,u32 w){
 if(!lc_address(w))return w;
 return locks_filter(s,w,loop_of(s));
}
/* P168 exp5 (12 Nov: 1ST/!1ST/PRE/!PRE "especially on the note itself"). The note's own condition
   byte (T2): A:B (100..134) and 1ST..!PRE (135..138) are decided by the same M7 code as lock conditions
   and ratchet Prob (rt_cond: same counter, A:B rule and PRE state, so a note's A:B feeds a later PRE);
   0 skip, 1 play, 2 = not ours (native probability / Always). */
extern "C" __attribute__((used,retain)) u32 note_condition(void *s,u32 c){
 if(c<100||c>=RT_CONDITIONS)return 2;
 return FN(RT_COND,u32(*)(void*,u32,u32))(s,c,loop_of(s));
}
extern "C" __attribute__((used,retain,minsize)) void live_render( /* R6.16: minsize keeps audio.elf below 080E0000 */
 void *s,void *clock,u32 offset,u32 frames,void *router){
 EuBank *b=bank();if(!b)return;EuRuntime *r=runtime(b,s,0);if(r)r->ready=0;
 if(!B(s,0x20)||!clock||!router||frames>1024||offset>1024||offset+frames>1024){phase(r,0,0);return;}
 int row=rowof(s);if(row<0){phase(r,0,0);return;}EuPad pads[16];u32 mel=0;u8 pitch[16];if(!snapshot(b,s,(u32)row,pads,&mel,pitch))return;
 int any=0;for(u32 i=0;i<16;i++)if(eu_scheduled(pads[i]))any=1;if(!any){phase(r,0,0);return;}
 if(!r)r=runtime(b,s,1);if(!r)return;
 void *clip=(void*)W(s,0x86c0);u32 grid=W(clip,0);if(grid>=15&&B(clip,0x38))return;
 /* P17: melodic rows also step on absolute-tick clips (flag +38 clear: notes at
    960 per quarter, native period 0). Their step is the Step Len, and a note's
    step index is tick / step ticks. Drum rows keep the P13 rule. */
 /* P18: absolute-tick clips do not keep the grid in clip +0 (the native renderer
    reads it only with +38 set; P17 on hardware: nothing played). The UI publishes
    the Step Len with the melodic record (reserved[0] bits 8..11 = index + 1). */
 int step_mode=B(clip,0x38)!=0;u32 ugrid=(mel>>8)&15u;mel&=1u;
 float scale=step_mode?((const float*)0x080bdbecu)[grid]:mel&&ugrid?((const float*)0x080bdbecu)[ugrid-1]:1.0f;u32 period=(u32)(scale*960.0f+0.5f);if(!period||period>30720)return;
 u32 unit=step_mode||!mel?960u:period;
 i64 block_start=0;FN(0x080a21c0,void(*)(void*,void*,int))(&block_start,clock,(int)offset);
 i64 previous=(i64)((u64)r->spare[0]|((u64)r->spare[1]<<32));
 int rewind=r->spare[2]&&block_start<previous;
 r->spare[0]=(u32)block_start;r->spare[1]=(u32)((u64)block_start>>32);r->spare[2]=1;
 if(rewind||r->epoch!=b->epoch||r->owner!=W(s,12)||r->row!=(u32)row||r->reserved[0]!=period){
  r->origin=*(i64*)((u8*)clip+0x20);r->next=r->origin;r->step=0;
  i64 start=0;FN(0x080a21c0,void(*)(void*,void*,int))(&start,clock,(int)offset);
  if(start>r->origin){i64 steps=FN(0x080a34f4,i64(*)(i64,i64))(start-r->origin,(i64)period);r->step=(u32)steps;r->next=r->origin+steps*period;}
  r->row=(u32)row;r->owner=W(s,12);r->epoch=b->epoch;r->reserved[0]=period;
 }
 if(mel){
  phase(r,block_start>=r->origin?(u32)FN(0x080a34f4,i64(*)(i64,i64))(block_start-r->origin,(i64)period):0,block_start>=r->origin);
  return; /* Native notes own melodic playback; only publish the independent lane position. */
 }
 for(u32 i=0;i<16;i++){r->pads[i]=pads[i];r->pitch[i]=pitch[i];}r->melodic=mel;r->ready=1;
 /* Work is bounded even if a transport discontinuity is not signalled. */
 for(u32 work=0;work<32;work++){
  int frame=FN(0x080a2200,int(*)(void*,void*))(clock,&r->next);if(frame>=(int)(offset+frames))return;
  if(frame>=(int)offset){
   u32 mask=0,native=0,locks[16]={0},vel[16]={0},cond[16]={0},ranks[16]={0},totals[16]={0},bits[16][8],glen[16]={0};u8 positions[16];
   for(u32 pad=0;pad<16;pad++){
    EuPad p=pads[pad];if(!eu_pad_valid(p)||!eu_scheduled(p))continue;vel[pad]=eu_base(p);positions[pad]=r->step%eu_length(p);
    if(eu_native(p)){
     native|=1u<<pad;
     if(eu_mode(p)&&eu_depth(p))for(u32 j=0;j<8;j++)bits[pad][j]=0;
     continue;
    }
    u32 n=eu_length(p),k=eu_pulses(p),rot=eu_rotation(p);if((((positions[pad]+n-rot)%n)*k)%n<k)mask|=1u<<pad;
   }
   if(mask||native){
    u32 cursor[6],event[6];for(u32 j=0;j<6;j++)cursor[j]=W(clip,8+j*4);
    /* Native notes are authoritative for editable pads, including empty steps.
       Read once for all pads; never change the native scheduling cursor. */
    u32 seen=0;
    if(cursor[1]<=511)for(u32 j=0;j<cursor[1];j++){
     cursor[2]=j;if(!FN(0x08095da0,int(*)(void*,void*))(cursor,event))break;u32 pad=H(event,2);
     if(mel){pad=16;for(u32 q=0;q<16;q++)if(((mask|native)&(1u<<q))&&pitch[q]==H(event,16)){pad=q;break;}}
     if(B(event,0)!=1||pad>=16||!((mask|native)&(1u<<pad)))continue;
     int tick=(int)event[1],U=(int)unit,q=tick%U;if(q>U/2)q-=U;
     int at=(tick-q)/U;u32 n=eu_length(pads[pad]);
     if(eu_mode(pads[pad])&&eu_depth(pads[pad])&&(native&(1u<<pad)) && at>=0 && (u32)at<n){u32 bit=1u<<((u32)at%32);if(!(bits[pad][(u32)at/32]&bit)){bits[pad][(u32)at/32]|=bit;totals[pad]++;if((u32)at<positions[pad])ranks[pad]++;}}
     if(at!=(int)positions[pad])continue;
     if(native&(1u<<pad)){
      if(seen&(1u<<pad))continue;seen|=1u<<pad;mask|=1u<<pad;
      vel[pad]=H(event,18)?H(event,18):100;cond[pad]=B(event,1);locks[pad]=event[5];glen[pad]=event[2];
     }else if(event[5]&&!locks[pad])locks[pad]=event[5];
    }
    for(u32 pad=0;pad<16;pad++)if(mask&(1u<<pad)){
     u32 c=cond[pad];int play=1;
     if(c>=100&&c<RT_CONDITIONS)play=(int)FN(RT_COND,u32(*)(void*,u32,u32))(s,c,r->step/eu_length(pads[pad])); /* exp5: A:B and 1ST..!PRE, same M7 decision as everywhere (pad cycle = pass) */
     else if(c>0&&c<100)play=(u32)FN(0x080a40b8,int(*)())()%100u<=c;
     if(!play)continue;
     EuPad dyn=pads[pad];if(eu_mode(dyn)&&eu_depth(dyn)){
      u32 n=eu_length(dyn);if(!eu_native(dyn)){for(u32 at=0;at<n;at++)if(((((at+n-eu_rotation(dyn))%n)*eu_pulses(dyn))%n)<eu_pulses(dyn)){totals[pad]++;if(at<positions[pad])ranks[pad]++;}}
      u32 seed=vel_hash(W(s,12)^((mel?pitch[pad]:pad)*0x9e3779b9u)^((r->step/n)*0x85ebca6bu));vel[pad]=velocity_value(vel[pad],eu_mode(dyn),eu_depth(dyn),(r->step/n)*totals[pad]+ranks[pad],totals[pad],positions[pad],seed);
     }
     u32 token=locks[pad]; /* R6.16: the note's own lock word (ratchet record) */
     locks[pad]=locks_filter(s,locks[pad],r->step/eu_length(pads[pad]));
     if(mel){FN(LIVE_LOCK_PENDING,void(*)(u32))(locks[pad]);if(locks[pad])FN(LIVE_LOCK_ROUTE,void(*)(void*,void*,u32))(s,router,0);
      FN(MEL_PENDING,void(*)(void*,void*,u32,u32))(s,router,0,locks[pad]);mel_play(s,pitch[pad],vel[pad],(u32)frame,clock,router,glen[pad]?glen[pad]:(eu_gate(pads[pad])?eu_gate(pads[pad]):4u)*unit/4u,period,unit);FN(MEL_PENDING_CLEAR,void(*)())();}
     else{vel[pad]=FN(RT_LIVE,u32(*)(void*,u32,u32,u32,u32,void*,u32,u32))(s,token,pad,vel[pad],(u32)frame,clock,glen[pad],locks[pad]); /* R6.16: ratchets on live-scheduled pads */
     FN(LIVE_LOCK_PENDING,void(*)(u32))(locks[pad]);if(locks[pad])FN(LIVE_LOCK_ROUTE,void(*)(void*,void*,u32))(s,router,pad);
     FN(0x0805f8e0,void(*)(void*,u32,u32,u32,u32,void*))(s,0,vel[pad],(u32)frame,pad,router);}
     FN(LIVE_LOCK_PENDING,void(*)(u32))(0);
    }
   }
  }
  if(frame>=(int)offset)phase(r,r->step,1);
  r->next+=period;r->step++;
 }
 phase(r,0,0);r->ready=0;r->epoch=0; /* fail back to native events; never an unbounded catch-up burst */
}

extern "C" __attribute__((used,retain)) u32 eu_velocity_value(u32 base,u32 mode,u32 depth,u32 hit,u32 hits,u32 step,u32 seed){return velocity_value(base,mode,depth,hit,hits,step,seed);}
/* CH6 chord pad audition. Keyboard pads (pad mode 3 in the native pad module,
   0808_4760 press / 0808_3FE0 release) post one note record (type 2 on, 3 off;
   +0C pitch, +10 velocity) through router 0809ECA0. While the M4 chord mode is
   active the press posts every chord tone instead, and the release turns off
   exactly the tones that press started. slot 0 = track handle, 1 = layer handle. */
typedef void (*ChordPost)(void*,void*);
#define CHORD_POST ((ChordPost)(0x0809eca0u|1u))
__attribute__((minsize)) static int chord_mail(EuBank *b,u32 pc,u8 *count,signed char *off,u32 *vel){
 ChordMail *m=&b->chord_mail;invalidate((u32)m,sizeof(*m));u32 s=m->serial;
 if(!s||(s&1)||!m->active)return 0;u32 n=m->count[pc];if(!n||n>CA_VOICES)return 0;
 for(u32 i=0;i<n;i++)off[i]=m->off[pc][i];*vel=m->velocity;__asm__ volatile("dmb" ::: "memory");
 invalidate((u32)m,32);*count=(u8)n;return s==m->serial;
}
static void chord_send(void *router,const u32 *rec,u32 pitch,u32 vel=0){u32 r[6];for(u32 i=0;i<6;i++)r[i]=rec[i];r[3]=pitch;if(vel&&(r[0]&255)==2){u32 v=r[4]*vel/127u;r[4]=v?v:1;}CHORD_POST(router,r);}
static void chord_start(EuBank *b,void *router,u32 *rec,u32 pad,u32 slot){
 u32 root=rec[3];if(!b||root>127||slot>1){CHORD_POST(router,rec);return;}
 ChordOwn *o=&b->chord_own;u32 bit=1u<<(root&31),*held=&o->held[slot][root>>5];
 /* P21: every keyboard pad press publishes its pitch (Euclid row Note from a pad, owner). */
 if(!slot&&pad<16){ChordPub *pp=&b->chord_pub;pp->pitch[pad]=(u8)(0x80|root);pp->serial+=2;__asm__ volatile("dsb" ::: "memory");W((void*)0xe000ef68u,0)=(u32)pp;__asm__ volatile("dsb" ::: "memory");}
if(EC->reserved[2]==1u)return; /* R5: melodic Euclid pads only choose the pitch; perf_press refreshed this line */
 if(FN(ARP_PRESS,int(*)(void*,u32*,u32))(router,rec,slot))return; /* P28: the arp keeps held pads */
 if(!(*held&bit)){
  if(!slot){
   u8 n;signed char off[CA_VOICES];u32 vel=0;if(!chord_mail(b,root%12,&n,off,&vel)){CHORD_POST(router,rec);return;}o->vel[root]=(u8)vel;
   u32 k=0;for(u32 i=0;i<n;i++){int p=(int)root+off[i];if(p<0||p>127)continue;u32 dup=0;for(u32 j=0;j<k;j++)dup|=o->notes[root][j]==(u8)p;if(!dup)o->notes[root][k++]=(u8)p;}
   o->count[root]=(u8)k;
   ChordPub *pub=&b->chord_pub;if(pad<16)pub->pitch[pad]=(u8)(0x80|root);pub->held++;pub->serial+=2;__asm__ volatile("dsb" ::: "memory");W((void*)0xe000ef68u,0)=(u32)pub;__asm__ volatile("dsb" ::: "memory");
  }else if(!(o->held[0][root>>5]&bit)){CHORD_POST(router,rec);return;}
  *held|=bit;for(u32 i=0;i<o->count[root];i++){u32 p=o->notes[root][i];if(!o->refs[slot][p]++)chord_send(router,rec,p,o->vel[root]);}
  return;
 }
 for(u32 i=0;i<o->count[root];i++)chord_send(router,rec,o->notes[root][i],o->vel[root]); /* retrigger without a release: no new ownership */
}
static void chord_end(EuBank *b,void *router,u32 *rec,u32 slot){
 u32 root=rec[3];if(!b||root>127||slot>1){CHORD_POST(router,rec);return;}
 if(FN(ARP_RELEASE,int(*)(void*,u32*,u32))(router,rec,slot))return; /* P28 */
 ChordOwn *o=&b->chord_own;u32 bit=1u<<(root&31),*held=&o->held[slot][root>>5];
 if(!(*held&bit)){CHORD_POST(router,rec);return;}
 *held&=~bit;if(!slot){ChordPub *pub=&b->chord_pub;if(pub->held)pub->held--;pub->serial+=2;__asm__ volatile("dsb" ::: "memory");W((void*)0xe000ef68u,0)=(u32)pub;__asm__ volatile("dsb" ::: "memory");}
 for(u32 i=0;i<o->count[root];i++){u32 p=o->notes[root][i];if(o->refs[slot][p]&&!--o->refs[slot][p])chord_send(router,rec,p);}
}
__attribute__((minsize)) static void keys_publish(EuBank *b,u32 *rec,u32 slot,int down){
 if(slot||rec[3]>127||!b)return;
 ChordPub *p=&b->chord_pub;ChordOwn *o=&b->chord_own;ChordKeys *k=&o->keys;
 if(!down&&(p->spare[0]!=rec[2]||p->spare[1]!=b->epoch))return;
 u32 serial=(p->serial+2u)&~1u;if(!serial)serial=2;p->serial=serial|1u;
 __asm__ volatile("dsb" ::: "memory");
 if(W((void*)0xe000ed14u,0)&(1u<<16))W((void*)0xe000ef68u,0)=(u32)p;
 __asm__ volatile("dsb" ::: "memory");
 if(p->spare[0]!=rec[2]||p->spare[1]!=b->epoch)for(u32 i=0;i<4;i++)k->roots[i]=0;
 p->spare[0]=rec[2];p->spare[1]=b->epoch;
 u32 root=rec[3],bit=1u<<(root&31u);
 if(down)k->roots[root>>5]|=bit;else k->roots[root>>5]&=~bit;
 for(u32 i=0;i<4;i++)k->notes[i]=0;
 u32 a=b->reserved[3];ArpState *arp=eu_memory(a,sizeof(ArpBlock))?&((ArpBlock*)a)->state:0;
 for(u32 r=0;r<128;r++)if(k->roots[r>>5]&(1u<<(r&31u))){
  if(o->held[0][r>>5]&(1u<<(r&31u))){
   for(u32 j=0;j<o->count[r];j++){u32 n=o->notes[r][j];k->notes[n>>5]|=1u<<(n&31u);}
  }else{
   const ArpRoot *held=0;
   if(arp&&arp->track==rec[2])for(u32 j=0;j<arp->nroots&&j<16;j++)if(arp->roots[j].root==r&&arp->roots[j].down){held=&arp->roots[j];break;}
   if(held)for(u32 j=0;j<held->n&&j<CA_VOICES;j++){u32 n=held->tone[j];k->notes[n>>5]|=1u<<(n&31u);}
   else k->notes[r>>5]|=1u<<(r&31u);
  }
 }
 __asm__ volatile("dsb" ::: "memory");
 if(W((void*)0xe000ed14u,0)&(1u<<16))W((void*)0xe000ef68u,0)=(u32)k;
 __asm__ volatile("dsb" ::: "memory");p->serial=serial;
 __asm__ volatile("dsb" ::: "memory");
 if(W((void*)0xe000ed14u,0)&(1u<<16))W((void*)0xe000ef68u,0)=(u32)p;
 __asm__ volatile("dsb" ::: "memory");
}
extern "C" __attribute__((used,retain,minsize)) void chord_press(void *router,u32 *rec,u32 pad,u32 slot){
 EuBank *b=bank();chord_start(b,router,rec,pad,slot);keys_publish(b,rec,slot,1);
}
extern "C" __attribute__((used,retain,minsize)) void chord_release(void *router,u32 *rec,u32 slot){
 EuBank *b=bank();chord_end(b,router,rec,slot);keys_publish(b,rec,slot,0);
}
/* P1 fixed velocity. The native pad press 08084760 maps the record's pressure
   p (+0x10) to velocity min(p,0xD000)*127/0xD000. While the selected track's
   fixed velocity is on, the press uses the smallest pressure giving exactly
   that velocity; everything after (chords, notes, recording) stays native. */
extern "C" __attribute__((used,retain)) void perf_press(u32 *rec){
 invalidate(EU_CONTROL_ADDR,32);u32 v=EC->reserved[1];
 if(!rec||(v&0xffffff00u)!=PERF_FIXED_TAG||!rec[4])return;
 u32 vel=v&255u;if(vel<1||vel>127)return;rec[4]=(vel*0xd000u+126u)/127u;
}
/* perf1 profiler (17 Nov: where does 1010's engine spend the time?). Entered instead of the native graph
 * traversal 080654A0 (from the arp adapter, same r0/r1/lr). While the CPU Log is on (arp mail spare[2] = PROF_ON,
 * M4-written) it walks the same active-node list the native function walks (graph+0x1004, count graph+0x2004, same
 * order, same arguments, count re-read per node) and times every node's process call with the DWT cycle counter
 * (enabled by stock at boot), summed per node class (vtable). A dirty list (graph+0x2008) or no profiler block:
 * the native traversal, untouched. Nothing here changes what the engine computes. */
/* exp12 (17 Nov: "lets figure performance out"): the whole audio block, native 0808C840 (messages, the render
   with the graph, the output stage), timed by DWT CYCCNT around its one call (build_fx: 0808E15E). lr and the start
   time are kept in 240419E0.. (the end of the meta area, M7 only), so sp and r0-r3 reach the native untouched (stack
   arguments). Every 512 blocks: 240419C0+24 = max block cycles, +28 = average; that line is cleaned by audio_stats. */
/* exp12 space: chord pad events (not per sample) are built for size (minsize) */
#if BENTO_FW<168 /* exp36: neither is called since exp21 (no CPU Log code in the audio loop); their room holds the M7 extension loader (port/m7x_audio.cpp) */
extern "C" __attribute__((naked,used,retain)) void block_timer(void){
 __asm__ volatile(
  "ldr r12,=0x240419e0\n str lr,[r12]\n ldr lr,=0xe0001004\n ldr lr,[lr]\n str lr,[r12,#4]\n"
  "ldr r12,=0x0808c840\n orr r12,r12,#1\n blx r12\n"
  "ldr r12,=0x240419e0\n ldr r2,=0xe0001004\n ldr r2,[r2]\n ldr r3,[r12,#4]\n subs r2,r2,r3\n"
  "ldr r3,[r12,#8]\n adds r3,r3,r2\n str r3,[r12,#8]\n ldr r3,[r12,#12]\n cmp r2,r3\n it hi\n strhi r2,[r12,#12]\n"
  "ldr r3,[r12,#16]\n adds r3,#1\n str r3,[r12,#16]\n cmp r3,#512\n blo 1f\n"
  "ldr r2,=0x240419c0\n ldr r3,[r12,#12]\n str r3,[r2,#24]\n ldr r3,[r12,#8]\n lsrs r3,r3,#9\n str r3,[r2,#28]\n"
  "movs r3,#0\n str r3,[r12,#8]\n str r3,[r12,#12]\n str r3,[r12,#16]\n"
  "1: ldr lr,[r12]\n bx lr\n .ltorg\n");
}
extern "C" __attribute__((used,retain)) void prof_graph(u8 *g,void *ctx){
 typedef void (*Process)(void*,void*);
 EuBank *b=B(g,0x2008)?0:bank();ArpBlock *k=b?(ArpBlock*)b->reserved[3]:0;
 if(k){__asm__ volatile("dsb" ::: "memory");W((void*)0xe000ef5cu,0)=(u32)k;W((void*)0xe000ef5cu,0)=(u32)k+32;__asm__ volatile("dsb" ::: "memory");}
 if(!k||k->mail.spare[2]!=PROF_ON){if(k)k->prof.on=0;FN(0x080654a0,Process)(g,ctx);return;}
 ArpProf *p=&k->prof;u32 r=k->mail.spare[1];
 if(!p->on||p->reset_seen!=r){u32 *w=(u32*)p;for(u32 i=0;i<sizeof(*p)/4;i++)w[i]=0;p->reset_seen=r;p->on=1;}
 volatile u32 *cc=(volatile u32*)0xe0001004u;u32 t0=*cc;
 for(u32 i=0;i<W(g,0x2004);i++){
  void *node=(void*)W(g,0x1004+i*4);u32 vt=W(node,0),s=*cc;
  ((Process)(W(vt,8)|1u))(node,ctx);u32 d=*cc-s,slot=(vt>>5)&63u;
  if(p->vt[slot]!=vt){if(p->vt[slot])slot=0;else p->vt[slot]=vt;}
  p->cyc[slot]+=d;
 }
 u32 t=*cc-t0;p->graph+=t;if(t>p->max)p->max=t;
 if(!(++p->blocks&63u)){__asm__ volatile("dsb" ::: "memory");for(u32 a=(u32)p;a<(u32)(p+1);a+=32)W((void*)0xe000ef68u,0)=a;__asm__ volatile("dsb" ::: "memory");}
}
#endif

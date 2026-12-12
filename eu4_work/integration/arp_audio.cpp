/* P28 arpeggiator, audio core (M7). Maintainer decisions: docs/releases/p27/PLAN.md
 * (P28 section) and docs/releases/p28/DESIGN.md.
 *
 * Keyboard pad presses reach chord_press/chord_release (CH6 hooks on the pad
 * module's note posts 08084918/0808494E/0808414A/08084180). While the selected
 * track's arp is on, those presses are kept here instead of being posted, and
 * arp_block (once before native graph traversal) plays one note of the
 * held set per step through the same native post 0809ECA0 with the same record
 * layout the pad module uses: {type 2 on / 3 off, 0, target handle, pitch,
 * velocity, 0}.
 *
 * Timing: positions are native clock ticks (960 per quarter) in Q8 fixed
 * point. While transport runs, the pre-graph adapter reports the song position
 * (arp_clock) and steps fall on the rate grid; when nothing plays the arp runs
 * free from the first press at the project tempo (BPM from M4, 48 kHz).
 * No allocation, no UI calls, bounded work per block. */
#define _Static_assert static_assert
#include "arp_shared.h"
#include "own_api.h" /* 1.7.1 port: our own fixed entry points (m7core: link symbols) */
typedef void (*Post)(void*,void*);
#define POST ((Post)(0x0809eca0u|1u))
#define LDIV(a,b) FN(0x080a34f4,i64(*)(i64,i64))((a),(b)) /* native i64 division (live_audio uses it) */
static void invalidate(u32 a,u32 n){__asm__ volatile("dsb" ::: "memory");for(u32 end=a+n;a<end;a+=32) /* exp17: no D-cache-on test (maintenance is harmless with it off; cave space) */W((void*)0xe000ef5cu,0)=a;__asm__ volatile("dsb" ::: "memory");}
static EuBank *bank(){
 invalidate(EU_CONTROL_ADDR,32);if(EC->magic!=EU_MAGIC||EC->bytes!=sizeof(EuBank)||!eu_memory(EC->pointer,sizeof(EuBank)))return 0;
 EuBank *b=(EuBank*)EC->pointer;invalidate((u32)b,32);if(!b->serial||(b->serial&1))return 0;return b;
}
static ArpBlock *block(){
 EuBank *b=bank();if(!b)return 0;u32 p=b->reserved[3];if(!eu_memory(p,sizeof(ArpBlock)))return 0;
 ArpBlock *a=(ArpBlock*)p;invalidate(p,sizeof(ArpMail));
 u32 s=a->mail.serial;if(s&&s!=a->state.seen_serial&&!(s&1)&&a->mail.magic==ARP_MAGIC){u32 m[16];volatile u32 *src=(volatile u32*)&a->mail;for(u32 i=0;i<16;i++)m[i]=src[i];__asm__ volatile("dmb" ::: "memory");invalidate(p,32);
  if(a->mail.serial==s){u32 *dst=(u32*)&a->state.cfg;for(u32 i=0;i<16;i++)dst[i]=m[i];a->state.seen_serial=s;}}
 return a;
}
extern "C" void tf_ladder_key(u32,u32) __attribute__((weak));   /* exp3o: fx_audio.cpp (tf2 module), the Ladder envelope */
static void send(ArpState *s,u32 type,u32 pitch,u32 vel){
 s->diag[type==2?2:3]++;
 if(type==2&&tf_ladder_key&&s->handle[0])tf_ladder_key(s->handle[0],pitch);
 for(u32 k=0;k<2;k++){if(!s->router[k]||!s->handle[k])continue;
  volatile u32 r[6];r[0]=type;r[1]=0;r[2]=s->handle[k];r[3]=pitch;r[4]=type==2?vel:0;r[5]=0;POST((void*)s->router[k],(void*)r);}
}
static __attribute__((noinline)) void off(ArpState *s){if(s->sounding){send(s,3,s->sounding&127u,0);s->sounding=0;}} /* exp17: one copy (arp cave space) */
static void stop(ArpState *s){off(s);s->running=0;}
#ifdef ARP_HOLD
/* p171 arphold (arp_shared.h): keep = 1 switches on every tone of the held set that is not sounding yet (each pitch once,
 * at its root's velocity); keep = 0 switches all of them off again. Bounded: at most 21 pitches. */
static __attribute__((noinline)) void hold(ArpState *s,u32 keep){
 if(!keep){for(u32 k=0;k<s->ndr;k++)send(s,3,s->dr[k],0);s->ndr=0;return;}
 for(u32 i=0;i<s->nroots;i++)for(u32 j=0;j<s->roots[i].n&&j<6;j++){u8 p=s->roots[i].tone[j];u32 k=0;while(k<s->ndr&&s->dr[k]!=p)k++;
  if(k==s->ndr&&k<sizeof s->dr){s->dr[s->ndr++]=p;send(s,2,p,s->roots[i].vel);}}
}
static void clear(ArpState *s){stop(s);hold(s,0);s->nroots=0;s->wait=0;s->step=0;}
#else
static void clear(ArpState *s){stop(s);s->nroots=0;s->wait=0;s->step=0;}
#endif
static int find(ArpState *s,u32 root){for(u32 i=0;i<s->nroots;i++)if(s->roots[i].root==root)return (int)i;return -1;}
static int chord_tones(EuBank *b,u32 root,u8 *tone){
 ChordMail *m=&b->chord_mail;invalidate((u32)m,sizeof(*m));u32 serial=m->serial;
 if(serial&&!(serial&1)&&m->active){u32 n=m->count[root%12];if(n&&n<=CA_VOICES){u32 k=0;
  for(u32 i=0;i<n;i++){int p=(int)root+m->off[root%12][i];if(p>=0&&p<=127)tone[k++]=(u8)p;}
  __asm__ volatile("dmb" ::: "memory");invalidate((u32)m,32);if(m->serial==serial&&k)return (int)k;}}
 tone[0]=(u8)root;return 1;
}
/* From chord_press, before anything is posted. Returns 1 when the arp keeps it. */
extern "C" __attribute__((used,retain)) int arp_press(void *router,u32 *rec,u32 slot){
 ArpBlock *a=block();if(!a||!rec)return 0;ArpState *s=&a->state;u32 root=rec[3];if(root>127)return 0;
 if(slot){int i=find(s,root);if(i<0||!s->roots[i].down)return 0;s->router[1]=(u32)router;s->handle[1]=rec[2];return 1;}
 if(!s->cfg.on||s->cfg.magic!=ARP_MAGIC||s->cfg.spare[0])return 0;
 if(s->wait){clear(s);} /* latch: a new press after letting go replaces the held notes */
 if(s->track!=s->cfg.track){clear(s);s->track=s->cfg.track;} /* the selected track's arp */
 if(!s->nroots){s->router[1]=s->handle[1]=0;}
 s->router[0]=(u32)router;s->handle[0]=rec[2];
 int i=find(s,root);
 if(i<0){if(s->nroots>=16)return 1;ArpRoot *r=&s->roots[s->nroots++];r->root=(u8)root;EuBank *b=bank();r->n=(u8)(b?chord_tones(b,root,r->tone):(r->tone[0]=(u8)root,1));i=(int)s->nroots-1;}
 u32 v=rec[4];s->roots[i].vel=(u8)(v>127?127:v?v:1);s->roots[i].down=1;s->diag[1]++;return 1;
}
extern "C" __attribute__((used,retain)) int arp_release(void *router,u32 *rec,u32 slot){
 (void)router;ArpBlock *a=block();if(!a||!rec)return 0;ArpState *s=&a->state;int i=find(s,rec[3]);
 if(i<0||!s->roots[i].down)return 0;if(slot)return 1;
 s->roots[i].down=0;
 if(!ARP_LATCHED(s->cfg.on)){for(u32 j=(u32)i;j+1<s->nroots;j++)s->roots[j]=s->roots[j+1];s->nroots--;}
 u32 held=0;for(u32 j=0;j<s->nroots;j++)held+=s->roots[j].down;
 if(!held&&ARP_LATCHED(s->cfg.on))s->wait=1; /* Latch (and Hold): the next press starts a new group */
 return 1;
}
/* From the pre-graph adapter: song position at frame 0 of this block. */
extern "C" __attribute__((used,retain)) void arp_clock(void *clock){
 ArpBlock *a=block();if(!a||!clock)return;ArpState *s=&a->state;
 if(s->cfg.magic!=ARP_MAGIC||!s->cfg.on)return;
 if(s->clock_block==s->block+1)return;
 i64 t=0;FN(0x080a21c0,void(*)(void*,void*,int))(&t,clock,0);s->clock_pos=t<<8;s->clock_block=s->block+1;
}
/* One note of the held set per step. */
static u32 pick(ArpState *s,u32 *vel){
 u8 tone[32],tv[32];u32 k=0; /* no memset: filled below */
 for(u32 i=0;i<s->nroots;i++)for(u32 j=0;j<s->roots[i].n&&k<32;j++){u8 p=s->roots[i].tone[j];u32 dup=0;for(u32 q=0;q<k;q++)dup|=tone[q]==p;if(!dup){tone[k]=p;tv[k]=s->roots[i].vel;k++;}}
 if(!k)return 0;
 u32 mode=s->cfg.mode;
 if(mode!=3)for(u32 i=1;i<k;i++)for(u32 j=i;j>0&&tone[j]<tone[j-1];j--){u8 x=tone[j];tone[j]=tone[j-1];tone[j-1]=x;x=tv[j];tv[j]=tv[j-1];tv[j-1]=x;}
 u32 oct=s->cfg.octaves|(s->cfg.octaves==0);u32 m=k*oct,i; /* exp17: M4 sends 1..4 */
 if(mode==4){s->rnd=s->rnd*1664525u+1013904223u;i=(s->rnd>>8)%m;}
 else if(mode==2&&m>1){u32 p=2*m-2,j=s->step%p;i=j<m?j:p-j;}
 else{i=s->step%m;if(mode==1)i=m-1-i;}
 s->step++;
 u32 p=tone[i%k]+12u*(i/k);while(p>127)p-=12;*vel=tv[i%k];return p|0x100u;
}
#if BENTO_FW>=168
/* exp10 item 6 (17 Nov; docs/port-1.6.8/AUDIO_ENGINE_ANALYSIS.md on research/audio-engine-1.6.8, questions 2/3):
 * the stock audio loop keeps never-read counters in AXI SRAM the M4 cannot reach (below its MPU region 0): late
 * blocks 2401D9D8+4, block starts > 1.5 blocks apart 2401D9F8+10, graph cycles of the last block 2401D678+4 (budget
 * 1,280,000 = 128 frames at 480 MHz). Copied here (this hook runs before every graph traversal) into the free line
 * 240419C0 of the startup-zeroed Track FX metadata reservation (after the Motion latch 24041980..9F), written only
 * by the M7: {magic, late, gaps, max cycles of the last window, max of the running window, window number}.
 * A window = 512 rendered blocks (2401D9D8+0; 1.37 s), so every window is seen by the M4's 1 s samples. The line is cleaned so the M4 (no D-cache) reads
 * it from SRAM. The stock counters are only read. */
static void audio_stats(){
 volatile u32 *l=(volatile u32*)0x240419c0u;u32 blocks=W((void*)0x2401d9d8u,0)>>9,cycles=W((void*)0x2401d678u,4);
 l[0]=0x41554431u;l[1]=W((void*)0x2401d9d8u,4);l[2]=W((void*)0x2401d9f8u,0x10);if(cycles>l[4])l[4]=cycles;
 if(blocks!=l[5]){l[5]=blocks;l[3]=l[4];l[4]=0;}
 __asm__ volatile("dsb" ::: "memory");W((void*)0xe000ef68u,0)=0x240419c0u;__asm__ volatile("dsb" ::: "memory");
}
#endif
/* Once per audio block, n frames at 48 kHz; adapter passes legacy track 0. */
extern "C" __attribute__((used,retain)) void arp_block(u32 n,u32 track){
#if BENTO_FW>=168
 audio_stats(); /* exp26 (approved, crackle analysis): the "audio" line is back (stock counters only; exp21 had removed it) */
#endif
#ifdef BENTO_SYNCUSSION
 /* Fixed synth adapter endpoint; advance dormant LFOs from real sample counts,
  * never from the uncalibrated UI/native wall clocks. */
 FN(OWN_SYNC_CLOCK,void(*)(u32))(n);
#endif
 ArpBlock *a=block();if(!a||!n||n>1024)return;ArpState *s=&a->state;
 u32 first=track<=s->last_track;s->last_track=track;if(!first)return; /* the first track the mixer processes in a block */
 s->block++;
 s->diag[0]=s->block;s->diag[4]=s->nroots;s->diag[5]=s->running;s->diag[6]=s->clock_block&&s->block-s->clock_block<=2;
 if(!(s->block&63u)){__asm__ volatile("dsb" ::: "memory");W((void*)0xe000ef68u,0)=(u32)s->diag;__asm__ volatile("dsb" ::: "memory");} /* M4 shows these */
 ArpMail *c=&s->cfg;
 if(c->magic!=ARP_MAGIC||!c->on){if(s->nroots||s->sounding
#ifdef ARP_HOLD
  ||s->ndr
#endif
  )clear(s);s->track=c->track;
#ifdef ARP_HOLD
  s->hold=0;s->played=0;
#endif
  return;}
 if(c->track!=s->track){clear(s);s->track=c->track;}
#ifdef ARP_HOLD
 /* p171 (7 Dec): transport STOP stops the arp - Hold lets its notes go, On/Latch stop arpeggiating and forget
    the held/latched set (a new press or Play starts clean). Running = the pre-graph adapter (sites171 'arp') calls
    arp_clock only while the native transport run byte (engine+8)+0x38 is set; no call for more than 2 blocks = stopped. */
 {u32 run=s->clock_block&&s->block>=s->clock_block&&s->block-s->clock_block<=2;
  if(s->played&&!run){clear(s);s->hold=0;}
  s->played=(u8)run;}
 /* Hold: no steps, the held set sounds as a whole (new presses join within the block after them). Leaving Hold for
    On/Latch lets everything go (the old group is not arpeggiated on), so nothing keeps sounding from Hold. */
 if(c->on==3){stop(s);s->hold=1;hold(s,1);return;}
 if(s->hold){clear(s);s->hold=0;}
#endif
 u32 bpm=c->bpm?c->bpm:120; /* exp17: M4 sends the project BPM */
 /* ticks per frame = bpm*960/(60*48000) = bpm/3000; Q8 with remainder */
 u32 num=n*bpm*256u+(u32)s->frac,adv32=num/3000u;s->frac=num-adv32*3000u;i64 adv=adv32;
 int synced=s->clock_block&&s->block>=s->clock_block&&s->block-s->clock_block<=2;
 if(synced)s->pos=s->clock_pos+(i64)(s->block-s->clock_block)*adv;
 i64 grid=(i64)arp_rate_ticks[c->rate<ARP_RATES?c->rate:4]<<8,end=s->pos+adv;
 if(!s->nroots){stop(s);s->pos=end;return;}
 if(!s->running){s->running=1;s->step=0;s->next=synced?LDIV(s->pos+grid-1,grid)*grid:s->pos;}
 else if(synced&&(s->next<s->pos-grid||s->next>s->pos+2*grid))s->next=LDIV(s->pos+grid-1,grid)*grid; /* transport jump */
 /* exp17 ("the swing didn't affect the arpeggiator"; it follows the project swing): every second step of the rate grid (odd
    grid index, so it stays on the beat when synced) moves by grid * (swing - 50) / 50. */
 int sw=(int)c->spare[3];if(sw<-49||sw>49)sw=0; /* project swing - 50 (native 1..99: below 50 the off-beat comes early) */
 u32 g=(u32)grid;int late=(int)(g/50u)*sw; /* 32-bit: grid <= 960<<8, ticks < 2^31 for days */
 for(u32 work=0;work<8;work++){
  i64 at=s->next+(late&&((u32)(s->next>>8)/(g>>8)&1u)?(i64)late:0);
  if(s->off_at<=at&&s->off_at<end)off(s);
  if(at>=end)break;
  off(s);
  u32 vel=100,p=pick(s,&vel);if(!p)break;send(s,2,p&127u,vel);s->sounding=p;
  u32 gate=c->gate; /* exp17: M4 sends 10..100 */s->off_at=at+(i64)((u32)grid/100u*gate)-(gate==100?1:0);s->next+=grid;
 }
 if(s->off_at<end)off(s);
 s->pos=end;
}

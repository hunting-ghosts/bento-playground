#include "fx_shared.h"
#include "../track_fx/track_fx.h" /* run 17: this tree's DSP header (identical to tf2_work's without TF_SATURATOR) */
#if BENTO_FW>=168&&!defined(TF_SATURATOR)
#error "1.6.8 Track FX mailbox carries the packed saturator word: build the DSP with TF_SATURATOR"
#endif
struct Meta {u32 magic,serial,ready;int prior[8][18];u32 handles[8],active[8],calls[8],bad,requested_track;FxMeterPub meter;};
#define A ((Meta*)META_ADDR)
static_assert(sizeof(Meta)<=0x340,"Audio metadata overlaps UI state");
/* Motion's M7 transport latch owns 24041980..2404199F, inside the existing
 * startup-zeroed M7 metadata reservation. No M4 writer may use this line. */
static_assert(sizeof(Meta)==0x2c0,"Audio metadata must end before motion transport latch");
static_assert(__builtin_offsetof(Meta,requested_track)==FX_METER_REQUEST_OFFSET,"Track FX request layout changed");
static_assert(__builtin_offsetof(Meta,meter)==FX_METER_PUB_OFFSET,"Track FX meter layout changed");
static void invalidate(u32 a,u32 end){
 __asm__ volatile("dsb" ::: "memory");
 if(W((void*)0xe000ed14u,0)&(1u<<16))for(;a<end;a+=32)W((void*)0xe000ef5cu,0)=a;
 __asm__ volatile("dsb" ::: "memory");
}
static void clean(u32 a,u32 end){
 __asm__ volatile("dsb" ::: "memory");
 if(W((void*)0xe000ed14u,0)&(1u<<16))for(a&=~31u;a<end;a+=32)W((void*)0xe000ef68u,0)=a;
 __asm__ volatile("dsb" ::: "memory");
}
static void publish_meter(u32 track,float db){
 volatile FxMeterPub *m=&A->meter;
 u32 serial=(m->serial+2u)&~1u;if(!serial)serial=2;
 m->serial=serial|1u;__asm__ volatile("dmb" ::: "memory");
 clean(FX_METER_CACHE_LINE,FX_METER_CACHE_LINE+32);
 m->request_tag=FX_METER_TAG(A->serial,track);m->reduction_db=db;
 __asm__ volatile("dmb" ::: "memory");m->serial=serial;
 clean(FX_METER_CACHE_LINE,FX_METER_CACHE_LINE+32);
}
static int memory(u32 p,u32 n){return p && !(p&3) && p+n>=p && ((p>=0x20000000u&&p+n<=0x20040000u)||(p>=0x24000000u&&p+n<=0x24080000u)||(p>=0x30000000u&&p+n<=0x30040000u)||(p>=0xc0000000u&&p+n<=0xc6000000u));}
static void sync(){
 if(A->magic!=0x32415846u){for(u32 j=0;j<sizeof(Meta)/4;j++)((u32*)A)[j]=0;A->magic=0x32415846u;}
 invalidate(MAIL_ADDR,MAIL_ADDR+32);
 u32 serial=MAIL->serial;if(MAIL->magic!=MAIL_MAGIC||!serial||(serial&1)||serial==A->serial)return;
 invalidate(MAIL_ADDR,MAIL_ADDR+((sizeof(FxMail)+31u)&~31u));
 int values[8][18];u32 handles[8];int any=0;
 for(int t=0;t<8;t++)handles[t]=MAIL->handles[t];
 u32 meter_track=MAIL->meter_track;if(meter_track>FX_METER_TRACKS)return;
#if BENTO_FW>=168
 /* run 17: value 16 is the packed saturator word (On | Mode<<1 | Level<<8, track_fx.h), 17 the Drive in dB */
 for(int t=0;t<8;t++)for(int i=0;i<18;i++){int v=MAIL->values[t][i];
  if(i==16?((u32)v&~0xff07u)||TF_CLIP_LEVEL_DB((u32)v)<FX_LEVEL_LO||TF_CLIP_LEVEL_DB((u32)v)>FX_LEVEL_HI:v<fx_lo[i]||v>fx_hi[i])return;values[t][i]=v;}
#else
 for(int t=0;t<8;t++)for(int i=0;i<18;i++){int v=MAIL->values[t][i];if(v<fx_lo[i]||v>fx_hi[i])return;values[t][i]=v;}
#endif
 __asm__ volatile("dmb" ::: "memory");invalidate(MAIL_ADDR,MAIL_ADDR+32);
 if(serial!=MAIL->serial)return;
 for(int t=0;t<8;t++)if(values[t][0]||values[t][8]||FX_CLIP_ON(values[t][16]))any=1;
 if(!A->ready&&any){if(tf_bank_bytes()>DSP_BYTES||!tf_init((void*)DSP_ADDR,48000))return;A->ready=1;}
 for(int t=0;t<8;t++){
  int changed=!A->serial;
  for(int i=0;i<18;i++)if(A->prior[t][i]!=values[t][i])changed=1;
  if(A->ready&&(changed||A->handles[t]!=handles[t])){
   TfSettings s;tf_defaults(&s);int *v=values[t];
   s.eq_enabled=v[0];s.low_hz=v[1];s.low_db=(float)v[2]*.1f;s.mid_hz=v[3];s.mid_db=(float)v[4]*.1f;s.mid_q=(float)v[5]*.01f;s.high_hz=v[6];s.high_db=(float)v[7]*.1f; /* exp6: tenths of dB, Q hundredths */
   s.comp_enabled=v[8];s.threshold_db=v[9];s.ratio=v[10];s.attack_ms=v[11];s.release_ms=v[12];s.auto_makeup=v[13];s.makeup_db=v[14];s.comp_mix=(float)v[15]*.01f;
#if BENTO_FW>=168
   s.clip_enabled=(u32)v[16];s.clip_ceiling_db=(float)-v[17]; /* run 17: packed saturator word; Drive d dB = ceiling -d dB */
#else
   s.clip_enabled=v[16];s.clip_ceiling_db=v[17];
#endif
   if(!tf_configure((void*)DSP_ADDR,t,&s))return;
   if(A->handles[t]!=handles[t])tf_reset_track((void*)DSP_ADDR,t);
  }
  for(int i=0;i<18;i++)A->prior[t][i]=values[t][i];
  A->handles[t]=handles[t];
  A->active[t]=values[t][0]||values[t][8]||FX_CLIP_ON(values[t][16])||A->active[t];
 }
 int request_changed=A->requested_track!=meter_track;
 A->requested_track=meter_track;
 A->serial=serial;
 if(request_changed)publish_meter(FX_METER_TRACKS,0);
}
#if defined(TF_LADDER)&&defined(M7C_HOOK) /* only in the m7core module (tf2.cpp): the old flash audio cave has no room */
#define TF_LADDER_DSP 1
/* Playground 1.1 Ladder (fx_shared.h): state in the m7core module's .bss (SDRAM, M7 only); values from LdMail. */
#include "../track_fx/ladder.h"
#ifndef LOCK_M7
#define LOCK_M7
#endif
#include "step_lock_shared.h"   /* exp3n: the note lock codec (Ladder targets 32..34) */
static LdTrack ld[8];static u32 ld_serial,ld_handle[8];static int ld_vals[8][LD_N];static u8 ld_locked[8];   /* exp3n: the tracks' own values (a note's Ladder lock replaces them until a note without one) */
static void ld_sync(){
 invalidate(LD_MAIL_ADDR,LD_MAIL_ADDR+((sizeof(LdMail)+31u)&~31u));
 u32 serial=LDMAIL->serial;if(LDMAIL->magic!=LD_MAIL_MAGIC||!serial||(serial&1)||serial==ld_serial)return;
 int v[8][LD_N];
 for(int t=0;t<8;t++)for(int i=0;i<LD_N;i++){int x=LDMAIL->v[t][i];if(x<ld_lo_ui[i]||x>ld_hi_ui[i])return;v[t][i]=x;}
 __asm__ volatile("dmb" ::: "memory");invalidate(LD_MAIL_ADDR,LD_MAIL_ADDR+32);
 if(serial!=LDMAIL->serial)return;
 for(int t=0;t<8;t++){ld_configure(&ld[t],v[t]);for(int i=0;i<LD_N;i++)ld_vals[t][i]=v[t][i];ld_locked[t]=0;}
 ld_serial=serial;
}
static int ld_wants(u32 t){if(ld_handle[t]!=A->handles[t]){ld_handle[t]=A->handles[t];ld[t].awake=0;ld[t].mix=0;}return ld[t].v[LD_ON]||ld[t].mix!=0.f;}
/* note-on of a sequence (native 08061920 entry, the transpose adapter passes the pitch that sounds): the track whose
   handle owns the sequence (+12, as seqfx_audio.cpp) restarts its Ladder envelope. */
/* exp3n: Ladder Cutoff / Env / Decay as note locks (kinds 32..34, step_lock_shared.h): the lock word of the note now
   starting (melodic_lock_audio.cpp mel_ladder_word: set by mel_pending right before this note-on, for every track) sets
   the track's Ladder from this note on; the next note without such a lock gives the track's own values back. Values
   glide like a knob turn (ladder.c smoothing, ~10 ms). */
extern "C" u32 mel_ladder_word(void*) __attribute__((weak));
static void ld_lock(u32 t,u32 w){
 u32 a=0,b=0;if(w)lock_slots(w,&a,&b);int v[LD_N];u32 any=0;for(int i=0;i<LD_N;i++)v[i]=ld_vals[t][i];
 for(u32 j=0;j<2;j++){u32 x=j?b:a,k=lock_kind(x);if(k<32||k>34)continue;any=1;int d=decode_value(x);v[k==32?1:k==33?4:5]=d;}
 if(!any&&!ld_locked[t])return;ld_configure(&ld[t],v);ld_locked[t]=(u8)any;
}
extern "C" __attribute__((used)) void tf_ladder_note(void *s,u32 pitch){
 if(!s||pitch>127||A->magic!=0x32415846u)return;u32 owner=W(s,12);if(!owner)return;u32 w=mel_ladder_word?mel_ladder_word(s):0;
 for(u32 t=0;t<8;t++)if(A->handles[t]==owner){ld_lock(t,w);ld_note(&ld[t],pitch);}
}
/* exp3o: the arpeggiator's notes (arp_audio.cpp send: a native note post to the track handle, no sequence) restart
   the track's Ladder envelope too; an arp note carries no lock (the track's own values) */
extern "C" __attribute__((used)) void tf_ladder_key(u32 handle,u32 pitch){
 if(!handle||pitch>127||A->magic!=0x32415846u)return;
 for(u32 t=0;t<8;t++)if(A->handles[t]==handle){ld_lock(t,0);ld_note(&ld[t],pitch);}
}
#endif
extern "C" __attribute__((used)) void fx_audio(void *mixer,void *buffer,u32 track,void *strip){
 // Native 080A04C0 is called once per track; hook AFTER input gain copied to
 // the track-owned scratch, before pan, ducking, sends and dry-bus combination.
 if(track>=8||W(mixer,0)!=0x080aca1cu||W(mixer,0x860)>8||(u32)strip!=(u32)mixer+0x18+track*0x108||(u32)buffer!=(u32)strip+12)return;
 sync();if(A->magic!=0x32415846u)return;
#ifdef TF_LADDER_DSP
 ld_sync();int lad=ld_wants(track),tfx=A->ready&&A->active[track];
 if(!lad&&!tfx){
  if(track==A->requested_track)publish_meter(track,0);
  return;
 }
#else
 if(!A->ready||!A->active[track]){
  if(track==A->requested_track)publish_meter(track,0);
  return;
 }
#endif
 u32 n=W(buffer,4);if(!n)n=W(buffer,0);u32 left=W(buffer,8),right=B(buffer,0x11)?W(buffer,12):0;
 if(!n||n>1024||W(buffer,0)<n||!memory(left,n*4)||(right&&!memory(right,n*4))||(right&&(left>right?left-right<n*4:right-left<n*4))){A->bad++;if(track==A->requested_track)publish_meter(FX_METER_TRACKS,0);return;}
 /* perf1 silence gate: a silent native block on a strip whose output has died out and whose controls have settled
    is left silent (flag kept), so neither the DSP nor the native mixer works on it; the strip's state is kept. */
#ifdef TF_LADDER_DSP
 /* cpu1 (9 Dec, crackles; hardware log: Ladder ~2 % with the transport stopped): synth strips that fall silent do
    not always set the native silence flag. With every stage rung out, a block whose input stays below -140 dBFS is left as
    it is (the stages would only pass that silence on); the first audible sample runs everything again. */
 if((!tfx||tf_quiet((void*)DSP_ADDR,track))&&(!lad||ld_quiet(&ld[track]))){
  int silent=B(buffer,0x10);
  if(!silent){u32 m=0;const u32 *L=(const u32*)left,*R=(const u32*)right?(const u32*)right:(const u32*)left;   /* |x| as bits: NaN / Inf are large too */
   for(u32 i=0;i<n;i++){u32 a=L[i]&0x7fffffffu,b=R[i]&0x7fffffffu;m=a>m?a:m;m=b>m?b:m;}
   silent=m<0x33d6bf95u;}   /* 1e-7f = -140 dBFS */
  if(silent){if(track==A->requested_track)publish_meter(track,0);return;}
 }
#else
 if(B(buffer,0x10)&&tf_quiet((void*)DSP_ADDR,track)){if(track==A->requested_track)publish_meter(track,0);return;}
#endif
 if(B(buffer,0x10)){for(u32 i=0;i<n;i++){((float*)left)[i]=0;if(right)((float*)right)[i]=0;}B(buffer,0x10)=0;W(buffer,4)=n;}
#ifdef TF_LADDER_DSP
#ifdef M7C_MPROF
 if(lad)MP_WRAP(MP_LADDER,ld_process(&ld[track],(float*)left,(float*)right,n,48000.f)); /* exp3o: timed (m7core mprof) */
#else
 if(lad)ld_process(&ld[track],(float*)left,(float*)right,n,48000.f);
#endif /* Ladder -> EQ -> Compressor -> Saturator */
 if(!tfx){if(track==A->requested_track)publish_meter(track,0);return;}
#endif
 int processed;
#ifdef M7C_MPROF
 MP_WRAP(MP_TF,processed=tf_process((void*)DSP_ADDR,track,(float*)left,(float*)right,n));
#else
 processed=tf_process((void*)DSP_ADDR,track,(float*)left,(float*)right,n);
#endif
 if(processed)A->calls[track]++;
 if(track==A->requested_track){
  TfMeters meters={};float reduction=0;
  if(processed&&tf_meters((void*)DSP_ADDR,track,&meters)&&
     meters.reduction_db==meters.reduction_db&&meters.reduction_db>=0&&meters.reduction_db<=3.402823466e38f){
   reduction=meters.reduction_db;publish_meter(track,reduction);
  }else publish_meter(FX_METER_TRACKS,0);
 }
 // Preserve tails during the bypass fade. The DSP will make its inactive path
 // exact bypass; no native buffer pointers, counts or routing are replaced.
}

/* Run 22 (P168 exp8e): lean CPU diagnostics, M4 only (15 Nov 2026). 1.6.8 only.
 *
 * Not translated (directory "port"): every native address here is a 1.6.8 address. 1.6.1 compiles an empty unit.
 *
 * Source of the figure: the NATIVE audio-load readout the Tracks footer shows ("CPU: n%"). The Tracks view formats it
 * from 081398C0(model) = 100 x the largest of the 256 floats at (*3000F65C)+51C4 (scan 081066FC; the native load
 * history, written by the audio side, not by the M4 UI). No M7 code and no timers of ours: we read the same number the
 * footer shows, once per second, on the UI thread (seq_toolbar's per-frame header tick), only while "CPU Log" is On.
 *
 * Window = 10 samples. Per window min / avg / max go into a ring of the last 12 windows (2 minutes) and the last window
 * also into reset-surviving RAM, so a crash line written after the restart can name it. Per period (since the last
 * summary) min / avg / max and the peak with its time and the context at the peak (track types, BPM, Motion armed).
 * Card writes: never here. blackbox_ui.c bb_card (the native file thread, right after stock's own card work of a
 * project save or load) asks diag_summary() for the period and writes one line into \BENTO_DIAG.log.
 *
 * Reset-surviving words 24048828..2404883F (after the black-box state 24048810..27, before its FIL 24048840; neither
 * stock nor K16/TF2 startup clears them): [0] magic|on, [1] last window min|avg<<8|max<<16|samples<<24, [2] its end
 * time (ms since boot), [3] boot generation of [1]. Junk RAM = Off (magic check). GPL-3.0-or-later. */
#include "../native_ids.h"
#include "../fx_shared.h"
#include "../ui_native.h"
#if BENTO_FW>=168
#define DBOX ((volatile u32*)0x24048828u)
#define DMAGIC 0x43505500u /* "\0UPC" + on bit */
#define NOW W((void*)0x3001fe2cu,0)
#define BB_GEN W((void*)0x24048814u,0)
#define WINDOWS 12u
typedef struct {u32 next,count,wmin,wmax,wsum,wn,pmin,pmax,psum,pn,peak,peak_ms,types,bpm,motion,ring_at,ring_n;u32 ring[WINDOWS];char project[32];
 u32 late0,gap0,late,gap,rmax,ext,clock,audio,bmax,bsum,bn,fu,te,dte,dce,flushed,playing,stopped;} Diag; /* exp28: transport state (8E), stop seen */ /* exp10 item 6: stock audio counters and external clock per period */
/* exp10 item 6: the M7 copy of the stock audio-loop counters (arp_audio.cpp audio_stats): {magic, late blocks,
   gaps > 1.5 blocks, max graph cycles of the last ~1 s window, ...}. The M4 has no data cache; it only reads. */
#define AUDIO ((volatile u32*)0x240419c0u)
#define AUDIO_MAGIC 0x41554431u
void *diag_state_slot(void);
static Diag *diag(void){
 void **slot=diag_state_slot();if(!slot)return 0;if(*slot)return *slot;
 u32 n=(sizeof(Diag)+31u)&~31u;Diag *d=(Diag*)ui_alloc(n,n+32);if(!d)return 0;
 for(u32 i=0;i<sizeof(*d)/4u;i++)((u32*)d)[i]=0;d->pmin=d->wmin=255;*slot=d;return d;
}
/* -1 reads, 0/1 sets. */
int diag_cpu_log(int set){
 int on=(DBOX[0]&~1u)==DMAGIC&&(DBOX[0]&1u);
 if(set>=0&&set!=on){extern void *prof_arm(u32);prof_arm(set?5u:0u);DBOX[0]=DMAGIC|(u32)set;DBOX[1]=0;Diag *d=diag();if(d){for(u32 i=2;i<11u;i++)((u32*)d)[i]=0;d->pmin=d->wmin=255;d->ring_n=0;}on=set;} /* exp11: min/max/peak too (Off -> On is a new period) */
 return on;
}
static void context(Diag *d){
 extern int motion_active(int);extern u32 ui_settings_handle(void);
 /* one hex digit per track (track 1 = leftmost): native type - 13 (1 one-shot, 2 multisample, 3 slicer, 4 loop,
    5 wavetable/analog, 6 granular, 7 grain chop, ...), 0 = no track */
 u32 types=0;for(u32 t=0;t<8;t++){u32 h=0,y=0;if(NFN(0x08134dbc,int(*)(void*,u32,u32*))(MODEL,t,&h)&&h)y=ui_type(&h);types=types<<4|(y>=14u&&y<=28u?y-13u:0);}
 d->types=types;u32 b=0,h=ui_settings_handle();if(h)ui_get(&h,0x8c,&b);d->bpm=b;d->motion=(u32)motion_active(0);
}
/* UI thread, every header tick. */
__attribute__((noinline,used)) void diag_tick(void){
 if((DBOX[0]&~1u)!=DMAGIC)diag_cpu_log(1); /* exp11 (17 Nov: a jam lost because the log was off after a
    power-off): CPU Log is on after every power-on; Off holds until the next power-off. */
 if(!diag_cpu_log(-1))return;
 Diag *d=diag();if(!d)return;u32 now=NOW;
 /* exp24 (coordinator, snare investigation): display transfer errors, counted since power-on, logging only. One read
    per register per tick; only the flags counted are cleared. LTDC ISR 50001838 bit1 FIFO underrun, bit2 transfer
    error (ICR 5000183C); DMA2D ISR 52001004 bit0 transfer error, bit5 configuration error (IFCR 52001008). */
 {u32 l=W((void*)0x50001838u,0)&6u,m=W((void*)0x52001004u,0)&0x21u;
  if(l){d->fu+=l>>1&1u;d->te+=l>>2&1u;W((void*)0x5000183cu,0)=l;}
  {volatile u32 *c=(volatile u32*)0x240487e8u;d->te+=c[0];d->fu+=c[1];c[0]=c[1]=0;} /* exp26: errors the native IRQ took (ltdc_error) */
  if(m){d->dte+=m&1u;d->dce+=m>>5&1u;W((void*)0x52001008u,0)=m;}}
 if(now-d->next>0x80000000u)return;d->next=now+1000u;
 {extern void *prof_arm(u32);prof_arm(5u);} /* perf1: keep the M7 profiler on while the log is on */
 u32 v=(u32)NFN(0x081398c0,int(*)(void*))(MODEL);if(v>255u)v=255u;
 /* The project: the Tracks page's footer title is the project name (root header title, ROOT 300366E8 +285); other
    pages show other titles there, and the model's name buffers are reused by other views (whole-UI emulation). */
 if(B(MODEL,0x12c)==2){for(u32 i=0;i<31u;i++){char c=((const char*)0x300366e8u)[0x285+i];d->project[i]=c;if(!c)break;}d->project[31]=0;}
 if(v<d->wmin)d->wmin=v;if(v>d->wmax)d->wmax=v;d->wsum+=v;d->wn++;
 if(v<d->pmin)d->pmin=v;if(v>d->pmax)d->pmax=v;d->psum+=v;d->pn++;
 if(v>=d->peak||d->pn==1u){d->peak=v;d->peak_ms=now;context(d);}
 /* exp10 item 6: late blocks / gaps since the period start, max render cycles, external clock (clock object = model+8:
    +180 "follow external clock" (key 99), +1190 the F8 tick ring index; on only while ticks arrive). */
 if(AUDIO[0]==AUDIO_MAGIC){u32 late=AUDIO[1],gap=AUDIO[2],r=AUDIO[3]>AUDIO[4]?AUDIO[3]:AUDIO[4];
  if(d->pn==1u||!d->audio){d->late0=late;d->gap0=gap;d->rmax=d->ext=d->bmax=d->bsum=d->bn=0;d->audio=1;}
  d->late=late;d->gap=gap;if(r>d->rmax)d->rmax=r;} /* exp27: no whole-block figures (exp21 took block_timer out of the audio loop) */
 {u8 *m=(u8*)W((void*)0x3000f65cu,0);if(m){u32 t=W(m,0x1198);if(B(m,0x188)&&t!=d->clock&&d->pn>1u)d->ext=1;d->clock=t;}}
 if(d->wn<10u)return;
 u32 w=d->wmin|(d->wsum/d->wn)<<8|d->wmax<<16|d->wn<<24;
 d->ring[d->ring_at++%WINDOWS]=w;if(d->ring_n<WINDOWS)d->ring_n++;
 DBOX[1]=w;DBOX[2]=now;DBOX[3]=BB_GEN;d->wmin=255;d->wmax=d->wsum=d->wn=0;
}
/* The last finished window, for a crash line (any boot): 0 when there is none. */
u32 diag_last(u32 *ms,u32 *gen){if((DBOX[0]&~1u)!=DMAGIC||!DBOX[1])return 0;*ms=DBOX[2];*gen=DBOX[3];return DBOX[1];}
/* File thread (bb_card): the period summary, then the period restarts. a[]: samples, min, avg, max, peak, peak ms,
   types, bpm, motion, now ms, project; ring[] the windows oldest first. Returns the ring length, -1 = nothing. */
int diag_summary(u32 *a,u32 *ring){
 if(!diag_cpu_log(-1))return -1;void **slot=diag_state_slot();Diag *d=slot?*slot:0;if(!d||!d->pn)return -1;
 a[0]=d->pn;a[1]=d->pmin;a[2]=d->psum/d->pn;a[3]=d->pmax;a[4]=d->peak;a[5]=d->peak_ms;a[6]=d->types;a[7]=d->bpm;a[8]=d->motion;a[9]=NOW;a[10]=(u32)d->project;
 /* exp10 item 6: a[11] 1 = audio counters present, late delta/total, gap delta, max render % of the budget, ext clock */
 a[11]=d->audio;a[12]=d->late-d->late0;a[13]=d->late;a[14]=d->gap-d->gap0;a[15]=d->rmax/12800u;a[16]=d->ext;d->audio=0;
 a[19]=d->fu;a[20]=d->te;a[21]=d->dte;a[22]=d->dce;a[23]=W((void*)0x24043e48u,0); /* drum hits since power-on: kick.cpp D[18] (exp26: the published, cache-cleaned line;
   exp24 read K->starts at 24042008, which the M7 keeps in its D-cache: stale on the M4, "hits=4" all session) */
 u32 n=d->ring_n;for(u32 i=0;i<n;i++)ring[i]=d->ring[(d->ring_at+WINDOWS-n+i)%WINDOWS];
 d->pn=d->psum=d->pmax=d->peak=0;d->pmin=255;d->ring_n=0;d->flushed=NOW;d->stopped=0;return (int)n;
}
/* exp27 (Snare played by hand in the last minute of a session, never in the log): the summary used to be written
   only after stock's project load / save, so everything after the last one was lost at power-off. The file thread's
   idle pass (card_idle_wait, no stream work pending) also writes it once a period is 60 s old. */
/* exp28 (no added clicks): only while the transport is STOPPED (M7 record 8E, fx_dispatch -> diag_transport). A period
   that ran while playing is written at the next stop; at most one line per 60 s otherwise. Project load/save lines
   (bb_card after stock's own card work) are unchanged. */
int diag_flush_due(void){void **slot=diag_state_slot();Diag *d=slot?*slot:0;return d&&d->pn&&!d->playing&&B((void*)0x30001109u,0)&&(d->stopped||NOW-d->flushed>=60000u);}
void diag_transport(u32 on){Diag *d=diag();if(!d)return;on=on!=0;if(d->playing&&!on)d->stopped=1;d->playing=on;} /* card manager ok (300010F4+15): stock has mounted the card */
/* exp24 item 1 (exp23: "Set Time does nothing at all"). Stock 1.6.8 Settings (GenericProperties event 081479FC):
 * message CD enables the footer action 36 only on the global node (view+93BC == FFFFFFFE) with the second strip active
 * (+93B4 == 1), and action 36 reads Year/Month/Day/Hour/Minute from encoder cells 0/1/2/6/7 of the SHOWN strip (cell
 * value +C4, Year + 2000, Month and Day + 1). Our Settings runs on the project node (+93BC = project) with Hour/Minute
 * in cells 3/4, so the button stayed disabled. Ours: the button is kept enabled (header 0817A47A: set enabled by action
 * id) and the action sets the clock from the five values by key (read from the view's own value table, below), through the call stock makes:
 * 08133058(*08147B64, {hour, minute, 0, month, day, -, year}) -> 081072CC (HAL RTC time 08119862 + date 08119982). */
const char diag_err_fmt[]=" fu=%d te=%d dte=%d dce=%d hits=%d";
void settime_enable(void){NFN(0x0817a47a,void(*)(void*,u32,u32))((u8*)0x300366e8u+0x530u,0x36u,1u);}
void settime_apply(void *view){
 /* The values the Date and Time cells show live in the view's section table (08147910 stores each CF there): per
    section k < +93C4, handles +9418, keys +9438 (u16), values +9448, stride 50. Year absolute, Month and Day 1-based. */
 u32 v[5]={2000u,1u,1u,0,0};u32 n=B(view,0x93c4);
 for(u32 k=0;k<n&&k<8u;k++)for(u32 i=0;i<8u;i++){u32 key=H(view,0x9438+0x50*k+2*i);
  if(key>=0x1d2u&&key<=0x1d6u&&W(view,0x9418+0x50*k+4*i)==0xfffffffeu)v[key-0x1d2u]=W(view,0x9448+0x50*k+4*i);}
 u8 t[8];t[0]=(u8)v[3];t[1]=(u8)v[4];t[2]=0;t[3]=(u8)v[1];t[4]=(u8)v[2];t[5]=0;t[6]=(u8)v[0];t[7]=(u8)(v[0]>>8);
 NFN(0x08133058,void(*)(void*,void*))((void*)W((void*)0x08147b64u,0),t);
}
#endif

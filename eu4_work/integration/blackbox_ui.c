/* Lean black box (M4, UI task only): \BENTO_CRASHES.log on the SD card.
 *
 * At every boot the M4 startup stub calls bb_boot(), which touches only the
 * 32-byte state below (RAM ops, no card, no peripherals): boot generation + 1
 * when the state is valid, otherwise a fresh state (generation 1).
 *
 * Card access happens only in bb_card(), called by stubs right after stock's
 * own card work returned, on the same task (P168 exp7: that is the native FILE
 * thread pcmStreamer: project load and save are its jobs, 1.6.1 callers
 * 08127666/081285DE/081295AA/08129A0C/08127BE4.., so these lines never compete
 * with the native card work):
 *   - 0813044C: project save, after stock's file writer 08130958 returned;
 *   - 08130522 / 08130774: after stock's document reader 08130A18 returned
 *     (it opens, reads and closes the whole file; the boot autoload goes here).
 * bb_card() opens the file only when something is new: the boot line of this
 * boot, or a stock crash record (RTC backup registers) not yet written. Two
 * failed attempts end the card access for this boot (no retry loop).
 *
 * Stock crash record (verified on 1.6.1, M7 recorder 0804B3C0): RTC_BKP0R at
 * 58004050, BKPn = 58004050 + 4n. [4] fault address (MMFAR/BFAR), [5] CFSR,
 * [6..13] stacked r0 r1 r2 r3 r12 lr pc xpsr, [14..21] r4..r11, [22] frame
 * pointer, [23] EXC_RETURN, [24] crash count (incremented per record),
 * [25] cause, [26] SysTick value, [27] core, [31] = [12] (pc).
 * BKP0..3 are stock's boot words (BKP0R = 4 starts disk mode): read only.
 *
 * Reset-surviving RAM (neither stock nor K16/TF2 startup clears it; no image
 * code addresses it): 24048810 state (32 B), 24048840 FatFS FIL (0x58 B),
 * 240488A0..24048A40 line buffer. Nothing here is followed as a pointer; the
 * state is used only with its magic and check word (junk RAM = fresh state).
 *
 * Written for Bento Playground; the crash-history idea and the stock crash
 * record / FatFS entry points follow romanjeff's bento_enhanced m4_diag.c
 * (GPL-3.0-or-later, reference only, no code copied). */
#include "fx_shared.h"

/* Code is spread over free tails of existing UI caves (no new region). */
#define BB_TEXT __attribute__((section(".stepnote"),noinline))
#define BB_TEXT2 __attribute__((section(".stepui"),noinline))
#define BB_TEXT3 __attribute__((section(".mixstrip"),noinline))
#define BB_TEXT4 __attribute__((section(".stepdraw"),noinline))
#define BB_TEXT5 __attribute__((section(".pad4"),noinline))
#define BB_DATA __attribute__((section(".kitlock")))
#define BB_MAGIC 0x31584242u /* "BBX1" */
#define BB_BOOT 1u    /* this boot's line not written yet */
#define BB_FRESH 2u   /* state was rebuilt: the current record was never written */
typedef struct {u32 magic,gen,logged,flags,fails,check;} BbState;
#define BB ((volatile BbState*)0x24048810u)
#define BB_FIL ((volatile u32*)0x24048840u)     /* FIL is 0x58 bytes on 1.6.1 */
#define BB_FIL_WORDS 24u
#define BB_LINE ((char*)0x240488a0u)
#define BB_LINE_BYTES 0x1a0u                       /* ends 24048A40, below T2 counters 24048A60 */
#define BKP ((volatile u32*)0x58004050u)
#define RTC_TR W((void*)0x58004000u,0)
#define RTC_DR W((void*)0x58004004u,0)
#define TICK_MS W((void*)0x3001fe2cu,0)
#define LABEL_SLOT 0x08131054u                     /* native version-string pointer (identity) */
#define F_OPEN NFN(0x08120148u,u32(*)(volatile void*,const char*,u32))
#define F_WRITE NFN(0x08120604u,u32(*)(volatile void*,const void*,u32,u32*))
#define F_CLOSE NFN(0x08120974u,u32(*)(volatile void*))
#define FA_APPEND_WRITE 0x32u                      /* FA_OPEN_APPEND | FA_WRITE */

/* Line templates: %d decimal, %x 8 hex digits, %s text (printable, <= 31
 * characters), %b BCD date-time; every other character is copied. */
#if BENTO_FW>=168
/* Run 22 (15 Nov: ONE file for testers): boot lines, crash lines (+ the last CPU window) and the CPU Log
   summaries (port/diag_ui.c) all go to \BENTO_DIAG.log; \BENTO_CRASHES.log is no longer written. */
BB_DATA static const char T_path[]="\\BENTO_DIAG.log",T_cpu[]="cpu gen=%d ms=%d project=\\Projects\\%s samples=%d min=%d avg=%d max=%d peak=%d peak_ms=%d types=%x bpm=%d motion=%d windows=",
 T_win[]="%d/%d/%d ",T_audio[]="audio late=+%d/%d gaps=+%d render_max_pct=%d ext_clock=%d\r\n" /* exp27: block= dropped (its M7 timer left the audio loop in exp21: always 0/0) */,T_last[]="crash_cpu gen=%d last_cpu=%d/%d/%d ms=%d\r\n",
#else
BB_DATA static const char T_path[]="\\BENTO_CRASHES.log",
#endif
 T_crash[]="%s gen=%d count=%d cause=%x core=%x pc=%x lr=%x bkp=",
 T_boot[]="boot gen=%d fw=%s rtc=%b-%b ms=%d count=%d state=%s\r\n",T_hex[]="0123456789abcdef",
 T_q[]="?",T_x[]="%x",T_k[]="kept",T_f[]="fresh",T_c[]="crash",T_r[]="record";

BB_TEXT2 static u32 bb_check(const BbState *s){return s->magic^s->gen^(s->logged*3u)^(s->flags<<24)^(s->fails<<28)^0xa5c3e17bu;}
/* Copy the state out of RAM; 1 only if magic and check word match. */
BB_TEXT2 static int bb_load(BbState *s){
 for(u32 i=0;i<sizeof(*s)/4u;i++)((u32*)s)[i]=((volatile u32*)BB)[i];
 return s->magic==BB_MAGIC&&s->check==bb_check(s);
}
BB_TEXT5 static void bb_store(BbState *s){
 s->check=bb_check(s);for(u32 i=0;i<sizeof(*s)/4u;i++)((volatile u32*)BB)[i]=((u32*)s)[i];
}

/* M4 startup (before the scheduler; RAM only). */
__attribute__((used,retain,section(".stepui"))) void bb_boot(void){
 BbState s;
 if(bb_load(&s)){s.gen=s.gen+1u?s.gen+1u:1u;s.flags|=BB_BOOT;}
 else{s.magic=BB_MAGIC;s.gen=1u;s.logged=0;s.flags=BB_BOOT|BB_FRESH;}
 s.fails=0;bb_store(&s);
 for(u32 i=0;i<8u;i++)((volatile u32*)0x24048a40u)[i]=0; /* exp7: the card request box of kick_ui.c (CardBox) */
}

BB_TEXT static u32 fmt(u32 n,const char *f,const u32 *a){
 char *p=BB_LINE;
 for(;*f&&n<BB_LINE_BYTES-40u;f++){
  if(*f!='%'){p[n++]=*f;continue;}
  char c=*++f;u32 v=*a++;
  if(c=='x')for(int i=28;i>=0;i-=4)p[n++]=T_hex[(v>>i)&15u];
  else if(c=='b')for(int i=20;i>=0;i-=4)p[n++]=T_hex[(v>>i)&15u];
  else if(c=='s')for(u32 i=0;i<31u;i++){char t=((const volatile char*)v)[i];if(t<32||t>126)break;p[n++]=t;}
  else{char t[10];u32 k=0;do{t[k++]=(char)('0'+v%10u);v/=10u;}while(v);while(k)p[n++]=t[--k];}
 }
 return n;
}
BB_TEXT4 static int bb_write(u32 n){u32 done=0;return !F_WRITE(BB_FIL,BB_LINE,n,&done)&&done==n;}
#if BENTO_FW>=168
__attribute__((noinline)) /* run 22: grew past the .mixstrip cave; main text (the pad filler may place it) */
#else
BB_TEXT3
#endif
static int crash_line(const BbState *s,u32 count){
 /* P168 exp3: pc is BKP[31]. The native fault recorder (cause 1..4) writes the stacked pc to [12] and [31];
  * the native watchdog recorder (cause 5, M4 08107AE8) writes only [31] (the interrupted pc), [8], [9], [16]
  * and [23]..[27] and leaves [4]..[7], [10]..[15] from the last fault: the old lines repeated a stale pc. */
 u32 a[7]={(u32)(s->flags&BB_FRESH?T_r:T_c),s->gen,count,BKP[25],BKP[27],BKP[31],BKP[11]};
 u32 n=fmt(0,T_crash,a);
 for(u32 i=0;i<32u;i++){u32 w=BKP[i];n=fmt(n,T_x,&w);BB_LINE[n++]=i==31u?'\r':',';}
 BB_LINE[n++]='\n';
#if BENTO_FW>=168
 /* run 22: a second short line with the last CPU Log window before the crash (the crash line itself fills the buffer) */
 int ok=bb_write(n);u32 ms,gen;extern u32 diag_last(u32*,u32*);u32 w=diag_last(&ms,&gen);
 if(ok&&w){u32 b[5]={gen,w&255u,w>>8&255u,w>>16&255u,ms};ok=bb_write(fmt(0,T_last,b));}
 return ok;
#else
 return bb_write(n);
#endif
}
BB_TEXT static int boot_line(const BbState *s,u32 count){
 /* Firmware label: the native version-string pointer, only inside bank 2. */
 u32 label=W((void*)LABEL_SLOT,0);if(label<0x08100000u||label>=0x081e0000u-12u /* exp12: a full image ends with the label (<= 11 bytes with its NUL) */)label=(u32)T_q;
 u32 tr=RTC_TR,dr=RTC_DR;
 u32 a[7]={s->gen,label,dr&0xff1f3fu,tr&0x3f7f7fu,TICK_MS,count,(u32)(s->flags&BB_FRESH?T_f:T_k)};
 return bb_write(fmt(0,T_boot,a));
}

/* P168 exp3 (boot -> crash -> boot cycles; the records are cause 5): the native M4 watchdog
 * monitor 081082F8 stops refreshing the hardware watchdog when the main thread has not reported for
 * 3332 ticks ("Main Timed Out") or the file thread for 6249 ("PcmThread Timed Out"); the record does
 * not say which. Just before the native recorder stores cause 5, both ages are put into BKP[22]
 * (unused by a cause 5 record): low half main thread, high half file thread, in monitor ticks.
 * Entered by b.w from 08107B56 (mov.w lr,#5) with r3 = 58004000, interrupts off. */
/* exp26 (coordinator: fu/te stayed 0 for 2.3 h while the snare tears): the M4's native LTDC IRQ (vector 88 -> 08101478 ->
 * HAL_LTDC_IRQHandler 08117AB2 in 1.6.8) takes the transfer-error / FIFO-underrun flags itself (IER bits 2/1 are set by the
 * native init): it clears ISR, disables that source, ORs hltdc->ErrorCode (+A4) and calls the error callback 081014DC,
 * which zeroes ErrorCode - so the CPU Log's ISR poll never saw the first error of each kind. The callback now comes here:
 * count TE (bit 0) / FU (bit 1) into 240487E8 / 240487EC (K16 clears that area at every boot), then zero it as stock. */
/* exp28 (coordinator: fu=1 at most per boot): the HAL IRQ handler switches the error's interrupt off (IER) before it calls
   us, so only the first TE / FU of a boot was ever counted. Switch it back on (TE: IER bit 2, FU: bit 1) unless 64 or more
   are still uncounted by the CPU Log tick (it takes the counts every frame), so a lasting underrun cannot become an
   interrupt storm; then the CPU Log's ISR poll counts at most one per frame, as before. */
__attribute__((used,retain)) void ltdc_error(void *h){
 volatile u32 *c=(volatile u32*)0x240487e8u,e=*(volatile u32*)((u8*)h+0xa4);c[0]+=e&1u;c[1]+=e>>1&1u;*(volatile u32*)((u8*)h+0xa4)=0;
 if(c[0]+c[1]<64u)*(volatile u32*)(W(h,0)+0x34u)|=(e&1u)<<2|(e&2u);
}
__attribute__((naked,used,retain)) void bb_watchdog(void){
 __asm__("push {r0,r1}\n ldr r0,=0x3000f624\n ldr r1,[r0,#8]\n ldr lr,[r0,#4]\n sub lr,r1,lr\n ldr r0,[r0]\n subs r1,r1,r0\n"
         "uxth lr,lr\n orr lr,lr,r1,lsl #16\n str lr,[r3,#0xa8]\n pop {r0,r1}\n mov lr,#5\n ldr pc,=(0x08107b5a+1)\n .ltorg\n");
}

#if BENTO_FW>=168
/* perf1: the profiler since the last summary, per-mille of the block budget (1,280,000 cycles = 2.67 ms): max =
   heaviest block, graph = average of all node processing, then one " vtable=average" per node class. Main text:
   bb_card's fixed cave has no room. Then the M7 restarts its sums. */
static __attribute__((noinline)) int prof_write(void){
 static const char T_prof[]="prof blocks=%d max=%d graph=%d",T_cls[]=" %x=%d";
 extern void *prof_arm(u32);volatile u32 *p=(volatile u32*)prof_arm(1);if(!p||!p[1])return 1;
 u32 q=p[1]*5u/4u+1u,c[3]={p[1],p[2]/1280u,((p[4]>>10)|(p[5]<<22))/q};u32 n=fmt(0,T_prof,c);
 for(u32 i=0;i<64u;i++){u32 v[2]={p[134+i],((p[6+2*i]>>10)|(p[7+2*i]<<22))/q};if(v[1])n=fmt(n,T_cls,v);}
 BB_LINE[n++]='\r';BB_LINE[n++]='\n';int ok=bb_write(n);prof_arm(3);return ok;
}
#endif
#if BENTO_FW>=168
/* ext loader (port/ext_ui.c): one line of its own, on the file thread (file_tick / ext_late), outside bb_card. */
__attribute__((noinline)) int bb_note(const char *f,const u32 *a){
 for(u32 i=0;i<BB_FIL_WORDS;i++)BB_FIL[i]=0;
 if(F_OPEN(BB_FIL,T_path,FA_APPEND_WRITE))return 0;
 int ok=bb_write(fmt(0,f,a));if(F_CLOSE(BB_FIL))ok=0;return ok;
}
#endif
/* After stock's own card work, UI task. Opens the file only when there is
 * something new; at most two failed attempts per boot. */
__attribute__((used,retain,section(".stepnote"))) void bb_card(void){
 BbState s;
 if(!bb_load(&s)||s.fails>=2u)return;
 u32 count=BKP[24];
 int crash=s.flags&BB_FRESH?count!=0:count!=s.logged;
#if BENTO_FW>=168
 u32 cpu[24],ring[12];extern int diag_summary(u32*,u32*);extern const char diag_err_fmt[];int windows=diag_summary(cpu,ring);
 if(!crash&&!(s.flags&BB_BOOT)&&windows<0)return;
#else
 if(!crash&&!(s.flags&BB_BOOT))return;
#endif
 for(u32 i=0;i<BB_FIL_WORDS;i++)BB_FIL[i]=0;
 int ok=!F_OPEN(BB_FIL,T_path,FA_APPEND_WRITE),opened=ok;
 if(ok&&crash&&(ok=crash_line(&s,count))){s.logged=count;if(!(s.flags&BB_BOOT))s.flags&=~BB_FRESH;}
 if(ok&&(s.flags&BB_BOOT)&&(ok=boot_line(&s,count)))s.flags&=~(BB_BOOT|BB_FRESH);
#if BENTO_FW>=168
 if(ok&&windows>=0){
  u32 a[13]={s.gen,cpu[9],cpu[10],cpu[0],cpu[1],cpu[2],cpu[3],cpu[4],cpu[5],cpu[6],cpu[7],cpu[8]};u32 n=fmt(0,T_cpu,a);
  for(int i=0;i<windows;i++){u32 w=ring[i],b[3]={w&255u,w>>8&255u,w>>16&255u};n=fmt(n,T_win,b);}
  if(BB_LINE[n-1]==' ')n--;n=fmt(n,diag_err_fmt,cpu+19);BB_LINE[n++]='\r';BB_LINE[n++]='\n';ok=bb_write(n);
  if(ok&&cpu[11])ok=bb_write(fmt(0,T_audio,cpu+12)); /* exp10 item 6: the stock audio counters of the period */
  if(ok)ok=prof_write(); /* perf1 */
 }
#endif
 if(opened&&F_CLOSE(BB_FIL))ok=0; /* only a file that was opened is closed */
 if(!ok)s.fails++;
 bb_store(&s);
#if BENTO_FW>=168
 {extern void ext_late(void);ext_late();} /* exp26: "ext: not reached by N ms" if the loader has not run yet */
#endif
}

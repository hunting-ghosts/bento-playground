/* exp39 (1 Dec 2026): code overlays, so the FX view pictures (fxpic.c) and Stepper's view code (berlin_view.c)
 * both fit in the 64 KB SRAM4 window. GPL-3.0-or-later. docs/ext/DESIGN.md exp39.
 *
 * Both only run while their own view is on screen (the FX pictures from hook 5 while the FX page paints; Stepper's
 * drawing, touches, encoders, pads and burger while the Stepper view is shown). Their code is linked at one address, the
 * slot at the top of SRAM4 (__slot..__slot_end, below the Undo gate word 3800FFFC), and shipped in
 * \Playground\ext_ovl.bin (build_ext.py writes it next to ext.bin). The file is read once on the file thread after
 * ext.bin loaded and only while no clip plays (the card streams samples then) into a buffer in the extension's SDRAM
 * .bss, and checked: magic "PGO1", size, CRC32, the CRC of the ext.bin it belongs to, the slot address and size, each
 * overlay's CRC. A bad or missing file: one BENTO_DIAG.log line "ovl: skipped code=C" (1 no file, 2 read error,
 * 3 bad header, 4 other ext.bin, 5 too big, 6 bad CRC) and the views behave as without the extension (stock FX page,
 * no Stepper tab). ovl_use() (UI thread, the only caller) copies an overlay from SDRAM into the slot when the slot holds
 * another one - no card access, so also while playing. All state lives outside the slot (resident .data/.bss, SDRAM);
 * resident code calls overlay code only through ovl_use() first (build_ext.py checks every branch / pointer into the
 * slot against the entry list). */
#include "ovl.h"
#define W(p,o) (*(volatile u32*)((u8*)(p)+(o)))
#define F_OPEN NFN(0x081204b4,u32(*)(void*,const char*,u32))
#define F_READ NFN(0x081207d0,u32(*)(void*,void*,u32,u32*))
#define F_WRITE NFN(0x08120970,u32(*)(void*,const void*,u32,u32*))
#define F_CLOSE NFN(0x08120ce0,u32(*)(void*))
#define SNPRINTF NFN(0x081890fa,int(*)(char*,u32,const char*,...))
#define OVL_CAP 0x1a000u   /* exp3m: 0x18000 -> 0x1A000 (nav2 overlay, SDRAM .bss 256 KB); exp3l: Testmodus ext_ovl.bin 91,628 B with nav2 + Ladder (0x16000 -> 0x18000, SDRAM .bss); exp54: + the Track FX page and the drum synth edit page (0x10000 -> 0x16000); exp52d: + Euclid freeze in the Steps / Seq / Euclid views (0xF000 -> 0x10000); exp51: + the Multisample dashboard graphs (0xE000 -> 0xF000, SDRAM .bss); exp43: + the Euclid rows overlay; exp44: + the melodic Steps cells; exp45: + the Seq view header; exp48: + the Arrange view */
extern u8 __slot[],__slot_end[];
u32 pg_crc32(const u8 *p,u32 n);int pg_playing(void);
static u8 buf[OVL_CAP] __attribute__((aligned(8)));   /* SDRAM (.bss) */
/* .bss (SDRAM, zeroed by init): the loaded image in SRAM4 stays as the file was (test_ext compares them) */
u32 ovl_state;          /* 0 to read, 1 loaded, 2 failed */
u32 ovl_cur;            /* the overlay in the slot */
const u8 *ovl_img[OVL_N];
u32 ovl_len[OVL_N];
int ovl_have(u32 id){return id<OVL_N&&ovl_len[id];}
/* exp45 (emulator: Stepper footer tap -> Seq view header -> another overlay copied over the running Stepper code): no
   swap while code of the slot is on the call stack (a Thumb return address into the slot in the 1 KB above sp) */
static int ovl_busy(void){u32 *sp;__asm__ volatile("mov %0,sp":"=r"(sp));u32 a=(u32)__slot,b=(u32)__slot_end;
 for(u32 i=0;i<256;i++){u32 w=sp[i];if((w&1u)&&w>a&&w<b)return 1;}return 0;}
extern u8 n2_busy;   /* nav2.c: its overlay code is running - no other overlay takes the slot */
/* scan = 0: ovl_use_top - without the stack scan, for callers never reached from overlay code (p171 Testmodus: the
   recorder's per-frame call, whose stale stack words gave false positives; nav2: nav2.c's hook 6 calls) */
static __attribute__((noinline)) int swap(u32 id,u32 scan){
 if(id==ovl_cur&&id)return 1;if(!ovl_have(id)||n2_busy)return 0;if(scan&&ovl_cur&&ovl_busy())return 0;
 u32 mq_t(void);void mq_add(u32,u32);u32 t0=mq_t();   /* exp3o: timed (Q_OVL) */
 ovl_cur=0;const u32 *s=(const u32*)ovl_img[id];u32 *d=(u32*)__slot,n=(ovl_len[id]+3u)/4u;
 u32 q=n>>2;n&=3u;   /* exp3o (emulator: the overlay copies were most of our per-frame M4 work on the SEQ pages, nav2 and the page's
    overlay take turns): four words per ldm / stm, then the rest word by word - never past the slot end */
 if(q)__asm__ volatile("1: ldmia %1!,{r3,r4,r5,r6}\n stmia %0!,{r3,r4,r5,r6}\n subs %2,%2,#1\n bne 1b":"+r"(d),"+r"(s),"+r"(q)::"r3","r4","r5","r6","memory","cc");
 for(u32 i=0;i<n;i++)d[i]=s[i];mq_add(4,t0);
 __asm__ volatile("dsb\n isb":::"memory");ovl_cur=id;return 1;
}
int ovl_use(u32 id){return swap(id,1);}
int ovl_use_top(u32 id){return swap(id,0);}
static const char ovl_path[]="\\Playground\\ext_ovl.bin",ovl_log[]="\\BENTO_DIAG.log";
static u32 load(void){
 u32 fil[22],got=0;for(u32 i=0;i<22;i++)fil[i]=0;
 if(F_OPEN(fil,ovl_path,1u))return 1u;
 u32 n=fil[4],r=fil[5]||n<32u?3u:n>OVL_CAP?5u:0;
 for(u32 o=0;!r&&o<n;o+=got){u32 k=n-o>512u?512u:n-o;if(F_READ(fil,buf+o,k,&got)||got!=k)r=2u;}
 F_CLOSE(fil);if(r)return r;
 u32 cnt=W(buf,28),slot=(u32)(__slot_end-__slot);
 if(W(buf,0)!=0x314f4750u||W(buf,4)!=1u||W(buf,8)!=n||cnt>OVL_N-1u||n<32u+16u*cnt)return 3u;   /* "PGO1" */
 if(pg_crc32(buf+16,n-16u)!=W(buf,12))return 6u;
 if(W(buf,16)!=W((void*)0x38000000u,12)||W(buf,20)!=(u32)__slot||W(buf,24)!=slot)return 4u;
 for(u32 i=0;i<cnt;i++){const u8 *e=buf+32+16*i;u32 id=W(e,0),off=W(e,4),len=W(e,8);
  if(!id||id>=OVL_N||off<32u+16u*cnt||(off&3u)||len>slot||off+len>n)return 3u;if(pg_crc32(buf+off,len)!=W(e,12))return 6u;}
 for(u32 i=0;i<cnt;i++){const u8 *e=buf+32+16*i;u32 id=W(e,0);ovl_img[id]=buf+W(e,4);__asm__ volatile("dsb":::"memory");ovl_len[id]=W(e,8);}
 return 0;
}
/* file thread, every pass after ext.bin loaded (playground.c poll_all) */
void ovl_poll(void){
 if(ovl_state||pg_playing())return;
 u32 c=load();ovl_state=c?2u:1u;
 char t[48];u32 fil[22],done=0;for(u32 i=0;i<22;i++)fil[i]=0;
 int k=c?SNPRINTF(t,sizeof(t),"ovl: skipped code=%d\r\n",(int)c):SNPRINTF(t,sizeof(t),"ovl: loaded %d bytes\r\n",(int)W(buf,8));
 if(!F_OPEN(fil,ovl_log,0x32u)){F_WRITE(fil,t,(u32)k,&done);F_CLOSE(fil);}
}
/* hook 5: the FX picture, only with its overlay in the slot (else the stock FX page) */
__attribute__((noinline)) void fx_picture(void*,void*,u32);
void ovl_fx_picture(void *g,void *ctx,u32 mod){if(ovl_use(OVL_FX))fx_picture(g,ctx,mod);}
/* exp54: hook 8 (port/ext_ui.c ext_pg): the Track FX page (ops 1..31, overlay OVL_TFX) and the drum synth edit page (ops 32..,
   OVL_DSY), moved out of the firmware image (6 Dec). Op 0: is the Track FX overlay there (no swap; fx_open asks). Every
   op answers 0 when its overlay is not available, which the firmware treats as "page not offered". */
__attribute__((noinline)) int tfx_o(u32,u32,u32,u32,u32);int nav2_o(u32,u32,u32,u32,u32);__attribute__((noinline)) int dsy_o(u32,u32,u32,u32,u32);
int pages(u32 op,u32 a,u32 b,u32 c,u32 d){
 if(!op)return ovl_have(OVL_TFX);
 if(op>=6&&op<32)return ovl_use(OVL_NAV)?nav2_o(op,a,b,c,d):0;   /* exp3m: nav2 has its own overlay (OVL_NAV) */
 if(op<32)return ovl_use(OVL_TFX)?tfx_o(op,a,b,c,d):0;   /* ops 1..5 Track FX (4/5 Ladder: EQ-point hit, registry), 6.. nav2 state (tests); nav2's own ops 4/5 call nav2_o directly */
#ifdef EXT_CHORD_OVL
 /* p171 session 9: ops 64..79 = the chord editor (chordedit.c, in the Chord overlay); 0 when it cannot be swapped in
    (the firmware then answers like the switched-off editor) */
 {extern int ced_o(u32,u32,u32,u32,u32);if(op>=64u&&op<80u)return ovl_use(OVL_CHD)?ced_o(op-64u,a,b,c,d):0;}
#endif
 return ovl_use(OVL_DSY)?dsy_o(op,a,b,c,d):0;
}

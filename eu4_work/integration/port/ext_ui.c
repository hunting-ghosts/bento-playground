/* Playground extension loader (M4, 1.6.8 only): code from the SD card, run from SRAM4. See docs/ext/DESIGN.md.
 *
 * This directory is not translated by tools/port/make_tree.py: every native address here is a 1.6.8 address. The
 * 1.6.1 build compiles an empty unit.
 *
 * Once per boot, on the native file thread (file_tick in kick_ui.c, every pass of its loop), after stock's first card
 * job has mounted the card (exp27, see ext_poll), \Playground\ext.bin is read into SRAM4 38000000..38010000 (64 KB, used by
 * no stock or Playground code; the M4 MPU region 7 maps it executable, port/ext_168.py). It is used only when:
 *   magic, format version, size (file size, <= 64 KB with its zeroed bss), CRC32 of the body, load address,
 *   hook count and every entry pointer (0, or Thumb inside the loaded image) are right, and the firmware it was linked
 *   against is this one: CRC32 of the first fw_len bytes of the application image (08040000..) = fw_crc.
 * Otherwise nothing of it is used. One line goes to \BENTO_DIAG.log either way ("ext: loaded N bytes at ADDR fr=0 at T
 * ms" or "ext: skipped code=C <meaning> fr=F at T ms": 1 no file, 2 read error, 3 bad header, 4 other firmware, 5 too
 * big, 6 bad CRC; F = FatFs result), and "ext: pending ..." at the boot flush if it has not finished by then.
 *
 * State word 24048A5C (the free last word of the card request box; bb_boot clears the box at every boot): low half 0
 * waiting, 1 loading, 2 loaded, 0x100 | code skipped; high bits see ext_poll. Resident code asks ext_hook(i): the extension's entry i, or 0 (absent),
 * so a stale image left in SRAM4 by an earlier boot is never called. Flash is never written. GPL-3.0-or-later. */
#include "../native_ids.h"
#include "../fx_shared.h"
#if BENTO_FW>=168
#define EXT_BASE 0x38000000u
#define EXT_MAX 0x10000u
#define EXT_MAGIC 0x31584750u       /* "PGX1" */
#define EXT_FORMAT 1u
#define EXT_HOOKS_MAX 16u
#define EXT_STATE (*(volatile u32*)0x24048a5cu)
#define EXT_LOADED 2u
#define FW_BASE 0x08040000u
#define FW_MAX (0x081e0000u-FW_BASE)  /* the application ends <= 081E0000 */
typedef struct {u32 magic,format,size,crc,fw_len,fw_crc,load,bss,count,init,hooks[];} ExtHeader;
#define HDR ((ExtHeader*)EXT_BASE)
#define F_OPEN NFN(0x081204b4,u32(*)(void*,const char*,u32))
#define F_READ NFN(0x081207d0,u32(*)(void*,void*,u32,u32*))
#define F_CLOSE NFN(0x08120ce0,u32(*)(void*))
static const char ext_path[]="\\Playground\\ext.bin",ext_ok[]="ext: loaded %d bytes at %x fr=%d at %d ms\r\n",ext_skip[]="ext: skipped code=%d %s fr=%d at %d ms\r\n";
/* CRC-32 (zlib: reflected 04C11DB7, init and final xor FFFFFFFF), four bits per step. */
static const u32 crc_nibble[16]={0x00000000u,0x1db71064u,0x3b6e20c8u,0x26d930acu,0x76dc4190u,0x6b6b51f4u,0x4db26158u,0x5005713cu,
 0xedb88320u,0xf00f9344u,0xd6d6a3e8u,0xcb61b38cu,0x9b64c2b0u,0x86d3d2d4u,0xa00ae278u,0xbdbdf21cu};
static u32 crc32(const u8 *p,u32 n){
 u32 c=~0u;while(n--){c^=*p++;c=c>>4^crc_nibble[c&15u];c=c>>4^crc_nibble[c&15u];}return ~c;
}
static int ext_entry(u32 f,u32 size){return !f||(f&1u&&f-1u>=EXT_BASE+sizeof(ExtHeader)&&f-1u<EXT_BASE+size);}
/* 0 = loaded and valid, else the skip code. */
static u32 ext_read(u32 *fr){
 u32 fil[22],size,got;for(u32 i=0;i<22u;i++)fil[i]=0;
 if((*fr=F_OPEN(fil,ext_path,1u)))return 1u;                 /* FA_READ */
 size=fil[4];u32 r=fil[5]||size<sizeof(ExtHeader)?3u:size>EXT_MAX?5u:0;
 /* Chunks below one sector: FatFs copies through its own (DMA-capable) sector window, never DMA into SRAM4. */
 for(u32 o=0;!r&&o<size;o+=got){u32 n=size-o>256u?256u:size-o;if((*fr=F_READ(fil,(u8*)EXT_BASE+o,n,&got))||got!=n)r=2u;}
 F_CLOSE(fil);if(r)return r;
 ExtHeader *h=HDR;
 if(h->magic!=EXT_MAGIC||h->format!=EXT_FORMAT||h->size!=size)return 3u;
 if(h->bss>EXT_MAX-size)return 5u;
 if(crc32((const u8*)&h->fw_len,size-16u)!=h->crc)return 6u;
 if(h->load!=EXT_BASE||h->count>EXT_HOOKS_MAX||sizeof(ExtHeader)+4u*h->count>size||!ext_entry(h->init,size))return 3u;
 for(u32 i=0;i<h->count;i++)if(!ext_entry(h->hooks[i],size))return 3u;
 if(h->fw_len>FW_MAX||crc32((const u8*)FW_BASE,h->fw_len)!=h->fw_crc)return 4u;
 for(u32 i=0;i<h->bss;i++)((volatile u8*)EXT_BASE)[size+i]=0;
 __asm__ volatile("dsb\n isb":::"memory");
 return 0;
}
void *ext_hook(u32 i);
/* exp27 (exp26 on hardware: not loaded, no "ext:" line at all; reproduced in the emulator once it models the device's
 * mount): nothing mounts the card at boot. f_mount (08120468) is called only by 0810768C, and that only by the card
 * manager's "ensure mounted" 08104068 (object 300010F4) inside stock's file jobs (0812B27C) or its remount 08107708.
 * The loader ran at the file thread's first pass, before stock's first card job: f_open = FR_NOT_ENABLED, "skipped
 * code=1", and its log line failed the same way; ext_late stayed silent for a finished state. Now:
 * - the loader waits until stock has used the card (card manager ok flag 30001109 = 300010F4+15, set by 08104068 after
 *   its test read; 60 s at the latest), and retries a failed open (other than "no file"/"no path") every 500 ms until
 *   60 s after boot;
 * - the state word keeps the FatFs result (bits 24..31), bit 16 = pending line written, bit 17 = final line written,
 *   bits 20..23 = failed final-line writes (at most 8, one per second; 240487F0 = time of the next try);
 * - ext_late (after the black box's boot lines) writes "ext: pending ..." if the loader has not finished, or the final
 *   line if it is still owed. */
#define EXT_AUX (*(volatile u32*)0x240487f0u)  /* K16 clears 24048000..24048800 at boot */
#define CARD_OK (*(volatile u8*)0x30001109u)
#define NOW W((void*)0x3001fe2cu,0)
#define EXT_DEADLINE 60000u
static const char ext_why[]="no file\0read error\0bad header\0other firmware\0too big\0bad CRC\0no SDRAM";
extern int bb_note(const char*,const u32*);
static void ext_final(void){
 u32 st=EXT_STATE,r=st&0xffu,now=NOW;const char *w=ext_why;
 for(u32 i=1;i<r;i++)while(*w++);
 u32 a[4]={st&0x100u?r:HDR->size,st&0x100u?(u32)w:EXT_BASE,st>>24,now};
 if(st&0x100u?bb_note(ext_skip,a):bb_note(ext_ok,a))st|=0x20000u;else{st+=0x100000u;EXT_AUX=now+1000u;}
 EXT_STATE=st;
}
/* File thread, every pass of its loop (file_tick): one load per boot, then hook 4. */
void ext_poll(void){
 u32 st=EXT_STATE,now=NOW;
 if((st&0xffffu)>=EXT_LOADED){
  if(!(st&0x20000u)&&(st>>20&15u)<8u&&now>=EXT_AUX)ext_final();
  void (*f)(void)=(void(*)(void))ext_hook(4);if(f)f();return;
 }
 if(now<EXT_AUX||(!CARD_OK&&now<EXT_DEADLINE))return;          /* stock has not mounted the card yet */
 EXT_STATE=(st&0x10000u)|1u;u32 fr=0,r=ext_read(&fr);st=(st&0x10000u)|(fr&255u)<<24;
 if(r==1u&&fr!=4u&&fr!=5u&&now<EXT_DEADLINE){EXT_STATE=st;EXT_AUX=now+500u;return;}  /* not ready: again */
 if(!r&&HDR->init)r=((u32(*)(void))HDR->init)();   /* exp38: init may refuse (7: no SDRAM for its working memory) */
 __asm__ volatile("dsb":::"memory");EXT_STATE=st|(r?0x100u|r:EXT_LOADED);ext_final();
}
/* Entry i of the loaded extension, or 0 (no extension, or it has no such entry). */
__attribute__((noinline)) void *ext_hook(u32 i){
 ExtHeader *h=HDR;return (EXT_STATE&0xffffu)==EXT_LOADED&&i<h->count?(void*)h->hooks[i]:0;
}
/* Settings footer title (perf_ui.c writes the firmware label there, <= 31 characters + NUL): hook 0 may append
 * ("Ext 1"). */
/* After the black box's card lines (bb_card, file thread, right after stock's own card work): every boot's log says
 * where the loader is: the final line if it is still owed, else once "ext: pending at T ms card=C fr=F". */
static const char ext_wait[]="ext: pending at %d ms card=%d fr=%d\r\n";
void ext_late(void){
 u32 st=EXT_STATE;
 if((st&0xffffu)>=EXT_LOADED){if(!(st&0x20000u))ext_final();return;}
 if(st&0x10000u)return;
 EXT_STATE=st|0x10000u;u32 a[3]={NOW,CARD_OK,st>>24};bb_note(ext_wait,a);
}
void ext_title(char *text){void (*f)(char*,u32)=(void(*)(char*,u32))ext_hook(0);if(f)f(text,32u);}
/* exp26 (Settings "Pad Edit" row of the extension, perf_ui.c): hook 1 may change the Settings rows (header record out,
 * after ours); hooks 2 / 3 may own a Settings key (get: value to *out, set: the new value), 1 = handled. Hook 4 runs on
 * the file thread at every idle pass (ext_poll), for the extension's own card work. */
void ext_settings_rows(void *out){void (*f)(void*)=(void(*)(void*))ext_hook(1);if(f)f(out);}
int ext_settings_get(u32 key,void *out){int (*f)(u32,void*)=(int(*)(u32,void*))ext_hook(2);return f&&f(key,out);}
int ext_settings_set(u32 key,int value){int (*f)(u32,int)=(int(*)(u32,int))ext_hook(3);return f?f(key,value):0;} /* 1 handled, 2 handled and the rows changed */
/* exp28 (approved: features move to the card to make flash room for the Drummer). Hook 5: the FX view pictures
 * (port/fxv_ui.c fxv_paint, after the native children and the track toggles). Hook 6: the Drummer, one entry
 * int drum(op, a, b), 0 when absent (tools/ext/port/ext_api.h lists the ops): 0 view shown?, 1 every frame (seq_toolbar),
 * 2 step view tick (v, ctx), 3 step view paint (v, ctx; 1 = drawn), 4 M7 record (code | index << 16, record; 1 = taken),
 * 5 step view event (v, event; 1 = taken), 6 track save (object, params), 7 track load (node, object), 8 SEQ burger
 * (menu), 9 view on/off (v, on; 1 = shown), 10 present?, 11 track settings moved to another handle (from, to; track_adopt), 12 (exp29) the Select footer label
 * of the Drummer view ("Store" / "Back", a string in the extension) or 0 (step_lock_ui.c drum_seq_layout); 13 test
 * values; (exp32) 14 / 15 / 16 step view touch takes / down / up (v, point; 1 = the Drummer's). */
void ext_fx_picture(void *g,void *ctx,u32 mod){void (*f)(void*,void*,u32)=(void(*)(void*,void*,u32))ext_hook(5);if(f)f(g,ctx,mod);}
int ext_ui(u32 op,u32 a,u32 b,u32 c,u32 d){int (*f)(u32,u32,u32,u32,u32)=(int(*)(u32,u32,u32,u32,u32))ext_hook(7);return f?f(op,a,b,c,d):0;} /* exp30: tools/ext/port/seqview.c */
/* exp54 (6 Dec: flash room for the 1.7.1 port): hook 8 = the Track FX page and the drum synth edit page, whose
 * drawing and layout code moved out of the image into two code overlays (tools/ext/port/trackfx.c, drumsyn.c). Op 0: is
 * the Track FX overlay there (no swap); every other op answers 0 without the extension or its overlay, which the resident callers treat as
 * "page not offered" (Track FX does not open, a drum synth pad shows the native sample page). */
__attribute__((noinline)) int ext_pg(u32 op,u32 a,u32 b,u32 c,u32 d){int (*f)(u32,u32,u32,u32,u32)=(int(*)(u32,u32,u32,u32,u32))ext_hook(8);return f?f(op,a,b,c,d):0;}
__attribute__((noinline)) int ext_drum(u32 op,u32 a,u32 b){int (*f)(u32,u32,u32)=(int(*)(u32,u32,u32))ext_hook(6);return f?f(op,a,b):0;}
/* Step view (page 27, vtable 081A171C) slot 0: the native tick, then the Drummer's (port/ext_168.py). */
__attribute__((used)) void drum_view_tick(void *v,void *ctx){NFN(0x0815eed8,void(*)(void*,void*))(v,ctx);ext_drum(2,(u32)v,(u32)ctx);}
/* exp32: step view slots 7 (takes a touch itself), 4 (down) and 6 (up): while the Drummer view is shown (its cells and
   encoder row are hidden, so natively no touch reaches anything there) the view takes touches and the Drummer gets them
   (ops 14 / 15 / 16: a tap on the Fill cell); otherwise native (takes 0, native down / up). */
__attribute__((used)) int drum_view_takes(void *v){return ext_drum(14,(u32)v,0);}
__attribute__((used)) void drum_view_down(void *v,void *pt,u32 id){if(!ext_drum(15,(u32)v,(u32)pt))NFN(0x0815f048,void(*)(void*,void*,u32))(v,pt,id);}
__attribute__((used)) void drum_view_up(void *v,void *pt,u32 id){if(!ext_drum(16,(u32)v,(u32)pt))NFN(0x0815f1f0,void(*)(void*,void*,u32))(v,pt,id);}
/* exp28: the native bulk note delete (081386B0) takes an Undo snapshot of the clip first (bl 08134D38 at 081386E6). While the
 * Drummer writes the next bar it sets the word below to 'DRMW' (SRAM4, last word: never part of the extension image or its
 * bss, build_ext.py), so its writes leave the maintainer's Undo alone; any other value = the native snapshot as before. */
__attribute__((used)) void undo_gate(void *m,void *seq){if(*(volatile u32*)0x3800fffcu==0x574d5244u)return;NFN(0x08134d38,void(*)(void*,void*))(m,seq);}
#endif

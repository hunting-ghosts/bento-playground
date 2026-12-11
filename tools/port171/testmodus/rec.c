/* Testmodus (test recorder) for the 1.7.1 Playground extension (decision, 7 Dec 2026). docs/port-1.7.1/TESTMODUS.md.
 * GPL-3.0-or-later.
 *
 * This file lives in tools/port171/ and is NOT translated by make_tree171: every native address here is a 1.7.1 address
 * (stock 565ae126..., unchanged by our image writes). build_ext.py links it into ext.bin only with EXT_DEFINES TESTMODUS.
 *
 * What it records, into \Playground\Testlog\NNNN\ (a new folder NNNN = 0001.. per boot, never overwritten):
 *   events.csv      ms since boot, event, page, CPU, three detail columns; once per second a status line
 *   NNNN_<page>.bmp screenshots (pixel-exact copies of the shown frame buffer, 8 bit RLE8 BMP in screen orientation)
 * Settings "Testmodus" (Date and Time row, last cell): Aus | Taste | Taste+Seite | Taste+10s (pads.txt "rekorder N").
 *
 * Threads: everything that looks at the UI runs on the UI thread, every frame (drum op 1 -> playground.c session_tick ->
 * tst_frame), from the code overlay OVL_TST (ovl_use; only entered when there is something to do). Card writes run only
 * on the file thread (playground.c poll_all -> tst_poll, resident), in small pieces. Between them: one ring buffer in
 * SDRAM (native bump heap, allocated once when the Testmodus is first on); when it is full, the record is dropped and
 * counted ("drop" in the next status line). Nothing here runs on the audio core or blocks the UI on the card.
 *
 * 1.7.1 screen (docs/port-1.7.1/TESTMODUS.md "Bildschirm"): display object 30000EB8, layer counter +70, surfaces +78 / +88
 * ({address, width, height, ...}); the swap 0810158C shows +78 when the counter was even and counts up, so the SHOWN
 * surface is +78 while the counter is odd, +88 while it is even. 1 byte per pixel: high nibble alpha, low nibble index
 * into the 16 colours at 30000004. Memory 1280 rows of 480 bytes; glass[Y][X] = fb[(1279-X)*480 + Y]. */
#include "ext_api.h"
#include "ovl.h"
int ovl_use_top(u32 id);extern u32 ovl_cur;   /* ovl.c: the overlay in the slot */   /* ovl.c (TESTMODUS): ovl_use for a caller never reached from overlay code */
#define W(p,o) (*(volatile u32*)((u8*)(p)+(o)))
#define H(p,o) (*(volatile u16*)((u8*)(p)+(o)))
#define B(p,o) (*(volatile u8*)((u8*)(p)+(o)))
#define NOW (*(volatile u32*)0x3002042cu)
#define F_OPEN NFN(0x081223ac,u32(*)(void*,const char*,u32))
#define F_WRITE NFN(0x08122868,u32(*)(void*,const void*,u32,u32*))
#define F_CLOSE NFN(0x08122bd8,u32(*)(void*))
#define F_MKDIR NFN(0x081233b6,u32(*)(const char*))
#define SNPRINTF NFN(0x081955be,int(*)(char*,u32,const char*,...))
#define ALLOC NFN(0x08104e70,u32(*)(u32))
#define HEAP_END (*(volatile u32*)0x3000004cu)
#define HEAP_PTR (*(volatile u32*)0x30000050u)
#define MODEL ((void*)0x30025ae0u)
#define ROOT ((u8*)0x30037248u)       /* app root header: +210 full repaint, +285 title text */
#define APPVIEW ((u8*)0x30037248u)    /* +2C = the shown view */
#define GFX ((u8*)0x30000eb8u)
#define CLUT ((volatile u32*)0x30000004u)
#define SHMP (*(volatile u32*)0x3000fc50u)
#define TOUCH ((volatile u8*)0x300193d8u) /* the UI task's touch record (08101D20 reads it each frame): u16 count, i16 x, i16 y-from-bottom */
#define CPU_FIGURE NFN(0x0813c930,int(*)(void*))
#define SETTINGS NFN(0x08138508,int(*)(void*,u32*))
#define GETP NFN(0x08137610,int(*)(void*,void*,u32,void*))
#define SELTRACK() (NFN(0x08130cc8,u32(*)(void*,u32))((u8*)MODEL+4,0x131)&7u)   /* exp3q: the model's selected track (property 131 of the project node, as nav2.c); the old PROJECT 300322C0 (handle 0x101) always gave 0 */
#define VERSION_PTR (*(const char*const*)0x0813442cu)
#define M7ST ((volatile u32*)0x2404a720u)   /* m7core loader status: 'M7ST', state, code (m7x.c M7X_CORE) */
#define AUDIO ((volatile u32*)0x240419c0u)  /* M7 copy of the stock audio counters: 'AUD1', late, gaps, max cycles */
#define DWT_CYC (*(volatile u32*)0xe0001004u)

#define TQ_MAGIC 0x31515354u   /* "TSQ1" */
#define RING 0x80000u          /* 512 KB ring in SDRAM (256 / 128 KB when the heap is short, else SMALL in .bss) */
#define SMALL 0x4000u          /* exp3d2: the last resort, events only (a photo needs >= 128 KB of room) */
#define MARGIN 0x100000u       /* the native heap keeps at least 1 MB after our allocation */
#define CAP (200u<<20)         /* at most 200 MB per session folder */
#define CHUNK 4096u            /* card bytes per file-thread pass (1 KB while a clip plays) */
#define COMBO_A 9u             /* hold RIGHT ... */
#define COMBO_B 0u             /* ... and press LEFT: the photo is taken 150 ms after both are released (exp3f, TESTMODUS.md
                                  "Tastenkombination": since exp3e no pair is a no-op; Right then Left cancel out on 12 of 13 pages) */

/* One record in the ring: header (32 B), data, 4-aligned. len 0 = wrap to the start of the ring. */
typedef struct {u32 len,dlen,mode;char name[20];} Rec;
typedef struct {
 u32 magic,size;u8 *buf;volatile u32 wr,rd;   /* ring: UI thread writes wr, file thread writes rd */
 u32 sess,open,off,err,fr;                    /* file thread: session number (0 = folder not made yet), open record */
 volatile u32 written;                        /* bytes on the card this session */
 u32 fil[22];
 char path[64];                               /* "\Playground\Testlog\0000\" + name */
} Q;

/* ---------------- resident: file thread ---------------- */
Q *tst_q;                 /* set once by the overlay (UI thread), after the ring is made */
u32 tst_mode;             /* Settings: 0 Aus, 1 Taste, 2 Taste + Seitenwechsel, 3 Taste + alle 10 s */
u32 tst_src;              /* exp3d2: where the boot value came from: 1 pads.txt, 2 \Playground\testmodus.on */
int pg_playing(void);   /* playground.c: a clip plays (the M7's play positions moved within 1.2 s) */
/* One piece of the oldest record per pass. The first record of a boot makes \Playground, \Playground\Testlog and the
   first free \Playground\Testlog\NNNN (q->path holds the template "\Playground\Testlog\0000\"). */
__attribute__((noinline)) void tst_poll(void){
 Q *q=tst_q;if(!q)return;u32 r=q->rd,e=0,done=0;if(r==q->wr)return;
 Rec *h=(Rec*)(q->buf+r);if(!h->len){q->rd=0;return;}
 char *p=q->path;
 if(!q->open){
  if(!q->sess&&h->name[0]!='\\'){   /* exp3d2: a BENTO_DIAG.log line does not wait for (or fail with) the session folder */
   for(u32 i=11;i<=19;i+=8){p[i]=0;F_MKDIR(p);p[i]='\\';}
   do{u32 v=++q->sess;for(u32 i=23;i>=20;i--){p[i]=(char)('0'+v%10u);v/=10u;}p[24]=0;e=F_MKDIR(p);p[24]='\\';}while(e==8u&&q->sess<9999u);
   if(e){q->sess=0;e|=0x200u;goto bad;}   /* 0x200: f_mkdir */
  }
  for(u32 i=0;i<20;i++)p[25+i]=h->name[i];
  if((e=F_OPEN(q->fil,h->name[0]=='\\'?h->name:p,h->mode))){e|=0x400u;goto bad;}q->open=1;   /* 0x400: f_open */   /* "\..." = a path of its own (BENTO_DIAG.log) */
 }
 /* exp3h3 (hardware exp3h2: 8 of 38 photos 0 bytes, err=8/101 = FR_DISK_ERR in f_write): pieces below one sector, so
    FatFs copies them through its own sector window (the path every stock and ext.bin small write takes) and never
    hands our SDRAM buffer to the SD DMA as a multi-sector write (ext_ui.c reads the same way). f_close is checked. */
 {u32 n=h->dlen-q->off,c=pg_playing()?1024u:CHUNK;if(n>c)n=c;
  while(n){u32 k=n>256u?256u:n;
   if((e=F_WRITE(q->fil,(u8*)(h+1)+q->off,k,&done))||done!=k){F_CLOSE(q->fil);e|=0x100u;goto bad;}
   q->off+=k;q->written+=k;n-=k;}
  if(q->off<h->dlen)return;}
 if((e=F_CLOSE(q->fil))){e|=0x800u;goto bad;}goto next;   /* 0x800: f_close (size/date in the folder entry) */
 bad:q->fr=e;q->err++;
 next:q->open=0;q->off=0;__asm__ volatile("dmb":::"memory");q->rd=r+h->len;
}

/* ---------------- resident: UI thread, every frame (cheap checks; the overlay only when there is work) ---------------- */
typedef struct {u32 ring,touch,page,view,due,hint,cap,frames,last,gap,on;} Seen;   /* what the overlay saw last; due = when it wants to run again */
Seen tst_seen;
__attribute__((noinline)) void tst_frame_o(void);
void tst_frame(void){
 Seen *s=&tst_seen;u32 shm=SHMP;
 if(!tst_mode&&!s->hint&&!s->on)return;
 {u32 now=NOW,g=now-s->last;s->last=now;s->frames++;if(g>s->gap)s->gap=g;}   /* our own measure of the UI loop */
 if(tst_q&&shm&&W(shm,0x21a0)==s->ring&&H(TOUCH,0)==s->touch&&B(MODEL,0x12c)==s->page&&W(APPVIEW,0x2c)==s->view
    &&(int)(NOW-s->due)<0&&!s->hint)return;
 /* p171 s17 (hardware exp3j, guided run: taps that need an overlay - Seq Len, the note encoders, Settings rows, the
    sample page - often did nothing): the guided run drew every frame and left OVL_TST in the slot, so the page's own
    overlay had to be swapped back in on every use, and ovl_use refuses a swap when an old return address into the slot
    is still on the stack (stale words of OVL_TST's own frames; emulator: 5 refusals in 4 short gestures). The overlay
    that was there before is put back at once (nothing of OVL_TST is on the stack here), so the page finds its own. */
 {u32 prev=ovl_cur;if(ovl_use_top(OVL_TST)){tst_frame_o();if(prev&&prev!=OVL_TST)ovl_use_top(prev);}}
}

/* ---------------- overlay OVL_TST: UI thread ---------------- */
#pragma clang section text=".ovl.tst" rodata=".ovl.tst.ro"
#pragma clang attribute push (__attribute__((target("long-calls"))), apply_to=function)
typedef struct {
 u32 ring_rd,touch_down,tx,ty,page,view,shots,drops,cyc_max,cap_cyc,
     held,root,playing,m7st,ovl,lines,shot_bytes,pending_page_at,status,shot_at,mode,touch_ok,clean_at,repaint,errs,capped,dropped,dash,last_fr,armed,failed,len_csv,codes[8],pos_sum,pos_at;
 u32 len;char text[2048];
} St;
static St st_mem;   /* .bss (SDRAM): zeroed at extension init */
enum {E_START,E_KEY_DOWN,E_KEY_UP,E_ENCODER,E_PLAY,E_STOP,E_TOUCH_DOWN,E_TOUCH_UP,E_PAGE,E_PROJECT_LOAD,E_M7CORE,E_OVERLAYS,E_SHOT,E_SHOT_WHY,E_SHOT_FAIL,E_SHOT_DROP,E_SHOT_CAP,E_RING_LOST,E_MODE,E_RING_CODE};
static const char ev_names[][13]={"start","key_down","key_up","encoder","play","stop","touch_down","touch_up","page","project_load","m7core","overlays","shot","shot_why","shot_fail","shot_drop","shot_cap","ring_lost","mode","ring_code"};
static const char f_line[]="%d,%s,%02x,%d,%s,%d,%d\r\n",f_shot[]="%04d_%02x.bmp",f_clut[]=",%08x",f_audio[]=" audio=%d/%d/%d",s_diag[]="|BENTO_DIAG.log",   /* "|" -> "\\" at use: an identical literal would be merged with the resident copies (LTO) */
 d_on[]="test: on at %d ms mode=%d ring=%dkb heap=%d src=%d\r\n",d_mode[]="test: mode at %d ms %d -> %d (Settings)\r\n",
 d_err[]="test: card error at %d ms count=%d fr=%x (100 write, 200 mkdir, 400 open, 800 close) %d %d\r\n",d_cap[]="test: 200 MB reached at %d ms (session full, no more lines)\r\n",d_drop[]="test: photo dropped at %d ms n=%d ring=%dkb\r\n",d_fail[]="test: photo failed at %d ms surface addr=%x wh=%x fmt=%x count=%x\r\n",s_csv[]="events.csv",s_none[]="none",s_loaded[]="loaded",s_failed[]="failed",
 s_key[]="key",s_pg[]="page",s_10s[]="10s",s_empty[]="",s_q[]="?",s_tpl[]="\\Playground\\Testlog\\0000\\",s_cols[]="\r\nms,event,page,cpu,a,b,c\r\n",
 f_head[]="# Bento Playground Testlog 1\r\n# firmware,%s\r\n# image_crc32,%08x,%d\r\n# ext_crc32,%08x\r\n# clut",
 f_status[]="%d,status,%02x,%d,play=%d/%d bpm=%d track=%d,fps=%d gap=%d q=%d%%,drop=%d err=%d/%x card=%dkb rec=%d";
static const char key_names[16][7]={"Left","Up","Tracks","Launch","Song","Mixer","FX","Proj","Down","Right","Inst","Seq","B12","B13","Stop","Play"};
static u32 str(char *d,const char *s){u32 n=0;while(s[n]){d[n]=s[n];n++;}return n;}
/* one CSV line: ms,event,page,cpu,a,b,c */
static void flush(St *t,Q *q);
static void line(St *t,u32 ev,const char *a,int b,int c){
 if(t->len>sizeof(t->text)-160u){Q *q=tst_q;if(q)flush(t,q);if(t->len>sizeof(t->text)-160u){t->drops++;return;}}   /* exp3h2: flush first (encoder bursts) */
 u32 cpu=(u32)CPU_FIGURE(MODEL);
 int n=SNPRINTF(t->text+t->len,160,f_line,(int)NOW,ev_names[ev],(u32)B(MODEL,0x12c),(int)cpu,a?a:s_empty,b,c);
 if(n>0&&n<160)t->len+=(u32)n;t->lines++;
}
/* a free contiguous stretch of at least need bytes at the ring's write position (a wrap marker when the end is too short) */
static Rec *reserve(Q *q,u32 need,u32 *room){
 u32 w=q->wr,r=q->rd,end;need=(need+sizeof(Rec)+3u)&~3u;
 if(w>=r){end=q->size;if(end-w<need+4u){if(r<=need+4u)return 0;((Rec*)(q->buf+w))->len=0;__asm__ volatile("dmb":::"memory");q->wr=w=0;end=r-4u;}else end-=4u;}
 else end=r-4u;
 if(end<w||end-w<need)return 0;*room=end-w-sizeof(Rec);return (Rec*)(q->buf+w);
}
static void commit(Q *q,Rec *h,u32 dlen,u32 mode,const char *name){
 h->dlen=dlen;h->mode=mode;u32 i=0;for(;i<19u&&name[i];i++)h->name[i]=name[i];h->name[i]=0;
 h->len=(sizeof(Rec)+dlen+3u)&~3u;__asm__ volatile("dmb":::"memory");q->wr=(u32)((u8*)h-q->buf)+h->len;
}
/* exp3h2 (hardware: bytes lost / doubled inside events.csv, e.g. "encod21", "189054,54,encoder"): f_write sends whole
   sectors straight from the caller's buffer to the SD DMA; when the file position and our buffer address differed mod 4,
   that buffer address was not word-aligned and 1-3 bytes shifted. Every events.csv record is now a multiple of 4 bytes
   (leading spaces on its first line), so file size and buffer address stay aligned together (photos: new files, data
   word-aligned from position 0). */
static u32 pad4(char *d,u32 n){u32 p=(4u-(n&3u))&3u;if(!p)return n;for(u32 i=n;i-->0;)d[i+p]=d[i];for(u32 i=0;i<p;i++)d[i]=' ';return n+p;}
static void flush(St *t,Q *q){
 if(!t->len)return;u32 room=0;
 if(q->written>CAP){t->len=0;return;}
 t->len=pad4(t->text,t->len);
 Rec *h=reserve(q,t->len,&room);if(!h){t->drops++;t->len=0;return;}
 for(u32 i=0;i<t->len;i++)((u8*)(h+1))[i]=(u8)t->text[i];
 commit(q,h,t->len,0x32u,s_csv);t->len=0;                 /* FA_OPEN_APPEND | FA_WRITE */
}
/* exp3d2 (hardware: "Testmodus geht immer wieder aus"): exp3d switched the Testmodus OFF without a word when the
   native heap had less than 512 KB + 2 MB left (projects with many samples). Now the ring takes what the heap can give
   (512 / 256 / 128 KB, 1 MB stays for the firmware), else a 16 KB ring in our own .bss (events, no photos); the
   Testmodus never switches itself off, and BENTO_DIAG.log says what it got ("test: on ..."). */
static Q q_mem;static u8 small_ring[SMALL] __attribute__((aligned(8)));
/* one line for \BENTO_DIAG.log (written by the file thread like every record) */
static void diag(Q *q,const char *f,int a,int b,int c,int d){
 char l[96];int n=SNPRINTF(l,sizeof l,f,(int)NOW,a,b,c,d);u32 room=0;if(n<=0)return;Rec *h=reserve(q,(u32)n,&room);if(!h)return;
 for(int i=0;i<n;i++)((u8*)(h+1))[i]=(u8)l[i];char nm[16];for(u32 i=0;i<16u;i++)nm[i]=s_diag[i];nm[0]='\\';commit(q,h,(u32)n,0x32u,nm);
}
static Q *make(St *t,u32 *heap){
 Q *q=&q_mem;u8 *z=(u8*)q;for(u32 i=0;i<sizeof(Q);i++)z[i]=0;
 q->buf=small_ring;q->size=SMALL;*heap=0;
 for(u32 sz=RING;sz>=0x20000u;sz>>=1){u32 cur=HEAP_PTR,end=HEAP_END;
  if(cur<0xc0000000u||end>0xc8000000u||cur>end||end-cur<sz+64u+MARGIN)continue;
  u32 a=ALLOC(sz+64u);if(a!=cur)break;q->buf=(u8*)((a+31u)&~31u);q->size=sz;*heap=1;break;}
 str(q->path,s_tpl);q->magic=TQ_MAGIC;
 /* the session header: first record, a new file */
 const char *label=VERSION_PTR;if((u32)label<0x08040000u||(u32)label>=0x081e0000u)label=s_q;
 int n=SNPRINTF(t->text,600,f_head,
  label,W((void*)0x38000000u,20),W((void*)0x38000000u,16),W((void*)0x38000000u,12));
 for(u32 i=0;i<16u;i++)n+=SNPRINTF(t->text+n,16,f_clut,CLUT[i]);
 n+=str(t->text+n,s_cols);
 {u32 p=(4u-((u32)n&3u))&3u,at=28u;   /* exp3h2: pad to 4 bytes with spaces after "# Bento Playground Testlog 1" */
  for(int i=n;i-->(int)at;)t->text[i+(int)p]=t->text[i];for(u32 i=0;i<p;i++)t->text[at+i]=' ';n+=(int)p;}
 u32 room=0;Rec *h=reserve(q,(u32)n,&room);if(h){for(int i=0;i<n;i++)((u8*)(h+1))[i]=(u8)t->text[i];
 commit(q,h,(u32)n,0x06u,s_csv);}                        /* FA_CREATE_NEW | FA_WRITE */
 __asm__ volatile("dmb":::"memory");tst_q=q;return q;
}
/* the shown surface (see the top of the file), 0 if it does not look like the 480 x 1280 byte panel */
/* exp3h2 (hardware: every photo shot_fail): a surface is {u32 address, u16 width +4, u16 height +6, ..., u8 format +C}
   (native surface init 08170BC2: strh w,[+4]; strh h,[+6]); exp3h compared the 32-bit word +4 with 480 and +8 with 1280,
   and the emulator tests filled the surface the same wrong way. Now as the firmware, and the emulator copies the native
   surface the driver gets. */
static u8 *shown_s(void){return GFX+((W(GFX,0x70)&1u)?0x78u:0x88u);}
static const u8 *shown(void){
 u8 *s=shown_s();u32 a=W(s,0);
 if(H(s,4)!=480u||H(s,6)!=1280u||a<0xc0000000u||a>=0xc8000000u||(a&3u))return 0;return (const u8*)a;
}
/* RLE8, encoded runs only (count, index): four screen rows at once from the 32-bit words of one frame buffer column
   pass (the M4 has no data cache: every SDRAM read counts), with a fast path for words equal to the previous one (flat
   areas). Each row gets its own stretch of the record (at most 2 bytes per pixel), compacted after the four are done. */
static u8 *put_run(u8 *p,u32 v,u32 c){while(c>255u){p[0]=255u;p[1]=(u8)v;p+=2;c-=255u;}if(c){p[0]=(u8)c;p[1]=(u8)v;p+=2;}return p;}
#define ROWMAX (2u*1280u+4u)
static u32 four_rows(const u8 *col,u8 *o){
 u8 *p[4],*st[4];u32 v[4],c[4],pw=*(const volatile u32*)col,n=1;
 for(u32 j=0;j<4u;j++){st[j]=p[j]=o+(3u-j)*ROWMAX;v[j]=pw>>(8u*j)&255u;c[j]=0;}
 const volatile u32 *q=(const volatile u32*)col,*end=q-1280u*120u;
 for(;;){
  q-=120;u32 w=q==end?~pw:*q;               /* 480 bytes = 120 words per frame buffer row; past the last column: flush */
  if(w==pw){n++;continue;}
  for(u32 j=0;j<4u;j++){u32 b=pw>>(8u*j)&255u;if(b==v[j])c[j]+=n;else{p[j]=put_run(p[j],v[j],c[j]);v[j]=b;c[j]=n;}}
  if(q==end)break;pw=w;n=1;
 }
 u8 *d=o;
 for(int j=3;j>=0;j--){p[j]=put_run(p[j],v[j],c[j]);p[j][0]=0;p[j][1]=0;p[j]+=2;for(u8 *q=st[j];q<p[j];)*d++=*q++;}
 return (u32)(d-o);
}
static void put32(u8 *p,u32 v){p[0]=(u8)v;p[1]=(u8)(v>>8);p[2]=(u8)(v>>16);p[3]=(u8)(v>>24);}
/* exp3d2: a photo that could not be taken shows "Foto ----" (hint) and the first one of a session goes to BENTO_DIAG.log */
static void drop_note(St *t,Q *q,u32 n){t->dash=1;if(!t->dropped){t->dropped=1;diag(q,d_drop,(int)n,(int)(q->size>>10),0,0);}}
/* one screenshot of the shown frame buffer -> a record "NNNN_<page>.bmp" */
static void shot(St *t,Q *q,const char *why){
 const u8 *fb=shown();
 if(!fb){u8 *sf=shown_s();line(t,E_SHOT_FAIL,why,(int)W(sf,0),(int)W(sf,4));   /* b = address, c = height<<16 | width */
  if(!t->failed){t->failed=1;diag(q,d_fail,(int)W(sf,0),(int)W(sf,4),(int)W(sf,12),(int)W(GFX,0x70));}return;}
 u32 c0=DWT_CYC,room=0,n=t->shots+1u;
 if(q->written>CAP){line(t,E_SHOT_CAP,why,(int)n,0);return;}
 flush(t,q);
 Rec *h=reserve(q,0x20000u,&room);if(!h){t->drops++;line(t,E_SHOT_DROP,why,(int)n,0);drop_note(t,q,n);return;}
 u8 *o=(u8*)(h+1);u32 k=1078u;
 for(u32 i=0;i<1078u;i++)o[i]=0;
 o[0]='B';o[1]='M';put32(o+10,1078u);put32(o+14,40u);put32(o+18,1280u);put32(o+22,480u);o[26]=1;o[28]=8;put32(o+30,1u);
 put32(o+38,2835u);put32(o+42,2835u);put32(o+46,256u);
 for(u32 i=0;i<256u;i++){u32 c=CLUT[i&15u],a=i>>4;o[54+4*i]=(u8)((c&255u)*a/15u);o[55+4*i]=(u8)((c>>8&255u)*a/15u);o[56+4*i]=(u8)((c>>16&255u)*a/15u);}
 for(int yb=476;yb>=0;yb-=4){
  if(k+4u*ROWMAX+2u>room){t->drops++;line(t,E_SHOT_DROP,why,(int)n,1);drop_note(t,q,n);return;}
  k+=four_rows(fb+1279u*480u+(u32)yb,o+k);
 }
 o[k-2]=0;o[k-1]=1;                                              /* the last end-of-line becomes end-of-bitmap */
 put32(o+2,k);put32(o+34,k-1078u);
 char name[20];SNPRINTF(name,20,f_shot,(int)n,(u32)B(MODEL,0x12c));
 commit(q,h,k,0x06u,name);t->shots=n;t->dash=0;
 u32 cyc=DWT_CYC-c0;t->cap_cyc=cyc;t->shot_bytes=k;
 line(t,E_SHOT,name,(int)k,(int)cyc);line(t,E_SHOT_WHY,why,(int)n,0);
}
/* exp3h3 (hardware exp3h2: a "shadow" top right): the hint is OFF. It was drawn into the shown buffer and removed by a
   full repaint request, but 1.7.1 does not redraw that corner in both buffers, so remains stayed above the header.
   Nothing of the recorder writes into the frame buffers any more; the photo count is in events.csv / the status line.
   The code below is kept (unused, dropped by the linker) in case a safe drawing path is found.
   "Foto NNNN" in the top right corner of the shown buffer (drawn after the capture; 5x7 font, 3x) */
static const u8 glyph[14][7]={{14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},{31,2,4,2,1,17,14},{2,6,10,18,31,2,2},
 {31,16,30,1,1,17,14},{6,8,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},{14,17,17,15,1,2,12},
 {31,16,16,30,16,16,16},{0,0,14,17,17,17,14},{8,8,28,8,8,9,6},{0,0,0,31,0,0,0}};   /* 0-9 F o t - */
static void hint(u32 n){
 u8 *fb=(u8*)shown();if(!fb)return;
 u8 g[9]={10,11,12,11,0xff,(u8)(n/1000u%10u),(u8)(n/100u%10u),(u8)(n/10u%10u),(u8)(n%10u)};
 if(n==0xffffu)for(u32 i=5;i<9u;i++)g[i]=13;   /* "Foto ----": the photo could not be taken */
 const u32 X0=1050u,Y0=8u,WD=220u,HT=34u;
 for(u32 y=Y0;y<Y0+HT;y++)for(u32 x=X0;x<X0+WD;x++)fb[(1279u-x)*480u+y]=0xf1u;     /* black box */
 for(u32 c=0;c<9u;c++){if(g[c]==0xffu)continue;
  for(u32 r=0;r<7u;r++)for(u32 b=0;b<5u;b++)if(glyph[g[c]][r]>>(4u-b)&1u)
   for(u32 dy=0;dy<3u;dy++)for(u32 dx=0;dx<3u;dx++){u32 x=X0+8u+c*23u+b*3u+dx,y=Y0+6u+r*3u+dy;fb[(1279u-x)*480u+y]=0xf0u;}}
}
static void events(St *t,u32 shm){
 u32 wr=W(shm,0x21a0);
 if(wr-t->ring_rd>256u){line(t,E_RING_LOST,s_empty,(int)(wr-t->ring_rd-256u),0);t->ring_rd=wr-256u;}
 for(;t->ring_rd!=wr;t->ring_rd++){
  const u8 *e=(const u8*)(shm+0x980u+(t->ring_rd&0xffu)*24u);u32 code=W(e,0),a=W(e,12),b=W(e,16);
  if(code==0xafu||code==0xb0u){if(a>15u)a=15u;line(t,code==0xafu?E_KEY_DOWN:E_KEY_UP,key_names[a],(int)a,0);
   if(code==0xafu){if(a==COMBO_B&&(t->held>>COMBO_A&1u))t->armed=1;t->held|=1u<<a;}else t->held&=~(1u<<a);}
  else if(code==0xabu){char nm[4]={(char)('1'+(a&7u)),0};line(t,E_ENCODER,nm,(int)a,(int)b);}
  else if(code==0x8eu){line(t,a?E_PLAY:E_STOP,s_empty,(int)a,0);t->playing=a!=0;}
  /* exp3h3: 1.7.1 sends no 8E. Hardware log exp3h2: PLAY (button 15) brought the first records 59 61 62 95 FE(w3 1),
     STOP (14) 5A 63 71. 59/5A and 62/63 are start/stop pairs; 59/5A count as the transport (inferred, play=a/b keeps
     the play positions as the second source). */
  else if(code==0x59u||code==0x5au){line(t,code==0x59u?E_PLAY:E_STOP,s_empty,(int)code,(int)a);t->playing=code==0x59u;}
  else if(!(t->codes[code>>5&7u]>>(code&31u)&1u)){t->codes[code>>5&7u]|=1u<<(code&31u);line(t,E_RING_CODE,s_empty,(int)code,(int)a);}   /* exp3h2: other M7 records, first of each code */
 }
}
#include "guide.c"   /* tst_mode 4 "Pruefung": the guided test run (photos on the key only, like 1), docs/port-1.7.1/PRUEFUNG.md */
void tst_frame_o(void){
 St *t=&st_mem;Seen *s=&tst_seen;u32 now=NOW,shm=SHMP;
 Q *q=tst_q;
 if(!q){if(!tst_mode){s->on=0;return;}u32 heap=0;q=make(t,&heap);diag(q,d_on,(int)tst_mode,(int)(q->size>>10),(int)heap,(int)tst_src);
  t->ring_rd=shm?W(shm,0x21a0):0;t->status=now;t->shot_at=now;
  /* the touch record is the UI task loop's stack frame (1.6.8 device 30018DD8, 1.7.1 by the RAM map): only used when this
     code runs on that stack a little below it (c = the distance; 0 = touches are not logged) */
  u32 sp;__asm__ volatile("mov %0,sp":"=r"(sp));u32 dist=(u32)TOUCH-sp;t->touch_ok=dist>0u&&dist<0x2000u;
  line(t,E_START,s_empty,(int)tst_mode,t->touch_ok?(int)dist:0);}
 u32 c0=DWT_CYC;
 /* the hint: drawn into the shown buffer every frame while it lasts; afterwards a full repaint on two frames (both buffers) */
 if(s->hint){if(now<s->hint)hint(t->dash?0xffffu:t->shots);else{s->hint=0;ROOT[0x210]=1;t->repaint=now+40u;t->clean_at=now+100u;}}
 else if(t->repaint){ROOT[0x210]=1;if((int)(now-t->repaint)>=0)t->repaint=0;}
 if(tst_mode!=t->mode){line(t,E_MODE,s_empty,(int)tst_mode,(int)t->mode);if(t->mode)diag(q,d_mode,(int)t->mode,(int)tst_mode,0,0);t->mode=tst_mode;}
 s->on=tst_mode!=0;
 if(q->err!=t->errs){if(q->fr!=t->last_fr||!t->errs)t->last_fr=q->fr,diag(q,d_err,(int)q->err,(int)q->fr,0,0);t->errs=q->err;}   /* the first card error of a session */
 if(q->written>CAP&&!t->capped){t->capped=1;line(t,E_SHOT_CAP,s_empty,0,0);diag(q,d_cap,0,0,0,0);}
 if(!tst_mode){s->cap=0;gd_off(t,now);flush(t,q);return;}
 if(shm)events(t,shm);
 if(t->touch_ok){u32 c=H(TOUCH,0),x=(u32)(int)(short)H(TOUCH,4),y=480u-(u32)(int)(short)H(TOUCH,6);
  if(c&&!t->touch_down){t->touch_down=1;t->tx=x;t->ty=y;line(t,E_TOUCH_DOWN,s_empty,(int)x,(int)y);}
  else if(!c&&t->touch_down){t->touch_down=0;line(t,E_TOUCH_UP,s_empty,(int)t->tx,(int)t->ty);}}
 s->touch=H(TOUCH,0);
 u32 pg=B(MODEL,0x12c),vw=W(APPVIEW,0x2c);
 if(pg!=t->page||vw!=t->view){
  char nm[24];u32 i=0;const char *ti=(const char*)ROOT+0x285;for(;i<23u&&ti[i];i++)nm[i]=ti[i];nm[i]=0;
  line(t,E_PAGE,nm,(int)pg,(int)vw);t->page=pg;t->view=vw;if(tst_mode==2u)t->pending_page_at=now+300u;}
 s->page=pg;s->view=vw;
 {u32 rt=W(MODEL,0);if(rt!=t->root){if(t->root)line(t,E_PROJECT_LOAD,s_empty,(int)rt,0);t->root=rt;}}
 {u32 m=M7ST[0]==0x5453374du?M7ST[1]|M7ST[2]<<8:0xffu;if(m!=t->m7st){line(t,E_M7CORE,m==0xffu?s_none:s_empty,(int)(m&255u),(int)(m>>8));t->m7st=m;}}
 {extern u32 ovl_state;if(ovl_state!=t->ovl){line(t,E_OVERLAYS,ovl_state==1u?s_loaded:s_failed,(int)ovl_state,0);t->ovl=ovl_state;}}
 /* captures: key combination, page change (after 300 ms, the new page drawn), every 10 s; never while the hint shows */
 if(t->armed&&!(t->held&(1u<<COMBO_A|1u<<COMBO_B))){t->armed=0;s->cap=1;if((int)(now+150u-t->clean_at)>0)t->clean_at=now+150u;}   /* both released: the state is back */
 const char *why=0;
 if(s->cap)why=s_key;
 else if(t->pending_page_at&&(int)(now-t->pending_page_at)>=0)why=s_pg;
 else if(tst_mode==3u&&now-t->shot_at>=10000u)why=s_10s;
 if(why){
  if(s->hint){s->hint=0;ROOT[0x210]=1;t->repaint=now+40u;t->clean_at=now+100u;}   /* a new photo ends the hint first */
  else if((int)(now-t->clean_at)>=0){
   if(why==s_pg)t->pending_page_at=0;s->cap=0;t->shot_at=now;u32 n0=t->shots;shot(t,q,why);(void)n0;}}   /* exp3h3: no "Foto NNNN" hint (see HINT below) */
 /* once per second: status line (native CPU, transport, BPM, active track) + our measures */
 if(now-t->status>=1000u){
  t->status=now;u32 h=0,bpm=0,trk=0;if(SETTINGS(MODEL,&h)&&h)GETP(MODEL,&h,0x8c,&bpm);trk=SELTRACK();
  u32 used=q->wr>=q->rd?q->wr-q->rd:q->size-q->rd+q->wr;
  if(t->len>sizeof(t->text)-300u)flush(t,q);
  int n=SNPRINTF(t->text+t->len,220,f_status,
   now,pg,(u32)CPU_FIGURE(MODEL),t->playing,pg_playing(),bpm,trk+1u,s->frames,s->gap,used*100u/q->size,t->drops,q->err,q->fr,q->written>>10,t->cyc_max);
  if(n>0&&n<220){u32 l=t->len+(u32)n;
   if(AUDIO[0]==0x41554431u){int m=SNPRINTF(t->text+l,48,f_audio,AUDIO[1],AUDIO[2],AUDIO[3]);if(m>0&&m<48)l+=(u32)m;}
   t->text[l++]='\r';t->text[l++]='\n';t->len=l;}
  s->frames=0;s->gap=0;t->cyc_max=0;flush(t,q);
 }
 if(t->len>1536u)flush(t,q);
 s->ring=shm?W(shm,0x21a0):0;
 {u32 due=t->status+1000u;if(tst_mode==3u&&(int)(t->shot_at+10000u-due)<0)due=t->shot_at+10000u;
  if(t->pending_page_at&&(int)(t->pending_page_at-due)<0)due=t->pending_page_at;
  if(t->repaint||(s->cap&&(int)(now-t->clean_at)<0))due=now;s->due=due;}
 gd_frame(t,s,q,now);   /* Pruefung: after the capture and the due time (it keeps due = now while it shows) */
 u32 cyc=DWT_CYC-c0;if(cyc>t->cyc_max)t->cyc_max=cyc;
}
#pragma clang attribute pop
#pragma clang section text="" rodata=""

/* ---------------- Settings strings (registry pointers must stay valid: copied into SDRAM .bss by the FX overlay) ------ */
char tst_names[64];const char *tst_labels[5];
#pragma clang section text=".ovl.fx" rodata=".ovl.fx.tst"
#pragma clang attribute push (__attribute__((target("long-calls"))), apply_to=function)
__attribute__((noinline)) const char *tst_strings_o(void){
 static const char src[]="Testmodus\0Aus\0Taste\0Taste+Seite\0Taste+10s\0Pruefung";
 if(!tst_names[0]){for(u32 i=0;i<sizeof(src);i++)tst_names[i]=src[i];const char *p=tst_names;
  for(u32 k=0;k<6u;k++){if(k)tst_labels[k-1]=p;while(*p)p++;p++;}}
 return tst_names;
}
#pragma clang attribute pop
#pragma clang section text="" rodata=""

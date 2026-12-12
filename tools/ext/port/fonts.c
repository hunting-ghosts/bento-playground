/* exp37: Settings "Font" (Rajdhani | Inter | Barlow | Geist), linked into ext.bin. docs/ext/DESIGN.md exp37. GPL-3.0-or-later.
 *
 * The UI draws all its text with four mcufont RLE v4 fonts (Rajdhani Medium 24 / Bold 24 / Medium 58 / Medium 14). Their
 * descriptors are in flash, but the table the text code reads them from is .data: RAM 300000CC (flash init image
 * 081B6DFC), slots 0 Medium 24, 1 Bold 24, 2 Medium 58, 3 Medium 14, 4 / 5 Misc-Fixed, 6 Medium 58 again. Every reader
 * (08169724..081697E4: render, width, height, baseline) takes the pointer from the table at each call, so pointing the
 * slots at other descriptors changes the font everywhere; nothing resident is patched.
 *
 * Font files: \Playground\fonts\<Family>.pgf (tools/fonts/make_fonts.py; format there): four fonts with the stock tiers'
 * box height, baseline and line height (so label heights and vertical layout stay as with Rajdhani), relocatable.
 * The chosen file is read on the file thread into one SDRAM buffer (native bump heap, allocated once on the UI thread,
 * room checked first), checked (magic, size, CRC32, relocations inside the file, four descriptors version 4 with the
 * stock tier heights) and relocated; the UI thread then writes the table and flushes the label text cache (128 entries
 * at 300378FC, owner word +0 = 0: every label renders its text again at its next paint) and asks the root header for a
 * full repaint. A switch to another family first gives the table back to Rajdhani (flash) and only then reads the new
 * file into the same buffer, so no text is ever drawn from a buffer being written. Missing / bad file: Rajdhani stays
 * (one line in BENTO_DIAG.log, "font: <name> skipped code=C"); no new try for that family until the next boot.
 * The card is read only while no clip plays (the file thread streams samples then); the card is mounted by stock at its
 * first card job (about 12 s after power-on on the device), so the chosen font appears then: the boot screens are in
 * Rajdhani. */
#include "ext_api.h"
#define W(p,o) (*(volatile u32*)((u8*)(p)+(o)))
#define F_OPEN NFN(0x081204b4,u32(*)(void*,const char*,u32))
#define F_READ NFN(0x081207d0,u32(*)(void*,void*,u32,u32*))
#define F_WRITE NFN(0x08120970,u32(*)(void*,const void*,u32,u32*))
#define F_CLOSE NFN(0x08120ce0,u32(*)(void*))
#define SNPRINTF NFN(0x081890fa,int(*)(char*,u32,const char*,...))
#define ALLOC NFN(0x08104db4,u32(*)(u32))
#define HEAP_PTR W((void*)0x3000004cu,0)
#define HEAP_END W((void*)0x30000048u,0)
#define FONT_TABLE ((volatile u32*)0x300000ccu)
#define TEXT_CACHE ((volatile u32*)0x300378fcu)   /* 128 x 0x18: owner label +0, surface +4, last use +14 (08180558) */
#define ROOT_FULL_REPAINT (*(volatile u8*)(0x300366e8u+0x210u))
#define FONT_CAP 0x18000u                             /* one buffer for every family (largest .pgf about 61 KB) */
static const u32 stock[4]={0x081ab3b0u,0x081ae8d0u,0x081a58dcu,0x081ad5ecu};   /* Medium 24, Bold 24, Medium 58, Medium 14 */
static const unsigned char tier_h[4]={26,27,63,15},tier_by[4]={21,21,51,12};
static const char *const font_names[4]={"Rajdhani","Inter","Barlow","Geist"};
static const char font_log[]="\\BENTO_DIAG.log",font_ok[]="font: %s loaded %d bytes\r\n",font_bad[]="font: %s skipped code=%d\r\n";
static const u32 crc_nib[16]={0x00000000u,0x1db71064u,0x3b6e20c8u,0x26d930acu,0x76dc4190u,0x6b6b51f4u,0x4db26158u,0x5005713cu,
 0xedb88320u,0xf00f9344u,0xd6d6a3e8u,0xcb61b38cu,0x9b64c2b0u,0x86d3d2d4u,0xa00ae278u,0xbdbdf21cu};
u32 pg_crc32(const u8 *p,u32 n);   /* exp39: shared with ovl.c */
#define crc32 pg_crc32
u32 pg_crc32(const u8 *p,u32 n){u32 c=~0u;while(n--){c^=*p++;c=c>>4^crc_nib[c&15u];c=c>>4^crc_nib[c&15u];}return ~c;}
u32 font_choice;                  /* the setting (playground.c): 0 Rajdhani .. 3 Geist */
static volatile u32 phase,req;    /* 0 idle, 1 file thread: read family req, 2 read and relocated, 3 refused */
static u32 have,failed,code,size;
static u8 *buf;
static volatile u32 fstate,flogged=0xffffffffu;   /* exp42: what font_tick saw (ready | table ok << 1 | failed << 8 | code << 16) */
static u32 table_ok(void){       /* the table holds stock or our fonts (guard: never write a table we do not know) */
 if(FONT_TABLE[4]!=0x081a3e64u||FONT_TABLE[5]!=0x081a339cu)return 0;
 for(u32 k=0;k<4;k++){u32 v=FONT_TABLE[k];if(v!=stock[k]&&!(buf&&v>=(u32)buf&&v<(u32)buf+FONT_CAP))return 0;}
 return 1;
}
static void flush(void){
 for(u32 i=0;i<128;i++)TEXT_CACHE[6*i]=0;   /* no label owns an entry: each renders again at its next paint */
 ROOT_FULL_REPAINT=1;
}
static void put(const u32 *f){
 __asm__ volatile("dsb":::"memory");
 FONT_TABLE[0]=f[0];FONT_TABLE[1]=f[1];FONT_TABLE[2]=f[2];FONT_TABLE[3]=f[3];FONT_TABLE[6]=f[2];
 __asm__ volatile("dsb":::"memory");flush();
}
/* UI thread, every frame (drum op 1 -> session_tick) */
void font_tick(u32 ready){
 fstate=(ready?1u:0u)|(ready&&table_ok()?2u:0u)|failed<<8|code<<16|font_choice<<24;
 if(!ready||!table_ok())return;
 u32 p=phase;
 if(p==2u){u32 f[4];for(u32 k=0;k<4;k++)f[k]=(u32)buf+W(buf,24+4*k);put(f);have=req;phase=0;return;}
 if(p==3u){failed|=1u<<req;phase=0;}
 if(p==1u)return;
 u32 w=font_choice<4u?font_choice:0u;if(failed>>w&1u)w=0;
 if(w==have)return;
 if(have){put(stock);have=0;}
 if(!w)return;
 if(!buf){u32 n=FONT_CAP,h=HEAP_PTR;if(!h||h+n<h||h+n>HEAP_END){failed|=1u<<w;code=7;return;}buf=(u8*)ALLOC(n);if(!buf){failed|=1u<<w;return;}}
 req=w;__asm__ volatile("dsb":::"memory");phase=1;
}
static void line(const char *fmt,u32 a){
 char t[64];u32 fil[22],done=0;for(u32 i=0;i<22;i++)fil[i]=0;
 int n=SNPRINTF(t,sizeof(t),fmt,font_names[req&3u],(int)a);
 if(F_OPEN(fil,font_log,0x32u))return;F_WRITE(fil,t,(u32)n,&done);F_CLOSE(fil);
}
/* 0 ok; 1 no file, 2 read error, 3 bad header, 5 too big, 6 bad CRC, 8 bad font */
static u32 load(void){
 char path[40];SNPRINTF(path,sizeof(path),"\\Playground\\fonts\\%s.pgf",font_names[req&3u]);
 u32 fil[22],got=0;for(u32 i=0;i<22;i++)fil[i]=0;
 if(F_OPEN(fil,path,1u))return 1u;
 u32 n=fil[4],r=fil[5]||n<48u?3u:n>FONT_CAP?5u:0;
 for(u32 o=0;!r&&o<n;o+=got){u32 k=n-o>256u?256u:n-o;if(F_READ(fil,buf+o,k,&got)||got!=k)r=2u;}
 F_CLOSE(fil);if(r)return r;
 u32 nr=W(buf,20);
 if(W(buf,0)!=0x31464750u||W(buf,4)!=1u||W(buf,8)!=n||(n&3u)||W(buf,16)!=4u||nr>(n-40u)/4u)return 3u;   /* "PGF1" */
 if(crc32(buf+16,n-16u)!=W(buf,12))return 6u;
 for(u32 i=0;i<nr;i++){u32 at=W(buf,40+4*i);if(at<40u+4u*nr||(at&3u)||at>n-4u||W(buf,at)>=n)return 8u;}
 for(u32 k=0;k<4;k++){u32 o=W(buf,24+4*k);if(o<40u+4u*nr||(o&3u)||o>n-48u)return 8u;}
 for(u32 i=0;i<nr;i++){u32 at=W(buf,40+4*i);W(buf,at)+=(u32)buf;}
 for(u32 k=0;k<4;k++){
  u8 *f=buf+W(buf,24+4*k);
  if(f[9]!=tier_h[k]||f[13]!=tier_by[k]||!f[8]||f[8]>64u||f[28]!=4u||!f[42]||f[42]>8u)return 8u;
  u32 cr=W(f,44);if(cr<(u32)buf||cr+12u*f[42]>(u32)buf+n)return 8u;
  W(f,20)=W(stock[k],20);W(f,24)=W(stock[k],24);   /* the firmware's own width / render functions */
 }
 size=n;return 0;
}
int pg_playing(void); /* playground.c */
/* file thread, every pass after ext.bin loaded */
void font_poll(void){
 /* exp42 (choosing a font changed nothing on the device, and no font line was in the log): one line whenever the
    setting or what blocks it changes (written while no clip plays) */
 if(!pg_playing()&&fstate!=flogged&&(fstate>>24&3u||fstate>>8&0xffffu)){u32 f=fstate;flogged=f;char t[64];u32 fil[22],done=0;for(u32 i=0;i<22;i++)fil[i]=0;
  int n=SNPRINTF(t,sizeof(t),"font: setting %s state=%x\r\n",font_names[f>>24&3u],(int)(f&0xffffffu));
  if(!F_OPEN(fil,font_log,0x32u)){F_WRITE(fil,t,(u32)n,&done);F_CLOSE(fil);}}
 if(phase!=1u||pg_playing())return;
 code=load();__asm__ volatile("dsb":::"memory");
 if(code)line(font_bad,code);else line(font_ok,size);
 phase=code?3u:2u;
}
/* tests / Settings note: 0 Rajdhani shown, else the family shown; bit 8 a load is pending, bits 16.. failed families */
__attribute__((used,retain)) u32 font_state(void){return have|(phase==1u?0x100u:0u)|failed<<16;}

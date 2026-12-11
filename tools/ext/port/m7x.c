/* exp36 Part B: M4 side of the audio-core (M7) extension, linked into ext.bin. docs/m7ext/DESIGN.md. GPL-3.0-or-later.
 * (The audio buffer API of the first exp36 Part B commits was withdrawn, owner 29 Nov: the audio buffer stays stock.)
 *
 * M7 extension (port/m7x_audio.cpp, tools/m7ext): m7x_poll() runs on the file thread (playground.c poll_all, every pass
 * after ext.bin loaded). Once per boot it reads \Playground\m7.bin (at most 12 KB) into the staging area 2404D100
 * (AXI, M4 MPU region 0), checks magic / format / size / load address / CRC32 (sum and crc words as 0) and the firmware
 * (CRC32 of the first fw_len bytes of the application = fw_crc), then posts the mailbox line 2404CE00 (fields first,
 * magic last). The M7 copies it into ITCM between two audio blocks, checks it again and installs its hooks. One line
 * in \BENTO_DIAG.log: "m7: loaded N bytes hooks H" / "m7: skipped code=C" (M4: 1 no file, 2 read error, 3 bad
 * header, 4 other firmware, 5 too big, 6 bad CRC; M7: 11 mailbox, 12 header / sum / entries, 13 init refused) /
 * "m7: no answer" (the M7 did not take it within 5 s, e.g. no idle time). No file: everything stays stock.
 *
 * Filter slopes: m7x_filter_slope(track handle, bits) (bit 0 synth Filter 1 = 24 dB, bit 1 Filter 2, bit 2 sampler
 * Filter: not used, sampler pads go through m7x_filter_slope_pad; 0 = 12 dB, stock) writes the M4 -> M7 table 2404CE80 (seqlock: serial odd while writing). Part A calls it when
 * the setting changes and when a project / track is loaded (the table is RAM only: 15 tracks; the first call of a boot
 * clears what an earlier boot left). */
#include "ext_api.h"
/* ---- M7 extension loader ---- */
#define F_OPEN NFN(0x081204b4,u32(*)(void*,const char*,u32))
#define F_READ NFN(0x081207d0,u32(*)(void*,void*,u32,u32*))
#define F_WRITE NFN(0x08120970,u32(*)(void*,const void*,u32,u32*))
#define F_CLOSE NFN(0x08120ce0,u32(*)(void*))
#define SNPRINTF NFN(0x081890fa,int(*)(char*,u32,const char*,...))
#define M7X_TICK (*(volatile u32*)0x3001fe2cu)
#ifdef M7X_CORE
/* Port 1.7.1, package 3 (docs/port-1.7.1/M7CORE.md, tools/port171/m7core/m7core_api.h): \Playground\m7core.bin (format 2)
   is read straight into the M7 CODE region C1000000 (SDRAM, M4 MPU region 3; the M4 has no D-cache), at most 128 KB
   image + bss; the M7 executes it there (its MPU region 15). Loader RAM and module mailboxes in AXI 2404A000..2404A880. */
#define M7X_MAIL ((volatile u32*)0x2404a700u)
#define M7X_STATUS ((volatile u32*)0x2404a720u)
#define M7X_STAGE 0xc1000000u
#define M7X_STAGE_MAX 0x20000u
#define M7X_FORMAT 2u
#define M7X_HDR 52u
#define M7X_CRC_AT 48u
#define M7X_DIAG 0x2404a080u
#define M7X_MATCH 0x2404a0a0u
#define M7X_PROBE 0x2404a0c0u
#define M7X_SLOPES_AT 0x2404a000u
#define M7X_KEYS_AT 0x2404a100u
#define M7X_PADS_AT 0x2404a200u
static const char m7x_path[]="\\Playground\\m7core.bin",m7x_log[]="\\BENTO_DIAG.log";
#else
#define M7X_MAIL ((volatile u32*)0x2404ce00u)
#define M7X_STATUS ((volatile u32*)0x2404ce20u)
#define M7X_STAGE 0x2404d100u
#define M7X_STAGE_MAX 0x2e00u   /* exp49c: 2404FF00.. = the muted-pads table (M7_MUTES) */
#define M7X_FORMAT 1u
#define M7X_HDR 52u
#define M7X_CRC_AT 48u
#define M7X_DIAG 0x2404ce60u
#define M7X_MATCH 0x2404ff20u
#define M7X_PROBE 0x2404ff00u
#define M7X_SLOPES_AT 0x2404ce80u
#define M7X_KEYS_AT 0x2404cf00u
#define M7X_PADS_AT 0x2404d000u
static const char m7x_path[]="\\Playground\\m7.bin",m7x_log[]="\\BENTO_DIAG.log";
#endif
static const char m7x_ok[]="m7: loaded %d bytes hooks %x\r\n",m7x_bad[]="m7: skipped code=%d\r\n",m7x_none[]="m7: no answer\r\n";
static const u32 m7x_nib[16]={0x00000000u,0x1db71064u,0x3b6e20c8u,0x26d930acu,0x76dc4190u,0x6b6b51f4u,0x4db26158u,0x5005713cu,
 0xedb88320u,0xf00f9344u,0xd6d6a3e8u,0xcb61b38cu,0x9b64c2b0u,0x86d3d2d4u,0xa00ae278u,0xbdbdf21cu};
static u32 m7x_crc(u32 c,const u8 *p,u32 n){c=~c;while(n--){c^=*p++;c=c>>4^m7x_nib[c&15u];c=c>>4^m7x_nib[c&15u];}return ~c;}
static u32 m7x_track_last;
static u32 m7x_state,m7x_since,m7x_code,m7x_size,m7x_loaded; /* 0 to do, 1 posted, 2 logged */
static void m7x_line(const char *fmt,u32 a,u32 b){
 char line[48];u32 fil[22],done=0;for(u32 i=0;i<22;i++)fil[i]=0;
 int n=SNPRINTF(line,sizeof(line),fmt,(int)a,(int)b);
 if(F_OPEN(fil,m7x_log,0x32u))return;F_WRITE(fil,line,(u32)n,&done);F_CLOSE(fil);
}
static u32 m7x_read(void){
 u32 fil[22],got=0;for(u32 i=0;i<22;i++)fil[i]=0;
 if(F_OPEN(fil,m7x_path,1u))return 1u;
 u32 size=fil[4],r=fil[5]||size<M7X_HDR?3u:size>M7X_STAGE_MAX?5u:0;
 for(u32 o=0;!r&&o<size;o+=got){u32 n=size-o>256u?256u:size-o;if(F_READ(fil,(u8*)M7X_STAGE+o,n,&got)||got!=n)r=2u;}
 F_CLOSE(fil);if(r)return r;
 volatile u32 *h=(volatile u32*)M7X_STAGE;
 if(h[0]!=0x374d4750u||h[1]!=M7X_FORMAT||h[2]!=size||(size&3u)||h[6]!=(M7X_FORMAT==2u?M7X_STAGE:0x00008000u))return 3u;
#ifdef M7X_CORE
 if(h[7]>M7X_STAGE_MAX-size)return 5u;   /* image + bss must fit the CODE region */
#endif
 u32 sum=h[3],crc=h[M7X_CRC_AT/4];h[3]=0;h[M7X_CRC_AT/4]=0;
 u32 c=m7x_crc(0,(const u8*)M7X_STAGE,size);h[3]=sum;h[M7X_CRC_AT/4]=crc;
 if(c!=crc)return 6u;
 if(h[4]>0x081e0000u-0x08040000u||m7x_crc(0,(const u8*)0x08040000u,h[4])!=h[5])return 4u;
 m7x_size=size;return 0;
}
static const char m7x_calls[]="m7: calls synth=%d sampler=%d s24=%d bpres=%d keys=%d h=%x hs=%x m4=%x\r\n";
static u32 m7x_next,m7x_logged[5];
/* exp36 hardware follow-up: the extension's counters (M7_DIAG 2404CE60), 20 s after the load and then every 60 s while
   they change, so a device test shows which audio paths ran and with which handles (m4 = the last handle the M4 set). */
static void m7x_diag(void){
 if(M7X_TICK-m7x_next>0x80000000u)return;m7x_next=M7X_TICK+60000u;
 volatile u32 *d=(volatile u32*)M7X_DIAG;if(d[0]!=0x47444750u)return;
 u32 same=1;for(u32 i=0;i<5;i++)if(m7x_logged[i]!=d[1+i]){same=0;m7x_logged[i]=d[1+i];}
 if(same)return;
 char line[112];u32 fil[22],done=0;for(u32 i=0;i<22;i++)fil[i]=0;
 int n=SNPRINTF(line,sizeof(line),m7x_calls,(int)d[1],(int)d[2],(int)d[3],(int)d[4],(int)d[5],(int)d[6],(int)d[7],(int)m7x_track_last);
 if(F_OPEN(fil,m7x_log,0x32u))return;F_WRITE(fil,line,(u32)n,&done);F_CLOSE(fil);
}
/* exp40 (exp39 on hardware: no 24 dB, no Band Pass resonance; "m7: calls" said h=0 m4=0 / a9): which handles the
   M4 really sends (m7x_track_set / m7x_filter_slope_pad, queued) and the M7's probe of a synth filter that found no
   entry (M7_PROBE, m7ext_api.h), written while no clip plays. */
int pg_playing(void);
static struct {u32 kind,h,w;} m7x_sent[6];static u32 m7x_sw,m7x_sr,m7x_probe_seen[6],m7x_match_seen[7];
void m7x_note(u32 kind,u32 h,u32 w){   /* exp42: also slope.c (kind 2: a header tap on a filter cell) */
if(m7x_sw-m7x_sr>=6u)return;u32 k=m7x_sw%6u;m7x_sent[k].kind=kind;m7x_sent[k].h=h;m7x_sent[k].w=w;__asm__ volatile("dmb":::"memory");m7x_sw++;}
static const char m7x_set[]="m7: m4 %s h=%x w=%x\r\n",m7x_pb[]="m7: probe vt=%x rec=%x c8=%x d4=%x at=%x first=%x n=%d\r\n",m7x_mt[]="m7: match f1=%d f2=%d s24=%d/%d bpres=%d/%d h=%x\r\n";
static void m7x_more(void){
 if(pg_playing())return;
 char line[112];u32 fil[22],done=0;int n=0;
 if(m7x_sr!=m7x_sw){u32 k=m7x_sr%6u;n=SNPRINTF(line,sizeof(line),m7x_set,m7x_sent[k].kind==2?"tap":m7x_sent[k].kind?"pad":"track",(int)m7x_sent[k].h,(int)m7x_sent[k].w);m7x_sr++;}
 else{volatile u32 *q=(volatile u32*)M7X_MATCH;u32 same=1;   /* exp42: matches per filter (M7_MATCH) */
  static u32 m7x_mt_at;if(q[0]==0x484d4750u&&M7X_TICK-m7x_mt_at>30000u){m7x_mt_at=M7X_TICK;for(u32 i=0;i<7;i++)if(m7x_match_seen[i]!=q[1+i]){same=0;m7x_match_seen[i]=q[1+i];}
   if(!same)n=SNPRINTF(line,sizeof(line),m7x_mt,(int)q[1],(int)q[2],(int)q[3],(int)q[4],(int)q[5],(int)q[6],(int)q[7]);}
  if(!n){volatile u32 *p=(volatile u32*)M7X_PROBE;if(p[0]!=0x42504750u)return;
  u32 same=1;for(u32 i=0;i<6;i++)if(m7x_probe_seen[i]!=p[1+i]){same=0;m7x_probe_seen[i]=p[1+i];}if(same)return;
  n=SNPRINTF(line,sizeof(line),m7x_pb,(int)p[1],(int)p[2],(int)p[3],(int)p[4],(int)p[5],(int)p[6],(int)p[7]);}}
 for(u32 i=0;i<22;i++)fil[i]=0;if(F_OPEN(fil,m7x_log,0x32u))return;F_WRITE(fil,line,(u32)n,&done);F_CLOSE(fil);
}
#ifdef M7X_CORE
/* port/171-m7bus: the M7 bus-fault guard's blocks (m7core_api.h M7C_BF*, 32 words each; check = rotate-xor of words
   2..31 from 0x5A5AA5A5). PREV (the previous boot, written before its reset) is logged once, then marked "M7Bf"; the live
   block of this boot when its event count changed (at most every 5 s). Two lines per block (docs/port-1.7.1/STATUS.md). */
#define M7X_BF ((volatile u32*)0x2404a900u)
#define M7X_BF_PREV ((volatile u32*)0x2404a980u)
static const char m7x_bf1[]="m7bf: %s n=%d res=%d st=%x mpu=%x/%x/%x cfsr=%x hfsr=%x far=%x ab=%x pc=%x lr=%x xpsr=%x\r\n",
 m7x_bf2[]="m7bf: fmc=%x/%x/%x/%x/%x rcc=%x/%x sd=%x/%x rgn=%x/%x first=%x/%x/%x/%x cyc=%x\r\n";
static u32 m7x_bf_seen,m7x_bf_at;
static int m7x_bf_ok(volatile u32 *b){u32 c=0x5a5aa5a5u;for(u32 i=2;i<32u;i++)c=(c<<1|c>>31)^b[i];return b[0]==0x4642374du&&c==b[1];}
static int m7x_bf_log(volatile u32 *b,const char *tag){
 u32 w[32];for(u32 i=0;i<32u;i++)w[i]=b[i];
 char line[200];u32 fil[22],done=0;for(u32 i=0;i<22;i++)fil[i]=0;
 if(F_OPEN(fil,m7x_log,0x32u))return 0;
 int n=SNPRINTF(line,sizeof(line),m7x_bf1,tag,(int)w[2],(int)w[3],(int)w[4],(int)w[19],(int)w[5],(int)w[20],(int)w[10],(int)w[11],(int)w[12],(int)w[13],(int)w[14],(int)w[15],(int)w[16]);
 F_WRITE(fil,line,(u32)n,&done);
 n=SNPRINTF(line,sizeof(line),m7x_bf2,(int)w[23],(int)w[24],(int)w[25],(int)w[26],(int)w[27],(int)w[28],(int)w[29],(int)w[30],(int)w[31],(int)w[21],(int)w[22],(int)w[6],(int)w[7],(int)w[8],(int)w[9],(int)w[18]);
 F_WRITE(fil,line,(u32)n,&done);F_CLOSE(fil);return 1;
}
static void m7x_bf(void){
 if(m7x_bf_ok(M7X_BF_PREV)&&m7x_bf_log(M7X_BF_PREV,"prev"))M7X_BF_PREV[0]=0x6642374du;
 if(M7X_TICK-m7x_bf_at<5000u)return;m7x_bf_at=M7X_TICK;
 volatile u32 *b=M7X_BF;if(m7x_bf_ok(b)&&b[2]!=m7x_bf_seen&&m7x_bf_log(b,"live"))m7x_bf_seen=b[2];
}
#endif
void m7x_poll(void){
#ifdef M7X_CORE
 m7x_bf();
#endif
 if(m7x_state==2u){if(m7x_loaded){m7x_diag();m7x_more();}return;}
 if(!m7x_state){
  m7x_since=M7X_TICK;m7x_state=1;
  if((m7x_code=m7x_read())){m7x_line(m7x_bad,m7x_code,0);m7x_state=2;return;}
  M7X_MAIL[1]=1u;M7X_MAIL[2]=M7X_STAGE;M7X_MAIL[3]=m7x_size;__asm__ volatile("dsb":::"memory");
  M7X_MAIL[0]=0x4c44374du;__asm__ volatile("dsb":::"memory");                 /* "M7DL" */
  return;
 }
 u32 st=M7X_STATUS[0]==0x5453374du?M7X_STATUS[1]:0;
 if(st==2u){m7x_line(m7x_ok,m7x_size,M7X_STATUS[5]);m7x_state=2;m7x_loaded=1;m7x_next=M7X_TICK+20000u;}
 else if(st==3u){m7x_line(m7x_bad,10u+M7X_STATUS[2],0);m7x_state=2;}
 else if(M7X_TICK-m7x_since>5000u){m7x_line(m7x_none,0,0);m7x_state=2;}
}
/* 0 not tried / waiting, 2 loaded (hooks in *hooks), 3 refused */
__attribute__((used,retain)) u32 m7x_status(u32 *hooks){u32 st=M7X_STATUS[0]==0x5453374du?M7X_STATUS[1]:0;if(hooks)*hooks=st==2u?M7X_STATUS[5]:0;return st;}
/* ---- filter slopes (M4 -> M7 table, m7ext_api.h M7Slopes) ---- */
#define M7X_SLOPES ((volatile u32*)M7X_SLOPES_AT)
#define M7X_SLOPE_TRACKS 15u
static u32 m7x_slopes_fresh; /* ext.bin bss: 0 at every boot */
/* entry word 1 = bits (byte 0: bit 0 Filter 1 24 dB, bit 1 Filter 2) | Band Pass resonance Filter 1 << 8 | Filter 2 << 16;
   an entry is in use while that word is not 0 */
static void m7x_track_set(u32 handle,u32 mask,u32 value){
 volatile u32 *t=M7X_SLOPES;if(!handle)return;
 if(t[0]!=0x53464750u||!m7x_slopes_fresh){t[1]=1u;__asm__ volatile("dmb":::"memory");for(u32 i=2;i<32;i++)t[i]=0;t[0]=0x53464750u;t[1]=2u;m7x_slopes_fresh=1;} /* the first call of a boot drops the words of an earlier boot (warm restart) */
 u32 at=M7X_SLOPE_TRACKS,free_=M7X_SLOPE_TRACKS;
 for(u32 i=0;i<M7X_SLOPE_TRACKS;i++){if(t[2+2*i]==handle&&t[3+2*i]){at=i;break;}if(!t[3+2*i]&&free_==M7X_SLOPE_TRACKS)free_=i;}
 u32 w=at<M7X_SLOPE_TRACKS?t[3+2*at]:0;w=(w&~mask)|(value&mask);
 if(at==M7X_SLOPE_TRACKS){if(!w)return;at=free_;if(at==M7X_SLOPE_TRACKS)return;}
 u32 s=t[1];t[1]=s|1u;__asm__ volatile("dmb":::"memory");
 t[2+2*at]=w?handle:0;t[3+2*at]=w;m7x_track_last=handle;m7x_note(0,handle,w);
 __asm__ volatile("dmb":::"memory");t[1]=(s|1u)+1u;__asm__ volatile("dsb":::"memory");
}
__attribute__((used,retain)) void m7x_filter_slope(u32 handle,u32 bits){m7x_track_set(handle,3u,bits&3u);}
/* exp36 hardware follow-up (30 Nov): Band Pass keeps the stock Width; value 0..100 adds a resonant peak at its centre
   (filter 0 = Filter 1, 1 = Filter 2; 0 = stock). Same track handle as m7x_filter_slope. Notch: accepted, no effect. */
__attribute__((used,retain)) void m7x_bp_res(u32 handle,u32 filter,u32 value){
 if(filter>1u)return;if(value>100u)value=100u;m7x_track_set(handle,255u<<(8+8*filter),value<<(8+8*filter));
}
/* ---- sounding keys of a synth track (M7 -> M4 table 2404CF00, m7ext_api.h M7Keys) ----
 * ORs the keys sounding on the track `handle` into out[4]; 1 = read (or no entry), 0 = being written (keep the last). */
int m7x_keys(u32 handle,u32 *out){
 volatile u32 *t=(volatile u32*)M7X_KEYS_AT;
 if(t[0]!=0x594b4750u||!handle)return 1;
 u32 s=t[1];if(s&1u)return 0;u32 b[4]={0,0,0,0},n=t[2]>12u?12u:t[2];
 for(u32 i=0;i<n;i++)if(t[4+5*i]==handle){for(u32 j=0;j<4;j++)b[j]=t[5+5*i+j];break;}
 __asm__ volatile("dmb":::"memory");if(t[1]!=s)return 0;
 for(u32 j=0;j<4;j++)out[j]|=b[j];return 1;
}
/* ---- sampler pads with a 24 dB Filter (M4 -> M7 table 2404D000, m7ext_api.h M7Pads) ----
 * handle = the pad's sound object handle: the pad cell object's +10 (the pad page view's +87BC), the same handle the
 * drum-synth KickKnobs use; for a Multisample track its sound object. on = 1: 24 dB, 0: 12 dB (stock). At most 60 pads
 * at 24 dB; the first call of a boot drops what an earlier boot left. Returns 0 when the table is full. */
static u32 m7x_pads_fresh;
__attribute__((used,retain)) int m7x_filter_slope_pad(u32 handle,u32 on){ /* kept: Part A calls it; the tests call it in the image */
 volatile u32 *t=(volatile u32*)M7X_PADS_AT;if(!handle)return 0;
 if(t[0]!=0x46504750u||!m7x_pads_fresh){t[1]=1u;__asm__ volatile("dmb":::"memory");for(u32 i=2;i<64;i++)t[i]=0;t[2]=60u;t[0]=0x46504750u;m7x_pads_fresh=1;}
 u32 at=60u,free_=60u;for(u32 i=0;i<60u;i++){if(t[4+i]==handle){at=i;break;}if(!t[4+i]&&free_==60u)free_=i;}
 if(at==60u){if(!on)return 1;if(free_==60u)return 0;at=free_;}
 m7x_note(1,handle,on);u32 s=t[1];t[1]=s|1u;__asm__ volatile("dmb":::"memory");t[4+at]=on?handle:0;__asm__ volatile("dmb":::"memory");t[1]=(s|1u)+1u;
 __asm__ volatile("dsb":::"memory");return 1;
}

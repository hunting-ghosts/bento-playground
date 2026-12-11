/* exp3o ("sluggish", 70-80 % CPU): where the time goes, one BENTO_DIAG.log line a minute:
 *   mprof m7 tf=A/S/B ld=... dr=... ml=... ms=... arp=... live=... rt=... | m4 fr=A/M n2=... stp=... wave=... ovl=... arr=...
 * m7: per module (m7core mods/mprof.c, published at M7C_MPROF about once a second): A = average of the per-second loads,
 *     S = the highest per-second load, B = the heaviest single audio block - all in per-mille of the block budget
 *     (1,280,000 M7 cycles = 2.67 ms; 1000 = one module alone would fill the whole block).
 *     tf Track FX (EQ/Comp/Sat), ld Ladder, dr drum engines, ml melodic locks (voice level), ms melodic sends,
 *     arp arpeggiator, live Live/Euclid notes, rt ratchets.
 * m4: our per-frame UI work on the M4 (DWT cycles, 240 per microsecond), A = average microseconds per frame, M = the longest
 *     single call: fr the extension's whole frame tick (hook 6 op 1), n2 the 2:8 level tick (incl. its overlay copy),
 *     stp the Stepper frame tick, wave the Multisample waveform paint, ovl overlay copies (summed per frame), arr the
 *     Arranger tick. Measuring costs two counter reads per timed call. Resident: the counters and the card write (file thread); the
 *     M7 windows are read and the line is built in nav2's overlay tick (UI thread, at least every 8th frame). GPL-3.0-or-later. */
#include "ext_api.h"
#include "ovl.h"
#define W(p,o) (*(volatile u32*)((u8*)(p)+(o)))
#define NOW W((void*)0x3001fe2cu,0)
#define CYC W((void*)0xe0001004u,0)
#define F_OPEN NFN(0x081204b4,u32(*)(void*,const char*,u32))
#define F_WRITE NFN(0x08120970,u32(*)(void*,const void*,u32,u32*))
#define F_CLOSE NFN(0x08120ce0,u32(*)(void*))
#define PUB ((volatile u32*)0x2404a600u)   /* m7core_api.h M7C_MPROF {magic, serial, blocks, sum[8], peak[8], dn sum, dn peak} */
#define MP_N 9u   /* cpu4: + dn (native postprocessing of the drum synth voices) */
#define Q_N 6u
u32 mq_frames;static u32 qs[Q_N],qm[Q_N],seen,v[MP_N*3],mn,last,len;static char line[300];   /* v: per M7 module the summed, the highest per-second load, the heaviest block */
u32 mq_t(void){return CYC;}
void mq_add(u32 q,u32 t0){u32 d=CYC-t0;qs[q]+=d>>4;if(d>qm[q])qm[q]=d;}
/* file thread (poll_all): the line nav2's tick built */
void mq_poll(void){u32 n=len;if(!n)return;u32 fil[22],done=0;for(u32 i=0;i<22;i++)fil[i]=0;
 if(!F_OPEN(fil,"\\BENTO_DIAG.log",0x32u)){F_WRITE(fil,line,n,&done);F_CLOSE(fil);}len=0;}

#pragma clang section text=".ovl.nav" rodata=".ovl.nav.ro"
#pragma clang attribute push (__attribute__((target("long-calls"))), apply_to=function)
static char *num(char *d,u32 x){char t[10];u32 n=0;do{t[n++]=(char)('0'+x%10u);x/=10u;}while(x);while(n)*d++=t[--n];return d;}
static char *str(char *d,const char *s){while(*s)*d++=*s++;return d;}
/* UI thread, nav2's overlay tick: the M7's newest window; once a minute the line */
__attribute__((noinline)) void mq_build(void){
 if(mq_frames==1u){W((void*)0xe000edfcu,0)|=1u<<24;W((void*)0xe0001000u,0)|=1u;}   /* DEMCR TRCENA, DWT CYCCNTENA (M4) */
 volatile u32 *p=PUB;u32 s=p[1],b=p[2];
 if(p[0]==0x3152504du&&s!=seen&&b){seen=s;mn++;
  for(u32 i=0;i<MP_N;i++){u32 si=i<8u?3u+i:19u+2u*(i-8u),pi=i<8u?11u+i:20u+2u*(i-8u);u32 a=p[si]/(b*1280u),k=p[pi]/1280u,*x=v+3*i;x[0]+=a;if(a>x[1])x[1]=a;if(k>x[2])x[2]=k;}}   /* cpu4: dn after the old 8 sum/peak pairs */
 u32 f=mq_frames;if(len||NOW-last<60000u||f<100u)return;last=NOW;
 static const char names[]=" tf= ld= dr= ml= ms= arp= live= rt= dn= | fr= n2= stp= wave= ovl= arr=";
 char *d=str(line,"mprof m7");const char *nm=names;u32 n=mn?mn:1u;
 for(u32 i=0;i<MP_N+Q_N;i++){
  do *d++=*nm;while(*nm++!='=');
  if(i<MP_N){u32 *x=v+3*i;d=num(d,x[0]/n);*d++='/';d=num(d,x[1]);*d++='/';d=num(d,x[2]);x[0]=x[1]=x[2]=0;}
  else{u32 q=i-MP_N;d=num(d,qs[q]/f*16u/240u);*d++='/';d=num(d,qm[q]/240u);qs[q]=qm[q]=0;}
  if(*nm==' '&&nm[1]=='|'){d=str(d," |");nm+=2;}}
 d=str(d," frames=");d=num(d,f);d=str(d," tx=");d=num(d,W((void*)0x240419d8u,0));d=str(d," over=");d=num(d,W((void*)0x240419dcu,0));   /* cpu3: M7 TX ring length (2048 Normal, 3072 Safe +2.7 ms) */*d++='\r';*d++='\n';mn=0;mq_frames=2;len=(u32)(d-line);
}
#pragma clang attribute pop
#pragma clang section text="" rodata=""

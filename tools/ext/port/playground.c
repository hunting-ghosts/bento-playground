/* Playground SD-card extension (format 1), exp26: the temporary "Pad Edit" tool and the persistence of Settings "Colours".
 * Built by tools/ext/port/build_ext.py against one finished 1.6.8 build; every native address here is a 1.6.8 address.
 * GPL-3.0-or-later.
 *
 * Hook 0 (Settings footer title): appends " Ext 1" (the extension format), as the proof did.
 * Hooks 1-3 (Settings, perf_ui.c -> port/ext_ui.c): the third Settings row ("Project") gets a "Pad Edit" switch in cell 6.
 *   On: that row is titled "Pads" and cells 1-4 become Track (1-8), Hue (0-359), Pastel (0-100) and Bright (0-100) of that
 *   track's pad LED colour; Colours (cell 5), Pad Edit and CPU Log stay. Bright and dim pad colours change together: hue
 *   moves both by the same amount, pastel and brightness scale both, so the dim state keeps its relation to the bright one.
 *   While Pad Edit is on, the top pad row shows the eight tracks' bright colours and the bottom row their dim colours
 *   (written on every change); Pad Edit off gives the pads back to the page (native pad rebuild).
 *   "Track" is the track number as the pads show it now: with Colours > 1 the edit goes to the colour that track wears.
 * Hook 4 (file thread, every idle pass): about 1.5 s after the last change, \Playground\pads.txt is written (Colours and
 *   every edited colour) and BENTO_DIAG.log (appended here, file thread) gets the current values ("pads: t1 bright r,g,b dim r,g,b", t = the track
 *   number at Colours 1, i.e. the firmware's colour slot; values are the table values of tools/playground_palette.py
 *   PAD_BRIGHT / PAD_DIM). At boot (init, file thread) pads.txt is read back: Colours and the edited colours.
 * The pad colour functions (tools/playground_palette.py) read the rotation word 240487F4 and, when set, this extension's
 * tables at 240487F8 (bright) / 240487FC (dim); K16 clears 24048000..24048800 at every boot, so without the extension
 * (or with an ext.bin for another image) the built-in colours are used and Colours starts at 1.
 * exp31: Settings "New Clip" and "Mixer Opens" lived in RAM only and were back at their defaults after every power-off
 * (New Clip 4 bars = Step Count 16). pads.txt keeps them in a line "session N" (N = New Clip | Mixer Opens << 4, the
 * resident perf_session); read at boot, applied on the UI thread (session_tick, from the Drummer's frame op). No file
 * is written while a clip plays: a pending save waits for the stop. */
#include "ext_api.h"
#include "ovl.h"
#define W(p,o) (*(volatile u32*)((u8*)(p)+(o)))
#define H(p,o) (*(volatile u16*)((u8*)(p)+(o)))
#define MODEL ((u8*)0x30025300u)
#define PADS (MODEL+0x19d0u)
#define REGISTRY (*(volatile u32*)0x30032de4u)
#define STATE ((volatile u32*)0x240487f4u)   /* [0] Colours rotation 0..7, [1] bright table, [2] dim table */
#define TICK (*(volatile u32*)0x3001fe2cu)
#define PAD_BRIGHT NFN(0x08142a38,u32(*)(u32))
#define PAD_DIM NFN(0x08142a98,u32(*)(u32))
#define PAD_FLUSH NFN(0x08125b5c,void(*)(void*))
#define PAD_REBUILD NFN(0x0813a880,void(*)(void*))
#define F_OPEN NFN(0x081204b4,u32(*)(void*,const char*,u32))
#define F_READ NFN(0x081207d0,u32(*)(void*,void*,u32,u32*))
#define F_WRITE NFN(0x08120970,u32(*)(void*,const void*,u32,u32*))
#define F_CLOSE NFN(0x08120ce0,u32(*)(void*))
#define SNPRINTF NFN(0x081890fa,int(*)(char*,u32,const char*,...))
/* Registry keys: empty after the native registry construction (1.6.8 whole-UI emulation), used by no resident code. */
enum {K_EDIT=0xb7,K_AUDIO=0xb8,K_HUE=0xb9,K_PASTEL=0xba,K_BRIGHT=0xab,K_PADVEL=0xed,K_FONT=0xe2};
#ifdef TESTMODUS
/* p171 Testmodus (7 Dec 2026; tools/port171/testmodus/rec.c, docs/port-1.7.1/TESTMODUS.md): Settings "Testmodus"
   (row Date and Time, cell 8 = the last; key B9, the gone Pad Edit tool's Hue): Aus | Taste | Taste+Seite |
   Taste+10s | Pruefung (guided test run, guide.c). Kept in pads.txt ("rekorder N"). The names live in SDRAM (tst_strings_o copies them there). */
#define K_TEST K_HUE
extern u32 tst_mode,tst_src;extern const char *tst_labels[5];static u32 tst_dirty;const char *tst_strings_o(void);void tst_poll(void);void tst_frame(void);void gd_boot(void);

#endif
/* exp36 (29 Nov 2026): Settings "Pad Velocity" (row Project, cell 7): "As saved" | "100". With "100" every drum pad
   (a pad cell of a track: child type 1 / 2 with property 73 = pad) gets Velocity (key 5F, velamount, -1000..1000 =
   -100..100 %) = 100 % whenever its track's pads change: a project opens, a kit or a sample loads (padvel_tick). Pads of
   a track that did not change keep what the owner turns afterwards. The post is the one the native pages make for a cell value (model D0 {cell, key,
   value}); the emulator cannot load samples (no audio core), so the cells and the post are not tested there - hardware.
   Key ED: empty after the native registry construction, used by no other code of ours. Kept in pads.txt ("padvel N"). */
static const char n_padvel[]="Pad Velocity";static const char *const padvel_names[2]={"As saved","100"};
static u32 opt_file,opt_ok,padvel; /* "padvel N" (bit 8: read), bit 0 = Pad Velocity 100 */
/* exp37 (29 Nov 2026): Settings "Font" (row Global Settings, cell 8): Rajdhani | Inter | Barlow | Geist (fonts.c).
   Key E2: empty after the native registry construction, used by no other code of ours. Kept in pads.txt ("font N"). */
static const char n_font[]="Font";static const char *const font_labels[4]={"Rajdhani","Inter","Barlow","Geist"};
extern u32 font_choice;static u32 font_file;
/* exp46 (2 Dec 2026, Bento_Audio_Buffer_Plan): Settings "Audio Buffer" (row Project, cell 6; key B8, the gone Pad
   Edit tool's). Every power-on runs Normal. Running Normal the list is Normal | Safe | Restart now: resting on "Restart
   now" for 1.5 s writes the request word 3800FFF0 (SRAM4, exp47) = 'PGAS' and restarts both cores (stock NVIC_SystemReset; unsaved
   changes are lost). The audio core then uses three output blocks (+2.7 ms, port/m7x_audio.cpp m7x_ring); its ring length
   word 240419F8 (0xC00) tells this page Safe is active: then the list is just "Safe +2.7ms" (back to Normal: power off). */
static const char n_audio[]="Audio Buffer";static const char *const audio_names[3]={"Normal","Safe +2.7ms","Restart now"};
static u32 audio_sel,audio_at;
#define AUDIO_SAFE (W((void*)0x3800fff0u,0)==0x50474153u) /* cpu2 (1.7.1): the M7 runs Safe exactly when it found the request word 'PGAS' at boot (m7core_res.c m7c_ring); the word survives soft resets only */
void font_tick(u32);void font_poll(void);
static const char n_edit[]="Pad Edit",n_track[]="Track",n_hue[]="Hue",n_pastel[]="Pastel",n_bright[]="Bright",n_row[]="Pads";
#ifdef EXT_FW171
#define PG_VERSION "1.1 p171 exp3k"   /* p171 s16: the Settings label showed the 1.6.8 "1.0 exp54"; same text as the image label */
#else
#define PG_VERSION "1.0 exp54"   /* exp54: the same text as the image label (Projects page) */
#endif
static const char path[]="\\Playground\\pads.txt",fmt_title[]="Playground " PG_VERSION;
static const char log_rot[]="pads: colours %d\r\n",log_slot[]="pads: t%d bright %d,%d,%d dim %d,%d,%d\r\n";
typedef struct {int h,s,v;} Hsv;
static u32 tab[16];                 /* bright[8], dim[8] (0x00RRGGBB), by colour slot */
static u32 ref[16];                 /* the colours an edit starts from (built-in or pads.txt) */
static u32 edited,edit,track,dirty,changed_at,saved_rot,file_ok;
static u32 sess_file,sess_saved,sess_ok; /* exp31: "session N" of pads.txt (bit 8: read), the value last written, applied */
u32 perf_session(u32,u32);
#define SHM W((void*)0x3000f65cu,0)
/* a clip plays = one of the M7's per-track play positions (shared +4888 + 16 x track) moved within the last 1.2 s */
static u32 pos_sum,pos_at;
static int playing(void){u32 m=SHM,x=0;if(!m)return 0;for(u32 t=0;t<8;t++)x=x*31u+W((void*)m,0x4888u+16u*t);
 if(x!=pos_sum){pos_sum=x;pos_at=TICK;}return TICK-pos_at<1200u;}
/* UI thread, every frame: the saved session values, once (perf_session makes the Settings state when needed) */
#define CHILD NFN(0x08134d76,int(*)(void*,void*,u32,void*))
#define TYPE NFN(0x08135490,u32(*)(void*,void*))
#define TRACK NFN(0x08134dbc,int(*)(void*,u32,u32*))
#define GETP NFN(0x08134a70,int(*)(void*,void*,u32,void*))
#define POST NFN(0x08141ea4,int(*)(void*,void*))
static u32 seen_cells[128],seen_files[128],seen_n,seen_at;
static int seen(u32 h,u32 f){for(u32 i=0;i<seen_n;i++)if(seen_cells[i]==h)return seen_files[i]==f;return 0;}
/* every 300 ms (exp36, maintainer: ALL drum pads to 100 when a kit / sample loads and when a project opens): a track whose pad
   cells changed since the last look - a new cell (project opened, kit loaded) or a cell with another sample file (a
   sample loaded onto a pad: the file child after the cell) - gets Velocity 100 % on EVERY one of its pads. Pads of an
   unchanged track keep what the owner turns. With "As saved" the cells are only noted.
   exp37 (exp36 on hardware: no change): exp36 posted model record D0, which is not what a native page posts for a
   cell value - the native encoder cells post CF {node handle, key, value} through the view chain (08171D94; measured on
   the Tracks page: CF {settings node 9, key, value}); CF on the model is what perf_ui posts for the project settings.
   Now CF {pad cell, 5F, 1000} + the model commit. The cause is INFERRED (no samples in the emulator); hardware decides. */
static void padvel_tick(void){
 if(TICK-seen_at<300u)return;seen_at=TICK;u32 now[128],nf[128],n=0,posted=0;
 for(u32 t=0;t<8;t++){u32 h=0,c=0,f=0,first=n,fresh=0;if(!TRACK((void*)MODEL,t,&h)||!h)continue;
  for(u32 i=0;i<128&&CHILD((void*)MODEL,&h,i,&c);i++){u32 ty=TYPE((void*)MODEL,&c),p=99;if(ty!=1&&ty!=2)continue;GETP((void*)MODEL,&c,0x73,&p);if(p>15)continue;
   f=0;if(!CHILD((void*)MODEL,&h,i+1,&f)||TYPE((void*)MODEL,&f)!=5)f=0;
   if(n<128){now[n]=c;nf[n]=f;n++;}if(!seen(c,f))fresh=1;}
  if(padvel&&fresh)for(u32 k=first;k<n;k++){u32 v=0,c2=now[k];GETP((void*)MODEL,&c2,0x5f,&v);if((int)v!=1000){u32 e[5]={EV171(0xcf),c2,0x5f,1000,0};POST((void*)MODEL,e);posted=1;}}}
 if(posted)NFN(0x081322cc,void(*)(void*))((void*)MODEL);   /* commit, as the project-setting posts */
 for(u32 i=0;i<n;i++){seen_cells[i]=now[i];seen_files[i]=nf[i];}seen_n=n;
}
static void audio_tick(void){
 if(audio_sel!=2u||AUDIO_SAFE||TICK-audio_at<1500u)return;
 volatile u32 *aircr=(volatile u32*)0xe000ed0cu;W((void*)0x3800fff0u,0)=0x50474153u;   /* exp47: SRAM4 (survives the reset; 24048800 was zeroed by the M7 startup) */
 __asm__ volatile("dsb":::"memory");*aircr=0x05fa0004u|(*aircr&0x700u);__asm__ volatile("dsb":::"memory");for(;;);
}
void session_tick(void){
 {extern u32 mq_frames;mq_frames++;}   /* exp3o: mprof.c */
#ifdef TESTMODUS
 tst_frame();
#endif
 audio_tick();padvel_tick();font_tick(sess_ok);if(sess_ok)return;if(font_file>>8&1u)font_choice=font_file&3u;if(sess_file>>8&1u)perf_session(1,sess_file&255u);sess_saved=perf_session(0,0);
 if(opt_file>>8&1u)padvel=opt_file&1u;opt_ok=1;sess_ok=1;}
static Hsv cur[8];
static char buf[512];

/* Release (4 Dec): the Settings footer title shows the release name instead of the image's build text
   ("P168 exp47 Ext 1"); PG_VERSION is the one place to change it. */
static void title(char *text,u32 capacity){if(capacity>sizeof fmt_title)SNPRINTF(text,capacity,fmt_title);}
/* Integer HSV: h 0..359, s and v 0..255. */
static Hsv hsv(u32 c){
 int r=(int)(c>>16&255u),g=(int)(c>>8&255u),b=(int)(c&255u),mx=r>g?r:g,mn=r<g?r:g;if(b>mx)mx=b;if(b<mn)mn=b;
 Hsv o;o.v=mx;o.s=mx?(255*(mx-mn)+mx/2)/mx:0;int d=mx-mn;
 if(!d)o.h=0;else if(mx==r)o.h=(60*(g-b)+(g<b?360*d:0))/d;else if(mx==g)o.h=120+60*(b-r)/d;else o.h=240+60*(r-g)/d;
 o.h=(o.h%360+360)%360;return o;
}
static int clamp(int x,int lo,int hi){return x<lo?lo:x>hi?hi:x;}
static u32 rgb(Hsv c){
 int h=(c.h%360+360)%360,s=clamp(c.s,0,255),v=clamp(c.v,0,255),i=h/60,f=h%60;
 int p=v*(255-s)/255,q=v*(255-s*f/60)/255,t=v*(255-s*(60-f)/60)/255,r,g,b;
 switch(i){case 0:r=v;g=t;b=p;break;case 1:r=q;g=v;b=p;break;case 2:r=p;g=v;b=t;break;case 3:r=p;g=q;b=v;break;case 4:r=t;g=p;b=v;break;default:r=v;g=p;b=q;}
 return (u32)r<<16|(u32)g<<8|(u32)b;
}
static u32 slot(void){return (track+STATE[0])&7u;}   /* the colour slot track (0..7) wears */
/* Bright = the edited HSV; dim keeps its relation to the reference pair: same hue shift, saturation and value scaled. */
static void apply(u32 k){
 Hsv b0=hsv(ref[k]),d0=hsv(ref[8+k]),c=cur[k],d;
 tab[k]=rgb(c);
 d.h=d0.h+c.h-b0.h;d.s=b0.s?d0.s*c.s/b0.s:c.s;d.v=b0.v?d0.v*c.v/b0.v:c.v*2/3;
 tab[8+k]=rgb(d);edited|=1u<<k;dirty=1;changed_at=TICK;
}
static void preview(void){
 for(u32 t=0;t<16;t++){u8 *e=PADS+t*16u;u32 c=t<8?PAD_BRIGHT(t):PAD_DIM(t-8u);W(e,0)=c;W(e,4)=c;W(e,8)=c;e[12]=0;e[13]=0;}
 PAD_FLUSH(PADS);
}
/* exp46: the Settings cells run from the FX overlay slot (resident space); the names and labels stay resident */
#pragma clang section text=".ovl.fx"
static int own(u32 key,const char *name,u32 type,int lo,int hi){
 u32 r=REGISTRY;if(!r)return 0;u8 *d=(u8*)(r+key*32u);
 if(H(d,0)&&W(d,4)!=(u32)name)return 0;
 for(u32 i=0;i<32;i+=4)W(d,i)=0;H(d,0)=(u16)key;d[2]=(u8)type;W(d,4)=(u32)name;W(d,16)=(u32)lo;W(d,20)=(u32)hi;return 1;
}
static int owned(u32 key){
 if(key==K_FONT){u32 r=REGISTRY;return r&&W((u8*)(r+key*32u),4)==(u32)n_font;}
 if(key==K_PADVEL){u32 r=REGISTRY;return r&&W((u8*)(r+key*32u),4)==(u32)n_padvel;}
 if(key==K_AUDIO){u32 r=REGISTRY;return r&&W((u8*)(r+key*32u),4)==(u32)n_audio;}
#ifdef TESTMODUS
 if(key==K_TEST){u32 r=REGISTRY;return r&&W((u8*)(r+key*32u),4)==(u32)tst_strings_o();}
#endif
 return 0;   /* exp37: the Pad Edit tool (Pad Edit, Track, Hue, Pastel, Bright) is gone; colours saved in pads.txt still load */
}
__attribute__((used,noinline)) void pg_rows_o(void *out){
 if(own(K_FONT,n_font,7,0,3)){u8 *d=(u8*)(REGISTRY+K_FONT*32u);W(d,8)=(u32)font_labels;W(d,12)=4;H(out,0x14+0*16+7*2)=K_FONT;}
 {u32 safe=AUDIO_SAFE;if(own(K_AUDIO,n_audio,7,0,safe?0:2)){u8 *d=(u8*)(REGISTRY+K_AUDIO*32u);W(d,8)=(u32)(safe?audio_names+1:audio_names);W(d,12)=safe?1u:3u;H(out,0x14+2*16+5*2)=K_AUDIO;}}
 #ifdef TESTMODUS
 if(own(K_TEST,tst_strings_o(),7,0,4)){u8 *d=(u8*)(REGISTRY+K_TEST*32u);W(d,8)=(u32)tst_labels;W(d,12)=5;H(out,0x14+1*16+7*2)=K_TEST;}
 #endif
 if(own(K_PADVEL,n_padvel,7,0,1)){u8 *d=(u8*)(REGISTRY+K_PADVEL*32u);W(d,8)=(u32)padvel_names;W(d,12)=2;H(out,0x14+2*16+6*2)=K_PADVEL;}
}
__attribute__((used,noinline)) int pg_get_o(u32 key,void *out){
 if(!owned(key))return 0;if(key==K_PADVEL){W(out,0)=padvel;return 1;}if(key==K_FONT){W(out,0)=font_choice&3u;return 1;}if(key==K_AUDIO){W(out,0)=AUDIO_SAFE?0u:audio_sel;return 1;}
#ifdef TESTMODUS
 if(key==K_TEST){W(out,0)=tst_mode;return 1;}
#endif
 return 0;
}
__attribute__((used,noinline)) int pg_set_o(u32 key,int value){
 if(!owned(key))return 0;if(key==K_PADVEL){padvel=value>0;dirty=1;changed_at=TICK;return 1;}
 if(key==K_FONT){font_choice=(u32)clamp(value,0,3);dirty=1;changed_at=TICK;return 1;}
 if(key==K_AUDIO){audio_sel=AUDIO_SAFE?0u:(u32)clamp(value,0,2);audio_at=TICK;return 1;}
#ifdef TESTMODUS
 if(key==K_TEST){tst_mode=(u32)clamp(value,0,4);dirty=1;tst_dirty=1;changed_at=TICK;return 1;}
#endif
 return 0;
}
#pragma clang section text=""
static void rows(void *out){if(ovl_use(OVL_FX))pg_rows_o(out);}
static int get(u32 key,void *out){return ovl_use(OVL_FX)?pg_get_o(key,out):0;}
static int set(u32 key,int value){return ovl_use(OVL_FX)?pg_set_o(key,value):0;}
/* pads.txt: "colours N" and "tK r g b r g b" (bright, dim) per edited slot K (1..8). */
static char *num(char *p,u32 v){char t[10];u32 n=0;do{t[n++]=(char)('0'+v%10u);v/=10u;}while(v);while(n)*p++=t[--n];return p;}
static char *word(char *p,const char *w){while(*w)*p++=*w++;return p;}
static const char log_path[]="\\BENTO_DIAG.log";
/* Appends to \BENTO_DIAG.log (file thread only, like the black box). */
/* exp28: only what changed since the last log (the first log of a boot: every edited slot). */
/* exp49c: the colour-slot value log (exp28) is gone - resident room for the Stepper patch-load fix */
static void log_values(void){}
static void save(void){
 u32 ses=sess_ok?perf_session(0,0):sess_file&255u;
 char *p=word(buf,"colours ");p=num(p,STATE[0]+1u);p=word(p,"\r\n");
 p=word(p,"session ");p=num(p,ses);p=word(p,"\r\n");sess_saved=ses;
 p=word(p,"padvel ");p=num(p,opt_ok?padvel:opt_file&255u);p=word(p,"\r\n");
 p=word(p,"font ");p=num(p,sess_ok?font_choice&3u:font_file&255u);p=word(p,"\r\n");
#ifdef TESTMODUS
 p=word(p,"rekorder ");p=num(p,tst_mode);p=word(p,"\r\n");
#endif
 for(u32 k=0;k<8;k++){if(!(edited>>k&1u))continue;*p++='t';p=num(p,k+1u);
  for(u32 j=0;j<6;j++){*p++=' ';p=num(p,tab[k+8*(j/3)]>>(16-8*(j%3))&255u);}p=word(p,"\r\n");}
 u32 fil[22],done=0;for(u32 i=0;i<22;i++)fil[i]=0;
 if(F_OPEN(fil,path,10u))return;                       /* FA_CREATE_ALWAYS | FA_WRITE */
 F_WRITE(fil,buf,(u32)(p-buf),&done);F_CLOSE(fil);saved_rot=STATE[0];log_values();
}
#ifdef TESTMODUS
/* p171 Testmodus (resident room): the boot-only code (pads.txt read, SDRAM reserve, init) runs from the overlay slot.
   ext.bin carries it at the slot address (section .ovl.boot, build_ext.py); the loader copies the whole file into SRAM4
   and calls init once, before ext_ovl.bin is read - no overlay can be in the slot yet, and no hook runs before init
   returns. Later overlay swaps overwrite it; it is never called again. */
#pragma clang section text=".ovl.boot" rodata=".ovl.boot.ro"
#pragma clang attribute push (__attribute__((target("long-calls"))), apply_to=function)
#endif
#ifdef TESTMODUS
/* exp3d2 (hardware: no Testlog folder at all): the Testmodus can also be switched on by a file, independent of the
   Settings cell: \Playground\testmodus.on (empty = Taste+Seite; first character 1 / 2 / 3 = that mode). It wins over
   pads.txt; switching off in Settings works for this boot only while the file is there. Boot code (slot). */
static const char tst_file[]="\\Playground\\testmodus.on";
static void tst_file_load(void){
 u32 fil[22],got=0;char c=0;for(u32 i=0;i<22;i++)fil[i]=0;
 if(F_OPEN(fil,tst_file,1u))return;F_READ(fil,&c,1u,&got);F_CLOSE(fil);
 tst_mode=got&&c>='1'&&c<='4'?(u32)(c-'0'):2u;tst_src=2u;
}
#endif
static void load(void){
 u32 fil[22],got=0;for(u32 i=0;i<22;i++)fil[i]=0;
 if(F_OPEN(fil,path,1u))return;
 u32 r=F_READ(fil,buf,sizeof(buf)-1u,&got);F_CLOSE(fil);if(r)return;buf[got]=0;file_ok=1;
 u32 v[8],n=0,line_t=0,line_c=0,line_s=0,line_o=0,line_f=0,line_r=0;(void)line_r;
 for(char *p=buf;;p++){
  char c=*p;
  if(c>='0'&&c<='9'){if(n<8){v[n]=0;while(*p>='0'&&*p<='9'){v[n]=v[n]*10u+(u32)(*p-'0');p++;}n++;p--;}continue;}
  if(c=='t'&&!n)line_t=1;else if(c=='c'&&!n)line_c=1;else if(c=='s'&&!n)line_s=1;else if(c=='p'&&!n)line_o=1;else if(c=='f'&&!n)line_f=1;
#ifdef TESTMODUS
  else if(c=='r'&&!n)line_r=1;
#endif /* "padvel N": no t / c / s in the word */
  if(c=='\n'||!c){
   if(line_c&&n==1&&v[0]>=1&&v[0]<=8)STATE[0]=v[0]-1u;
   if(line_s&&!line_c&&!line_t&&n==1&&(v[0]&15u)<=7u&&v[0]<32u)sess_file=v[0]|0x100u; /* "session N" */
   if(line_o&&!line_s&&!line_c&&!line_t&&n==1&&v[0]<2u)opt_file=v[0]|0x100u; /* exp36 "padvel N" */
   if(line_f&&!line_s&&!line_c&&!line_o&&n==1&&v[0]<4u)font_file=v[0]|0x100u; /* exp37 "font N" (an older ext.bin: a t-line with one number, ignored) */
   if(line_t&&n==7&&v[0]>=1&&v[0]<=8){u32 k=v[0]-1u,ok=1;for(u32 j=1;j<7;j++)if(v[j]>255u)ok=0;
    if(ok){ref[k]=tab[k]=v[1]<<16|v[2]<<8|v[3];ref[8+k]=tab[8+k]=v[4]<<16|v[5]<<8|v[6];edited|=1u<<k;}}
#ifdef TESTMODUS
   if(line_r&&!line_c&&n==1&&v[0]<5u){tst_mode=v[0];tst_src=1u;}   /* "rekorder N" (no t / c / s / p / f in the word; "colours" has an r) */
#endif
   n=line_t=line_c=line_s=line_o=line_f=line_r=0;if(!c)break;
  }
 }
}
/* exp38: the extension's .bss is in SDRAM, C7FC0000..C8000000 (ext.ld; exp3m: 256 KB; exp45: 128 KB, was 64 KB; exp54: 192 KB): taken off the top of the native bump heap
   once per boot, before anything else runs. Refused (init returns 7, the loader logs "ext: skipped code=7 no SDRAM" and
   no hook runs) unless the heap end is still the stock C8000000 and 64 KB + 256 KB of room stay for the native code. */
#define HEAP_PTR (*(volatile u32*)0x3000004cu)
#define HEAP_END (*(volatile u32*)0x30000048u)
extern u32 __xbss_start[],__xbss_end[];
static u32 xram_reserve(void){
 u32 e=HEAP_END,p=HEAP_PTR;
 if(e==0xc7fc0000u&&p<=e)goto zero;            /* a warm restart of the extension in the same boot */
 if(e!=0xc8000000u||!p||p>0xc7fc0000u-0x40000u)return 7u;
 HEAP_END=0xc7fc0000u;__asm__ volatile("dsb":::"memory");
 zero:for(u32 *w=__xbss_start;w<__xbss_end;w++)*w=0;
 return 0;
}
static void init_rest(void);
static u32 init(void){u32 r=xram_reserve();if(r)return r;init_rest();return 0;}
static void init_rest(void){
 u32 rot=STATE[0]&7u;STATE[1]=STATE[2]=0;
 for(u32 k=0;k<8;k++){u32 t=(k-rot)&7u;ref[k]=tab[k]=PAD_BRIGHT(t);ref[8+k]=tab[8+k]=PAD_DIM(t);}
 load();
#ifdef TESTMODUS
 tst_file_load();gd_boot();   /* Pruefung: pruefung.txt, pr.pos, font (tools/port171/testmodus/guide.c) */
#endif
 for(u32 k=0;k<8;k++)cur[k]=hsv(tab[k]);
 saved_rot=STATE[0];
 __asm__ volatile("dsb":::"memory");STATE[1]=(u32)tab;STATE[2]=(u32)(tab+8);
 if(file_ok&&edited)log_values();
}
#ifdef TESTMODUS
#pragma clang attribute pop
#pragma clang section text="" rodata=""
#endif
static void poll(void){
 if(STATE[0]!=saved_rot&&!dirty){dirty=1;changed_at=TICK;}
 if(sess_ok&&perf_session(0,0)!=sess_saved&&!dirty){dirty=1;changed_at=TICK;}
 int busy=playing();
 #ifdef TESTMODUS
 if(dirty&&TICK-changed_at>1500u&&(!busy||tst_dirty)){dirty=0;tst_dirty=0;save();}   /* exp3d2: a Testmodus change is saved even while a clip plays (a power-off before the stop lost it) */
 #else
 if(dirty&&TICK-changed_at>1500u&&!busy){dirty=0;save();}
 #endif
}
void ovl_fx_picture(void*,void*,u32);void ovl_poll(void); /* exp39: ovl.c (fx_picture is in the FX overlay) */int drum(u32,u32,u32);void drum_poll(void); /* fxpic.c, drummer_view.c (exp28) */
void m7x_poll(void); /* exp36 Part B: M7 extension loader (m7x.c) */
void stp_poll(void) __attribute__((weak)); /* exp40: berlin_view.c diagnostics */
static void poll_all(void){
#ifdef TESTMODUS
 tst_poll();
#endif
 poll();drum_poll();m7x_poll();font_poll();ovl_poll();{void mq_poll(void);mq_poll();}if(stp_poll)stp_poll();}
int pg_playing(void){return playing();} /* fonts.c: no card read while a clip plays */
int ui30(u32,u32,u32,u32,u32); /* exp30: seqview.c */
int pages(u32,u32,u32,u32,u32); /* exp54: ovl.c */
int n2_drum(u32,u32,u32); /* nav2: hook 6 goes through nav2.c (the 2:8 second level first), then drum() */
EXT_HEADER(init,(void*)title,(void*)rows,(void*)get,(void*)set,(void*)poll_all,(void*)ovl_fx_picture,(void*)n2_drum,(void*)ui30,(void*)pages);

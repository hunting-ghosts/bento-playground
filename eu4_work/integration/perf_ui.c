#include "native_ids.h" /* 1.6.8 port: NKEY/NUI */
/* P1 performance page (M4).
 *
 * PROJ opens Perform directly. Perform, Macro and combined Settings use the
 * native four-row GenericProperties host; Proj keeps the native file browser.
 *
 * Perform shows Macros, Chord and Arp in three rows. Settings
 * keeps Global first, Date and Time second (native Set Time), and Pads third.
 * Tempo/key stay on the existing overlay; the project settings backend is
 * unchanged.
 *
 * Fixed velocity reaches M7 through EuControl.reserved[1] (see live_shared.h);
 * the M7 pad-press hook rewrites the press pressure.
 * Chord (P3): per track On/Off, Type (incl. Diatonic / Diatonic 7,
 * which follow the project Root/Scale), Voicing, Inversion. While on, the
 * selected pitched track's keyboard pads play the chord on their own pitch
 * through the CH6 chord audition (ChordMail). Live chord mode (SEQ double-tap
 * in the piano roll) keeps priority on its own track. */
#include "live_shared.h"
#include "macro_display.h"
#include "encoder_speed.h"
#include "clip_motion.h"
#include "../../chord_work/chords.h"
/* P7 (report on 1.6P6):
 * - BPM/Swing/Root/Scale live on the project settings node (08133E54), not on
 *   30030164 (the selection context); reads showed 0 and writes went nowhere.
 * - Voicing "Smooth": each chord takes the inversion/octave closest to the
 *   last chord played on the pads.
 * - The last played chord's name comes from the existing ChordPub press path.
 * - Chord edits here bump a per-track version, so SEQ chord mode adopts them.
 * - The header chord symbol is gone (overlaps the counter). */
#define PROJECT ((void*)0x30030164u)
#define LOCK_HELD W((void*)0x24048d60u,8)
#define LOCK_USED W((void*)0x24048d60u,12)
#define CONSUMED W((void*)0x24048d70u,0)
#define TICK W((void*)0x3001fe2cu,0)
#define PERF_MAGIC 0x31465250u
#define KEY_BPM 0x8cu
#define KEY_SCALE 0x8du
#define KEY_ROOT 0x8eu
#define KEY_SWING 0x8fu
#define KEY_TAP 0x101u
#define KEY_OCTAVE NKEY(0x178u)
#define KEY_FIXED 0x102u
#define KEY_VELOCITY 0x11cu
#define KEY_CHORD 0x104u
#define KEY_CTYPE 0x132u
#define KEY_VOICING NKEY(0x14au)
#define KEY_INVERSION NKEY(0x144u)
#define CHORD_TYPES 17u /* 15 shapes + Diatonic + Diatonic 7 */
/* P28 arpeggiator: per-track Arp (Off/On/Latch), Mode, Rate, Octaves,
   Gate. Keys found empty after native registry
   construction and used nowhere else in the repo. */
#define KEY_ARP 0xa6u
/* p171 arphold (6 Dec; arp_shared.h ARP_HOLD): 1.7.1 adds "Hold" after Latch (value 3). Hold is no background
   latch: switching tracks lets its notes go (only value 2 becomes arp_bg in perf_tick). */
#if BENTO_FW==171
#define ARP_ON_MAX 3
#else
#define ARP_ON_MAX 2
#endif
#define KEY_AMODE 0xa7u
#define KEY_ARATE 0xaau
#define KEY_AOCT 0xb2u
#define KEY_AGATE 0xb3u
#define TR_KEY 0x9du      /* exp29: Transpose / Mode (live_ui.c tr_get/tr_set), moved here from the melodic Seq view */
#define TR_MODE_KEY 0x9eu
#define KEY_RAMT 0xb6u /* R6.14 per-track Ratchet amount; empty after native registry construction, unused elsewhere */
#define PRT __attribute__((section(".text.bank1d")))
#include "ratchet_ui.h"
#include "ui_native.h"
#define CHORD_DEFAULT_TYPE 15u
#define PERF_TRACKS 16u
/* Macro detail is selected with Down; Settings/Projects remain in the menu. */
#define PERF_TAB 0x1071u
#define MACRO_TAB 0x1072u
#define SETTINGS_TAB 0x1074u
#define PROJECT_TAB 0x1075u
#define MOTION_TOGGLE 0x1076u
#define TAP_ACTION 0x1073u /* run 18: Perform footer "Tap" (free id: no other user in the repo) */
#define PROJ_TAB_WIDGETS ((u8*)0x30034d48u+NOFF_ROOT_TABS+0xceu) /* header root tab widgets, +CE: left divider */
int header_fixed_tab(void*,unsigned,unsigned,const char*,int);
int header_fixed_action(void*,unsigned,unsigned,const char*,int);
void macro_view_set(int);void macro_touch(u32);void macro_binding_tap(u32,u32);void macro_select(u32);void macro_disarm(void);void macro_title(char*);
u32 perf_macro_focus(int);
int fx_screen_active(void);
typedef struct {u32 handle,on,velocity,chord,type,voicing,inversion,ver,arp,amode,arate,aoct,agate,rcut;} PerfTrack; /* rcut = 100 - Ratchet amount, so every zeroed entry is 100 % */
#define SMOOTH 3u
typedef struct {
 u32 magic,active,view,nav,previous,left_down,arrow_down,published,tap_last,tap_count,taps[4];
 PerfTrack tracks[PERF_TRACKS];char titles[4][32];
 u32 chord_sig,chord_serial,chord_pub;const char *type_names[CHORD_TYPES];
 u32 in_get,pad,pad_serial,pad_since,ref_n;int ref[CH_MAX_VOICES];u8 count[12];signed char off[12][CH_MAX_VOICES];char name[12];u32 name_track,pads_rebind;
 u32 trk_held,trk_used,trk_page;u8 trk_saved[256]; /* P20: pad colours while TRACKS is held */
 u32 arp_pub; /* P28 */
 u32 mview,macro_edit; /* Macro view: overview or selected-column detail */
 void *workflow;
 u32 focus,macro_focus,touch_bar;
 u8 tap_rate,tap_bpm,tap_rebuild; /* p171 s17: tap_rebuild = build the Perform page again at the next tick; exp44: Rate <> Gate and BPM <> Swing tap pairs on Perform */
 int touch_x,touch_y;
 EncoderSpeed encoder_speed; /* Session-wide, deliberately not project data. */
 u32 mixer_opens; /* exp22: 0 = MIXER opens on Track (default), 1 = on Level; session-wide like Enc Speed */
 EncoderFraction fx_fraction[8];
 u32 fx_fraction_next;
 u32 accel_slot,accel_history[17]; /* run 6: native acceleration history of the control being turned */
 ClipMotion motion;
 u32 mute_bank;
 u32 proj_down,proj_up,proj_armed,proj_pressed;
 u32 native_fx_view;
 u32 arp_bg; /* R4: track handle whose Latch keeps playing after a switch */
 u32 hold_gen,hold_view; /* run 19: the view of ours that was open when a K16 hold (LAUNCH/MIXER) navigated away */
 void *diag; /* run 22: port/diag_ui.c CPU log state (1.6.8) */
 PerfTrack undo;u32 undo_kind; /* exp14: Perform burger Undo - 1 = the Reset Chord/Arp before, 2 = Clear Motion (native Undo) */
 u32 md_tick,md_ok,md_seq,md_pos,md_owner; /* exp14: display follows Motion playback */
 u32 new_clip; /* exp25 item 8: Settings "New Clip", index into new_clip_names + 1 (0 = never set: the stock length; exp33: that is 1 bar = 16 steps at 1/16, it read "4 bars" because bars_ui.c counted a step as a quarter); session-wide like Mixer Opens */
#if BENTO_FW==171
 u8 alast[PERF_TRACKS]; /* exp3m: the Arp mode a tap switches back on (per entry) */
 u32 macro_tgt; /* exp3r: the selected target (0..2) of the focused macro on the Macro view's main area */
 u32 ttrack; /* exp3m (gesture 21): the track whose name the footer shows (+1), a change re-applies the footer */
#endif
} Perf;
void **perf_state_slot(void);
static const char tr_name[]="Transpose",trm_name[]="Mode";static const char *const trm_names[2]={"Chromatic","Diatonic"};
static const char tap_name[]="Tap Tempo",fixed_name[]="Fixed Vel",velocity_name[]="Velocity",chord_name[]="Chord",ctype_name[]="Type",voicing_name[]="Voicing",inversion_name[]="Inversion";
static const char *const voicing_names[4]={"Close","Open","Drop 2","Smooth"};
static const char arp_name[]="Arp",amode_name[]="Arp Mode",arate_name[]="Rate",aoct_name[]="Octaves",agate_name[]="Gate",ramt_name[]="Ratchet";
#if BENTO_FW==171
static const char *const arp_names[4]={"Off","On","Latch","Hold"};
#else
static const char *const arp_names[3]={"Off","On","Latch"};
#endif
static const char *const amode_names[5]={"Up","Down","Up/Down","As Played","Random"};
static const char *const arate_names[8]={"1/4","1/4T","1/8","1/8T","1/16","1/16T","1/32","1/32T"};
static const char encoder_speed_name[]="Enc Speed";
#if BENTO_FW>=168
/* Run 22: Settings "CPU Log" On/Off (port/diag_ui.c). Key BB: empty after native registry construction (1.6.8,
   whole-UI emulation) and used by no other code of ours; a foreign owner disables only this optional field. */
#define CPU_LOG_KEY 0xbbu
static const char cpu_log_name[]="CPU Log";
int diag_cpu_log(int);void settime_enable(void);void settime_apply(void*);
static int cpu_log_owned(void){u32 r=W((void*)0x30031484u,0);return r&&W((void*)(r+CPU_LOG_KEY*32),4)==(u32)cpu_log_name;}
#endif
static const char *const encoder_speed_names[4]={"Default","Slow","Fast","Faster"};
/* exp22 (23 Nov): Settings row "Project": the stock project MIDI input (keys 13 / 14 on the project settings
   node, natively "ProjMidiInPrt" / "ProjMidiInCh", unreachable since the stock Project Settings page went), "Mixer Opens"
   (key BC: empty after the native registry construction, used by no other code of ours) and CPU Log. */
#define MIXER_OPENS_KEY 0xbcu
#define KEY_PROJ_MIDI_PORT 0x13u
#define KEY_PROJ_MIDI_CH 0x14u
static const char mixer_opens_name[]="Mixer Opens",midi_port_name[]="MIDI In Port",midi_ch_name[]="MIDI In Ch";
static const char *const mixer_opens_names[2]={"Track","Level"};
static int mixer_opens_owned(void){u32 r=W((void*)0x30031484u,0);return r&&W((void*)(r+MIXER_OPENS_KEY*32),4)==(u32)mixer_opens_name;}
/* exp25 item 8 (24 Nov: "yes definitly"): Settings row "Project", cell 4: the length of newly created clips.
   Key BD: empty after the native registry construction (1.6.8 whole-UI emulation), used by no other code of ours. */
#define NEW_CLIP_KEY 0xbdu
static const char new_clip_name[]="New Clip";
static const char *const new_clip_names[7]={"1 bar","2 bars","4 bars","8 bars","16 bars","32 bars","64 bars"};
static int new_clip_owned(void){u32 r=W((void*)0x30031484u,0);return r&&W((void*)(r+NEW_CLIP_KEY*32),4)==(u32)new_clip_name;}
/* exp26 item 2: Settings row "Project", cell 5: "Colours" 1..8 = the colour of the fixed eight-colour sequence that
   track 1 starts with (the order stays, it wraps; 1 = the assignment before exp26). The rotation byte is read by the
   native track colour functions (screen 08140EBC, pad LEDs bright 08140EF0 / dim 08140F50), which
   tools/playground_palette.py makes rotate, so every user of them follows (our pages, native pages, the pads). Byte
   word 240487F4 (K16 clears 24048000..24048800 at every boot: default 1). Session-wide; the SD-card extension may keep it.
   Key BE: empty after the native registry construction (1.6.8 whole-UI emulation), used by no other code of ours. */
#define COLOURS_KEY 0xbeu
#define COLOUR_ROT (*(volatile u32*)0x240487f4u) /* tools/playground_palette.py COLOUR_STATE */
static const char colours_name[]="Colours";
static int colours_owned(void){u32 r=W((void*)0x30031484u,0);return r&&W((void*)(r+COLOURS_KEY*32),4)==(u32)colours_name;}
static int project_config_key(u32 key){return key==KEY_PROJ_MIDI_PORT||key==KEY_PROJ_MIDI_CH;}
static int encoder_speed_owned(void){
 u32 r=W((void*)0x30031484u,0);
 return r&&W((void*)(r+ENCODER_SPEED_KEY*32),4)==(u32)encoder_speed_name;
}
int arp_publish(u32 on,u32 track,u32 mode,u32 rate,u32 octaves,u32 gate,u32 bpm,u32 background,u32 swing);
int chord_audition_publish(int active,const u8 *count,const signed char *off,u32 velocity);
u32 chord_mail_serial(void);int chord_diatonic(int root,int seventh);unsigned chord_live_owner(void);int chord_pad_pitch(unsigned pad);u32 chord_pub_serial(void);
/* The project settings node that owns BPM 8C, Scale 8D, Root 8E, Swing 8F. */
#define SETTINGS_CLOCK_Y 256u /* top 198: between the row's names (184) and values (212) */
#define settings ui_settings_handle
__attribute__((weak,noinline,section(".text.sls"))) u32 ui_settings_handle(void){u32 h=0;return NFN(0x08133e54,int(*)(void*,u32*))(MODEL,&h)?h:0;}
#define zero ui_zero
__attribute__((weak,noinline,section(".text.sls"))) void ui_zero(void *p,u32 n){for(u32 i=0;i<n;i++)((u8*)p)[i]=0;}
static Perf *perf(int create){
 void **slot=perf_state_slot();if(!slot)return 0;Perf *s=*slot;
 if(s)return s->magic==PERF_MAGIC?s:0;if(!create)return 0;
 u32 bytes=(sizeof(Perf)+31u)&~31u;s=(void*)ui_alloc(bytes,bytes+32);if(!s)return 0;zero(s,sizeof(*s));s->magic=PERF_MAGIC;*slot=s;return s;
}
__attribute__((used,retain)) int encoder_speed_delta(void *slot,int delta){
 Perf *s=perf(0);if(!s||!slot)return delta;
 return encoder_speed_scale(&s->encoder_speed,(u32)slot,W(slot,0x34),H(slot,0x9c),delta);
}
static __attribute__((section(".stepstrings"))) EncoderFraction *encoder_fraction(Perf *s,void *slot,u32 key){
 EncoderFraction *f=0;
 for(u32 i=0;i<8;i++)if(s->fx_fraction[i].slot==(u32)slot){f=&s->fx_fraction[i];break;}
 if(!f){f=&s->fx_fraction[s->fx_fraction_next++&7u];zero(f,sizeof(*f));f->slot=(u32)slot;}
 if(f->handle!=W(slot,0x34)||f->key!=key){f->handle=W(slot,0x34);f->key=key;f->remainder=0;}
 return f;
}
static const u32 octave_curve[17]={65536,68438,71468,74632,77936,81386,84990,88752,92682,96785,101070,105545,110218,115098,120194,125515,131072};
static __attribute__((section(".steptext"))) u32 frequency_position(u32 hz){
 u32 octave=0,base=20;while(hz>=base*2u&&octave<9){base*=2;octave++;}
 u32 ratio=(hz<<16)/base,i=0;while(i<15&&ratio>=octave_curve[i+1])i++;
 return (octave<<16)+(i<<12)+((ratio-octave_curve[i])<<12)/(octave_curve[i+1]-octave_curve[i]);
}
static __attribute__((section(".steptext"))) u32 position_frequency(u32 position){
 u32 octave=position>>16,i=(position>>12)&15u,fraction=position&4095u;
 u32 ratio=octave_curve[i]+((octave_curve[i+1]-octave_curve[i])*fraction+2048u)/4096u;
 return (u32)(((unsigned long long)(20u<<octave)*ratio+32768u)>>16);
}
static __attribute__((section(".mixstrip"))) void encoder_no_acceleration(void *slot){
 NFN(0x081722cc,void*(*)(void*))((u8*)slot+0x38);
 /* Native acceleration reads every timestamp, including unused history slots. */
 u32 now=W((void*)0x30035f40u,0);
 for(u32 i=0;i<8;i++)W(slot,0x3c+i*8)=now;
}
/* Run 6 (1.6.8 hardware: our controls are much slower than native ones, macros worst).
 * A native control multiplies every turn by 1..6 (08172310: the last eight turns over the time they
 * took, pushed by 081722F4) before it quantises. Controls that scale a turn themselves (macros,
 * Track FX, wide number fields) had no acceleration at all. They now get exactly the native factor,
 * from the native functions, over the raw turns of the control being turned. */
__attribute__((used,retain)) int encoder_native_accel(void *slot,int delta){
 Perf *s=perf(1);if(!s||!delta)return delta;
 if(s->accel_slot!=(u32)slot){s->accel_slot=(u32)slot;zero(s->accel_history,sizeof(s->accel_history));}
 NFN(0x081722f4,void(*)(void*,int,u32))(s->accel_history,delta,W((void*)0x30035f40u,0));
 return delta*NFN(0x08172310,int(*)(void*))(s->accel_history);
}
/* P168 exp5 (Track FX EQ/compressor steps "wrong", "uneven / jumpy", worst on EQ frequency, gain
 * and Q). Run 6 spread every range over 160000 units, so a range of 5 (Q) or 24 (gain) values took 32000 or
 * 6667 units per value: a native whole-number step (12800 units) moved Q 0.4 and gain 1.92 values, i.e.
 * 0/1 and 1/2 value jumps from one step to the next. Now a value takes a fixed number of units that
 * divides the native step: ranges up to 24 values move exactly like a native whole number (one value per
 * 12800), ranges up to 100 by the largest divisor of 12800 that still sweeps them in 160000 units, wider
 * ranges (Release) keep the exact span. Frequency moves on a fixed grid of 200 logarithmic points
 * (20 Hz..20 kHz, 3.5 % apart, at least 1 Hz apart), 800 units per point. The native acceleration
 * (factor 1..6) is applied once, before. */
static u32 fx_step_units(int range){
 /* Run 21 (exp8b: dB gains and Ratio "take forever"; Hz feels right = a sweep in ~160000 units): ranges of
    13..24 values move two values per native step (6400 units: Ratio 1..20, Drive 0..24, Level -12..12 dB); up to 12
    values (Makeup 0..12 dB, switches, Mode, Track) stay one value per native step. */
 if(range<=12)return 12800;if(range<=24)return 6400;if(range>100)return 0;
 u32 q=160000u/(u32)range;while(12800u%q)q--;return q;
}
static u32 fx_freq_at(int p){
 u32 hz=position_frequency((u32)((unsigned long long)frequency_position(20000)*(u32)p/200u));
 if(hz<20u+(u32)p)hz=20u+(u32)p;return hz>20000u?20000u:hz;
}
static int encoder_frequency_delta(void *slot,int delta,int per){
 Perf *s=perf(1);if(!s)return delta;
 u32 hz=W(slot,0xa0),quantum=W(slot,0x88);if(hz<20||hz>20000||!quantum||quantum>160000u)return delta;
 delta=encoder_native_accel(slot,delta);
 EncoderFraction *f=encoder_fraction(s,slot,H(slot,0x9c));
 int p=0,top=200;while(p<top){int m=(p+top)/2;if(fx_freq_at(m)<hz)p=m+1;else top=m;} /* first point >= hz */
 if(p&&hz-fx_freq_at(p-1)<fx_freq_at(p)-hz)p--; /* an older value off the grid counts from its nearest point */
 long long value=(long long)delta+f->remainder,steps=value/per;f->remainder=(int)(value-steps*per);
 long long n=p+steps;if(n<0)n=0;if(n>200)n=200;
 u32 next=fx_freq_at((int)n);
 encoder_no_acceleration(slot);
 return ((int)next-(int)hz)*(int)quantum;
}
/* Keep substeps outside the native row: a model refresh rebinds its quantizer.
 * The full-turn scale must not also inherit velocity-dependent acceleration.
 * q = units per value (Track FX, fx_step_units); 0 = one sweep of the range per 160000 units. */
static int encoder_step_delta(void *slot,int delta,int *ok,u32 q){
 *ok=0;if(!slot||!delta)return delta;
 int lo=(int)W(slot,0x450),hi=(int)W(slot,0x454);u32 key=H(slot,0x9c),quantum=W(slot,0x88);
 if(!quantum||quantum>160000u||hi<=lo)return delta;
 Perf *s=perf(1);if(!s)return delta;*ok=1;
 delta=encoder_native_accel(slot,delta);
 EncoderFraction *f=encoder_fraction(s,slot,key);
 int num=q?1:hi-lo,den=q?(int)q:160000;
 long long value=(long long)delta*num+f->remainder;
 long long steps=value/den,out=steps*quantum;
 encoder_no_acceleration(slot);
 if(out>0x15555555){f->remainder=0;return 0x15555555;}
 if(out<-0x15555555){f->remainder=0;return -0x15555555;}
 f->remainder=(int)(value-steps*den);return (int)out;
}
__attribute__((used,retain)) int encoder_span_delta(void *slot,int delta,int *ok){return encoder_step_delta(slot,delta,ok,0);}
/* exp29 (Pad Octave on Perform far too sensitive): one octave per detent (12800 units), never more in one turn,
   no acceleration. */
static __attribute__((noinline)) int octave_delta(Perf *s,void *slot,int delta){
 u32 quantum=W(slot,0x88);if(!quantum||quantum>160000u)return delta;
 EncoderFraction *f=encoder_fraction(s,slot,H(slot,0x9c));long long v=(long long)delta+f->remainder;int steps=(int)(v/12800);
 if(steps>1||steps<-1){steps=steps>0?1:-1;f->remainder=0;}else f->remainder=(int)(v-steps*12800);
 encoder_no_acceleration(slot);return steps*(int)quantum;
}
__attribute__((used,retain,section(".steptext"))) int encoder_fx_delta(void *slot,int delta){
 if(slot&&delta&&H(slot,0x9c)==KEY_OCTAVE){Perf *s=perf(0);if(s&&s->active&&!s->mview)return octave_delta(s,slot,delta);}
 /* exp30: Ratchet Count / Shape and Event (held step, selected note): one step per detent, no acceleration */
 /* exp31: Quant (91) and Lane (92) of the merged Seq view too - one detent took Lane from A straight to D (acceleration) */
 if(slot&&delta&&((H(slot,0x9c)>=0x9fu&&H(slot,0x9c)<=0xa1u)||H(slot,0x9c)-0x91u<2u)){Perf *s=perf(1);
  /* the native slot keeps its raw position (+80; value +8C, units per value +88) where an end stop left it, so the first
     detent back did nothing and the second took two values (Lane: Off, a turn left, then right -> B). Centre it first. */
  if(H(slot,0x9c)-0x91u<2u&&W(slot,0x88)==12800u)W(slot,0x80)=W(slot,0x8c)*12800u+6400u;
  if(s)return octave_delta(s,slot,delta);}
 if(!slot||!delta||B(slot,0x9e)!=2)return delta;
 u32 key=H(slot,0x9c);int index=key_index(key);
 int lo=(int)W(slot,0x450),hi=(int)W(slot,0x454),ok;
#ifdef TF_LADDER
 /* Playground 1.1 Ladder: Cutoff moves like the EQ frequencies, the other values like the Track FX numbers */
 {int li=ld_index(key);if(fx_screen_active()&&li>0&&lo==ld_lo_ui[li]&&hi==ld_hi_ui[li])
   /* exp3x (10 Dec: uneven, Cutoff slow): every Ladder cell sweeps its range in ~140000 units like the native filter
      cells (bench: native Resonance 1 % per ~1400 units): Cutoff 700 per grid point (200 points), the % cells 1750 per % (bench vs native Resonance: slow 1400 units +0.7 %, fast 8x760 +6.4 %)
      (Env -100..100 too, before 800), Decay 28 per ms. Stored values unchanged (whole %, Hz, ms). */
   return li==1?encoder_frequency_delta(slot,delta,700):encoder_step_delta(slot,delta,&ok,li==5?28u:140u);}   /* exp3y: tenths of a % - 140 units per 0.1 % = native Resonance (1400 per %), no dead zone */
#endif
 if(fx_screen_active()&&index>=0&&(index<PARAMS||(FX_NKEYS>20&&index==20))&&lo==fx_lo[index]&&hi==fx_hi[index]){ /* run 21: + the saturator Level (1.6.8) */
  if(key==NKEY(0x1b2u)||key==NKEY(0x1b4u)||key==NKEY(0x1b7u))return encoder_frequency_delta(slot,delta,800);
  /* exp6 (finer steps): EQ gains move 0.5 dB (5 tenths), Mid Q 0.05 (5 hundredths) per native
     whole-number step, so the even run-9 feel (one display step per slow detent) is kept. */
  /* Run 21 (exp8b): one 0.5 dB / 0.05 Q display step per 3200 / 1600 units, i.e. the whole range (+-12 dB =
     48 steps, Q 1..6 = 100 steps) in 153600 / 160000 units like the frequencies (exp6: 12800, 4x / 8x slower). */
  if(FX_FINE(index)>1)return encoder_step_delta(slot,delta,&ok,index==5?1600:3200)*5;
  return encoder_step_delta(slot,delta,&ok,fx_step_units(hi-lo));
 }
 /* Run 6: a number field of ours with a wide range (Fixed Vel, Gate, Ratchet amount and Depth,
  * Euclid Length and velocity depth, chord velocity ...) is registered as a native whole number,
  * which moves one step per 12800 units: 1/100 of the range where a native percent control covers
  * 7 %. Same share of the range as a native percent control instead (one full sweep per 160000,
  * native acceleration). Ours = the title is not in the native image. Small ranges stay stepwise. */
 if(hi-lo>=48){u32 title=W((void*)(W((void*)0x30031484u,0)+key*32),4);
  if(title<0x08100000u||title>=0x081b3f3cu)return encoder_span_delta(slot,delta,&ok);}
 return delta;
}
void **workflow_state_slot(int create){Perf *s=perf(create);return s?&s->workflow:0;}
#if BENTO_FW>=168
void **diag_state_slot(void){Perf *s=perf(1);return s?&s->diag:0;}
#endif
u32 *native_fx_view_slot(int create){Perf *s=perf(create);return s?&s->native_fx_view:0;}
__attribute__((section(".pad3"))) int play_mute_bank(int on){
 Perf *s=perf(on>0);if(!s)return 0;
 if(on>=0)s->mute_bank=(u32)on;return (int)s->mute_bank;
}
__attribute__((used,retain)) void motion_capture_begin(void *slot,int delta){
 Perf *s=perf(0);if(s)cm_begin(&s->motion,slot,delta);
}
__attribute__((used,retain)) int motion_capture_event(void *event){
 Perf *s=perf(0);return s?cm_event(&s->motion,event):0;
}
__attribute__((used,retain)) int motion_capture_get(void *handle,u32 key,void *out){
 Perf *s=perf(0);return s?cm_get(&s->motion,handle,key,out):0;
}
/* exp14 (exp12 request "live value as it moves"): while the selected track's clip plays, an encoder cell whose
   parameter has a Motion route (source = lane A-D) shows base + lane value at the playing step, as the engine hears it
   (display only: the stored value stays). Called from every SectionGroup tick (playground_ui.c pg_sg_tick); the
   selection/playhead is looked up at most every 40 ms. Not during a take (cm_get shows the live knob then). A turned
   encoder first gets its stored value back (motion_display_base, kick_ui.c kick_ui_increment). */
static int md_lane(u32 h,u32 key,int *depth){
 for(u32 j=0;j<3;j++){u32 r[3]={0};if(cm_route(h,key,j,r)){u32 src=r[1]&65535u;if(src>=9&&src<=12&&r[0]){*depth=(int)r[0];return (int)src-9;}}}
 return -1;
}
static int md_on_owner(u32 owner,u32 h){
 if(h==owner)return 1;void *own=0,*out=0;
 if(!NFN(0x0812d80e,int(*)(void*,u32,void**))((void*)W(MODEL,0),owner,&own)||!own)return 0;
 FN(W((void*)W(own,0),0x14),int(*)(void*,u32,void**))(own,h,&out);return out!=0;
}
__attribute__((noinline)) void motion_display(void *g){
 Perf *s=perf(0);if(!s||(s->motion.enabled&&s->motion.count)||!g)return;
 u32 page=B(MODEL,0x12c);if(page!=7&&page!=8&&page!=9&&page!=0x0d&&page!=0x11&&page!=0x1f){s->md_ok=0;return;} /* instrument pages and the Mixer */
 u32 now=cm_now();
 if(now-s->md_tick>=40u){s->md_tick=now;s->md_ok=0;u32 owner=0,seq=0,row=16,track=8,steps=0;
  if(W(MODEL,0)&&W((void*)0x3000f650u,0)&&cm_selected(&owner,&seq,&row,&track,&steps)){int playing=-1,queued=-1;
   int at=NFN(0x081322ac,int(*)(void*,u32,int*,int*))(MODEL,track,&playing,&queued);
   if(at>=0&&at<(int)steps&&playing==(int)row){s->md_ok=1;s->md_seq=seq;s->md_pos=(u32)at;s->md_owner=owner;}}}
 if(!s->md_ok)return;
 u32 n=W(g,0x204);if(n>8)return;
 for(u32 i=0;i<n;i++){u8 *bar=(u8*)W(g,0x34+4*i);if(!bar||B(bar,0x30))continue;
  for(u32 k=0;k<8;k++){u8 *cell=bar+0x38+k*0x468;if(B(cell,0x30))continue;u32 h=W(cell,0x34),key=H(cell,0x9c),base=0;int depth=0;
   if(!h||!key)continue;int lane=md_lane(h,key,&depth);if(lane<0||!md_on_owner(s->md_owner,h))continue;
   if(!NFN(0x08133614,int(*)(void*,void*,u32,void*))(MODEL,&h,key,&base))continue;
   int low=0;extern int drum_motion_range(u32,u32,int*);u32 span=drum_motion_range(h,key,&low);if(!span)span=key==0xc9?255:1000;
   int v=NFN(0x081322f6,int(*)(void*,u32*,u32,u32))(MODEL,&s->md_seq,(u32)lane,s->md_pos);
   int eff=(int)base+(int)((long long)v*depth*(span==1000?1:(int)span)/(span==1000?1000:1000000));
   if(eff<low)eff=low;if(eff>low+(int)span)eff=low+(int)span;
   if((int)W(cell,0xa0)!=eff)ui_slot_set(cell,key,eff);}}
}
void motion_display_base(void *cell){
 Perf *s=perf(0);if(!s||!s->md_ok)return; /* only while a playing clip is being shown */
 u32 h=W(cell,0x34),key=H(cell,0x9c),base=0;int depth=0;if(!h||!key||md_lane(h,key,&depth)<0)return;
 if(NFN(0x08133614,int(*)(void*,void*,u32,void*))(MODEL,&h,key,&base)&&W(cell,0xa0)!=base)ui_slot_set(cell,key,(int)base);
}
/* exp11: a macro turn (macro_ui.c relative_turn) on one of its targets; see cm_macro. */
int motion_macro(u32 h,u32 key,int before,int *now,int lo,int hi,u32 code){
 Perf *s=perf(0);int m=s?cm_macro(&s->motion,h,key,before,*now,(u32)lo,(u32)hi,code):0;
 if(m==1)*now=s->motion.live_value; /* exp12: the live base (knob minus the automation already applied) */
 return m;
}
void motion_live(u32 on){Perf *s=perf(0);if(s)s->motion.live=on;}
__attribute__((used,retain,section(".pad2"))) int motion_active(int stop){
 Perf *s=perf(0);if(!s||!s->motion.enabled)return 0;
 if(stop){cm_enable(&s->motion,0);ui_commit();}
 return 1;
}
#if BENTO_FW>=168
/* Run 22: the Motion button of the synth pages (mod_ui.c mod_toolbar, slot 5): the same toggle as the PROJ footer. */
/* The status the old readout showed ("Motion: armed / writing / <error>") is the button's text on 1.6.8: the error,
   "Writing" while a take is being written, else "Motion" (lit = armed). */
static const char *motion_text(Perf *s){return !s?"Motion":s->motion.error?cm_label(&s->motion):s->motion.enabled&&s->motion.count?"Writing":"Motion";}
int motion_synth_button(void *out){Perf *s=perf(0);return header_fixed_action(out,5,MOTION_TOGGLE,motion_text(s),s&&s->motion.enabled);}
#endif
#if BENTO_FW<168 /* exp12: space; not called on 1.6.8 (oneshot_footer keeps the native Motion record) */
__attribute__((used,retain,noinline)) int motion_one_shot_toolbar(void *out){
 /* R6.3: views first, actions last, right-aligned:
    Synth · Mix · Motion and Dashboard · WAV · Motion. Shown buttons in
    slots 2..5 are packed to end at slot 4; Motion takes slot 5. */
 if(H(out,NOFF_HDR(0x74)+5*48+44)!=MOTION_TOGGLE){
  int dst=4;u8 old[4*48];for(u32 j=0;j<sizeof(old);j++)old[j]=B(out,NOFF_HDR(0x74)+2*48+j);
  for(int i=5;i>=2;i--){u8 *d=old+(i-2)*48;
   if(d[0x20]||!d[0]||H(d,44)==MOTION_TOGGLE)continue;
   if(i!=dst)for(u32 j=0;j<48;j++)B(out,NOFF_HDR(0x74)+dst*48+j)=d[j];
   dst--;}
  for(;dst>=2;dst--)for(u32 j=0;j<48;j++)B(out,NOFF_HDR(0x74)+dst*48+j)=j==0x20;
 }
 Perf *s=perf(0);
 return header_fixed_action(out,5,MOTION_TOGGLE,s?cm_label(&s->motion):"Motion",s&&s->motion.enabled);
}
#else
__attribute__((used,retain)) int motion_one_shot_toolbar(void *out){(void)out;return 0;} /* exported name kept */
#endif
/* Run 18 (design/native/native_perform.png): Perform = track strip, key / chord name / notes and the piano
   on top (row 0, our drawing, no encoders), then the Chord row and the Arp row (frames at top 206 / 314, 89 px).
   No macro row (macros stay on the Macro page). The native selection box stays hidden: playground_ui.c draws
   the thin frame A on the active row (focus 1 Chord, 2 Arp). */
static void perform_frame(void *group,u32 focus){
 u32 pos=focus==1?0u:1u; /* exp44: the top row (5), Play (77) */
 void *box=(u8*)group+0x208;int r[4]={4,405-(int)pos*72,1272,70}; /* run 21 (final): rows 70 px at the top */
 FN(W((void*)W(box,0),0x20),void(*)(void*,void*))(box,r);
 B(box,0x30)=1;
}
__attribute__((used,retain)) void perf_rows_layout(void *group){
 NFN(0x08170b7c,void(*)(void*))(group);
 if(fx_screen_active()){
  if(W(group,0x204)!=1)return;
  void *bar=(void*)W(group,0x34);int r[4]={6,50,1268,420};
  FN(W((void*)W(bar,0),0x20),void(*)(void*,void*))(bar,r);
  void *title=(u8*)group+0x44,*box=(u8*)group+0x248;
  B(title,0x30)=B(box,0x30)=1;W(group,8)=64;W(group,16)=408;W(group,0x39c)=0;
  NFN(0x0817083c,void(*)(void*))(group);B((u8*)group+0x208,0x30)=1;
  B((u8*)group+0x358,0x30)=1;
  return;
 }
 Perf *s=perf(0);if(!s||!s->active)return;
 /* GenericProperties owns a ticking date/time label outside the row group.
  * Keep it for Settings, not under the custom Perform/Macro body. */
 if(s->view&&(u32)group==s->view+0x9018u)
  B((u8*)group+(0x9558u-0x9018u),0x30)=s->mview!=2;
 /* exp21 (23 Nov): the read-out sits in the Date and Time row, right of Minute (cells 6-8), not above the
    footer. The native label keeps its x and size (799, 477 x 26); only its y (from the bottom) changes. */
 if(s->view&&(u32)group==s->view+0x9018u&&s->mview==2){u8 *l=(u8*)group+(0x9558u-0x9018u);if(W(l,8)!=SETTINGS_CLOCK_Y)W(l,8)=SETTINGS_CLOCK_Y;}
 if(s->mview==1){
  if(W(group,0x204)!=1)return;
  void *bar=(void*)W(group,0x34);
  int r[4]={6,50,1268,420};
  FN(W((void*)W(bar,0),0x20),void(*)(void*,void*))(bar,r);
  void *title=(u8*)group+0x44,*box=(u8*)group+0x248;
  B(title,0x30)=B(box,0x30)=1;
  W(group,8)=64;W(group,16)=408;W(group,0x39c)=s->focus;
  NFN(0x0817083c,void(*)(void*))(group);
  B((u8*)group+0x208,0x30)=1;
  B((u8*)group+0x358,0x30)=1;
  return;
 }
 if(!s->mview){
  if(W(group,0x204)!=3)return;
  if(s->focus>2u)s->focus=1; /* exp17: row 0 = Play (encoders + the piano below it) */
  static const short rows[3][4]={{0,52,1280,351},{4,405,1272,70},{4,-200,1272,70}}; /* exp44: top row 5, Play 77 + piano ..428; the arp bar off screen */
  for(u32 i=0;i<3;i++){
   void *bar=(void*)W(group,0x34+i*4);int r[4]={rows[i][0],rows[i][1],rows[i][2],rows[i][3]};
   FN(W((void*)W(bar,0),0x20),void(*)(void*,void*))(bar,r);
   B((u8*)group+0x44+i*0x70,0x30)=1;
   B((u8*)group+0x248+i*0x44,0x30)=1;
  }
  W(group,8)=48;W(group,16)=432;W(group,0x39c)=s->focus;
  NFN(0x0817083c,void(*)(void*))(group);
  perform_frame(group,s->focus);
  B((u8*)group+0x358,0x30)=1;
  return;
 }
}
static void descriptor(u32 key,const char *name,u32 type,int lo,int hi){
 u32 r=W((void*)0x30031484u,0);void *d=(void*)(r+key*32);
 zero(d,32);H(d,0)=(u16)key;B(d,2)=(u8)type;W(d,4)=(u32)name;W(d,16)=(u32)lo;W(d,20)=(u32)hi;
}
/* Never take a descriptor someone else owns. */
static int registry(void){
 u32 r=W((void*)0x30031484u,0);if(!r)return 0;
 static const u16 keys[15]={KEY_TAP,KEY_FIXED,KEY_VELOCITY,KEY_CHORD,KEY_CTYPE,KEY_VOICING,KEY_INVERSION,KEY_ARP,KEY_AMODE,KEY_ARATE,KEY_AOCT,KEY_AGATE,KEY_RAMT,TR_KEY,TR_MODE_KEY};const char *names[15]={tap_name,fixed_name,velocity_name,chord_name,ctype_name,voicing_name,inversion_name,arp_name,amode_name,arate_name,aoct_name,agate_name,ramt_name,tr_name,trm_name};
 for(u32 i=0;i<15;i++){void *d=(void*)(r+keys[i]*32);if(H(d,0)&&W(d,4)!=(u32)names[i])return 0;}
 for(u32 i=0;i<4;i++)if(H((void*)(r+(KEY_BPM+i)*32),0)!=KEY_BPM+i)return 0; /* native project keys must exist */
 Perf *s=perf(1);if(!s)return 0;
 for(u32 i=0;i<CHORD_TYPES;i++)s->type_names[i]=i<CH_TYPES?chord_type_name(i):i==CH_TYPES?"Diatonic":"Diatonic 7";
 descriptor(KEY_TAP,tap_name,6,0,1);descriptor(KEY_FIXED,fixed_name,6,0,1);descriptor(KEY_VELOCITY,velocity_name,2,1,127);
 descriptor(KEY_CHORD,chord_name,6,0,1);descriptor(KEY_CTYPE,ctype_name,7,0,CHORD_TYPES-1);descriptor(KEY_VOICING,voicing_name,7,0,3);descriptor(KEY_INVERSION,inversion_name,2,0,3);
 void *d=(void*)(r+KEY_CTYPE*32);W(d,8)=(u32)s->type_names;W(d,12)=CHORD_TYPES;d=(void*)(r+KEY_VOICING*32);W(d,8)=(u32)voicing_names;W(d,12)=4;
 descriptor(KEY_ARP,arp_name,7,0,ARP_ON_MAX);descriptor(KEY_AMODE,amode_name,7,0,4);descriptor(KEY_ARATE,arate_name,7,0,7);descriptor(KEY_AOCT,aoct_name,2,1,4);descriptor(KEY_AGATE,agate_name,2,10,100);descriptor(KEY_RAMT,ramt_name,2,0,100);
 descriptor(TR_KEY,tr_name,6,0,1); /* exp29: an Off/On switch like Fixed Vel */
 descriptor(TR_MODE_KEY,trm_name,7,0,1);d=(void*)(r+TR_MODE_KEY*32);W(d,8)=(u32)trm_names;W(d,12)=2;
 /* Native registry construction leaves A8 empty. A foreign owner disables
  * only this optional Settings field, never an existing native descriptor. */
 d=(void*)(r+ENCODER_SPEED_KEY*32);
 if(!H(d,0)||W(d,4)==(u32)encoder_speed_name){
  descriptor(ENCODER_SPEED_KEY,encoder_speed_name,7,0,3);
  W(d,8)=(u32)encoder_speed_names;W(d,12)=4;
 }
#if BENTO_FW>=168
 d=(void*)(r+CPU_LOG_KEY*32);if(!H(d,0)||W(d,4)==(u32)cpu_log_name)descriptor(CPU_LOG_KEY,cpu_log_name,6,0,1);
#endif
 d=(void*)(r+MIXER_OPENS_KEY*32);
 if(!H(d,0)||W(d,4)==(u32)mixer_opens_name){descriptor(MIXER_OPENS_KEY,mixer_opens_name,7,0,1);W(d,8)=(u32)mixer_opens_names;W(d,12)=2;}
 d=(void*)(r+NEW_CLIP_KEY*32);
 if(!H(d,0)||W(d,4)==(u32)new_clip_name){descriptor(NEW_CLIP_KEY,new_clip_name,7,0,6);W(d,8)=(u32)new_clip_names;W(d,12)=7;}
 d=(void*)(r+COLOURS_KEY*32);if(!H(d,0)||W(d,4)==(u32)colours_name)descriptor(COLOURS_KEY,colours_name,2,1,8); /* exp26 */
 /* exp22: readable names for the project MIDI input (name pointer only, as Bend Range below) */
 for(u32 k=KEY_PROJ_MIDI_PORT;k<=KEY_PROJ_MIDI_CH;k++){d=(void*)(r+k*32u);const char *n=(const char*)W(d,4);
  if(n>=(const char*)0x08000000u&&n<(const char*)0x08200000u&&n[0]=='P'&&n[1]=='r'&&n[4]=='M'&&n[8]=='I')W(d,4)=(u32)(k==KEY_PROJ_MIDI_PORT?midi_port_name:midi_ch_name);}
 /* exp13 (Settings cleanup): the native "MIDIBndRng" field reads "Bend Range" (name pointer only). */
 {static const u8 g[6]={0x83,0xa2,0xa3,0xe1,0x67,0xa4};static const char bend_name[]="Bend Range";
  for(u32 i=0;i<6;i++){d=(void*)(r+g[i]*32u);const char *n=(const char*)W(d,4);
   if(n>=(const char*)0x08000000u&&n<(const char*)0x08200000u&&n[0]=='M'&&n[4]=='B'&&n[5]=='n'&&n[6]=='d'&&n[7]=='R')W(d,4)=(u32)bend_name;}}
 d=(void*)(r+KEY_ARP*32);W(d,8)=(u32)arp_names;W(d,12)=ARP_ON_MAX+1;d=(void*)(r+KEY_AMODE*32);W(d,8)=(u32)amode_names;W(d,12)=5;d=(void*)(r+KEY_ARATE*32);W(d,8)=(u32)arate_names;W(d,12)=8;return 1;
}
#define current_track ui_current_track
__attribute__((weak,noinline,section(".text.sls"))) u32 ui_current_track(void){u32 t=0;return ui_owner(&t)?t:0;}
/* exp3n (hardware exp3m: Perform always showed track 1, Left / Right seemed dead): PROJECT is the 1.6.8 project object
   (1.7.1: handle 0x101 there), whose key 131 is not the selected track on 1.7.1 - read the model's selection as every
   other view does (kick_ui.c c5cba1d8) */
static u32 track_index(void){return NFN(0x0812dc74,u32(*)(void*,u32))((u8*)MODEL+4,0x131)&7u;}
static void refresh(Perf *s);
/* Run 18: select track t through the native model event 37 (the Tracks view posts it; 0813BC3C selects). */
void perf_track_select(u32 t){
 u32 h=0;if(t>7||!NFN(0x08133960,int(*)(void*,u32,u32*))(MODEL,t,&h)||!h)return;
 ui_post(0x37,0,t,0);Perf *s=perf(0);if(s)refresh(s);
#if BENTO_FW==171
 B((void*)0x30034d48u,NOFF_ROOT_LAYOUT)=1; /* p171 s16 (gesture test): 1.7.1 does not rebuild the header after event 37, the footer kept the old track name */
#endif
 ui_commit();
}
/* P168 exp3 (ui_key, kick_ui.c): a copied track takes its Perform settings along; the copy a Save writes
 * is looked up under the handle of the track it was copied from. */
void perf_rekey(u32 from,u32 to){Perf *s=perf(0);if(s)for(u32 i=0;i<PERF_TRACKS;i++)if(s->tracks[i].handle==from)s->tracks[i].handle=to;}
static PerfTrack *entry(Perf *s,u32 handle,int create){
 extern u32 ui_key(u32);handle=ui_key(handle);
 if(!s||!handle)return 0;PerfTrack *free=0;
 for(u32 i=0;i<PERF_TRACKS;i++){if(s->tracks[i].handle==handle)return &s->tracks[i];if(!s->tracks[i].handle&&!free)free=&s->tracks[i];}
 if(!create)return 0;if(!free){for(u32 i=1;i<PERF_TRACKS;i++)s->tracks[i-1]=s->tracks[i];free=&s->tracks[PERF_TRACKS-1];}
 free->handle=handle;free->on=0;free->velocity=100;free->chord=0;free->type=CHORD_DEFAULT_TYPE;free->voicing=0;free->inversion=0;free->ver=0;
 free->arp=0;free->amode=0;free->arate=4;free->aoct=1;free->agate=50;free->rcut=0;return free;
}
/* R6.14 Ratchet amount: handle = a track (macro target) or else the current track. */
static PRT u32 rt_track(void *handle){
 u32 h=handle?*(volatile u32*)handle:0;if(h)for(u32 i=0;i<16;i++){u32 t=0;if(NFN(0x08133960,int(*)(void*,u32,void*))(MODEL,i,&t)&&t==h)return h;}
 return current_track();
}
PRT int perf_ratchet_get(void *handle,void *out){PerfTrack *e=entry(perf(0),rt_track(handle),0);W(out,0)=e&&e->rcut<=100?100-e->rcut:100;return 1;}
PRT void perf_ratchet_set(u32 track,int value){
 Perf *s=perf(1);PerfTrack *e=entry(s,track,1);if(!e)return;if(value<0)value=0;if(value>100)value=100;e->rcut=100u-(u32)value;
 rt_ui_publish(track,-1,value);ui_commit();
}
/* Macro writes (CF/D0 model events) reach the track's amount on any page. */
PRT int perf_ratchet_event(void *event){
 if(!event||(H(event,0)!=EV171(0xcf)&&H(event,0)!=EV171(0xd0))||W(event,8)!=KEY_RAMT)return 0;
 u32 h=W(event,4);perf_ratchet_set(rt_track(&h),(int)W(event,12));return 1;
}
static int pitched(u32 track){u32 t=track?ui_type(&track):0;return t==15||t==18||t==19||t==22;}
/* Chord shape for every pitch class (as CH6 live chord mode publishes it). */
static int distance(const int *a,u32 an,const int *b,u32 bn){
 int d=0;
 for(u32 i=0;i<an;i++){int m=1000;for(u32 j=0;j<bn;j++){int x=a[i]-b[j];if(x<0)x=-x;if(x<m)m=x;}d+=m;}
 for(u32 j=0;j<bn;j++){int m=1000;for(u32 i=0;i<an;i++){int x=a[i]-b[j];if(x<0)x=-x;if(x<m)m=x;}d+=m;}
 return d;
}
/* Smooth: from the close root-position chord (offsets t, n tones) pick the
   inversion and octave nearest to the last chord played. The pad is assumed
   in the octave nearest that chord (offsets are relative to the pad). */
static void smooth(Perf *s,u32 pc,int *t,int n){
 if(!s->ref_n||n<1)return;int sum=0;for(u32 i=0;i<s->ref_n;i++)sum+=s->ref[i];int centre=sum/(int)s->ref_n;
 int r=(int)pc+12*((centre-(int)pc+6+120)/12-10),best[CH_MAX_VOICES],bd=1<<30;
 for(int inv=0;inv<n;inv++)for(int shift=-12;shift<=12;shift+=12){
  int c[CH_MAX_VOICES];for(int i=0;i<n;i++)c[i]=t[i]+(i<inv?12:0)+shift;
  int a[CH_MAX_VOICES];for(int i=0;i<n;i++)a[i]=r+c[i];int d=distance(a,(u32)n,s->ref,s->ref_n);
  if(d<bd){bd=d;for(int i=0;i<n;i++)best[i]=c[i];}
 }
 for(int i=0;i<n;i++)t[i]=best[i];
 for(int i=1;i<n;i++)for(int j=i;j>0&&t[j]<t[j-1];j--){int x=t[j];t[j]=t[j-1];t[j-1]=x;}
}
static void chord_publish(Perf *s,PerfTrack *e){
 u8 *count=s->count;signed char (*off)[CH_MAX_VOICES]=s->off;
 for(u32 pc=0;pc<12;pc++){
  Chord c;zero(&c,sizeof(c));c.root=(int16_t)(48+pc);c.voicing=(int16_t)(e->voicing==SMOOTH?CH_CLOSE:e->voicing);c.inversion=(int16_t)(e->voicing==SMOOTH?0:e->inversion);
  c.type=(int16_t)(e->type<CH_TYPES?e->type:chord_diatonic(c.root,e->type==CH_TYPES+1));
  c.velocity=100;c.end=1; /* chord_notes checks a playable chord */
  int p[CH_MAX_VOICES];int n=chord_notes(&c,p);
  /* Triads have no third inversion or Drop 2: use the nearest that exists. */
  while(n<0&&c.inversion>0){c.inversion--;n=chord_notes(&c,p);}
  if(n<0&&c.voicing==CH_DROP2){c.voicing=CH_OPEN;c.inversion=(int16_t)e->inversion;n=chord_notes(&c,p);while(n<0&&c.inversion>0){c.inversion--;n=chord_notes(&c,p);}}
  if(n<=0){n=1;p[0]=c.root;}
  int t[CH_MAX_VOICES];for(int i=0;i<n;i++)t[i]=p[i]-c.root;
  if(e->voicing==SMOOTH)smooth(s,pc,t,n);
  count[pc]=(u8)n;for(int i=0;i<CH_MAX_VOICES;i++)off[pc][i]=(signed char)(i<n?t[i]:0);
 }
 chord_audition_publish(1,count,&off[0][0],127);
}
static void chord_tick(Perf *s,u32 track,PerfTrack *e){
 u32 live=chord_live_owner();int want=e&&e->chord&&pitched(track)&&live!=track;
 if(!want){
  /* Turn our chord off, unless live chord mode now owns the pads. */
  if(s->chord_pub&&live!=track)chord_audition_publish(0,0,0,0);
  s->chord_pub=0;return;
 }
 u32 root=0,scale=0,h=e->type>=CH_TYPES?settings():0;
 if(h){ui_get(&h,KEY_ROOT,&root);ui_get(&h,KEY_SCALE,&scale);}
 u32 sig=track*31u^e->type<<1^e->voicing<<6^e->inversion<<9^root<<12^scale<<18;
 if(e->voicing==SMOOTH)for(u32 i=0;i<s->ref_n;i++)sig=sig*31u+(u32)s->ref[i];
 if(s->chord_pub&&s->chord_sig==sig&&chord_mail_serial()==s->chord_serial)return;
 chord_publish(s,e);s->chord_pub=1;s->chord_sig=sig;s->chord_serial=chord_mail_serial();
}
static void refresh(Perf *s);
static const char *const note_names[12]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
static const char *const suffixes[CH_TYPES]={"","m","dim","aug","sus2","sus4","maj7","m7","7","add9","m7b5","mMaj7","4ths","dim7","+maj7"};
static void put(char **d,const char *t){while(*t)*(*d)++=*t++;}
/* Name the actual published notes, not a possibly newer encoder setting. */
int perf_notes_name(u32 root,const u32 *notes,char *out){
 if(root>127)return 0;u32 mask=0,bass=128;
 for(u32 p=0;p<128;p++)if(notes[p>>5]&(1u<<(p&31u))){mask|=1u<<(p%12);if(bass==128)bass=p;}
 for(u32 type=0;type<CH_TYPES;type++){
  Chord c;zero(&c,sizeof(c));c.root=(int16_t)(48+root%12);c.type=(int16_t)type;c.velocity=100;c.end=1;
  int pitches[CH_MAX_VOICES];int n=chord_notes(&c,pitches);u32 expected=0;
  for(int i=0;i<n;i++)expected|=1u<<((u32)pitches[i]%12);
  if(n>0&&expected==mask){char *d=out;put(&d,note_names[root%12]);put(&d,suffixes[type]);
   if(bass%12!=root%12){*d++='/';put(&d,note_names[bass%12]);}*d=0;return 1;}
 }
 return 0;
}
/* P7: a pad press (fx_dispatch code AC) is matched with the pitch the audio
   core published for it (ChordPub, after the chord started). */
void perf_pad(u32 code,u32 index){
 Perf *s=perf(0);if(!s||code!=0xac||index>=16)return;s->pad=index|0x100u;s->pad_serial=chord_pub_serial();s->pad_since=TICK;
}
static void played(Perf *s,u32 track,PerfTrack *e){
 if(!(s->pad&0x100u))return;
 if(TICK-s->pad_since>300u){s->pad=0;return;}
 if(chord_pub_serial()==s->pad_serial)return;
 int pitch=chord_pad_pitch(s->pad&15u);s->pad=0;if(pitch<0||!e||!s->chord_pub)return;
 u32 pc=(u32)pitch%12u;s->ref_n=s->count[pc];for(u32 i=0;i<s->ref_n;i++)s->ref[i]=pitch+s->off[pc][i];
 if(s->active)refresh(s);
}
/* Called for every UI message: the selected track's fixed velocity and chord. */
/* P20 (holding TRACKS and picking a pad needs looking at the screen).
 * While TRACKS (button 2) is held, each track's two pads (n and n+8, as in the
 * native scene builder 081355D8) show that track's colours (08140F50 / 08140EF0
 * / 08140FB4); pads without a track are off (08140FBC(0)). The native pad
 * colours are saved on press and given back on release. Written only when they
 * differ, so the native page cannot make them flicker by itself. */
#define PADS ((u8*)MODEL+NOFF_MODEL_PADS)
static int track_pads_write(void){
 u32 want[16][3],off=NFN(0x08140fbc,u32(*)(u32))(0);
 for(u32 i=0;i<16;i++){want[i][0]=want[i][1]=want[i][2]=off;}
 void *root=(void*)W(MODEL,0);
 for(u32 i=0;root&&i<16;i++){
  void *obj=0;if(!NFN(0x0812d78a,int(*)(void*,u32,void*))(root,i,&obj)||!obj)break;
  u32 n=NFN(0x0812dc74,u32(*)(void*,u32))(obj,0x73);if(n>7)continue;
  u32 a=NFN(0x08140f50,u32(*)(u32))(n),b=NFN(0x08140ef0,u32(*)(u32))(n),c=NFN(0x08140fb4,u32(*)(u32))(n);
  for(u32 r=0;r<2;r++){want[n+r*8][0]=a;want[n+r*8][1]=b;want[n+r*8][2]=c;}
 }
 int changed=0;
 for(u32 i=0;i<16;i++){u8 *e=PADS+i*16;
  if(W(e,0)!=want[i][0]||W(e,4)!=want[i][1]||W(e,8)!=want[i][2]||B(e,12)||B(e,13)){W(e,0)=want[i][0];W(e,4)=want[i][1];W(e,8)=want[i][2];B(e,12)=0;B(e,13)=0;changed=1;}}
 return changed;
}
static void track_pads(Perf *s){if(track_pads_write())NFN(0x081257f0,void(*)(void*))(PADS);(void)s;}
/* P21 (on P20: after switching to INST or SEQ through the hold, the pads
 * went back to the old colours). Once a track is picked during the hold (a pad
 * press or record, or the page changes), painting stops and the new page keeps
 * its own pad colours; only a hold without a switch gives the old ones back. */
/* R6.4 (TRACKS hold showed the one-shot's sounds): the TRACKS hold
 * owns the pads until a track is picked; other pad painters stand back. */
__attribute__((used,noinline)) int tracks_hold_active(void){Perf *s=perf(0);return s&&s->trk_held&&!s->trk_used;}
/* P168 exp3 (on exp2: TRACKS hold first showed the instrument pads of the selected track).
 * The native page change rebuilds the pad colours (navigation ends in 08139138) and the native
 * loop flushes them on every pass (0813F3D0: bl 081257F0), while track_pads only ran on the
 * next controller message. The flush hook now writes the track colours itself, so no native
 * flush during the hold can show anything else. */
__attribute__((used,noinline)) void tracks_hold_paint(void){Perf *s=perf(0);if(s&&s->trk_held&&!s->trk_used&&B(MODEL,0x12c)==s->trk_page)track_pads_write();}
static void tracks_button(void *m,u32 code,u32 index){
 Perf *s=perf(0);
 if(s&&s->trk_held&&(code==0xac||code==0xfe||B(m,0x12c)!=s->trk_page))s->trk_used=1;
 if(index!=2||(code!=0xaf&&code!=0xb0))return;
 s=perf(code==0xaf);if(!s)return;
 if(code==0xaf&&!s->trk_held){for(u32 i=0;i<256;i++)s->trk_saved[i]=PADS[i];s->trk_held=1;s->trk_used=0;s->trk_page=2;track_pads(s);return;} /* P22: TRACKS opens the Tracks page (2); that jump is not a switch */
 if(code==0xb0&&s->trk_held){s->trk_held=0;if(!s->trk_used){for(u32 i=0;i<256;i++)PADS[i]=s->trk_saved[i];NFN(0x081257f0,void(*)(void*))(PADS);}}
}
static void nav(Perf *s,void *m,u32 page);
#if BENTO_FW==171
/* p171 s17: every UI frame (workflow_periodic): a Rate/Gate or BPM/Swing tap builds the Perform page again (its keys come
   from perf_header at build time), outside the touch dispatch */
void perf_frame_tick(void){Perf *s=perf(0);if(!s||!s->tap_rebuild)return;s->tap_rebuild=0;
 if(s->active&&!s->mview&&B(MODEL,0x12c)==0x1a){u32 f=s->focus;nav(s,MODEL,0x1a);s->focus=f;ui_commit();}}
#endif
void perf_tick(void){
 Perf *s=perf(0);if(!s)return;
#if BENTO_FW>=168
 if(s->active&&s->mview==2)settime_enable(); /* exp24 item 1 */
#endif
 if(s->pads_rebind&&!--s->pads_rebind)NFN(0x08139138,void(*)(void*))(MODEL); /* exp19: after the posted Octave/Root/Scale edit */

 for(u32 i=0;i<PERF_TRACKS;i++)if(s->tracks[i].handle)rt_ui_publish(s->tracks[i].handle,-1,100-(int)(s->tracks[i].rcut>100?0:s->tracks[i].rcut)); /* R6.14 */
 {int position=0;if(s->motion.enabled&&!cm_context(&s->motion,&position))position=0;cm_tick(&s->motion,(u32)position);} /* exp11 */
 if(s->trk_held&&!s->trk_used&&B(MODEL,0x12c)==s->trk_page)track_pads(s);u32 track=current_track();PerfTrack *e=entry(s,track,0);
 u32 v=e&&e->on&&e->velocity>=1&&e->velocity<=127?PERF_FIXED_TAG|e->velocity:0;
 if(EC->reserved[1]!=v||s->published!=v){EC->reserved[1]=v;s->published=v;__asm__ volatile("dsb" ::: "memory");}
 played(s,track,e);
 chord_tick(s,track,e);
 /* P28: the selected track's arp (pads play the selected track). */
 u32 arp=e&&e->arp&&pitched(track)?e->arp:0,bg=0;
 /* R4: a latched arp keeps playing on its own track after switching
  * to a track whose arp is Off. One engine: On/Latch elsewhere replaces it. */
 if(arp==2)s->arp_bg=track;else if(arp||s->arp_bg==track)s->arp_bg=0;
 if(!arp&&s->arp_bg){PerfTrack *l=entry(s,s->arp_bg,0);if(l&&l->arp==2&&pitched(s->arp_bg)){e=l;track=s->arp_bg;arp=2;bg=1;}else s->arp_bg=0;}
 if(arp||s->arp_pub){u32 bpm=120,h=settings();if(h)ui_get(&h,KEY_BPM,&bpm); /* only while an arp is (or was) on */
  u32 sw=50;if(h)ui_get(&h,KEY_SWING,&sw); /* exp17: the arp swings with the project swing */
  arp_publish(arp,track,e?e->amode:0,e?e->arate:4,e?e->aoct:1,e?e->agate:50,bpm,bg,(u32)((int)(sw<1?1:sw>99?99:sw)-50));s->arp_pub=arp!=0;}
}
static void project_set(u32 key,int value){
 u32 h=settings();if(!h)return;ui_post((u32)(0xcf),(u32)(h),(u32)(key),(u32)((u32)value));
 /* exp37: the native project cells post D4 too, which sends the audio core the global record (FFFFFFFE) it plays by;
    CF alone reached it only as the settings node's record (Drummer Tempo did nothing on the device) */
 if(key==KEY_BPM||key==KEY_SWING)ui_post(0xd4u,h,key,(u32)value);
 ui_commit();
}
static void refresh(Perf *s){if(s->view)NFN(0x08145cf4,void(*)(void*))((void*)s->view);}
static void nav(Perf *s,void *m,u32 page){s->nav=1;NFN(0x081420ec,void(*)(void*,u32,u32,u32,u32))(m,page,0,0,0);s->nav=0;}
static void toggle(void *m){
 Perf *s=perf(1);if(!s)return;
 if(!registry())return;
 /* P168 exp5 (12 Nov): PROJ cycles Perform -> Macro -> Settings -> Projects -> Perform; from any
    other page it opens Perform. Projects is the native project browser page (13). */
 u32 page=B(m,0x12c),want=s->active&&s->mview<4&&page==(s->mview==3?0x13u:0x1au)?(s->mview+1)&3u:0;
 macro_view_set(0);s->previous=page;s->active=1;s->view=0;s->mview=want;s->macro_edit=0;s->tap_count=0;s->macro_focus=0;s->focus=want?0u:1u;s->touch_bar=0; /* exp17: Perform opens on the Chord row */nav(s,m,want==3?0x13:0x1a);
}
/* Before every other custom button handling (fx_dispatch). */
int perf_dispatch(void *m,u32 code,u32 index){
 tracks_button(m,code,index); /* P20; the press goes on to K16 */
 if(index==7&&(code==0xaf||code==0xb0)){
  LOCK_HELD=LOCK_USED=CONSUMED=0;
  Perf *s=perf(1);if(!s)return 1;
  if(code==0xaf){
   if(s->proj_pressed)return 1;
   u32 second=s->proj_armed&&TICK-s->proj_up<=350u;
   s->proj_armed=0;s->proj_pressed=second?2:1;s->proj_down=TICK;macro_disarm();
   if(second){
    macro_view_set(0);s->active=1;s->mview=3;s->view=0;
    nav(s,m,0x13);
   }else toggle(m);
  }else{
   s->proj_armed=s->proj_pressed==1&&TICK-s->proj_down<=300u;
   s->proj_pressed=0;s->proj_up=TICK;
  }
  return 1;
 }
 Perf *s=perf(0);
 if(s&&(code==0xaf||code==0xac||code==0xab||code==0xfe)){s->proj_armed=0;if(s->proj_pressed)s->proj_pressed=2;}
 if(s&&(index==0||index==1||index==8||index==9)&&(code==0xaf||code==0xb0)){
  u32 bit=1u<<index;
  if(code==0xb0&&(s->arrow_down&bit)){s->arrow_down&=~bit;return 1;}
  if(code==0xaf&&s->active&&s->mview==1){
   s->arrow_down|=bit;
   /* exp3r (9 Dec): the main area selects a TARGET. Up = the macro header always; Down = from the header the
      focused macro's first target, then the next target below; Left / Right in the main area = the neighbour column with
      targets (the same row when it has one, else its last); in the header Left / Right = the macro as before */
   u32 m=perf_macro_focus(-1);MacroDisplay d;macro_snapshot(m,&d);
   if(index==1){if(s->macro_edit){s->macro_edit=0;refresh(s);}}
   else if(index==8){if(!s->macro_edit){if(d.count){s->macro_edit=1;s->macro_tgt=0;refresh(s);}}else if(s->macro_tgt+1u<d.count){s->macro_tgt++;refresh(s);}}
   else if(!s->macro_edit){
    int focus=(int)m+(index==9?1:-1);
    if(focus<0)focus=0;if(focus>7)focus=7;
    macro_select((u32)focus);refresh(s);
   }else for(int c=(int)m+(index==9?1:-1);c>=0&&c<8;c+=index==9?1:-1){MacroDisplay e;macro_snapshot((u32)c,&e);if(!e.count)continue;
    macro_select((u32)c);if(s->macro_tgt>=e.count)s->macro_tgt=e.count-1u;refresh(s);break;}
   return 1;
  }
  if(code==0xaf&&s->active&&!s->mview&&s->view&&(index==0||index==9)){
   /* Run 18: Left/Right select the previous/next track (no wrap), as a tap on the track strip. */
   s->arrow_down|=bit;int t=(int)track_index()+(index==9?1:-1);
   if(t>=0&&t<8)perf_track_select((u32)t);return 1;
  }
  if(index!=1&&index!=8)return 0;
  if(code==0xaf&&s->active&&!s->mview&&s->view){
   s->arrow_down|=bit;
   s->focus=index==8?0u:1u; /* exp44: Up = the top row (Arp | Chord), Down = Play */
   void *group=(void*)(s->view+0x9018u);
   NFN(0x08170c86,void(*)(void*,u32))(group,s->focus);
   perform_frame(group,s->focus);ui_commit();return 1;
  }
  if(code==0xaf&&s->active&&pitched(current_track())){
   s->arrow_down|=bit;u32 track=current_track();int offset=0;
   ui_get(&track,KEY_OCTAVE,&offset);
   offset+=index==1?1:-1;if(offset<-5)offset=-5;if(offset>5)offset=5;
   ui_post((u32)(0xcf),(u32)(track),(u32)(KEY_OCTAVE),(u32)((u32)offset));
   NFN(0x08139138,void(*)(void*))(MODEL);ui_commit();refresh(s);return 1;
  }
 }
 return 0;
}
void perf_nav(u32 page){(void)page;Perf *s=perf(0);if(s&&!s->nav){for(u32 i=0;i<5;i++)B(PROJ_TAB_WIDGETS,i*0xd0u)=1;s->active=0;s->view=0;if(s->mview){s->mview=0;macro_view_set(0);}}}
/* Run 19 (exp8 hardware: "mixer hold + pad for soloing ... left me stranded on an old weird settings page").
   The K16 hold controls (drums/controls.c, state 24048CC0: magic, button, used, await, page, ..., generation +2C)
   go back to the PAGE NUMBER they saved when LAUNCH/MIXER went down. Perform, Macro, Settings, Projects and Track
   FX are views of ours over the native pages 1A/13, and the hold's navigation to the Mixer ends them: the return
   showed the bare native Project Settings page 1A. Called by fx_nav on every navigation before the views are ended
   (fx = Track FX is showing): remembers the view at the hold's own navigation and gives it back on the hold's
   return navigation (0 none, 1 Track FX, 2+n = PROJ view n), which fx_nav / perf_hold_reopen then put back. */
#define K16_HOLD ((volatile u32*)0x24048cc0u)
u32 perf_hold_view(u32 page,u32 fx){
 if(K16_HOLD[0]!=0x354d5442u)return 0;
 u32 button=K16_HOLD[1],gen=K16_HOLD[11];if(button!=2&&button!=3&&button!=5)return 0; /* run 21: TRACKS hold too */
 Perf *s=perf(fx?1:0);if(!s)return 0;
 if(page==(button==2?0x02u:button==3?0x1eu:0x1fu)){ /* the hold's navigation (the native MIXER press navigates again while held) */
  u32 v=fx?1u:s->active&&s->mview<4?2u+s->mview:0;
  if(v||s->hold_gen!=gen){s->hold_gen=gen;s->hold_view=v;}
  return 0;
 }
 if(!K16_HOLD[2]||s->hold_gen!=gen||!s->hold_view||page!=K16_HOLD[4])return 0;
 u32 v=s->hold_view;s->hold_view=0;return v;
}
void perf_hold_reopen(u32 view){ /* after perf_nav: the PROJ view as toggle() opens it; the navigation in progress builds it */
 Perf *s=perf(0);if(!s||view>3)return;
 macro_view_set(0);s->active=1;s->view=0;s->mview=view;s->macro_edit=0;s->focus=view?0u:1u; /* exp17: Perform opens on the Chord row (row 0 = Play now) */s->touch_bar=0;
}
int perf_macro_view(void){Perf *s=perf(0);return s&&s->active&&s->mview==1?1:0;} /* run 18: no macro row on Perform */
int perf_macro_targets(void){Perf *s=perf(0);return s&&s->active&&s->mview==1&&s->macro_edit;}
/* One focused macro for Perform and the Macro tab; set < 0 only reads it. */
/* exp3r: the footer ink of "M3 \xb7 Param" (playground_ui.c footer_colour): the target's track colour, -1 = not shown */
int perf_macro_ink(void){Perf *s=perf(0);if(!s||!s->active||s->mview!=1||!s->macro_edit)return -1;MacroDisplay d;macro_snapshot(s->macro_focus&7u,&d);
 if(s->macro_tgt>=d.count||d.targets[s->macro_tgt].track>7)return -1;return (int)(NFN(0x08140ebc,u32(*)(u32))(d.targets[s->macro_tgt].track)&0xffu);}
unsigned perf_macro_target(int set){Perf *s=perf(0);if(!s)return 0;if(set>=0&&set<3)s->macro_tgt=(u32)set;return s->macro_tgt<3u?s->macro_tgt:0u;}
u32 perf_macro_focus(int set){
 Perf *s=perf(0);if(!s)return 0;
 if(set>=0&&set<8){s->macro_focus=(u32)set;if(s->mview==1)macro_title(s->titles[0]);}
 return s->macro_focus&7u;
}
static void copy(char*,const char*,const char*);
__attribute__((used,retain)) int perf_toolbar(void *model,void *out){
 Perf *s=perf(0);if(!s||!s->active||!out||(B(model,0x12c)!=0x1a&&B(model,0x12c)!=0x13))return 0;
 /* exp6 (exp5 photos): ONE footer on all four PROJ views. Perform | Macro | Settings | Projects always
    in slots 0..3 (the current one lit, native tab style; a tap switches like the PROJ cycle), the view's own
    actions in the free slots 4/5 beside them: Perform/Macro Motion; Settings Set Time (slot 5 empty, exp7); Projects Save,
    Load (native ids). The firmware label is plain text on the left of the Settings footer (the footer title
    text, where the other views show the view name), no button ("left of the footer, plain text"). */
 static const u16 tabs[4]={PERF_TAB,MACRO_TAB,SETTINGS_TAB,PROJECT_TAB};
 static const char *const names[4]={"Perform","Macro","Settings","Projects"};
 /* No divider lines on these four tabs (exp5 photo: stray dividers in the Settings footer): the native
    tab paint (08182A04 in 1.6.8) draws a left divider when the widget's +CE flag is set, which its constructor
    sets on every tab. Cleared here while this footer is up, set again by perf_nav when Perform is left. */
 /* exp19 (22 Nov): the four view tabs sit one slot to the right (slots 1..4), slot 0 stays empty (room for the
    name on the left), slot 5 is the view's one action: Perform none, Macro Motion, Settings Set Time, Projects Save
    (Load is in the Projects burger). No Tap. Left text: the selected track's name on Perform and Macro (drawn in the
    track colour, see footer_ink), the firmware label on Settings. */
 int changed=0;{void *r=(u8*)out+NOFF_HDR(0x74);if(s->mview!=3&&(H(r,44)||!B(r,0x20))){zero(r,48);B(r,0x20)=1;changed=1;}}
 /* exp37 ("too confusing otherwise"): on Projects, Load is back in the footer beside Save (native action 8B, the
    one the Projects burger's Load cell sends): the four tabs move one slot left there (slots 0..3), Load slot 4, Save 5. */
 u32 first=s->mview==3?0u:1u;
 for(u32 i=0;i<4;i++){changed|=header_fixed_tab(out,i+first,tabs[i],names[i],s->mview==i);B(PROJ_TAB_WIDGETS,(i+first)*0xd0u)=0;}
 if(s->mview==3)return changed|header_fixed_action(out,4,EV171(0x8bu),"Load",0)|header_fixed_action(out,5,EV171(0x8fu),"Save",0); /* p171 s16: native Load/Save 8D/91 in 1.7.1 (template 081AA588); 8F was another action */
 if(s->mview==2){copy(out,(const char*)W((void*)0x08162ad8u,0),0); /* the label the build wrote (<= 31 chars, preview_identity) */
#if BENTO_FW>=168
  {extern void ext_title(char*);ext_title(out);} /* SD-card extension: hook 0 may append ("Ext 1"), port/ext_ui.c */
#endif
  return changed|header_fixed_action(out,5,EV171(0x36u),"Set Time",0);} /* p171 s16: native Set Time 0x38 in 1.7.1 */
 {u32 h=0;char name[32];name[0]=0;
  if(NFN(0x08133960,int(*)(void*,u32,u32*))(MODEL,track_index(),&h)&&h)ui_name(&h,name);
  name[23]=0;
#if BENTO_FW==171
  /* exp3r (9 Dec): a target selected on the Macro view - "M3 \xb7 Param" (pg_footer_ink: the target's track colour) */
  u32 key=track_index()+1u;
  if(s->mview==1&&s->macro_edit){MacroDisplay d;u32 m=s->macro_focus&7u;macro_snapshot(m,&d);if(s->macro_tgt<d.count){
   u32 k=0;name[k++]='M';name[k++]=(char)('1'+m);name[k++]=' ';name[k++]=(char)0xb7;name[k++]=' ';
   for(u32 j=0;j<11&&d.targets[s->macro_tgt].name[j];j++)name[k++]=d.targets[s->macro_tgt].name[j];name[k]=0;key|=(0x80u|m<<4|s->macro_tgt)<<8;}}
  copy(out,name,0);
  if(s->ttrack!=key){s->ttrack=key;changed=1;} /* exp3m (gesture 21: Left/Right chose the track, the name stayed) */
#else
  copy(out,name,0);
#endif
 }
 if(!s->mview){void *r=(u8*)out+NOFF_HDR(0x74)+5*48;if(H(r,44)||!B(r,0x20)){zero(r,48);B(r,0x20)=1;changed=1;}return changed;}
 return changed|header_fixed_action(out,5,MOTION_TOGGLE,
#if BENTO_FW>=168
  motion_text(s),
#else
  "Motion",
#endif
  s->motion.enabled);
}
static void copy(char *d,const char *a,const char *b){while(*a)*d++=*a++;while(b&&*b)*d++=*b++;*d=0;}
static int global_config_key(u32 key){return key==0x83||key==0xa2||key==0xa3||key==0xe1||key==0x67||key==0xa4;}
static int pad_config_key(u32 key){return key==KEY_FIXED||key==KEY_VELOCITY||key==KEY_OCTAVE;}
int perf_header(void *out,u32 caller){
 Perf *s=perf(0);if(!s||!s->active||(caller&~1u)!=0x08145f22u||!registry())return 0;
 if(s->mview==3)return 0;
 s->view=(u32)out-0x93c4;zero(out,0x54);B(out,0)=3;
 if(s->mview==2){
  static const char *const labels[2]={"Global Settings","Date and Time"};
  /* The native Set Time action reads the second strip. */
  static const u16 keys[3][8]={{0x83,0xa2,0xa3,0xe1,0x67,0xa4,0,0},{NKEY(0x1d4),NKEY(0x1d5),NKEY(0x1d6),NKEY(0x1d7),NKEY(0x1d8),0,0,0},{KEY_PROJ_MIDI_PORT,KEY_PROJ_MIDI_CH,0,0,0,0,0,0}};
  /* exp22: the third row is "Project" (MIDI In Port, MIDI In Ch, Mixer Opens, CPU Log); the Pads / Track row
     is gone (Fixed Vel, Velocity, Pad Octave are on Perform). Date and Time stays the second strip (native Set Time). */
  copy(s->titles[2],"Project",0);
  /* exp6: the firmware label (the text the build wrote for the native version) as plain text after the
     first title, not a footer button (exp5 photos). Bounded to the title buffer. */
  for(u32 r=0;r<3;r++){W(out,4+r*4)=(u32)(r<2?labels[r]:s->titles[2]);for(u32 i=0;i<8;i++)H(out,0x14+r*16+i*2)=keys[r][i];}
  if(encoder_speed_owned())H(out,0x14+12)=ENCODER_SPEED_KEY;
  if(mixer_opens_owned())H(out,0x14+2*16+2*2)=MIXER_OPENS_KEY;
  if(new_clip_owned())H(out,0x14+2*16+3*2)=NEW_CLIP_KEY; /* exp25 item 8: beside Mixer Opens */
  if(colours_owned())H(out,0x14+2*16+4*2)=COLOURS_KEY; /* exp26 item 2: beside New Clip */
#if BENTO_FW>=168
  if(cpu_log_owned())H(out,0x14+2*16+7*2)=CPU_LOG_KEY; /* run 22: last cell of the Pads / Track row. exp13: a fourth
     "Diagnostics" row does not fit - the native row pitch puts it over the footer, and moved rows clip their labels */
#endif
#if BENTO_FW>=168
  {extern void ext_settings_rows(void*);ext_settings_rows(out);} /* exp26 item 3: the extension's Pad Edit (port/ext_ui.c) */
#endif
  return 1;
 }
 if(s->mview==1){
  macro_title(s->titles[0]);
  B(out,0)=1;W(out,4)=(u32)s->titles[0];
  for(u32 i=0;i<8;i++)H(out,0x14+i*2)=0;
  return 1;}
 char n[3]={'1',0,0};u32 t=track_index();n[0]=(char)('1'+(t<8?t:0));
 copy(s->titles[1],"Chord / Track ",n);copy(s->titles[2],"Arp / Track ",n);copy(s->titles[3],"Play / Track ",n);
 W(out,4)=(u32)s->titles[3];W(out,8)=(u32)s->titles[1];W(out,12)=(u32)s->titles[2];
 /* Run 18 (native_perform.png): Chord | Type | Voicing | Inversion | - | Velocity | Fixed Vel | -, and
    Arp | Mode | Rate | Octaves | Gate | Ratchet | Swing | BPM (the native project swing/tempo). */
 /* exp17 (22 Nov: "three things in two rows. chord, arp and general stuff"): three rows, the track strip gone
    (the track name is the footer title, Left/Right still switch tracks). Row 0 (the bar that also draws the piano)
    = Play, drawn third: Octave | Velocity | Fixed Vel | Root | Scale | - | - | BPM. The arp row's Swing is the project
    swing, which the arp now follows too; Ratchet stays a macro target only. */
 /* exp19 (22 Nov): Swing beside BPM (project-wide); the Arp row ends after Gate. */
 /* exp29: Transpose and Mode (pads transpose the track picked with Left/Right) end the pad row; Swing and BPM
    moved up to the end of the Chord row. */
 /* exp44 (2 Dec): two rows. Top: Arp | Mode | Rate (tap: Gate) | Octaves | Chord | Type | Voicing | Inversion;
    second: Pad Octave | Velocity | Fixed Vel | Root | Scale | BPM (tap: Swing) | Transpose | Mode. The arp bar is empty. */
 static const u16 play[8]={KEY_OCTAVE,KEY_VELOCITY,KEY_FIXED,KEY_ROOT,KEY_SCALE,KEY_BPM,TR_KEY,TR_MODE_KEY};
 static const u16 chord[8]={KEY_ARP,KEY_AMODE,KEY_ARATE,KEY_AOCT,KEY_CHORD,KEY_CTYPE,KEY_VOICING,KEY_INVERSION};
 for(u32 i=0;i<8;i++){H(out,0x14+i*2)=play[i];H(out,0x24+i*2)=chord[i];H(out,0x34+i*2)=0;}
 if(s->tap_bpm)H(out,0x14+5*2)=KEY_SWING;if(s->tap_rate)H(out,0x24+2*2)=KEY_AGATE;
 return 1;
}
/* The native getter on node h, guarded against our own re-entry (callers check in_get first). */
static int perf_native_get(Perf *s,void *m,u32 h,u32 key,void *out){s->in_get=1;int ok=NFN(0x08133614,int(*)(void*,void*,u32,void*))(m,&h,key,out);s->in_get=0;return ok;}
int perf_get(void *m,void *handle,u32 key,void *out){
 if(key==KEY_RAMT&&m==MODEL&&out)return perf_ratchet_get(handle,out); /* any page: also a macro target */
 if(m==MODEL&&motion_capture_get(handle,key,out))return 1;
 Perf *s=perf(0);if(!s||!s->active||!out)return 0;
 if(s->mview==2&&!pad_config_key(key)){
  if(key==ENCODER_SPEED_KEY){if(!encoder_speed_owned())return 0;W(out,0)=s->encoder_speed.mode;return 1;}
  if(key==MIXER_OPENS_KEY){if(!mixer_opens_owned())return 0;W(out,0)=s->mixer_opens;return 1;}
  if(key==NEW_CLIP_KEY){if(!new_clip_owned())return 0;W(out,0)=s->new_clip?s->new_clip-1u:0u;return 1;} /* exp33: never set = 1 bar (stock 16 steps) */
  if(key==COLOURS_KEY){if(!colours_owned())return 0;W(out,0)=(COLOUR_ROT&7u)+1u;return 1;}
  if(project_config_key(key)){if(s->in_get)return 0;u32 h=settings();return h?perf_native_get(s,m,h,key,out):0;}
#if BENTO_FW>=168
  if(key==CPU_LOG_KEY){if(!cpu_log_owned())return 0;W(out,0)=(u32)diag_cpu_log(-1);return 1;}
  {extern int ext_settings_get(u32,void*);if(ext_settings_get(key,out))return 1;} /* exp26 item 3 */
#endif
  if(!global_config_key(key))return 0;
  if(s->in_get)return 0;
  return perf_native_get(s,m,0xfffffffeu,key,out);
 }
 if(s->mview==3)return 0;
 if(key==KEY_OCTAVE){if(s->in_get)return 0;u32 h=current_track();if(!perf_native_get(s,m,h,key,out))W(out,0)=0;return 1;}
 if(key>=KEY_BPM&&key<=KEY_SWING){
  if(s->in_get)return 0; /* our own read of the settings node (below) */
  u32 h=settings();if(!h)return 0;
  if(!perf_native_get(s,m,h,key,out))W(out,0)=0;return 1;
 }
 /* Only our own keys below: current_track() itself reads the project's
    property 131 through this very getter, so looking it up for every key
    recursed until the stack overflowed (1.6P5 reset on PROJ+PLAY). */
 if(!key){W(out,0)=0;return 1;} /* empty encoder slots */
 if(key==TR_KEY||key==TR_MODE_KEY){extern int tr_get(u32,u32);if(s->mview)return 0;W(out,0)=(u32)tr_get(current_track(),key==TR_MODE_KEY);return 1;} /* exp29 */
 if(key!=KEY_TAP&&key!=KEY_FIXED&&key!=KEY_VELOCITY&&key!=KEY_CHORD&&key!=KEY_CTYPE&&key!=KEY_VOICING&&key!=KEY_INVERSION&&key!=KEY_ARP&&key!=KEY_AMODE&&key!=KEY_ARATE&&key!=KEY_AOCT&&key!=KEY_AGATE)return 0;
 PerfTrack *e=entry(s,current_track(),0);
 if(key==KEY_TAP){W(out,0)=s->tap_count&1u;return 1;} /* flips with every tap */
 if(key==KEY_FIXED){W(out,0)=e&&e->on;return 1;}
 if(key==KEY_VELOCITY){W(out,0)=e?e->velocity:100;return 1;}
 if(key==KEY_CHORD){W(out,0)=e&&e->chord;return 1;}
 if(key==KEY_CTYPE){W(out,0)=e?e->type:CHORD_DEFAULT_TYPE;return 1;}
 if(key==KEY_VOICING){W(out,0)=e?e->voicing:0;return 1;}
 if(key==KEY_INVERSION){W(out,0)=e?e->inversion:0;return 1;}
 if(key==KEY_ARP){W(out,0)=e?e->arp:0;return 1;}
 if(key==KEY_AMODE){W(out,0)=e?e->amode:0;return 1;}
 if(key==KEY_ARATE){W(out,0)=e?e->arate:4;return 1;}
 if(key==KEY_AOCT){W(out,0)=e?e->aoct:1;return 1;}
 if(key==KEY_AGATE){W(out,0)=e?e->agate:50;return 1;}
 return 0;
}
/* Tap tempo: a tap is any change of the Tap field (touch or a knob nudge).
   Taps 0.2..2 s apart; the average of the last four intervals sets BPM. */
static void tap(Perf *s){
 u32 now=TICK,dt=now-s->tap_last;
 if(!s->tap_count||dt<200||dt>2000){s->tap_count=1;s->tap_last=now;return;}
 for(u32 i=3;i>0;i--)s->taps[i]=s->taps[i-1];s->taps[0]=dt;s->tap_last=now;if(s->tap_count<5)s->tap_count++;
 u32 n=s->tap_count-1,sum=0;for(u32 i=0;i<n;i++)sum+=s->taps[i];
 int bpm=(int)((60000u*n+sum/2)/sum);if(bpm<40)bpm=40;if(bpm>250)bpm=250;project_set(KEY_BPM,bpm);
}
/* exp19: out of the full .kitlock cave (11 B over) */ int perf_page_active(void){Perf *s=perf(0);return s&&s->active;}
int perf_navigation(void *event){
 if(H(event,0)==MOTION_TOGGLE){
#if BENTO_FW>=168
  u32 page=B(MODEL,0x12c);int here=page==8||page==9; /* run 22: also the synth pages' Motion button (page 09) */
  Perf *s=perf(here);if(!s||(!s->active&&!here))return 0;
#else
  Perf *s=perf(B(MODEL,0x12c)==8);if(!s||(!s->active&&B(MODEL,0x12c)!=8))return 0;
#endif
  cm_enable(&s->motion,!s->motion.enabled);
  ui_commit();return 1;
 }
 if(H(event,0)==TAP_ACTION){Perf *s=perf(0);if(!s||!s->active)return 0;tap(s);refresh(s);return 1;}
 u32 c=H(event,0);if(c!=PERF_TAB&&c!=MACRO_TAB&&c!=SETTINGS_TAB&&c!=PROJECT_TAB&&c!=0x1062u&&c!=0x1063u)return 0;
 Perf *s=perf(0);if(!s||!s->active)return 0;
 u32 want=c==MACRO_TAB?1:c==SETTINGS_TAB||c==0x1063u?2:c==PROJECT_TAB||c==0x1062u?3:0;
 if(s->mview!=want){
  macro_view_set(0);s->mview=want;s->macro_edit=0;s->focus=want?0u:1u;s->view=0;
  nav(s,MODEL,want==3?0x13:0x1a);
 }return 1;
}
/* exp14 (19 Nov): the Perform and Macro views get their own burgers (seq_nav_ui.c seq_nav_menus):
   Perform = Clear Motion, Reset Chord/Arp, Undo; Macro = Clear Macro, Clear All Macros, Copy Macro, Paste Macro, Undo.
   Ids PERF_MENU+0..7 (unused by native and ours). */
#define PERF_MENU 0x10a0u
int perf_mview(void){Perf *s=perf(0);return s&&s->active?(int)s->mview:-1;}
static __attribute__((noinline)) void clear_motion(Perf *s){
 u32 owner=0,seq=0,row=16,track=8,steps=0;if(!W(MODEL,0)||!cm_selected(&owner,&seq,&row,&track,&steps))return;
 if(s->motion.enabled)cm_enable(&s->motion,0);
 NFN(0x081338dc,void(*)(void*,u32*))(MODEL,&seq); /* one native Undo snapshot of the sequence */
 for(u32 lane=0;lane<4;lane++)for(u32 p=0;p<steps&&p<256;p++)
  if(NFN(0x081322f6,int(*)(void*,u32*,u32,u32))(MODEL,&seq,lane,p))NFN(0x0813706c,void(*)(void*,u32*,u32,u32,int,u32))(MODEL,&seq,lane,p,0,0);
 void *node=0;if(NFN(0x0812ea72,int(*)(void*,u32,void**,int))((void*)W(MODEL,0),seq,&node,0)&&node)for(u32 lane=0;lane<4;lane++)B(node,0x80a+lane)=0;
 s->undo_kind=2;ui_commit();
}
static __attribute__((noinline)) int perf_menu(Perf *s,u32 a){
 if(a>=3){extern int macro_menu(u32,u32);if(macro_menu(a-3,s->macro_focus))refresh(s);return 1;}
 if(a==0){clear_motion(s);refresh(s);return 1;}
 PerfTrack *e=entry(s,current_track(),a==1);
 if(a==1&&e){s->undo=*e;s->undo_kind=1;u32 h=e->handle,on=e->on,v=e->velocity,ver=e->ver,r=e->rcut;
  e->chord=0;e->type=CHORD_DEFAULT_TYPE;e->voicing=0;e->inversion=0;e->arp=0;e->amode=0;e->arate=4;e->aoct=1;e->agate=50;
  e->handle=h;e->on=on;e->velocity=v;e->ver=ver+1;e->rcut=r;refresh(s);return 1;}
 if(a==2){if(s->undo_kind==1&&e&&e->handle==s->undo.handle){u32 ver=e->ver;*e=s->undo;e->ver=ver+1;}
  else{extern void seq_nav_undo(void*);seq_nav_undo(MODEL);}s->undo_kind=0;refresh(s);return 1;}
 return 1;
}
int perf_event(void *v,void *event){
 Perf *s=perf(0);if(!s||!s->active)return 0;
 if(s->view==(u32)v&&H(event,0)==EV171(0xcf)&&W(event,8)==KEY_RAMT&&s->mview!=2&&s->mview!=3){perf_ratchet_set(current_track(),(int)W(event,12));refresh(s);return 1;}
 if(perf_navigation(event))return 1;
 if(s->mview==3)return 0;
 {u32 c=H(event,0);if(c>=PERF_MENU&&c<=PERF_MENU+7u)return perf_menu(s,c-PERF_MENU);} /* exp14: Perform / Macro burgers */
 {extern int seq_nav_global(void*,void*);u32 c=H(event,0);if(c>=0x1062u&&c<=0x1064u)return seq_nav_global(MODEL,event);} /* P17 burger */
 #if BENTO_FW>=168
 /* exp24 item 1: Settings keeps Set Time enabled (native CD would disable it off the global node, port/diag_ui.c) and
    sets the clock from Year/Month/Day/Hour/Minute by key, wherever the cells sit. */
 if(s->view==(u32)v&&s->mview==2&&H(event,0)==EV171(0xcd))return 1;
 if(s->view==(u32)v&&s->mview==2&&H(event,0)==EV171(0x36)){
  settime_apply(v);refresh(s);return 1;
 }
 #endif
 if(s->view!=(u32)v||H(event,0)!=EV171(0xcf))return 0;
 u32 key=W(event,8);int value=(int)W(event,12);
 if(s->mview==2&&!pad_config_key(key)){
  if(key==ENCODER_SPEED_KEY){
   if(!encoder_speed_owned())return 0;
   if(value<0)value=0;if(value>3)value=3;
   if(s->encoder_speed.mode!=(u32)value){zero(&s->encoder_speed,sizeof(s->encoder_speed));zero(s->fx_fraction,sizeof(s->fx_fraction));s->fx_fraction_next=0;s->encoder_speed.mode=(u32)value;}
   refresh(s);return 1;
  }
  if(key==MIXER_OPENS_KEY){if(!mixer_opens_owned())return 0;s->mixer_opens=value>0;refresh(s);return 1;}
  if(key==NEW_CLIP_KEY){if(!new_clip_owned())return 0;if(value<0)value=0;if(value>6)value=6;s->new_clip=(u32)value+1u;refresh(s);return 1;}
  if(key==COLOURS_KEY){if(!colours_owned())return 0;if(value<1)value=1;if(value>8)value=8;COLOUR_ROT=(u32)(value-1); /* exp26 item 2 */
   B((u8*)0x30034d48u+NOFF_ROOT(0x1f8u),0)=1;NFN(0x08139138,void(*)(void*))(MODEL);refresh(s);return 1;} /* full repaint, pads rebuilt */
  if(project_config_key(key)){u32 h=settings();if(!h)return 0;ui_post((u32)(0xcf),(u32)(h),(u32)(key),(u32)((u32)value));ui_commit();refresh(s);return 1;}
#if BENTO_FW>=168
  if(key==CPU_LOG_KEY){if(!cpu_log_owned())return 0;diag_cpu_log(value>0);refresh(s);return 1;}
  {extern int ext_settings_set(u32,int);int r=ext_settings_set(key,value);if(r==2){s->view=0;nav(s,MODEL,0x1a);return 1;}if(r){refresh(s);return 1;}} /* exp26 item 3; 2 = the rows changed: rebuild the page (keys are read when it is built) */
#endif
  if(!global_config_key(key))return 0;
  ui_post((u32)(0xcf),(u32)(0xfffffffeu),(u32)(key),(u32)((u32)value));
  refresh(s);return 1;
 }
 /* exp19 (Pad Octave / Root / Scale "changes on screen but doesnt do anything to the sound"): the edit is a
    posted model event, so the native pad rebind (0813A880) ran BEFORE the value changed. It now runs from perf_tick a
    few ticks later, once the model has taken the edit - for Root and Scale too (they had no rebind at all). */
 if(key==TR_KEY||key==TR_MODE_KEY){if(s->mview)return 0;extern void tr_set(u32,u32,u32);tr_set(current_track(),key==TR_MODE_KEY,value>0);ui_commit();} /* exp29 */
 else if(key==KEY_OCTAVE){u32 t=current_track();if(value<-5)value=-5;if(value>5)value=5;ui_post((u32)(0xcf),(u32)(t),(u32)(key),(u32)((u32)value));s->pads_rebind=3;ui_commit();}
 else if(key>=KEY_BPM&&key<=KEY_SWING){project_set(key,value);if(key==KEY_ROOT||key==KEY_SCALE)s->pads_rebind=3;}
 else if(key==KEY_TAP)tap(s);
 else if(key==KEY_FIXED||key==KEY_VELOCITY||key==KEY_CHORD||key==KEY_CTYPE||key==KEY_VOICING||key==KEY_INVERSION){
  PerfTrack *e=entry(s,current_track(),1);if(!e)return 1;
  if(value<0)value=0;
  if(key==KEY_FIXED)e->on=value?1:0;else if(key==KEY_VELOCITY)e->velocity=(u32)(value<1?1:value>127?127:value);
  else if(key==KEY_CHORD)e->chord=value?1:0;else if(key==KEY_CTYPE)e->type=(u32)value<CHORD_TYPES?(u32)value:CHORD_TYPES-1;
  else if(key==KEY_VOICING)e->voicing=value>3?3:(u32)value;else e->inversion=value>3?3:(u32)value;
  if(key>=KEY_CHORD&&key!=KEY_FIXED&&key!=KEY_VELOCITY){e->ver++;if(!e->ver)e->ver=1;} /* SEQ chord mode adopts it */
  perf_tick();ui_commit();
 }else if(key>=KEY_ARP&&(key==KEY_ARP||key==KEY_AMODE||key==KEY_ARATE||key==KEY_AOCT||key==KEY_AGATE)){
  PerfTrack *e=entry(s,current_track(),1);if(!e)return 1;
  if(key==KEY_ARP)e->arp=value<0?0:value>ARP_ON_MAX?ARP_ON_MAX:(u32)value;
  else if(key==KEY_AMODE)e->amode=value<0?0:value>4?4:(u32)value;
  else if(key==KEY_ARATE)e->arate=value<0?0:value>7?7:(u32)value;
  else if(key==KEY_AOCT)e->aoct=value<1?1:value>4?4:(u32)value;
  else e->agate=value<10?10:value>100?100:(u32)value;
  perf_tick();ui_commit();
 }else return 0;
 refresh(s);return 1;
}
int perf_bar_kind(void *bar){
 Perf *s=perf(0);if(!s||!s->active||!s->view||!bar||B(MODEL,0x12c)!=0x1a)return 0;
 if(s->mview==1)return (u32)bar==s->view+0x38u?3:0;
 if(s->mview)return 0;
 if((u32)bar==s->view+0x38u)return 1;
 if((u32)bar==s->view+0x2430u)return 4;
 if((u32)bar==s->view+0x4828u)return 5;
 return 0;
}
int perf_point_hit(void *app,void *point,void **out){
 Perf *s=perf(0);if(!s||!s->active||!s->view||!point||!out||B(MODEL,0x12c)!=0x1a||s->mview>1)return 0;
 if((W(app,0x48)&&!B((void*)W(app,0x48),0x30))||(W(app,0x44)&&!B((void*)W(app,0x44),0x30)))return 0;
 int x=(int)W(point,0),top=480-(int)W(point,4);
 if(s->mview==1?x<6||x>=1274||top<8||top>=428:top<147||top>=430)return 0; /* run 21 (final): the piano / strip area under the rows */
 *out=(void*)(s->view+0x38u);return 1;
}
u32 perf_display_state(char *name){
 Perf *s=perf(0);if(!s)return 0;
 PerfTrack *e=entry(s,current_track(),0);
 if(name){u32 i=0;if(s->name_track==current_track())while(s->name[i]&&i<11){name[i]=s->name[i];i++;}name[i]=0;}
 return (s->focus!=0)|(s->macro_focus<<1)|(e&&e->chord?16u:0)|(e?e->arp<<5:0)|(track_index()<<8)|(s->focus<<16);
}
int perf_bar_down(void *bar,void *point){
 int kind=perf_bar_kind(bar);if(!kind||!point)return 0;
 Perf *s=perf(0);s->touch_bar=(u32)bar;s->touch_x=(int)W(point,0);s->touch_y=(int)W(point,4);return 1;
}
int perf_bar_up(void *bar,void *point){
 int kind=perf_bar_kind(bar);if(!kind)return 0;
 Perf *s=perf(0);u32 down=s->touch_bar;s->touch_bar=0;if(down!=(u32)bar||!point)return 1;
 int x=(int)W(point,0),y=(int)W(point,4),dx=x-s->touch_x,dy=y-s->touch_y;
 if(dx<-30||dx>30||dy<-30||dy>30||x<6||x>=1274)return 1;
 if(kind>=4){
  {u32 i=(u32)(x-6)/159u;u16 k=H((u8*)bar+0x38+(i>7?7u:i)*0x468,0x9c); /* exp44: tap pairs Rate <> Gate, BPM <> Swing */
#if BENTO_FW==171
   /* p171 s17 (exp3j: a tap on Rate did not show Gate): refresh() re-reads values only; the row's keys come from
      perf_header, which runs when the page is built - so the page is built again (same page, same row focus) */
   if(k==KEY_ARATE||k==KEY_AGATE||k==KEY_BPM||k==KEY_SWING){if(k==KEY_ARATE||k==KEY_AGATE)s->tap_rate^=1u;else s->tap_bpm^=1u;
    s->tap_rebuild=1;refresh(s);return 1;}   /* not inside the touch dispatch: perf_tick builds the page again */
  /* exp3m (8 Dec): a tap on the Arp cell = on / off (no stepping through the modes - it jumped Off -> Latch); off
     remembers the mode, on brings it back (On the first time); the cell's encoder chooses the mode (Off / On / Latch / Hold) */
  if(k==KEY_ARP&&s->mview!=2&&s->mview!=3){PerfTrack *e=entry(s,current_track(),1);if(e){u32 j=(u32)(e-s->tracks);
    if(e->arp){s->alast[j]=(u8)e->arp;e->arp=0;}else e->arp=s->alast[j]?s->alast[j]:1u;perf_tick();ui_commit();refresh(s);}return 1;}}
#else
   if(k==KEY_ARATE||k==KEY_AGATE){s->tap_rate^=1u;refresh(s);return 1;}if(k==KEY_BPM||k==KEY_SWING){s->tap_bpm^=1u;refresh(s);return 1;}}
#endif
  s->focus=(u32)kind-3u;
  NFN(0x08170c86,void(*)(void*,u32))((void*)(s->view+0x9018u),s->focus);
  perform_frame((void*)(s->view+0x9018u),s->focus);
  {extern int bar_switch_tap(void*,int);bar_switch_tap(bar,x);} /* run 21: switches are tappable */
  ui_commit();return 1;
 }
 if(kind==3){
  u32 i=(u32)(x-6)/159u;if(i>7)i=7;
  int top=480-y;if(top<8||top>=428)return 1;
  s->macro_edit=top>=MACRO_BODY_TOP;
  /* exp3r (9 Dec): a tap on a target selects it (a column without targets: the header stays selected) */
  if(s->macro_edit){MacroDisplay d;macro_snapshot(i,&d);u32 j=top>=MACRO_TARGET_TOP?(u32)(top-MACRO_TARGET_TOP)/MACRO_TARGET_PITCH:0u;
   if(!d.count){s->macro_edit=0;macro_select(i);refresh(s);ui_commit();return 1;}s->macro_tgt=j<d.count?j:d.count-1u;}
  if(!s->macro_edit)macro_touch(i);else{macro_select(i);if(top>=MACRO_TARGET_TOP&&top<MACRO_TARGET_TOP+3*MACRO_TARGET_PITCH)macro_binding_tap(i,(u32)(top-MACRO_TARGET_TOP)/MACRO_TARGET_PITCH);}
  refresh(s);
  ui_commit();return 1;
 }
 /* exp17: row 0's top = the Play row (a tap focuses it, switches flip); the piano below takes no taps (strip gone). */
#if BENTO_FW==171
 if(480-y>=77&&480-y<147){   /* p171 s17 (exp3j: tapping the second row did nothing): exp44 moved the Play row up to
    77..147 (perf_rows_layout), this range was still exp17's 149..219 */
#else
 if(480-y>=149&&480-y<219){
#endif
  s->focus=0;NFN(0x08170c86,void(*)(void*,u32))((void*)(s->view+0x9018u),0);perform_frame((void*)(s->view+0x9018u),0);
  {extern int bar_switch_tap(void*,int);bar_switch_tap(bar,x);}ui_commit();
 }
 return 1;
}
/* Saved with the track object (fx_save/fx_load). */
static void attr(void *params,const char *name,u32 value){void *a=NFN(0x08109cdc,void*(*)(void*,const char*))(params,name);if(a)NFN(0x0810958e,void(*)(void*,u32))(a,value);}
__attribute__((section(".text.bank1a"))) void perf_save(void *object,void *params){ /* R6.14: in a bank-1 cave */
 Perf *s=perf(0);if(!s||!object||!params)return;PerfTrack *e=entry(s,W(object,0x10),0);
 if(e&&(e->on||e->velocity!=100))attr(params,"bento_perf_velocity",e->on<<8|e->velocity);
 if(e&&(e->chord||e->type!=CHORD_DEFAULT_TYPE||e->voicing||e->inversion))attr(params,"bento_perf_chord",1u<<24|e->inversion<<16|e->voicing<<12|e->type<<4|e->chord);
 if(e&&(e->arp||e->amode||e->arate!=4||e->aoct!=1||e->agate!=50))attr(params,"bento_perf_arp",1u<<28|e->agate<<16|e->aoct<<12|e->arate<<8|e->amode<<4|e->arp); /* P28 */
 if(e&&e->rcut&&e->rcut<=100)attr(params,"bento_perf_ratchet",1u<<28|(100u-e->rcut)); /* R6.14: amount, saved only when not 100 % */
}
static int read(void *params,const char *name,u32 *value){void *a=params?NFN(0x08109c64,void*(*)(void*,const char*))(params,name):0;return a&&!NFN(0x08109566,int(*)(void*,void*))(a,value);}
void perf_load(void *node,void *object){
 if(!node||!object||!W(object,0x10))return;Perf *s=perf(0);
 if(s)cm_enable(&s->motion,0);
 void *params=NFN(0x08109268,void*(*)(void*,const char*))(node,"params");
 u32 vel=0,chord=0,arp=0,rt=0;int has_vel=read(params,"bento_perf_velocity",&vel),has_chord=read(params,"bento_perf_chord",&chord),has_arp=read(params,"bento_perf_arp",&arp),has_rt=read(params,"bento_perf_ratchet",&rt)&&(rt>>28)==1&&(rt&0xfffffffu)<=100;
 if(!has_vel&&!has_chord&&!has_arp&&!has_rt){PerfTrack *e=entry(s,W(object,0x10),0);if(e){u32 h=e->handle;zero(e,sizeof(*e));e->handle=h;e->velocity=100;e->type=CHORD_DEFAULT_TYPE;e->arate=4;e->aoct=1;e->agate=50;}return;}
 if(!s)s=perf(1);PerfTrack *e=entry(s,W(object,0x10),1);if(!e)return;
 u32 v=vel&255;e->on=has_vel?(vel>>8)&1:0;e->velocity=has_vel&&v>=1&&v<=127?v:100;
 if(has_chord&&(chord>>24)==1){e->ver=1;e->chord=chord&1;u32 t=(chord>>4)&255;e->type=t<CHORD_TYPES?t:CHORD_DEFAULT_TYPE;e->voicing=(chord>>12)&15;if(e->voicing>3)e->voicing=0;e->inversion=(chord>>16)&15;if(e->inversion>3)e->inversion=0;}
 else{e->chord=0;e->type=CHORD_DEFAULT_TYPE;e->voicing=0;e->inversion=0;}
 /* P28 arp: version 1 in bits 28..31 */
 if(has_arp&&(arp>>28)==1){e->arp=arp&15;if(e->arp>ARP_ON_MAX)e->arp=0;e->amode=(arp>>4)&15;if(e->amode>4)e->amode=0;e->arate=(arp>>8)&15;if(e->arate>7)e->arate=4;
  e->aoct=(arp>>12)&15;if(e->aoct<1||e->aoct>4)e->aoct=1;e->agate=(arp>>16)&255;if(e->agate<10||e->agate>100)e->agate=50;}
 else{e->arp=0;e->amode=0;e->arate=4;e->aoct=1;e->agate=50;}
 e->rcut=has_rt?100u-(rt&0xfffffffu):0;
}

/* P5: one chord per track. The performance page keeps it; SEQ chord mode
   (device.c) writes Type/Voicing/Inversion here when you edit them and starts
   an empty clip from it. */
/* Returns the chord's version (0: none). SEQ chord mode applies the chord when
   the version differs from the one it last saw. Smooth reads as Close there. */
int perf_chord_shared(u32 handle,u32 *type,u32 *voicing,u32 *inversion){
 PerfTrack *e=entry(perf(0),handle,0);if(!e||!e->ver)return 0;*type=e->type;*voicing=e->voicing==SMOOTH?0:e->voicing;*inversion=e->inversion;return (int)e->ver;
}
/* From SEQ chord mode. Keeps Smooth if SEQ only changed the type. */
void perf_chord_share(u32 handle,u32 type,u32 voicing,u32 inversion){
 PerfTrack *e=entry(perf(1),handle,1);if(!e||type>=CHORD_TYPES||voicing>2||inversion>3)return;
 if(!(e->voicing==SMOOTH&&voicing==0))e->voicing=voicing;
 e->type=type;e->inversion=inversion;if(!e->ver)e->ver=1;ui_commit();
}

/* P29 (the arp kept the pads but played nothing). While the
   Performance page shows an armed arp, the top bar's counter shows what the
   audio core reports: "A<blocks/100> P<presses> N<notes>". Blocks not
   counting = the arp clock never runs; notes counting but silent = the notes
   are posted but not played. */
int arp_diag(u32 *out);
static void put_num(char *p,u32 *k,u32 v){char t[10];u32 n=0;do{t[n++]=(char)('0'+v%10);v/=10;}while(v&&n<10);while(n)p[(*k)++]=t[--n];}
void perf_readout(void *out){
 Perf *s=perf(0);if(!s||!out)return;char *p=(char*)out+NOFF_HDR(0x196); /* readout text of the header record (1.6.8: +1AE) */
 if((p[0]=='R'&&p[1]=='E'&&p[2]=='C')||(p[0]=='N'&&p[1]=='O'))return;
 if(s->motion.enabled||s->motion.error){
#if BENTO_FW>=168
  /* Run 22 (teaser recording: a truncated "Motio" over 1:1 and the battery): on 1.6.8 this readout is the
     narrow position field left of the battery. The Motion buttons show the state instead (filled = armed; their
     text: the error, "Writing", else "Motion"; motion_text). */
  return;
#else
  copy(p,"Motion: ",s->motion.error?cm_label(&s->motion):s->motion.count?"writing":"armed");return;
#endif
 }
 if(!s->active||!s->arp_pub)return;
 u32 d[8];if(!arp_diag(d))return;u32 k=0;
 p[k++]='A';put_num(p,&k,(d[0]/100u)%1000u);p[k++]=' ';p[k++]='P';put_num(p,&k,d[1]%1000u);p[k++]=' ';p[k++]='N';put_num(p,&k,d[2]%1000u);p[k]=0;
}
/* exp25 item 8: the one native place that makes a clip, 08136BD4 (1.6.1; 1.6.8 08138168: "select the clip in this
   slot, make one if it is empty" - slot taps in Launch, track selection, Record, the sequencer's own new clip), calls
   the node constructor 0812E984 (type 18), which sets every property from the default table 0819A634 (1.6.8):
   Step Len 1/16, Snap Mode On, Step Count 16 (= 4 bars on the Bars encoder). Its one call there (08136CE4) comes here:
   when Settings "New Clip" is not 4 bars, Step Count is set on the new node at once, before the native code sets the
   row, names the clip and hands it to playback, so the clip is born with that length (no extra Undo step). */
__attribute__((used,noinline)) int new_clip_create(void *tree,u32 type,u32 parent,void **out){
 int ok=NFN(0x0812e984,int(*)(void*,u32,u32,void**))(tree,type,parent,out);
 Perf *s=perf(0);if(!ok||type!=0x18u||!out||!*out||!s||!s->new_clip||s->new_clip==1u||s->new_clip>7u)return ok; /* exp33: 1 bar = the stock length */
 extern u32 bars_new_clip_steps(u32,u32,u32);
 u32 snap=NFN(0x0812dc74,u32(*)(void*,u32))(*out,0x61),len=NFN(0x0812dc74,u32(*)(void*,u32))(*out,0x60);
 NFN(0x0812ddce,void(*)(void*,u32,u32))(*out,0x62,bars_new_clip_steps(1u<<(s->new_clip-1u),snap,len));
 return ok;
}
/* exp22: 1 = MIXER opens on Level (Settings "Mixer Opens"), 0 = on Track. */
int perf_mixer_opens_level(void){Perf *s=perf(0);return s&&s->mixer_opens;}
/* exp31: Settings "New Clip" and "Mixer Opens" were lost at every power-off (session-wide RAM only). The SD-card
   extension keeps them in \Playground\pads.txt: value = New Clip (0 = never set, else index + 1) | Mixer Opens << 4. */
u32 perf_session(u32 set,u32 v){Perf *s=perf((int)set);if(!s)return 0;if(set){s->new_clip=v&15u;s->mixer_opens=v>>4&1u;}return s->new_clip|s->mixer_opens<<4;}

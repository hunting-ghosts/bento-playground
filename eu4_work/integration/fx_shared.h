#include "native_ids.h" /* 1.6.8 port: NKEY/NUI */
#pragma once
typedef unsigned int u32;typedef unsigned char u8;typedef unsigned short u16;
#define W(p,o) (*(volatile u32*)((u8*)(p)+(o)))
#define H(p,o) (*(volatile u16*)((u8*)(p)+(o)))
#define B(p,o) (*(volatile u8*)((u8*)(p)+(o)))
#define FN(a,t) ((t)((a)|1u))
#ifdef BENTO_NATIVE_SYMBOLS /* 1.6.8 port/space: direct BL via linker symbol NAT_<address> */
#define NFN(a,t) ((t)({extern char NAT_##a[];(void*)NAT_##a;}))
#else
#define NFN(a,t) FN(a,t)
#endif
#define MAIL_MAGIC 0x324d5846u
/* All UI-owned state is inside the native M4 MPU's RW region, >=24040000.
   Reserve exactly 8 KiB below K16's heap ceiling; never change the MPU. */
#define DSP_ADDR 0x24040000u
#define DSP_BYTES 0x1440u
#define MAIL_ADDR 0x24041440u
#define META_ADDR 0x240416c0u
#define UI_ADDR 0x24041a00u
#define FX_METER_REQUEST_OFFSET 0x2b0u
#define FX_METER_PUB_OFFSET 0x2b4u
#define FX_METER_CACHE_LINE (META_ADDR+0x2a0u)
#define MODEL ((void*)0x30024b00u)
enum {PARAMS=18,TRACKS=8};
#define FX_METER_TRACKS TRACKS
#define FX_METER_TAG(serial,track) ((((serial)&0x0fffffffu)<<4)|((track)&0x0fu))
typedef struct {u32 magic,serial,handles[8];int values[8][18];u32 meter_track;} FxMail;
typedef char MailFits[(sizeof(FxMail)<=0x280)?1:-1];
typedef char MailMeterTrackOffset[(__builtin_offsetof(FxMail,meter_track)==0x268)?1:-1];
typedef struct {u32 serial,request_tag;float reduction_db;} FxMeterPub;
typedef char MeterPubFits[(sizeof(FxMeterPub)==12)?1:-1];
#define MAIL ((volatile FxMail*)MAIL_ADDR)
#define FX_METER_PUB ((volatile FxMeterPub*)(META_ADDR+FX_METER_PUB_OFFSET))
#if BENTO_FW>=168
/* Run 17 (13 Nov, saturator FINAL): Saturator On/Off (16) | Mode (19: Soft/Hard) | Drive (17: 0..24 dB, the
   former Ceiling slot as -Ceiling: an old ceiling c dB loads as Drive -c, the identical sound) | Level (20: -12..+12 dB).
   Mode and Level travel packed in value 16 (On | Mode<<1 | Level<<8, track_fx.h TF_CLIP_*): the mailbox and the M7
   metadata keep their layout. exp16 (the chord progression editor comes back): no key below the native bound 1F2 is free (key scan 21 Nov; the
   getters refuse keys >= 1F2), so Mode/Level/Auto SHARE 128/129/12A with the editor: the two pages are never shown together,
   each writes its descriptors when it opens and may replace the other's (a title of ours), never a native one. */
#define FX_NKEYS 22 /* run 21: + Auto (saturator automatic gain, key 12A, packed bit 2 = Auto Off) */
#define FX_LEVEL_LO (-12)
#define FX_LEVEL_HI 12
#define FX_CLIP_ON(v) ((u32)(v)&1u)
static const u16 fx_keys[FX_NKEYS]={NKEY(0x1b1),NKEY(0x1b2),NKEY(0x1b3),NKEY(0x1b4),NKEY(0x1b5),NKEY(0x1b6),NKEY(0x1b7),NKEY(0x1b9),NKEY(0x1bc),NKEY(0x1bf),NKEY(0x1c0),NKEY(0x1c1),NKEY(0x1c2),NKEY(0x1c3),NKEY(0x1c4),NKEY(0x1c5),NKEY(0x1c6),NKEY(0x1ca),NKEY(0x1d0),0x128,0x129,0x12a}; /* exp16: shared with the chord progression editor (see below) */
#define FX_FINE(i) ((i)==5?100:((i)==2||(i)==4||(i)==7)?10:1)
static const int fx_lo[FX_NKEYS]={0,20,-120,20,-120,100,20,-120,0,-60,1,1,10,0,0,0,0,0,1,0,FX_LEVEL_LO,0};
static const int fx_hi[FX_NKEYS]={1,20000,120,20000,120,600,20000,120,1,0,20,100,2000,1,12,100,1,24,8,1,FX_LEVEL_HI,1};
static const int fx_default[18]={0,120,0,1000,0,100,6000,0,0,-18,3,10,120,1,0,100,4,1}; /* exp43: a new track's Saturator starts with Auto Off (bit 2 of the packed word 16); saved projects keep theirs */
#else
#define FX_NKEYS 19
#define FX_CLIP_ON(v) (v)
static const u16 fx_keys[19]={NKEY(0x1b1),NKEY(0x1b2),NKEY(0x1b3),NKEY(0x1b4),NKEY(0x1b5),NKEY(0x1b6),NKEY(0x1b7),NKEY(0x1b9),NKEY(0x1bc),NKEY(0x1bf),NKEY(0x1c0),NKEY(0x1c1),NKEY(0x1c2),NKEY(0x1c3),NKEY(0x1c4),NKEY(0x1c5),NKEY(0x1c6),NKEY(0x1ca),NKEY(0x1d0)};
/* exp6 (finer EQ steps): EQ gains (2 Low, 4 Mid, 7 High) in tenths of a dB, Mid Q (5) in hundredths;
   saved as bento_fx_version 2 (version 1 projects are scaled on load, fx_load). Encoder: 0.5 dB / 0.05 Q per
   native whole-number step (perf_ui encoder_fx_delta); shown with decimals (fx_value_text). */
#define FX_FINE(i) ((i)==5?100:((i)==2||(i)==4||(i)==7)?10:1)
static const int fx_lo[19]={0,20,-120,20,-120,100,20,-120,0,-60,1,1,10,0,0,0,0,-12,1};
static const int fx_hi[19]={1,20000,120,20000,120,600,20000,120,1,0,20,100,2000,1,12,100,1,0,8};
static const int fx_default[18]={0,120,0,1000,0,100,6000,0,0,-18,3,10,120,1,0,100,0,-1};
#endif
static inline int key_index(u32 key){for(int i=0;i<FX_NKEYS;i++)if(fx_keys[i]==key)return i;return -1;}

#if BENTO_FW>=171
/* Playground 1.1 (1.7.1 port, owner 7 Dec 2026, Bento_Ladder_TrackFX_Design_2026-12-07.md): Track FX Ladder in front of
   the EQ (Ladder -> EQ -> Compressor -> Saturator), our own effect (eu4_work/track_fx/ladder.c), per track, saved in the
   project. Its own RAM next to the m7core loader RAM (M7CORE.md section 4; 2404A400..2404A6FF had no user, no stock
   literal points into 2404A000..2404A8A0 - m7core171.py checks it), NOT cleared at boot (magic + serial):
     2404A400 LdMail  M4 writes (seqlock serial: odd while writing), M7 invalidates + reads (Ladder values per track
                      index, the track handles are FxMail's of the same publish)
     2404A500 LdUi    M4 only: the Ladder values parallel to Ui.live / Ui.pending (fx_ui.c)
   Encoder keys: the 1.7.1 plugin parameter keys Param 25..32 (0x20C..0x213, raw 1.7.1 numbers). The plugin pages that
   used them are cut (PLUGIN_CUT.md); the keys stay registered (projects keep plugp24..31) and our view swallows their
   cell events like the other Track FX keys, so no plugin value of a project is touched. With --keep-plugins a plugin
   may own the descriptor: then the Ladder bank stays empty (ld_registry refuses), Track FX itself still opens. */
#define TF_LADDER 1
#define LD_MAIL_ADDR 0x2404a400u
#define LD_UI_ADDR 0x2404a500u
#define LD_MAIL_MAGIC 0x3244414cu /* "LAD2" (exp3y: tenths) */
#define LD_N 8
typedef struct {u32 magic,serial;short v[8][LD_N];} LdMail;
typedef char LdMailFits[(sizeof(LdMail)<=0x100)?1:-1];
#define LDMAIL ((volatile LdMail*)LD_MAIL_ADDR)
#define LD_KEY0 0x20cu /* keys LD_KEY0 + 0..7 (flash room: computed, no table) */
#define ld_key(i) ((u16)(LD_KEY0+(u32)(i)))
#define ld_index(key) ((u32)(key)-LD_KEY0<(u32)LD_N?(int)((u32)(key)-LD_KEY0):-1)
/* exp3y (10 Dec): Reso, Drive, Env, Key Trk (LD_FINE) in tenths of a %; saved as _42.._46 next to the whole-% _32.._36 */
#define LD_FINE(i) ((0x5cu>>(u32)(i))&1u)
static const short ld_lo_ui[LD_N]={0,20,0,0,-1000,5,0,100}; /* exp3l maintainer: no Mix parameter - Mix fixed at 100 % (old projects clamp to it) */
static const short ld_hi_ui[LD_N]={1,20000,1000,1000,1000,5000,1000,100};
static const short ld_default[LD_N]={0,1200,300,0,0,250,0,100}; /* = ladder.h LD_DEF_INIT; exp3l maintainer: Drive 0 % */
#define FX_SNAP (18+LD_N) /* fx_screen_snapshot: values 0..17 Track FX, 18..25 Ladder */
#define FX_LD_MID 333      /* middle of the shared Ladder+EQ picture (x 56..610): tap boundary, "EQ" title */
#define FX_BANKS 4u       /* 0 Ladder, 1 EQ, 2 Compressor, 3 Saturator (Left/Right order) */
#else
#define FX_SNAP 18
#define FX_BANKS 3u
#endif

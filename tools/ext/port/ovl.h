/* exp39: code overlays (ovl.c). GPL-3.0-or-later. */
#pragma once
#include "ext_api.h"
#ifdef TESTMODUS   /* p171 Testmodus: 12 = the test recorder's UI-thread code (tools/port171/testmodus/rec.c) */
enum {OVL_FX=1,OVL_STP=2,OVL_DRM=3,OVL_EUC=4,OVL_CHD=5,OVL_ARR=6,OVL_ARP=7,OVL_MSD=8,OVL_MST=9,OVL_TFX=10,OVL_DSY=11,OVL_TST=12,OVL_NAV=13,OVL_N=14};
#else
enum {OVL_FX=1,OVL_STP=2,OVL_DRM=3,OVL_EUC=4,OVL_CHD=5,OVL_ARR=6,OVL_ARP=7,OVL_MSD=8,OVL_MST=9,OVL_TFX=10,OVL_DSY=11,OVL_NAV=13,OVL_N=14};   /* exp3m: 13 = nav2 (the 2:8 level, nav2.c), out of OVL_TFX */
#endif   /* exp54: 10 = the Track FX page (trackfx.c), 11 = the drum synth edit page (drumsyn.c), out of the firmware image */   /* exp52: 9 = melodic Steps (msteps.c), out of OVL_EUC (room for the Seq view note row) */   /* exp51: 8 = the Multisample dashboard graphs (msdash.c) */   /* exp48: 6 / 7 = the Song page Arrange view (logic / drawing) */   /* exp44: 5 = the Chord view look */   /* FX pictures, Stepper view, Drummer view drawing, exp43 melodic Euclid rows */
int ovl_have(u32 id);   /* its image is in SDRAM (loaded from the card and checked) */
int ovl_use(u32 id);    /* make it the slot's code (memcpy from SDRAM when another one is there); 0 = not available */

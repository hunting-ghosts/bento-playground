/* Playground 1.1 (1.7.1 port) Track FX Ladder: a 4-pole (24 dB/oct) Moog-style low-pass per track, in front of the
 * Track FX EQ (signal path Ladder -> EQ -> Compressor -> Saturator). Our own effect, no 1010 plugin.
 * Design (7 Dec 2026, Bento_Ladder_TrackFX_Design_2026-12-07.md): On, Cutoff Hz, Reso %, Drive %, Env %
 * (bipolar), Decay ms, Key Trk %, Mix %; the envelope is started by every note-on of the track.
 * DSP: zero-delay-feedback (TPT) ladder, one soft clipper on the stage-1 input (drive + feedback), control rate every
 * LD_SUB samples with per-sample interpolation of the stage gain (no zipper), the knob cutoff smoothed in octaves.
 * Caller-owned state, no allocation, no firmware addresses (native test: tools/port171/ladder/). GPL-3.0-or-later. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { LD_PARAMS=8, LD_SUB=16 };
/* value index = encoder position on the Ladder bank (fx_shared.h LD_* keys) */
enum { LD_ON=0, LD_CUTOFF=1, LD_RESO=2, LD_DRIVE=3, LD_ENV=4, LD_DECAY=5, LD_KEY=6, LD_MIX=7 };
/* exp3y (10 Dec): Reso, Drive, Env, Key Trk in tenths of a % (like the native % cells; was whole %) */
#define LD_LO_INIT {0,20,0,0,-1000,5,0,0}
#define LD_HI_INIT {1,20000,1000,1000,1000,5000,1000,100}
#define LD_DEF_INIT {0,1200,300,0,0,250,0,100} /* exp3l maintainer: Drive 0 %; Mix has no encoder (always 100 %) */
typedef struct {
    float s[2][4];          /* TPT stage states, left / right */
    float knob;             /* smoothed knob cutoff, log2(Hz) */
    float G;                /* stage gain g/(1+g) at the end of the last sub-block */
    float k;                /* smoothed feedback 0..3.9 */
    float env;              /* envelope 0..1 */
    float key;              /* (note - 60) / 12 of the last note-on */
    float mix;              /* smoothed wet share 0..1 (0 = bypass reached) */
    float drive;            /* smoothed input gain */
    float peak;             /* output peak of the last block (quiet gate) */
    int16_t v[LD_PARAMS];   /* accepted settings */
    uint32_t phase;         /* sub-block position 0..LD_SUB-1 */
    uint32_t trig;          /* note-ons since the last block (written by ld_note, same core) */
    uint32_t awake;         /* 1 after the first processed block since reset */
} LdTrack;
void ld_reset(LdTrack *t);
/* settings: v[LD_PARAMS] in UI units (clamped here). Returns 1 when accepted. */
int ld_configure(LdTrack *t, const int *v);
/* a note-on of the track (pitch 0..127): restarts the envelope, sets the key-tracking note. */
void ld_note(LdTrack *t, unsigned pitch);
/* in-place planar stereo (right may be NULL), n <= 4096. Returns 1 when the ladder worked on the block, 0 for an
 * exact bypass (Ladder off and its fade-out finished). rate: sample rate in Hz. */
int ld_process(LdTrack *t, float *left, float *right, size_t n, float rate);
/* 1 when nothing is left to fade or ring out (silence gate) */
int ld_quiet(const LdTrack *t);
/* magnitude response of the CURRENT knob settings (no envelope) in dB at f Hz - same formula as the UI picture */
float ld_response_db(const int *v, float f);
#ifdef __cplusplus
}
#endif

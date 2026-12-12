// # compressor
//
// Author: shensley, AvAars
//

#include <cmath>
#include <stdlib.h>
#include <stdint.h>
#include "compressor.h"
/* cpu1 (9 Dec, crackles): the math runtime's own fabsf / fmaxf (arm_support/math_runtime.cpp) inlined here - the
   same expressions, so the same bits; with -fno-builtin they were an out-of-line call per sample and channel. */
static inline float tf_fabsf(float x){return x<0?-x:x;}
static inline float tf_fmaxf(float a,float b){return a>b?a:b;}
#define fabsf tf_fabsf
#define fmaxf tf_fmaxf

using namespace daisysp;

#ifndef max
#define max(a, b) ((a < b) ? b : a)
#endif

#ifndef min
#define min(a, b) ((a < b) ? a : b)
#endif

void Compressor::Init(float sample_rate)
{
    // BENTO T1: initialize fields read by the upstream setter sequence.
    makeup_auto_=false; atk_slo2_=0.0f; gain_=1.0f;
    sample_rate_      = min(192000, max(1, sample_rate));
    sample_rate_inv_  = 1.0f / (float)sample_rate_;
    sample_rate_inv2_ = 2.0f / (float)sample_rate_;

    // Initializing the params in this order to avoid dividing by zero

    SetRatio(2.0f);
    SetAttack(0.1f);
    SetRelease(0.1f);
    SetThreshold(-12.0f);
    AutoMakeup(true);

    ResetState();
}

float Compressor::Process(float in)
{
    float inAbs   = fabsf(in);
    float cur_slo = ((slope_rec_ > inAbs) ? rel_slo_ : atk_slo_);
    slope_rec_    = ((slope_rec_ * cur_slo) + ((1.0f - cur_slo) * inAbs));
    gain_rec_     = ((atk_slo2_ * gain_rec_)
                 + (ratio_mul_
                    * fmax(((20.f * fastlog10f(slope_rec_)) - thresh_), 0.f)));
    // BENTO perf1: 10^0 is exactly 1; skip the exponential while there is no gain change (bit-identical).
    float db      = gain_rec_ + makeup_gain_;
    gain_         = db == 0.f ? 1.f : pow10f(0.05f * db);

    return gain_ * in;
}

void Compressor::ProcessBlock(float *in, float *out, float *key, size_t size)
{
    for(size_t i = 0; i < size; i++)
    {
        Process(key[i]);
        out[i] = Apply(in[i]);
    }
}

// Multi-channel block processing
void Compressor::ProcessBlock(float **in,
                              float **out,
                              float * key,
                              size_t  channels,
                              size_t  size)
{
    for(size_t i = 0; i < size; i++)
    {
        Process(key[i]);
        for(size_t c = 0; c < channels; c++)
        {
            out[c][i] = Apply(in[c][i]);
        }
    }
}

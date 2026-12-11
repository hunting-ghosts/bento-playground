#include "synthbassdrum.h"
#include <math.h>
#include <stdlib.h>

using namespace daisysp;

void SyntheticBassDrumClick::Init(float sample_rate)
{
    lp_ = 0.0f;
    hp_ = 0.0f;
    filter_.Init(sample_rate);
    filter_.SetFreq(5000.0f);
    filter_.SetRes(1.f); //2.f
}

float SyntheticBassDrumClick::Process(float in)
{
    //SLOPE(lp_, in, 0.5f, 0.1f);
    float error = in - lp_;
    lp_ += (error > 0 ? .5f : .1f) * error;

    fonepole(hp_, lp_, 0.04f);
    return filter_.ProcessLow(lp_ - hp_); /* Bento CH12: lean, identical */
}

void SyntheticBassDrumAttackNoise::Init()
{
    lp_ = 0.0f;
    hp_ = 0.0f;
}

float SyntheticBassDrumAttackNoise::Process()
{
    float sample = rand() * kRandFrac;
    fonepole(lp_, sample, 0.05f);
    fonepole(hp_, lp_, 0.005f);
    return lp_ - hp_;
}

void SyntheticBassDrum::Init(float sample_rate)
{
    sample_rate_ = sample_rate;
    click_level_ = -1.0f;

    trig_ = false;

    phase_                = 0.0f;
    phase_noise_          = 0.0f;
    f0_                   = 0.0f;
    fm_                   = 0.0f;
    fm_lp_                = 0.0f;
    body_env_lp_          = 0.0f;
    body_env_             = 0.0f;
    body_env_pulse_width_ = 0;
    fm_pulse_width_       = 0;
    tone_lp_              = 0.0f;
    sustain_gain_         = 0.0f;

    SetFreq(100.f);
    SetSustain(false);
    SetAccent(.2f);
    SetTone(.6f);
    SetDecay(.7f);
    SetDirtiness(.3f);
    SetFmEnvelopeAmount(.6);
    SetFmEnvelopeDecay(.3);

    click_.Init(sample_rate);
    noise_.Init();
}

inline float SyntheticBassDrum::DistortedSine(float phase,
                                              float phase_noise,
                                              float dirtiness)
{
    phase += phase_noise * dirtiness;

    //MAKE_INTEGRAL_FRACTIONAL(phase);
    int32_t phase_integral   = static_cast<int32_t>(phase);
    float   phase_fractional = phase - static_cast<float>(phase_integral);

    phase            = phase_fractional;
    float triangle   = (phase < 0.5f ? phase : 1.0f - phase) * 4.0f - 1.0f;
    float sine       = 2.0f * triangle / (1.0f + fabsf(triangle));
    /* Bento (18 Nov: cheaper, "shouldn't change too much"): sin(2pi(phase + .75)) by the refined parabola
       (max error about 0.001) instead of the sinf call, which also forced every live float to the stack. */
    float x = 2.0f * phase + 0.5f;
    if(x >= 1.0f)
        x -= 2.0f;
    float y = 4.0f * x * (1.0f - fabsf(x));
    float clean_sine = -(0.225f * (y * fabsf(y) - y) + y);
    return sine + (1.0f - dirtiness) * (clean_sine - sine);
}

inline float SyntheticBassDrum::TransistorVCA(float s, float gain)
{
    s = (s - 0.6f) * gain;
    return 3.0f * s / (2.0f + fabsf(s)) + gain * 0.3f;
}

/* Bento port: hoist coefficients out of the per-sample callback. */
void SyntheticBassDrum::UpdateCoefficients()
{
    cached_dirt_ = dirtiness_ * fmax(1.0f - 8.0f * new_f0_, 0.0f);
    cached_fm_decay_ = 1.0f - 1.0f / (0.008f * (1.0f + fm_envelope_decay_ * 4.0f) * sample_rate_);
    cached_body_decay_ = 1.0f - 1.0f / (0.02f * sample_rate_) * powf(2.f, (-decay_ * 60.0f) * kOneTwelfth);
    cached_transient_decay_ = 1.0f - 1.0f / (0.005f * sample_rate_);
    cached_tone_f_ = fmin(4.0f * new_f0_ * powf(2.f, (tone_ * 108.0f) * kOneTwelfth), 1.0f);
}
float SyntheticBassDrum::Process(bool trigger)
{
    float dirtiness=cached_dirt_;
    const float fm_decay=cached_fm_decay_, body_env_decay=cached_body_decay_;
    const float transient_env_decay=cached_transient_decay_,tone_f=cached_tone_f_;
    const float transient_level=click_level_ < 0 ? tone_ : click_level_;

    if(trigger || trig_)
    {
        trig_     = false;
        fm_       = 1.0f;
        body_env_ = transient_env_ = 0.3f + 0.7f * accent_;
        body_env_pulse_width_      = sample_rate_ * 0.001f;
        fm_pulse_width_            = sample_rate_ * 0.0013f;
    }

    sustain_gain_ = accent_ * decay_;

    fonepole(phase_noise_, rand() * kRandFrac - 0.5f, 0.002f);

    float mix = 0.0f;

    if(sustain_)
    {
        f0_ = new_f0_;
        phase_ += f0_;
        if(phase_ >= 1.0f)
        {
            phase_ -= 1.0f;
        }
        float body = DistortedSine(phase_, phase_noise_, dirtiness);
        mix -= TransistorVCA(body, sustain_gain_);
    }
    else
    {
        if(fm_pulse_width_)
        {
            --fm_pulse_width_;
            phase_ = 0.25f;
        }
        else
        {
            fm_ *= fm_decay;
            float fm = 1.0f + fm_envelope_amount_ * 3.5f * fm_lp_;
            f0_      = new_f0_;
            phase_ += fmin(f0_ * fm, 0.5f);
            if(phase_ >= 1.0f)
            {
                phase_ -= 1.0f;
            }
        }

        if(body_env_pulse_width_)
        {
            --body_env_pulse_width_;
        }
        else
        {
            body_env_ *= body_env_decay;
            transient_env_ *= transient_env_decay;
        }

        const float envelope_lp_f = 0.1f;
        fonepole(body_env_lp_, body_env_, envelope_lp_f);
        fonepole(transient_env_lp_, transient_env_, envelope_lp_f);
        fonepole(fm_lp_, fm_, envelope_lp_f);

        float body      = DistortedSine(phase_, phase_noise_, dirtiness);
        float transient = click_.Process(body_env_pulse_width_ ? 0.0f : 1.0f)
                          + noise_.Process();

        mix -= TransistorVCA(body, body_env_lp_);
        mix -= transient * transient_env_lp_ * transient_level;
    }

    fonepole(tone_lp_, mix, tone_f);
    return tone_lp_;
}

void SyntheticBassDrum::Trig()
{
    trig_ = true;
}

void SyntheticBassDrum::SetSustain(bool sustain)
{
    sustain_ = sustain;
}

void SyntheticBassDrum::SetAccent(float accent)
{
    accent_ = fclamp(accent, 0.f, 1.f);
}

void SyntheticBassDrum::SetFreq(float freq)
{
    freq /= sample_rate_;
    new_f0_ = fclamp(freq, 0.f, 1.f);
}

void SyntheticBassDrum::SetTone(float tone)
{
    tone_ = fclamp(tone, 0.f, 1.f);
}

void SyntheticBassDrum::SetDecay(float decay)
{
    decay  = fclamp(decay, 0.f, 1.f);
    decay_ = decay * decay;
}

void SyntheticBassDrum::SetDirtiness(float dirtiness)
{
    dirtiness_ = fclamp(dirtiness, 0.f, 1.f);
}

void SyntheticBassDrum::SetFmEnvelopeAmount(float fm_envelope_amount)
{
    fm_envelope_amount_ = fclamp(fm_envelope_amount, 0.f, 1.f);
}

void SyntheticBassDrum::SetFmEnvelopeDecay(float fm_envelope_decay)
{
    fm_envelope_decay  = fclamp(fm_envelope_decay, 0.f, 1.f);
    fm_envelope_decay_ = fm_envelope_decay * fm_envelope_decay;
}
/* Bento (18 Nov 2026: "make what we have cheaper"): Process() for a whole block. The per-sample call kept
   every state member in memory (about 60 loads and 25 stores per sample); here the state lives in locals and is
   written back once. Statements and their order are those of Process() with trigger == false, so the output is
   the same; rng is the Kick's noise state (kick.cpp rand()). With punch_env the FM amount follows the Kick's
   Punch dive per sample as kick.cpp did it: amount = (set amount) + punch * env, env *= .99653. */
void SyntheticBassDrum::ProcessBlock(float *__restrict out, unsigned n, unsigned &rng, float *punch_env, float punch)
{
    const float dirtiness = cached_dirt_, fm_decay = cached_fm_decay_, body_env_decay = cached_body_decay_;
    const float transient_env_decay = cached_transient_decay_, tone_f = cached_tone_f_;
    const float transient_level = click_level_ < 0 ? tone_ : click_level_;
    const float sweep = fm_envelope_amount_, f0 = new_f0_;
    float amount = sweep, pe = punch_env ? *punch_env : 0.0f;
    float phase = phase_, phase_noise = phase_noise_, fm = fm_, fm_lp = fm_lp_;
    float body_env = body_env_, body_env_lp = body_env_lp_, transient_env = transient_env_;
    float transient_env_lp = transient_env_lp_, tone_lp = tone_lp_;
    int body_pw = body_env_pulse_width_, fm_pw = fm_pulse_width_;
    float c_lp = click_.lp_, c_hp = click_.hp_, s_low = click_.filter_.low_, s_band = click_.filter_.band_;
    const float s_freq = click_.filter_.freq_, s_damp = click_.filter_.damp_, s_drive = click_.filter_.drive_;
    float n_lp = noise_.lp_, n_hp = noise_.hp_;
    unsigned r = rng;
    sustain_gain_ = accent_ * decay_;
    f0_ = f0;
    if(trig_ && n) /* Process() took a pending Trig() on its first sample */
    {
        trig_    = false;
        fm       = 1.0f;
        body_env = transient_env = 0.3f + 0.7f * accent_;
        body_pw                  = sample_rate_ * 0.001f;
        fm_pw                    = sample_rate_ * 0.0013f;
    }
    for(unsigned i = 0; i < n; i++)
    {
        amount = sweep + punch * pe; /* exact sweep without Punch (punch = pe = 0) */
        pe *= .99653f;
        const float fm_amount = amount * 3.5f;
        r ^= r << 13; r ^= r >> 17; r ^= r << 5;
        fonepole(phase_noise, (int)(r & 0x7fffffffu) * kRandFrac - 0.5f, 0.002f);
        float mix = 0.0f;
        /* the sustain mode is never used by the Bento (SetSustain is not called): not rendered here */
        {
            if(fm_pw)
            {
                --fm_pw;
                phase = 0.25f;
            }
            else
            {
                fm *= fm_decay;
                phase += fmin(f0 * (1.0f + fm_amount * fm_lp), 0.5f);
                if(phase >= 1.0f)
                    phase -= 1.0f;
            }
            if(body_pw)
                --body_pw;
            else
            {
                body_env *= body_env_decay;
                transient_env *= transient_env_decay;
            }
            fonepole(body_env_lp, body_env, 0.1f);
            fonepole(transient_env_lp, transient_env, 0.1f);
            fonepole(fm_lp, fm, 0.1f);
            float body = DistortedSine(phase, phase_noise, dirtiness);
            mix -= TransistorVCA(body, body_env_lp);
            /* click (SyntheticBassDrumClick::Process + Svf::ProcessLow) */
            float in = body_pw ? 0.0f : 1.0f, error = in - c_lp;
            c_lp += (error > 0 ? .5f : .1f) * error;
            fonepole(c_hp, c_lp, 0.04f);
            float x = c_lp - c_hp, notch = x - s_damp * s_band;
            s_low = s_low + s_freq * s_band;
            float high = notch - s_low;
            s_band = s_freq * high + s_band - s_drive * s_band * s_band * s_band;
            float click = 0.5f * s_low;
            notch = x - s_damp * s_band;
            s_low = s_low + s_freq * s_band;
            high = notch - s_low;
            s_band = s_freq * high + s_band - s_drive * s_band * s_band * s_band;
            click += 0.5f * s_low;
            /* attack noise (SyntheticBassDrumAttackNoise::Process) */
            r ^= r << 13; r ^= r >> 17; r ^= r << 5;
            fonepole(n_lp, (int)(r & 0x7fffffffu) * kRandFrac, 0.05f);
            fonepole(n_hp, n_lp, 0.005f);
            float transient = click + (n_lp - n_hp);
            mix -= transient * transient_env_lp * transient_level;
        }
        fonepole(tone_lp, mix, tone_f);
        out[i] = tone_lp;
    }
    phase_ = phase; phase_noise_ = phase_noise; fm_ = fm; fm_lp_ = fm_lp;
    body_env_ = body_env; body_env_lp_ = body_env_lp; transient_env_ = transient_env;
    transient_env_lp_ = transient_env_lp; tone_lp_ = tone_lp;
    body_env_pulse_width_ = body_pw; fm_pulse_width_ = fm_pw;
    click_.lp_ = c_lp; click_.hp_ = c_hp; click_.filter_.low_ = s_low; click_.filter_.band_ = s_band;
    noise_.lp_ = n_lp; noise_.hp_ = n_hp;
    fm_envelope_amount_ = amount;
    if(punch_env)
        *punch_env = pe;
    rng = r;
}

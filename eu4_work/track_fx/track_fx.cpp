#include "track_fx.h"
#include "vendor/DaisySP-LGPL/Source/Dynamics/compressor.h"
#include "vendor/DaisySP-LGPL/Source/Filters/biquad.h"
#include <math.h>
#include <new>
/* cpu1 (9 Dec, crackles): the math runtime's own fabsf / fmaxf (arm_support/math_runtime.cpp) inlined here - the
   same expressions, so the same bits; with -fno-builtin they were an out-of-line call per sample and channel. */
static inline float tf_fabsf(float x){return x<0?-x:x;}
static inline float tf_fmaxf(float a,float b){return a>b?a:b;}
#define fabsf tf_fabsf
#define fmaxf tf_fmaxf

namespace {
constexpr uint32_t MAGIC=0x31584654u;
constexpr unsigned FIELDS=14, RECORD_BYTES=16+TF_TRACKS*(16+FIELDS*4)+4;
constexpr float PI=3.14159265358979323846f;
struct Coeff {float b0,b1,b2,a1,a2;};
struct Track {
    TfSettings settings;
    daisysp::Biquad eq[2][3];
    daisysp::Compressor comp;
    Coeff now[3],target[3];
    float eq_wet,comp_wet,makeup,makeup_target;
    float clip_wet,ceiling,ceiling_target;
#ifdef TF_SATURATOR
    float level;uint8_t phase;bool asleep; /* run 17: the smoothed saturator Level; phase is only used &31 (no RAM growth) */
#else
    unsigned phase;bool asleep;
#endif
    TfMeters meters;
};
struct Bank {uint32_t magic;float rate,smooth,coeff_smooth;Track tracks[TF_TRACKS];};
static_assert(sizeof(TfSettings)==16+FIELDS*4,"Settings layout changed");
static_assert(sizeof(float)==4,"Requires IEEE binary32");
#ifdef TF_SATURATOR
#define CLIP_ON(s) TF_CLIP_ON((s).clip_enabled)
#else
#define CLIP_ON(s) ((s).clip_enabled)
#endif
bool finite(float x){return x==x && x<=3.402823466e38f && x>=-3.402823466e38f;}
bool range(float x,float a,float b){return finite(x)&&x>=a&&x<=b;}
bool valid(const TfSettings &s,float rate){
#ifdef TF_SATURATOR
    return s.eq_enabled<=1&&s.comp_enabled<=1&&!(s.clip_enabled&~0xff07u)&&TF_CLIP_LEVEL_DB(s.clip_enabled)>=-12&&TF_CLIP_LEVEL_DB(s.clip_enabled)<=12&&s.auto_makeup<=1 &&
#else
    return s.eq_enabled<=1&&s.comp_enabled<=1&&s.clip_enabled<=1&&s.auto_makeup<=1 &&
#endif
      range(s.low_hz,20,rate*.45f)&&range(s.low_db,-12,12)&&
      range(s.mid_hz,20,rate*.45f)&&range(s.mid_db,-12,12)&&range(s.mid_q,.3f,6)&&
      range(s.high_hz,20,rate*.45f)&&range(s.high_db,-12,12)&&
      range(s.threshold_db,-60,0)&&range(s.ratio,1,20)&&
      range(s.attack_ms,.1f,100)&&range(s.release_ms,10,2000)&&
#ifdef TF_SATURATOR
      range(s.makeup_db,0,12)&&range(s.comp_mix,0,1)&&range(s.clip_ceiling_db,-24,0);
#else
      range(s.makeup_db,0,12)&&range(s.comp_mix,0,1)&&range(s.clip_ceiling_db,-12,0);
#endif
}
Bank *bank(void *p){return p&&!(uintptr_t(p)%alignof(Bank))&&((Bank*)p)->magic==MAGIC?(Bank*)p:nullptr;}
const Bank *bank(const void *p){return bank(const_cast<void*>(p));}
Coeff coefficients(float rate,unsigned kind,float hz,float db,float q){
    // RBJ audio EQ cookbook, low/high shelves S=1 and a peaking middle band.
    // DaisySP Biquad supplies the recursive sample processing, independently L/R.
    if(db==0)return {1,0,0,0,0};
    float a=powf(10,db*.025f),w=2*PI*hz/rate,c=cosf(w),sn=sinf(w);
    float alpha=sn/(2*q),b0,b1,b2,a0,a1,a2;
    if(kind==1){b0=1+alpha*a;b1=-2*c;b2=1-alpha*a;a0=1+alpha/a;a1=-2*c;a2=1-alpha/a;}
    else {
      float beta=sn*sqrtf(2*a);
      if(kind==0){b0=a*((a+1)-(a-1)*c+beta);b1=2*a*((a-1)-(a+1)*c);b2=a*((a+1)-(a-1)*c-beta);a0=(a+1)+(a-1)*c+beta;a1=-2*((a-1)+(a+1)*c);a2=(a+1)+(a-1)*c-beta;}
      else {b0=a*((a+1)+(a-1)*c+beta);b1=-2*a*((a-1)+(a+1)*c);b2=a*((a+1)+(a-1)*c-beta);a0=(a+1)-(a-1)*c+beta;a1=2*((a-1)-(a+1)*c);a2=(a+1)-(a-1)*c-beta;}
    }
    return {b0/a0,b1/a0,b2/a0,a1/a0,a2/a0};
}
void set_coeff(Track &t,unsigned band){
    const Coeff &x=t.now[band];
    for(unsigned ch=0;ch<2;ch++)t.eq[ch][band].SetCoefficients(x.b0,x.b1,x.b2,x.a1,x.a2);
}
void reset(Track &t,float rate){
    for(unsigned band=0;band<3;band++){
      for(unsigned ch=0;ch<2;ch++)t.eq[ch][band].Init(rate);
      t.now[band]=t.target[band];set_coeff(t,band);
    }
    t.comp.Init(rate);t.comp.AutoMakeup(false);
    t.comp.SetAttack(t.settings.attack_ms*.001f);t.comp.SetRelease(t.settings.release_ms*.001f);
    t.comp.SetRatio(t.settings.ratio);t.comp.SetThreshold(t.settings.threshold_db);
    // Total manual/automatic makeup is separately smoothed after compression.
    t.comp.SetMakeup(0);t.comp.ResetState();t.phase=0;
}
void configure(Track &t,float rate,const TfSettings &s){
    t.settings=s;
    t.target[0]=coefficients(rate,0,s.low_hz,s.low_db,1);
    t.target[1]=coefficients(rate,1,s.mid_hz,s.mid_db,s.mid_q);
    t.target[2]=coefficients(rate,2,s.high_hz,s.high_db,1);
    t.ceiling_target=powf(10,s.clip_ceiling_db*.05f);
    // Use DaisySP's own threshold/ratio compensation, then apply it in the
    // separately smoothed output gain. Keep GR metering independent of makeup.
    t.comp.AutoMakeup(s.auto_makeup!=0);
    t.comp.SetAttack(s.attack_ms*.001f);t.comp.SetRelease(s.release_ms*.001f);
    t.comp.SetRatio(s.ratio);t.comp.SetThreshold(s.threshold_db);
    float auto_db=s.auto_makeup?t.comp.GetMakeup():0;
    t.makeup_target=powf(10,(s.makeup_db+auto_db)*.05f);t.comp.SetMakeup(0);
}
float mix(float a,float b,float wet){return wet==0?a:wet==1?b:a+(b-a)*wet;}
float soft_clip(float x,float ceiling){
    float y=daisysp::SoftClip(x/ceiling);
    // Roundoff near the flat knee may exceed unity by one binary32 ULP.
    if(y>1)y=1;else if(y<-1)y=-1;
    return y*ceiling;
}
#ifdef TF_SATURATOR
/* Hard: a clean clamp at the clip level (the same Drive and compensation as Soft). */
float hard_clip(float x,float ceiling){
    float y=x/ceiling;
    if(y>1)y=1;else if(y<-1)y=-1;
    return y*ceiling;
}
/* cpu2 (9 Dec 2026: "ja" to ~1 ULP): the same curves with the ceiling division as a multiply by its reciprocal
   (inv = 1/ceiling once per block, per sample only while the ceiling glides). Not bit-identical to soft_clip/hard_clip
   (x*inv vs x/ceiling differs by <= 1 ULP before the curve); the SoftLimit division itself is kept. Only in the m7core
   module (TF_RECIP, modules.py); the image's own copy keeps the divisions (its audio text has no room). */
#ifdef TF_RECIP
static inline float soft_clip_r(float x,float ceiling,float inv){
    float y=daisysp::SoftClip(x*inv);
    if(y>1)y=1;else if(y<-1)y=-1;
    return y*ceiling;
}
static inline float hard_clip_r(float x,float ceiling,float inv){
    float y=x*inv;
    if(y>1)y=1;else if(y<-1)y=-1;
    return y*ceiling;
}
#else
#define soft_clip_r(x,c,inv) soft_clip(x,c)
#define hard_clip_r(x,c,inv) hard_clip(x,c)
#endif
float level_gain(uint32_t clip){int db=TF_CLIP_LEVEL_DB(clip);return db?powf(10,float(db)*.05f):1.f;}
#endif
bool overlap(const float *l,const float *r,size_t n){
    uintptr_t a=(uintptr_t)l,b=(uintptr_t)r,len=n*sizeof(float);
    return r&&(a>b?a-b<len:b-a<len);
}
#ifndef TF_NO_RECORD
uint32_t crc(const unsigned char *p,size_t n){uint32_t v=~0u;while(n--){v^=*p++;for(unsigned j=0;j<8;j++)v=(v>>1)^(0xedb88320u&(0u-(v&1)));}return ~v;}
void put(unsigned char *p,uint32_t v){for(unsigned i=0;i<4;i++)p[i]=(unsigned char)(v>>(i*8));}
uint32_t get(const unsigned char *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
#endif
}
extern "C" __attribute__((used,retain)) size_t tf_bank_bytes(){return sizeof(Bank);}
extern "C" __attribute__((used,retain)) size_t tf_bank_alignment(){return alignof(Bank);}
#ifdef TF_LEAN /* exp36 (1.6.8 firmware): no out-of-line copy is called from outside; LTO inlines it (room for the M7 extension loader) */
extern "C" void tf_defaults(TfSettings *s){
#else
extern "C" __attribute__((used,retain)) void tf_defaults(TfSettings *s){
#endif
if(s)*s={0,0,0,1,120,0,1000,0,1,6000,0,-18,3,10,120,0,1,-1};}
extern "C" __attribute__((used,retain)) int tf_init(void *p,float rate){
    if(!p||uintptr_t(p)%alignof(Bank)||!range(rate,32000,96000))return 0;
    Bank &b=*new(p) Bank{};b.rate=rate;b.smooth=1-expf(-1/(rate*.02f));b.coeff_smooth=1-expf(-32/(rate*.02f));
    for(auto &t:b.tracks){TfSettings s;tf_defaults(&s);configure(t,rate,s);reset(t,rate);t.makeup=1;t.ceiling=t.ceiling_target;
#ifdef TF_SATURATOR
      t.level=1;
#endif
      t.asleep=true;}
    b.magic=MAGIC;return 1;
}
extern "C" __attribute__((used,retain)) int tf_configure(void *p,unsigned track,const TfSettings *s){Bank *b=bank(p);if(!b||track>=TF_TRACKS||!s||!valid(*s,b->rate))return 0;configure(b->tracks[track],b->rate,*s);return 1;}
#ifndef TF_NO_RECORD
extern "C" __attribute__((used,retain)) int tf_get_settings(const void *p,unsigned track,TfSettings *s){const Bank *b=bank(p);if(!b||track>=TF_TRACKS||!s)return 0;*s=b->tracks[track].settings;return 1;}
#endif
extern "C" __attribute__((used,retain)) int tf_reset_track(void *p,unsigned track){Bank *b=bank(p);if(!b||track>=TF_TRACKS)return 0;Track &t=b->tracks[track];reset(t,b->rate);t.eq_wet=t.comp_wet=t.clip_wet=0;t.makeup=1;t.ceiling=t.ceiling_target;
#ifdef TF_SATURATOR
    t.level=level_gain(t.settings.clip_enabled);
#endif
    t.asleep=true;t.meters={};return 1;}
extern "C" __attribute__((used,retain)) int tf_process(void *p,unsigned track,float *left,float *right,size_t n){
    Bank *b=bank(p);if(!b||track>=TF_TRACKS||!left||n>4096||uintptr_t(left)%alignof(float)||(right&&uintptr_t(right)%alignof(float))||overlap(left,right,n))return 0;
    if(!n)return 1;
    Track &t=b->tracks[track];TfSettings &s=t.settings;
    t.meters.input_peak=t.meters.output_peak=t.meters.reduction_db=0;
    bool active=s.eq_enabled||s.comp_enabled||CLIP_ON(s)||t.eq_wet>0||t.comp_wet>0||t.clip_wet>0;
    if(!active)return 1; /* perf1: an inactive strip is an exact bypass: no per-sample pass over the buffer */
#ifdef TF_SATURATOR
    const float level_target=level_gain(s.clip_enabled);const bool hard=TF_CLIP_HARD(s.clip_enabled);
    if(active&&t.asleep){reset(t,b->rate);t.ceiling=t.ceiling_target;t.level=level_target;t.asleep=false;}
    bool level_moving=t.level!=level_target;
#else
    if(active&&t.asleep){reset(t,b->rate);t.ceiling=t.ceiling_target;t.asleep=false;}
#endif
    float coeff_alpha=b->coeff_smooth;
    // EU4: settled controls and coefficients need no per-sample recalculation.
    bool eq_moving=t.eq_wet!=float(s.eq_enabled), comp_moving=t.comp_wet!=float(s.comp_enabled);
    bool clip_moving=t.clip_wet!=float(CLIP_ON(s)), ceiling_moving=t.ceiling!=t.ceiling_target;
    bool makeup_moving=t.makeup+(t.makeup_target-t.makeup)*b->smooth!=t.makeup;
    bool coeff_moving=false;
#if defined(TF_SATURATOR)&&defined(TF_RECIP)
    float inv_ceiling=1.f/t.ceiling;   /* cpu2 */
#endif
    for(unsigned j=0;j<3;j++){
      const Coeff &x=t.now[j],&y=t.target[j];
      if(x.b0+(y.b0-x.b0)*coeff_alpha!=x.b0 || x.b1+(y.b1-x.b1)*coeff_alpha!=x.b1 ||
         x.b2+(y.b2-x.b2)*coeff_alpha!=x.b2 || x.a1+(y.a1-x.a1)*coeff_alpha!=x.a1 ||
         x.a2+(y.a2-x.a2)*coeff_alpha!=x.a2)coeff_moving=true;
    }
    for(size_t i=0;i<n;i++){
      float l=left[i],r=right?right[i]:l;
      if(!finite(l)||!finite(r)){left[i]=0;if(right)right[i]=0;t.meters.faults++;reset(t,b->rate);eq_moving=comp_moving=clip_moving=ceiling_moving=makeup_moving=coeff_moving=true;continue;}
      float peak=fmaxf(fabsf(l),fabsf(r));t.meters.input_peak=fmaxf(t.meters.input_peak,peak);
      if(active){
        if(eq_moving){t.eq_wet+=(float(s.eq_enabled)-t.eq_wet)*b->smooth;
          if(fabsf(t.eq_wet-float(s.eq_enabled))<1e-4f){t.eq_wet=float(s.eq_enabled);eq_moving=false;}}
        if(comp_moving){t.comp_wet+=(float(s.comp_enabled)-t.comp_wet)*b->smooth;
          if(fabsf(t.comp_wet-float(s.comp_enabled))<1e-4f){t.comp_wet=float(s.comp_enabled);comp_moving=false;}}
        if(clip_moving){t.clip_wet+=(float(CLIP_ON(s))-t.clip_wet)*b->smooth;
          if(fabsf(t.clip_wet-float(CLIP_ON(s)))<1e-4f){t.clip_wet=float(CLIP_ON(s));clip_moving=false;}}
        if(ceiling_moving){t.ceiling+=(t.ceiling_target-t.ceiling)*b->smooth;
          if(fabsf(t.ceiling-t.ceiling_target)<1e-4f*t.ceiling_target){t.ceiling=t.ceiling_target;ceiling_moving=false;}
#if defined(TF_SATURATOR)&&defined(TF_RECIP)
          inv_ceiling=1.f/t.ceiling;   /* cpu2: only while the ceiling glides */
#endif
        }
#ifdef TF_SATURATOR
        if(level_moving){t.level+=(level_target-t.level)*b->smooth;
          if(fabsf(t.level-level_target)<1e-4f*level_target){t.level=level_target;level_moving=false;}}
#endif
        if(makeup_moving)t.makeup+=(t.makeup_target-t.makeup)*b->smooth;
        if((t.phase++&31u)==0 && coeff_moving)for(unsigned j=0;j<3;j++){
          Coeff &x=t.now[j];const Coeff &y=t.target[j];
          x.b0+=(y.b0-x.b0)*coeff_alpha;x.b1+=(y.b1-x.b1)*coeff_alpha;x.b2+=(y.b2-x.b2)*coeff_alpha;
          x.a1+=(y.a1-x.a1)*coeff_alpha;x.a2+=(y.a2-x.a2)*coeff_alpha;set_coeff(t,j);
        }
        if(t.eq_wet>0){float a=l,z=r;for(unsigned j=0;j<3;j++){a=t.eq[0][j].ProcessNormalized(a);z=t.eq[1][j].ProcessNormalized(z);}l=mix(l,a,t.eq_wet);r=mix(r,z,t.eq_wet);}
        if(t.comp_wet>0){
          // One peak detector drives BOTH channels, preserving stereo balance.
          float key=fmaxf(fmaxf(fabsf(l),fabsf(r)),1e-20f);
          t.comp.Process(key);float wet=t.comp_wet*s.comp_mix;
          float a=t.comp.Apply(l)*t.makeup,z=t.comp.Apply(r)*t.makeup;
          l=mix(l,a,wet);r=mix(r,z,wet);
        }
        if(!finite(l)||!finite(r)){l=r=0;t.meters.faults++;reset(t,b->rate);eq_moving=comp_moving=clip_moving=ceiling_moving=makeup_moving=coeff_moving=true;}
        if(t.clip_wet>0){
          // Normalize to the requested ceiling; DaisySP's rounded curve is
          // odd-symmetric, unity slope near zero, and bounded at +/-1.
          // Bypass fade can intentionally exceed the ceiling while transitioning.
#ifdef TF_SATURATOR
          // Run 17 saturator: Soft keeps the exact previous expression, Hard clamps; Level after the curve
          // (a Level of 0 dB is exactly 1 and skipped, so old settings stay bit-exact).
          float a=hard?hard_clip_r(l,t.ceiling,inv_ceiling):soft_clip_r(l,t.ceiling,inv_ceiling),z=hard?hard_clip_r(r,t.ceiling,inv_ceiling):soft_clip_r(r,t.ceiling,inv_ceiling);   /* cpu2 */
          if(t.level!=1){a*=t.level;z*=t.level;}
          #ifdef TF_RECIP
          if(TF_CLIP_RAW(s.clip_enabled)){a*=inv_ceiling;z*=inv_ceiling;} /* cpu2 */
#else
          if(TF_CLIP_RAW(s.clip_enabled)){a/=t.ceiling;z/=t.ceiling;}
#endif /* run 21: Auto Off */
          l=mix(l,a,t.clip_wet);
          r=mix(r,z,t.clip_wet);
#else
          l=mix(l,soft_clip(l,t.ceiling),t.clip_wet);
          r=mix(r,soft_clip(r,t.ceiling),t.clip_wet);
#endif
        }
      }
      left[i]=l;if(right)right[i]=r;
      t.meters.output_peak=fmaxf(t.meters.output_peak,fmaxf(fabsf(l),fabsf(r)));
    }
    if(t.comp_wet>0)t.meters.reduction_db=fmaxf(0,-t.comp.GetGain());
    if(!s.eq_enabled&&!s.comp_enabled&&!CLIP_ON(s)&&t.eq_wet==0&&t.comp_wet==0&&t.clip_wet==0)t.asleep=true;
    return 1;
}
/* perf1 silence gate (fx_audio): 1 when a silent input block may skip this strip entirely: the previous block's
   output was below -120 dB, no section is fading in or out and the compressor holds no gain reduction (its release
   is complete, so skipping silence changes nothing audible). Smoothed controls simply continue when sound returns. */
extern "C" __attribute__((used,retain)) int tf_quiet(const void *p,unsigned track){
    const Bank *b=bank(p);if(!b||track>=TF_TRACKS)return 0;const Track &t=b->tracks[track];const TfSettings &s=t.settings;
    return t.meters.output_peak<1e-6f&&t.eq_wet==float(s.eq_enabled)&&t.comp_wet==float(s.comp_enabled)&&t.clip_wet==float(CLIP_ON(s))&&(t.comp_wet==0||t.comp.Idle());
}
extern "C" __attribute__((used,retain)) int tf_meters(const void *p,unsigned track,TfMeters *m){const Bank *b=bank(p);if(!b||track>=TF_TRACKS||!m)return 0;*m=b->tracks[track].meters;return 1;}
#ifndef TF_NO_RECORD
extern "C" __attribute__((used,retain)) size_t tf_record_bytes(){return RECORD_BYTES;}
extern "C" __attribute__((used,retain)) int tf_save(const void *p,void *out,size_t bytes){
    const Bank *b=bank(p);if(!b||!out||bytes!=RECORD_BYTES)return 0;
    auto d=(unsigned char*)out;put(d,MAGIC);put(d+4,TF_SCHEMA);put(d+8,TF_TRACKS);put(d+12,RECORD_BYTES);
    unsigned off=16;for(const auto &t:b->tracks){put(d+off,t.settings.eq_enabled);put(d+off+4,t.settings.comp_enabled);put(d+off+8,t.settings.clip_enabled);put(d+off+12,t.settings.auto_makeup);off+=16;uint32_t v[FIELDS];__builtin_memcpy(v,&t.settings.low_hz,sizeof(v));for(unsigned j=0;j<FIELDS;j++){put(d+off,v[j]);off+=4;}}
    put(d+off,crc(d,off));return 1;
}
extern "C" __attribute__((used,retain)) int tf_load(void *p,const void *in,size_t bytes){
    Bank *b=bank(p);if(!b||!in||(bytes!=RECORD_BYTES&&bytes!=500&&bytes!=564))return 0;auto d=(const unsigned char*)in;
    unsigned version=get(d+4);bool old1=bytes==500&&version==1,old2=bytes==564&&version==2;
    if(get(d)!=MAGIC||(!old1&&!old2&&(bytes!=RECORD_BYTES||version!=TF_SCHEMA))||get(d+8)!=TF_TRACKS||get(d+12)!=bytes||get(d+bytes-4)!=crc(d,bytes-4))return 0;
    TfSettings settings[TF_TRACKS];unsigned off=16;
    for(auto &s:settings){tf_defaults(&s);s.eq_enabled=get(d+off);s.comp_enabled=get(d+off+4);s.clip_enabled=old1?0:get(d+off+8);s.auto_makeup=(old1||old2)?0:get(d+off+12);off+=old1?8:old2?12:16;uint32_t v[FIELDS];unsigned n=old1?13:FIELDS;for(unsigned j=0;j<n;j++){v[j]=get(d+off);off+=4;}__builtin_memcpy(&s.low_hz,v,n*4);if(!valid(s,b->rate))return 0;}
    for(unsigned i=0;i<TF_TRACKS;i++){configure(b->tracks[i],b->rate,settings[i]);tf_reset_track(b,i);}return 1;
}
#endif /* TF_NO_RECORD */

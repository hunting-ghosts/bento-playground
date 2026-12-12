/* Track FX Ladder (Playground 1.1, 1.7.1 port): see ladder.h. GPL-3.0-or-later.
 * Per sample and channel: one TPT ladder step with the zero-delay feedback solved linearly, the soft clipper applied to
 * the stage-1 input (input drive + feedback, Moog-like), no division and no library call. Every LD_SUB samples: the
 * envelope, the smoothed knobs and one tan() for the stage gain, which is then ramped linearly per sample. */
#include "ladder.h"
#ifndef LD_HOT
#define LD_HOT
#endif
static const int ld_lo[LD_PARAMS]=LD_LO_INIT,ld_hi[LD_PARAMS]=LD_HI_INIT,ld_def[LD_PARAMS]=LD_DEF_INIT;
#define KMAX 3.9f      /* feedback at Reso 100 %: just below self-oscillation (4) */
#define ENV_OCT 5.0f   /* Env +-100 % = +-5 octaves */
#define DECAY_LN 4.6052f /* Decay = time to 1 % (ln 100) */
static float ld_exp2(float x){
    if(x<-60.f)x=-60.f;if(x>60.f)x=60.f;
    int i=(int)x;if((float)i>x)i--;float f=x-(float)i;
    float p=1.f+f*(0.6931472f+f*(0.2402265f+f*(0.0555041f+f*0.0096181f)));
    union {float f;uint32_t u;} s;s.u=(uint32_t)(i+127)<<23;return p*s.f;
}
static float ld_log2(float x){ /* x > 0 */
    union {float f;uint32_t u;} s;s.f=x;int e=(int)((s.u>>23)&255u)-127;s.u=(s.u&0x7fffffu)|0x3f800000u;float m=s.f; /* 1..2 */
    float t=(m-1.f)/(m+1.f),t2=t*t;return (float)e+2.8853901f*t*(1.f+t2*(0.3333333f+t2*(0.2f+t2*0.1428571f)));
}
static float ld_tan(float w){float w2=w*w;return w*(945.f-105.f*w2+w2*w2)/(945.f-420.f*w2+15.f*w2*w2);}
static float clampf(float x,float a,float b){return x<a?a:x>b?b:x;}
static float knob_log2(const int16_t *v){return ld_log2((float)v[LD_CUTOFF]);}
static float knob_k(const int16_t *v){return KMAX*((float)v[LD_RESO]/10.f)*0.01f;}
static float knob_drive(const int16_t *v){return ld_exp2(((float)v[LD_DRIVE]/10.f)*0.04f);} /* 0..100 % = 0..+24 dB (exp3y: tenths of a %) */
void ld_reset(LdTrack *t){
    if(!t)return;
    for(int c=0;c<2;c++)for(int i=0;i<4;i++)t->s[c][i]=0;
    t->knob=knob_log2(t->v);t->k=knob_k(t->v);t->drive=knob_drive(t->v);t->G=-1.f;
    t->env=0;t->mix=0;t->peak=0;t->trig=0;t->awake=0;
}
int ld_configure(LdTrack *t,const int *v){
    if(!t||!v)return 0;
    int fresh=t->v[LD_CUTOFF]<ld_lo[LD_CUTOFF]; /* never configured (zeroed state) */
    for(int i=0;i<LD_PARAMS;i++){int x=v[i];if(x<ld_lo[i])x=ld_lo[i];if(x>ld_hi[i])x=ld_hi[i];t->v[i]=(int16_t)x;}
    if(fresh){t->key=0;ld_reset(t);}
    return 1;
}
void ld_note(LdTrack *t,unsigned pitch){if(!t||pitch>127)return;t->key=((float)pitch-60.f)*(1.f/12.f);t->trig++;}
/* soft clipper: x - 4/27 x^3, +-1 from |x| 1.5 (slope 1 at 0, 0 at the knee) */
static inline float ld_clip(float x){x=x>1.5f?1.5f:x;x=x<-1.5f?-1.5f:x;return x-0.14814815f*x*x*x;} /* clamp then cubic: exactly +-1 at the knee, no branch */
LD_HOT int ld_process(LdTrack *t,float *left,float *right,size_t n,float rate){
#pragma clang fp contract(fast)
    if(!t||!left||n>4096||!(rate>8000.f))return 0;
    const int16_t *v=t->v;const float on=v[LD_ON]?(float)v[LD_MIX]*0.01f:0.f;
    if(!v[LD_ON]&&t->mix==0.f){t->trig=0;t->awake=0;t->peak=0;return 0;} /* exact bypass */
    if(!t->awake){ld_reset(t);t->awake=1;}
    const float a=clampf(16.f*48000.f/(rate*480.f),0.f,1.f); /* knob smoothing per sub-block: ~10 ms */
    const float kt=knob_k(v),dt=knob_drive(v),lt=knob_log2(v),envamt=((float)v[LD_ENV]/10.f)*0.01f*ENV_OCT,keyamt=((float)v[LD_KEY]/10.f)*0.01f;
    const float decay=-DECAY_LN*1.4426950f/((float)v[LD_DECAY]*0.001f*rate); /* log2 of the per-sample factor */
    const float fmax=0.42f*rate,wscale=3.14159265f/rate;
    if(t->trig){t->trig=0;t->env=1.f;}
    size_t i=0;
    if(t->G<0){float f=clampf(ld_exp2(t->knob+t->env*envamt+t->key*keyamt),20.f,fmax),g=ld_tan(f*wscale);t->G=g/(1.f+g);}
    while(i<n){
        size_t m=n-i;if(m>LD_SUB)m=LD_SUB;
        /* control step */
        t->knob+=(lt-t->knob)*a;t->k+=(kt-t->k)*a;t->drive+=(dt-t->drive)*a;
        float mix0=t->mix;t->mix+=(on-t->mix)*a;if(t->mix-on<1e-4f&&on-t->mix<1e-4f)t->mix=on;
        t->env*=ld_exp2(decay*(float)m);if(t->env<1e-5f)t->env=0;
        float f=clampf(ld_exp2(t->knob+t->env*envamt+t->key*keyamt),20.f,fmax),g=ld_tan(f*wscale),Gt=g/(1.f+g);
        float G=t->G,k=t->k,Gs=G*G,D0=1.f/(1.f+k*Gs*Gs),Gts=Gt*Gt,D1=1.f/(1.f+k*Gts*Gts);
        float inv=1.f/(float)m,dG=(Gt-G)*inv,dD=(D1-D0)*inv,D=D0,mix=mix0,dm=(t->mix-mix0)*inv;
        float in=0.5f*t->drive,out=2.f*(1.f+k)/(t->drive>1.f?ld_exp2(0.5f*ld_log2(t->drive)):1.f);
        float *s0=t->s[0],*s1=t->s[1];
        float a1=s0[0],a2=s0[1],a3=s0[2],a4=s0[3],b1=s1[0],b2=s1[1],b3=s1[2],b4=s1[3];
        for(size_t j=0;j<m;j++,i++){
            G+=dG;D+=dD;mix+=dm;float G2=G*G,G4=G2*G2,H=1.f-G;
            float x=left[i],u=x*in;
            float y=(G4*u+H*(((a1*G+a2)*G+a3)*G+a4))*D;
            float z=ld_clip(u-k*y),w;
            w=(z-a1)*G;z=w+a1;a1=z+w; w=(z-a2)*G;z=w+a2;a2=z+w; w=(z-a3)*G;z=w+a3;a3=z+w; w=(z-a4)*G;z=w+a4;a4=z+w;
            left[i]=x+(z*out-x)*mix;
            if(right){
                x=right[i];u=x*in;y=(G4*u+H*(((b1*G+b2)*G+b3)*G+b4))*D;z=ld_clip(u-k*y);
                w=(z-b1)*G;z=w+b1;b1=z+w; w=(z-b2)*G;z=w+b2;b2=z+w; w=(z-b3)*G;z=w+b3;b3=z+w; w=(z-b4)*G;z=w+b4;b4=z+w;
                right[i]=x+(z*out-x)*mix;
            }
        }
        t->G=Gt;
        if(!(a4==a4)||!(b4==b4)||a4>1e6f||a4<-1e6f||b4>1e6f||b4<-1e6f){a1=a2=a3=a4=b1=b2=b3=b4=0;} /* never keep a broken state */
        s0[0]=a1;s0[1]=a2;s0[2]=a3;s0[3]=a4;s1[0]=b1;s1[1]=b2;s1[2]=b3;s1[3]=b4;
    }
    {float e=0;for(int c=0;c<2;c++)for(int q=0;q<4;q++){float a=t->s[c][q];a=a<0?-a:a;e=a>e?a:e;}t->peak=e;} /* ring-out measure (quiet gate) */
    if(!v[LD_ON]&&t->mix==0.f){for(int c=0;c<2;c++)for(int q=0;q<4;q++)t->s[c][q]=0;t->awake=0;}
    return 1;
}
int ld_quiet(const LdTrack *t){
    if(!t)return 1;const float on=t->v[LD_ON]?(float)t->v[LD_MIX]*0.01f:0.f;
    return t->peak<1e-6f&&t->mix==on;
}
/* |H| of the analog prototype at the knob settings: Mix * (1+k)/((1+s)^4+k) + (1-Mix), s = j f/fc */
float ld_response_db(const int *v,float f){
    float fc=(float)v[LD_CUTOFF],k=KMAX*((float)v[LD_RESO]/10.f)*0.01f,m=v[LD_ON]?(float)v[LD_MIX]*0.01f:0.f;
    float w=f/fc,w2=w*w;
    float re=1.f-6.f*w2+w2*w2+k,im=4.f*w-4.f*w2*w; /* (1+jw)^4 + k */
    float d=re*re+im*im,hr=(1.f+k)*re/d,hi=-(1.f+k)*im/d;
    hr=m*hr+(1.f-m);hi=m*hi;
    float mag2=hr*hr+hi*hi;if(mag2<1e-12f)mag2=1e-12f;
    return 3.0103f*ld_log2(mag2);
}
#ifdef LD_DEFAULTS_EXPORT
const int *ld_defaults(void){return ld_def;}
#endif

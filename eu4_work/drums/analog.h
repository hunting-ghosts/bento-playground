/* A1: "Analog" oscillators for the native Wavetable instrument (exp9: per oscillator).
 * Project code, GPL-3.0-or-later. Oscillator ideas from the S1 experiment:
 * saw -> pulse blend, pulse-width narrowing, fractional two-sample BLEP
 * corrections and fractional hard-sync resets. One sample per output sample
 * (the native filters, envelopes and voice mixer follow).
 *
 * State lives in the oscillator's own native wavetable-kernel area
 * (WT object +10C), which analog tracks never use: no new fixed RAM.
 */
#pragma once
namespace bento {
struct AnalogOsc {
  unsigned magic;
  float phase,delayed;
  unsigned char events[128]; /* master resets: 0..254 = fraction of the sample, 255 = none */
  /* Glide, kept in WT1's state for the voice: the note being played, the
   * remaining pitch offset (octaves) and what was last added to the sub. */
  unsigned note;float glide,sub_applied;
};
static_assert(sizeof(AnalogOsc)<=0xc0,"Analog state must stay below the native kernel's own fields");
#define ANALOG_OSC_MAGIC 0x4f4c4e41u
#define ANALOG_NO_EVENT 255u
/* exp9: Waveform map (0..1 = 0..255) with sine and triangle below the saw,
 * after romanjeff/bento_enhanced BE4.41 (GPL-3.0, commit b9d8ec4: five shapes;
 * the map was scaled to our 0..255 range and the code written new here):
 * 0..4 sine, ..44 sine > triangle, ..52 triangle, ..90 triangle > saw, ..96
 * saw, ..176 saw > square, ..255 square narrows to an 8% pulse. Sine and
 * triangle are continuous at the wrap; the saw and pulse parts keep their
 * BLEP corrections, scaled by their weights.
 * Hard sync at device blocks (BE4.22 bug B1 in bento_enhanced): stock renders
 * WT oscillators at 2N = 256 frames; kick_analog_osc renders 128-frame
 * chunks: the first chunk's events in WT2's array, the second's in WT1's own
 * (WT1 is never a slave). */
/* Rarely changing helpers go to the Syncussion caves (kick.ld), where there is room. */
#ifdef BENTO_SYNCUSSION
#define ANALOG_COLD __attribute__((noinline))
#define ANALOG_COLD2 __attribute__((noinline,section(".sync_process"))) /* 1.6.8: at most 168 B there (bank-1 M4 code from 080D1E5C) */
#else
#define ANALOG_COLD __attribute__((noinline))
#define ANALOG_COLD2 __attribute__((noinline))
#endif
struct AnalogMix {float sine,tri,saw,pulse,width,dc;};
class AnalogKernel {
 public:
  static ANALOG_COLD2 void Mix(unsigned s,AnalogMix &m){
    /* s = Waveform 0..255. Between two knots two neighbours of the chain sine >
       triangle > saw > pulse crossfade; on a plateau one plays alone. */
    static const unsigned char ks[8]={0,4,44,52,90,96,176,255};
    unsigned i=0;while(i<6 && s>ks[i+1])i++; /* s <= 255: the caller clamps */
    float *w=&m.sine;w[0]=w[1]=w[2]=w[3]=0;unsigned c=i>>1;
    if(i&1){float f=(float)(s-ks[i])/(float)(ks[i+1]-ks[i]);w[c]=1.f-f;w[c+1]=f;}else w[c]=1.f;
  }
  /* inc: cycles per sample. shape: Waveform 0..255. master: record wrap events (may be 0).
   * sync: reset the phase at these events (may be 0). Events cover 128 samples. */
  static void Render(AnalogOsc &o,float inc,unsigned shape,float *out,unsigned n,unsigned char *master,const unsigned char *sync){
    if(o.magic!=ANALOG_OSC_MAGIC){o.magic=ANALOG_OSC_MAGIC;o.phase=0;o.delayed=0;}
    if(!(inc>0))inc=0;if(inc>.45f)inc=.45f;
    AnalogMix m;Mix(shape,m); /* the weights; the pulse width here (Mix's cave is full) */
    m.width=shape>176?.5f-(float)(shape-176)*(.42f/79.f):.5f;m.dc=2.f*m.width-1.f;
    float p=o.phase,delayed=o.delayed;
    for(unsigned i=0;i<n;i++){
      float previous=0,current=0;
      unsigned char *rec=master && i<128?master+i:0;
      unsigned e=sync && i<128?sync[i]:ANALOG_NO_EVENT;
      if(e!=ANALOG_NO_EVENT && inc>0){
        float edge=(float)e*(1.f/254.f);
        advance(p,inc,m,0,edge,previous,current,0);
        float jump=wave(0,m)-wave(p,m);
        event(edge,jump,previous,current);p=0;
        advance(p,inc,m,edge,1.f-edge,previous,current,0);
      }else advance(p,inc,m,0,1,previous,current,rec);
      out[i]=delayed+previous;
      delayed=wave(p,m)+current;
    }
    o.phase=p;o.delayed=delayed;
  }
  static ANALOG_COLD float wave(float p,const AnalogMix &m){
    float x=p-.5f,u=x<0?-x:x; /* distance from the peak at p = .5 */
    /* cos(2 pi u) = -sin(pi t), t = 2u - 1/2 in -1/2..1/2: parabola, refined (error below 0.1%) */
    float t=2.f*u-.5f,y=4.f*t*(1.f-(t<0?-t:t));y+=.225f*(y*(y<0?-y:y)-y);
    return (2.f*p-1.f)*m.saw+((p<m.width?1.f:-1.f)-m.dc)*m.pulse+(1.f-4.f*u)*m.tri-y*m.sine;
  }
 private:
  static void event(float fraction,float jump,float &previous,float &current){
    float t=1.f-fraction;previous+=jump*.5f*t*t;current-=jump*.5f*fraction*fraction;
  }
  static __attribute__((noinline)) void advance(float &p,float inc,const AnalogMix &m,float begin,float length,float &previous,float &current,unsigned char *rec){
    if(rec)*rec=ANALOG_NO_EVENT;
    if(length<=0)return;
    float end=p+inc*length;
    if(m.pulse>0 && p<m.width && end>=m.width)event(begin+(m.width-p)/inc,-2.f*m.pulse,previous,current);
    if(end>=1.f){
      float wrap=begin+(1.f-p)/inc;
      event(wrap,-2.f*m.saw+2.f*m.pulse,previous,current);
      if(rec){int f=(int)(wrap*254.f+.5f);*rec=(unsigned char)(f<0?0:f>254?254:f);}
      end-=1.f;
      if(m.pulse>0 && end>=m.width)event(wrap+m.width/inc,-2.f*m.pulse,previous,current);
    }
    p=end;
  }
};
}

/* m7core module TF2 (Playground Track FX on the M7, 1.7.1): the unchanged 1.6.x sources fx_audio.cpp + track_fx.cpp
 * (+ DaisySP compressor/biquad, math runtime) from the translated tree (tools/port171/make_tree171.py), here only
 * registered: hook TF2 = fx_audio (adapter at 080A66F0, m7core171.py), init = the startup zeroing that 1.6.x did in the
 * K16 startup adapter (DSP bank 24040000..24041440 and the metadata 240416C0..24041A00; the M4 mailbox 24041440 is
 * never written here). GPL-3.0-or-later. */
#include "m7core_api.h"
#include "fx_audio.cpp"
extern "C" u32 m7i_tf2(void){
 for(u32 a=DSP_ADDR;a<DSP_ADDR+DSP_BYTES;a+=4)W((void*)a,0)=0;
 for(u32 a=META_ADDR;a<META_ADDR+0x340u;a+=4)W((void*)a,0)=0;
 return tf_bank_bytes()>DSP_BYTES;
}
M7C_HOOK(tf2,fx_audio)
M7C_INIT(m7i_tf2)

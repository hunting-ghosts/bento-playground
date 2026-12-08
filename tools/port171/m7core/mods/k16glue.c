/* m7core glue (1.7.1): C versions of two small asm helpers the 1.6.x full build placed at fixed cave addresses.
 *  lock_gain  = k16_work/bento_controls/step_locks.py gain() at 080D33C0: milli-dB (int) -> linear gain (float bits) via
 *               the native dB converter (1.6.1 080503E0 -> 1.7.1 08051540: first 24 bytes identical, unique).
 *  kick_pitch = eu4_work/drums/kick_build.py pitch adapter at 080D5880: native pitch evaluation of voice+0x300 through
 *               the (P-lock hooked) evaluator entry (1.6.1 0809FD80 -> 080A5F60, 40/40), + root coarse (+0x104, int) *
 *               8.3333e-5, -> native pitch converter (1.6.1 080518A0 -> 08052A00, 30/30), * voice+0x48; float bits.
 * GPL-3.0-or-later. */
#include "m7core_api.h"
typedef union {float f;u32 u;} FU;
__attribute__((used,retain)) u32 lock_gain(int milli_db){
 FU r;r.f=NFN(0x08051540,float(*)(float))((float)milli_db/1000.0f);return r.u;
}
__attribute__((used,retain)) u32 kick_pitch(void *root,void *voice){
 float e=NFN(0x080a5f60,float(*)(void*))((u8*)voice+0x300);
 float s=(float)*(volatile int*)((u8*)root+0x104)*8.333333244e-05f;
 FU r;r.f=NFN(0x08052a00,float(*)(float))(e+s)**(volatile float*)((u8*)voice+0x48);return r.u;
}

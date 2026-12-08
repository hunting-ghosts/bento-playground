/* Run-time helpers the compiler may call in extension code (the extension links no library). GPL-3.0-or-later. */
typedef unsigned long long u64;typedef long long s64;typedef unsigned int u32;
void __aeabi_memclr4(void *p,u32 n){u32 *w=(u32*)p;for(;n>=4;n-=4)*w++=0;unsigned char *b=(unsigned char*)w;while(n--)*b++=0;}
void __aeabi_memclr(void *p,u32 n){unsigned char *b=(unsigned char*)p;while(n--)*b++=0;}
void __aeabi_memclr8(void *p,u32 n){__aeabi_memclr4(p,n);}
void __aeabi_memcpy(void *d,const void *s,u32 n){unsigned char *a=(unsigned char*)d;const unsigned char *b=(const unsigned char*)s;while(n--)*a++=*b++;}
void __aeabi_memcpy4(void *d,const void *s,u32 n){__aeabi_memcpy(d,s,n);}
static u64 udiv(u64 n,u64 d,u64 *r){u64 q=0,m=0;if(!d){*r=0;return 0;}
 if(d<65536u){u32 rr=0,dd=(u32)d;for(int s=48;s>=0;s-=16){u32 x=rr<<16|(u32)(n>>s&65535u);q=q<<16|x/dd;rr=x%dd;}*r=rr;return q;} /* 4 hardware divisions (all the FX pictures need) */for(int i=63;i>=0;i--){m=m<<1|(n>>i&1u);if(m>=d){m-=d;q|=1ull<<i;}}*r=m;return q;}
s64 ldivmod_c(s64 n,s64 d,s64 *rem){int neg=0,rn=n<0;u64 a=n<0?-(u64)n:(u64)n,b=d<0?-(u64)d:(u64)d,r;neg=(n<0)!=(d<0);u64 q=udiv(a,b,&r);*rem=rn?-(s64)r:(s64)r;return neg?-(s64)q:(s64)q;}
__attribute__((naked)) void __aeabi_ldivmod(void){__asm__("push {r4,lr}\n sub sp,#16\n add r4,sp,#8\n str r4,[sp]\n bl ldivmod_c\n ldr r2,[sp,#8]\n ldr r3,[sp,#12]\n add sp,#16\n pop {r4,pc}\n");}
/* exp54: unsigned 64-bit division for the Track FX overlay's EQ curve (trackfx.c). The firmware's own copy (ui_rt.c, the
   same restoring shift-subtract, 64 passes) is a local symbol after its link, so the extension carries this one (same
   instructions, identical results; a zero divisor gives quotient 0 and the dividend as remainder). */
__attribute__((naked,used,noinline)) void __aeabi_uldivmod(void){
 __asm__(
  "push {r4,r5,r6,lr}\n movs r4,#0\n movs r5,#0\n movs r6,#64\n orrs.w r12,r2,r3\n bne 1f\n"
  "mov r4,r0\n mov r5,r1\n movs r0,#0\n movs r1,#0\n b 4f\n"
  "1: adds r0,r0,r0\n adcs r1,r1\n adcs r4,r4\n adcs r5,r5\n bcs 2f\n cmp r4,r2\n sbcs.w r12,r5,r3\n bcc 3f\n"
  "2: subs r4,r4,r2\n sbcs r5,r3\n adds r0,#1\n"
  "3: subs r6,#1\n bne 1b\n"
  "4: mov r2,r4\n mov r3,r5\n pop {r4,r5,r6,pc}\n");
}

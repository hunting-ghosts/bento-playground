/* m7core runtime: the few compiler helpers a module may need (weak; a module's own definition wins). GPL-3.0-or-later. */
typedef unsigned int u32;typedef unsigned char u8;typedef __SIZE_TYPE__ size_t;
__attribute__((weak)) void *memcpy(void *d,const void *s,size_t n){u8 *a=d;const u8 *b=s;while(n--)*a++=*b++;return d;}
__attribute__((weak)) void *memset(void *d,int c,size_t n){u8 *a=d;while(n--)*a++=(u8)c;return d;}
__attribute__((weak)) void *memmove(void *d,const void *s,size_t n){u8 *a=d;const u8 *b=s;if(a<b)while(n--)*a++=*b++;else while(n--)a[n]=b[n];return d;}
__attribute__((weak)) void __aeabi_memcpy(void *d,const void *s,size_t n){memcpy(d,s,n);}
__attribute__((weak)) void __aeabi_memcpy4(void *d,const void *s,size_t n){memcpy(d,s,n);}
__attribute__((weak)) void __aeabi_memcpy8(void *d,const void *s,size_t n){memcpy(d,s,n);}
__attribute__((weak)) void __aeabi_memset(void *d,size_t n,int c){memset(d,c,n);}
__attribute__((weak)) void __aeabi_memset4(void *d,size_t n,int c){memset(d,c,n);}
__attribute__((weak)) void __aeabi_memclr(void *d,size_t n){memset(d,0,n);}
__attribute__((weak)) void __aeabi_memclr4(void *d,size_t n){memset(d,0,n);}
__attribute__((weak)) void __aeabi_memclr8(void *d,size_t n){memset(d,0,n);}
/* 64-bit division (the run-time ABI: quotient r0:r1, remainder r2:r3); shift-subtract, bounded 64 steps */
typedef unsigned long long u64;typedef long long i64;
__attribute__((used)) u64 m7c_udivmod64(u64 n,u64 d,u64 *rem){
 u64 q=0,r=0;if(!d){*rem=n;return ~0ull;}
 for(int i=63;i>=0;i--){r=r<<1|((n>>i)&1u);if(r>=d){r-=d;q|=1ull<<i;}}
 *rem=r;return q;
}
__attribute__((used)) i64 m7c_divmod64(i64 n,i64 d,i64 *rem){
 u64 a=n<0?-(u64)n:(u64)n,b=d<0?-(u64)d:(u64)d,r;u64 q=m7c_udivmod64(a,b,&r);
 *rem=n<0?-(i64)r:(i64)r;return (n<0)!=(d<0)?-(i64)q:(i64)q;
}
__attribute__((weak,naked)) void __aeabi_uldivmod(void){
 __asm__ volatile("push {r4,lr}\n sub sp,#16\n add r4,sp,#8\n str r4,[sp]\n bl m7c_udivmod64\n ldrd r2,r3,[sp,#8]\n add sp,#16\n pop {r4,pc}\n");
}
__attribute__((weak,naked)) void __aeabi_ldivmod(void){
 __asm__ volatile("push {r4,lr}\n sub sp,#16\n add r4,sp,#8\n str r4,[sp]\n bl m7c_divmod64\n ldrd r2,r3,[sp,#8]\n add sp,#16\n pop {r4,pc}\n");
}

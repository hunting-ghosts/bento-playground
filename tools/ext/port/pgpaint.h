/* exp54: the painting idioms of the firmware's playground_ui.c for the page overlays that moved out of the image
 * (trackfx.c, drumsyn.c). The helpers themselves stay in the image (pg_fill_, pg_frame_, pg_text_cached_,
 * pg_snapshot_hash, pg_number: exported by playground_ui.c in the 1.6.8 build); the macros and colours are the same
 * text as there, so the moved code reads exactly as it did in the image. The PG state layout comes from the build's
 * pg_state.h (build_ext.py compiles these sources with the build's translated eu4_work/integration on the include
 * path). GPL-3.0-or-later. */
#pragma once
#define PK(a,b) ((u32)(u16)(int)(a)|(u32)(int)(b)<<16)
#define TSPEC(w,h,c,f,a) (((u32)(w)&4095u)|((u32)(h)&127u)<<12|(u32)(u8)(c)<<19|((u32)(f)&7u)<<27|((u32)(a)&3u)<<30)
void pg_fill_(void *SURF,u32 at,u32 size,u32 c);
void pg_frame_(void *SURF,u32 at,u32 size,int t,u32 c);
void pg_text_cached_(PG *s,void *ctx,u32 index,u32 at,u32 spec,const char *str);
u32 pg_snapshot_hash(const void *p,u32 n);
void pg_number(char *out,u32 n);
void pg_switch(void*,int,int,int);
void pg_curve(void *SURF,int x,int n,int step,const short *y,u32 colour);
#define fill(x,top,w,h,c) pg_fill_(SURF,PK(x,top),PK(w,h),c)
#define frame(x,top,w,h,t,c) pg_frame_(SURF,PK(x,top),PK(w,h),t,c)
#define text_cached(s,ctx,index,x,top,w,h,str,colour,font,align) pg_text_cached_(s,ctx,index,PK(x,top),TSPEC(w,h,colour,font,align),str)
#define snapshot_hash pg_snapshot_hash
#define number pg_number
#define SEL_TOP_MIN 7
#define SMALL 3u
#define BIG 0u
#define CENTRE 2u
#define BG 0xf1u
#define RULE 0xf3u
#define MUTED UI_LABEL
#define TEXT 0xf2u
#define FAINT 0x62u

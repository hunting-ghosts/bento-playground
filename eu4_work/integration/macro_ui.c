#include "native_ids.h" /* 1.6.8 port: NKEY/NUI */
/* P27/P28 performance macros (M4). Maintainer decisions: docs/releases/p27/PLAN.md
 * (P29 section: back to the P27 swipe left/right; armed indicator).
 *
 * Eight macros, each with up to three targets (any parameter that is on an
 * encoder somewhere). A macro sets its targets directly, like turning their
 * knobs, moving each target relatively from its current native value through
 * its configured Min/Max range.
 *
 * Native facts (stock 1.6.1, see docs/releases/p27/DESIGN.md):
 *  - Encoder strip = widget class vtable 081B2838 ("bar"); its eight slots are
 *    children at bar+38+468*i, parent pointer +2C, hidden flag +30. Its touch
 *    slots [4..6] are empty stubs and [7] ("takes touches") returns 0, so no
 *    native code reacts to touches on the strip. P27 makes [7] return 1 and
 *    handles down/move/up here.
 *  - Every encoder turn reaches 08171E44(slot, delta) through K15's
 *    kick_ui_increment (delta returned there). Delta 0 changes nothing.
 *  - Slot: +34 node handle, +9C key, +A0 last value, +450/+454 range,
 *    name label widget +3C8 (text +3F9, setter 0817E85E; +A8/+D9 is the value label), value text override
 *    08170656(bar, i, text) (0 = native text).
 *  - Hit test 0816FA10 style: vtable +28 (obj, point, &out); children +18,
 *    next sibling +20; vtable +10/+18 = touch down/up (obj, point, id). */
#include "fx_shared.h"
#include "macro_display.h"
#include "ui_native.h"
int perf_macro_view(void);
#define BAR_VT 0x081b2838u
#define MACRO_MAGIC 0x4f52434du
#define NOW W((void*)0x3001fe2cu,0)
#define MACRO_TARGETS 3u
#define MACRO_HEX_BYTES (2u*(1u+8u*(15u+MACRO_TARGETS*33u))+1u)
#define MACRO_ROWS 2u
#define RANGE_STEP 160000 /* a full macro sweep; a full Min/Max sweep matches it */
#define SENS_STEP 10000   /* eight macro steps per Sensitivity step (feel unverified on hardware) */
/* G5: a target remembers the parameter name it was mapped from. The
 * name comes off the encoder slot at mapping time, because the page that owns
 * the parameter is usually not on screen when the target list is read back. */
typedef struct {u8 track,c1,c2,used;u16 key,pad;int lo,hi,min,max;u32 handle;char name[12];} Target;
/* Maintainer, 29 Oct (W14 HW4): a tap selects a macro and toggles map mode (a tap
 * on the armed macro ends it, PROJ too); a double tap clears all its mappings.
 * While armed a tap on a parameter maps it (full range), a double tap on it
 * unmaps it; encoders never map. A double tap on one binding on the Macro
 * page removes only that binding. On the Performance
 * page's Macro view, Up/Down switches between the amount overview and target
 * controls. The swipe that showed macros on other pages is gone. */
typedef struct {
 u32 magic,overlay,bar,live,live_tick,armed,bar_tick; /* armed = macro index + 1; bar = strip showing macros (kept), live = last visible strip ticked */
 u8 value[8],count[8];Target t[8][MACRO_TARGETS];
 char name[8][12];
 char backup[MACRO_ROWS][8][32];u32 backup_bar[MACRO_ROWS];
 u32 row_bar[MACRO_ROWS],row_seen[MACRO_ROWS]; /* the page's strips, topmost row first */
 int down,x0,y0,x,y,applying;u32 down_tick,routed_bar,under; /* one finger on a strip */
 char flash[16];u32 flash_until;
 u32 last_tap,last_tap_tick; /* macro index + 1 of the previous macro tap, for the arming double tap */
 signed char sens[8]; /* -2..2 = 1/4x..4x, 0 = Normal */
 u32 acc_slot;long long acc; /* Macro tab: partial turns of the edited slot */
 u32 project,loaded;long long frac[8];
 long long relative[8][MACRO_TARGETS];
 u32 hex_full; /* G5: a save that would not fit is dropped, never truncated */
 char *rejected; /* Unsupported data is preserved verbatim, never partly applied. */
 u32 rejected_active,rejected_bytes;
 char hex[MACRO_HEX_BYTES];
 u32 tap_handle,tap_key,tap_tick,bind_tap,bind_tick; /* W14 HW4: parameter / binding double taps */
 /* exp14: Macro burger - one-level Undo of Clear / Clear All / Paste, and a one-macro clipboard */
 Target ut[8][MACRO_TARGETS];u8 ucount[8];char uname[8][12];signed char usens[8];u32 uvalid;
 Target clip[MACRO_TARGETS];char clip_name[12];u8 clip_count;signed char clip_sens;u8 clip_valid,pad_;
 u32 map_bar[4],map_seen[4]; /* exp26: encoder strips ticked while Map is armed (map_catch) */
} Macro;
void **macro_state_slot(void);
void **macro_existing_slot(void);
int macro_preservation_fault(int);
#define zero ui_zero
__attribute__((weak,noinline,section(".text.sls"))) void ui_zero(void *p,u32 n){for(u32 i=0;i<n;i++)((u8*)p)[i]=0;}
static Macro *state(int create){
 void **slot=create?macro_state_slot():macro_existing_slot();if(!slot)return 0;Macro *s=*slot;
 if(s)return s->magic==MACRO_MAGIC?s:0;if(!create)return 0;
 u32 bytes=(sizeof(Macro)+31u)&~31u;s=(void*)ui_alloc(bytes,bytes+32);if(!s)return 0;zero(s,sizeof(*s));s->magic=MACRO_MAGIC;
 if(macro_preservation_fault(-1)){s->rejected_active=3;s->loaded=1;}
 *slot=s;return s;
}
static int is_bar(u32 b){return b>=0x20000000u&&b<0xc8000000u&&W((void*)b,0)==BAR_VT;}
static void *slot_of(u32 bar,u32 i){return (u8*)bar+0x38+i*0x468;}
static int slot_index(void *slot,u32 *bar){
 u32 b=W(slot,0x2c);if(!is_bar(b))return -1;u32 off=(u32)slot-b-0x38;if(off%0x468||off/0x468>7)return -1;*bar=b;return (int)(off/0x468);
}
int drum_macro_value(u32,u32,int*,int);int fx_macro_value(u32,u32,int*,int);u32 fx_live_handle(u32);int fx_macro_slot(void*,u32*);
static int get(u32 h,u32 key,int *out){return h&&(drum_macro_value(h,key,out,0)||fx_macro_value(h,key,out,0)||ui_get(&h,key,out));}
#define settings ui_settings_handle
__attribute__((weak,noinline,section(".text.sls"))) u32 ui_settings_handle(void){u32 h=0;return NFN(0x08133e54,int(*)(void*,u32*))(MODEL,&h)?h:0;}
static u32 track_handle(u32 t){u32 h=0;return NFN(0x08133960,int(*)(void*,u32,u32*))(MODEL,t,&h)?h:0;}
static u32 child_handle(u32 owner,u32 j){u32 c=0;return owner&&ui_child(&owner,j,&c)?c:0;}
static u32 post_code(Target *t){
 u32 code=0xcf;
 /* Native D0 (08131918) searches only direct children of synth tracks;
  * CF (0813BFB0) writes other nodes and addresses their own audio handle. */
 if(t->track<16&&t->c1!=0xff&&t->c2==0xff){
  u32 owner=track_handle(t->track);
  u32 type=owner?NFN(0x08133f7c,u32(*)(void*,u32*))(MODEL,&owner):0;
  if(type==18||type==19)code=0xd0;
 }
 return code;
}
static void post(Target *t,u32 h,int current,int value){
 u32 code=post_code(t);
 /* exp11 (17 Nov): with Motion armed a macro turn records its targets like a knob and is heard live. */
 extern int motion_macro(u32,u32,int,int*,int,int,u32);extern void motion_live(u32);
 int m=motion_macro(h,t->key,current,&value,t->lo,t->hi,code);if(m==2)return;
 if(drum_macro_value(h,t->key,&value,1)||fx_macro_value(h,t->key,&value,1)){ui_commit();return;} /* exp15: drum synth knob / Track FX (our state) */
 u32 ev[5]={code,h,t->key,(u32)value,0};
 motion_live((u32)m);NFN(0x081403ec,int(*)(void*,void*))(MODEL,ev);motion_live(0);
}
/* Targets are kept as a path that survives project reload: track, child,
 * grandchild (0xFF = none); track 0xFE = project settings node. */
static int locate(u32 h,Target *t){
 if(h==settings()){t->track=0xfe;t->c1=t->c2=0xff;return 1;}
 for(u32 i=0;i<16;i++){u32 tr=track_handle(i);if(!tr)continue;
  if(tr==h){t->track=(u8)i;t->c1=t->c2=0xff;return 1;}
  for(u32 j=0;j<64;j++){u32 c=child_handle(tr,j);if(!c)break;
   if(c==h){t->track=(u8)i;t->c1=(u8)j;t->c2=0xff;return 1;}
   for(u32 k=0;k<64;k++){u32 g=child_handle(c,k);if(!g)break;if(g==h){t->track=(u8)i;t->c1=(u8)j;t->c2=(u8)k;return 1;}}
  }
 }
 return 0;
}
static u32 resolve(Target *t){
 if(t->c1==0xfd)return fx_live_handle(t->track); /* exp15: Track FX strip of track t */
 u32 h=t->track==0xfe?settings():t->track<16?track_handle(t->track):0;
 if(h&&t->c1!=0xff)h=child_handle(h,t->c1);if(h&&t->c2!=0xff)h=child_handle(h,t->c2);
 return h;
}
int macro_snapshot(u32 m,MacroDisplay *out){
 if(m>=8||!out)return 0;zero(out,sizeof(*out));
 out->sensitivity=2;
 Macro *s=state(0);if(!s){out->rejected=macro_preservation_fault(-1)?3:0;return 1;}
 out->value=s->value[m];out->count=s->rejected_active?0:s->count[m];out->armed=s->armed==m+1;out->rejected=s->rejected_active;out->sensitivity=(unsigned)(s->sens[m]+2);
 for(u32 i=0;i<out->count;i++){
  Target *t=&s->t[m][i];MacroTargetDisplay *d=&out->targets[i];
  d->track=t->track;d->low=t->lo;d->high=t->hi;d->from=t->min;d->to=t->max;
  for(u32 j=0;j<12;j++)d->name[j]=t->name[j];
  d->valid=get(resolve(t),t->key,&d->current);
 }
 return 1;
}
static void relative_turn(Macro *s,u32 m,int delta){
 if(s->rejected_active)return;
 int any=0;s->applying=1;
 for(u32 i=0;i<s->count[m];i++){Target *t=&s->t[m][i];u32 h=resolve(t);if(!h){
  NFN(0x08104c00,void(*)(const char*))("Macro: no target");continue;
 }
  int current;if(!get(h,t->key,&current)){
   NFN(0x08104c00,void(*)(const char*))("Macro: read failed");continue;
  }
  long long scale=(long long)RANGE_STEP*4;
  s->relative[m][i]+=(long long)delta*((long long)t->max-t->min)*(1<<(s->sens[m]+2));
  long long step=s->relative[m][i]/scale;s->relative[m][i]-=step*scale;
  int low=t->min<t->max?t->min:t->max,high=t->min>t->max?t->min:t->max;
  long long v=(long long)current+step;
  if(current<low){if(step>0&&v<low)low=current;else if(step<=0)v=current;}
  if(current>high){if(step<0&&v>high)high=current;else if(step>=0)v=current;}
  if(v<low&&current>=low){v=low;s->relative[m][i]=0;}
  if(v>high&&current<=high){v=high;s->relative[m][i]=0;}
  if(v<t->lo)v=t->lo;if(v>t->hi)v=t->hi;
  if(v!=current){post(t,h,current,(int)v);any=1;}
  if(i==0&&t->max!=t->min){long long amount=(v-t->min)*127/((long long)t->max-t->min);
   if(amount<0)amount=0;if(amount>127)amount=127;s->value[m]=(u8)amount;}
 }
 if(!s->count[m]){
  s->frac[m]+=(long long)delta*127*(1<<(s->sens[m]+2))/4;
  int step=s->frac[m]/RANGE_STEP;s->frac[m]-=(long long)step*RANGE_STEP;
  int v=(int)s->value[m]+step;if(v<0)v=0;if(v>127)v=127;s->value[m]=(u8)v;
 }
 if(any)ui_commit();
 s->applying=0;
}
static void flash_name(Macro *s,char sign,const char *n){
 u32 k=0;s->flash[k++]=sign;s->flash[k++]=' ';for(u32 i=0;n[i]&&k<15;i++)s->flash[k++]=n[i];s->flash[k]=0;s->flash_until=NOW+2500u;
}
static int find_target(Macro *s,u32 m,u32 h,u32 key){
 for(u32 i=0;i<s->count[m];i++){Target *x=&s->t[m][i];if(x->key==key&&resolve(x)==h)return (int)i;}return -1;
}
static void remove_target(Macro *s,u32 m,u32 at){
 for(u32 j=at;j+1<s->count[m];j++){s->t[m][j]=s->t[m][j+1];s->relative[m][j]=s->relative[m][j+1];}
 s->relative[m][s->count[m]-1]=0;
 s->count[m]--;if(!s->count[m])s->name[m][0]=0;
}
/* While armed, a tap on a parameter slot maps it at full range; a second tap
 * on the same parameter within the double-tap window unmaps it. The slot carries its
 * own node handle at +34; locate() checks the handle is in the model. Every
 * refusal says why in the lower-left readout. */
static int tap_map(Macro *s,void *slot){
 if(s->rejected_active)return 1;
 u32 m=s->armed-1,h=W(slot,0x34),key=H(slot,0x9c);
 int lo=(int)W(slot,0x450),hi=(int)W(slot,0x454);
 const char *l=(const char*)slot+0x3f9;
 if(!h){flash_name(s,'!',"NO NODE");return 0;}
 if(!key){flash_name(s,'!',"NO KEY");return 0;}
 if(hi<=lo){u32 r=W((void*)0x30031484u,0);if(r){lo=(int)W((void*)(r+key*32u),16);hi=(int)W((void*)(r+key*32u),20);}} /* exp15 (Multisample
   page said NO RANGE): a slot without its own range takes the key's registry range */
 if(hi<=lo){flash_name(s,'!',"NO RANGE");return 0;}
 int at=find_target(s,m,h,key);
 int twice=s->tap_handle==h&&s->tap_key==key&&NOW-s->tap_tick<400u;
 s->tap_handle=twice?0:h;s->tap_key=key;s->tap_tick=NOW;
 if(at>=0){if(twice){remove_target(s,m,(u32)at);flash_name(s,'-',l);}else flash_name(s,'=',l);return 1;}
 if(s->count[m]>=MACRO_TARGETS){flash_name(s,'!',"Full 3/3");return 1;}
 Target n;zero(&n,sizeof n);u32 fxt=0;
 if(fx_macro_slot(slot,&fxt)){h=fx_live_handle(fxt);if(!h){flash_name(s,'!',"No FX");return 0;}n.track=(u8)fxt;n.c1=0xfd;n.c2=0xff;at=find_target(s,m,h,key);if(at>=0){flash_name(s,'=',l);return 1;}}
 else if(!locate(h,&n)){flash_name(s,'!',"Not found");return 0;}
 n.key=(u16)key;n.lo=lo;n.hi=hi;n.min=lo;n.max=hi;
 {u32 k=0;while(l[k]&&k<11){n.name[k]=l[k];k++;}n.name[k]=0;}
 if(!s->count[m]){u32 k=0;while(l[k]&&k<11){s->name[m][k]=l[k];k++;}s->name[m][k]=0;}
 s->relative[m][s->count[m]]=0;s->t[m][s->count[m]++]=n;flash_name(s,'+',l);
 return 1;
}
/* Outside map mode a double tap on a mapped parameter removes it from every
 * macro that maps it (29 Oct). The single tap stays native. */
static void tap_unmap(Macro *s,void *slot){
 u32 h=W(slot,0x34),key=H(slot,0x9c);if(!h||!key||s->rejected_active)return;
 int twice=s->tap_handle==h&&s->tap_key==key&&NOW-s->tap_tick<400u;
 s->tap_handle=twice?0:h;s->tap_key=key;s->tap_tick=NOW;if(!twice)return;
 u32 gone=0;for(u32 m=0;m<8;m++){int at=find_target(s,m,h,key);if(at>=0){remove_target(s,m,(u32)at);gone++;}}
 if(gone)flash_name(s,'-',(const char*)slot+0x3f9);
}
/* ---- strip display (P27, confirmed on hardware: swipe in/out, names) ---- */
/* Space: shared with fx_ui.c (Euclid step numbers); returns the digits written. */
u32 ui_dec3(char *p,u32 v){u32 n=0;if(v>=100)p[n++]=(char)('0'+v/100);if(v>=10)p[n++]=(char)('0'+v/10%10);p[n++]=(char)('0'+v%10);p[n]=0;return n;}
#define number(p,v) ((void)ui_dec3(p,v))
static void label(Macro *s,u32 m,char *out){
 if(s->count[m]&&s->name[m][0]){u32 k=0;while(s->name[m][k]){out[k]=s->name[m][k];k++;}out[k]=0;return;}
 const char *d="M";   /* exp45: "M1" instead of "MACRO 1" */ u32 k=0;while(d[k]){out[k]=d[k];k++;}out[k++]=(char)('1'+m);out[k]=0;
}
static int same(const char *a,const char *b){u32 i=0;while(a[i]&&a[i]==b[i])i++;return a[i]==b[i];}
u32 perf_macro_focus(int set);
int perf_macro_targets(void);
static void put(char *d,u32 *k,const char *a,u32 cap){while(*a&&*k<cap)d[(*k)++]=*a++;d[*k]=0;}
static void pct(char *d,u32 *k,const Target *t,int v){
 u32 p=(u32)(((long long)(v-t->lo)*100+(t->hi-t->lo)/2)/(t->hi-t->lo));
 char n[4];number(n,p);put(d,k,n,11);put(d,k,"%",11);
}
/* Macro tab, top row (28 Oct): the focused macro's ranges. Encoders
 * 1-2 = Min/Max of target 1, 3-4 target 2, 5-6 target 3 (Min above Max plays
 * it backwards), 7 = Sensitivity. Values are % of the parameter's range: the
 * native unit formatter is not reachable for a remembered target. */
unsigned perf_macro_target(int);
/* exp3r (9 Dec): only the selected target's range and the macro value - encoder 1 = "Param Min", 2 = "Param Max",
   3 = the macro (Mn); the other five slots empty (Sensitivity is no longer on this row) */
static void range_slot(Macro *s,u32 i,char *name,char *text){
 u32 m=perf_macro_focus(-1)&7u,k=0,j=perf_macro_target(-1);name[0]=text[0]=0;
 if(i==2){name[0]='M';name[1]=(char)('1'+m);name[2]=0;number(text,s->value[m]);return;}
 if(i>1||j>=s->count[m])return;
 Target *t=&s->t[m][j];
 put(name,&k,t->name[0]?t->name:"PARAM",11);put(name,&k,i?" Max":" Min",15);
 k=0;pct(text,&k,t,i?t->max:t->min);
}
/* Selector row (and the Perform strip's own texts): name and amount. */
static void macro_slot(Macro *s,u32 i,char *name,char *text){
 label(s,i,name);
 if(s->armed==i+1){u32 k=0;put(text,&k,"MAP",11);}else number(text,s->value[i]);
}
static void restore_row(Macro *s,u32 k){
 u32 b=s->backup_bar[k];s->backup_bar[k]=0;if(!is_bar(b))return;
 for(u32 i=0;i<8;i++){void *slot=slot_of(b,i);ui_slot_title(slot,s->backup[k][i]);NFN(0x08170656,void(*)(void*,u32,const char*))((void*)b,i,0);}
}
static void restore(Macro *s){for(u32 k=0;k<MACRO_ROWS;k++)restore_row(s,k);}
static void paint_row(Macro *s,u32 k,u32 b,int ranges){
 if(!is_bar(b))return;
 if(s->backup_bar[k]!=b){restore_row(s,k);for(u32 i=0;i<8;i++){const char *l=(const char*)slot_of(b,i)+0x3f9;u32 j=0;while(l[j]&&j<31){s->backup[k][i][j]=l[j];j++;}s->backup[k][i][j]=0;}s->backup_bar[k]=b;}
 for(u32 i=0;i<8;i++){
  void *slot=slot_of(b,i);char name[16],text[12];
  if(ranges)range_slot(s,i,name,text);else macro_slot(s,i,name,text);
  const char *now=(const char*)slot+0x3f9;
  if(!same(now,name)){u32 j=0;while(now[j]&&j<31){s->backup[k][i][j]=now[j];j++;}s->backup[k][i][j]=0; /* native relabelled it meanwhile */
   ui_slot_title(slot,name);}
  if(!same((const char*)slot+0x2c8,text))NFN(0x08170656,void(*)(void*,u32,const char*))((void*)b,i,text);
 }
}
/* Perform: the macro strip. Macro tab: ranges on top, the macros underneath. */
static void paint(Macro *s,u32 b){
 int tab=perf_macro_targets();u32 r=s->row_bar[1];
 paint_row(s,0,b,tab);
 if(tab&&r&&r!=b)paint_row(s,1,r,0);else restore_row(s,1);
}
/* The visible strip is the one whose tick ran last (strip vtable +0 wrapped):
 * P27 looked it up through the header's widget tree, which never reaches the
 * page, so after a page change the macros stayed on a strip that was gone. */
/* P30 (on P29: macros switch back at once, and the knobs then change
 * macros while the native names show). Strips under a hidden parent still
 * tick, so "last ticked" alternated between strips. A strip counts only when
 * neither it nor any parent is hidden, and the strip showing the macros is
 * kept as long as it stays visible. */
static int visible(u32 w){for(u32 i=0;i<24&&w;i++){if(w<0x20000000u||w>=0xc8000000u||B((void*)w,0x30))return 0;w=W((void*)w,0x2c);}return 1;}
/* G8: the page's visible strips, topmost first (widget rect +8 is y from the
 * bottom). P27-P30 used "the strip whose tick ran last", which is ambiguous as
 * soon as a page has more than one strip — and the Macros page now has three. */
static void note_bar(Macro *s,u32 b){
 u32 y=W((void*)b,8);
 for(u32 k=0;k<MACRO_ROWS;k++)if(s->row_bar[k]&&(NOW-s->row_seen[k]>500u||(s->row_bar[k]!=b&&!visible(s->row_bar[k]))))s->row_bar[k]=0;
 for(u32 k=0;k<MACRO_ROWS;k++)if(s->row_bar[k]==b){s->row_seen[k]=NOW;return;}
 for(u32 k=0;k<MACRO_ROWS;k++){
  if(!s->row_bar[k]){s->row_bar[k]=b;s->row_seen[k]=NOW;return;}
  if(W((void*)s->row_bar[k],8)<y){
   for(u32 j=MACRO_ROWS-1;j>k;j--){s->row_bar[j]=s->row_bar[j-1];s->row_seen[j]=s->row_seen[j-1];}
   s->row_bar[k]=b;s->row_seen[k]=NOW;return;}
 }
}
static u32 live_bar(Macro *s){
 u32 b=s->row_bar[0];
 if(b&&NOW-s->row_seen[0]<500u&&visible(b))return b;
 return is_bar(s->live)&&NOW-s->live_tick<500u&&visible(s->live)?s->live:0;
}
static void open(Macro *s,u32 b){if(!is_bar(b))b=live_bar(s);if(!b)return;s->overlay=1;s->bar=b;s->bar_tick=NOW;paint(s,b);}
static int shown(Macro *s){return is_bar(s->bar)&&visible(s->bar)&&NOW-s->bar_tick<=300u;}
static void close(Macro *s){s->overlay=0;restore(s);s->bar=0;s->acc_slot=0;}
void macro_project_reset(void);
int macro_overlay(void){Macro *s=state(0);return s&&s->overlay;}
__attribute__((used,retain)) void macro_bar_tick(void *bar,void *frame){
 NFN(0x081703cd,void(*)(void*,void*))(bar,frame);
 extern void pg_perform_tick(void*,void*);pg_perform_tick(bar,frame);
 /* exp25 item 2a: the Map-mode grey (FAINT) for bars outside a SectionGroup, e.g. the Wavetable INST header; the rows of
    a SectionGroup get it in pg_sg_tick (playground_ui.c), where their names are kept in the label grey. */
 {extern int locks_map_lockable(void*);extern u32 locks_arm(int);u32 a=locks_arm(-1);int other=-1; /* the parent is read only when a label changes */
  for(u32 k=0;k<8;k++){u8 *c=slot_of((u32)bar,k);if(B(c,0x30))continue;int grey=a&&a<=4u&&H(c,0x9c)&&!locks_map_lockable(c);
   for(u32 j=0;j<2;j++){u8 *l=c+(j?0xa8:0x3c8);if(!B(l,0x30)&&(grey?B(l,0x53)!=0x62:B(l,0x53)==0x62)){
    if(other<0){void *g=(void*)W(bar,0x2c);other=perf_bar_kind(bar)||(g&&W(g,0)==0x081b2884u);}
    if(!other){B(l,0x53)=grey?0x62:0xf2;B(l,0x5c)=1;}}}}}
 if(perf_bar_kind(bar)>=4)return;
 Macro *s=state(1);if(!s||!W(bar,0x2c))return;if((u32)bar==s->bar)s->bar_tick=NOW;
 {extern u32 locks_arm(int);u32 a=locks_arm(-1);if(a&&a<=4u&&!B(bar,0x30)){u32 k=0,o=0;for(;k<4&&s->map_bar[k]!=(u32)bar;k++)if(s->map_seen[k]<s->map_seen[o])o=k;
  if(k==4)k=o;s->map_bar[k]=(u32)bar;s->map_seen[k]=NOW;}} /* exp26: strips on screen while Map is armed */
 int shown=visible((u32)bar);
 if(shown)note_bar(s,(u32)bar);
 if((u32)bar==s->live||shown){s->live=(u32)bar;s->live_tick=NOW;}
}
/* Detail mode changes focus without arming; overview taps also support double-tap. */
void macro_select(u32 i){
 Macro *s=state(1);if(!s||i>7)return;
 s->last_tap=0;
 if(perf_macro_focus(-1)!=i)s->acc_slot=0;
 perf_macro_focus((int)i);
 if(s->overlay&&is_bar(s->bar))paint(s,s->bar);
}
void macro_touch(u32 i){
 Macro *s=state(1);if(!s||i>7)return;
 u32 last=s->last_tap,tick=s->last_tap_tick;
 macro_select(i);
 if(last==i+1&&NOW-tick<400u){
  s->last_tap=0;s->armed=0;
  if(!s->rejected_active&&s->count[i]){while(s->count[i])remove_target(s,i,s->count[i]-1);flash_name(s,'-',"ALL");}
 }else{s->last_tap=i+1;s->last_tap_tick=NOW;if(!s->rejected_active)s->armed=s->armed==i+1?0:i+1;}
 if(s->overlay&&is_bar(s->bar))paint(s,s->bar);
}
/* Macro page: a double tap on binding j of macro i removes only that binding. */
void macro_binding_tap(u32 i,u32 j){
 Macro *s=state(1);if(!s||i>7||j>=MACRO_TARGETS)return;
 u32 id=i*MACRO_TARGETS+j+1;
 if(s->bind_tap==id&&NOW-s->bind_tick<400u){s->bind_tap=0;if(!s->rejected_active&&j<s->count[i]){char n[12];for(u32 k=0;k<12;k++)n[k]=s->t[i][j].name[k];remove_target(s,i,j);flash_name(s,'-',n);}}
 else{s->bind_tap=id;s->bind_tick=NOW;}
 if(s->overlay&&is_bar(s->bar))paint(s,s->bar);
}
void macro_disarm(void){Macro *s=state(0);if(s){s->armed=0;s->last_tap=0;}}
/* Header tick (every UI tick). Macros are shown only on Perform and the Macro
 * tab (28 Oct: the swipe that showed them elsewhere is gone); the armed
 * macro stays in sight on every page through the lower-left readout. */
int perf_macro_view(void);
void macro_periodic(void *out){
 extern void workflow_periodic(void);workflow_periodic();
#if BENTO_FW>=168
 {extern void xy_tick(void) __attribute__((weak));if(xy_tick)xy_tick();} /* P168 exp8: XY send (new project -> stock, bypass block); weak: partial test builds */
#endif
 int want=perf_macro_view();
 Macro *s=state(want?1:0);if(!s)return;
 u32 project=settings(); /* a new project: its macros come from its file, else none */
 if(project!=s->project){if(s->project&&!s->loaded)macro_project_reset();s->project=project;s->loaded=0;}
 if(!want&&s->overlay!=2u){if(s->overlay)close(s);}   /* exp45: a swiped overlay follows the pages (moved to the live strip below) */
 else{
  if(!s->overlay)open(s,0); /* the strip may not have ticked yet, so retry every tick */
  if(s->overlay&&!shown(s)){u32 b=live_bar(s);restore(s);s->bar=b;s->bar_tick=NOW;if(!b)s->overlay=0;}
  if(s->overlay)paint(s,s->bar);
 }
 if(s->down&&NOW-s->down_tick>3000u)s->down=0; /* an up that never came must not block the strip */
 (void)out;
}
/* G11: reuse the native lower-left instrument/track labels. Leave the battery
 * readout alone and let the next native snapshot restore names when idle. */
void macro_readout(void *out){
 if(!out)return;Macro *s=state(0);u32 rejected=macro_preservation_fault(-1)?3:s?s->rejected_active:0;
 extern int motion_active(int);
 if(motion_active(0)){char *p=(char*)out;const char *w="Motion On";u32 k=0;while(w[k]){p[k]=w[k];k++;}p[k]=0;B(out,0x60)=0;return;}
 if(rejected){char *p=(char*)out;const char *w=rejected==3?"! MACRO NO MEM":rejected==2?"! MACROS MAX 3":"! MACRO DATA";u32 k=0;while(w[k]){p[k]=w[k];k++;}p[k]=0;B(out,0x60)=0;return;}
 if(!s)return;
 int flash=s->flash_until&&(int)(s->flash_until-NOW)>0;
 if(!flash&&!s->armed)return;
 char *p=(char*)out;B(out,0x60)=0;u32 k=0;
 if(flash){while(s->flash[k]&&k<31){p[k]=s->flash[k];k++;}p[k]=0;return;}
 /* Maintainer, 28 Oct: steady, with how many of the three targets are taken. */
 const char *w="Map M";while(w[k]){p[k]=w[k];k++;}
 p[k++]=(char)('0'+s->armed);p[k++]=' ';p[k++]=(char)('0'+s->count[s->armed-1]);p[k++]='/';p[k++]=(char)('0'+MACRO_TARGETS);p[k]=0;
}
int macro_model_event(void *event){
 extern int macro_save_blocked(void);
 if(event&&H(event,0)==NUI(0x101d)&&macro_save_blocked()){
  NFN(0x08104c00,void(*)(const char*))("Macro: SD mode cancelled");
  return 1;
 }
 return 0; /* owner, 28 Oct: turning a knob never maps; only a tap does */
}
/* Macro tab: one turn edits the focused macro's ranges or its Sensitivity. */
static void range_turn(Macro *s,u32 i,int delta){
 u32 m=perf_macro_focus(-1)&7u,j=perf_macro_target(-1),id=m*16u+j*4u+i+1u;
 if(s->acc_slot!=id){s->acc_slot=id;s->acc=0;}
 if(i==2){   /* exp3r: encoder 3 = the macro value */
  relative_turn(s,m,delta);
  return;
 }
 if(i>1||j>=s->count[m])return;
 Target *t=&s->t[m][j];i+=j*2u;
 s->acc+=(long long)delta*(t->hi-t->lo);long long step=s->acc/RANGE_STEP;s->acc-=step*RANGE_STEP;
 if(!step)return;
 int *x=i&1?&t->max:&t->min;long long v=*x+step;if(v<t->lo)v=t->lo;if(v>t->hi)v=t->hi;
 if(v!=*x){*x=(int)v;s->relative[m][i/2]=0;}
}
/* exp3 (A4): a macro turn bypasses native 08171E44, so it also missed the
 * native acceleration (history 081722F4 at slot+38 with the clock 30035F40,
 * factor 1..6 from 08172310). Use the same two native functions. */
static int native_speed(void *slot,int delta){
 void *h=(char*)slot+0x38;
 if(delta>0x01111111)delta=0x01111111;if(delta<-0x01111111)delta=-0x01111111;
 NFN(0x081722f4,void(*)(void*,int,u32))(h,delta,W((void*)0x30035f40u,0));
 return delta*NFN(0x08172310,int(*)(void*))(h);
}
/* From kick_ui_increment: returns 1 when the turn belongs to a macro. */
int macro_increment(void *slot,int delta){
 Macro *s=state(0);if(!s||!slot||!s->overlay)return 0;
 u32 bar=0;int i=slot_index(slot,&bar);if(i<0)return 0;
 if(perf_bar_kind((void*)bar)>=4)return 0;
 if(s->rejected_active)return 1;
 if(perf_macro_targets()){
  if(bar!=s->row_bar[0]&&bar!=s->row_bar[1]&&bar!=s->bar)return 0;
  range_turn(s,(u32)i,native_speed(slot,delta));paint(s,s->bar);return 1;
 }
 if(bar!=s->bar){if(shown(s))return 0; /* a strip that does not show the macros stays native */
  restore(s);s->bar=bar;s->bar_tick=NOW;}
 /* Sensitivity: Fine 1/4x .. Coarse 4x of the original feel. */
 relative_turn(s,(u32)i,native_speed(slot,delta));paint(s,bar);return 1;
}
/* ---- touches (P27 gesture) ----
 * Strip vtable +10/+14/+18 (down/move/up) and +1C (takes touches) as in P27.
 * The app hit test redirects strip-area touches to the real strip. G12 must
 * keep its native identity in the widget tree: the hardware dispatcher stores
 * +28 on down and looks that identity up again for move/up. P29's detached,
 * zero-initialized catcher could receive down but could never receive up. */
static void rect(u32 b,int *r){void *a=slot_of(b,0),*z=slot_of(b,7);r[0]=(int)W(a,4);r[1]=(int)W(a,8);r[2]=(int)W(z,4)+(int)W(z,12)-r[0];r[3]=(int)W(a,16);}
int perf_macro_view(void);
int fx_screen_active(void);
int fx_screen_hit(void*,void**);
void pg_fx_touch_down(void*,void*);
void pg_fx_touch_up(void*,void*);
int perf_point_hit(void*,void*,void**);
#ifdef BENTO_SYNCUSSION
int drum_panel_point(void*,void*,void**);
int drum_panel_touch(void*,void*,u32,int);
#endif
/* Maintainer, 29 Oct: a tap on the header readout ("MAP M1 1/3") ends map mode.
 * The readout is the header root's title label (x from root+240, width +248,
 * set by the native apply 0817FAF8, which stops it before the first tab); the
 * header root spans y 0..+10 (emulator: 0,0,1280,42). Unverified on hardware. */
static int readout_tap(void *point){
 extern int motion_active(int);
 Macro *s=state(0);if((!s||!s->armed)&&!motion_active(0))return 0;
 if(!point||W((void*)0x30034d48u,0)!=0x081b3680u)return 0;
 int x=(int)W(point,0),y=(int)W(point,4),x0=(int)W((void*)0x30034d48u,NOFF_ROOT(0x240)),w=(int)W((void*)0x30034d48u,NOFF_ROOT(0x248));
 if(y<0||y>=(int)W((void*)0x30034d48u,0x10)||x<x0||x>=x0+w)return 0;
 if(motion_active(1))return 1;
 s->armed=0;s->last_tap=0;flash_name(s,'-',"Map off");return 1;
}
__attribute__((used,retain,noinline)) int macro_app_hit(void *app,void *point,void **out){
 if(readout_tap(point)){if(out)*out=0;return 0;}
 {extern int oneshot_label_tap(void*) __attribute__((weak));if(oneshot_label_tap&&oneshot_label_tap(point)){if(out)*out=0;return 0;}} /* run 18: footer label = Load; weak: partial test builds (lock_touch) */
 if(perf_point_hit(app,point,out))return 1;
 if(fx_screen_hit(point,out))return 1;
#ifdef BENTO_SYNCUSSION
 {extern void *drum_panel_row(void);void *row=drum_panel_row(); /* R6.4: engine row first, before native routing */
  if(row&&!(W(app,0x48)&&!B((void*)W(app,0x48),0x30))&&!(W(app,0x44)&&!B((void*)W(app,0x44),0x30))&&drum_panel_point(row,point,out))return 1;}
#endif
 int ok=NFN(0x0816e0fc,int(*)(void*,void*,void**))(app,point,out);
 /* exp26 (owner on exp25: on the sample / one-shot INST page, Decay and Release of the third row show white (mappable)
    but a tap did nothing): the native hit test gives that row's touches to another widget of the page (not an encoder
    strip), so they never reached macro_bar_up. While Map is armed, a finger on a visible cell of a strip ticked in the
    last 300 ms that belongs to the same page (the child of the app the native hit lies in; other pages stay
    constructed and unhidden) goes to that strip; macro_bar_up then takes the cell whose rectangle holds the point. */
 {extern u32 locks_arm(int);u32 a=locks_arm(-1);Macro *m=state(0);
  if(a&&a<=4u&&m&&point&&out&&ok&&*out&&W(*out,0)!=BAR_VT){u32 page=(u32)*out;for(u32 i=0;i<24&&page&&W((void*)page,0x2c)!=(u32)app;i++)page=W((void*)page,0x2c);
   int x=(int)W(point,0),y=(int)W(point,4);
   for(u32 k=0;page&&k<4;k++){u32 b=m->map_bar[k];if(!is_bar(b)||NOW-m->map_seen[k]>300u||!visible(b))continue;
    u32 w=b;for(u32 i=0;i<24&&w&&w!=page;i++)w=W((void*)w,0x2c);if(w!=page)continue;
    for(u32 j=0;j<8;j++){u8 *c=slot_of(b,j);int cx=(int)W(c,4),cy=(int)W(c,8);
     if(!B(c,0x30)&&H(c,0x9c)&&x>=cx&&x<cx+(int)W(c,12)&&y>=cy&&y<cy+(int)W(c,16)){m->routed_bar=0;m->under=0;*out=(void*)b;return 1;}}}}}
 if(ok&&out&&*out){
  void *w=*out;
  for(u32 n=0;w&&n<5;n++){
   extern int kit_seq_point(void*,void*,void**);if(kit_seq_point(w,point,out))return 1;
#ifdef BENTO_SYNCUSSION
   if(drum_panel_point(w,point,out))return 1;
#endif
   if(perf_bar_kind(w)){*out=w;return 1;}
   w=(void*)W(w,0x2c);
  }
 }
 Macro *s=state(1);if(!s||!point||!out)return ok;
 s->routed_bar=0;s->under=0;
 if(ok&&*out&&W(*out,0)==BAR_VT)return ok;
 /* G6: ...except on our own Macros tab, which the app presents as a popup and
  * which would otherwise swallow every tap before the strip ever sees it. */
 if(!perf_macro_view()&&((W(app,0x48)&&!B((void*)W(app,0x48),0x30))||(W(app,0x44)&&!B((void*)W(app,0x44),0x30))))return ok; /* menus and popups first */
 int x=(int)W(point,0),y=(int)W(point,4);
 /* Macro tab: the range row or the macro selector underneath it. */
 u32 rows[MACRO_ROWS]={s->overlay&&is_bar(s->bar)?s->bar:live_bar(s),perf_macro_targets()&&s->overlay?s->row_bar[1]:0};
 for(u32 k=0;k<MACRO_ROWS;k++){u32 b=rows[k];if(!is_bar(b))continue;
  int r[4];rect(b,r);
  if(r[2]<=0||x<r[0]||x>=r[0]+r[2]||y<r[1]||y>=r[1]+r[3])continue;
  s->under=ok?(u32)*out:0;s->routed_bar=b;*out=(void*)b;return 1;}
 return ok;
}
/* exp17: burger hold-and-drag removed; the burger is the stock tap again. */
/* Run 21 (exp8b: "every On/Off switch must be TAPPABLE", all pages): a tap on a visible two-state cell (type 6,
   switch A) of an encoder row flips it through the native increment (08171E44, the encoder's own path: our turn
   filter, the model commit, Undo and motion capture as for a knob), one native whole-number step towards the other
   state. Returns 1 when the tap was a switch tap. */
__attribute__((noinline)) int bar_switch_tap(void *bar,int x){
 if(!bar||B(bar,0x30))return 0;
 for(u32 k=0;k<8;k++){u8 *c=(u8*)slot_of((u32)bar,k);int sx=(int)W(c,4),sw=(int)W(c,12);
  if(B(c,0x30)||x<sx||x>=sx+sw)continue;
  if(B(c,0x9e)==6){NFN(0x08171e44,void(*)(void*,int))(c,W(c,0xa0)?-12800:12800);ui_commit();return 1;}
  /* exp19 (22 Nov: "go through all the toggles ... make sure we can tap them"; Arp on Perform, Reverse on
     Multisample): a list control (type 7) that reads Off or On, or whose first choice is Off with at most three
     choices (Arp: Off / On / Latch), steps to its next choice on a tap and wraps to the first. */
  if(B(c,0x9e)!=7)return 0;
  {u32 r=*(volatile u32*)0x30031484u,key=H(c,0x9c);if(!r||!key)return 0;void *d=(void*)(r+key*32);
   u32 n=W(d,8)&&W(d,12)?W(d,12):W(d,20)-W(d,16)+1u;const char *t=(const char*)c+0xd9;
   int onoff=(t[0]=='O'&&t[1]=='f'&&t[2]=='f'&&!t[3])||(t[0]=='O'&&t[1]=='n'&&!t[2]);
#if BENTO_FW==171
   if(n<2||(n>3&&!(n==4&&key==0xa6u))||!(onoff /* p171 arphold: the Arp cell (KEY_ARP) taps through Off / On / Latch / Hold */
#else
   if(n<2||n>3||!(onoff
#endif
   ||(W(d,8)&&B((void*)W((void*)W(d,8),0),0)=='O'&&B((void*)W((void*)W(d,8),0),1)=='f')))return 0;
   u32 at=W(c,0xa0)-(W(d,8)?0u:W(d,16));
   NFN(0x08171e44,void(*)(void*,int))(c,at+1u>=n?-12800*(int)(n-1u):12800);ui_commit();return 1;}}
 return 0;
}
__attribute__((used,retain)) int macro_bar_takes(void *bar){(void)bar;return 1;}
int pg_mixer_bar_drag(void*,void*,u32,int);
__attribute__((used,retain)) void macro_bar_down(void *bar,void *point,u32 id){
#ifdef BENTO_SYNCUSSION
 {extern u32 locks_arm(int);Macro *ms=state(0);if(!(ms&&ms->armed)&&!locks_arm(-1)&&drum_panel_touch(bar,point,id,0))return;} /* exp15: armed, a tap maps the drum knob */
#endif
 if(perf_bar_down(bar,point))return;
 if(fx_screen_active()){
  pg_fx_touch_down(bar,point);return;
 }
 (void)bar;(void)id;Macro *s=state(1);if(!s||!point)return;
 s->down=1;s->down_tick=NOW;s->x0=s->x=(int)W(point,0);s->y0=s->y=(int)W(point,4); /* every down starts fresh */
 pg_mixer_bar_drag(bar,point,id,0);
}
/* Maintainer, 28 Oct: no swipe opens or closes macros any more; a move only tracks. */
__attribute__((used,retain)) void macro_bar_move(void *bar,void *point,u32 id){
#ifdef BENTO_SYNCUSSION
 {extern u32 locks_arm(int);Macro *ms=state(0);if(!(ms&&ms->armed)&&!locks_arm(-1)&&drum_panel_touch(bar,point,id,1))return;} /* exp15: armed, a tap maps the drum knob */
#endif
 if(fx_screen_active())return;
 Macro *s=state(0);if(!s||!s->down||!point)return;s->x=(int)W(point,0);s->y=(int)W(point,4);
 pg_mixer_bar_drag(bar,point,id,1);
}
static int column(u32 b,int x){
 if(is_bar(b))for(u32 k=0;k<8;k++){void *sl=slot_of(b,k);int sx=(int)W(sl,4),sw=(int)W(sl,12);if(x>=sx&&x<sx+sw)return (int)k;}
 return -1;
}
/* Macro tab: a tap on the selector row focuses / double tap arms. Elsewhere,
 * while armed, a tap on a parameter maps or unmaps it and still reaches the
 * page underneath, so it selects that lane natively (G10). */
__attribute__((used,retain)) void macro_bar_up(void *bar,void *point,u32 id){
#ifdef BENTO_SYNCUSSION
 {extern u32 locks_arm(int);Macro *ms=state(0);if(!(ms&&ms->armed)&&!locks_arm(-1)&&drum_panel_touch(bar,point,id,2))return;} /* exp15: armed, a tap maps the drum knob */
#endif
 if(perf_bar_up(bar,point))return;
 if(fx_screen_active()&&!(state(0)&&state(0)->armed)){pg_fx_touch_up(bar,point);return;} /* exp15: armed, a tap maps the Track FX knob */
 Macro *s=state(0);if(!s||!s->down)return;s->down=0;if(!point)return;
 if(pg_mixer_bar_drag(bar,point,id,2))return;
 int x=(int)W(point,0),dx=x-s->x0,sy=(int)W(point,4)-s->y0,dy=sy<0?-sy:sy;if(dx<0)dx=-dx;
#if BENTO_FW>=168
 if(dx>30||dy>30){extern int ext_drum(u32,u32,u32);ext_drum(20,(u32)bar,(u32)sy);return;}
#else
 if(dx>30||dy>30)return;
#endif
 /* exp45 (2 Dec: Macros anywhere): a swipe on the header goes to the extension (drummer_view.c op 20) */
 /* Run 18 (rows are selected by a tap or Up/Down on every row page; natively neither a bar nor the
    SectionGroup takes touches, so a tap selected nothing): a tap on a row of a native SectionGroup makes it the
    active section (08170C86, the native Up/Down setter). Everything below still runs. */
 {void *g=(void*)W(bar,0x2c);if(g&&W(g,0)==0x081b2884u)for(u32 i=0,n=W(g,0x204);i<n&&i<4;i++)if(W(g,0x34+4*i)==(u32)bar){
  if(W(g,0x39c)!=i){NFN(0x08170c86,void(*)(void*,u32))(g,i);ui_commit();}break;}}
 if(!s->armed&&!s->overlay&&bar_switch_tap(bar,x))return;
#if BENTO_FW>=168
 {extern int ext_drum(u32,u32,u32);int i=column((u32)bar,x);if(!s->armed&&!s->overlay&&i>=0&&ext_drum(17,(u32)slot_of((u32)bar,(u32)i),0))return;} /* exp36: filter slope tap (tools/ext/port/slope.c) */
#endif
 u32 b=(u32)bar;
 if(s->overlay&&is_bar(s->bar)){
  if(perf_macro_targets()?b!=s->row_bar[1]:b!=s->bar)return; /* the range row takes knobs, not taps */
  int i=column(b,x);if(i>=0)macro_touch((u32)i);
  return;
 }
 {extern int workflow_lock_tap(void*);int i=column(b,x);
  extern int kit_seq_value_hit(void*,void*);
  if(i>=0){int hit=kit_seq_value_hit(slot_of(b,(u32)i),point);if(hit>=0){if(hit)workflow_lock_tap(slot_of(b,(u32)i));return;}}
  if(i>=0&&workflow_lock_tap(slot_of(b,(u32)i)))return;
  {extern int locks_map_tap(void*);extern u32 locks_arm(int);void *m=i>=0?slot_of(b,(u32)i):0;
   /* exp25 item 2b (exp24: Map took the header row but not the third row, Attack/Decay, of the sample page): the
      rows of a SectionGroup can overlap, so the touch may arrive at another row's bar; the cell is the one whose own
      rectangle holds the point, in any visible row of the group. */
   {void *g=(void*)W(bar,0x2c);int y=(int)W(point,4);if(locks_arm(-1)&&g&&W(g,0)==0x081b2884u)for(u32 r=0,n=W(g,0x204);r<n&&r<4;r++){u32 rb=W(g,0x34+4*r);if(!is_bar(rb)||B((void*)rb,0x30))continue;
     for(u32 k=0;k<8;k++){u8 *c=slot_of(rb,k);int cx=(int)W(c,4),cy=(int)W(c,8);if(!B(c,0x30)&&x>=cx&&x<cx+(int)W(c,12)&&y>=cy&&y<cy+(int)W(c,16)){m=c;r=n;break;}}}}
   if(m&&!s->armed&&locks_map_tap(m))return;}} /* exp16: armed lock target */
 void *hit=0;
 if(s->armed){
  if(is_bar(b)){int i=column(b,x);if(i>=0)tap_map(s,slot_of(b,(u32)i));else flash_name(s,'!',"NO SLOT");}
  else flash_name(s,'!',"NO SLOT");   /* exp45: one string (flash room) */
 }else if(is_bar(b)){int i=column(b,x);if(i>=0)tap_unmap(s,slot_of(b,(u32)i));}
 if((u32)bar==s->routed_bar)hit=(void*)s->under;
 else{u32 parent=W(bar,0x2c);if(!parent)return;B(bar,0x30)=1;NFN(0x0816fa10,int(*)(void*,void*,void**))((void*)parent,point,&hit);B(bar,0x30)=0;}
 if(hit&&hit!=bar&&W(hit,0)!=BAR_VT){FN(W((void*)W(hit,0),0x10),void(*)(void*,void*,u32))(hit,point,id);FN(W((void*)W(hit,0),0x18),void(*)(void*,void*,u32))(hit,point,id);}
}
/* ---- project file: one versioned attribute on project settings' params ---- */
static const char hexd[]="0123456789ABCDEF";
static void put8(Macro *s,u32 *n,u32 v){if(*n+2<sizeof(s->hex)){s->hex[*n]=hexd[(v>>4)&15];s->hex[*n+1]=hexd[v&15];*n+=2;}else s->hex_full=1;}
static void put32(Macro *s,u32 *n,u32 v){for(u32 i=0;i<4;i++)put8(s,n,v>>(i*8)&255);}
void macro_save(void *object,void *params){
 Macro *s=state(0);if(!s||!object||!params||B(object,4)!=21)return;
 if(s->rejected_active){
  if(s->rejected_active==3)return;
  void *a=NFN(0x08109cdc,void*(*)(void*,const char*))(params,"playground_macros_v1");
  if(a)NFN(0x08109582,void(*)(void*,const char*))(a,s->rejected);
  return;
 }
 u32 n=0,any=0,v3=0;s->hex_full=0;
 for(u32 m=0;m<8;m++)v3|=s->sens[m]!=0;
#if BENTO_FW>=168
 v3=1;put8(s,&n,4); /* 1.6.8 port: format 4 (sensitivity always present, 1.6.8 keys) */
#else
 put8(s,&n,v3?3:2); /* G5: version 2 adds a name per target; 3 a Sensitivity per macro */
#endif
 for(u32 m=0;m<8;m++){put8(s,&n,s->value[m]);put8(s,&n,s->count[m]);any|=s->count[m];
  if(v3)put8(s,&n,(u8)(s->sens[m]+2));
  for(u32 k=0;k<12;k++)put8(s,&n,(u8)s->name[m][k]);
  for(u32 i=0;i<s->count[m];i++){Target *t=&s->t[m][i];put8(s,&n,t->track);put8(s,&n,t->c1);put8(s,&n,t->c2);put8(s,&n,t->key&255);put8(s,&n,t->key>>8);
   put32(s,&n,(u32)t->lo);put32(s,&n,(u32)t->hi);put32(s,&n,(u32)t->min);put32(s,&n,(u32)t->max);
   for(u32 k=0;k<12;k++)put8(s,&n,(u8)t->name[k]);}}
 s->hex[n]=0;if(!any||s->hex_full)return;
 void *a=NFN(0x08109cdc,void*(*)(void*,const char*))(params,"playground_macros_v1");if(a)NFN(0x08109582,void(*)(void*,const char*))(a,s->hex);
}
static int nib(char c){return c>='0'&&c<='9'?c-'0':c>='A'&&c<='F'?c-'A'+10:-1;}
static int get8(const char **p){int h=nib((*p)[0]),l=h<0?-1:nib((*p)[1]);if(l<0)return -1;*p+=2;return h*16+l;}
static int get32(const char **p,u32 *v){*v=0;for(u32 i=0;i<4;i++){int b=get8(p);if(b<0)return 0;*v|=(u32)b<<(i*8);}return 1;}
static int parse(const char *p,Macro *out){
#if BENTO_FW>=168
 /* 1.6.8 port: format 4 = keys in 1.6.8 numbering; 1..3 were written with 1.6.1 keys
    and are translated on load (NKEY, proven key map). 1.6.1 builds keep a format-4
    string untouched through the existing rejected path. */
 int ver=get8(&p),over=0;if(ver<1||ver>4)return 0;
#else
 int ver=get8(&p),over=0;if(ver<1||ver>3)return 0;
#endif
 for(u32 m=0;m<8;m++){
  int v=get8(&p),c=get8(&p),e=ver>=3?get8(&p):2; /* format 4 carries sensitivity like 3 */if(v<0||v>127||c<0||c>8||e<0||e>4)return 0;
  if(c>(int)MACRO_TARGETS)over=1;
  if(out){out->value[m]=(u8)v;out->count[m]=0;out->sens[m]=(signed char)(e-2);}
  for(u32 k=0;k<12;k++){int ch=get8(&p);if(ch<0)return 0;if(out)out->name[m][k]=(char)ch;}
  if(out)out->name[m][11]=0;
  for(int i=0;i<c;i++){
   Target x;zero(&x,sizeof x);
   int a1=get8(&p),a2=get8(&p),a3=get8(&p),k1=get8(&p),k2=get8(&p);u32 lo,hi,mn,mx;
   if(a1<0||a2<0||a3<0||k1<0||k2<0||!get32(&p,&lo)||!get32(&p,&hi)||!get32(&p,&mn)||!get32(&p,&mx))return 0;
   x.track=(u8)a1;x.c1=(u8)a2;x.c2=(u8)a3;x.key=(u16)(k1|k2<<8);
#if BENTO_FW>=168
   if(ver<=3)x.key=(u16)NKEY((u32)x.key); /* saved with 1.6.1 key numbers */
#endif
   x.lo=(int)lo;x.hi=(int)hi;x.min=(int)mn;x.max=(int)mx;
   if((x.track>=16&&x.track!=0xfe)||(x.c1>=64&&x.c1!=0xff)||(x.c2>=64&&x.c2!=0xff)||(x.c1==0xff&&x.c2!=0xff)||!x.key||x.hi<=x.lo||x.min<x.lo||x.min>x.hi||x.max<x.lo||x.max>x.hi)return 0;
   if(ver>=2){for(u32 k=0;k<12;k++){int ch=get8(&p);if(ch<0)return 0;x.name[k]=(char)ch;}x.name[11]=0;}
   if(out&&i<(int)MACRO_TARGETS)out->t[m][out->count[m]++]=x;
  }
 }
 return *p?0:over?2:1;
}
static void reject_no_memory(Macro *s){
 macro_preservation_fault(1);s->rejected_active=3;s->loaded=1;s->armed=s->last_tap=0;
}
int macro_save_blocked(void){
 return macro_preservation_fault(-1);
}
int macro_save_request(void *worker){
 u32 command=B(worker,0x14);
 if((command!=0x2d&&command!=0x2e)||!macro_save_blocked())return 0;
 /* Native Save failure (4C), before either worker can touch paths/files. */
 u32 index=W(worker,0x300)&15u;void *event=(u8*)worker+0x160+24u*index;
 zero(event,20);B(event,0)=0x4c;
 NFN(0x08100590,void(*)(void*))((u8*)worker+0x300);
 NFN(0x08104c00,void(*)(const char*))("Macro: Save cancelled");
 return 1;
}
void macro_load(void *node,void *object){
 if(!node||!object)return;void *params=NFN(0x08109268,void*(*)(void*,const char*))(node,"params");if(!params)return;
 void *a=NFN(0x08109c64,void*(*)(void*,const char*))(params,"playground_macros_v1");if(!a)return;
 const char *p=NFN(0x081094c2,const char*(*)(void*))(a);if(!p)return;
 Macro *s=state(1);if(!s){macro_preservation_fault(1);NFN(0x08104c00,void(*)(const char*))("Macro: Save disabled");return;}
 int parsed=parse(p,0);
 if(parsed!=1){
  u32 n=0;while(p[n])n++;
  u32 bytes=(n+1u+31u)&~31u;
  if(bytes<n){reject_no_memory(s);return;}
  if(bytes>s->rejected_bytes){
   char *copy=(char*)ui_alloc(bytes,bytes+32u);
   if(!copy){reject_no_memory(s);return;}
   s->rejected=copy;s->rejected_bytes=bytes;
  }
  char *copy=s->rejected;
  for(u32 i=0;i<=n;i++)copy[i]=p[i];
  s->rejected_active=parsed==2?2:1;s->loaded=1;s->armed=s->last_tap=0;macro_preservation_fault(0);return;
 }
 zero(s->relative,sizeof(s->relative));zero(s->frac,sizeof(s->frac));s->acc=0;s->acc_slot=0;
 parse(p,s);s->rejected_active=0;s->loaded=1;macro_preservation_fault(0);
}
/* A new project: no macros until its file says otherwise (load runs later). */
void macro_project_reset(void){macro_preservation_fault(0);Macro *s=state(0);if(!s)return;if(s->overlay)close(s);s->armed=s->last_tap=0;s->rejected_active=0;zero(s->relative,sizeof(s->relative));for(u32 m=0;m<8;m++){s->count[m]=0;s->value[m]=0;s->name[m][0]=0;s->sens[m]=0;s->frac[m]=0;}}
/* ---- the Performance page Macro tab holds the strip open ---- */
void macro_view_set(int on){
 Macro *s=state(on?1:0);if(!s)return;
 if(on){if(!s->overlay)open(s,0);if(s->overlay)s->overlay=(u32)on;}   /* exp45: 2 = opened by a header swipe (Macros anywhere): stays on every page */
 else if(s->overlay)close(s);
}
int macro_armed(void){Macro *s=state(0);return s?(int)s->armed:0;}
/* Macro tab title, e.g. "M3 Cutoff". */
void macro_title(char *out){
 Macro *s=state(0);u32 m=perf_macro_focus(-1)&7u,k=0;out[k++]='M';out[k++]=(char)('1'+m);out[k]=0;
 if(s&&s->count[m]&&s->name[m][0]){put(out,&k," ",30);put(out,&k,s->name[m],30);}
 put(out,&k,perf_macro_targets()?" Controls":" Overview",30);
}

/* exp14 (19 Nov): the Macro view's burger. m = the macro selected on the Macro view. 0 Clear Macro, 1 Clear All
   Macros, 2 Copy Macro, 3 Paste Macro, 4 Undo (the last Clear / Clear All / Paste; macro bindings are not in the native
   Undo). Returns 1 when something changed. */
static void macro_snap(Macro *s){for(u32 m=0;m<8;m++){s->ucount[m]=s->count[m];s->usens[m]=s->sens[m];for(u32 k=0;k<12;k++)s->uname[m][k]=s->name[m][k];for(u32 i=0;i<MACRO_TARGETS;i++)s->ut[m][i]=s->t[m][i];}s->uvalid=1;}
__attribute__((noinline)) int macro_menu(u32 action,u32 m){
 Macro *s=state(0);if(!s||s->rejected_active||m>7)return 0;
 if(action==0||action==1){macro_snap(s);for(u32 i=action?0:m;i<(action?8u:m+1u);i++)while(s->count[i])remove_target(s,i,s->count[i]-1);flash_name(s,'-',action?"ALL":"Cleared");return 1;}
 if(action==2){s->clip_count=s->count[m];s->clip_sens=s->sens[m];for(u32 k=0;k<12;k++)s->clip_name[k]=s->name[m][k];for(u32 i=0;i<MACRO_TARGETS;i++)s->clip[i]=s->t[m][i];s->clip_valid=1;flash_name(s,'=',"Copied");return 0;}
 if(action==3){if(!s->clip_valid)return 0;macro_snap(s);while(s->count[m])remove_target(s,m,s->count[m]-1);
  for(u32 i=0;i<s->clip_count&&i<MACRO_TARGETS;i++){s->t[m][i]=s->clip[i];s->relative[m][i]=0;}s->count[m]=s->clip_count;s->sens[m]=s->clip_sens;
  for(u32 k=0;k<12;k++)s->name[m][k]=s->clip_name[k];flash_name(s,'+',"Pasted");return 1;}
 if(action==4){if(!s->uvalid)return 0;for(u32 i=0;i<8;i++){s->count[i]=s->ucount[i];s->sens[i]=s->usens[i];for(u32 k=0;k<12;k++)s->name[i][k]=s->uname[i][k];
   for(u32 j=0;j<MACRO_TARGETS;j++){s->t[i][j]=s->ut[i][j];s->relative[i][j]=0;}}s->uvalid=0;flash_name(s,'=',"Undo");return 1;}
 return 0;
}

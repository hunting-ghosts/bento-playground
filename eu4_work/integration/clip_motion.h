#include "native_ids.h" /* 1.6.8 port: NKEY/NUI */
/* Native clip-step capture. Native routes own the sound; base values stay put.
 * Only evidenced normalized modulation destinations are admitted. */
#ifndef BENTO_CLIP_MOTION_H
#define BENTO_CLIP_MOTION_H

typedef struct {
 u32 handle,key,lane,route;
 int depth,current,source,remainder;
 int base;u32 code,live; /* exp11: the base before the take, its event code, base moved live */
 u32 latch_pos;int latch; /* exp12: the lane value the audio engine took at the start of this step (before our write) */
} ClipMotionTarget;
typedef struct {u32 handle,key,code;int base;} ClipMotionRestore;
/* exp11/exp12 (17 Nov: "I don't hear the value change while Motion is on"; exp11 still "much less"):
 * while a take runs the turn also moves the base live, in every pass. The lane value the engine already took
 * for the current step is subtracted from that live base, so what sounds is the knob, not knob + automation.
 * A take ends 300 ms after the last turn (and at another parameter, Motion off): the bases go back (queued,
 * sent from the UI tick, never from inside a model event) and the lane plays what was recorded. */
typedef struct {
 u32 enabled,tree,owner,sequence,row,track,steps,snapshot,count,error;
 u32 pending,handle,key,time,echo;
 int before;
 ClipMotionTarget targets[4];
 u32 live;int live_value; /* exp12: the value the native gets for the live base */
 u32 nrestore;ClipMotionRestore restore[4]; /* kept by cm_enable */
} ClipMotion;
enum {CM_OK,CM_CLIP,CM_CHANGED,CM_PLAY,CM_ASSIGN,CM_ROUTE,CM_RANGE,CM_MEMORY,CM_TARGET};
static u32 cm_now(void){return W((void*)0x3001fe2cu,0);}
static void cm_zero(void *p,u32 n){for(u32 i=0;i<n;i++)B(p,i)=0;}
static int cm_property(u32 h,u32 k,u32 *out){
 return NFN(0x08133614,int(*)(void*,u32*,u32,u32*))(MODEL,&h,k,out);
}
__attribute__((noinline,section(".pad"))) static int cm_selected(u32 *owner,u32 *sequence,u32 *row,u32 *track,u32 *steps){
 *owner=*sequence=0;
 if(!NFN(0x08133cfc,int(*)(void*,u32*))(MODEL,owner)||
    ((*track=NFN(0x0812dc74,u32(*)(void*,u32))((u8*)MODEL+4,0x131)),0)|| /* exp3n: the model's selected track (the 1.6.8 project object is not it on 1.7.1) */
    *track>=8||!cm_property(*owner,0x133,row)||*row>=16)return 0;
 for(u32 i=0;i<512;i++){
  u32 h=0,r=16;
  if(!NFN(0x0813391a,int(*)(void*,u32*,u32,u32*))(MODEL,owner,i,&h))break;
  if(NFN(0x08133f7c,u32(*)(void*,u32*))(MODEL,&h)!=0x18)continue;
  if(cm_property(h,0x73,&r)&&r==*row){
   if(!cm_property(h,0x62,steps)||!*steps||*steps>256)return 0;
   *sequence=h;return 1;
  }
 }
 return 0;
}
__attribute__((noinline)) static void cm_park(ClipMotion *s){
 for(u32 i=0;i<s->count;i++){ClipMotionTarget *t=s->targets+i;
  if(t->live&&s->nrestore<4){ClipMotionRestore *r=s->restore+s->nrestore++;r->handle=t->handle;r->key=t->key;r->code=t->code;r->base=t->base;}
  t->live=0;}
}
static void cm_end(ClipMotion *s){
 cm_park(s);s->pending=s->snapshot=s->count=s->echo=0;
}
static int cm_enable(ClipMotion *s,int on){
 cm_park(s);cm_zero(s,__builtin_offsetof(ClipMotion,nrestore));if(!on)return 1;
 if(!W(MODEL,0)||!cm_selected(&s->owner,&s->sequence,&s->row,&s->track,&s->steps)){
  s->error=CM_CLIP;return 0;
 }
 s->tree=W(MODEL,0);s->enabled=1;return 1;
}
static int cm_context(ClipMotion *s,int *position){
 u32 owner=0,sequence=0,row=16,track=8,steps=0;
 if(!s->enabled)return 0;
 if(s->tree!=W(MODEL,0)||!cm_selected(&owner,&sequence,&row,&track,&steps)||
    owner!=s->owner||sequence!=s->sequence||row!=s->row||track!=s->track||steps!=s->steps){
  cm_end(s);s->enabled=0;s->error=CM_CHANGED;return 0;
 }
 int playing=-1,queued=-1;
 if(!W((void*)0x3000f650u,0)){cm_end(s);s->error=CM_PLAY;return 0;}
 int at=NFN(0x081322ac,int(*)(void*,u32,int*,int*))(MODEL,track,&playing,&queued);
 if(at<0||at>=(int)steps||playing!=(int)row){
  cm_end(s);s->error=CM_PLAY;return 0;
 }
 *position=at;return 1;
}
static int cm_route(u32 handle,u32 key,u32 slot,u32 *out){
 if(NFN(0x08131244,int(*)(void*,u32*,u32,u32,u32*))(MODEL,&handle,key,slot,out))return 1;
 if(key!=0x36&&key!=0x37)return 0;
 /* Native lookup searches a track's children even when the target is the
  * track itself. Its setter/XML already retain these root-owned routes. */
 void *obj=0;
 if(!NFN(0x0812d80e,int(*)(void*,u32,void**))((void*)W(MODEL,0),handle,&obj)||!obj)return 0;
 void *r=(void*)W(obj,0x14);
 for(u32 n=0;r&&n<512;n++,r=(void*)W(r,4))if(B(r,8)==1&&H(r,0x12)==key&&H(r,0x14)==slot){
  out[0]=W(r,0xc);out[1]=W(r,0x10);out[2]=H(r,0x14);return 1;
 }
 return 0;
}
__attribute__((noinline,section(".bankentry"))) static int cm_supported(u32 h,u32 key){
 u32 type=NFN(0x08133f7c,u32(*)(void*,u32*))(MODEL,&h);
 if(key==0x36||key==0x37)return type==1||type==2||(type>=15&&type<=20);
 if(type==1||type==2||type==15){ /* exp15 (Motion on Multisample said "not a target"): the sampler's keys */
  extern int drum_motion_range(u32,u32,int*);
  int low=0;if(drum_motion_range(h,key,&low))return 1;
  static const u16 keys[]={0x1e,0x1f,0x21,0x32,0x33,0x4b,0x4c};
  for(u32 i=0;i<sizeof(keys)/sizeof(*keys);i++)if(key==keys[i])return 1;
 }else for(u32 i=0;i<60;i++){
  const u32 *d=(const u32*)(0x0819de54u+24*i);
  if(d[0]==type&&d[2]==key)return 1;
 }
 return 0;
}
/* The route setter resolves only tracks and their direct children. */
__attribute__((noinline,section(".pad"))) static void *cm_object(ClipMotion *s,u32 handle){
 void *owner=0;
 if(!NFN(0x0812d80e,int(*)(void*,u32,void**))((void*)s->tree,s->owner,&owner)||!owner)return 0;
 if(handle==s->owner)return owner;
 void *out=0;
 FN(W((void*)W(owner,0),0x14),int(*)(void*,u32,void**))(owner,handle,&out);return out;
}
static int cm_send_room(ClipMotion *s){
 if(s->key!=0x36&&s->key!=0x37)return 1;
 void *obj=cm_object(s,s->handle);if(!obj)return 0;
 if(B(obj,4)!=1&&B(obj,4)!=2)return 1;
 u32 count=0;void *r=(void*)W(obj,0x14);
 for(u32 n=0;r&&n<512;n++,r=(void*)W(r,4)){
  u32 source=H(r,0x10),key=H(r,0x12);
  if(B(r,8)==1&&source&&((source<9||source>12)||key==0x36||key==0x37||(key>=NKEY(0x1a0)&&key<=NKEY(0x1b0))))
   if(++count>=9)return 0;
 }
 return !r;
}
/* Reserve every routed lane and every stored lane on this track, even in
 * another clip. A zero-depth route still belongs to its original target. */
__attribute__((noinline,section(".pad"))) static int cm_inventory(ClipMotion *s,u32 *used,u32 *shared){
 void *owner=cm_object(s,s->owner);if(!owner)return 0;
 *used=*shared=0;
 for(u32 i=0;i<=512;i++){
  void *obj=owner;
  if(i){
   obj=0;
   if(!FN(W((void*)W(owner,0),0x18),int(*)(void*,u32,void**))(owner,i-1,&obj))return 1;
   if(!obj||i==512)return 0;
  }
  void *r=(void*)W(obj,0x14);
  for(u32 n=0;r;n++,r=(void*)W(r,4)){
   if(n==512)return 0;
   u32 source=H(r,0x10);
   if(B(r,8)==1&&source>=9&&source<=12){
    u32 bit=1u<<(source-9);*used|=bit;
    if(W(obj,0x10)!=s->handle||H(r,0x12)!=s->key)*shared|=bit;
   }
  }
  if(FN(W((void*)W(obj,0),0),u32(*)(void*))(obj)==0x18){
   void *node=0;
   if(NFN(0x0812ea72,int(*)(void*,u32,void**,int))((void*)s->tree,W(obj,0x10),&node,0)&&node){
    for(u32 lane=0;lane<4;lane++){
     if(B(node,0x80a+lane)||B(node,0x80e + lane))*used|=1u<<lane;
     else for(u32 step=0;step<256;step++)if(H(node,10+lane*512+step*2)){*used|=1u<<lane;break;}
    }
   }
  }
 }
 return 0;
}
__attribute__((noinline,section(".stepdraw"))) static void cm_set_route(u32 handle,u32 key,u32 slot,u32 source,int depth){
 u32 e[5]={NEV(0xd1),handle,key|1u<<16,source|slot<<16,(u32)depth};
 NFN(0x08133388,void(*)(void*,void*))(MODEL,e);
}
__attribute__((noinline,section(".stepstrings"))) static void cm_begin(ClipMotion *s,void *slot,int delta){
 if(!s||!s->enabled)return;s->pending=s->echo=0;
 if(!slot||!delta)return;
 u32 h=W(slot,0x34),key=H(slot,0x9c);
 if(!cm_supported(h,key)){
  s->error=CM_TARGET;return;
 }
 if(key==0x36||key==0x37){
  extern int mel_audio_prepare(u32);
  if(!mel_audio_prepare(0)){s->error=CM_MEMORY;return;}
 }
 s->pending=(u32)slot;s->handle=h;s->key=key;s->before=(int)W(slot,0xa0);s->time=cm_now();
}
static int cm_write(ClipMotion *s,u32 code,int now,u32 lo,u32 hi);
static int cm_event(ClipMotion *s,void *event){
 if(!s||!s->enabled||!event||s->live)return 0;
 u32 code=H(event,0);
 /* Native synth views send D0, then bubble the original CF to the model. */
 if(s->echo){
  s->echo=0;
  if(code==NEV(0xcf)&&W(event,4)==s->handle&&W(event,8)==s->key&&
     (int)W(event,12)==s->before&&cm_now()-s->time<=100)return 0;
 }
 if(!s->pending||(code!=NEV(0xcf)&&code!=NEV(0xd0))||W(event,4)!=s->handle||W(event,8)!=s->key){
  if(code==NEV(0xcf)||code==NEV(0xd0)||code==NEV(0xd1)||code==NUI(0x1032))cm_end(s);
  return 0;
 }
 void *slot=(void*)s->pending;s->pending=0;
 {int position=0;if(!cm_context(s,&position))return 1;}
 if(cm_now()-s->time>100||W(slot,0x34)!=s->handle||H(slot,0x9c)!=s->key||
    (int)W(slot,0xa0)!=s->before)return 0;
 int r=cm_write(s,code,(int)W(event,12),W(slot,0x450),W(slot,0x454));
 if(!r)W(event,12)=(u32)s->live_value;return r;
}
static int cm_write_body(ClipMotion *s,u32 code,int now,u32 lo,u32 hi);
/* 1 = handled here (error, or lane only); 0 = recorded, let the turn move the base live.
   exp12 (17 Nov: recording moves the display but the sound "much less"): the model events this write itself
   causes (cm_set_route's D1, lane updates) are ours; seen as a foreign change they ended the take, and the base
   went back on the next tick after every first event. */
__attribute__((noinline)) static int cm_write(ClipMotion *s,u32 code,int now,u32 lo,u32 hi){
 s->live=1;int r=cm_write_body(s,code,now,lo,hi);s->live=0;return r;
}
static int cm_write_body(ClipMotion *s,u32 code,int now,u32 lo,u32 hi){
 int position=0;
 if(!cm_context(s,&position))return 1;
 if(!cm_object(s,s->handle)){s->error=CM_TARGET;return 1;}
 /* WT Position is 0..255 on M4, but its M7 modulation input is normalized. */
 int low=0;extern int drum_motion_range(u32,u32,int*);
 u32 span=drum_motion_range(s->handle,s->key,&low);
 if(!span)span=s->key==0xc9?255:1000;
 if((int)lo!=low||hi!=(u32)low+span||
    (u32)now-(u32)low>span||(u32)s->before-(u32)low>span){s->error=CM_RANGE;return 1;}
 u32 lane=4,route=0,free=3;int depth=0;
 for(u32 i=0;i<3;i++){
  u32 r[3]={0};if(!cm_route(s->handle,s->key,i,r)){if(free==3)free=i;continue;}
  u32 source=r[1]&65535;
  if(source>=9&&source<=12){
   if(!r[0]||(int)r[0]<-1000||(int)r[0]>1000){s->error=CM_ROUTE;return 1;}
   if(lane!=4){s->error=CM_ROUTE;return 1;}
   lane=source-9;route=i;depth=(int)r[0];
  }
 }
 ClipMotionTarget *t=0;
 for(u32 i=0;i<s->count;i++){
  ClipMotionTarget *p=s->targets+i;
  if(p->handle==s->handle&&p->key==s->key)t=p;
  else if(p->lane==lane){s->error=CM_ROUTE;return 1;}
 }
 if(t&&(t->lane!=lane||t->route!=route||t->depth!=depth)){
  s->error=CM_ROUTE;return 1;
 }
 if(!t){
  if(s->count==4){s->error=CM_ASSIGN;return 1;}
  u32 used=0,shared=0;
  if(!cm_inventory(s,&used,&shared)){s->error=CM_ROUTE;return 1;}
  if(lane<4&&(shared>>lane&1)){s->error=CM_ROUTE;return 1;}
  if(lane==4){
   for(lane=0;lane<4&&(used>>lane&1);lane++);
   if(lane==4||free==3){s->error=CM_ASSIGN;return 1;}
   route=free;depth=1000;
  }
  t=s->targets+s->count;cm_zero(t,sizeof(*t));
  t->handle=s->handle;t->key=s->key;t->lane=lane;t->route=route;t->depth=depth;t->base=t->current=s->before;t->code=code;
  t->latch_pos=~0u;
  t->source=NFN(0x081322f6,int(*)(void*,u32*,u32,u32))(MODEL,&s->sequence,lane,(u32)position);
 }
 int divisor=depth*(span==1000?1:(int)span);
 int numerator=(now-s->before)*(span==1000?1000:1000000)+t->remainder;
 int value=t->source+numerator/divisor;
 if(value<-1000||value>1000){s->error=CM_RANGE;return 1;}
 int created=0;
 if(free==route){
  if(!cm_send_room(s)){s->error=CM_ROUTE;return 1;}
  void *node=0,*object=cm_object(s,s->handle),*record=0;
  if(!object){s->error=CM_ROUTE;return 1;}
  if(!s->snapshot){NFN(0x081338dc,void(*)(void*,u32*))(MODEL,&s->sequence);s->snapshot=1;}
  if(!NFN(0x0812ea72,int(*)(void*,u32,void**,int))((void*)s->tree,s->sequence,&node,1)||!node||
     !NFN(0x0812e7dc,int(*)(void*,u32,void*,void**))((void*)s->tree,1,object,&record)||!record){
   s->error=CM_MEMORY;return 1;
  }
  /* Preallocate the native record so its setter cannot dereference a failed
   * route allocation. It finds this exact key/slot and publishes normally. */
  H(record,0x12)=(u16)s->key;H(record,0x14)=(u16)route;
  cm_set_route(s->handle,s->key,route,lane+9,depth);
  u32 r[3]={0};
  if(!cm_route(s->handle,s->key,route,r)||(r[1]&65535)!=lane+9||(int)r[0]!=depth){
   cm_set_route(s->handle,s->key,route,0,0);
   s->error=CM_ROUTE;return 1;
  }
  created=1;
 }
 if(t->latch_pos!=(u32)position){t->latch_pos=(u32)position;t->latch=NFN(0x081322f6,int(*)(void*,u32*,u32,u32))(MODEL,&s->sequence,lane,(u32)position);}
 NFN(0x0813706c,void(*)(void*,u32*,u32,u32,int,u32))(MODEL,&s->sequence,lane,(u32)position,(int)value,!s->snapshot);
 void *node=0;
 if(!NFN(0x0812ea72,int(*)(void*,u32,void**,int))((void*)W(MODEL,0),s->sequence,&node,0)||
    !node||!B(node,0x80a+lane)||
    NFN(0x081322f6,int(*)(void*,u32*,u32,u32))(MODEL,&s->sequence,lane,(u32)position)!=(int)value){
  if(created)cm_set_route(s->handle,s->key,route,0,0);
  s->error=CM_MEMORY;return 1;
 }
 if(t==s->targets+s->count)s->count++;
 /* exp13 (18 Nov: recorded Motion sounds stepped): a lane Motion assigns plays with Slide on (native setter, as the lane view's Slide toggle) */
 if(created&&!B(node,0x80e + lane))NFN(0x0813674e,void(*)(void*,u32*,u32,u32))(MODEL,&s->sequence,lane,1u);
 t->remainder=numerator%divisor;t->source=value;t->current+=now-s->before;
 /* the live base: the knob minus the automation the engine already applies at this step */
 int live=t->current-(int)(((long long)t->latch*divisor)/(span==1000?1000:1000000));
 s->live_value=live<low?low:live>low+(int)span?low+(int)span:live;
 if(code==NEV(0xd0)){s->echo=1;s->before=s->live_value;}
 s->snapshot=1;s->error=CM_OK;
 t->live=1;return 0;
}
/* exp11: a macro turn on a target: 0 Motion off (post as always), 1 recorded (post live), 2 not posted. */
__attribute__((noinline)) static int cm_macro(ClipMotion *s,u32 h,u32 key,int before,int now,u32 lo,u32 hi,u32 code){
 if(!s||!s->enabled)return 0;
 if(!cm_supported(h,key)){s->error=CM_TARGET;return 2;}
 s->pending=s->echo=0;s->handle=h;s->key=key;s->before=before;s->time=cm_now();
 return cm_write(s,code,now,lo,hi)?2:1;
}
void ui_commit(void);
/* UI tick: the first wrap of a take ends live monitoring; queued bases go back. */
__attribute__((noinline)) static void cm_tick(ClipMotion *s,u32 position){
 (void)position;if(s->count&&cm_now()-s->time>300u)cm_end(s); /* exp12: the take ends when the hand rests */
 for(u32 i=0;i<s->nrestore;i++){ClipMotionRestore *r=s->restore+i;u32 ev[5]={r->code,r->handle,r->key,(u32)r->base,0};
  s->live=1;NFN(0x081403ec,int(*)(void*,void*))(MODEL,ev);s->live=0;}
 if(s->nrestore){s->nrestore=0;ui_commit();}
}
static int cm_get(ClipMotion *s,void *handle,u32 key,void *out){
 if(!s||!s->enabled||!handle||!out)return 0;
 for(u32 i=0;i<s->count;i++){
  ClipMotionTarget *t=s->targets+i;
  if(t->handle==W(handle,0)&&t->key==key){
   int position=0;if(!cm_context(s,&position))return 0;
   W(out,0)=(u32)t->current;return 1;
  }
 }
 return 0;
}
static const char *cm_label(ClipMotion *s){
 if(!s||!s->error)return "Motion";
 static const char *const errors[]={"Motion","Select clip","Clip changed","Play clip","No free A-D","Check route","Motion range","Motion memory","Not a motion target"};
 return s->error<=CM_TARGET?errors[s->error]:"Motion";
}
#endif

/* Playground SD-card extension: the Drummer (exp28, exp29, exp31). Design: docs/drummer/DESIGN.md (approved; exp31:
 * /tmp/exp31/PLAN.md, hardware video of exp30); engine: tools/drummer/engine (linked into this extension). Every native
 * address is a 1.6.8 address. GPL-3.0-or-later.
 *
 * Resident side (port/ext_ui.c ext_drum, hook 6, one entry with an op code; ops listed there): the SEQ footer button
 * "Drummer" (one-shot tracks, page 27), the step view's tick/paint/events, every M7 record (encoders, arrows), every
 * frame (bar writer), the SEQ burger, the track's save/load (Playground persistence) and (exp29) the Select label.
 *
 * On / Off (exp31): per clip, explicit, in the burger ("Drummer On" / "Drummer Off"), saved with the project. Opening
 * the view turns nothing on. Off: nothing is written, the notes stay as normal notes.
 *
 * View (exp31): the native step view stays underneath (pad selector, footer; the pads play the kit as natively); its 32
 * cells and its encoder row are hidden while the Drummer view is shown and we draw two encoder rows (Up/Down switch
 * them, Left/Right stay native), a status line in plain words ("Bar 3 of 8 . next: variation", "Fill in 2 bars") and
 * ONE bar of 9 lanes across the whole width: the playing bar (bar 1 while stopped), exactly what plays (exp34: no change
 * marks; off-grid hits move their fill inside the fixed box). Burger: Drummer On / Off, Freeze / Unfreeze, Reroll in
 * front of the usual entries. Select = the Drummer memory (Store / Back, hold = overwrite).
 *
 * Clip writer (exp31): the Drummer has its own stable 8-bar phrase (engine), so a clip bar is written only when what it
 * should hold changes (drummer_bar_key + a settings generation; see writer()). Stopped: every bar at once. Playing: a
 * settings change rewrites the rest of the playing bar from the second step after the playhead, then the following
 * bars. Native note edit path (bulk delete + bulk add, as Euclid does) with the Undo gate set, so the maintainer's Undo
 * stays as it was. Drummer notes are normal sixteenths; which ones the Drummer wrote is kept per clip (mark/sum, see
 * Clip); every other note is hand-made: its step is protected for its pad. Pads with a Euclid pattern are left alone.
 * A write that cannot happen yet (grooves still loading) stays due and is tried again every frame.
 * Timing: the engine's offsets (-480..+480 ticks around a step, 960 per step) are clamped to -479..+480, the window
 * in which the native step views (and Euclid) count a note as on that step; notes never before 0 or past the clip.
 * Length: model post D7 {clip, 62, steps}, as the native Step Count encoder (len_set); the length the audio core really
 * loops is read back from the play position's wrap and shown.
 *
 * Grooves: \Drummer\NN_<Style>.bdg, read on the file thread (hook 4) into SDRAM (native bump heap, 96 KB + 40 KB, once
 * per boot when the Drummer is first opened); exp35: five styles (01_Rock .. 05_Soul), each with its own fills. A missing or bad file:
 * the view says so, nothing is written. */
#include "ext_api.h"
#include "ovl.h"
#include "clip_claim.h"
#include "drummer.h"
#define W(p,o) (*(volatile u32*)((u8*)(p)+(o)))
#define H(p,o) (*(volatile u16*)((u8*)(p)+(o)))
#define B(p,o) (*(volatile u8*)((u8*)(p)+(o)))
#define MODEL ((void*)0x30025300u)
#define NOW W((void*)0x3001fe2cu,0)
#define PAGE B(MODEL,0x12c)
#define SHM W((void*)0x3000f65cu,0)
#define GATE (*(volatile u32*)0x3800fffcu)
#define GATE_ON 0x574d5244u
#define STEP_LEN 960u   /* exp29: Drummer notes are normal sixteenths */
#define POST NFN(0x08141ea4,int(*)(void*,void*))   /* model post (1.6.1 081403EC, ui_post) */
#define ACC_PUSH NFN(0x08174454,void(*)(void*,int,u32))
#define ACC_FACTOR NFN(0x08174470,int(*)(void*))
#define ACC_CLOCK W((void*)0x300378f8u,0)
/* root header (300366E8) action widget of footer slot 5 (Select); +B0 = pressed. exp31: exp29/30 read 300380A0 + ...,
   which is no widget (always 0): holding Store never stored - found by the A7 test, which holds the button. */
#define SELECT_BTN ((u8*)0x300366e8u+0x564u+5u*0xd0u)
#define SELECT_TAB ((u8*)0x300366e8u+0xa44u+5u*0xd0u) /* exp31: Store / Back is drawn with the plain tab widget of slot 5 */
#define F_OPEN NFN(0x081204b4,u32(*)(void*,const char*,u32))
#define F_READ NFN(0x081207d0,u32(*)(void*,void*,u32,u32*))
#define F_CLOSE NFN(0x08120ce0,u32(*)(void*))
#define SNPRINTF NFN(0x081890fa,int(*)(char*,u32,const char*,...))
#define ALLOC NFN(0x08104db4,u32(*)(u32))
#define FILL NFN(0x08168d62,void(*)(void*,u32,void*))
#define COLOUR NFN(0x08142a04,u32(*)(u32))
#define GETP NFN(0x08134a70,int(*)(void*,void*,u32,void*))
#define CHILD NFN(0x08134d76,int(*)(void*,void*,u32,void*))
#define TYPE NFN(0x08135490,u32(*)(void*,void*))
#define STRING NFN(0x08134d6a,int(*)(void*,void*,u32,void*))
#define TRACK NFN(0x08134dbc,int(*)(void*,u32,u32*))
#define N_READ NFN(0x0810d590,int(*)(void*,u32,void*))
#define N_ADD NFN(0x0810d446,void(*)(void*,void*))
#define N_EMPTY NFN(0x0810d43c,void(*)(void*))
#define N_NODE NFN(0x0812eedc,int(*)(void*,u32,void*))
#define N_ID NFN(0x0812ef64,u32(*)(void*,u32,void*))
#define N_BULK_ADD NFN(0x08137adc,void(*)(void*,void*,void*))
#define N_BULK_DEL NFN(0x081386b0,void(*)(void*,void*,void*))
#define N_REFRESH NFN(0x081753d2,void(*)(void*,void*))
#define L_CTOR NFN(0x08180940,void(*)(void*))
#define L_FONT NFN(0x08180990,void(*)(void*,u32))
#define L_TEXT NFN(0x081809de,void(*)(void*,const char*))
#define L_PAINT NFN(0x081805c8,void(*)(void*,void*,void*))
#define HIDE NFN(0x081456b6,void(*)(void*,u32))
#define X_ATTR NFN(0x08109fac,void*(*)(void*,const char*))
#define X_SET NFN(0x0810985e,void(*)(void*,u32))
#define X_CHILD NFN(0x08109538,void*(*)(void*,const char*))
#define X_FIND NFN(0x08109f34,void*(*)(void*,const char*))
#define X_GET NFN(0x08109836,int(*)(void*,void*))
u32 ui_key(u32); /* resident (kick_ui.c): the handle a track's settings are kept under (save copies) */
int live_lanes(u32 seq,u32 owner,void *pads,u8 *pitch,u32 *mel,u32 *step); /* resident Euclid record of a clip */
void pg_text(void*,u32,int,int,int,const char*,u32);

/* ---- state ---------------------------------------------------------------------------------------------------- */
#define CLIPS 16
#define MAXSTEP 256
#define MAXBAR 16
/* exp31: what each clip bar was last written as: ka[b] = steps below split[b], kb[b] = steps from split[b] on, each
 * 0 (never / unknown) or 0x8000 | settings generation << 8 | drummer_bar_key of the bar it was written for.
 * A bar whose key is still right is not written again. */
/* exp36 (29 Nov 2026, "Bento_Drummer_Clip_Workflow"): the clip is written ONCE (every bar, Variation across the bars,
   the fill in the last bar) and then loops as it is; outside the Drummer it is an ordinary clip. It is rewritten only
   when a Drummer parameter is turned (due = 1 until every bar holds what it should); the native Undo snapshot is taken
   when such a rewrite starts. The mark / sum bookkeeping of exp29..35 (hand-edited steps protected) is gone: a rewrite
   replaces the clip's notes (Euclid pads stay). seq = the clip object the state belongs to: resolved fresh every frame,
   another object in the row (deleted and made again, Undo) starts the state of that row afresh without writing. */
typedef struct {u32 owner,seq,row,on,stamp,len,playing,gone,gen,heard,resent,pend;int pass,lastpos,showbar,key;drummer_state s;
 u8 mem_on,mem_back,mem_style,ever,due,ask,mine,leave,wrote;u32 wlen,mem[5],sum,pend_code;int pend_k,pend_v;u16 ka[MAXBAR],kb[MAXBAR],headk;u8 split[MAXBAR];} Clip;
typedef struct {u32 owner;u8 style,used;} Track;
/* exp33 (plan A11): the per-clip state, the label objects and the writer's work lists live in SDRAM (native bump
   heap, one allocation on the UI thread when the extension first runs), so the 64 KB extension window has room for code.
   No room: the Drummer stays off (footer as without it, nothing written, nothing drawn). */
static Clip *clips;
static Track tracks[8];
static u32 view_on,row_sel,seen_hash,seen_step,seen_on,full_req,head_x,mem_state,off_hint;
static int acc[8];static u32 hist[8][17];
static u32 sel_down,sel_t,sel_held;
static int8_t role_of_pad[16];static u32 kit_owner,kit_at;
static drummer_state kit;                     /* pad_of_role of the shown track's kit */
static u8 *style_buf,*fill_buf;static u32 want_style=0xff,have_style=0xff,want_fill=0xff,have_fill=0xff,load_err;
static drummer_file style_file,fill_file;
static u32 *temp;                              /* native note container (0x3004 bytes) */
static drummer_hit *hits;
#define LABELS 56
#define MAXDEL 256
static u8 (*labels)[0xa0];
static u32 *dels,*addl,*temp2;static u8 *used;   /* write_bar: old notes of the bar part, notes to add, delete list */
static char tbuf[48];
/* exp35 (plan item 3): the v5 library - five styles, files numbered 01..05 (exp28..34: 13 styles, 01..13; the
   cards of exp34 carried 01_Rock, 02_Funk, 05_Hip-hop, 06_Soul, 10_Pop of them in use). Every style has its own fills.
   Saved projects: bento_drum_style and the memory's style are stored as NEW_STYLE | index (bit 7) from exp35 on; a value
   without bit 7 is an exp28..34 index (0..12) and is mapped by old_style: Rock, Funk, Hip-hop, Soul and Pop keep their
   style, every style that is gone (Latin, Jazz, New Orleans, Afrobeat, Afro-Cuban, Reggae, Punk, Dance) becomes Rock;
   anything else is Rock. exp34 reads an exp35 value as an unknown style (Rock) and keeps every other setting. A groove
   number past the new style's list is set to its first groove when the bar is made (write_bar). */
#define STYLES 6 /* exp37: 6 = "User" (\\Drummer\\06_User.bdg, written by Save as Groove) */
#define NEW_STYLE 0x80u
static const char *const style_names[STYLES]={"Rock","Funk","Pop","Hip-hop","Soul","User"};
static const char *const style_files[STYLES]={"\\Playground\\Drummer\\01_Rock.bdg","\\Playground\\Drummer\\02_Funk.bdg","\\Playground\\Drummer\\03_Pop.bdg",
 "\\Playground\\Drummer\\04_Hip-hop.bdg","\\Playground\\Drummer\\05_Soul.bdg","\\Playground\\Drummer\\06_User.bdg"};
static u32 old_style(u32 v){static const u8 map[13]={0,1,0,0,3,4,0,0,0,2,0,0,0};return v&NEW_STYLE?((v&0x7fu)<STYLES?v&0x7fu:0u):v<13?map[v]:0u;}
#define STYLE_MAX 98304u
#define FILL_MAX 41984u
static u32 fill_style(u32 st){return st;}   /* exp35: every v5 style has its own fills (exp28..34: Afrobeat / Dance took Funk's) */
static void stale(Clip *c){for(u32 b=0;b<MAXBAR;b++){c->ka[b]=c->kb[b]=0;c->split[b]=0;}}
/* a setting (or the style, the seed) changed: every bar is due again */
#define SNAPSHOT NFN(0x08134d38,void(*)(void*,u32*))   /* native Undo snapshot of a clip (the one bulk delete 081386B0 takes) */
static u32 note_count(u32 seq);
static u32 seq_of(u32 owner,u32 row);
/* exp36: a rewrite of the whole clip starts: the native Undo snapshot of the clip as it is now (one per rewrite; the
   writer's own bulk deletes skip theirs through the Undo gate) */
static void due(Clip *c){c->wrote=1;if(c->due)return;c->due=1;u32 seq=seq_of(c->owner,c->row);if(seq&&note_count(seq))SNAPSHOT(MODEL,&seq);}
static u32 clip_sum(u32 seq);static int claim(Clip *c);static void pending(Clip *c);
static void changed(Clip *c){c->gen++;c->stamp=NOW;full_req=1;if(c->on)due(c);}

static Track *track_of(u32 owner,int make){
 for(u32 i=0;i<8;i++)if(tracks[i].used&&tracks[i].owner==owner)return &tracks[i];
 if(!make)return 0;for(u32 i=0;i<8;i++)if(!tracks[i].used){tracks[i].used=1;tracks[i].owner=owner;tracks[i].style=0;return &tracks[i];}
 tracks[0].owner=owner;tracks[0].style=0;return &tracks[0];
}
static Clip *clip_of(u32 owner,u32 row,int make){
 Clip *f=0;for(u32 i=0;i<CLIPS;i++){if(clips[i].owner==owner&&clips[i].row==row&&clips[i].owner)return &clips[i];if(!clips[i].owner&&!f)f=&clips[i];}
 if(!make)return 0;if(!f)for(u32 i=0;i<CLIPS;i++)if(!clips[i].on){f=&clips[i];break;} /* exp31: full: a clip whose Drummer is off goes first */
 if(!f)f=&clips[CLIPS-1];
 for(u32 i=0;i<sizeof(*f)/4;i++)((u32*)f)[i]=0;f->owner=owner;f->row=row;f->lastpos=-1;f->pend_k=-1;drummer_state_init(&f->s,owner*2654435761u^row*40503u^NOW);
 f->s.ghosts=50;f->s.humanize=80;f->s.variation=25; /* exp33 (A7): defaults of a new Drummer clip */
 f->s.fill=2; /* exp36 (mockup v3b): a fill every 8 bars = the last bar of the 8-bar Drummer clip */
 track_of(owner,1);return f;
}
static u32 row_of(u32 seq){u32 r=99;GETP(MODEL,&seq,0x73,&r);return r;}
static u32 steps_of(u32 seq){u32 n=0;GETP(MODEL,&seq,0x62,&n);return n>256?256:n;}
static u32 seq_of(u32 owner,u32 row){u32 c=0;for(u32 i=0;i<256&&CHILD(MODEL,&owner,i,&c);i++)if(TYPE(MODEL,&c)==0x18&&row_of(c)==row)return c;return 0;}
static void *view(void){return view_on&&PAGE==0x27?(void*)view_on:0;}
static Clip *shown(void){void *v=view();if(!v)return 0;u32 seq=W(v,0x113e4),owner=W(v,0x113e8);return clip_of(owner,row_of(seq),1);}

#define POS NFN(0x081336b0,int(*)(void*,u32,int*,int*))
/* exp29 (exp28 on hardware: no playhead, the Drummer rewrote the playing bar): exp28 waited for M7 record 8E, but
 * 8E is Record+Play (stock 08139500; test_device168 cue_and_record), so plain PLAY never set it. The play position is
 * now read exactly as the native step view's tick (0815EED8) reads its playhead: 081336B0(MODEL, track index, &row, 0)
 * -> the M7 play record (shared +4888 + 16 x track: step, playing row); playing = step >= 0 and row = this clip's row.
 * The track index of the shown clip is the view's own (+113EC, the value the native passes); other clips: the index
 * whose track handle (08134DBC) is the clip's owner. */
static int track_index(u32 owner){void *v=view_on?(void*)view_on:0;if(v&&W(v,0x113e8)==owner&&W(v,0x113ec)<8)return (int)W(v,0x113ec);
 for(u32 t=0;t<8;t++){u32 h=0;if(TRACK(MODEL,t,&h)&&h==owner)return (int)t;}return -1;}
static int play_pos(u32 owner,u32 row){int t=track_index(owner);if(t<0||!SHM)return -1;int r=-1,q=-1,p=POS(MODEL,(u32)t,&r,&q);
 return p>=0&&r==(int)row?p:-1;}

/* ---- kit roles from the pad sample names (cell of pad p = child of type 1/2 with 73 = p, its file = next child) -- */
static void kit_scan(u32 owner){
 static char path[256];char names[16][24];const char *ptr[16];u32 c=0,f=0;
 for(u32 p=0;p<16;p++){names[p][0]=0;ptr[p]=0;}
 for(u32 i=0;i<128&&CHILD(MODEL,&owner,i,&c);i++){
  u32 t=TYPE(MODEL,&c),p=99;if(t!=1&&t!=2)continue;GETP(MODEL,&c,0x73,&p);if(p>15)continue;
  if(!CHILD(MODEL,&owner,i+1,&f)||TYPE(MODEL,&f)!=5)continue;path[0]=0;STRING(MODEL,&f,0x81,path);
  u32 s=0;for(u32 k=0;path[k];k++)if(path[k]=='\\'||path[k]=='/')s=k+1;
  u32 k=0;for(;k<23&&path[s+k];k++)names[p][k]=path[s+k];names[p][k]=0;ptr[p]=names[p];
 }
 int n=drummer_kit_roles(ptr,kit.pad_of_role,role_of_pad);
 if(n<2){ /* no names: the paired 1010 layout (DESIGN.md stock kit survey) */
  static const int8_t paired[DR_NROLES]={0,2,4,8,10,14,14,15,12,13,-1};
  for(u32 r=0;r<DR_NROLES;r++)kit.pad_of_role[r]=paired[r];for(u32 p=0;p<16;p++)role_of_pad[p]=-1;
  for(u32 r=0;r<DR_NROLES;r++)if(paired[r]>=0&&role_of_pad[paired[r]]<0)role_of_pad[paired[r]]=(int8_t)r;
 }
 kit_owner=owner;kit_at=NOW;
}

/* ---- grooves (file thread) ------------------------------------------------------------------------------------ */
static int read_file(const char *name,u8 *buf,u32 max,u32 *size){
 u32 fil[22],got=0;for(u32 i=0;i<22;i++)fil[i]=0;
 if(F_OPEN(fil,name,1u))return -1;u32 n=fil[4];if(fil[5]||n>max){F_CLOSE(fil);return -2;}
 for(u32 o=0;o<n;o+=got){u32 k=n-o>512u?512u:n-o;if(F_READ(fil,buf+o,k,&got)||got!=k){F_CLOSE(fil);return -3;}}
 F_CLOSE(fil);*size=n;return 0;
}
static void groove_poll(void);
void drum_poll(void){
 groove_poll();
 if(!style_buf||!fill_buf)return;
 u32 w=want_style;
 if(w<STYLES&&w!=have_style){u32 n=0;have_style=0xfe;int r=read_file(style_files[w],style_buf,STYLE_MAX,&n);
  if(!r)r=drummer_parse(&style_file,style_buf,n);load_err=r?(u32)(-r)|w<<8:0;__asm__ volatile("dmb":::"memory");have_style=r?0xfd:w;}
 w=want_fill;
 if(w<STYLES&&w!=have_fill){u32 n=0;have_fill=0xfe;int r=read_file(style_files[w],fill_buf,FILL_MAX,&n);
  if(!r)r=drummer_parse(&fill_file,fill_buf,n);__asm__ volatile("dmb":::"memory");have_fill=r?0xfd:w;}
}
/* the native bump allocator (08104DB4) has no failure return (it stops the firmware): check the room first */
#define HEAP_PTR W((void*)0x3000004cu,0)
#define HEAP_END W((void*)0x30000048u,0)
static void *alloc(u32 n){n=(n+31u)&~31u;u32 p=HEAP_PTR;if(!p||p+n<p||p+n>HEAP_END)return 0;return (void*)ALLOC(n);}
static int mem_ok(void){
 if(clips)return 1;if(mem_state)return 0;mem_state=1;
 u32 a=sizeof(Clip)*CLIPS,b=LABELS*0xa0u,h=96u*sizeof(drummer_hit),dl=MAXDEL*24u,n=a+b+h+2u*dl+0x3004u+MAXDEL+64u;
 u8 *m=(u8*)alloc(n);if(!m)return 0;for(u32 i=0;i<n;i++)m[i]=0;
 labels=(u8(*)[0xa0])m;m+=b;dels=(u32*)m;m+=dl;addl=(u32*)m;m+=dl;temp2=(u32*)m;m+=0x3004u+28u;used=m;m+=MAXDEL;
 hits=(drummer_hit*)(((u32)m+3u)&~3u);m=(u8*)hits+h+4u;clips=(Clip*)(((u32)m+3u)&~3u);return 1;
}
static int ready(u32 st){
 if(!style_buf){if(mem_state&2u)return 0;u8 *a=(u8*)alloc(STYLE_MAX+FILL_MAX+0x3004u);if(!a){mem_state|=2u;return 0;}
  style_buf=a;fill_buf=a+STYLE_MAX;temp=(u32*)(a+STYLE_MAX+FILL_MAX);}
 want_style=st;u32 fs=fill_style(st);if(fs!=st)want_fill=fs;
 return style_buf&&have_style==st&&(fs==st||have_fill==fs);
}

/* ---- clip writer ---------------------------------------------------------------------------------------------- */
static int clamp(int x,int lo,int hi){return x<lo?lo:x>hi?hi:x;}
static u32 step_of(int tm){return (u32)(tm+479)/960u;}   /* tm >= 0: the step whose window -479..+480 holds it */
/* A clip whose length changed: what its bars hold is not known any more (written again at the next rewrite) */
static void follow_length(Clip *c,u32 steps){
 if(c->len!=steps){for(u32 b=c->len/16u;b<MAXBAR;b++){c->ka[b]=c->kb[b]=0;c->split[b]=0;}c->heard=0;c->resent=0;}
 c->len=steps;
}
/* Write steps from..to-1 of bar `bar` (0-based in the clip) as the played bar with index `index` (the phrase and the
   fills count over playback). Returns 1 when the bar part is now what the Drummer wants, 0 when nothing could be done
   yet (grooves not loaded, no clip): exp31 - the caller keeps the bar due and tries again (exp30 dropped the write, so
   the view stayed empty while stopped and the first bar after Play was silent).
   exp33 (plan A1: turning a Drummer encoder while playing went silent, sometimes for long): the audio core keeps
   each clip's notes in a time-sorted list with a play cursor (M7 08096CA0 add, 08096AC0 insert, 08096980 remove; the
   renderer 08060D8C only moves the cursor forward until the loop restarts). A note inserted at the cursor's own place,
   i.e. earlier than every note still to play, counts as already played (insert: cursor >= place -> cursor + 1; append
   with the cursor at the end -> cursor = new end). exp28..32 deleted the bar part first and then added the new notes:
   with the notes ahead gone, every new note landed at the cursor and was skipped - the rest of the bar and every bar
   rewritten after it stayed silent until the clip looped (for a long clip: up to its whole length). Now:
   - the new notes go in first and the old ones go afterwards, so the old notes still waiting are the anchor in front of
     them (a new note is heard if it is not earlier than the first note still to play: `first`, notes at/after `ahead`);
   - an unchanged note stays untouched; a note that would land in front of that anchor replaces an old note of its step
     in place (same id and time: the audio core overwrites it where it is, M7 08096D40), so its step never goes empty;
   - ahead < 0 (stopped): nothing plays, the order does not matter. */
/* exp36 Follow: the source track's notes in the bar being made, as a 16-step mask (its clip in the same row, else
   its first clip; 960 ticks a step, i.e. a clip on the 1/16 grid; a shorter source clip repeats). 0 = Follow Off or no notes. */
static u16 follow_mask(Clip *c,u32 bar){
 u32 f=c->s.follow;if(!f||f>8)return 0;u32 h=0;if(!TRACK(MODEL,f-1u,&h)||!h||h==c->owner)return 0;
 u32 seq=seq_of(h,c->row);for(u32 r=0;!seq&&r<16;r++)seq=seq_of(h,r);if(!seq)return 0;
 u32 sb=steps_of(seq)/16u;if(!sb)sb=1;u32 b=bar%sb,e[6];u16 m=0;
 void *root=(void*)W(MODEL,0),*node=0;if(!root||!N_NODE(root,seq,&node)||!node)return 0;void *notes=(u8*)node+12;u32 n=W(notes,0x3000);if(n>511)return 0;
 for(u32 i=0;i<n;i++){if(!N_READ(notes,i,e))continue;int tm=(int)e[1];if(tm<0)continue;u32 S=step_of(tm);if(S/16u==b)m|=(u16)(1u<<(S&15u));}
 return m;
}
/* Write steps from..to-1 of bar `bar` (0-based in the clip); exp36: `index` is the clip bar (the clip loops as written).
   Returns 1 when the bar part is now what the Drummer wants, 0 when nothing could be done yet (grooves not loaded, no
   clip): the caller keeps the bar due and tries again.
   exp33 (plan A1): the audio core keeps each clip's notes in a time-sorted list with a play cursor (M7 08096CA0
   add, 08096AC0 insert, 08096980 remove; the renderer 08060D8C only moves the cursor forward until the loop restarts). A
   note inserted at the cursor's own place, i.e. earlier than every note still to play, counts as already played. So:
   - the new notes go in first and the old ones go afterwards, so the old notes still waiting are the anchor in front of
     them (a new note is heard if it is not earlier than the first note still to play: `first`, notes at/after `ahead`);
   - an unchanged note stays untouched; a note that would land in front of that anchor replaces an old note of its step
     in place (same id and time: the audio core overwrites it where it is, M7 08096D40), so its step never goes empty;
   - ahead < 0 (stopped): nothing plays, the order does not matter.
   exp36: every note of the bar part is the old content (the clip is rewritten as a whole), except the notes of pads with
   a Euclid pattern, which stay. */
static int write_bar(Clip *c,u32 bar,u32 index,u32 from,u32 to,int ahead){
 Track *t=track_of(c->owner,0);if(!t||!ready(t->style)||!temp)return 0;
 u32 seq=seq_of(c->owner,c->row);if(!seq)return 0;
 u32 steps=steps_of(seq);if(steps<16)return 0;u32 bars=steps/16u;if(bar>=bars||from>=to||to>16u)return 1;follow_length(c,steps);
 c->s.loop_bars=(u8)(bars>255u?255u:bars);
 void *root=(void*)W(MODEL,0),*node=0;if(!root||!N_NODE(root,seq,&node)||!node)return 0;
 void *notes=(u8*)node+12;u32 count=W(notes,0x3000);if(count>511)return 0;
 if(kit_owner!=c->owner||NOW-kit_at>3000u)kit_scan(c->owner);
 for(u32 r=0;r<DR_NROLES;r++)c->s.pad_of_role[r]=kit.pad_of_role[r];
 for(u32 p=0;p<16;p++)c->s.protect[p]=0;
 {u32 pads[32];u32 m=0,st=0;u8 pitch[16];if(live_lanes(seq,c->owner,pads,pitch,&m,&st))
   for(u32 p=0;p<16;p++)if(pads[2*p]>>25&3u)c->s.protect[p]=0xffffu;} /* Euclid pads (enabled or native pattern) */
 c->s.follow_mask=follow_mask(c,bar);
 u32 S0=bar*16u,Sa=S0+from,Sb=S0+to;int lo=(int)Sa*960-479,hi=(int)Sb*960-479,first=0x7fffffff;u32 e[6],nd=0;
 /* 1: the old notes of these steps (every note but a Euclid pad's) */
 for(u32 i=0;i<count;i++){if(!N_READ(notes,i,e)||B(e,0)!=1)continue;int tm=(int)e[1];
  if(ahead>=0&&tm>=ahead&&tm<first)first=tm;   /* the first note still to play (any note of the clip) */
  if(tm<lo||tm>=hi||tm<0)continue;
  u32 pad=H(e,2),S=step_of(tm);if(pad>15||S<Sa||S>=Sb||c->s.protect[pad]==0xffffu)continue;
  if(nd<MAXDEL){for(u32 k=0;k<6;k++)dels[nd*6+k]=e[k];used[nd++]=0;}}
 if(c->s.groove>=style_file.groove_count)c->s.groove=0; /* exp35: a groove number from another library (old project) */
 int n=drummer_next_bar(&c->s,&style_file,0,index,(u16)bars,hits,96);
 /* 2: the notes to write (a[3] = 0: a new note, else the id of the old note it replaces in place) */
 u32 na=0,fresh=0;
 for(int i=0;i<n&&na<MAXDEL;i++){
  drummer_hit *h=&hits[i];if(h->pad>15||h->step<from||h->step>=to||c->s.protect[h->pad]>>h->step&1u)continue;
  u32 S=S0+h->step;int tm=(int)S*960+clamp(h->tick,-479,480);tm=clamp(tm,0,(int)steps*960-1);S=step_of(tm);
  u32 len=STEP_LEN;if((u32)tm+len>steps*960u)len=steps*960u-(u32)tm;
  u32 j=MAXDEL,keep=0,id=0;int front=ahead>=0&&tm>=ahead&&tm<first;
  for(u32 k=0;k<nd;k++)if(!used[k]&&H(dels+k*6,2)==h->pad&&step_of((int)dels[k*6+1])==S){j=k;break;}
  if(front&&j==MAXDEL)for(u32 k=0;k<nd;k++)if(!used[k]&&step_of((int)dels[k*6+1])==S){j=k;break;}
  if(j<MAXDEL){u32 *o=dels+j*6;int ot=(int)o[1];
   if(ot==tm&&o[2]==len&&H(o,18)==h->vel&&H(o,2)==h->pad){used[j]=1;keep=1;}          /* unchanged: stays as it is */
   else if(ot==tm||front){used[j]=1;id=o[3];tm=ot;                                    /* in place, at the old time */
    len=STEP_LEN;if((u32)tm+len>steps*960u)len=steps*960u-(u32)tm;}}
  if(!keep){u32 *a=addl+na*6;a[0]=1u|(u32)h->pad<<16;a[1]=(u32)tm;a[2]=len;a[3]=id;a[4]=(u32)h->vel<<16;a[5]=0;na++;fresh+=!id;}
 }
 u32 del=0;N_EMPTY(temp2);for(u32 k=0;k<nd;k++)if(!used[k]){N_ADD(temp2,dels+k*6);del++;}
 /* 3: new notes first, then the old ones go (no room for both in the native container: the old order) */
 notes_commit(seq,notes,addl,na,temp,temp2,del,fresh);   /* exp41: the shared write step (clip_claim.c), same order as before */
 full_req=1;return 1;
}
static u32 note_count(u32 seq){void *root=(void*)W(MODEL,0),*node=0;return seq&&root&&N_NODE(root,seq,&node)&&node?W((u8*)node+12,0x3000):0u;}
static u32 want(Clip *c,u32 index){return 0x8000u|(c->gen&0x7fu)<<8|(drummer_bar_key(&c->s,index)&0xffu);}
/* steps from..15 of bar b were written as k */
static void wrote_tail(Clip *c,u32 b,u32 from,u32 k){
 u32 sp=c->split[b],a=c->ka[b],o=c->kb[b];
 c->ka[b]=(u16)(!from?k:sp>=from?(sp?a:o):!sp||a==o?o:0u);c->kb[b]=(u16)k;c->split[b]=(u8)(c->ka[b]==k?0u:from);
}
/* steps 0..to-1 of bar b were written as k */
static void wrote_head(Clip *c,u32 b,u32 to,u32 k){
 u32 sp=c->split[b],a=c->ka[b],o=c->kb[b];
 c->kb[b]=(u16)(sp<=to?o:a==o?o:0u);c->ka[b]=(u16)k;c->split[b]=(u8)(c->kb[b]==k?0u:to);
}
static int whole(Clip *c,u32 b,u32 k){return !c->split[b]&&c->kb[b]==k;}
static int all_whole(Clip *c,u32 bars){for(u32 b=0;b<bars;b++)if(!whole(c,b,want(c,b)))return 0;return 1;}
/* exp36: the clip is written once as a whole and then loops as it is; the writer runs only while a rewrite is
   due (a Drummer parameter was turned, On, Overwrite). One write per frame at most:
   Stopped: every bar of the clip (bar b = bar b of the Drummer's phrase, the fill in the clip's last bar), 300 ms after
   the last change.
   Playing, immediate: the rest of the playing bar from the second step after the playhead (no step that has started or
   is about to start is touched: no doubled hits, no gap), then the following bars, nearest first; a one-bar clip also
   gets the steps the playhead has passed rewritten in its last beat. When every bar holds what it should the rewrite
   is done (due = 0) and nothing is written until the next change.
   The clip object is resolved fresh every frame (exp36 bug 7: exp34/35 kept the handle of a clip that had been deleted in
   Launch and wrote nothing into the new one); another object in the row = a new clip: its write state starts afresh. */
static void writer(void){
 u32 budget=1;
 for(u32 i=0;i<CLIPS;i++){Clip *c=&clips[i];if(!c->owner||!c->on)continue;
  u32 seq=seq_of(c->owner,c->row);
  if(seq!=c->seq){if(c->seq){stale(c);c->len=0;c->wlen=0;c->heard=0;c->resent=0;c->headk=0;if(!c->ask)c->due=0;c->pend=0;}c->seq=seq;}
  /* exp37: the clip's checksum after a complete Drummer write; leaving the view ends the Drummer once its write is done */
  if(!c->due&&c->wrote&&!c->pend){c->wrote=0;c->sum=clip_sum(seq);}
  if(c->leave&&!c->due&&!c->pend&&!c->wrote){c->leave=0;c->on=0;continue;}
  u32 steps=seq?steps_of(seq):0,bars=steps/16u;if(!bars)continue;
  if(bars>MAXBAR)bars=MAXBAR;
  c->s.loop_bars=(u8)bars;
  {Track *t=track_of(c->owner,0);if(t&&have_style==t->style&&c->s.groove>=style_file.groove_count)c->s.groove=0;} /* exp35: an old project's groove number */
  if(steps!=c->len)follow_length(c,steps);
  if(c->wlen==steps||c->wlen>MAXSTEP)c->wlen=0;
  int pos=play_pos(c->owner,c->row);
  if(pos<0){ /* not playing (3 frames in a row: a single odd read never counts as a stop) */
   if(c->playing&&++c->gone<3)continue;
   c->playing=0;c->pass=0;c->lastpos=-1;c->showbar=0;c->key=0;c->gone=0;c->heard=0;
   if(c->pend){if(c->pend!=steps){u32 e[5]={EV171(0xd7),seq,0x62,c->pend,0};POST(MODEL,e);}c->pend=0;continue;} /* exp34: stopped before the loop */
   if(!c->due||!budget||NOW-c->stamp<300u)continue;
   for(u32 b=0;b<bars;b++){u32 k=want(c,b);if(whole(c,b,k))continue;
    if(write_bar(c,b,b,0,16,-1)){c->ka[b]=c->kb[b]=(u16)k;c->split[b]=0;}budget=0;break;}
   if(all_whole(c,bars)&&!c->pend&&(!c->wlen||c->wlen==steps))c->due=0;
   continue;}
  c->gone=0;c->playing=1;
  if(c->lastpos>=0&&pos<c->lastpos){c->pass++;c->headk=0;
   /* exp34 (item 6): the shortened empty clip has looped with its first bar written: now its real length */
   if(c->pend&&note_count(seq)){if(c->pend!=steps){u32 e[5]={EV171(0xd7),seq,0x62,c->pend,0};POST(MODEL,e);c->resent=c->pend;}c->pend=0;}
   /* A1: the length the audio core really loops (the play position wrapped after a whole bar) */
   if((c->lastpos&15)==15){c->heard=((u32)c->lastpos+1u)/16u;
    if(c->heard!=bars&&c->resent!=steps){c->resent=steps;u32 e[5]={EV171(0xd7),seq,0x62,steps,0};POST(MODEL,e);}}}
  c->lastpos=pos;u32 bar=(u32)pos/16u%bars,p=(u32)pos&15u;c->showbar=(int)bar;c->key=(int)bar;
  if(!c->due||!budget||NOW-c->stamp<80u)continue;
  u32 k=want(c,bar),sp=c->split[bar];int ahead=(int)((u32)pos%(bars*16u)+1u)*960+240; /* exp33: notes from here on are still to play */
  if(!(sp<=p+2u?c->kb[bar]==k:c->ka[bar]==k&&c->kb[bar]==k)&&p<=12u){ /* the rest of the playing bar */
   if(write_bar(c,bar,bar,p+2u,16,ahead))wrote_tail(c,bar,p+2u,k);budget=0;continue;}
  if(bars==1u&&p>=12u){ /* a one-bar clip: its next pass, once, behind the playhead */
   if(c->headk!=k&&!whole(c,0,k)){if(write_bar(c,0,0,0,p,ahead)){wrote_head(c,0,p,k);c->headk=(u16)k;}budget=0;continue;}}
  for(u32 d=1;d<bars;d++){u32 b=(bar+d)%bars;k=want(c,b);if(whole(c,b,k))continue;
   if(write_bar(c,b,b,0,16,ahead)){c->ka[b]=c->kb[b]=(u16)k;c->split[b]=0;}budget=0;break;}
  if(budget&&all_whole(c,bars)&&!c->pend&&(!c->wlen||c->wlen==steps))c->due=0;   /* exp34 pend: the clip gets its real length at the first loop, its bars are still due */
 }
}

/* ---- drawing -------------------------------------------------------------------------------------------------- */
/* exp31 (coordinator: names and values looked almost equally bright): the names here are a darker shade of the
   label grey (shade 11 of colour 6, #757D7C). Every other Playground page uses F6 (#A0AAA9) for names - measured the
   same on the Steps page - so this view is deliberately darker than the rest until the owner decides for all pages. */
#define GREY 0xb6u
#define WHITE 0xf2u
#define LINE 0x53u
#define AMBER 0xfbu   /* the fill part of the status line (the amber of track 5) */
/* exp33 (A8 / A9): empty step boxes clearly visible (brighter grey outline, still subtle); a hit that drops out in
   the next bar is drawn as an outline in its own colour and brightness (no grey fill: grey read as "off") */
#define BOX 0x96u
#define BOX_DIM 0x46u
static void *SURF;
#pragma clang section text=".ovl.drm"   /* exp39: the Drummer view drawing is the overlay OVL_DRM (ovl.c) */
#pragma clang attribute push (__attribute__((target("long-calls"))), apply_to=function)   /* exp39: no long-branch thunks in the slot */
static void box(int x,int top,int w,int h,u32 c){if(w>0&&h>0){int r[4]={x,480-top-h,w,h};FILL(r,c,SURF);}}
static void frame(int x,int top,int w,int h,u32 c){box(x,top,w,1,c);box(x,top+h-1,w,1,c);box(x,top,1,h,c);box(x+w-1,top,1,h,c);}
static void text(void *ctx,u32 i,int x,int top,int w,int h,const char *s,u32 colour,u32 font,u32 align){
 if(i>=LABELS)return;u8 *l=labels[i];if(!W(l,0)){L_CTOR(l);B(l,0x55)=0xff;}
 if(B(l,0x55)!=font)L_FONT(l,font);
 if(B(l,0x53)!=(u8)colour||B(l,0x51)!=(u8)align||W(l,12)!=(u32)w||W(l,16)!=(u32)h)B(l,0x5c)=1;
 B(l,0x53)=(u8)colour;B(l,0x54)=0xf1;B(l,0x56)=1;B(l,0x51)=(u8)align;L_TEXT(l,s);
 int r[4]={x,480-top-h,w,h};W(l,4)=(u32)r[0];W(l,8)=(u32)r[1];W(l,12)=(u32)r[2];W(l,16)=(u32)r[3];L_PAINT(l,ctx,r);
}
#pragma clang attribute pop
#pragma clang section text=""
/* Internal keys (get / set / saved): 0 Style, 1 Groove, 2 Swing, 3 Feel (exp33: removed, always 0), 4 Humanize, 5 Ghosts,
   6 Hat Open, 7 Length, 8 Complex, 9 Loud, 10 Fill, 11 Variation, 12 Half/Dbl, 13 Kick/Snare, 14 Hats, 15 Perc, 16 Fill Amount.
   exp33 (A5 / A6): Feel is gone (Humanize 100 already holds the drummer's own push and drag); Fill Amount has its
   own encoder next to Fill (the tap on Fill and its dots are gone). Row 1: Style Groove Swing Humanize Half/Dbl Ghosts
   Hat Open Length; row 2: Complex Loud Fill Fill Amount Variation Kick/Snare Hats Perc (Ghosts stays above Kick/Snare,
   Hat Open above Hats). */
/* exp36 (29 Nov 2026): row 1 Style . Groove . Swing<>Tempo . Humanize<>Dynamics . Half/Dbl . Ghosts . (empty) . Length;
   row 2 Complex . Loud . Fill . Fill Amount . Variation . Kick/Snare . Hats<>Hat Open . Perc. A tap on a pair cell (two
   dots by its name) switches its encoder to the other value (alt[]); back to the first when the view is left.
   New keys: 17 Dynamics (Drummer, rewrites), 18 Tempo (the project tempo, native key 8C: not a Drummer value). */
#define K_DYN 17u
#define K_TEMPO 18u
#define K_NONE 0xffu
#define NKEYS 19
static const u8 order[16]={0,1,2,4,12,5,K_NONE,7, 8,9,10,16,11,13,14,15};
static const u8 pair_slot[3]={2,3,14},pair_alt[3]={K_TEMPO,K_DYN,6};
static u8 alt[3];
static const char *const key_names[NKEYS]={"Style","Groove","Swing","Feel","Humanize","Ghosts","Hat Open","Length",
 "Complex","Loud","Fill","Variation","Half/Dbl","Kick/Snare","Hats","Perc","Fill Amount","Dynamics","Tempo"};
static int pair_of(u32 k){for(int i=0;i<3;i++)if(pair_slot[i]==(k&15u))return i;return -1;}
static u32 key_of(u32 k){int p=pair_of(k);return p>=0&&alt[p]?pair_alt[p]:order[k&15u];}
#define KEY_BPM 0x8cu
/* the project settings node (BPM 8C, Swing 8F): 08135368(MODEL, &h), as perf_ui.c ui_settings_handle; commit 081322CC */
static u32 settings(void){u32 h=0;return NFN(0x08135368,int(*)(void*,u32*))(MODEL,&h)?h:0;}
static int tempo(void){u32 h=settings(),v=120;if(h)GETP(MODEL,&h,KEY_BPM,&v);return (int)v;}
static const char *const fill_names[8]={"Off","4 bars","8 bars","16 bars","32 bars","64 bars","128 bars","256 bars"};
/* Length stops (as the Bars encoder): 1, 2, 4, 8, 16 bars; 16 bars = 256 steps, the native clip limit, so the
   32 and 64 of the Bars encoder are not possible here. */
#define LEN_STOPS 5
static u32 clip_bars(Clip *c){u32 seq=seq_of(c->owner,c->row);return seq?steps_of(seq)/16u:0;}
static int len_index(Clip *c){u32 b=clip_bars(c);int i=0;while(i<LEN_STOPS-1&&(1u<<(i+1))<=b)i++;return i;}
/* exp31 (on exp30: Length 8 bars shown, one bar kept looping): exp29 posted CF {clip, 62, steps}. The model stores
   that and sends the audio core 3E {CLIP handle, 62, steps, 0} - but the audio core addresses a clip as TRACK handle +
   row (the new-clip announcement and every native clip edit do), and its router (M7 0809F8A0) drops a record whose
   handle it does not know. The native Step Count encoder of the one-shot Seq view posts D7 {clip, 62, steps}
   (traced on stock 1.6.8): the model then sends 3E {track handle, 62, steps, row}. Same post here. */
static void len_set(Clip *c,int i){
 u32 seq=seq_of(c->owner,c->row);if(!seq)return;u32 steps=16u<<i;c->wlen=0;c->pend=0;if(steps==steps_of(seq))return;
 u32 e[5]={EV171(0xd7),seq,0x62,steps,0};POST(MODEL,e);
}
static int get(Clip *c,u32 k){
 drummer_state *s=&c->s;Track *t=track_of(c->owner,1);
 switch(k){case 0:return t->style;case 1:return s->groove;case 2:return s->swing;case 3:return s->feel*100/240;case 4:return s->humanize;
  case 5:return s->ghosts;case 6:return s->hat_open;case 7:return len_index(c);case 8:return s->complex;case 9:return s->loud;case 10:return s->fill;
  case 11:return s->variation;case 12:return s->half_dbl;case 13:return s->kick_snare;case 14:return s->hats;case 15:return s->perc;
  case K_DYN:return s->dynamics;case K_TEMPO:return tempo();default:return s->fill_amt;}
}
static const short lo_[NKEYS]={0,0,50,-100,0,0,-100,0,0,0,0,0,-1,-4,-4,-4,0,0,40},hi_[NKEYS]={STYLES-1,99,75,100,100,100,100,LEN_STOPS-1,100,100,7,100,1,4,4,4,100,100,250};
/* exp29 (every encoder far too slow): values per slow detent (12800 raw units); 0 = a stop control: one item per
   detent, never more in one turn record, no acceleration. The others get the native acceleration (factor 1..6). */
/* exp33 (A2 / A3: "feels like work", Ghosts up much faster than down): native encoder arithmetic. A turn is
   multiplied by the native acceleration (08174454 / 08174470, factor 1..6, the native cells' own functions) and added to
   a raw position; a value takes `units` raw units, as in a native cell: a list (Style, Groove, Length, Fill, Half/Dbl,
   Kick/Snare, Hats, Perc) 12800 like a native list, a number the same share of its range as a native percent control
   (the whole range in 160000 units: 0..100 1600, 0..200 800, Swing 6400; perf_ui.c encoder_fx_delta does the same for
   our wide number cells; exp34: Humanize and Ghosts 0..100 % = 1600). A change needs a whole unit; at an end stop the rest is dropped, so the first detent back
   counts. Up and down are the same arithmetic. */
static const u16 units_[NKEYS]={12800,12800,6400,800,1600,1600,800,12800, 1600,1600,12800,1600,12800,12800,12800,12800, 1600,1600,1600};
static void set(Clip *c,u32 k,int v){
 drummer_state *s=&c->s;int hi=hi_[k];
 if(k==1&&have_style<STYLES)hi=style_file.groove_count-1;
 v=clamp(v,lo_[k],hi);if(v==get(c,k))return;
 switch(k){case 0:track_of(c->owner,1)->style=(u8)v;s->groove=0;for(u32 i=0;i<CLIPS;i++)if(clips[i].owner==c->owner)clips[i].gen++;break; /* the style is the track's */
  case 1:s->groove=(u8)v;break;case 2:s->swing=(u8)v;break;case 3:s->feel=(int16_t)(v*240/100);break;
  case 4:s->humanize=(u8)v;break;case 5:s->ghosts=(u8)v;break;case 6:s->hat_open=(int8_t)v;break;
  case 7:len_set(c,v);changed(c);return; /* exp36: a new length = the whole clip is written again */case 8:s->complex=(u8)v;break;
  case K_DYN:s->dynamics=(u8)v;break;
  case K_TEMPO:{u32 h=settings();if(h){u32 e[5]={EV171(0xcf),h,KEY_BPM,(u32)v,0};POST(MODEL,e);
    /* exp37 (turning Tempo did nothing on the device): CF alone stores the tempo in the settings node and sends the
       audio core 3E {node 9, 8C} only. The native Tracks BPM cell posts CF AND D4 {node, 8C, bpm}; D4 (model 0813B31C)
       sends 3E {FFFFFFFE (global), 8C, bpm} - the tempo the audio core plays by (emulator trace). Both here. */
    u32 g[5]={EV171(0xd4),h,KEY_BPM,(u32)v,0};POST(MODEL,g);NFN(0x081322cc,void(*)(void*))(MODEL);}full_req=1;return;}
  case 9:s->loud=(u8)v;break;case 10:s->fill=(u8)v;break;case 11:s->variation=(u8)v;break;case 12:s->half_dbl=(int8_t)v;break;case 13:s->kick_snare=(int8_t)v;break;
  case 14:s->hats=(int8_t)v;break;case 15:s->perc=(int8_t)v;break;default:s->fill_amt=(u8)v;}
 changed(c);
}
static const char *value_text(Clip *c,u32 k){
 k=key_of(k);if(k==K_NONE)return "";int v=get(c,k);
 if(k==0)return style_names[v<STYLES?v:0];
 if(k==1){static drummer_groove_info gi;if(have_style==track_of(c->owner,1)->style&&!drummer_groove_info_get(&style_file,(unsigned)v,&gi)){for(u32 i=0;i<25;i++)tbuf[i]=gi.name[i];return tbuf;}return "-";}
 if(k==7){u32 b=clip_bars(c);SNPRINTF(tbuf,sizeof(tbuf),b==1?"%d bar":"%d bars",(int)b);return tbuf;}
 if(k==10)return fill_names[v&7];
 if(k==12)return v<0?"1/2x":v>0?"2x":"1x";
 SNPRINTF(tbuf,sizeof(tbuf),k==2||k==4||k==5||k==16||k==K_DYN?"%d%%":(k==3||k==6||(k>=13&&k<=15))&&v>0?"+%d":"%d",v);return tbuf;
}
/* exp35 (plan item 2): the groove's original tempo from the .bdg groove table (u16 at +24, FORMAT.md) next to
   the name of the Groove cell: "Groove" (grey) "140 BPM" (white) on the cell's title line, the groove name below as
   before - the title line has room for both, the value line keeps the whole width for the longest name (14 chars).
   Display only: the project tempo is not changed. 0 = not known (grooves not loaded, no tempo in the file). */
static u32 groove_bpm(Clip *c){
 static drummer_groove_info gi;if(have_style!=track_of(c->owner,1)->style||drummer_groove_info_get(&style_file,c->s.groove,&gi))return 0;
 return gi.bpm>0&&gi.bpm<1000?gi.bpm:0;
}
/* lanes: Kick, Snare, Rim, Hats, Open Hat, Ride, Crash, Toms, Perc */
static const u8 lane_role[9]={DR_KICK,DR_SNARE,DR_RIM,DR_CH,DR_OH,DR_RIDE,DR_CRASH,DR_TOM_LO,DR_PERC};
static const char *const lane_name[9]={"Kick","Snare","Rim","Hats","Open Hat","Ride","Crash","Toms","Perc"};
static int lane_of(int role){if(role==DR_TOM_MID||role==DR_TOM_HI)role=DR_TOM_LO;for(int i=0;i<9;i++)if(lane_role[i]==role)return i;return -1;}
/* exp36 (mockup drummer_mockup_v3b): ONE bar across the width (the playing bar, bar 1 while stopped); no bar
   strip. Status line: "Bar 3 of 8" left, the active switches in the middle ("Ride . Cross Stick"), "Fill in N bars" right
   (amber). Empty steps are small dots (the beats 1/5/9/13 a little bigger and brighter); a hit is a box FIXED on the grid
   (outline in the dimmed track colour) whose FILL (track colour, brightness = velocity) slides left / right with the hit's
   timing (half the inside at +-1/2 step) and is cut at the box's edge. Thin quarter lines after steps 4, 8 and 12 across
   every lane. Playhead: 1 px white outline column. The lane-name column is wider (other fonts: "Open Hat" / "15/16"). */
#define INFO_TOP 137
#define LANE_TOP 170
#define LANE_H 28
#define COL_X 160
#define COL_W 70
#define SQ 22
static u32 track_colour(u32 owner){int t=track_index(owner);return t<0?WHITE:COLOUR((u32)t)&15u;}
/* the bar shown: the playing bar, or bar 0 while stopped */
static int shown_bar(Clip *c){return c->lastpos>=0?c->showbar:0;}
/* the bars the audio core really loops (A1): heard after the first wrap, until then the clip's own length */
static u32 real_bars(Clip *c){u32 b=clip_bars(c);return c->lastpos>=0&&c->heard?c->heard:b?b:1u;}
static u8 vel_[9][16];static int8_t off_[9][16];static u16 now_[9];
#define INSIDE (SQ-4)
static void collect(u32 seq,int b0){
 void *root=(void*)W(MODEL,0),*node=0;void *notes=0;u32 count=0,e[6];
 for(u32 l=0;l<9;l++){now_[l]=0;for(u32 k=0;k<16;k++){vel_[l][k]=0;off_[l][k]=0;}}
 if(root&&N_NODE(root,seq,&node)&&node){notes=(u8*)node+12;count=W(notes,0x3000);if(count>511)count=0;}
 for(u32 i=0;i<count;i++){if(!N_READ(notes,i,e)||B(e,0)!=1)continue;u32 pad=H(e,2);if(pad>15)continue;
  int ln=lane_of(role_of_pad[pad]);if(ln<0)continue;int tm=(int)e[1],q=tm%960;if(q>480)q-=960;int S=(tm-q)/960;if(S<0||S>=MAXSTEP)continue;
  u32 k=(u32)S&15u,vel=H(e,18);if(!vel)vel=100;if(vel>127)vel=127;
  if(S/16==b0){now_[ln]|=(u16)(1u<<k);if(vel>=vel_[ln][k]){vel_[ln][k]=(u8)vel;off_[ln][k]=(int8_t)(q*INSIDE/960);}}}
}
/* a box with its four corner pixels left out (rounded at this size) */
#pragma clang section text=".ovl.drm"   /* exp39: the Drummer view drawing is the overlay OVL_DRM (ovl.c) */
#pragma clang section text=".ovl.drm" rodata=".ovl.drm.ro"
#include "claim_ui.h"   /* exp52d */
#pragma clang section text=".ovl.drm" rodata=""
#pragma clang attribute push (__attribute__((target("long-calls"))), apply_to=function)   /* exp39: no long-branch thunks in the slot */
static void rframe(int x,int top,int w,int h,u32 c){box(x+1,top,w-2,1,c);box(x+1,top+h-1,w-2,1,c);box(x,top+1,1,h-2,c);box(x+w-1,top+1,1,h-2,c);}
static void draw_lanes(Clip *c,u32 tc,int head){
 u32 seq=W(view(),0x113e4),bars=steps_of(seq)/16u;if(!bars)bars=1;if(bars>MAXBAR)bars=MAXBAR;
 collect(seq,shown_bar(c)%(int)bars);
 /* quarter lines after steps 4, 8, 12 (in the middle of the gap), across every lane */
 for(int q=1;q<4;q++)box(COL_X+q*4*COL_W-(COL_W-SQ)/2,LANE_TOP-2,1,9*LANE_H,0x56u);
 for(u32 l=0;l<9;l++){int y=LANE_TOP+(int)l*LANE_H;u32 dim=kit.pad_of_role[lane_role[l]]<0;
  for(u32 k=0;k<16;k++){int x=COL_X+(int)k*COL_W;
   /* exp49 (colour mockup 3 Dec): hits are solid in the track colour, brighter with velocity; the beat dots are
      tinted with it; the playhead stays white */
   if(now_[l]>>k&1u){u32 shade=7u+(u32)vel_[l][k]*8u/127u;if(shade>15)shade=15;int o=off_[l][k];
    box(x+(o>0?o:0),y,SQ-(o<0?-o:o),SQ,tc|shade<<4);}
   else{int beat=!(k&3u),d=beat?4:2;box(x+(SQ-d)/2,y+(SQ-d)/2,d,d,dim?0x46u:beat?(0x90u|tc):0x76u);}
  }}
 /* playhead as in the native piano view: a 1 px white outline around the playing step's column */
 if(head>=0){int x=COL_X+head*COL_W-5;frame(x,LANE_TOP-4,SQ+10,8*LANE_H+SQ+8,WHITE);head_x=(u32)x;}
}
/* two small dots under a pair cell's value (centre cx, top y): the value the encoder has now white, the other grey */
static void dots(int cx,int y,int which){static const u8 w4[4]={2,4,4,2};for(int k=0;k<2;k++){int x=cx-7+k*14;for(int i=0;i<4;i++)box(x-w4[i]/2,y+i,w4[i],1,k==which?WHITE:0xf6u);}}
/* the active switches for the status line ("Ride . Cross Stick . No Crash . Follow 2") */
static const char *switches(Clip *c){
 char *p=tbuf;const char *part[4];u32 n=0;static char fb[12];
 if(c->s.hand_ride)part[n++]="Ride";if(c->s.cross_stick)part[n++]="Cross Stick";if(c->s.crash_off)part[n++]="No Crash";
 if(c->s.follow&&c->s.follow<=8){SNPRINTF(fb,sizeof(fb),"Follow %d",(int)c->s.follow);part[n++]=fb;}
 for(u32 i=0;i<n;i++){if(i){*p++=' ';*p++=0xb7;*p++=' ';}for(const char *q=part[i];*q;)*p++=*q++;}*p=0;return tbuf;
}
/* exp36: the prompt of Drummer On for a clip with notes, and the Follow track list (drawn over the lanes, taken by touch) */
static u32 list_open;   /* 1: the Follow list is shown */
#define BTN_TOP 250
#define BTN_H 56
static const int btn_x[3]={250,530,810};
static const char *const btn_name[3]={"Overwrite","New clip","Cancel"};
static void ctext(void *ctx,u32 i,int x,int top,int w,int h,const char *t,u32 col,u32 al){text(ctx,32+i,x,top,w,h,t,col,0,al);}
static void cclear(int top){box(0,top,1280,425-top,0xf1u);}
static const ClaimGfx cgfx={ctext,rframe,cclear};
static void draw_prompt_old(void *ctx){
 box(0,INFO_TOP-4,1280,425-INFO_TOP+4,0xf1u);
 text(ctx,32,0,180,1280,26,"This clip already has notes.",WHITE,0,2);
 for(int i=0;i<3;i++){rframe(btn_x[i],BTN_TOP,220,BTN_H,i==2?0x76u:WHITE);text(ctx,33+(u32)i,btn_x[i],BTN_TOP+15,220,26,btn_name[i],i==2?GREY:WHITE,0,2);}
}
static void draw_list(void *ctx,Clip *c){
 box(0,INFO_TOP-4,1280,425-INFO_TOP+4,0xf1u);
 text(ctx,32,10,INFO_TOP,600,26,"Follow: the kick leans toward the notes of",GREY,0,0);
 for(u32 i=0;i<9;i++){int x=40+(int)(i%5)*240,y=185+(int)(i/5)*80;u32 own=0,h=0;
  if(i){TRACK(MODEL,i-1u,&h);own=h==c->owner;}
  if(i)SNPRINTF(tbuf,sizeof(tbuf),"Track %d",(int)i);else{tbuf[0]='O';tbuf[1]='f';tbuf[2]='f';tbuf[3]=0;}
  u32 cur=c->s.follow==i;rframe(x,y,200,56,cur?WHITE:0x56u);text(ctx,33+i,x,y+15,200,26,tbuf,own?0x66u:cur?WHITE:GREY,0,2);
  if(cur)box(x+60,y+44,80,2,WHITE);}
}
__attribute__((noinline)) static void draw_all(void *ctx,Clip *c){
 u32 tc=track_colour(c->owner);
 box(0,0,1280,425,0xf1u); /* a full repaint does not clear: every widget paints its own ground (the hidden native cells paint none) */
 for(u32 k=0;k<16;k++){int x=160*(int)(k&7),top=k<8?6:72;u32 key=key_of(k),bpm=k==1?groove_bpm(c):0u;int pr=pair_of(k);
  if(key==K_NONE)continue;
  u32 live=1;   /* exp37: no Off state - every value is live (a turn claims the clip) */
  if(bpm){text(ctx,k,x,top,72,26,key_names[key],GREY,0,1);SNPRINTF(tbuf,sizeof(tbuf),"%d BPM",(int)bpm);text(ctx,55,x+80,top,100,26,tbuf,c->on?WHITE:GREY,0,0);} /* exp35 */
  else if(pr>=0){ /* exp37 (exp36 on hardware): the two dots sit UNDER the value, as the Playground marks of the native
     cells (seqview.c marks: 14 px apart, the active one white) - between the value and the row's line */
   text(ctx,k,x,top,160,26,key_names[key],GREY,0,2);dots(x+80,top+54,alt[pr]);}
  else text(ctx,k,x,top,160,26,key_names[key],GREY,0,2);
  text(ctx,16+k,x,top+27,160,26,value_text(c,k),live?WHITE:GREY,0,2);}
 {int a=row_sel?66:4,b=row_sel?130:64;box(0,a+2,1280,1,WHITE);box(0,b,1280,1,WHITE);}
 if(c->ask){claim_draw(ctx,c->ask,"Drummer",&cgfx);return;}
 if(list_open){draw_list(ctx,c);return;}
 Track *t=track_of(c->owner,1);int rdy=ready(t->style);
 if(!rdy&&(c->on||c->mine)){int none=have_style==0xfd;text(ctx,32,0,230,1280,26,none?"No grooves on the SD card":"Loading grooves...",GREY,0,2);
  if(none)text(ctx,33,0,262,1280,26,"Copy the folder Drummer to the card",GREY,0,2);return;}
 /* status line: "Bar 3 of 8"      "Ride . Cross Stick"      "Fill in 6 bars" */
 {u32 bars=real_bars(c),every=drummer_fill_every(&c->s);int b0=shown_bar(c)%(int)bars;
  if(every>bars)every=bars;
  if(!c->on&&!c->mine){text(ctx,34,10,INFO_TOP,260,26,"Not a Drummer clip",WHITE,0,0);
   text(ctx,35,300,INFO_TOP,680,26,"turn a knob to start",GREY,0,2);}
  else{SNPRINTF(tbuf,sizeof(tbuf),"Bar %d of %d",b0+1,(int)bars);text(ctx,34,10,INFO_TOP,200,26,tbuf,WHITE,0,0);
   text(ctx,35,300,INFO_TOP,680,26,switches(c),GREY,0,2);
   if(every){u32 left=every-1u-(u32)b0%every;
    SNPRINTF(tbuf,sizeof(tbuf),left==1u?"Fill in %d bar":left?"Fill in %d bars":"Fill now",(int)left);text(ctx,36,900,INFO_TOP,370,26,tbuf,AMBER,0,3);}}}
 for(u32 l=0;l<9;l++){int r=lane_role[l],p=kit.pad_of_role[r];u32 dim=p<0;
  text(ctx,37+l,8,LANE_TOP+(int)l*LANE_H-2,100,LANE_H,lane_name[l],dim?0x66u:WHITE,0,0);   /* exp49b: the lane names white again (exp49 had the track colour) */
  if(p<0){tbuf[0]='-';tbuf[1]=0;}else if(r==DR_TOM_LO&&kit.pad_of_role[DR_TOM_HI]!=p){int q=kit.pad_of_role[DR_TOM_HI];SNPRINTF(tbuf,sizeof(tbuf),"%d/%d",(p<q?p:q)+1,(p<q?q:p)+1);} /* exp34: every tom pad the groove plays (Bento Kit: RTom 8 high / mid, FTom 16 low) */else SNPRINTF(tbuf,sizeof(tbuf),"%d",p+1);
  text(ctx,46+l,92,LANE_TOP+(int)l*LANE_H-2,58,LANE_H,tbuf,dim?0x66u:GREY,0,3);} /* exp37: right-aligned, 58 px ("15/16" in Inter / Barlow / Geist) */
 int pos=play_pos(c->owner,c->row);
 draw_lanes(c,tc,pos>=0?pos%16:-1);
}

/* ---- the view ------------------------------------------------------------------------------------------------- */
#define MINIPADS 0xe0f4u   /* exp36: the footer's mini pad grid (step view child, rect 190,8 106x42) - hidden in the Drummer view only */
#pragma clang attribute pop
#pragma clang section text=""
static void hide_native(void *v,int hide){
 for(u32 i=0;i<32;i++){u8 *cell=(u8*)v+0x34+i*0x704;if(B(cell,0x30)!=(u8)hide)HIDE(cell,(u32)hide);}
 u8 *bar=(u8*)v+0xebf0;B(bar,0x30)=(u8)hide;
 u8 *mp=(u8*)v+MINIPADS;if(B(mp,0x30)!=(u8)hide)HIDE(mp,(u32)hide);
}
static u32 hash_of(Clip *c){
 u32 h=(off_hint&&NOW-off_hint<1500u)*5u+row_sel*7u+(u32)c->s.fill_amt*389u+(u32)c->showbar*131u+(u32)c->key*17u+have_style*17u+kit_owner+c->mem_back*977u+clip_bars(c)*61u+c->on*3u+c->heard*29u+c->gen*13u;
 h=h*31u+(u32)c->ask*7u+list_open*11u+alt[0]+alt[1]*2u+alt[2]*4u+(u32)c->s.hand_ride*3u+(u32)c->s.cross_stick*5u+(u32)c->s.crash_off*9u+c->s.follow;
 for(u32 k=0;k<NKEYS;k++)h=h*31u+(u32)get(c,k);
 return h;
}
/* ---- Drummer memory (exp29, owner): Select reads "Store"; a tap keeps every encoder value and the seed and the button
   reads "Back"; a tap on "Back" brings them back (the playing bar changes at once, exp31) and the button reads "Store"
   again; holding it about 1 s overwrites the memory with the current state. One memory per clip, saved with the
   project. The clip's Length is not part of it (it is the clip, not the Drummer). */
static void pack(Clip *c,u32 w[5]);static void unpack(drummer_state *s,const u32 w[5]);
static void mem_store(Clip *c){pack(c,c->mem);c->mem_style=track_of(c->owner,1)->style;c->mem_on=1;c->mem_back=1;full_req=1;}
static void mem_back(Clip *c){
 if(!c->mem_on)return;unpack(&c->s,c->mem);
 track_of(c->owner,1)->style=c->mem_style<STYLES?c->mem_style:0;c->mem_back=0;
 for(u32 i=0;i<CLIPS;i++)if(clips[i].owner==c->owner)clips[i].gen++;changed(c);c->stamp=NOW-1000u;
}
static void select_watch(Clip *c){
 u32 down=B(SELECT_BTN,0xb0)||B(SELECT_TAB,0xb0);
 if(down&&!sel_down){sel_down=1;sel_t=NOW;sel_held=0;}
 else if(down&&!sel_held&&NOW-sel_t>=1000u){sel_held=1;mem_store(c);}
 else if(!down)sel_down=0;
}
static void view_tick(void *v,void *ctx){
 if(!view_on)return;
 if(PAGE!=0x27||(u32)v!=view_on){return;}
 hide_native(v,1);Clip *c=shown();if(!c)return;
 if(kit_owner!=c->owner||NOW-kit_at>3000u)kit_scan(c->owner);
 select_watch(c);
 u32 h=hash_of(c);int pos=play_pos(c->owner,c->row);
 u32 step=pos<0?99u:(u32)pos;
 if(h!=seen_hash||full_req||!seen_on){seen_hash=h;full_req=0;seen_on=1;if(ctx)B(ctx,0)=1;}
 else if(step!=seen_step){if(ctx)B(ctx,1)=1;} /* the native step view asks for its own repaint per step anyway */
 seen_step=step;
}
static int paint(void *v,void *ctx){
 if(!view_on||(u32)v!=view_on||PAGE!=0x27||!ctx||!W(ctx,4))return 0;Clip *c=shown();if(!c)return 0;
 if(!ovl_use(OVL_DRM))return 0;SURF=(void*)W(ctx,4);draw_all(ctx,c);return 1;   /* exp39: no overlay = the native step view */
}
/* exp31 (cycling SEQ past the Drummer view turned the Drummer on for that clip for good): opening the view
   turns nothing on. A clip that was only looked at gives its place back when the view goes. */
static void enter(void *v,int on){
 if(on){view_on=(u32)v;seen_on=0;full_req=1;sel_down=sel_held=0;}
 else if(view_on){void *w=(void*)view_on;Clip *c=PAGE==0x27?shown():0;if(c){c->ask=0;c->pend_k=-1;c->pend_code=0;if(c->on)c->leave=1;if(!c->on&&!c->ever&&!c->mem_on)c->owner=0;} /* exp37: leaving = off (after the write in progress) */
  list_open=0;alt[0]=alt[1]=alt[2]=0;
  view_on=0;hide_native(w,0);NFN(0x0815e238,void(*)(void*))(w);NFN(0x0815dffc,void(*)(void*))(w);}
}
static void acc_clear(void){for(u32 i=0;i<8;i++){acc[i]=0;for(u32 j=0;j<17;j++)hist[i][j]=0;}}
#pragma clang section text=".ovl.drm"   /* exp42: the Drummer view's encoders, touches and burger join its overlay (space) */
#pragma clang attribute push (__attribute__((target("long-calls"))), apply_to=function)
static int hw(u32 code,u32 index,u32 *rec){
 Clip *c=shown();if(!c)return 0;
 if(code==0xab&&index<8){u32 k=key_of(index+(row_sel?8u:0u));if(k==K_NONE||c->ask||list_open)return 1;
  /* exp34 (item 5): Off, the encoders change nothing (values grey, the status line says how to turn it on);
     Length (the clip's own length) and Tempo (the project's) stay */
  int d=(int)rec[4];int u=(int)units_[k];
  if(!c->on&&k!=7u&&k!=K_TEMPO&&!claim(c)){c->pend_k=(int)k;c->pend_v=d>0?1:-1;c->pend_code=0;acc_clear();return 1;}   /* exp37 */
  ACC_PUSH(hist[index],d,ACC_CLOCK);int f=ACC_FACTOR(hist[index]);if(f<1)f=1;if(f>6)f=6;
  int a=acc[index]+d*f,steps=a/u;acc[index]=a-steps*u;
  if(steps){int v=get(c,k);set(c,k,v+steps);if(get(c,k)!=v+steps)acc[index]=0;}return 1;}
 /* nav2 B (7 Dec): Left / Right = the previous / next Groove (key 1, as its encoder: a first touch claims) */
 if((code==0xaf||code==0xb0)&&(index==0||index==9)){if(code!=0xaf||c->ask||list_open)return 1;int dv=index==9?1:-1;
  if(!c->on&&!claim(c)){c->pend_k=1;c->pend_v=dv;c->pend_code=0;acc_clear();return 1;}set(c,1u,get(c,1u)+dv);return 1;}
 /* exp29: Up / Down switch the two encoder rows */
 if((code==0xaf||code==0xb0)&&(index==1||index==8)){
  if(code==0xaf&&row_sel!=(index==8)){row_sel=index==8;acc_clear();full_req=1;}return 1;}
 return 0;
}
static void set_on(Clip *c,int on);static void new_clip(Clip *c);
/* exp32 / exp36: touches on the Drummer view (resident ops 14 takes / 15 down / 16 up of the step view, which takes
   touches only while this view is shown). exp36: a tap on a pair cell (Swing / Tempo, Humanize / Dynamics, Hats / Hat Open)
   switches its encoder and selects its row; the On prompt's buttons; the Follow list. Everything else does nothing. */
static u32 tap_x,tap_y;
static int touch(u32 op,u32 v,u32 *pt){
 if(!view()||v!=view_on)return 0;Clip *c=shown();if(!c)return 0;if(op==14||!pt)return 1;
 u32 x=pt[0],y=480u-pt[1];if(op==15){tap_x=x;tap_y=y;return 1;}
 int dx=(int)x-(int)tap_x,dy=(int)y-(int)tap_y;if(dx*dx+dy*dy>40*40)return 1;   /* a drag is no tap */
 if(c->ask){int a=claim_touch(c->ask,x,y);if(a<0)return 1;u32 kind=c->ask;c->ask=0;full_req=1;
  if(a==CLAIM_A_NEW){new_clip(c);c->pend_k=-1;c->pend_code=0;return 1;}
  if(a==CLAIM_A_CANCEL){c->pend_k=-1;c->pend_code=0;return 1;}
  set_on(c,kind==CLAIM_REWRITE?3:2);pending(c);return 1;}
 if(list_open){for(u32 i=0;i<9;i++){int bx=40+(int)(i%5)*240,by=185+(int)(i/5)*80;
   if((int)x>=bx&&(int)x<bx+200&&(int)y>=by&&(int)y<by+56){if(c->s.follow!=i){c->s.follow=(u8)i;changed(c);}list_open=0;full_req=1;}}
  if(y<INFO_TOP){list_open=0;full_req=1;}return 1;}
 if(y>=6u&&y<132u){u32 slot=x/160u+(y>=66u?8u:0u);int p=pair_of(slot);
  if(p>=0){alt[p]^=1u;row_sel=slot>=8u;acc_clear();full_req=1;}}
 return 1;
}
/* burger (native popup, at most 9 cells): Drummer On / Off, Reroll, Hand, Cross Stick, Crash after fill, Follow, Undo, Copy,
   Paste. exp36 (list: Reroll, Hand, Cross Stick, Crash after fill, Follow, Undo, Double, Halve, Copy, Paste, Clear):
   the native popup holds 9 cells, so Double / Halve / Clear stay in the Steps / Seq views' burger (same clip). exp36 (show what is on AND what a tap selects): a switch cell reads "Name: current > next" (the native popup draws one text in
   one colour per cell; ">" because the font has no guillemet; short names: a cell is about 175 px - "Cross" = Cross Stick,
   "Crash" = Crash after fill, "Follow: Trk 2 >" opens the track list). Freeze is gone. */
#define ID_ONOFF 0x108au
#define ID_HAND 0x108bu
#define ID_REROLL 0x1089u
#define ID_CROSS 0x108cu
#define ID_CRASH 0x108du
#define ID_FOLLOW 0x108eu
static char follow_txt[28];
static void menu(u8 *m){
 Clip *c=shown();if(!c)return;
 static const u32 keep[]={0x1034,0x1030,0x1032}; /* 1.6.8 ids (NUI) of Undo, Copy, Paste */
 static const char *const kn[]={"Undo","Copy Seq","Paste Seq"};
 if(c->s.follow&&c->s.follow<=8)SNPRINTF(follow_txt,sizeof(follow_txt),"Follow: Trk %d",(int)c->s.follow);
 u32 keys[9]={ID_REROLL,ID_HAND,ID_CROSS,ID_CRASH,ID_FOLLOW},i;   /* exp37: no On / Off line, the others move up */
 const char *names[9]={"Reroll",c->s.hand_ride?"Hand: Ride > Hat":"Hand: Hat > Ride",c->s.cross_stick?"Cross: On > Off":"Cross: Off > On",
  c->s.crash_off?"Crash: Off > On":"Crash: On > Off",c->s.follow&&c->s.follow<=8?follow_txt:"Follow: Off"};   /* exp3r (burger audit: "Follow: Off >" was cut): the state, a tap opens the track list */
 for(i=0;i<3;i++){keys[5+i]=keep[i];names[5+i]=kn[i];}
 for(i=0;i<9;i++){u8 *cell=m+4+i*20;for(u32 j=0;j<5;j++)W(cell,j*4)=0;if(i<8){W(cell,0)=keys[i];W(cell,4)=(u32)names[i];W(cell,16)=1;}}B(m,0xcc)=8;
}
u32 perf_session(u32,u32); /* resident (perf_ui.c) */
int pg_playing(void);
static void set_len(Clip *c,u32 seq,u32 want){
 /* exp34 (item 6): the audio core counts every note added to a clip with no note left to play as played (its play
    cursor is at the end: M7 08096AC0 append), until the clip loops. So for an empty playing clip the Drummer first keeps
    the clip only as long as the bar now playing (Step Count = playing bar + 1), writes its first bar, and when the clip
    has looped gives it its real length (`pend`). */
 u32 have=steps_of(seq);int empty=!note_count(seq);c->wlen=want;   /* the rewrite is done only once the clip has this length */
 /* exp37 (exp36 on hardware: Length read 1 bar after On until PLAY): the device's play record evidently keeps a step
    >= 0 while stopped (INFERRED - the emulator writes -1), so the shortened-clip path also ran while stopped. It now runs
    only while a clip really plays (a play position moved within 1.2 s, as the card-write guard). */
 int pos=empty&&pg_playing()?play_pos(c->owner,c->row):-1;
 if(pos>=0){u32 now=((u32)pos/16u+1u)*16u;if(now>have)now=have;if(now>want)now=want;c->pend=want;
  if(now!=have){u32 e[5]={EV171(0xd7),seq,0x62,now,0};POST(MODEL,e);}}
 else if(want!=have){u32 e[5]={EV171(0xd7),seq,0x62,want,0};POST(MODEL,e);}
}
/* exp36: Drummer On. An empty clip is written at once; a clip with notes asks first ("Overwrite" / "New clip" /
   "Cancel"; on = 2 is the Overwrite answer). On gives the clip 8 bars (exp34/35 bug: it stayed / became one bar - with
   Settings "New Clip 1 bar" the length came from there). The whole clip is then written once. Off: nothing is written
   any more; the notes stay as they are - normal notes of the clip. */
#pragma clang attribute pop
#pragma clang section text=""
static u32 clip_sum(u32 seq){void *root=(void*)W(MODEL,0),*node=0;if(!seq||!root||!N_NODE(root,seq,&node)||!node)return 0;return claim_sum((u8*)node+12);}
/* exp37 (30 Nov: no On / Off switch - touching the Drummer turns it on; leaving the view ends it, the notes stay):
   the first parameter change in the view claims the clip (clip_claim.c): an empty clip or the Drummer's own clip unchanged
   since its last write -> on at once; a clip with other notes -> Overwrite / New clip / Cancel; the Drummer's own clip
   edited outside since its last write -> "Drummer will rewrite this clip" Rewrite / Cancel. The change that asked is
   kept (pend_k / pend_code) and applied after Overwrite / Rewrite. */
static void set_on(Clip *c,int on);
static int claim(Clip *c){
 if(c->on){c->leave=0;return 1;}
 u32 seq=seq_of(c->owner,c->row);if(!seq)return 0;u32 n=note_count(seq);
 u32 now=n?clip_sum(seq):0;int k=claim_check(n,c->mine,c->sum?c->sum:now,now);   /* sum 0 = not known (an older project): as loaded */
 if(k==CLAIM_GO){set_on(c,n&&c->mine?3:2);return 1;}
 c->ask=(u8)k;list_open=0;full_req=1;return 0;
}
static void set_on(Clip *c,int on){
 c->pend=0;c->ask=0;list_open=0;
 if(!on){c->on=0;c->due=0;full_req=1;return;}
 u32 seq=seq_of(c->owner,c->row);if(!seq)return;
 c->on=1;c->ever=1;c->mine=1;c->leave=0;stale(c);c->headk=0;c->stamp=NOW-1000u;c->seq=seq;
 c->due=0;due(c);                                      /* Overwrite: the Undo snapshot of the clip as it was */
 if(on!=3)set_len(c,seq,8u*16u);full_req=1;            /* on 3: the Drummer's own clip, its length stays */
}
#define SELECT_SLOT NFN(0x08138168,int(*)(void*,u32*,u32,u32))   /* select the clip in a slot, make one if it is empty */
/* exp36: "New clip" = the next free row of the track (after this one, else the first free one before it); the
   native slot selection makes the clip (as a slot tap in Launch does) and the step view shows it; the Drummer settings of
   this clip go with it and it is turned on there. No free row: nothing happens. */
#pragma clang section text=".ovl.drm"   /* exp3v (resident room): only the overlay calls them (claim callback, ops) */
static void new_clip(Clip *c){
 u32 r=16;for(u32 k=1;k<16&&r==16;k++){u32 q=(c->row+k)&15u;if(!seq_of(c->owner,q))r=q;}if(r==16)return;
 u32 owner=c->owner;drummer_state s=c->s;
 SELECT_SLOT(MODEL,&owner,r,1);
 u32 seq=seq_of(owner,r);if(!seq)return;
 Clip *n=clip_of(owner,r,1);n->s=s;n->gen=c->gen+1u;n->seq=seq;set_on(n,2);
}
static int view_event(void *v,u8 *e);
static void pending(Clip *c){
 if(c->pend_k>=0){u32 k=(u32)c->pend_k;c->pend_k=-1;set(c,k,get(c,k)+c->pend_v);}
 if(c->pend_code){u8 e[20];for(u32 i=0;i<20;i++)e[i]=0;H(e,0)=(u16)c->pend_code;c->pend_code=0;view_event((void*)view_on,e);}
}
#pragma clang section text=""
static int view_event(void *v,u8 *e){
 u32 code=H(e,0);
 if(code==EV171(0x49)||code==EV171(0x4a)||code==0x1055){if(view_on)enter(0,0);return 0;}
 if(!view_on||(u32)v!=view_on)return 0;Clip *c=shown();if(!c)return 0;
 if((code==ID_REROLL||code==ID_HAND||code==ID_CROSS||code==ID_CRASH||code==ID_FOLLOW)&&!c->on&&!claim(c)){c->pend_code=code;c->pend_k=-1;return 1;} /* exp37 */
 if(code==ID_REROLL){drummer_reroll(&c->s);changed(c);return 1;}
 if(code==ID_HAND){c->s.hand_ride^=1u;changed(c);return 1;}
 if(code==ID_CROSS){c->s.cross_stick^=1u;changed(c);return 1;}
 if(code==ID_CRASH){c->s.crash_off^=1u;changed(c);return 1;}
 if(code==ID_FOLLOW){list_open=1;c->ask=0;full_req=1;return 1;}
 if(code==0x1051){ /* Select = Store / Back (a hold has already stored on the press) */
  if(sel_held){sel_held=0;return 1;}
  if(c->mem_on&&c->mem_back)mem_back(c);else mem_store(c);return 1;}
 return 0;
}
static const char *select_label(void){Clip *c=view()?shown():0;return c?(c->mem_on&&c->mem_back?"Back":"Store"):0;}

/* ---- persistence (track params: bento_drum_style, bento_drum_rR_K, exp29: _sS marks, _mK memory) ----------------- */
static void attr(void *params,const char *n,u32 v){void *a=X_ATTR(params,n);if(a)X_SET(a,v);}
static int rd(void *params,const char *n,u32 *v){void *a=params?X_FIND(params,n):0;return a&&!X_GET(a,v);}
/* exp31: word 1 bit 29 = the Drummer is off for this clip (0 in every older project: on, as it was) */
static void pack(Clip *c,u32 w[5]){
 drummer_state *s=&c->s;
 w[0]=1u<<31|s->groove|(u32)(s->swing-50u&31u)<<8|(u32)(s->swing_8ths&1u)<<13|(u32)s->humanize<<14|(u32)s->ghosts<<22;
 w[1]=(u32)(s->feel+256&1023)|(u32)(s->hat_open+128&255)<<10|(u32)(s->follow&127u)<<18|(u32)(s->half_dbl+1&3)<<25|1u<<28|(u32)(!c->mine)<<29; /* bit 28: exp29 Fill = interval */
 u32 fa=s->fill_amt+1u;   /* exp32: Fill Amount + 1, low 4 bits in w[2] 28..31, high 3 in w[3] 12..14 (0 = older project: 50) */
 w[2]=(u32)s->complex|(u32)s->loud<<7|(u32)s->fill<<14|(u32)s->variation<<21|(fa&15u)<<28;
 w[3]=(u32)(s->kick_snare+8&15)|(u32)(s->hats+8&15)<<4|(u32)(s->perc+8&15)<<8|(fa>>4&7u)<<12|(u32)(s->dynamics+1u&127u)<<16|(u32)(s->hand_ride&1u)<<23|(u32)(s->cross_stick&1u)<<24|(u32)(s->crash_off&1u)<<25;w[4]=s->seed;
 /* exp36: w[3] bits 16..22 Dynamics + 1 (0 = older project: 50), 23 Hand = Ride, 24 Cross Stick, 25 Crash after fill Off
    (exp28..35 kept the unused frozen pass there, always 0); w[0] bit 30 (Freeze) is no longer written; w[1] 18..24 Follow track 0..8 */
}
static void unpack(drummer_state *s,const u32 w[5]){
 s->groove=(u8)w[0];s->swing=(u8)(50u+(w[0]>>8&31u));if(s->swing>75)s->swing=50;s->swing_8ths=w[0]>>13&1u;s->humanize=(u8)(w[0]>>14);s->ghosts=(u8)(w[0]>>22);if(s->humanize>100)s->humanize=100; /* exp34: Humanize 0..100, a stored 101..200 is 100 */if(s->ghosts>100)s->ghosts=100; /* exp34: Ghosts 0..100 %, a stored 101..200 is 100 */
 s->frozen=0;s->feel=0; /* exp36: Freeze removed */ /* exp33 (A5): Feel removed, a stored Feel is ignored */s->hat_open=(int8_t)clamp((int)(w[1]>>10&255u)-128,-100,100);s->follow=(u8)(w[1]>>18&127u);
 s->half_dbl=(int8_t)clamp((int)(w[1]>>25&3u)-1,-1,1);s->complex=(u8)clamp((int)(w[2]&127u),0,100);s->loud=(u8)clamp((int)(w[2]>>7&127u),0,100);
 s->fill=(u8)(w[1]>>28&1u?clamp((int)(w[2]>>14&127u),0,7):3);   /* an exp28 Fill amount -> every 16 bars */
 s->variation=(u8)clamp((int)(w[2]>>21&127u),0,100);{int fa=(int)(w[2]>>28|(w[3]>>12&7u)<<4);s->fill_amt=(u8)(fa?clamp(fa-1,0,100):50);}s->kick_snare=(int8_t)clamp((int)(w[3]&15u)-8,-4,4);
 s->hats=(int8_t)clamp((int)(w[3]>>4&15u)-8,-4,4);s->perc=(int8_t)clamp((int)(w[3]>>8&15u)-8,-4,4);s->frozen_pass=0;{u32 dy=w[3]>>16&127u;s->dynamics=(u8)(dy?clamp((int)dy-1,0,100):50);}s->hand_ride=w[3]>>23&1u;s->cross_stick=w[3]>>24&1u;s->crash_off=w[3]>>25&1u;
 if(s->follow>8)s->follow=0;s->seed=w[4];
}
static void save(void *object,void *params){
 if(!object||!params)return;u32 h=ui_key(W(object,0x10));Track *t=track_of(h,0);if(!t)return;char n[28];
 attr(params,"bento_drum_style",1u<<8|NEW_STYLE|t->style); /* exp35: v5 style index (bit 7) */
 for(u32 i=0;i<CLIPS;i++){Clip *c=&clips[i];if(c->owner!=h||!(c->on||c->ever)||c->row>15)continue;u32 w[5];pack(c,w);
  for(u32 k=0;k<5;k++){SNPRINTF(n,sizeof(n),"bento_drum_r%d_%d",(int)c->row,(int)k);attr(params,n,w[k]);}
  if(c->mine){SNPRINTF(n,sizeof(n),"bento_drum_r%d_cs",(int)c->row);attr(params,n,c->sum);}   /* exp37: the notes' checksum at the last Drummer write */
  if(c->mem_on){for(u32 k=0;k<5;k++){SNPRINTF(n,sizeof(n),"bento_drum_r%d_m%d",(int)c->row,(int)k);attr(params,n,c->mem[k]);}
   SNPRINTF(n,sizeof(n),"bento_drum_r%d_ms",(int)c->row);attr(params,n,1u<<9|(u32)c->mem_back<<8|NEW_STYLE|c->mem_style);}
  }   /* exp36: no step marks any more (older projects' bento_drum_rR_sS are ignored) */
}
static void load(void *node,void *object){
 if(!node||!object||!W(object,0x10))return;u32 h=W(object,0x10);
 void *params=X_CHILD(node,"params");u32 v=0;if(!rd(params,"bento_drum_style",&v)||(v>>8)!=1)return;
 Track *t=track_of(h,1);t->style=(u8)old_style(v&255u);char n[28];
 for(u32 r=0;r<16;r++){u32 w[5];u32 ok=1;for(u32 k=0;k<5&&ok;k++){SNPRINTF(n,sizeof(n),"bento_drum_r%d_%d",(int)r,(int)k);ok=(u32)rd(params,n,&w[k]);}
  if(!ok||!(w[0]>>31))continue;Clip *c=clip_of(h,r,1);unpack(&c->s,w);c->on=0;c->mine=!(w[1]>>29&1u);c->ever=1;   /* exp37: bit 29 = not the Drummer's clip; it is off until touched */
  {u32 cs=0;SNPRINTF(n,sizeof(n),"bento_drum_r%d_cs",(int)r);if(c->mine&&rd(params,n,&cs))c->sum=cs;else c->sum=0;} /* older projects: as loaded */
  SNPRINTF(n,sizeof(n),"bento_drum_r%d_ms",(int)r);
  if(rd(params,n,&v)&&v>>9&1u){ok=1;for(u32 k=0;k<5&&ok;k++){SNPRINTF(n,sizeof(n),"bento_drum_r%d_m%d",(int)r,(int)k);ok=(u32)rd(params,n,&c->mem[k]);}
   if(ok&&c->mem[0]>>31){c->mem_on=1;c->mem_back=v>>8&1u;c->mem_style=(u8)old_style(v&255u);}}
  }
}


/* ---- exp37 Save as Groove (plan C item 2) -------------------------------------------------------------------
 * The Seq view (page 17) burger of a drum clip, Lane Off: "Save as Groove" (seqview.c, burger id 1088). The name is entered
 * with the native Rename Seq keyboard of the piano view (0815AD68: view +55EC keyboard, +125DAD open; its close handler
 * 0815ADD4 renames the clip when the keyboard's OK flag +1AB8 is set, text at +31), titled "Groove name:" here and started
 * with "User N". When it closes with OK, the clip gets its old name back (08135AF2, the native rename call) and the clip
 * becomes a groove: its bars (Step Count / 16, at most 16, 1/16 steps), every note on a pad with a drum role (the kit's
 * role detection, as the Drummer uses) as a hit (step, role, velocity, timing in 1/24 step, +-12), each bar ranked by its
 * hit count (Complex), loudness = mean velocity x 2. The file thread then rebuilds \Drummer\06_User.bdg (the user grooves
 * so far + this one; a new file takes the fills of the style loaded at that moment, else none), checks it with the
 * engine's own parser and writes it - only while no clip plays (a save made while playing waits for the stop). The style
 * "User" (Style encoder, sixth) lists these grooves; without the file it has none ("-"). One line in BENTO_DIAG.log:
 * "groove: saved <name> (N grooves)" / "groove: not saved code=C". */
#define KB_OPEN NFN(0x0815ad68,void(*)(void*))
#define KB_TEXT NFN(0x08180e0e,void(*)(void*,const char*))
#define RENAME NFN(0x08135af2,void(*)(void*,u32*,const char*))
#define F_WRITE NFN(0x08120970,u32(*)(void*,const void*,u32,u32*))
#define GS_REC 4096u
#define GS_HITS (MAXBAR*16u*(DR_RIDE+1u))
static u32 gs_state,gs_view,gs_seq,gs_len,gs_code,gs_count,gs_n;   /* 0 idle, 1 keyboard open, 2 record ready (file thread), 3 written / refused */
static char gs_old[256],gs_name[25];   /* native name getter 08134D6A writes up to 256 bytes */
static u8 *gs_work;                                                  /* SDRAM: old file, new file (STYLE_MAX each), the record */
static const char gs_file[]="\\Playground\\Drummer\\06_User.bdg";
/* the burger tap only asks (state 4): the keyboard opens at the next frame, after the menu closed (opened from inside the
   menu action, the menu's own close took the page away from the keyboard - emulator) */
void groove_save(void *v){
 if(gs_state==1u||gs_state==2u||!v||PAGE!=0x17)return;
 if(!gs_work){gs_work=(u8*)alloc(2u*STYLE_MAX+GS_REC+2u*GS_HITS);if(!gs_work)return;}
 gs_view=(u32)v;gs_state=4;
}
static void groove_open(void){
 void *v=(void*)gs_view;gs_state=0;if(PAGE!=0x17||W((void*)0x300366e8u,0x2c)!=(u32)v)return;
 u32 seq=W(v,0x11cd00);if(!seq)return;gs_old[0]=0;STRING(MODEL,&seq,0x82,gs_old);gs_old[255]=0;
 KB_OPEN(v);void *kb=(void*)W(v,0x55ec);if(!kb||!B(v,0x125dad))return;
 L_TEXT((u8*)kb+0x54,"Groove name:");SNPRINTF(tbuf,sizeof(tbuf),"User %d",(int)gs_n+1);KB_TEXT(kb,tbuf);B(kb,0x1ab8)=0;
 gs_view=(u32)v;gs_seq=seq;gs_state=1;
}
/* the record: groove table entry (40 B, offset field = 0) + the bars; returns its length or 0 */
static u32 groove_record(u32 seq,u32 owner,u8 *r){
 void *root=(void*)W(MODEL,0),*node=0;gs_code=11;if(!root||!N_NODE(root,seq,&node)||!node)return 0;
 void *notes=(u8*)node+12;u32 count=W(notes,0x3000);gs_code=12;if(count>511)return 0;
 kit_scan(owner);u32 bars=steps_of(seq)/16u;if(!bars)bars=1;if(bars>MAXBAR)bars=MAXBAR;
 u8 (*hv)[16][DR_RIDE+1]=(u8(*)[16][DR_RIDE+1])(gs_work+2u*STYLE_MAX+GS_REC);int8_t (*hm)[16][DR_RIDE+1]=(int8_t(*)[16][DR_RIDE+1])(gs_work+2u*STYLE_MAX+GS_REC+GS_HITS);u32 e[6];
 for(u32 b=0;b<bars;b++)for(u32 k=0;k<16;k++)for(u32 x=0;x<=DR_RIDE;x++){hv[b][k][x]=0;hm[b][k][x]=0;}
 for(u32 i=0;i<count;i++){if(!N_READ(notes,i,e)||B(e,0)!=1)continue;u32 pad=H(e,2);if(pad>15)continue;int role=role_of_pad[pad];
  if(role<0||role>DR_RIDE)continue;int tm=(int)e[1];if(tm<0)continue;u32 st=step_of(tm);u32 b=st/16u,k=st%16u;if(b>=bars)continue;
  int q=clamp((tm-(int)(st*960u))/40,-12,12);u32 vel=H(e,18);if(!vel)vel=100;if(vel>127)vel=127;
  if(vel>=hv[b][k][role]){hv[b][k][role]=(u8)vel;hm[b][k][role]=(int8_t)q;}}
 u32 n_of[MAXBAR],loud[MAXBAR],ride=0,hat=0,o=40;
 for(u32 b=0;b<bars;b++){u32 n=0,sum=0;for(u32 k=0;k<16;k++)for(u32 x=0;x<=DR_RIDE;x++)if(hv[b][k][x]){n++;sum+=hv[b][k][x];if(x==DR_RIDE)ride++;if(x==DR_CH)hat++;}
  n_of[b]=n;loud[b]=n?sum*2u/n:0;if(loud[b]>255u)loud[b]=255u;}
 u32 total=0;for(u32 b=0;b<bars;b++)total+=n_of[b];gs_code=1;if(!total)return 0;gs_code=0;
 for(u32 b=0;b<bars;b++){u32 below=0;for(u32 j=0;j<bars;j++)if(n_of[j]<n_of[b])below++;
  u8 *h=r+o;u32 n=0;h[0]=(u8)(bars>1u?below*255u/(bars-1u):128u);h[1]=(u8)loud[b];h[2]=hv[b][0][DR_CRASH]?2u:0u;h[3]=ride>hat?2u:0u;h[4]=0;
  for(u32 k=0;k<16;k++)for(u32 x=0;x<=DR_RIDE;x++)if(hv[b][k][x]&&n<64u){u8 *t=h+6+3*n;t[0]=(u8)(k<<4|x);t[1]=hv[b][k][x];t[2]=(u8)hm[b][k][x];n++;}
  h[5]=(u8)n;o+=6u+3u*n;}
 for(u32 i=0;i<40;i++)r[i]=0;for(u32 i=0;i<24&&gs_name[i];i++)r[i]=(u8)gs_name[i];
 r[26]=1;r[27]=ride>hat?2u:0u;H(r,30)=(u16)bars;   /* bpm 0 (no BPM label), feel 16ths */
 return o;
}
/* UI thread, every frame (drum op 1) */
static void groove_tick(void){
 if(gs_state==4u){groove_open();return;}
 if(gs_state!=1u)return;void *v=(void*)gs_view;
 if(B(v,0x125dad)&&(PAGE==6||PAGE==0x17))return;                 /* the keyboard (page 6) is still open */
 void *kb=(void*)W(v,0x55ec);u32 ok=kb&&B(kb,0x1ab8)&&B(kb,0x31);
 static char now_[256];now_[0]=0;STRING(MODEL,&gs_seq,0x82,now_);
 u32 same=1;for(u32 i=0;i<256;i++){if(now_[i]!=gs_old[i]){same=0;break;}if(!now_[i])break;}
 if(!ok){if(!same)RENAME(MODEL,&gs_seq,gs_old);gs_state=0;return;}
 u32 i=0;for(;i<24&&B(kb,0x31+i);i++)gs_name[i]=(char)B(kb,0x31+i);gs_name[i]=0;
 u32 owner=W(v,0x11cd08);
 gs_len=groove_record(gs_seq,owner,gs_work+2u*STYLE_MAX);
 RENAME(MODEL,&gs_seq,gs_old);   /* the clip keeps its own name (after the record: emulator, a lookup right after the rename failed) */
 if(!gs_len){gs_state=3;gs_count=0;return;}                       /* 1: nothing on a drum pad, 11 / 12: no notes */
 __asm__ volatile("dsb":::"memory");gs_state=2;
}
static u32 fill_end(const u8 *b,u32 off,u32 n,u32 size){for(u32 i=0;i<n&&off+6u<=size;i++)off+=6u+3u*b[off+5];return off;}
static void gs_line(void){
 char t[72];u32 fil[22],done=0;for(u32 i=0;i<22;i++)fil[i]=0;int n;
 if(gs_code)n=SNPRINTF(t,sizeof(t),"groove: not saved code=%d\r\n",(int)gs_code);else n=SNPRINTF(t,sizeof(t),"groove: saved %s (%d grooves)\r\n",gs_name,(int)gs_count);
 if(F_OPEN(fil,"\\BENTO_DIAG.log",0x32u))return;F_WRITE(fil,t,(u32)n,&done);F_CLOSE(fil);
}
int pg_playing(void); /* playground.c */
/* file thread: 0 ok; 2 old file unreadable / too big, 3 no room, 4 check failed, 5 write failed */
static u32 groove_write(void){
 u8 *old=gs_work,*nw=gs_work+STYLE_MAX,*rec=gs_work+2u*STYLE_MAX;u32 n=0,G=0,F=0,bars_lo=0,bars_hi=0,fo=0,fe=0;const u8 *fsrc=0;
 int r=read_file(gs_file,old,STYLE_MAX,&n);drummer_file f;
 if(!r&&!drummer_parse(&f,old,n)){G=f.groove_count;F=f.fill_count;bars_lo=40u+40u*G;bars_hi=F?f.fill_off:n;fsrc=old;fo=f.fill_off;fe=F?fill_end(old,fo,F,n):fo;}
 else if(!r||r!=-1)return 2u;                                  /* a user file that cannot be read / checked is never replaced */
 else{G=0;
  if(have_style<5u&&style_file.base&&style_file.fill_count){fsrc=style_file.base;F=style_file.fill_count;fo=style_file.fill_off;fe=fill_end(fsrc,fo,F,style_file.size);}}
 if(G>=64u)return 3u;
 u32 tbl=40u+40u*(G+1u),oldbars=bars_hi>bars_lo?bars_hi-bars_lo:0u,bl=gs_len-40u,size=tbl+oldbars+bl+(fe-fo);
 if(size>STYLE_MAX)return 3u;
 for(u32 i=0;i<40;i++)nw[i]=0;nw[0]='B';nw[1]='D';nw[2]='G';nw[3]='1';H(nw,4)=1;{const char *u="User";for(u32 i=0;u[i];i++)nw[8+i]=(u8)u[i];}
 H(nw,32)=(u16)(G+1u);H(nw,34)=(u16)F;W(nw,36)=tbl+oldbars+bl;
 for(u32 g=0;g<G;g++){u8 *t=nw+40+40*g;const u8 *s0=old+40+40*g;for(u32 i=0;i<40;i++)t[i]=s0[i];W(t,32)=W(s0,32)-bars_lo+tbl;}
 {u8 *t=nw+40+40*G;for(u32 i=0;i<40;i++)t[i]=rec[i];W(t,32)=tbl+oldbars;}
 for(u32 i=0;i<oldbars;i++)nw[tbl+i]=old[bars_lo+i];
 for(u32 i=0;i<bl;i++)nw[tbl+oldbars+i]=rec[40+i];
 for(u32 i=0;i<fe-fo;i++)nw[tbl+oldbars+bl+i]=fsrc[fo+i];
 if(drummer_parse(&f,nw,size))return 4u;
 u32 fil[22],done=0;for(u32 i=0;i<22;i++)fil[i]=0;
 if(F_OPEN(fil,gs_file,10u))return 5u;
 for(u32 o=0;o<size;o+=done){u32 k=size-o>512u?512u:size-o;if(F_WRITE(fil,nw+o,k,&done)||done!=k){F_CLOSE(fil);return 5u;}}
 F_CLOSE(fil);gs_count=G+1u;return 0;
}
static void groove_poll(void){
 if(gs_state!=2u||pg_playing())return;
 gs_code=groove_write();if(!gs_code){gs_n++;if(have_style==5u||have_style>=0xfdu)have_style=0xff;}   /* exp42 (the first saved groove did not show): also after a failed / missing User file (0xFD) */   /* the User style is read again */
 gs_line();__asm__ volatile("dsb":::"memory");gs_state=3;
}
/* tests: state | code << 8 | grooves << 16 */
__attribute__((used,retain)) u32 groove_state(void){return gs_state|gs_code<<8|gs_count<<16;}
void session_tick(void); /* playground.c: Settings New Clip / Mixer Opens from pads.txt (UI thread) */
/* exp37: the footer tab "Drummer" reads white while the shown clip is the Drummer's, grey otherwise (page 27 step /
   Drummer view, page 17 Seq view of a one-shot owner). The tab label is only recoloured when our choice differs. */
static void tab_ink(void){
 if(!clips)return;u32 p=PAGE,seq=0,owner=0,v=W((void*)0x300366e8u,0x2c);if(!v)return;
 if(p==0x27&&W((void*)v,0)==0x081a171cu){seq=W((void*)v,0x113e4);owner=W((void*)v,0x113e8);}
 else if(p==0x17&&W((void*)v,0)==0x081a1678u){seq=W((void*)v,0x11cd00);owner=W((void*)v,0x11cd08);}
 else return;
 Clip *c=seq&&owner?clip_of(owner,row_of(seq),0):0;u32 mine=c&&(c->mine||c->on);
 for(u32 k=0;k<6;k++)for(u32 t=0;t<2;t++){u8 *wd=(u8*)0x300366e8u+(t?0xa44u:0x564u)+k*0xd0u;if(B(wd,0x30))continue;u8 *l=wd+0x3c;
  const char *d="Drummer";u32 i=0;while(d[i]&&B(l,0x31+i)==(u8)d[i])i++;if(d[i]||B(l,0x31+i))continue;
  if(B(wd,0xac))return;   /* lit = the Drummer view: native white */
  u8 ink=0xf6u;(void)mine;   /* exp52: the same ink as the other footer tabs (native F6), no "owned" grey / white */ if(B(l,0x53)!=ink){B(l,0x53)=ink;B(l,0x5c)=1;}return;}
}
int slope_tap(void*);void slope_paint(void*,void*); /* slope.c (exp36, exp37) */
int berlin_drum(u32,u32,u32) __attribute__((weak)); /* Berlin view (berlin_view.c, build_ext.py --berlin): frame, encoders / arrows, save / load */
/* exp46 (2 Dec: "two finger scrolling down from the top makes the macro header appear, scrolling from the middle back
   up makes it disappear"): every frame the raw touch report of the UI task (GT911 points, read by 08101C78 into the task
   loop's stack buffer 30018DD8: count +0, point i at +4 + 12 i, y +6 from the bottom) - two fingers moving together
   90 px down from the top area = macros on any page (macro_view_set 2), up from below it = back to the page's row. */
int macro_overlay(void),macro_armed(void),macro_snapshot(u32,void*);void macro_view_set(int),macro_disarm(void);   /* macro_ui.c */
static int g_y0;static u8 g_on,g_done,g_mine,g_map,g_back;static u32 g_cnt;
static void gesture(void){const u8 *t=(const u8*)0x30018dd8u;u32 n=H(t,0);if(n<2||n>5){g_on=0;return;}
 int y=480-((int)(short)H(t,6)+(int)(short)H(t,18))/2;if(!g_on){g_on=1;g_done=0;g_y0=y;return;}if(g_done)return;
 int d=y-g_y0;
/* exp47 ("getting it back proves to be difficult in many views"): the same two-finger swipe down from the top
    toggles - on when off, off when on (also while a macro is armed for mapping); the swipe up from the middle still closes */
 int close=(g_y0<140&&d>90&&(macro_overlay()||g_map))||(g_y0>=140&&d<-90&&(macro_overlay()||g_map));
 if(close){if(g_map)macro_disarm();g_map=0;g_back=0;macro_view_set(0);g_mine=0;g_done=1;}
 else if(g_y0<140&&d>90){macro_view_set(2);g_mine=1;g_done=1;}}
/* exp46 ("when tapping on a macro in our new header function it doesn't switch back to the original header for me to
   make the mapping possible"): a tap on a macro of the two-finger row arms it (macro_ui.c macro_touch) - the row steps
   aside, the page's own header is back (the armed macro shows in the lower-left readout); the first parameter tapped
   is mapped (macro_ui.c tap_map), then the macro disarms and the row comes back; disarmed without a mapping = back too. */
static void map_tick(void){
 u32 sn[64];   /* MacroDisplay (macro_display.h): value, count, armed, ... */
 if(g_mine&&!g_map&&macro_overlay()&&macro_armed()){g_map=(u8)macro_armed();g_cnt=macro_snapshot(g_map-1u,sn)?sn[1]:0;macro_view_set(0);return;}
 if(g_back){if(macro_overlay()||!g_mine)g_back=0;else macro_view_set(2);}   /* the row comes back as soon as the page has a header bar */
 if(!g_map)return;
 if(!macro_armed()||(macro_snapshot(g_map-1u,sn)&&sn[1]>g_cnt)){if(macro_armed())macro_disarm();g_map=0;g_back=1;}
}
__attribute__((noinline)) int drum(u32 op,u32 a,u32 b){
 if(berlin_drum){int r=berlin_drum(op,a,b);if(r)return r;}
 {void arr_tick(void);int arr_hw(u32,u32*);int arr_paint(void*,void*);   /* exp48: the Song page Arrange view (arrange.c) */
  if(op==1){u32 mq_t(void);void mq_add(u32,u32);u32 t0=mq_t();arr_tick();mq_add(5,t0);}if(op==4&&arr_hw(a,(u32*)b))return 1;if(op==18&&arr_paint((void*)a,(void*)b))return 0;
  void arr_save(void*,void*);void arr_load(void*,void*);void arr_adopt(u32,u32);if(op==6)arr_save((void*)a,(void*)b);if(op==7)arr_load((void*)a,(void*)b);if(op==11)arr_adopt(a,b);}
 if(op==1){void msd_tick(void);msd_tick();}   /* exp51: the Multisample dashboard graphs (msdash.c) */
 if(op==1){session_tick();groove_tick();tab_ink();gesture();map_tick();}   /* Settings from pads.txt, filter slopes: not the Drummer's, run in any case */
 {int cv_pg_drum(u32,u32,u32);if((op==4||op==17)&&cv_pg_drum(op,a,b))return 1;}
 if(op==20)return 1;   /* exp46: one-finger header swipes no longer switch the macros (two fingers do, gesture() below) */
 if(op==17)return slope_tap((void*)a);      /* exp36: a tap on a header cell (macro_ui.c) */
void hold_watch(u32,const u32*);if(op==4)hold_watch(a,(const u32*)b);
{u32 i=a>>16;if(op==4&&(a&0xffffu)==0xafu&&(i==1u||i==8u)&&B(MODEL,0x12c)==0x17u){   /* exp49c: Up/Down pick the melodic Euclid row */
  u32 piano_eu_row(void*);void *r=(void*)W((void*)0x300366e8u,0x2c);
  if(r&&W(r,0)==0x081a1678u){u32 row=piano_eu_row(r);if(row){int n=(int)row-1+(i==8u?1:-1);if(n>=0&&n<4){
#ifdef EXT_FW171
   void piano_eu_pick(void*,u32);piano_eu_pick(r,(u32)n);   /* p171 s16: 081C85A4 is the 1.6.8 exp47 image; on 1.7.1 it ran into our code and crashed (emulator) */
#else
   NFN(0x081c85a4,void(*)(void*,u32))(r,(u32)n);
#endif
   }return 1;   /* piano_eu_pick (static in melodic_eu.c, 1.6.8 exp47 image) */}}}}
int mst_hw(u32);if(op==4&&mst_hw(a))return 1;   /* exp44: Left / Right page the melodic Steps cells */   /* exp43: which message makes a LAUNCH / MIXER tap "used" */
 if(op==18){slope_paint((void*)a,(void*)b);return 0;}  /* exp36: an encoder bar painted (playground_ui.c pg_bar_paint) */
 if(!mem_ok())return 0; /* exp33 (A11): no SDRAM for the Drummer's state: it is off (footer and views as without it) */
 switch(op){
  case 0:return view()!=0;
  case 1:writer();return 0;
  case 2:{void sk_tick_r(void);sk_tick_r();}view_tick((void*)a,(void*)b);return 0;   /* exp3s: page 27's frame tick runs Shift (seqview.c) */
  case 3:return paint((void*)a,(void*)b);
  case 4:return view()&&ovl_use(OVL_DRM)&&hw(a&0xffffu,a>>16,(u32*)b);
  case 5:return view_event((void*)a,(u8*)b);
  case 6:save((void*)a,(void*)b);return 0;
  case 7:load((void*)a,(void*)b);return 0;
  case 8:if(view()&&ovl_use(OVL_DRM)){menu((u8*)a);return 1;}return 0;   /* exp3s: 1 = the Drummer took the burger */
  case 9:if(b){enter((void*)a,1);return 1;}enter(0,0);return 0;
  case 10:return 1;
  case 11:for(u32 i=0;i<8;i++)if(tracks[i].used&&tracks[i].owner==a)tracks[i].owner=b;for(u32 i=0;i<CLIPS;i++)if(clips[i].owner==a){clips[i].owner=b;clips[i].seq=0;}return 0;
  case 19:{Clip *c=view()?shown():0;return c?claim(c):0;}   /* tests: what the first touch of a Drummer value does (claim) */
  case 12:return (int)(u32)select_label(); /* exp29: the Select footer label in the Drummer view ("Store" / "Back"), else 0 */
  case 14:case 15:case 16:return view()&&ovl_use(OVL_DRM)&&touch(op,a,(u32*)b); /* exp32: step view touches (takes, down, up) */
  case 13:{Clip *c=shown();if(!c)return -9999;   /* tests (DRUMMER suite): a value of the shown clip */
   if(a<16)return get(c,a);if(a==16)return (int)row_sel;if(a==17)return (int)(c->mem_on|c->mem_back<<1);
   if(a==18)return c->due;if(a==19)return drummer_fill_kind(&c->s,(u32)c->key);if(a==20)return c->key;
   if(a==21)return (int)c->playing;if(a==22)return (int)c->on;if(a==23)return (int)c->heard;if(a==24)return (int)real_bars(c);
   if(a==27)return c->s.fill_amt;if(a==28)return 0;
   if(a==30)return (int)(c->s.hand_ride|c->s.cross_stick<<1|c->s.crash_off<<2|(u32)c->s.follow<<4);if(a==31)return (int)(c->ask|list_open<<1);
   if(a==32)return (int)(alt[0]|alt[1]<<1|alt[2]<<2);if(a==33)return c->s.dynamics;if(a==34)return tempo();if(a==36)return (int)(c->mine|c->on);if(a==37)return (int)c->sum;if(a==38)return (int)clip_sum(seq_of(c->owner,c->row));if(a==35)return (int)c->row;if(a==29)return drummer_fill_len(&c->s);
   if(a==25){int n=0;for(u32 k=0;k<MAXBAR;k++)n+=whole(c,k,c->kb[k])&&c->kb[k];return n;}return (int)c->gen;}
 }
 return 0;
}

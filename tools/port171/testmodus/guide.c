/* Gefuehrter Pruefdurchgang (guided test run) for the 1.7.1 Playground Testmodus. docs/port-1.7.1/PRUEFUNG.md.
 * GPL-3.0-or-later. #included by rec.c inside its OVL_TST overlay section (shares St / Seen / Q / SNPRINTF / reserve /
 * commit / flush); gd_boot() is boot-only code (section .ovl.boot, called once from playground.c init_rest).
 *
 * Testmodus value 4 ("Pruefung"; Settings cell or \Playground\testmodus.on = "4"): records like "Taste" (photos only on
 * the key combination) and shows the next task from \Playground\pruefung.txt as a 32-px banner on the screen:
 *   "7/39  Tippe auf einen gesetzten Step"
 *   RIGHT held + LEFT  = done: photo, events.csv "task_done,<id>,n,<photo>"; the banner turns green for 2 s
 *                        ("7/39 erledigt  Foto 0012  (nochmal = geht nicht)"), then the next task
 *   the same again within those 2 s = "geht nicht": a second photo, "task_fail,<id>,n,<photo>" for the same task, red
 *                        banner. Each combination on its own leaves the page as it was (TESTMODUS.md scan); a long
 *                        hold does not (1.7.1 repeats a held arrow: INST Kit pad, Scenes), LEFT->RIGHT does not either.
 * The banner is not in the photos: it is hidden from the moment the combination is pressed, a full repaint runs and the
 * photo is taken >= 100 ms later (as the "Foto" hint, TESTMODUS.md). Progress survives a restart: \Playground\pr.pos
 * ("P1 <image crc> <list hash> <next> <done> <skipped>"), used only for the same image and the same pruefung.txt.
 *
 * pruefung.txt (UTF-8, tools/testlog/make_pruefung.py): one task per line "ID|P|Anweisung|Erwartet|Pruefung", '#' =
 * comment. The firmware keeps ID (<= 11 chars), P (o = top, m = middle, u = above the footer) and the instruction
 * (<= 100 chars, umlauts mapped onto the font's extra glyphs); the rest is for read_testlog.py. At most GD_MAX tasks. */
#define F_READ NFN(0x081226c8,u32(*)(void*,void*,u32,u32*))
#define GD_MAX 120u
#define GD_POOL 6144u
#define GD_AGAIN_MS 3000u   /* the green "erledigt": a second combination in this time = geht nicht (s17: 2 s -> 3 s, hardware exp3j: the owner came 2.3 s late) */
#define GD_FLASH_MS 1200u
/* .bss (SDRAM; filled at boot, read by the overlay) */
u16 gd_off_b[107];u32 gd_col_b[1367];   /* = gd_font.h GD_NGLYPH+1, GD_NCOL (checked in gd_boot) */
u8 gd_pool[GD_POOL];u16 gd_task[GD_MAX];
u32 gd_n,gd_hash,gd_start,gd_ok0,gd_fail0,gd_file;   /* gd_file: 1 pruefung.txt read, 2 + pr.pos matched */

/* ---------------- boot-only (ext.bin at the slot address; never called again) ---------------- */
#pragma clang section text=".ovl.boot" rodata=".ovl.boot.ro"
#include "gd_font.h"
static const char gd_path[]="\\Playground\\pruefung.txt",gd_ppath[]="\\Playground\\pr.pos";
static u32 gd_map(u32 lead,u32 v){   /* UTF-8 -> glyph code 127.. (make_gdfont.py EXTRA 'äöüÄÖÜß–…·°') */
 static const u16 c3[7]={0xa4,0xb6,0xbc,0x84,0x96,0x9c,0x9f};
 if(lead==0xc3u){for(u32 i=0;i<7u;i++)if(v==c3[i])return 127u+i;}
 else if(lead==0xe2u){if(v==0x8093u)return 134u;if(v==0x80a6u)return 135u;if(v==0x8692u)return '>';}
 else if(lead==0xc2u){if(v==0xb7u)return 136u;if(v==0xb0u)return 137u;}
 return '?';
}
static u32 gd_hex(const u8 **pp){const u8 *p=*pp;u32 v=0;while(*p==' ')p++;
 for(;;p++){u32 c=*p;if(c>='0'&&c<='9')v=v*16u+c-'0';else if(c>='a'&&c<='f')v=v*16u+c-'a'+10u;else break;}*pp=p;return v;}
static u32 gd_dec(const u8 **pp){const u8 *p=*pp;u32 v=0;while(*p==' ')p++;for(;*p>='0'&&*p<='9';p++)v=v*10u+*p-'0';*pp=p;return v;}
void gd_boot(void){
 _Static_assert(sizeof gd_off_b==sizeof gd_font_off&&sizeof gd_col_b==sizeof gd_font_col,"gd_font.h size");
 for(u32 i=0;i<=GD_NGLYPH;i++)gd_off_b[i]=gd_font_off[i];
 for(u32 i=0;i<GD_NCOL;i++)gd_col_b[i]=gd_font_col[i];
 u32 fil[22],got=0;u8 b[256];for(u32 i=0;i<22u;i++)fil[i]=0;
 if(F_OPEN(fil,gd_path,1u))return;
 u32 h=0x811c9dc5u,f=0,k=0,start=0,len=0,lead=0,need=0,acc=0,comment=0,bol=1;   /* f: field of the line */
 for(;;){
  if(F_READ(fil,b,sizeof b,&got)||!got)break;
  for(u32 i=0;i<got;i++){
   u32 c=b[i];h=(h^c)*0x01000193u;
   if(c=='\r')continue;
   if(c=='\n'){
    if(!bol){if(!comment&&f>=2u&&len&&gd_n<GD_MAX){gd_pool[k++]=0;gd_task[gd_n++]=(u16)start;}else k=start;}
    f=0;len=0;comment=0;bol=1;need=0;continue;}
   if(bol){bol=0;start=k;if(c=='#'||k+130u>GD_POOL)comment=1;else gd_pool[k++]='o';}
   if(comment)continue;
   if(c=='|'){if(f==0u&&!len)comment=1;if(f==0u||f==2u)gd_pool[k++]=0;f++;if(f==2u)len=0;continue;}
   if(f==1u){if(c=='o'||c=='m'||c=='u')gd_pool[start]=(u8)c;continue;}
   if(f!=0u&&f!=2u)continue;
   if(c>=0x80u){if(c>=0xc0u){lead=c;need=c>=0xe0u?2u:1u;acc=0;continue;}if(!need)continue;acc=acc<<8|c;if(--need)continue;c=gd_map(lead,acc);}
   if(c<32u)c=' ';
   if(f==0u){if(len<11u){gd_pool[k++]=(u8)c;len++;}}
   else if(len<112u){gd_pool[k++]=(u8)c;len++;}
  }
  if(got<sizeof b)break;
 }
 if(!bol&&!comment&&f>=2u&&len&&gd_n<GD_MAX){gd_pool[k++]=0;gd_task[gd_n++]=(u16)start;}   /* a last line without a line end */
 F_CLOSE(fil);gd_hash=h;gd_file=1;
 for(u32 i=0;i<22u;i++)fil[i]=0;
 if(F_OPEN(fil,gd_ppath,1u))return;
 got=0;F_READ(fil,b,63u,&got);F_CLOSE(fil);b[got<63u?got:63u]=0;
 const u8 *p=b;if(p[0]!='P'||p[1]!='1')return;p+=2;
 u32 img=gd_hex(&p),hh=gd_hex(&p),nx=gd_dec(&p),ok=gd_dec(&p),fl=gd_dec(&p);
 if(img==W((void*)0x38000000u,20)&&hh==gd_hash&&nx<=gd_n){gd_start=nx;gd_ok0=ok;gd_fail0=fl;gd_file=2;}
}
#pragma clang section text=".ovl.tst" rodata=".ovl.tst.ro"

/* ---------------- overlay OVL_TST: UI thread ---------------- */
/* what the banner shows: rows y..y+31, background, colour of line[0..split) and of the rest */
typedef struct {u32 y,bg,c1,c2,split,w;u8 line[160];} Bn;   /* w: columns 0..w-1 (exp3j2: only as wide as the text) */
typedef struct {u32 on,cur,ok,fail,capw,shots0,until,flash,drawn,y,end,mem;u8 line[160];u32 split;
 Bn want,shown;u32 sa[2],sd[2];u32 *save[2];} Gd;   /* sa/sd/save: per surface slot (+78/+88) its address, banner drawn, saved pixels */
static Gd gd;
static const char gd_f_line[]="%d,%s,%02x,%d,%s,%d,%d\r\n",gd_f_pos[]="P1 %08x %08x %d %d %d\r\n",gd_f_hash[]="%08x",gd_f_num[]="%d/%d  ",
 gd_e_list[]="task_list",gd_e_start[]="task_start",gd_e_done[]="task_done",gd_e_fail[]="task_fail",gd_e_end[]="task_end",gd_e_nomem[]="task_nomem",
 gd_pos_name[]="|Playground|pr.pos",
 gd_t_done[]="erledigt",gd_t_skip[]="geht nicht",gd_t_photo[]="  Foto %04d",gd_t_nophoto[]="  (kein Foto)",gd_t_again[]="   (JETZT nochmal = geht nicht)",gd_t_hint[]="   \x88 2x Foto-Taste = geht nicht",
 gd_t_end[]="Pr\x81" "fung fertig: %d erledigt, %d geht nicht. Ausschalten, Testlog hochladen.",
 gd_t_none[]="Pr\x81" "fung: keine Aufgaben (Playground\\pruefung.txt fehlt oder leer)";
/* colours: alpha 15, CLUT index (Playground palette: 0 black, 2 white, 3 grey, 4 red, 5 green, 7 blue, 11 orange) */
enum {GD_BG=0xf3u,GD_TXT=0xf2u,GD_NUM=0xf7u,GD_INK=0xf0u,GD_OK=0xf5u,GD_BAD=0xf4u};
static void gd_log(St *t,const char *ev,const char *a,int b,int c){
 if(t->len>sizeof(t->text)-160u){if(tst_q)flush(t,tst_q);if(t->len>sizeof(t->text)-160u){t->drops++;return;}}
 int n=SNPRINTF(t->text+t->len,160,gd_f_line,(int)NOW,ev,(u32)B(MODEL,0x12c),(int)CPU_FIGURE(MODEL),a,b,c);
 if(n>0&&n<160)t->len+=(u32)n;t->lines++;
}
static const char *gd_id(u32 i){return (const char*)gd_pool+gd_task[i]+1;}
static const u8 *gd_text(u32 i){const u8 *p=gd_pool+gd_task[i]+1;while(*p)p++;return p+1;}
static u32 gd_ypos(u32 i){u8 c=gd_pool[gd_task[i]];return c=='u'?396u:c=='m'?224u:0u;}
static void gd_save(Q *q,Gd *g){
 char l[64];int n=SNPRINTF(l,sizeof l,gd_f_pos,W((void*)0x38000000u,20),gd_hash,(int)g->cur,(int)g->ok,(int)g->fail);u32 room=0;if(n<=0)return;
 Rec *h=reserve(q,(u32)n,&room);if(!h)return;for(int i=0;i<n;i++)((u8*)(h+1))[i]=(u8)l[i];
 char nm[20];for(u32 i=0;i<sizeof gd_pos_name;i++)nm[i]=gd_pos_name[i]=='|'?'\\':gd_pos_name[i];commit(q,h,(u32)n,0x0au,nm);   /* FA_CREATE_ALWAYS|FA_WRITE */
}
/* the banner line: "n/N  " (split = its length) + text; c (127..) are the font's extra glyphs; \x81 in our literals = ü */
static u32 gd_put(u8 *d,u32 k,const char *s){for(;*s&&k<159u;s++)d[k++]=(u8)(*s=='\x81'?129u:*s);d[k]=0;return k;}
static void gd_compose(Gd *g){
 u32 k=(u32)SNPRINTF((char*)g->line,16,gd_f_num,(int)g->cur+1,(int)gd_n);g->split=k-2u;
 const u8 *s=gd_text(g->cur);for(;*s&&k<159u;s++)g->line[k++]=*s;g->line[k]=0;
 gd_put(g->line,k,gd_t_hint);   /* p171 s17 (exp3j: did not know that twice = geht nicht): the rule on every task */
}
/* a surface {u32 address, u16 width +4, u16 height +6, ...} (native surface init 08170BC2; as rec.c shown(), exp3h2) */
static u8 *gd_surf(u32 off){u8 *s=GFX+off;u32 a=W(s,0);
 if(H(s,4)!=480u||H(s,6)!=1280u||a<0xc0000000u||a>=0xc8000000u||(a&3u))return 0;return (u8*)a;}
/* The banner is drawn into BOTH surfaces (+78/+88: the shown one and the one being drawn). exp3h3 (hardware exp3h2):
   1.7.1 does not repaint every region in both buffers after a full-repaint request, so pixels we leave behind stay
   (the "Foto" hint left a shadow). Therefore every word we overwrite is saved first (80 KB, native heap, once) and put
   back when the banner goes - except where the UI has drawn over the banner meanwhile (that word is the UI's now).
   A word of the banner differs from the frame buffer -> the UI drew there -> it is the new "underneath". */
typedef struct {const Bn *b;u32 ci,gc,gw;const u32 *col;u32 lut[2][16];} It;
static void gd_it(It *it,const Bn *b){it->b=b;it->ci=0;it->gc=0;it->gw=0;it->col=0;
 for(u32 i=0;i<16u;i++){u32 v1=0,v2=0;for(u32 k=0;k<4u;k++){v1|=(i>>k&1u?b->c1:b->bg)<<(8u*k);v2|=(i>>k&1u?b->c2:b->bg)<<(8u*k);}it->lut[0][i]=v1;it->lut[1][i]=v2;}}
static void gd_next(It *it,u32 x,u32 *w){   /* the 8 words of glass column x (call for x = 0, 1, 2, ...) */
 u32 m=0;
 if(x>=12u){if(it->gc>=it->gw){u32 ch=it->b->line[it->ci];if(ch){it->ci++;if(ch<32u||ch>=32u+106u)ch='?';u32 o=gd_off_b[ch-32u];it->col=gd_col_b+o;it->gw=gd_off_b[ch-31u]-o;it->gc=0;}else it->gw=0;}
  if(it->gc<it->gw)m=it->col[it->gc++];}
 const u32 *l=it->lut[it->ci<=it->b->split?0:1];for(u32 k=0;k<8u;k++){w[k]=l[m&15u];m>>=4;}
}
static u32 *gd_col(u8 *fb,u32 y,u32 x){return (u32*)(fb+(1279u-x)*480u+y);}
static void gd_restore(Gd *g){
 for(u32 k=0;k<2u;k++){if(!g->sd[k])continue;g->sd[k]=0;u8 *fb=gd_surf(k?0x88u:0x78u);if(!fb||(u32)fb!=g->sa[k]||!g->save[k])continue;
  It it;gd_it(&it,&g->shown);u32 w[8],*sv=g->save[k];
  for(u32 x=0;x<g->shown.w;x++){gd_next(&it,x,w);u32 *d=gd_col(fb,g->shown.y,x);for(u32 i=0;i<8u;i++,sv++)if(d[i]==w[i])d[i]=*sv;}}
 g->drawn=0;
}
static void gd_paint(Gd *g){
 if(g->drawn){const u8 *a=(const u8*)&g->want,*b=(const u8*)&g->shown;for(u32 i=0;i<sizeof(Bn);i++)if(a[i]!=b[i]){gd_restore(g);break;}}
 g->shown=g->want;
 for(u32 k=0;k<2u;k++){u8 *fb=gd_surf(k?0x88u:0x78u);if(!fb||(k&&fb==gd_surf(0x78u)))continue;
  if((u32)fb!=g->sa[k]){g->sa[k]=(u32)fb;g->sd[k]=0;}
  It it;gd_it(&it,&g->shown);u32 w[8],*sv=g->save[k],had=g->sd[k];
  for(u32 x=0;x<g->shown.w;x++){gd_next(&it,x,w);u32 *d=gd_col(fb,g->shown.y,x);
   for(u32 i=0;i<8u;i++){u32 c=d[i];if(sv){if(!had||c!=w[i])*sv=c;sv++;}d[i]=w[i];}}
  g->sd[k]=1;}
 g->drawn=1;g->y=g->shown.y;
}
static void gd_draw(Gd *g,u32 y,u32 bg,u32 c1,u32 c2){
 Bn *b=&g->want;b->y=y;b->bg=bg;b->c1=c1;b->c2=c2;b->split=g->split;u32 i=0;for(;i<159u&&g->line[i];i++)b->line[i]=g->line[i];for(;i<160u;i++)b->line[i]=0;
 /* exp3j2 (hardware exp3j: the plain background right of the text flickered on Tracks - the UI repaints that stretch in one
    buffer - and a stripe stayed at the right edge): the banner ends 12 columns after the text */
 u32 wd=24u;for(i=0;b->line[i];i++){u32 ch=b->line[i];if(ch<32u||ch>=32u+106u)ch='?';wd+=gd_off_b[ch-31u]-gd_off_b[ch-32u];}b->w=wd<1280u?wd:1280u;
 gd_paint(g);
}
/* the saved pixels: 2 x 1280 x 32 bytes from the native bump heap (as the recorder's ring, 1 MB stays free) */
static void gd_alloc(Gd *g){
 u32 sz=2u*1280u*32u,cur=HEAP_PTR,end=HEAP_END;g->mem=2;
 if(cur<0xc0000000u||end>0xc8000000u||cur>end||end-cur<sz+64u+MARGIN)return;
 u32 a=ALLOC(sz+64u);if(a!=cur)return;a=(a+31u)&~31u;g->save[0]=(u32*)a;g->save[1]=(u32*)(a+sz/2u);g->mem=1;
}
static void gd_hide(St *t,Gd *g,u32 now){
 if(!g->drawn)return;gd_restore(g);if((int)(now+100u-t->clean_at)>0)t->clean_at=now+100u;
}
static void gd_begin(St *t,Gd *g){
 if(g->end)return;
 if(g->cur<gd_n){gd_log(t,gd_e_start,gd_id(g->cur),(int)g->cur+1,(int)gd_n);gd_compose(g);g->end=0;}
 else{gd_log(t,gd_e_end,s_empty,(int)g->ok,(int)g->fail);g->end=1;}
}
/* switched away from Pruefung (Settings): take the banner off the screen */
static void gd_off(St *t,u32 now){Gd *g=&gd;gd_hide(t,g,now);g->on=0;}
static void gd_frame(St *t,Seen *s,Q *q,u32 now){
 Gd *g=&gd;
 if(tst_mode!=4u){gd_off(t,now);return;}
 s->due=now;                                   /* the banner is drawn every frame */
 if(!g->on){char hs[12];g->on=1;g->cur=gd_start;g->ok=gd_ok0;g->fail=gd_fail0;g->shots0=t->shots;g->capw=0;g->until=0;g->flash=0;g->end=0;
  if(!g->mem)gd_alloc(g);
  SNPRINTF(hs,sizeof hs,gd_f_hash,gd_hash);gd_log(t,gd_e_list,hs,(int)gd_n,(int)gd_start+1);
  if(g->mem!=1u)gd_log(t,gd_e_nomem,s_empty,0,0);   /* no room for the saved pixels: the banner can leave traces */
  if(gd_n)gd_begin(t,g);}
 if(!gd_n){if(s->cap||t->armed){gd_hide(t,g,now);return;}gd_put(g->line,0,gd_t_none);g->split=0;gd_draw(g,0,GD_BAD,GD_INK,GD_INK);return;}
 /* the key combination (rec.c events / capture): armed = LEFT went down while RIGHT is held; cap = both released */
 if(s->cap)g->capw=1;
 else if(g->capw){                             /* the capture ran this frame (photo, or shot_fail / shot_drop) */
  g->capw=0;u32 ph=t->shots!=g->shots0?t->shots:0;g->shots0=t->shots;s->hint=0;   /* no "Foto" hint: the banner says it */
  u32 again=g->flash==1u&&(int)(now-g->until)<0&&g->cur;
  if(again||!g->end){
   u32 n=again?g->cur-1u:g->cur;gd_log(t,again?gd_e_fail:gd_e_done,gd_id(n),(int)n+1,(int)ph);
   if(again){g->ok--;g->fail++;}else{g->ok++;g->cur++;}
   u32 k=(u32)SNPRINTF((char*)g->line,16,gd_f_num,(int)n+1,(int)gd_n);g->split=0;
   k=gd_put(g->line,k,again?gd_t_skip:gd_t_done);
   if(ph)k+=(u32)SNPRINTF((char*)g->line+k,20,gd_t_photo,(int)ph);else k=gd_put(g->line,k,gd_t_nophoto);
   if(!again)gd_put(g->line,k,gd_t_again);
   g->flash=again?2u:1u;g->until=now+(again?GD_FLASH_MS:GD_AGAIN_MS);gd_save(q,g);
  }
 }
 /* what the banner shows this frame */
 if(g->capw||t->armed){gd_hide(t,g,now);return;}   /* hidden for the photo */
 if(g->flash&&(int)(now-g->until)<0){gd_draw(g,g->y,g->flash==1u?GD_OK:GD_BAD,GD_INK,GD_INK);return;}
 if(g->flash){g->flash=0;gd_hide(t,g,now);gd_begin(t,g);}
 if(g->end){u32 k=(u32)SNPRINTF((char*)g->line,160,gd_t_end,(int)g->ok,(int)g->fail);
  for(u32 i=0;i<k;i++)if(g->line[i]==0x81u)g->line[i]=129u;g->split=0;gd_draw(g,0,GD_OK,GD_INK,GD_INK);return;}
 u32 y=gd_ypos(g->cur);if(g->drawn&&y!=g->y)gd_hide(t,g,now);
 gd_draw(g,y,GD_BG,GD_NUM,GD_TXT);
}

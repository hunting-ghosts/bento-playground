"""P168 exp8: the FX button views "Mod FX | Send FX | XY Pads" (decisions 13 Nov 2026). 1.6.8 only.

Emulator evidence, not hardware evidence. The native FX Settings page view (ctor 08149014) is built in the ARM
emulator on the built candidate, with its five patched vtable slots (port/fxv_168.py) running our code; the native
model getters/setters and the native section-group layout/paint are hooked or run as the oracle. On 1.6.1 none of it
is in the build.
"""
import sys as _s,pathlib as _p;_s.path.insert(0,str(next(p for p in _p.Path(__file__).resolve().parents if (p/'eu4_work/integration/native_ids.py').exists())/'eu4_work/integration'));import native_ids as N
import os,struct,sys,unittest
from pathlib import Path
import numpy as np
from unicorn import UC_HOOK_CODE
from unicorn.arm_const import UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3,UC_ARM_REG_PC,UC_ARM_REG_LR,UC_ARM_REG_SP
from test_integration import Fixture,UU,IMAGE,MANIFEST,CANDIDATE
# 1.6.8 native flash addresses come from the untranslated port module (like test_xy_send), so make_tree does not
# re-translate them as if they were 1.6.1 addresses.
if N.BENTO_FW>=168:
 sys.path.insert(0,str(Path(__file__).resolve().parent/'port'));import fxv_168 as FXV;sys.path.pop(0)
 CTOR=FXV.VIEW_CTOR;SETUP=FXV.VIEW_SETUP;SET_SECTION=FXV.SET_SECTION;GET=FXV.UI_GET;THANDLE=FXV.TRACK_HANDLE
 POST=FXV.MODEL_POST;COLOUR=FXV.TRACK_COLOUR;REGBUILD=FXV.REGISTRY_BUILD;NAV=FXV.FX_PAGE_NAV;COMMIT=FXV.SLOT_COMMIT
 NAME=FXV.NAME_GET;TURN=FXV.CELL_TURN;VIEW_EVENT=FXV.VIEW_EVENT;HISTORY_RESET=FXV.HISTORY_RESET;FILL=FXV.FILL;CHILD_PAINT=FXV.CHILD_PAINT;TAB_FLAGS=FXV.ROOT_TAB_FLAGS

FV=0x240416bc;FV_TAG=0x46560000   # RAM state word (not address-translated)
SG=0x9180;VIEW=0xc0010000  # inside the mapped SDRAM window (0xc0000000+0x400000), below the fixture allocator cursor
# native type value <-> list index: Flanger+Dist 0, Chorus 1, Phaser 2  (list order Chorus, Phaser, Flanger+Dist)
LIST=[1,2,0]           # list index -> native type
KEEP=[]
# exp28: the pictures moved into the SD-card extension (tools/ext/port/fxpic.c, hook 5); exp39: they are the overlay 1 of
# ext_ovl.bin (tools/ext/port/ovl.c), placed in the slot here. The fixture puts the ext.bin built
# for this very image into SRAM4 and marks it loaded (state word 24048A5C = 2), as the loader does after its checks.
_EXT=[]
def load_ext(f):
 if N.BENTO_FW<168:return
 if not _EXT:
  import tempfile,struct as _st
  repo=next((p for p in [Path(os.environ.get('BENTO_REPO','/nonexistent'))]+list(Path(__file__).resolve().parents) if (p/'tools/ext/port/build_ext.py').exists()),None)
  if repo is None:raise unittest.SkipTest('tools/ext/port/build_ext.py not found (set BENTO_REPO)')
  sys.path.insert(0,str(repo/'tools/ext/port'));import build_ext as BE;sys.path.pop(0)
  out=Path(tempfile.mkdtemp())/'ext.bin';r=BE.build(Path(CANDIDATE),out,BE.DEFAULT)
  o=(out.parent/'ext_ovl.bin').read_bytes();n=_st.unpack_from('<I',o,28)[0]
  fx=next(o[off:off+ln] for i,off,ln,_ in (_st.unpack_from('<4I',o,32+16*k) for k in range(n)) if i==1)
  _EXT.append((out.read_bytes(),r['slot'],fx,r['symbols']['ovl_cur']))
 b,slot,fx,cur=_EXT[0];base=int('38000000',16)
 try:f.u.mem_map(base,0x10000)
 except Exception:pass
 # exp39: the FX pictures are the overlay 1 (ovl.c): put it in the slot and mark it current, as ovl_use does
 try:f.u.mem_map(int('c7fd0000',16),0x30000)   # the extension's .bss (SDRAM; exp38; exp54: 192 KB from C7FD0000)
 except Exception:pass
 f.u.mem_write(base,b+bytes(0x10000-len(b)));f.u.mem_write(slot,fx);f.w(cur,1);f.w(int('24048a5c',16),2)

def stock_1_6_1():
 s=os.environ.get('BENTO_STOCK_IMAGE')
 if not s or N.BENTO_FW!=161:raise unittest.SkipTest('1.6.1 build only')
 return Path(s)


class FxView(Fixture):
 """Build the native FX Settings view (page 0B) with its three/four sections and drive our slots."""
 def __init__(self,outs,ntype=1,section=0,vals=None):
  super().__init__();KEEP.append(self);self.outs=list(outs);self.ntype=ntype;self.posts=[];self.navs=[]
  self.vals={0x103:ntype,0x15c:450,0x15d:600,0x15e:550,0x163:400,0x36:280,0x37:0,
             0x167:450,0x168:300,0x164:600,0x165:500,0x166:350,  # run 16: chorus/phaser keys (1.6.8)
             0xe7:400,0xd1:1,0xcf:600,0xf3:500,0xec:1,0xeb:1,0xea:7,0xe9:500,
             0x1b6:0,0x1a1:2,0x1a9:620,0x1aa:450,0x1a6:800,0x1a5:100,0x18c:30,0x19a:0,0x1ad:0,0x1ac:400}
  self.vals.update(vals or {}) # run 17: e.g. Reverb mode Shimmer before the native page is built
  self.u.hook_add(UC_HOOK_CODE,self.fxhook)
  load_ext(self)
  self.force_registry=True;self.call(REGBUILD,0);self.force_registry=False
  self.v=VIEW;self.call(CTOR,self.v)
  for i,x in enumerate((0,0,1280,480)):self.w(self.v+4+4*i,x)
  tbl=[[0x103,0,0,0,0,0,0x36,0x37],[0xe7,0xd1,0xcf,0xf3,0xec,0xeb,0xe9,0],
       [0x1b6,0x1a1,0x1a9,0x1aa,0x1a6,0x1a5,0x18c,0x19a],[0,0,0,0,0,0,0x1ad,0x1ac]] # exp25: Shimmer on encoders 7/8 (patched native row)
  for i,row in enumerate(tbl):
   self.u.mem_write(self.v+0x9538+16*i,struct.pack('<8H',*row))
   if i:self.u.mem_write(self.v+0x9060+0x50*i,struct.pack('<8H',*row))
  for fb in range(4):
   for i in range(8):self.w(self.v+0x9040+0x50*fb+4*i,0x20001000)
  self.call(SETUP,self.v)
  if section:self.call(SET_SECTION,self.v+SG,section)
  self.w(FV,FV_TAG|(section&3))
 def fxhook(self,u,a,n,d):
  r=[u.reg_read(x) for x in (UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3)]
  if a==GET:
   key=r[2];out=r[3]
   if key==0x2d:
    t=struct.unpack('<I',u.mem_read(r[1],4))[0]-1;self.w(out,self.outs[t] if 0<=t<8 else 9);self.ret(1)
   elif key in self.vals:self.w(out,self.vals[key]);self.ret(1)
   else:self.ret(0)
  elif a==THANDLE:self.w(r[2],r[1]+1);self.ret(1)
  elif a==POST:
   e=struct.unpack('<5I',u.mem_read(r[1],20));self.posts.append(e)
   if e[0] in (0xcf,0xd3) and e[2]==0x2d:self.outs[e[1]-1]=e[3]  # the toggle writes the native output setting (run 21: D3)
   elif e[2] in self.vals:self.vals[e[2]]=e[3]            # run 16: the model stores a committed FX value
   self.ret(0)
  elif a==NAME:
   t=struct.unpack('<I',u.mem_read(r[1],4))[0]-1;u.mem_write(r[3],N.native_string(('Track %d'%(t+1)).encode()));self.ret(1)
  elif a==NAV:self.navs.append(r[1]);self.ret()
  elif a==COMMIT:  # run 16: a D4 leaving the view is what the device's model stores (the getter then returns it)
   e=struct.unpack('<5I',u.mem_read(r[1],20))
   if (e[0]&0xffff) in (0xd4,0xcf) and e[2] in self.vals:self.vals[e[2]]=e[3]   # run 21: also a cell's own CF (Left/Right)
 def bar(self,i):return self.r(self.v+SG+0x34+4*i)
 def hidden(self,w):return self.u.mem_read(w+0x30,1)[0]
 def tick(self):self.u.mem_write(0x24078100,struct.pack('<II',0x101,0x24078000));self.call(UU['fxv_tick'],self.v,0x24078100)
 def section(self):return self.r(self.v+SG+0x39c)
 def point(self,x,top):self.w(0x20036000,x);self.w(0x20036004,480-top);return 0x20036000
 def top(self,w):return 480-self.r(w+8)-self.r(w+16)
 def commit(self,key,value):
  """The native encoder path: turn the Mod FX row cell that holds the key (native cell turn, 160 units per step);
  the native cell sends CF, the native FX view turns it into the D4 that leaves the view for the model."""
  b=self.bar(0)
  for c in range(8):
   cell=b+0x38+c*0x468
   if struct.unpack('<H',self.u.mem_read(cell+0x9c,2))[0]==key:break
  else:raise AssertionError('no cell for key %x'%key)
  cur=struct.unpack('<i',self.u.mem_read(cell+0xa0,4))[0];self.call(TURN,cell,((value-cur)*160)&0xffffffff)
  self.report()
 def report(self):
  """The model's change report (event C3) to the view's event slot: the native handler re-reads every value
  through the getter (native setup 081490F4, as on the device after a stored change)."""
  ev=0x20037200;self.u.mem_write(ev,struct.pack('<5I',0xc3,0,0,0,0));self.call(UU['fxv_arrows'],self.v,ev)
 def set_type(self,ntype):
  """Run 21 / exp13: Up/Down (arrow press AE) until the native type is ntype; the Type cell posts its CF (fxv_arrows)."""
  ev=0x20037000
  for _ in range(4):
   if self.vals[0x103]==ntype:break
   self.u.mem_write(ev,struct.pack('<5I',0xae,0,8 if ntype>self.vals[0x103] else 1,0,0));self.call(UU['fxv_arrows'],self.v,ev);self.report();self.tick()
 def picture(self):
  """Run 16: paint our part of the view (native children skipped) and return the picture's column fills
  (x, top, bottom, colour) inside the picture box, plus the track texts."""
  fills=[];texts=[]
  def fill(u,a,n,d):
   x,y,w,h=struct.unpack('<4i',u.mem_read(u.reg_read(UC_ARM_REG_R0),16));fills.append((x,480-y-h,w,h,u.reg_read(UC_ARM_REG_R1)));self.ret()
  def child(u,a,n,d):self.ret()
  def text(u,a,n,d):
   sp=u.reg_read(UC_ARM_REG_SP);st=struct.unpack('<3I',u.mem_read(sp,12))
   texts.append((u.reg_read(UC_ARM_REG_R1),bytes(u.mem_read(st[1],32)).split(b'\0')[0].decode(),st[2]));self.ret()
  hs=[self.u.hook_add(UC_HOOK_CODE,fill,begin=FILL,end=FILL),self.u.hook_add(UC_HOOK_CODE,child,begin=CHILD_PAINT,end=CHILD_PAINT),
      self.u.hook_add(UC_HOOK_CODE,text,begin=UU['pg_text']&~1,end=UU['pg_text']&~1)]
  self.u.mem_write(0x24078100,struct.pack('<II',0x101,0x24078000))
  try:self.call(UU['fxv_paint'],self.v,0x24078100)
  finally:
   for h in hs:self.u.hook_del(h)
  self.texts=texts;self.allfills=fills
  return [(x,t,t+h,c) for x,t,w,h,c in fills if w==2 and 256<=x<1024 and 92<=t<308]   # run 21: picture B, 768 px centred
 def mod(self,**values):
  """Set Mod FX values through the native encoder path, tick (the native tick reads them back) and paint."""
  keys={1:dict(amount=0x167,rate=0x168),2:dict(amount=0x164,rate=0x166,feedback=0x165),
        0:dict(amount=0x15c,rate=0x15d,feedback=0x15e,distortion=0x163)}
  if 'type' in values:self.set_type(values.pop('type'))
  for k,v in values.items():self.commit(keys[self.vals[0x103]][k],v);self.tick()
  self.tick();return self.picture()


MAIN=0xa2   # run 21 (choice B): the white curve at ~70 % (alpha 10), fading at the edges
def colours(cols):return sorted({c for x,t,b,c in cols})
def front(cols):
 """Top edge per x of the white (front) voice."""
 d={}
 for x,t,b,c in cols:
  if c==MAIN:d[x]=min(d.get(x,999),t)
 return [d[x] for x in sorted(d)]
def peaks_ys(ys):
 """Upward peaks of a curve given as its y per column (run 21: the whole curve, also where picture B fades it)."""
 y=[ys[0]]+[v for a,v in zip(ys,ys[1:]) if v!=a]
 return sum(1 for i in range(1,len(y)-1) if y[i]<y[i-1] and y[i]<y[i+1])
def peaks(cols):
 """Upward peaks of the white voice (local minima of its top edge, plateaus counted once)."""
 f=front(cols);y=[f[0]]+[v for a,v in zip(f,f[1:]) if v!=a]
 return sum(1 for i in range(1,len(y)-1) if y[i]<y[i-1] and y[i]<y[i+1])
def extent(cols):
 w=[(t,b) for x,t,b,c in cols if c==MAIN];return max(b for t,b in w)-min(t for t,b in w)
def flat(cols):
 """Columns of the white voice at its highest point (a clipped wave has long flat tops)."""
 f=front(cols);return sum(1 for v in f if v==min(f))


@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 build')
class FxViewsNav(unittest.TestCase):
 def rec(self,out,i):return self.u.mem_read(out+N.HDR(0x74)+i*48,48) if False else None
 def header(self,page):
  p=Fixture();KEEP.append(p);p.registry();p.u.mem_write(0x30024b00+0x12c,bytes([page]))
  out=0x20034000;p.u.mem_write(out,bytes(0x200));p.call(UU['fxv_toolbar'],out,page)
  recs=[]
  for i in range(6):
   r=p.u.mem_read(out+N.HDR(0x74)+i*48,48)
   recs.append((r[:31].split(b'\0')[0].decode('latin1'),r[0x21],r[44]|r[45]<<8))
  return p,recs
 def test_footer_three_views_in_mixing_desk_order(self):
  _,recs=self.header(0x0b)  # FX Settings page, section 0 = Mod FX view
  self.assertEqual([recs[i] for i in (3,4,5)],[('Mod FX',1,0x1066),('Send FX',0,0x1067),('XY Pads',0,0x1068)])
 def test_footer_marks_xy_on_the_xy_page(self):
  _,recs=self.header(0x0c)  # XY page
  self.assertEqual([(recs[i][0],recs[i][1]) for i in (3,4,5)],[('Mod FX',0),('Send FX',0),('XY Pads',1)])
 def test_fx_button_cycles_send_fx_and_xy(self):
  # from the Send FX view (page 0B) the FX button goes to XY (0C); from XY back to Mod FX (0B)
  p=Fixture();KEEP.append(p);p.registry();navs=[]
  p.u.hook_add(UC_HOOK_CODE,lambda u,a,n,d:(navs.append(u.reg_read(UC_ARM_REG_R1)),u.reg_write(UC_ARM_REG_R0,0),u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))) and None,begin=NAV,end=NAV)
  p.w(FV,FV_TAG|1);p.u.mem_write(0x30024b00+0x12c,b'\x0b')      # Send FX view
  self.assertEqual(p.call(UU['fxv_go'],0x30024b00,3),1);self.assertEqual(navs[-1],0x0c)
  p.u.mem_write(0x30024b00+0x12c,b'\x0c')
  self.assertEqual(p.call(UU['fxv_go'],0x30024b00,3),1);self.assertEqual(navs[-1],0x0b)
 def test_fx_button_is_inert_off_the_fx_pages(self):
  p=Fixture();KEEP.append(p);p.registry();p.u.mem_write(0x30024b00+0x12c,b'\x02')
  self.assertEqual(p.call(UU['fxv_go'],0x30024b00,3),0)
 def test_footer_taps_select_the_tapped_view(self):
  p=Fixture();KEEP.append(p);p.registry();navs=[]
  p.u.hook_add(UC_HOOK_CODE,lambda u,a,n,d:(navs.append(u.reg_read(UC_ARM_REG_R1)),u.reg_write(UC_ARM_REG_R0,0),u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))) and None,begin=NAV,end=NAV)
  p.u.mem_write(0x30024b00+0x12c,b'\x0b')
  for tap,page in ((0,0x0b),(1,0x0b),(2,0x0c)):  # Mod FX, Send FX, XY Pads
   p.call(UU['fxv_go'],0x30024b00,tap);self.assertEqual(navs[-1],page)


@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 build')
class FxViewsMod(unittest.TestCase):
 def test_mod_fx_view_hides_delay_and_reverb(self):
  f=FxView([1,0,2,1,1,0,1,3],ntype=1,section=0);f.tick()
  self.assertEqual(f.hidden(f.bar(0)),0)
  self.assertEqual(f.hidden(f.bar(1)),1);self.assertEqual(f.hidden(f.bar(2)),1)
 def test_send_fx_view_hides_mod_fx_only(self):
  f=FxView([0]*8,ntype=1,section=1);f.tick()
  self.assertEqual(f.hidden(f.bar(0)),1)
  self.assertEqual(f.hidden(f.bar(1)),0);self.assertEqual(f.hidden(f.bar(2)),0)
 def test_mod_fx_view_has_no_effect_list_and_shows_the_type_in_encoder_1(self):
  # owner correction (13 Nov): no Chorus/Phaser/Flanger list; the type shows in encoder 1 (native cell) and the picture
  for ntype,label in ((1,b'Chorus'),(2,b'Phaser'),(0,b'Flanger+Dist')):
   f=FxView([0]*8,ntype=ntype,section=0);f.tick()
   for i in range(3):self.assertEqual(f.hidden(f.v+SG+0x44+i*0x70),1,i)   # every section title hidden
   cell=f.bar(0)+0x38
   self.assertEqual(struct.unpack('<i',f.u.mem_read(cell+0xa0,4))[0],ntype)
   self.assertEqual(f.u.mem_read(cell+0xa8+0x31,14).split(b'\0')[0],label)
   f.picture();self.assertFalse([1 for x,t,w,h,c in f.allfills if x==16 and w==180])  # no list frame
 def test_toggle_switches_native_output_1_and_1_w_mod_fx(self):
  f=FxView([0,1,2,3,0,1,2,3],ntype=1,section=0);f.tick()
  # tap track 0 (output "1" = 0): routes it through Mod FX -> output 1 ("1 w/ Mod FX")
  # run 21 (exp8b): exactly the native Output cell's event D3 (the CF of exp8 never reached the audio)
  f.call(UU['fxv_up'],f.v,f.point(80,360),0)
  self.assertIn((0xd3,1,0x2d,1,0),f.posts)
  # tap track 1 (output "1 w/ Mod FX" = 1): back to "1" = 0
  f.posts.clear();f.call(UU['fxv_up'],f.v,f.point(80+160,360),0)
  self.assertIn((0xd3,2,0x2d,0,0),f.posts)
 def test_toggle_leaves_outputs_2_and_3_unchanged(self):
  f=FxView([2,3,2,3,2,3,2,3],ntype=1,section=0);f.tick()
  f.call(UU['fxv_up'],f.v,f.point(80,360),0)       # track 0 output "2": not a Mod FX toggle
  self.assertEqual(f.posts,[])
 def test_toggle_does_not_create_a_new_save_format(self):
  # the toggle writes the native output setting (key 0x2d) only; nothing else is posted
  f=FxView([0]*8,ntype=1,section=0);f.tick()
  f.call(UU['fxv_up'],f.v,f.point(80,360),0)
  self.assertEqual([e[:3] for e in f.posts],[(0xd3,1,0x2d)])
 def arrows(self,f,code,button,at=None):
  ev=0x20037000;f.u.mem_write(ev,struct.pack('<5I',code,0,button,0,0));got=[]
  at=at or VIEW_EVENT
  h=f.u.hook_add(UC_HOOK_CODE,lambda u,a,n,d:got.append((u.reg_read(UC_ARM_REG_R0),struct.unpack('<5I',u.mem_read(u.reg_read(UC_ARM_REG_R1),20)))),begin=at,end=at)
  try:f.call(UU['fxv_arrows'],f.v,ev)
  finally:f.u.hook_del(h)
  return got
 def turns(self,f,code,button):
  ev=0x20037000;f.u.mem_write(ev,struct.pack('<5I',code,0,button,0,0));got=[]
  def seen(u,a,n,d):
   w=struct.unpack('<5I',bytes(u.mem_read(u.reg_read(UC_ARM_REG_R1),20)))
   if w[0]==0xad:got.append((w[2],w[3]))                       # encoder index, delta
  reset=[];h=[f.u.hook_add(UC_HOOK_CODE,seen,begin=VIEW_EVENT,end=VIEW_EVENT),
             f.u.hook_add(UC_HOOK_CODE,lambda u,a,n,d:reset.append(u.reg_read(UC_ARM_REG_R0)),begin=HISTORY_RESET,end=HISTORY_RESET)]
  try:f.call(UU['fxv_arrows'],f.v,ev)
  finally:
   for x in h:f.u.hook_del(x)
  if got:self.assertEqual(reset[:1],[f.bar(0)+0x38+0x38])     # the Type cell's turn history cleared first: one slow step
  return got
 def test_up_down_select_the_mod_fx_type(self):
  # Run 21: the step is the native encoder-1 event AD through the native increment, its turn history cleared first
  # (no skipped type); native order Flanger+Dist 0, Chorus 1, Phaser 2, no wrap. exp13 (18 Nov): Down = next,
  # Up = previous (Left/Right select tracks now, fx_dispatch).
  f=FxView([0]*8,ntype=1,section=0);f.tick()   # Chorus
  for code in (0xae,0xaa):
   self.assertEqual(self.turns(f,code,8),[(0,12800)])
   f=FxView([0]*8,ntype=1,section=0);f.tick()
   self.assertEqual(self.turns(f,code,1),[(0,(-12800)&0xffffffff)])
   f=FxView([0]*8,ntype=1,section=0);f.tick()
  f=FxView([0]*8,ntype=2,section=0);f.tick();self.assertEqual(self.turns(f,0xae,8),[])   # Phaser: last, no wrap
 def test_up_stops_at_the_first_type_and_left_right_leave_the_type(self):
  f=FxView([0]*8,ntype=0,section=0);f.tick();self.assertEqual(self.turns(f,0xae,1),[])
  f=FxView([0]*8,ntype=1,section=0);f.tick();self.assertEqual(self.turns(f,0xae,9),[]);self.assertEqual(self.turns(f,0xae,0),[])
 def test_send_fx_up_down_stay_on_the_send_rows(self):
  # Run 21: Up/Down move between the send rows only (Delay, (Shimmer,) Reverb), no wrap, never Mod FX
  f=FxView([0]*8,ntype=1,section=1);f.tick()
  for button,want in ((1,1),(8,2),(8,2),(1,1),(1,1)):
   self.assertEqual(self.arrows(f,0xae,button),[]);self.assertEqual(f.section(),want)   # nothing native
  f=FxView([0]*8,ntype=1,section=1,vals={0x1b6:1});f.tick();f.tick()   # exp25: Shimmer is the bottom row now
  for button,want in ((8,2),(8,3),(8,3),(1,2),(1,1)):
   self.assertEqual(self.arrows(f,0xae,button),[]);self.assertEqual(f.section(),want)


@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 build')
class FxViewsLayout(unittest.TestCase):
 """Run 16: rows placed as design/native/native_modfx.png and native_sendfx.png; thin frame A on the active row."""
 def test_mod_fx_row_at_the_top_without_a_frame(self):
  # Run 19 (exp8 hardware): the row frame only shows when there are several rows to choose from; the Mod FX
  # view has one row. (Runs 16-18 drew frame A around it: test_mod_fx_row_at_the_top_in_the_frame.)
  f=FxView([0]*8,ntype=1,section=0);f.tick()
  self.assertEqual(f.top(f.bar(0)+0x38),5)                        # first cell top (run 21: names at the native ink y 11)
  fr=f.v+SG+0x208;self.assertEqual((f.top(fr),f.r(fr+16)),(4,70));self.assertNotEqual(f.hidden(fr),0)
 def test_the_frame_comes_back_in_the_send_fx_view_and_goes_again_in_mod_fx(self):
  f=FxView([0]*8,ntype=1,section=0);f.tick();fr=f.v+SG+0x208;self.assertNotEqual(f.hidden(fr),0)
  f.call(SET_SECTION,f.v+SG,1);f.w(FV,FV_TAG|1);f.tick();f.tick();self.assertEqual(f.hidden(fr),0)   # Delay | Reverb rows
  f.call(SET_SECTION,f.v+SG,0);f.w(FV,FV_TAG|0);f.tick();f.tick();self.assertNotEqual(f.hidden(fr),0)
 def test_send_fx_delay_top_reverb_above_the_footer_and_frame_follows_up_down(self):
  f=FxView([0]*8,ntype=1,section=1);f.tick()
  self.assertEqual((f.top(f.bar(1)+0x38),f.top(f.bar(2)+0x38)),(5,80))   # exp25: Reverb right under Delay (run 21: 354)
  for i in (1,2):                                                    # the labels moved with their rows
   c=f.bar(i)+0x38;self.assertTrue(f.top(c)<=f.top(c+0x3c8)<f.top(c+0xa8)<f.top(c)+70,i)
   self.assertEqual(f.top(c+0xa8)-f.top(c+0x3c8),26,i)   # run 21 (item 10a): value 26 px under the name, as the native header
  fr=f.v+SG+0x208;self.assertEqual(f.top(fr),4);self.assertEqual(f.hidden(fr),0)   # two rows: the frame shows
  for i,name in ((1,b'Delay'),(2,b'Reverb')):
   t=f.v+SG+0x44+i*0x70;self.assertEqual(f.hidden(t),0);self.assertEqual(f.top(t),150);self.assertEqual(f.r(t+4),96 if i==1 else 680)   # run 21 (10c): at each picture's left edge; exp25: from y 150
   self.assertEqual(f.u.mem_read(t+0x31,8).split(b'\0')[0],name)
  f.call(SET_SECTION,f.v+SG,2);f.tick()                             # native Down: Reverb row active
  self.assertEqual((f.top(fr),f.r(fr+16),f.top(f.bar(2)+0x38)),(73,74,80))   # exp25: lines at y 73 and 146
  f.tick();self.assertEqual(f.top(f.bar(2)+0x38),80)                # idempotent
 def test_exp25_shimmer_row_is_two_cells_on_encoders_7_and_8_over_the_pictures(self):
  # exp25 item 13 (mockup /tmp/sfx/mk.py): the native header key row of Shimmer is patched in the image ...
  img=IMAGE
  row=FXV.SHIMMER_KEYS+48-int('8040000',16);   # 1.6.8 address from port/fxv_168.py (not translated)
  self.assertEqual(struct.unpack_from('<8H',img,row),(0,0,0,0,0,0,0x1ad,0x1ac))
  f=FxView([0]*8,ntype=1,section=1,vals={0x1b6:1});f.tick();f.tick();self.assertEqual(f.r(f.v+SG+0x204),4)
  b=f.bar(3);keys=[struct.unpack('<H',f.u.mem_read(b+0x38+c*0x468+0x9c,2))[0] for c in range(8)]
  self.assertEqual(keys,[0,0,0,0,0,0,0x1ad,0x1ac])                   # cell i = encoder i: Shift 7, Shim Fbk 8
  self.assertEqual([f.hidden(b+0x38+c*0x468) for c in range(6)],[1]*6)
  self.assertEqual(f.top(b+0x38+6*0x468),150);self.assertEqual((f.r(b+4),f.r(b+12)),(960,320))
  self.assertEqual((f.top(f.bar(1)+0x38),f.top(f.bar(2)+0x38)),(5,80))
  fr=f.v+SG+0x208;f.call(SET_SECTION,f.v+SG,3);f.tick()
  self.assertEqual((f.r(fr+4),f.r(fr+12),f.top(fr),f.r(fr+16)),(966,308,146,67))   # white lines 146 / 212 over x 966..1274
 def test_toggles_and_track_names_at_native_size_above_the_footer(self):
  f=FxView([0,1,2,3,0,1,0,1],ntype=1,section=0);f.tick();f.picture()
  self.assertEqual([(i,n) for i,n,_ in f.texts],[(t,'Track %d'%(t+1)) for t in range(8)])
  squares=[(x,t,w,h,c) for x,t,w,h,c in f.allfills if t==334 and w==48 and h==2]  # top edges
  self.assertEqual([x for x,*_ in squares],[56+160*t for t in range(8)])
  inner=[x for x,t,w,h,c in f.allfills if w==32 and h==32 and t==342]
  self.assertEqual(inner,[56+160*t+8 for t in (1,5,7)])            # "1 w/ Mod FX" tracks are filled
 def test_footer_has_no_dividers_and_navigation_restores_them(self):
  p=Fixture();KEEP.append(p);p.registry();out=0x20034000;p.u.mem_write(out,bytes(0x200))
  for i in range(3,6):p.u.mem_write(TAB_FLAGS+i*0xd0,b'\1')
  p.call(UU['fxv_toolbar'],out,0x0b)
  self.assertEqual([p.u.mem_read(TAB_FLAGS+i*0xd0,1)[0] for i in range(3,6)],[0,1,1])   # run 21: dividers between adjacent toggles, always


@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 build')
class FxViewsPicture(unittest.TestCase):
 """Run 16 (FX views v2): the Mod FX picture is computed live from the native values and reacts to every
 parameter. Each test changes one parameter through the native encoder path (event D4 -> native slot commit ->
 model post; the native tick reads it back through the getter) and checks the picture as specified in fxv_ui.c."""
 def view(self,ntype,**v):
  f=FxView([0]*8,ntype=ntype,section=0);f.tick();base=f.mod(**v);return f,base
 # Run 17 (go-ahead 13 Nov, supersedes run 16's phaser ripple / flanger comb copies): Flanger+Dist and
 # Phaser are live, animated frequency-response curves (fxv_ui.c, references flanger_pages_v2.png / phaser_pages.png):
 # two dim curves = the sweep range, the white one = where the sweep is now; Chorus keeps its three waves.
 def curves(self,f,at=1000):
  """The picture's curves as drawn by the shared curve helper: (colour, ys) per call, at UI time 'at' ms."""
  out=[]
  def curve(u,a,n,d):
   cnt=u.reg_read(UC_ARM_REG_R2);sp=u.reg_read(UC_ARM_REG_SP);ys_at,colour=struct.unpack('<2I',u.mem_read(sp,8))
   out.append((colour,struct.unpack('<%dh'%cnt,u.mem_read(ys_at,2*cnt))))
  f.w(0x3001fe2c,at);h=f.u.hook_add(UC_HOOK_CODE,curve,begin=UU['pg_curve']&~1,end=UU['pg_curve']&~1)
  try:cols=f.picture()
  finally:f.u.hook_del(h)
  return out,cols
 @staticmethod
 def dips(ys,top):
  """Notches of a response curve: separate runs of columns in its lower third (y grows downwards)."""
  y=list(ys);cut=min(y)+(max(y)-min(y))*2//3;runs=0;inside=False
  for v in y:
   if v>cut and not inside:runs+=1
   inside=v>cut
  return runs
 @staticmethod
 def teeth(ys):
  """Peaks of a response curve: separate runs of columns in its upper third."""
  y=list(ys);cut=min(y)+(max(y)-min(y))//3;runs=0;inside=False
  for v in y:
   if v<cut and not inside:runs+=1
   inside=v<cut
  return runs
 # exp49c (3 Dec, mockup variant D): one living curve - x = frequency, y = level; Chorus = three swaying waves.
 # Nothing scrolls: the picture is a function of the current instant only.
 def lines(self,f,at=100000):
  """{x: [(top, bottom, colour)]} of the line segments (a column = two halves; the first stands for it): Chorus 2 px halves
  of a 4 px column, exp52 Flanger / Phaser 1 px halves of a 2 px column (the dim fill 0x12 is not a line)."""
  f.w(0x3001fe2c,at);f.picture();d={}
  for x,t,w,h,c in f.allfills:
   if c!=0x12 and ((w==2 and (x-256)%4==0) or (w==1 and (x-256)%2==0)) and 256<=x<1024 and 80<=t<303:d.setdefault(x,[]).append((t,t+h,c))
  return d
 def ticks(self,f,at):
  f.w(0x3001fe2c,at);f.picture();return sorted(x for x,t,w,h,c in f.allfills if w==2 and h==7 and t>=303)
 def ys(self,d):return [min(t for t,b,c in d[x]) for x in sorted(d)]
 def test_exp49c_greys_at_77_percent(self):
  f,_=self.view(1);f.mod(amount=800,rate=500);d=self.lines(f)
  self.assertEqual(sorted({c for x in d for t,b,c in d[x]}),[0x32,0x62,0xb2],'chorus: three voices, 77 %')
  f,_=self.view(0);f.mod(amount=500,rate=300);d=self.lines(f)
  self.assertEqual({c for x in d for t,b,c in d[x]},{0xb2},'flanger: one curve')
 def test_exp49c_no_scrolling_rate_zero_rests(self):
  for ntype in (0,2,1):
   f,_=self.view(ntype);f.mod(amount=700,rate=0)
   self.assertEqual(self.lines(f,100000),self.lines(f,103000),ntype)
   f.mod(amount=700,rate=600);self.assertNotEqual(self.lines(f,100000),self.lines(f,101000),ntype)   # it animates
 def test_exp49c_flanger_comb_phaser_four_dips(self):
  f,_=self.view(0);f.mod(amount=500,rate=300);fl=self.ys(self.lines(f))
  self.assertGreaterEqual(self.dips([-y for y in fl],0),6,'flanger: a comb of notches')
  f,_=self.view(0);f.mod(amount=500,rate=300);self.assertGreaterEqual(len(self.ticks(f,100000)),6)
  f,_=self.view(2);f.mod(amount=500,rate=0);self.assertLessEqual(len(self.ticks(f,100000)),4,'phaser: a few broad notches')
 def test_exp49c_no_tall_segments(self):
  for ntype in (0,2,1):
   f,_=self.view(ntype);f.mod(amount=1000,rate=900,**({} if ntype==1 else {'feedback':1000}));d=self.lines(f)
   self.assertLess(max(b-t for x in d for t,b,c in d[x]),140,ntype)
 def test_exp49c_depth_moves_the_notches_further(self):
  for ntype in (0,2):
   r=[]
   for amount in (100,900):
    f,_=self.view(ntype);f.mod(amount=amount,rate=800)
    xs=[self.ticks(f,100000+k*150)[0] for k in range(12)];r.append(max(xs)-min(xs))
   self.assertGreater(r[1],r[0],(ntype,r))
 def test_send_levels_and_outputs_do_not_change_the_picture_but_a_value_change_requests_a_repaint(self):
  f,_=self.view(1);base=self.lines(f)
  f.commit(0x36,900);f.tick();self.assertEqual(self.lines(f),base)
  f.mod(amount=200)
  f.u.mem_write(0x24078100,struct.pack('<II',0,0x24078000));f.call(UU['fxv_tick'],f.v,0x24078100)
  self.assertEqual(f.u.mem_read(0x24078101,1)[0],0)                   # unchanged values: no repaint request
  f.commit(0x167,300);f.u.mem_write(0x24078100,struct.pack('<II',0,0x24078000));f.call(UU['fxv_tick'],f.v,0x24078100)
  self.assertEqual(f.u.mem_read(0x24078101,1)[0],1)                   # a changed value asks for a full repaint
  self.assertNotEqual(self.lines(f),base)


@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 build')
class FxViewsSendPicture(unittest.TestCase):
 """Run 17 (FX views v3 FINAL): the Send FX pictures (delay rings, reverb tail per style, Shimmer sparks) are
 computed live from the native values and react to every parameter. Each test turns one cell of the Delay / Reverb /
 Shimmer row through the native encoder path (native cell turn -> CF -> D4 -> model; the native setup reads every
 value back) and checks the picture as specified in fxv_ui.c. The rings are recorded at the shared curve helper
 (pg_curve: one call per half ellipse), the tail as the native fills in the Reverb area."""
 DELAY=dict(feedback=0xe7,filter=0xd1,cutoff=0xcf,width=0xf3,pingpong=0xec,sync=0xeb,time=0xe9)
 REVERB=dict(mode=0x1b6,style=0x1a1,rtime=0x1a9,level=0x1aa,hicut=0x1a6,lowcut=0x1a5,predelay=0x18c,freeze=0x19a,shift=0x1ad,sfeedback=0x1ac)
 def view(self):f=FxView([0]*8,ntype=1,section=1);f.tick();f.tick();return f
 def turn(self,f,key,value):
  """Native cell turn: 160 units per value step on 0..1000 controls and ms; whole numbers (Shift), choices and
  switches move one 12800-unit detent per step (not on smaller turns), repeated until the value is reached."""
  for row in range(1,4):
   b=f.bar(row) if row<f.r(f.v+SG+0x204) else 0
   if not b:continue
   for c in range(8):
    cell=b+0x38+c*0x468
    if struct.unpack('<H',f.u.mem_read(cell+0x9c,2))[0]==key:
     detent=f.u.mem_read(0x20020000+key*32+2,1)[0] in (2,6,7) # the cell's registry descriptor type (fixture registry)
     for _ in range(64):
      cur=struct.unpack('<i',f.u.mem_read(cell+0xa0,4))[0]
      if cur==value:break
      f.call(TURN,cell,((12800 if value>cur else -12800) if detent else (value-cur)*160)&0xffffffff)
      if not detent:break
     f.report();f.tick();f.tick();return
  raise AssertionError('no cell for key %x'%key)
 def paint(self,f,**v):
  for k,x in v.items():self.turn(f,{**self.DELAY,**self.REVERB}[k],x)
  curves=[]
  def curve(u,a,n,d):
   x,cnt,step=[u.reg_read(r) for r in (UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3)];sp=u.reg_read(UC_ARM_REG_SP)
   ys_at,colour=struct.unpack('<2I',u.mem_read(sp,8));ys=struct.unpack('<%dh'%cnt,u.mem_read(ys_at,2*cnt))
   if x<640:curves.append((struct.unpack('<i',struct.pack('<I',x))[0],step,ys,colour))
  h=f.u.hook_add(UC_HOOK_CODE,curve,begin=UU['pg_curve']&~1,end=UU['pg_curve']&~1)
  try:f.picture()
  finally:f.u.hook_del(h)
  rings=[(curves[i],curves[i+1]) for i in range(0,len(curves),4)] # upper, lower half per ring (run 21: drawn twice, r and r+1: 2 px)
  tail=[(x,t,w,hh,c) for x,t,w,hh,c in f.allfills if 660<=x<1260 and 170<=t<410] # exp25: pictures 70 px lower
  ticks=[(x,t,w,hh,c) for x,t,w,hh,c in f.allfills if x<640 and w==1 and hh==5]
  return dict(rings=rings,tail=tail,ticks=ticks)
 @staticmethod
 def radius(ring):up,dn=ring;return len(up[2])  # half-width / 2 px steps
 @staticmethod
 def centre(ring):up,dn=ring;return up[0]+len(up[2])  # x of the centre (x0 + n*step/2 with step 2)
 @staticmethod
 def alpha(ring):return ring[0][3]>>4
 # ---- Delay
 def test_feedback_sets_how_many_rings_and_how_slowly_they_fade(self):
  f=self.view();low=self.paint(f,feedback=100)['rings'];high=self.paint(f,feedback=900)['rings']
  self.assertGreater(len(high),len(low));self.assertLessEqual(len(low),3)
  self.assertGreater(self.alpha(high[2]),self.alpha(low[min(2,len(low)-1)]))
 def test_time_sets_the_ring_spacing(self):
  f=self.view();short=self.paint(f,feedback=900,sync=0,time=0)['rings'];long=self.paint(f,time=1000)['rings']
  self.assertGreater(self.radius(long[1])-self.radius(long[0]),self.radius(short[1])-self.radius(short[0])+10)
 def test_ping_pong_alternates_the_rings_left_and_right(self):
  f=self.view();on=self.paint(f,pingpong=1,feedback=800)['rings'];off=self.paint(f,pingpong=0)['rings']
  self.assertEqual(len({self.centre(r) for r in off}),1)
  c=[self.centre(r) for r in on];self.assertEqual(c[1]-c[0],-12);self.assertEqual(c[2]-c[0],12)
 def test_filter_and_cutoff_darken_the_rings(self):
  f=self.view();off=self.paint(f,feedback=900,filter=0)['rings'];on=self.paint(f,filter=1,cutoff=1000)['rings'];dark=self.paint(f,cutoff=0)['rings']
  self.assertGreater(self.alpha(off[0]),self.alpha(dark[0]));self.assertGreater(self.alpha(on[0]),self.alpha(dark[0]))
  self.assertGreaterEqual(self.alpha(off[0]),self.alpha(on[0]))
 def test_width_stretches_the_rings(self):
  f=self.view();narrow=self.paint(f,width=0)['rings'];wide=self.paint(f,width=1000)['rings']
  self.assertGreater(self.radius(wide[-1]),self.radius(narrow[-1]))
 def test_beat_sync_draws_no_grid_ticks(self):
  # run 21 (exp8b): no Beat Sync ticks under the rings any more
  f=self.view();self.assertEqual(len(self.paint(f,sync=1)['ticks']),0);self.assertEqual(len(self.paint(f,sync=0)['ticks']),0)
 # ---- Reverb
 @staticmethod
 def end(tail):return max(x+w for x,t,w,h,c in tail)
 @staticmethod
 def height(tail):return max(h for x,t,w,h,c in tail)
 def test_every_style_has_its_own_tail_shape(self):
  f=self.view();shapes={}
  for style in range(15):shapes[style]=tuple(self.paint(f,style=style)['tail'])
  self.assertEqual(len(set(shapes.values())),15)
  grain=[t for t in shapes[14] if t[2]==3 and t[3]==3];self.assertGreater(len(grain),50) # Clouds = dots
  self.assertGreater(self.end(list(shapes[11])),self.end(list(shapes[0]))+150)        # Arena far longer than Tight Amb
 def test_time_sets_the_tail_length(self):
  f=self.view();self.assertGreater(self.end(self.paint(f,style=9,rtime=1000)['tail']),self.end(self.paint(f,rtime=0)['tail'])+100)
 def test_level_sets_height_and_brightness(self):
  f=self.view();lo=self.paint(f,style=9,level=0)['tail'];hi=self.paint(f,level=1000)['tail']
  mean=lambda t:sum(c>>4 for *_,c in t)/len(t)   # run 21: the stronger tail reaches full alpha at both levels; brighter on average
  self.assertGreater(self.height(hi),self.height(lo));self.assertGreater(mean(hi),mean(lo))
 def test_hi_cut_darkens_the_end_of_the_tail(self):
  f=self.view();bright=self.paint(f,style=11,rtime=1000,hicut=1000)['tail'];dark=self.paint(f,hicut=0)['tail']
  e=lambda t:sum(c>>4 for x,tt,w,h,c in t if w==1) # darker towards the end: the whole tail sums dimmer
  self.assertGreater(e(bright),e(dark))
 def test_low_cut_thins_the_end_of_the_tail(self):
  f=self.view();full=self.paint(f,style=11,rtime=1000,lowcut=0)['tail'];thin=self.paint(f,lowcut=1000)['tail']
  e=lambda t:sum(h for x,tt,w,h,c in t if x>self.end(t)-150 and w==1)
  self.assertGreater(e(full),e(thin))
 def test_pre_delay_moves_the_first_reflection(self):
  f=self.view();first=lambda t:min(x for x,tt,w,h,c in t)
  self.assertGreater(first(self.paint(f,predelay=1000)['tail']),first(self.paint(f,predelay=0)['tail'])+50)
 def test_freeze_runs_to_the_edge_with_an_end_mark(self):
  f=self.view();off=self.paint(f,style=0,freeze=0)['tail'];on=self.paint(f,freeze=1)['tail']
  self.assertIn(0xf2,[c for x,t,w,h,c in on if x==680+570-8 and w==2]);self.assertNotIn(0xf2,[c for *_,c in off])
  self.assertGreater(self.end([t for t in on if t[2]==1]),self.end(off)+300)
 def test_shimmer_octave_echoes_climb_above_the_tail(self):
  # Run 21 (option 2 of design/run21/sendfx_options.png): smaller, dimmer copies of the wash stacked upward
  # above it (pitch-up echoes) instead of sparkle dots; Shim Fbk = how many (1..3), Shift = how far apart.
  echoes=lambda t,cy:[x for x in t if x[2]==1 and x[1]+x[3]/2<cy-12]
  room=self.paint(self.view(),mode=0)['tail'];self.assertEqual(echoes(room,182+112),[])
  self.assertEqual([t for t in room if t[3]==5 and t[2]==1],[])   # no sparks
  f=FxView([0]*8,ntype=1,section=1,vals={0x1b6:1});f.tick();f.tick() # Shimmer: the native page builds the fourth (Shimmer) section
  self.assertEqual(f.r(f.v+SG+0x204),4);cy=182+112   # exp26: the picture keeps its height with the Shimmer row
  centres=lambda t:{(x[1]*2+x[3])//2 for x in echoes(t,cy)}
  one=self.paint(f,sfeedback=0)['tail'];three=self.paint(f,sfeedback=1000)['tail']
  self.assertGreater(len(echoes(one,cy)),20);self.assertGreater(len(echoes(three,cy)),len(echoes(one,cy))+20)
  self.assertGreater(len(three),len(one))
  near=self.paint(f,shift=-24)['tail'];far=self.paint(f,shift=24)['tail']                # Shift -24..+24 semitones
  self.assertLess(min(centres(far)),min(centres(near))-10)
  med=lambda v:sorted(v)[len(v)//2];main=[x for x in one if x[2]==1 and abs(x[1]+x[3]/2-cy)<3];echo=echoes(one,cy)
  self.assertLess(med([x[4]>>4 for x in echo]),med([x[4]>>4 for x in main]))                # dimmer
  self.assertLess(med([x[3] for x in echo]),med([x[3] for x in main]))                       # smaller
 def test_stronger_rings_and_tail_and_still_balanced(self):
  # Run 21 ("Stronger"): rings 2 px and twice as bright, the tail twice as bright in every column; the
  # brightest ring stays at full alpha and the tail on average below it.
  p=self.paint(self.view(),feedback=600,level=450,filter=0) # the brightest ring: filter off
  self.assertEqual(self.alpha(p['rings'][0]),15)
  cols=[c>>4 for x,t,w,h,c in p['tail'] if w==1];self.assertGreater(max(cols),10);self.assertLess(sum(cols)/len(cols),15)
  xs=sorted({x for x,t,w,h,c in p['tail'] if w==1});self.assertGreater(sum(1 for a,b in zip(xs,xs[1:]) if b==a+1),len(xs)//2)  # every column
 def test_a_send_fx_value_change_requests_a_repaint(self):
  f=self.view();self.paint(f)
  f.u.mem_write(0x24078100,struct.pack('<II',0,0x24078000));f.call(UU['fxv_tick'],f.v,0x24078100);self.assertEqual(f.u.mem_read(0x24078101,1)[0],0)
  b=f.bar(2);cell=b+0x38+1*0x468;f.call(TURN,cell,12800);f.report() # Style one detent on, no tick yet
  f.u.mem_write(0x24078100,struct.pack('<II',0,0x24078000));f.call(UU['fxv_tick'],f.v,0x24078100)
  self.assertEqual(f.u.mem_read(0x24078101,1)[0],1)


class FxViews161(unittest.TestCase):
 @unittest.skipUnless(N.BENTO_FW==161,'1.6.1 build')
 def test_1_6_1_has_no_fx_views_symbols(self):
  for n in ('fxv_tick','fxv_paint','fxv_toolbar','fxv_go','fxv_up','fxv_arrows'):
   self.assertNotIn(n,UU,n)


if __name__=='__main__':unittest.main()

"""Device-report regressions: final native header apply, track palette,
queued transport (beyond the scan-site fixture), performance row routing.
Physical LTDC, transport hardware and SD remain device checks."""
import sys as _s,pathlib as _p;_s.path.insert(0,str(next(p for p in _p.Path(__file__).resolve().parents if (p/'eu4_work/integration/native_ids.py').exists())/'eu4_work/integration'));import native_ids as N # 1.6.8 port: version-dependent native offsets
import unittest,struct,gc
from unicorn import UC_HOOK_CODE
from unicorn.arm_const import *
from test_integration import Fixture,UU,IMAGE
from test_mod import Page as SynthPage,V,TRACK
from test_perf import Page as PerfPage,M,LOCK
ROOT=0x30034d48;OUT=0x20032000
KEEP=[]
class Tests(unittest.TestCase):
 def test_mod_buttons_reach_final_native_apply_without_view_tick(self):
  for kind in (18,19):
   p=SynthPage(kind);KEEP.append(p);p.u.mem_write(M+0x12c,b'\x09');p.call(0x08180198,ROOT)
   p.h.append(p.u.hook_add(UC_HOOK_CODE,lambda u,a,n,d:p.w(0x3000004c,p.next),begin=0x08104c08,end=0x08104c08))
   t=IMAGE[0x8199008+10*N.HDR_SIZE-0x8040000:][:N.HDR_SIZE];p.u.mem_write(OUT,t)
   p.call(0x0817faf8,ROOT,OUT)
   for slot,label,key in (((3,'Mod',0x1057),(4,'Matrix',0x1058),(5,'Motion',0x1076)) if N.BENTO_FW>=168 else ((4,'Mod',0x1057),(5,'Matrix',0x1058))): # run 22: Motion right of MATRIX
    b=ROOT+N.ROOT_SLOTS+slot*0xd0
    self.assertEqual(p.u.mem_read(b+0x30,1),b'\0')
    self.assertEqual(p.r(b+0x14),key)
    self.assertEqual(p.text(OUT+N.HDR(0x74)+slot*48),label)
   # Late native page reset must restore buttons, even with no view callback.
   p.u.mem_write(OUT,t);p.u.mem_write(ROOT+N.ROOT_LAYOUT,b'\0');p.call(0x0817faf8,ROOT,OUT)
   self.assertEqual(p.u.mem_read(ROOT+N.ROOT_SLOTS+5*0xd0+0x30,1),b'\0')
 def test_polyphonic_euclid_uses_visible_slot_and_no_view_precondition(self):
  for kind in (15,18,19,22):
   p=SynthPage(kind);KEEP.append(p);p.u.mem_write(M+0x12c,b'\x17');p.call(0x08180198,ROOT)
   t=IMAGE[0x8199008+8*N.HDR_SIZE-0x8040000:][:N.HDR_SIZE];p.u.mem_write(OUT,t);p.call(0x0817faf8,ROOT,OUT)
   if N.CHORD_EDITOR:self.assertEqual([p.text(OUT+N.HDR(0x74)+i*48) for i in range(6)],['Steps','Seq','Auto','Chord','Euclid','Select']) # R6.3 maintainer spec: Piano renamed Seq
   else:self.assertEqual([p.text(OUT+N.HDR(0x74)+i*48) for i in range(6)],['','Steps','Seq','Auto','Euclid','Select']) # exp8: progression editor switched off, no Chord view
   for i in range(0 if N.CHORD_EDITOR else 1,5):self.assertEqual(p.u.mem_read(ROOT+N.ROOT_TABS+i*0xd0+0x30,1)[0],0) # P20: native tabs, visible
 def test_transport_queue_keeps_native_play_and_record_with_no_shift_suppression(self):
  p=Fixture();KEEP.append(p);record=0x20030000;producer=0x20031000;posts=[]
  def native(u,a,n,d):posts.append(bytes(u.mem_read(u.reg_read(UC_ARM_REG_R1),1))[0]);p.ret(1)
  p.u.hook_add(UC_HOOK_CODE,native,begin=0x08059980,end=0x08059980)
  p.w(0x2401bd3c,producer)
  for ui,raw,code,want in ((0,0,0x8f,True),(0,0x100,0x8f,True),(1,0,0x8f,True),(1,0x100,0x91,True),(0,0,0x91,True),(0,0,0x8f,True)):
   p.w(LOCK+8,ui);p.u.mem_write(producer+0x2338,struct.pack('<H',raw));p.u.mem_write(record,bytes([code])+bytes(23));posts.clear();p.call(0x08058600,0x20020000,record)
   self.assertEqual(bool(posts),want,(ui,raw,code))
 def test_performance_arrows_select_native_rows_and_consume_releases(self):
  from test_perform_ui import Perform,VIEW
  p=Perform();KEEP.append(p)
  for index,focus in ((1,1),(8,2),(8,2),(1,1)): # run 18: no macro row; Up = Chord row (1), Down = Arp row (2)
   self.assertEqual(p.call('fx_dispatch',M,0xaf,0,index),1)
   self.assertEqual(p.e.r(VIEW+0x9018+0x39c),focus)
   self.assertEqual(p.call('fx_dispatch',M,0xb0,0,index),1)
 def test_analog_waveform_draws_with_native_track_colour(self):
  from test_analog_ui import UI
  p=UI();KEEP.append(p);p.u.mem_map(0xc0400000,0x40000);p.menu(0x1052);p.call(0x0815e228,V)
  pane=V+0x3550;ctx=0x20033000;p.u.mem_write(pane+4,struct.pack('<4i',0,0,300,100));p.u.mem_write(ctx,struct.pack('<II',1,0x20034000));colours=[]
  def draw(u,a,n,d):
   if a==0x08166ef6:colours.append(u.reg_read(UC_ARM_REG_R1))
   p.ret()
  p.u.hook_add(UC_HOOK_CODE,draw,begin=0x08166ef6,end=0x08166ef6)
  p.u.hook_add(UC_HOOK_CODE,draw,begin=0x08182314,end=0x08182314)
  p.call(UU['analog_wave_paint'],pane,ctx)
  expected=p.call(0x08140ebc,3) # UI fixture's native current-track index
  self.assertGreater(colours.count(expected),0);self.assertNotIn(0xf2,colours)
 def test_palette_is_native_track_mapping(self):
  p=Fixture();KEEP.append(p)
  got=[p.call(0x08140ebc,i) for i in range(8)]
  self.assertEqual(set(got),set(range(0xf7,0xff)))
  # The source drawing must call this native function, rather than pane-grey.
  self.assertIn('analog_wave_tick',UU)
if __name__=='__main__':gc.disable();unittest.main(verbosity=2)

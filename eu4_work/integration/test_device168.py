"""P168 run 19: the pages of the device, entered the way the owner enters them, on the whole emulated M4 UI. 1.6.8 only.

Emulator evidence, not hardware evidence. port/device168.py starts the image as the device does (native reset,
the steps of main, the UI task loop, the file worker, native FatFs on an emulated card) and loads a project with
the firmware's own loader; hardware buttons arrive as records of the M7->M4 event ring and touches as touch
controller records. Nothing of the UI or the model is replaced by Python, so the native string getter, the native
draw context on the UI task's stack and the native navigation are the real ones. The M7 is not emulated: projects
here have tracks without sample files.

Why (hardware, 14 Nov 2026, P168 exp8 3e130da0...): crashes on entering the FX page and the PROJ page
(black box: pc=08169CF6 with r2=0, and pc=00000000), "mixer hold + pad ... left me stranded on an old weird
settings page", frame A around the single row of Track FX. On the exp8 image the first two test classes fail with
the device's own crash record: `pc=08169cf6 lr=30037c48 ... r1=30018be0 r5=300378f8 r7=30018d70` on the FX button.
"""
import sys as _s,pathlib as _p;_s.path.insert(0,str(next(p for p in _p.Path(__file__).resolve().parents if (p/'eu4_work/integration/native_ids.py').exists())/'eu4_work/integration'));import native_ids as N
import os,sys,struct,unittest
from pathlib import Path
KEEP=[]
if N.BENTO_FW>=168:
 sys.path.insert(0,str(Path(__file__).resolve().parent/'port'));import device168 as D;sys.path.pop(0)
 FX,PROJ,MIXER,TRACKS,INST,SEQ,LAUNCH=D.FX,D.PROJ,D.MIXER,D.TRACKS,D.INST,D.SEQ,D.LAUNCH
# One track of every type that loads without sample files; one name longer than the 31 characters the UI shows.
TRACKS8=[('samtrack','Kit'),('wttrack','A Long Track Name 0123456789 abcdefgh'),('samtrack','Drums'),('multisamtrack','Keys'),
         ('wttrack','Wave'),('grtrack','Grain'),('slicertrack','Slice'),('looptrack','Loop')]
NAMES=[n for _,n in TRACKS8]
FX_FOOTER=['Mod FX','Send FX','XY Pads']
PROJ_FOOTER=['Perform','Macro','Settings','Projects']
BG=0xf1;FRAME_A=0xa6;WHITE=0xf2   # run 21: selection = thin white lines above/below, open sides

def image():return Path(D.image_path()).read_bytes()
def device(files):
 # exp54: the Track FX page's picture and footer come from the SD-card extension (OVL_TFX); without ext.bin Track FX is not
 # offered. DEVICE168_EXT=1 boots with EXT_BIN (and its ext_ovl.bin) on the card, so the Track FX tests see the page.
 if os.environ.get('DEVICE168_EXT')=='1' and os.environ.get('EXT_BIN'):files=dict(files,**{'Playground/ext.bin':D.read_ext(os.environ['EXT_BIN'])})
 d=D.Device168(image(),files);KEEP.append(d);d.boot()
 if 'Playground/ext.bin' in files:d.run(60)   # the overlay file is read after ext.bin
 return d
def footer(d):return [f[0] for f in d.footer()]
def state(d):return (d.page(),footer(d))


class Booted(unittest.TestCase):
 """One device per class, booted with the project on the card (the firmware autoloads it); every test starts from
 a snapshot of that state."""
 FILES=None
 @classmethod
 def setUpClass(cls):
  if N.BENTO_FW<168:return   # (every test class below is skipped on 1.6.1)
  cls.d=device(cls.FILES if cls.FILES is not None else {'Projects/Demo/project.xml':D.project(TRACKS8)})
  cls.prepare(cls.d);cls.snap=cls.d.snapshot()
 @classmethod
 def prepare(cls,d):pass
 def setUp(self):self.d.restore(self.snap)
 def fx_views(self):
  d=self.d
  d.press(FX);self.assertEqual(state(d),(0x0b,FX_FOOTER))            # Mod FX view (track toggles with their names)
  d.footer_tap('Send FX');self.assertEqual(state(d),(0x0b,FX_FOOTER))
  d.footer_tap('XY Pads');self.assertEqual(state(d),(0x0c,FX_FOOTER))
  d.footer_tap('Mod FX');self.assertEqual(state(d),(0x0b,FX_FOOTER))
  d.run(30);d.press(FX);d.run(30);d.press(FX);self.assertIn(d.page(),(0x0b,0x0c))   # the FX button's own cycle
 def proj_views(self):
  d=self.d
  d.press(PROJ);self.assertEqual(state(d),(0x1a,PROJ_FOOTER))      # Perform (exp19: tabs only; one action per view)
  d.footer_tap('Macro');self.assertEqual(state(d),(0x1a,PROJ_FOOTER+['Motion']))
  d.footer_tap('Settings');self.assertEqual(state(d),(0x1a,PROJ_FOOTER+['Set Time']))
  d.footer_tap('Projects');self.assertEqual(state(d),(0x13,PROJ_FOOTER+['Load','Save']))
  d.footer_tap('Perform');self.assertEqual(state(d),(0x1a,PROJ_FOOTER))
  for want in (PROJ_FOOTER+['Motion'],PROJ_FOOTER+['Set Time'],PROJ_FOOTER+['Load','Save'],PROJ_FOOTER):
   d.run(40);d.press(PROJ);self.assertEqual(footer(d),want)                         # PROJ cycles (not a double press)


@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 build')
class Exp8CrashPagesAfterBoot(Booted):
 """Fresh boot, the project on the card autoloaded: crash A/B of exp8."""
 def test_the_project_is_the_one_on_the_card_with_its_real_names(self):
  self.assertEqual([n for _,n in self.d.tracks()],NAMES);self.assertEqual(self.d.page(),0x02)
  self.assertIn(('Projects\\Demo\\project.xml',1),self.d.opens)
 def test_native_name_getter_always_writes_256_bytes(self):
  # the property behind the crashes, measured on the native getter itself (key 82, "Kit")
  d=self.d;buf=0x20012000;d.u.mem_write(buf,b'\xaa'*0x200)
  self.assertEqual(d.getter_raw(d.tracks()[0][0],0x82,buf),1);b=bytes(d.u.mem_read(buf,0x200))
  self.assertEqual(b[:4],b'Kit\0');self.assertEqual(b[:0x100].count(0xaa),0);self.assertEqual(b[0x100:],b'\xaa'*0x100)
 def test_fx_button_and_its_three_views(self):self.fx_views()
 def test_proj_button_and_its_four_views(self):self.proj_views()
 def test_perform_shows_the_track_names(self):
  # exp17: no track strip; the selected track's name is the footer title (Left/Right switch tracks)
  d=self.d;d.press(PROJ);self.assertEqual(d.title(),NAMES[0])
  d.press(D.RIGHT);d.run(6);self.assertEqual(d.title(),NAMES[1][:23])
 def test_mod_fx_shows_the_track_names_under_the_toggles(self):
  d=self.d;d.press(FX);row=d.screen()[392:422,:]
  for i in range(8):self.assertGreater(int((row[:,160*i:160*i+160]!=0).sum()),40,'no name under toggle %d'%i)
 def test_one_shot_kit_and_pad_footer_label(self):
  # the third 64-byte buffer of exp8: the one-shot INST footer label "<Kit>: Pad <n>"
  d=self.d;d.press(INST);self.assertEqual(d.page(),0x07);self.assertEqual(footer(d),['Kit','Pad','Recording','Mute'])
  self.assertEqual(d.title(),'Kit: 01')   # run 21: "<Kit>: <NN> <sample>"
  d.footer_tap('Pad');d.run(4);self.assertIn(d.page(),(0x08,0x14))   # the pad's view; an empty pad opens the browser (page 14)


@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 build')
class Exp8CrashPagesAfterProjectLoad(Booted):
 """Two projects on the card. The boot loads the first ("Aaa"); "Demo" is then loaded the way the owner loads a
 project: PROJ, footer Projects, the list row, footer Load."""
 @classmethod
 def setUpClass(cls):
  if N.BENTO_FW>=168:cls.FILES={'Projects/Aaa/project.xml':D.project([('samtrack','First Kit'),('wttrack','First Wave')]),
                                'Projects/Demo/project.xml':D.project(TRACKS8)}
  super().setUpClass()
 @classmethod
 def prepare(cls,d):
  assert [n for _,n in d.tracks()]==['First Kit','First Wave'],d.tracks()
  d.opens.clear();d.load_project(1)
 def test_the_loaded_project(self):
  self.assertEqual([n for _,n in self.d.tracks()],NAMES);self.assertIn(('Projects\\Demo\\project.xml',1),self.d.opens)
  self.assertEqual(state(self.d),(0x02,['Tracks','Track FX']))
 def test_fx_button_and_its_three_views(self):self.fx_views()
 def test_proj_button_and_its_four_views(self):self.proj_views()


@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 build')
class HoldReturn(Booted):
 """Maintainer, exp8: "mixer hold + pad for soloing a track did solo but also left me stranded on an old weird settings
 page". The K16 hold controls return to the page NUMBER they saved; Perform, Macro, Settings, Projects and Track FX
 are views of ours over pages 1A/13, so the return showed the bare native Project Settings page (no footer)."""
 def pad(self,pad,action):   # the record our M7 pad hook posts while a hold is active (5 solo, 6 mute; 3/4 launch)
  self.d.event(0xfe,pad,0xfffffffe,0x314d5442,action,0x31525442);self.d.run(4)
 def hold(self,button,action,enter):
  d=self.d;enter(d);before=state(d);self.assertNotIn(before[0],(0x1e,0x1f))
  d.down(button);self.assertEqual(d.page(),0x1f if button==MIXER else 0x1e)
  self.pad(1,action);d.up(button);self.assertEqual(state(d),before)
 def test_mixer_hold_and_pad_returns_to_perform(self):self.hold(MIXER,5,lambda d:d.press(PROJ))
 def test_mixer_hold_and_pad_returns_to_macro(self):self.hold(MIXER,5,lambda d:(d.press(PROJ),d.footer_tap('Macro')))
 def test_mixer_hold_and_pad_returns_to_settings(self):self.hold(MIXER,6,lambda d:(d.press(PROJ),d.footer_tap('Settings')))
 def test_mixer_hold_and_pad_returns_to_projects(self):self.hold(MIXER,6,lambda d:(d.press(PROJ),d.footer_tap('Projects')))
 def test_mixer_hold_and_pad_returns_to_track_fx(self):self.hold(MIXER,5,lambda d:d.press(TRACKS))
 def test_mixer_hold_and_pad_returns_to_the_fx_page(self):self.hold(MIXER,5,lambda d:d.press(FX))
 def test_mixer_hold_and_pad_returns_to_tracks(self):self.hold(MIXER,6,lambda d:None)
 def test_launch_hold_and_pad_returns_to_perform(self):self.hold(LAUNCH,3,lambda d:d.press(PROJ))
 def test_mute_and_solo_reach_the_track(self):
  d=self.d;h=d.tracks()[1][0];get=lambda key:d.prop(h,key)
  d.press(PROJ);d.down(MIXER);self.pad(1,6);self.assertEqual(get(N.NKEY(0x13d)),1);self.pad(1,5);self.assertEqual(get(N.NKEY(0x13e)),1)
  d.up(MIXER)
 def test_a_plain_mixer_press_from_perform_stays_on_the_mixer(self):
  d=self.d;d.press(PROJ);d.press(MIXER);self.assertEqual(d.page(),0x1f)
 def test_starting_on_the_mixer_the_hold_stays_on_the_mixer_like_stock(self):
  d=self.d;d.press(MIXER);d.run(30);before=state(d);d.down(MIXER);self.pad(2,5);d.up(MIXER);self.assertEqual(state(d),before)
 def test_perform_is_whole_again_after_the_return(self):
  d=self.d;d.press(PROJ);a=d.screen().copy();d.down(MIXER);self.pad(1,5);d.up(MIXER);self.pad(1,5) # (the second pad record is ignored: no hold)
  d.down(MIXER);self.pad(1,5);d.up(MIXER);d.run(6)                                                  # solo off again
  self.assertEqual(int((d.screen()[0:430,:]!=a[0:430,:]).sum()),0)


@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 build')
class Pages(Booted):
 def test_footer_tab_track_fx_on_the_tracks_page_opens_track_fx(self):
  # found by this harness: the tap arrives as a model event, the Tracks view's event slot never sees it
  d=self.d;self.assertEqual(state(d),(0x02,['Tracks','Track FX']));d.footer_tap('Track FX')
  self.assertEqual(state(d),(0x1a,['Tracks','Track FX']));d.footer_tap('Tracks');self.assertEqual(d.page(),0x02)
 # Run 21 (decision, exp8b): every selection frame is a thin WHITE line above and below the selected row or
 # section, open sides (the footer toggle language). frame A (A6) is gone.
 def test_no_row_lines_around_the_only_row_of_track_fx(self):
  # maintainer rule: the row frame only shows when there are several rows to choose from
  d=self.d;d.press(TRACKS);self.assertEqual(d.page(),0x1a);s=d.screen()
  for y in (0,1,2,3,4,68,70):self.assertLess(int((s[y,8:1270]==WHITE).sum()),300,y)
  # exp13 (18 Nov): the selected section (EQ | Compressor | Saturator) has white lines above (y 72) and below
  # (y 420) again, open sides; no track-colour columns (run 22)
  colour=d.call(D.TRACK_COLOUR,0) # exp14: the lines in the track colour
  self.assertGreater(int((s[72,8:620]==colour).sum()),600);self.assertGreater(int((s[420,8:620]==colour).sum()),600)
  self.assertFalse((s[72:421,4:6]==colour).all())
  self.assertLess(int((s[72,640:930]==colour).sum()),100)                                # Compressor not selected
  d.press(D.RIGHT);d.run(4);s=d.screen();self.assertGreater(int((s[72,640:930]==colour).sum()),280);self.assertLess(int((s[72,8:620]==colour).sum()),100)
  self.assertEqual(int((s[100:400,4]==FRAME_A).sum()),0)
 def test_no_lines_in_the_mod_fx_view_but_around_the_active_send_fx_row(self):
  line=lambda s:max(int((s[y,4:1276]==WHITE).sum()) for y in range(0,430))
  d=self.d;d.press(FX);d.run(4);self.assertLess(line(d.screen()),1000)
  d.footer_tap('Send FX');d.run(4);s=d.screen();self.assertGreater(line(s),1200)   # two rows to choose from: Delay / Reverb
  self.assertLess(max(int((s[y,4:1276]==FRAME_A).sum()) for y in range(0,430)),1200)   # no frame A line any more
  self.assertEqual([y for y in range(0,430) if (s[y,6:1278]==WHITE).sum()>1200],[7,73])   # Delay row; exp14: the upper line at y 7 (y 4 is cut off by the panel)
  self.assertNotEqual(int(s[40,6]),WHITE)                                                    # open sides
  d.footer_tap('Mod FX');d.run(4);self.assertLess(line(d.screen()),1000)
 def test_settings_and_perform_keep_their_row_lines(self):
  line=lambda s:max(int((s[y,4:1276]==WHITE).sum()) for y in range(0,430))
  d=self.d;d.press(PROJ);s=d.screen();self.assertGreater(line(s),1200)                 # Chord / Arp rows
  self.assertEqual([y for y in range(0,430) if (s[y,4:1276]==WHITE).sum()>1200],[5,74])   # run 21 (final): Chord row at the top
  d.footer_tap('Settings');d.run(4);s=d.screen();self.assertGreater(line(s),1200)      # several sections
  self.assertLess(max(int((s[y,4:1276]==FRAME_A).sum()) for y in range(0,430)),1200)


ENTER={'Tracks':lambda d:None,'Track FX':lambda d:d.press(TRACKS),'Mod FX':lambda d:d.press(FX),
       'Send FX':lambda d:(d.press(FX),d.footer_tap('Send FX')),'XY Pads':lambda d:(d.press(FX),d.footer_tap('XY Pads')),
       'Perform':lambda d:d.press(PROJ),'Macro':lambda d:(d.press(PROJ),d.footer_tap('Macro')),
       'Settings':lambda d:(d.press(PROJ),d.footer_tap('Settings')),'Projects':lambda d:(d.press(PROJ),d.footer_tap('Projects')),
       'Mixer':lambda d:d.press(MIXER),'Launch':lambda d:d.press(LAUNCH),'SEQ':lambda d:d.press(SEQ),'INST':lambda d:d.press(INST)}


@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 build')
class TracksFooter(Booted):
 """Run 20 (14 Nov, docs/port-1.6.8/RUN20_COORDINATOR.md): the Tracks footer was crammed by the view toggles
 "Tracks | Track FX" (slots 4/5 from x 799), which covered the native "Sample Pool: n CPU: n%" label. Now the footer
 readout is "CPU: n%" (one space), the Sample Pool is a readout on the Settings page, and the project name, the key,
 the CPU readout and the left edge of the "Tracks" toggle stand at equal gaps (on the rendered text; the CPU readout
 is reserved two digits wide)."""
 def ink_runs(self,top=436,bottom=466):
  s=self.d.rgb()[top:bottom,:].max(axis=2);cols=[x for x in range(1280) if (s[:,x]>40).any()];runs=[[cols[0],cols[0]]]
  for x in cols[1:]:
   if x-runs[-1][1]>30:runs.append([x,x])
   else:runs[-1][1]=x
  return runs
 def test_cpu_readout_with_one_space_and_no_sample_pool(self):
  d=self.d;self.assertEqual(d.page(),0x02);self.assertEqual(d.text(D.ROOT+0x484+0x31,40),'CPU: 0%')
 def test_equal_gaps_between_name_key_cpu_and_the_tracks_toggle(self):
  d=self.d;tabs={f[0]:f[2] for f in d.footer()};self.assertEqual(sorted(tabs),['Track FX','Tracks'])
  runs=self.ink_runs();name,key,cpu=runs[0],runs[1],runs[2]
  self.assertLess(name[0],20);self.assertLess(cpu[1],tabs['Tracks'])
  g1,g2=key[0]-name[1],cpu[0]-key[1]
  self.assertLessEqual(abs(g1-g2),2);self.assertGreater(g1,100)
  # to the toggle: the same gap once the CPU reads two digits (the readout is reserved for them)
  self.assertLessEqual(abs((tabs['Tracks']-cpu[1])-g1-(92-int(d.r(D.ROOT+0x484+0x58)))),3)
 def test_track_fx_view_has_its_toggles_at_the_same_place(self):
  d=self.d;a=[(f[0],f[2],f[3]) for f in d.footer()];d.press(TRACKS);self.assertEqual(d.page(),0x1a)
  self.assertEqual([(f[0],f[2],f[3]) for f in d.footer()],a)
 def test_settings_shows_the_sample_pool_in_the_free_global_settings_column(self):
  d=self.d;pool=d.r(d.app+0x720+0x4ab8);self.assertGreater(pool,0)   # the native Tracks view's count (its old footer value)
  d.press(PROJ);d.footer_tap('Settings');d.run(4)
  s=d.rgb().max(axis=2);self.assertGreater(int((s[56:110,1124:1276]>40).sum()),300)   # "Sample Pool" over its value
  d.full_repaint();self.assertEqual(int((d.rgb().max(axis=2)!=s).sum()),0)
 def test_the_track_columns_moved_up_as_chosen(self):
  # version 3 "even rhythm" (owner_choice_v3.png): level rails 12 px up (299/306), the XY square 14 px up (364)
  s=self.d.screen();x=6+159*2   # an unselected column (black ground)
  self.assertTrue((s[364:366,x+66:x+90]==s[364,x+66]).all());self.assertNotEqual(int(s[364,x+66]),BG)
  self.assertTrue((s[358,x+66:x+90]==BG).all());self.assertTrue((s[389:403,x+66:x+90]==BG).all())
  self.assertTrue((s[299,x+32:x+124]!=BG).all());self.assertTrue((s[306,x+32:x+124]!=BG).all())
  self.assertTrue((s[311,x+32:x+124]==BG).all());self.assertTrue((s[318,x+32:x+124]==BG).all())


@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 build')
class Repaint(Booted):
 """Run 20 (Track FX "never felt right"; run 19 measured ~5x the emulator time of the Tracks page per frame).
 Cause: our apply-time footer additions were missing from the header snapshot the root header compares every frame,
 so the header was applied, and the whole screen repainted, on every frame of almost every page. Now the header is
 applied only when it changes, and a page repaints only when one of its widgets asks for it (Tracks and Mixer: native
 meters every frame, as on stock; Mod FX: its animated picture)."""
 # A header apply always writes the title label's x (08181D1A: str r7,[root+0x258], 6 or 0x33). Marking it with 7
 # shows whether an apply ran since (a state check; a code hook on the apply counted nothing on the CI runner
 # although it counted locally: CI 8e8329a/91a6593). 7 keeps the title on screen if a paint happens meanwhile.
 def mark(self):self.d.w(D.ROOT+0x258,7)
 def applied(self):return self.d.r(D.ROOT+0x258)!=7
 def test_no_header_apply_while_nothing_changes_on_any_page(self):
  d=self.d
  self.mark();d.press(TRACKS);self.assertEqual(d.page(),0x1a);self.assertTrue(self.applied())   # the mark works: a page change applies
  for name,enter in ENTER.items():
   d.restore(self.snap);enter(d);d.run(10);self.mark();d.run(10);self.assertFalse(self.applied(),name)
 def test_quiet_pages_draw_nothing_while_nothing_changes(self):
  d=self.d
  for name in ('Track FX','Send FX','XY Pads','Perform','Macro','Settings','Projects','Launch','SEQ','INST'):
   d.restore(self.snap);ENTER[name](d);d.run(10);ops=d.dma.ops;d.run(10);self.assertEqual(d.dma.ops-ops,0,name)
 def test_a_change_repaints_once_and_the_header_is_applied_when_it_changes(self):
  d=self.d;d.press(TRACKS);d.run(10);ops=d.dma.ops;d.turn(1,1);self.assertGreater(d.dma.ops-ops,0)
  ops=d.dma.ops;d.run(10);self.assertEqual(d.dma.ops-ops,0)                           # settled
  self.mark();d.press(TRACKS);self.assertEqual(d.page(),0x02);self.assertTrue(self.applied())  # a page change applies
 def same_as_full_repaint(self,what):
  d=self.d;d.run(6);a=d.screen().copy();d.full_repaint();b=d.screen()
  self.assertEqual(int((a!=b).sum()),0,'%s: the screen differs from a full repaint of the same state'%what)
 def test_every_page_after_turns_arrows_and_footer_taps_shows_what_a_full_repaint_shows(self):
  """Nothing may stay stale now that the header no longer repaints the screen every frame."""
  d=self.d
  for name,enter in ENTER.items():
   acts=[('idle',lambda:None),('turn 1',lambda:d.turn(1,12800)),('turn 6',lambda:d.turn(6,-12800)),
         ('left',lambda:d.press(D.LEFT)),('right',lambda:d.press(D.RIGHT)),('up',lambda:d.press(D.UP)),('down',lambda:d.press(D.DOWN)),
         ('burger',lambda:d.tap(*D.BURGER)),('burger twice',lambda:(d.tap(*D.BURGER),d.tap(*D.BURGER)))]
   d.restore(self.snap);enter(d);d.run(4);acts+=[('tap '+f,lambda f=f:d.footer_tap(f)) for f in footer(d) if f not in ('Load','Save')]
   for what,act in acts:
    d.restore(self.snap);enter(d);d.run(4);act();self.same_as_full_repaint(name+', '+what)
 def test_track_fx_meter_movement_changes_only_the_meter(self):
  import struct
  d=self.d;d.press(TRACKS);d.run(10);a=d.screen().copy()
  U=0x24041a00;serial=d.r(U+0x18);sel=d.r(U+8)   # fx_ui.c Ui: serial +18, selected +8; publication META 240416C0 + 2B4
  d.u.mem_write(0x240416c0+0x2b4,struct.pack('<IIf',4,((serial&0x0fffffff)<<4)|(sel&15),6.0));d.run(6);b=d.screen()
  ys,xs=(a!=b).nonzero();self.assertGreater(len(xs),200)
  self.assertGreaterEqual(int(xs.min()),893);self.assertLessEqual(int(xs.max()),911)   # inside the GR meter frame
  self.same_as_full_repaint('Track FX with gain reduction')


@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 build')
class Run22(Booted):
 """Run 22 (P168 exp8e, maintainer decisions 14/15 Nov, docs/STATUS.md): the Motion button on the synth pages, the
 truncated "Motio" readout, and the CPU Log (Settings switch, \\BENTO_DIAG.log). Emulator evidence only: there is no
 M7 here, so the native load history is written by the test (the figure the Tracks footer shows)."""
 def synth_page(self,x):
  d=self.d;d.press(PROJ)
  for _ in range(x//160):d.press(D.RIGHT);d.run(3)   # exp17: Right picks the track (the Perform strip is gone)
  d.run(5);d.press(INST);d.run(15)
 def readout(self):return self.d.text(D.ROOT+0x34+0x1ae,32)
 def lit(self,label):
  d=self.d;slot=[f[1] for f in d.footer() if f[0]==label][0];return d.b(D.ROOT+0x564+slot*0xd0+0xac)
 def test_motion_button_right_of_matrix_on_the_wavetable_and_granular_pages(self):
  d=self.d
  for x in (240,880):   # Wave (Wavetable), Grain (Granular)
   d.restore(self.snap);self.synth_page(x);self.assertEqual(d.page(),0x09)
   f=[(t,k,left) for t,k,left,_,_,_ in d.footer()]
   # Wavetable: the native tabs stay hidden; Granular: Dashboard | Grain 1 | Grain 2 moved one slot left (slots 0..2)
   self.assertEqual([t for t,_,_ in f],(['Dashboard','Grain 1','Grain 2'] if x==880 else [])+['Mod','Matrix','Motion'])
   self.assertEqual([k for _,k,_ in f[-3:]],[3,4,5]);self.assertEqual([l for _,_,l in f[-3:]],[640,799,958])   # right-aligned, before 1:1
   self.assertEqual(self.lit('Motion'),0)
   d.footer_tap('Motion');d.run(6);self.assertEqual(self.lit('Motion'),1)                   # armed: filled like MOD when on
   self.assertFalse(self.readout().startswith('Motio'),self.readout())                      # no truncated label over 1:1
   d.press(PROJ);d.run(40);d.press(PROJ);d.run(10)   # the same toggle as PROJ's (exp19: slot 5 of the Macro view, reached with the PROJ cycle; its text is the Motion status)
   slot5=[f for f in d.footer() if f[1]==5][0];self.assertEqual(d.b(D.ROOT+0x564+5*0xd0+0xac),1,slot5)
   d.tap(slot5[2]+slot5[4]//2,slot5[3]+slot5[5]//2);d.run(6);self.assertEqual(d.b(D.ROOT+0x564+5*0xd0+0xac),0)
 def test_motion_armed_from_proj_shows_lit_on_the_synth_page_and_no_motio_readout(self):
  d=self.d;d.press(PROJ);d.press(D.RIGHT);d.run(5);d.footer_tap('Macro');d.run(8);d.footer_tap('Motion');d.run(6);self.assertEqual(self.lit('Motion'),1)
  d.press(INST);d.run(15);self.assertEqual(d.page(),0x09);self.assertEqual(self.lit('Motion'),1)
  self.assertFalse(self.readout().startswith('Motio'),self.readout())
 def cpu_log(self,on):
  d=self.d;d.press(PROJ);d.footer_tap('Settings');d.run(6)
  d.press(D.DOWN);d.run(4);d.press(D.DOWN);d.run(4);d.turn(7,12800 if on else -12800);d.run(6)   # Pads row, encoder 8
 def load(self,value):
  import struct
  d=self.d;obj=d.r(D.CPU_OBJECT)+D.CPU_HISTORY;d.u.mem_write(obj,bytes(1024));d.u.mem_write(obj+4*9,struct.pack('<f',value))
  d.u.mem_write(obj,struct.pack('<256f',*[value]*256))   # exp11: every slot (the log samples from power-on, so the native history index has moved)
 def read_log(self):
  d=self.d;buf,fil,got,dst=0x20010000,0x20011000,0x20011400,0x20012000
  d.u.mem_write(buf,b'\\BENTO_DIAG.log\0');d.u.mem_write(fil,bytes(0x400))
  if d.call(D.F_OPEN,fil,buf,1):return ''
  out=b''
  while True:
   d.call(D.F_READ,fil,dst,0x1000,got);n=d.r(got);out+=bytes(d.u.mem_read(dst,n))
   if n<0x1000:break
  d.call(D.F_CLOSE,fil);return out.decode()
 def seconds(self,n):
  for _ in range(n):self.d.t+=1000;self.d.run(1)
 def test_cpu_log_switch_in_settings(self):
  d=self.d;d.press(PROJ);d.footer_tap('Settings');d.run(6)
  self.assertEqual(d.r(D.DIAG_BOX),0x43505501)   # exp11 (17 Nov): on after every power-on
  self.cpu_log(False);self.assertEqual(d.r(D.DIAG_BOX),0x43505500)
  d.run(30);self.assertEqual(d.r(D.DIAG_BOX),0x43505500)   # Off holds (until the next power-off)
  self.cpu_log(True);self.assertEqual(d.r(D.DIAG_BOX),0x43505501)
 def test_cpu_log_writes_one_summary_line_at_the_next_project_load_naming_the_project(self):
  d=self.d;log=self.read_log();self.assertRegex(log,r'boot gen=1 fw=(P168 (exp|perf)[0-9a-z]+|Playground [0-9.]+ exp[0-9a-z]+) ')   # exp54: the image label 'Playground 1.0 exp54'
  n0=log.count('\ncpu ')+log.startswith('cpu ')   # exp11: the log is on from power-on, so the boot autoload may already write one
  self.cpu_log(False);self.load(0.37);self.cpu_log(True);d.press(TRACKS);d.run(4)   # exp11: Off/On starts a new period
  self.seconds(25);self.assertEqual(d.r(D.DIAG_BOX+4)&0xffffff,37|37<<8|37<<16)   # the last 10 s window survives a reset
  self.load(0.61);self.seconds(3);self.load(0.20);self.seconds(2)
  d.load_project(0);log=self.read_log().splitlines()
  cpu=[l for l in log if l.startswith('cpu ')];self.assertEqual(len(cpu),n0+1,log)
  line=cpu[-1];self.assertIn(' project=\\Projects\\Demo ',line);self.assertIn(' max=61 ',line);self.assertIn(' min=20 ',line)
  self.assertIn(' peak=61 ',line);self.assertIn(' bpm=120 ',line);self.assertIn(' types=15125634 ',line);self.assertIn(' motion=0 ',line)
  self.assertRegex(line,r'^cpu gen=1 ms=\d+ project=\S+ samples=3\d min=20 avg=\d+ max=61 peak=61 peak_ms=\d+ .* windows=(\d+/\d+/\d+ ?)+fu=\d+ te=\d+ dte=\d+ dce=\d+ hits=\d+$') # exp24: display transfer errors, drum hits
  self.assertNotIn('BENTO_CRASHES.log',[o[0] for o in d.opens])
  self.assertFalse([l for l in log if l.startswith('audio ')],log)   # exp10 item 6: no M7 copy here -> no audio line
 def test_exp10_cpu_log_audio_line_from_the_stock_audio_counters(self):
  # exp10 item 6: the M7 copies the stock late-block / gap counters and the max graph cycles of the last second into
  # 240419C0 (arp_audio.cpp audio_stats; no M7 here, so the test writes that line); external clock = clock object
  # (model+8) +180 set and its F8 tick index (+1190) moving.
  import struct
  d=self.d;A=0x240419c0;m=d.r(D.CPU_OBJECT)
  self.load(0.5);self.cpu_log(True);d.press(TRACKS);d.run(4)
  d.u.mem_write(A,struct.pack('<4I',0x41554431,5,2,640000));d.u.mem_write(m+0x188,b'\1');d.w(m+0x1198,100)
  self.seconds(3);d.u.mem_write(A+4,struct.pack('<3I',12,3,1600000));d.w(m+0x1198,140);self.seconds(2)
  d.u.mem_write(A+12,struct.pack('<I',700000));self.seconds(2)
  d.load_project(0);log=self.read_log().splitlines()
  i=[k for k,l in enumerate(log) if l.startswith('cpu ')];self.assertTrue(i,log)
  self.assertEqual(log[i[-1]+1],'audio late=+7/12 gaps=+1 render_max_pct=125 ext_clock=1')   # 1,600,000 / 1,280,000
  d.u.mem_write(m+0x188,b'\0');d.w(m+0x1198,200);self.seconds(3);d.load_project(0)
  log=self.read_log().splitlines();self.assertEqual(log[-1],'audio late=+0/12 gaps=+0 render_max_pct=54 ext_clock=0')
 def test_cpu_log_off_writes_no_summary_and_reads_nothing(self):
  # on the Settings page (the native Tracks view reads the same figure for its own footer)
  d=self.d;self.cpu_log(False);d.press(PROJ);d.footer_tap('Settings');d.run(6);calls,h=d.count_calls(D.CPU_FIGURE);self.addCleanup(d.u.hook_del,h);self.load(0.5);self.seconds(15)
  self.assertEqual(len(calls),0)                                        # Off: the native figure is not even read
  self.cpu_log(True);n=len(calls);self.seconds(5);self.assertGreaterEqual(len(calls)-n,4);self.cpu_log(False)   # On: once a second
  n0=self.read_log().count('cpu ');d.load_project(0);self.assertEqual(self.read_log().count('cpu '),n0)
 def test_cpu_log_own_cost(self):
  """Instructions the logger runs (emulator count, not device CPU): per frame while Off, per sampled second while On."""
  import json
  d=self.d;uu=json.loads((Path(D.image_path()).parent/'manifest.json').read_text())['ui_symbols'];entry=uu['diag_tick']
  from unicorn import UC_HOOK_CODE
  from unicorn.arm_const import UC_ARM_REG_LR
  st={'ret':None,'n':0,'calls':0}
  def code(u,a,size,_):
   if a==entry:st['ret']=u.reg_read(UC_ARM_REG_LR)&~1;st['calls']+=1
   if st['ret'] is not None:
    st['n']+=1
    if a==st['ret']:st['ret']=None
  self.cpu_log(False)   # exp11: on from power-on
  h=d.u.hook_add(UC_HOOK_CODE,code)
  try:
   d.run(10);off=st['n']/max(st['calls'],1)
   self.cpu_log(True);d.press(TRACKS);d.run(4);st['n']=st['calls']=0
   self.seconds(10);on=st['n']/10
  finally:d.u.hook_del(h)
  print('\nCPU Log cost (emulated instructions): Off %.0f per frame, On %.0f per second (one sample)'%(off,on))
  self.assertLess(off,40);self.assertLess(on,15000)


@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 build')
class Exp10DoubleSeq(Booted):
 """exp10: Double Seq doubles the automation lanes A-D too, in one Undo step. Native 1.6.8 Double (model event
 1044) doubles the length and the notes and leaves the lane values of the new half alone (stock behaviour, checked
 in this session: lanes 16..31 stayed 0). Lanes are written and read through the native lane writer/reader on the
 real sequence; the Double and the Undo are tapped in the real burger menu of the SEQ page."""
 @classmethod
 def prepare(cls,d):
  d.press(D.RIGHT);d.run(4);d.press(SEQ);d.run(10);d.tap(400,200);d.run(6)   # Bass, SEQ, one note -> Seq 1
 FILES={'Projects/Demo/project.xml':D.project([('samtrack','Kit'),('wttrack','Bass')])} if N.BENTO_FW>=168 else None
 def burger(self,x,y):self.d.tap(*D.BURGER);self.d.run(6);self.d.tap(x,y);self.d.run(10)
 def test_double_seq_repeats_lanes_a_to_d_and_one_undo_restores_everything(self):
  d=self.d;h=d.sequence(1);self.assertEqual(d.prop(h,0x62),16)
  for p in range(16):d.set_lane(h,0,p,(p+1)*10)                              # lane A: a ramp
  d.set_lane(h,3,5,77);d.run(4)                                                # lane D: one value
  self.burger(828,266)                                                         # Double Seq
  self.assertEqual(d.prop(h,0x62),32)
  self.assertEqual(d.lane(h,0,32),[(p%16+1)*10 for p in range(32)])
  self.assertEqual(d.lane(h,3,32),[77 if p%16==5 else 0 for p in range(32)])
  self.assertEqual(d.lane(h,1,32),[0]*32)
  self.burger(1188,402)                                                        # Undo: one step
  h=d.sequence(1);self.assertEqual(d.prop(h,0x62),16)
  self.assertEqual(d.lane(h,0,32),[(p+1)*10 for p in range(16)]+[0]*16)
  self.assertEqual(d.lane(h,3,32),[77 if p==5 else 0 for p in range(32)])
 def test_double_seq_without_automation_writes_no_lane(self):
  d=self.d;h=d.sequence(1);writes=[]
  hk=d.u.hook_add(D.UC_HOOK_CODE,lambda *a:writes.append(1),begin=d.LANE_WRITER,end=d.LANE_WRITER)
  d.u.ctl_remove_cache(0x08040000,0x08200000)
  try:self.burger(828,266)
  finally:d.u.hook_del(hk)
  self.assertEqual(d.prop(h,0x62),32);self.assertEqual(writes,[])


class Exp25NewClip(Booted):
 """exp25 item 8 (24 Nov: "yes definitly"): Settings, row Project, "New Clip" = the length of newly made clips
 (1, 2, 4, 8, 16, 32, 64 bars; 4 = the stock 16 steps with Snap Mode On). The new clips are made by the native slot
 tap of the Launch page (native 08138168, constructor call 08138278 through new_clip_create)."""
 FILES={'Projects/Demo/project.xml':D.project([('wttrack','Wave'),('samtrack','Kit')])} if N.BENTO_FW>=168 else None
 # 1.6.8 native track lookup, child lookup, type getter (as port/device168.py; written so make_tree leaves them alone)
 TRACK,CHILD,TYPE=int('8134dbc',16),int('8134d76',16),int('8135490',16)
 def clips(self,t):
  d=self.d;out=[];d.w(0x20010400,0);d.call(self.TRACK,D.MODEL,t,0x20010400);tr=d.r(0x20010400)
  for i in range(32):
   d.w(0x20010410,tr);d.w(0x20010420,0)
   if not d.call(self.CHILD,D.MODEL,0x20010410,i,0x20010420):break
   h=d.r(0x20010420);d.w(0x20010430,h)
   if d.call(self.TYPE,D.MODEL,0x20010430)==0x18:out.append((d.prop(h,0x73),d.prop(h,0x62)))
  return sorted(out)
 def settings(self,detents):
  d=self.d;d.press(PROJ);d.footer_tap('Settings');d.run(4);d.tap(560,315);d.run(3)   # the Project row
  if detents:d.turn(3,12800*detents);d.run(4)
 def new_clips(self):
  d=self.d;d.press(LAUNCH);d.run(5);d.tap(84,200);d.tap(244,240);d.run(4)            # Wave row 2, Kit row 3
  return self.clips(0),self.clips(1)
 def test_default_is_the_stock_length(self):
  self.settings(0);self.assertEqual(self.new_clips(),([(0,16),(1,16)],[(0,16),(2,16)]))
 def test_eight_bars_and_one_bar(self):
  self.settings(1);self.assertEqual(self.new_clips(),([(0,16),(1,32)],[(0,16),(2,32)]))
  self.d.restore(self.snap);self.settings(-2);self.assertEqual(self.new_clips(),([(0,16),(1,16)],[(0,16),(2,16)])) # exp33: the lowest value is 1 bar = 16 steps (the stock length); one detent up from it is 2 bars = 32
 def test_sixty_four_bars_is_the_last_value_and_existing_clips_keep_their_length(self):
  self.settings(9);self.assertEqual(self.new_clips(),([(0,16),(1,256)],[(0,16),(2,256)]))
  d=self.d;d.tap(84,200);d.tap(244,240);d.run(4)                                       # tapping them again: no change
  self.assertEqual((self.clips(0),self.clips(1)),([(0,16),(1,256)],[(0,16),(2,256)]))
 def test_the_cell_shows_the_value(self):
  d=self.d;self.settings(1);reg=d.r(int('30032de4',16));names=d.r(reg+0xbd*32+8)   # 1.6.8 registry pointer
  self.assertEqual(d.text(d.r(reg+0xbd*32+4)),'New Clip');self.assertEqual(d.text(d.r(names+4*3)),'8 bars')
 def test_loading_a_project_keeps_its_clip_lengths(self):
  # exp26: New Clip also on the native track creation (0813DF9C); a project load must not change saved clips.
  # exp31: the test project has no clips in its file; the loader gives such tracks a new clip (FinalizeBankLoading,
  # hooked now), so the project is saved once here with its clips (stock length), and those must keep their length.
  d=self.d;d.press(LAUNCH);d.run(5);d.tap(84,200);d.run(4);d.press(PROJ);d.run(4);d.footer_tap('Projects');d.run(6);d.footer_tap('Save');d.run(40)
  self.settings(1);d.load_project(0);self.assertEqual((self.clips(0),self.clips(1)),([(0,16),(1,16)],[(0,16)]))


class Exp27RecordIntoEmptySlot(Booted):
 """exp27 (on exp25 9dafc779: "Record and Play ... no clip is created and the metronome isn't playing"; suspected
 New Clip). The record path as far as the M4 goes, from the M7's own ring records (the M7 is not emulated):
   - cue: a pad on an empty Launch slot = ring record A3 {track, row} (M7 pad module 08085552) -> 08140494 -> 08138168
     with create=1 -> constructor 0812F878 (through new_clip_create);
   - Record+Play = ring record 8E state 1 (08139500: record flag A5=1 on the selected track, Undo snapshot of the selected
     clip, "play row" 64/63); Stop = 8E state 0.
 Stock 1.6.8 in this harness (checked in this session): the cue makes the clip and announces it to the audio core with
 the 3E records below (Step Count 16); 8E/1 sends A5=1, 64=1, 63=row and constructs no clip; on a selected slot that was
 never cued (selection without create, model event AB) 8E/1 sends only A5=1 and makes no clip either. The build must do
 exactly that, with only Step Count following New Clip."""
 FILES=Exp25NewClip.FILES;TRACK,CHILD,TYPE=Exp25NewClip.TRACK,Exp25NewClip.CHILD,Exp25NewClip.TYPE
 clips=Exp25NewClip.clips;settings=Exp25NewClip.settings
 CTOR,CLONE=int('812f878',16),int('812f92d',16)   # 1.6.8 node constructor (new_clip_create calls it); the return
 # address of the native copy wrapper 0812F91E, which 8E/1 uses for its Undo snapshot of the selected clip (not a new clip)
 def watch(self):
  d=self.d;self.sent=[];self.made=[]
  def ring(u,acc,a,size,v,x):self.sent.append((a-d.shm)//24)
  def ctor():
   if d.u.reg_read(D.UC_ARM_REG_R1)==0x18 and d.u.reg_read(D.UC_ARM_REG_LR)|1!=self.CLONE:self.made.append(1)
  self.cb=(ring,ctor)
  from unicorn import UC_HOOK_MEM_WRITE
  self.hk=[d.u.hook_add(UC_HOOK_MEM_WRITE,ring,begin=d.shm,end=d.shm+0x17ff),
           d.u.hook_add(D.UC_HOOK_CODE,lambda *a:ctor(),begin=self.CTOR,end=self.CTOR)]
  d.u.ctl_remove_cache(0x08040000,0x08200000)
 def unwatch(self):
  for h in self.hk:self.d.u.hook_del(h)
 def step(self,act):
  """(clips constructed, the 3E records to the audio core as (object, key, value)) of one action."""
  d=self.d;self.sent.clear();self.made.clear();act();d.run(8);out=[]
  for i in sorted(set(self.sent)):
   r=struct.unpack('<6I',bytes(d.u.mem_read(d.shm+i*24,24)))
   if r[0]==0x3e:out.append((r[2],r[3],r[4]))
  return len(self.made),out
 def cue_and_record(self,steps):
  d=self.d;d.press(TRACKS);d.run(6);self.watch()
  try:
   made,sent=self.step(lambda:d.event(0xa3,3,0))                   # pad of track 1, row 4 (empty)
   self.assertEqual(made,1);self.assertEqual(self.clips(0),[(0,16),(3,steps)]);sel=d.r(D.MODEL+0x144);self.assertTrue(sel)
   t=d.tracks()[0][0];keys=[(k,v) for o,k,v in sent if o==t and k!=0x82]   # (82 = the name pointer)
   self.assertEqual(keys,[(0x60,10),(0x62,steps),(0x61,1),(0x73,3),(0x68,1),(0x1d8,1),(0x188,0),(0x1da,0),(0x64,1),(0xa1,t)])
   self.assertEqual(self.step(lambda:d.event(0x8e,1)),(0,[(t,0xa5,1),(t,0x64,1),(t,0x63,3)]))   # Record+Play
   self.assertEqual(d.r(D.MODEL+0x144),sel)
   self.assertEqual(self.step(lambda:d.event(0x8e,0)),(0,[(t,0xa5,0)]))                     # Stop
   self.assertEqual(self.clips(0),[(0,16),(3,steps)])
  finally:self.unwatch()
 def test_cue_then_record_at_the_default_is_stock(self):self.cue_and_record(16)
 def test_cue_then_record_at_eight_and_one_bar(self):
  self.settings(1);self.cue_and_record(32)
  self.d.restore(self.snap);self.settings(-2);self.cue_and_record(16)
 def test_record_on_a_slot_that_was_never_cued_makes_no_clip_as_stock(self):
  d=self.d;self.settings(1);d.press(TRACKS);d.run(6);e=0x20010600;t=d.tracks()[0][0]
  for i,v in enumerate((0xab,t,5,0,0)):d.w(e+4*i,v)                # select track 1 row 6 without create (model event AB)
  self.watch()
  try:
   self.assertEqual(self.step(lambda:d.call(D.MODEL_POST,D.MODEL,e)),(0,[]));self.assertEqual(d.r(D.MODEL+0x144),0)
   self.assertEqual(self.step(lambda:d.event(0x8e,1)),(0,[(t,0xa5,1)]))
   self.assertEqual(self.step(lambda:d.event(0x8e,0)),(0,[(t,0xa5,0)]));self.assertEqual(self.clips(0),[(0,16)])
  finally:self.unwatch()
 def new_instrument_then_record(self,steps,pages=()):
  """Maintainer's flow (coordinator, 26 Nov): an instrument onto an empty track, then straight REC+PLAY, no Launch cue.
  Stock 1.6.8 here (checked in this session, also in a new project and after TRACKS/LAUNCH/MIXER/PROJ/SEQ/FX): INST on
  the empty third track, New, Wavetable makes the track (0813F730, its clip constructed at 0813F84C), selects
  it with clip 1 (row 0, 16 steps) as the native selected clip (MODEL+144) and cues that row to the audio core
  (track 63=0, 64=1); REC down + 8E/1 then sends only the record flag A5=1 for the new track."""
  d=self.d;d.press(D.RIGHT);d.run(4);d.press(D.RIGHT);d.run(4);d.press(D.INST);d.run(10);d.footer_tap('New');d.run(10)
  self.watch()
  try:
   made,sent=self.step(lambda:d.tap(910,269))                                       # Wavetable
   d.run(20);self.assertEqual(made,1);self.assertEqual([n for _,n in d.tracks()],['Wave','Kit','Track 3'])
   t=d.tracks()[2][0];clips=self.clips(2);self.assertEqual([c for c in clips],[(0,steps)])
   self.assertTrue(d.r(D.MODEL+0x144))
   mine=[(k,v) for o,k,v in sent if o==t and k in (0x62,0x63,0x64,0x73)]
   self.assertEqual(sorted(set(mine)),[(0x62,steps),(0x63,0),(0x64,1),(0x73,0)])
   for p in pages:d.press(p);d.run(10)
   sel=d.r(D.MODEL+0x144)
   self.assertEqual(self.step(lambda:(d.down(14),d.event(0x8e,1))),(0,[(t,0xa5,1)]))   # REC held, PLAY
   self.assertEqual(self.step(lambda:(d.up(14),d.event(0x8e,0))),(0,[(t,0xa5,0)]))
   self.assertEqual(d.r(D.MODEL+0x144),sel);self.assertEqual(self.clips(2),[(0,steps)])
  finally:self.unwatch()
 def test_new_instrument_then_record_is_stock(self):self.new_instrument_then_record(16)
 def test_new_instrument_then_record_after_the_playground_pages(self):
  for p in (TRACKS,LAUNCH,MIXER,PROJ,SEQ,FX):self.d.restore(self.snap);self.new_instrument_then_record(16,(p,))
 def test_new_instrument_at_eight_bars_then_record(self):self.settings(1);self.d.press(TRACKS);self.d.run(6);self.new_instrument_then_record(32)


@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 build')
class InstTrackArrows(Booted):
 """Maintainer (18 Nov): on INST, Left/Right select the previous/next track (as on Tracks and the Mixer) and INST stays
 open on it. A one-shot track keeps them for its pads; on pad 1 / pad 16 they continue to the neighbouring track
 (owner's choice). Stock exp12, checked here: Right did nothing on a Wavetable INST page, Left opened Tracks."""
 FILES={'Projects/Demo/project.xml':D.project([('samtrack','Kit'),('wttrack','Bass'),('wttrack','Keys'),('wttrack','Lead')])} if N.BENTO_FW>=168 else None # (an empty Multisample would open its browser, page 14, where the arrows browse natively)
 @classmethod
 def prepare(cls,d):d.press(D.RIGHT);d.run(4);d.press(D.INST);d.run(10)   # Bass, INST
 INST=(0x07,0x08,0x09,0x0d,0x11)
 def at(self,key,frames=10):self.d.press(key);self.d.run(frames);return self.d.title()
 def test_arrows_step_through_the_tracks_and_stay_on_inst(self):
  d=self.d;self.assertTrue(d.title().startswith('Bass'));self.assertIn(d.page(),self.INST)
  self.assertTrue(self.at(D.RIGHT).startswith('Keys'));self.assertIn(d.page(),self.INST)
  self.assertTrue(self.at(D.RIGHT).startswith('Lead'));self.assertIn(d.page(),self.INST)
  self.assertTrue(self.at(D.RIGHT).startswith('Lead'))           # no fifth track: stays, no wrap
  self.assertTrue(self.at(D.LEFT).startswith('Keys'));self.assertTrue(self.at(D.LEFT).startswith('Bass'))
 def test_a_kit_keeps_its_pads_and_its_last_pad_continues(self):
  d=self.d;t=self.at(D.LEFT);self.assertTrue(t.startswith('Kit'),t);self.assertIn(d.page(),self.INST)
  first=t;t=self.at(D.RIGHT);self.assertTrue(t.startswith('Kit'),t);self.assertNotEqual(t,first)   # the next pad
  self.assertEqual(self.at(D.LEFT),first)
  t=self.at(D.LEFT);self.assertTrue(t.startswith('Kit'),t)       # pad 1 and no track before the kit: native wrap to 16
  self.assertTrue(self.at(D.RIGHT).startswith('Bass'))           # pad 16: on to the next track


class Exp12Mixer(Booted):
 """exp12 (17 Nov: "left right to switch between tracks in the mixer view"): Right/Left on the Mixer step through
 the strips. Before, the current strip was looked up at MODEL+13C, which is not the selection on 1.6.8, so Right always
 picked track 2."""
 FILES={'Projects/Demo/project.xml':D.project([('samtrack','A'),('wttrack','B'),('samtrack','C')])} if N.BENTO_FW>=168 else None
 @classmethod
 def prepare(cls,d):d.press(MIXER);d.run(6)
 def test_right_twice_reaches_track_3_and_left_comes_back(self):
  d=self.d
  for k in range(2):d.press(D.RIGHT,2,4);d.run(4)
  d.press(D.INST);d.run(10);self.assertTrue(d.title().startswith('C'),d.title())
  d.press(MIXER);d.run(6);d.press(D.LEFT,2,4);d.run(4);d.press(D.INST);d.run(10);self.assertTrue(d.title().startswith('B'),d.title())

class Exp13FxTracks(Booted):
 """exp13 (18 Nov): on the FX views Left/Right select the previous/next track (as Tracks, Mixer, INST); the view
 stays open. Up/Down in Mod FX switch the effect type (test_fxviews)."""
 FILES={'Projects/Demo/project.xml':D.project([('samtrack','A'),('wttrack','B'),('samtrack','C')])} if N.BENTO_FW>=168 else None
 def test_right_left_on_mod_fx_and_xy(self):
  d=self.d;d.press(FX);d.run(6)
  d.press(D.RIGHT,2,4);d.run(6);self.assertEqual(state(d),(0x0b,FX_FOOTER))
  d.press(INST);d.run(10);self.assertTrue(d.title().startswith('B'),d.title())
  d.press(FX);d.run(6);d.footer_tap('XY Pads');d.run(6);self.assertEqual(d.page(),0x0c)
  d.press(D.LEFT,2,4);d.run(6);self.assertEqual(d.page(),0x0c)
  d.press(INST);d.run(10);self.assertTrue(d.title().startswith('A'),d.title())


@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 build')
class Exp14DoubleCycle(Booted):
 """exp14 (exp13 hardware: "a very big bug"): on a one-shot track the Seq view's Step Count is the selected pad's
 own cycle. Double Seq doubled only the sequence, so the encoder showed 32 while the pad kept and played its 10/11
 steps. Now the pad's cycle follows (its steps repeated into the new half) and the Step Count shows the cycle."""
 FILES={'Projects/Demo/project.xml':D.project([('samtrack','Kit'),('wttrack','Bass')])} if N.BENTO_FW>=168 else None
 def test_double_doubles_the_pad_cycle_and_its_steps(self):
  d=self.d;d.press(SEQ);d.run(10);d.tap(80,120);d.run(6);d.footer_tap('Seq');d.run(8)
  for _ in range(4):d.turn(3,-12800);d.run(40)
  before=self.cells(d.screen())
  d.tap(*D.BURGER);d.run(6);d.tap(828,266);d.run(12)   # exp44: burger 3 x 3
  after=self.cells(d.screen())
  self.assertEqual(len(after),2*len(before));self.assertEqual(after[:len(before)],before);self.assertEqual(after[len(before):],before)
 @staticmethod
 def cells(s):
  """the step grid: (shown, filled) per cell, 8 per row from y 91, 89 px apart (frame grey, fill track colour)"""
  out=[];bg=s[380,1270]  # empty ground under the grid
  for i in range(32):
   x,y=54+159*(i%8),91+89*(i//8)
   if y>400 or s[y,x+6]==bg:break  # the cell's top edge
   out.append(int(s[y+30,x+28]!=bg))
  return out

class Sweep(Booted):
 def test_every_button_footer_button_and_burger_from_the_loaded_project(self):
  """Every hardware button (twice: the cycling buttons), in every state every visible footer button and the
  burger menu. Nothing may fault. (tools/port/sweep168.py runs the long form with arrows for the reports.)"""
  res=D.sweep(self.d,repeats=2,arrows=False)
  faults=['%s: %s'%(' > '.join('%s %s'%x for x in p),r) for p,r in res if r.startswith('FAULT')]
  self.assertGreater(len(res),60);self.assertEqual(faults,[])



def _syms():
 import json;return json.loads((Path(D.image_path()).parent/'manifest.json').read_text())['ui_symbols']
# 1.6.8 addresses written so make_tree leaves them alone: native track screen colour, pad bright / dim colour,
# the node property setter of the model handler (0813B4E8 path), the colour rotation word, the root's second footer line
H8=lambda x:int(x,16)
SCREEN_FN,BRIGHT_FN,DIM_FN,PROP_SET=H8('8142a04'),H8('8142a38'),H8('8142a98'),H8('812ecf4')
ROT=H8('240487f4');SUBTITLE=D.ROOT+0x34+0x60 if N.BENTO_FW>=168 else 0

@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 build')
class Exp26Colours(Booted):
 """exp26 item 2: Settings, row Project, "Colours" 1..8 = the colour of the fixed eight-colour sequence track 1
 starts with; the native track colour functions (screen index, pad bright / dim) rotate together."""
 def settings(self,detents):
  d=self.d;d.press(PROJ);d.footer_tap('Settings');d.run(4);d.tap(560,315);d.run(3)
  for _ in range(detents):d.turn(4,12800);d.run(4)
 def test_default_is_the_old_assignment(self):
  d=self.d;self.assertEqual(d.r(ROT),0)
  self.assertEqual([d.call(SCREEN_FN,t) for t in range(9)],[0xf7,0xf8,0xf9,0xfa,0xfb,0xfe,0xfd,0xfc,0xf2])
 def test_rotation_moves_screen_and_pads_together(self):
  d=self.d;screen=[d.call(SCREEN_FN,t) for t in range(8)];bright=[d.call(BRIGHT_FN,t) for t in range(8)];dim=[d.call(DIM_FN,t) for t in range(8)]
  self.settings(1);self.assertEqual(d.r(ROT),1)
  self.assertEqual([d.call(SCREEN_FN,t) for t in range(8)],screen[1:]+screen[:1])
  self.assertEqual([d.call(BRIGHT_FN,t) for t in range(8)],bright[1:]+bright[:1])
  self.assertEqual([d.call(DIM_FN,t) for t in range(8)],dim[1:]+dim[:1])
  self.assertEqual((d.call(BRIGHT_FN,8),d.call(DIM_FN,8),d.call(SCREEN_FN,8)),(0xffffff,0x64ffff,0xf2))   # stock beyond 8
  d.press(TRACKS);d.run(4);d.press(TRACKS);d.run(4)
  P=D.MODEL+N.MODEL_PADS;self.assertEqual(d.r(P+4),bright[1])                        # the pads follow (Tracks page)
 def test_the_cell_shows_one_to_eight_and_stops_at_eight(self):
  d=self.d;self.settings(12);self.assertEqual(d.r(ROT),7)
  reg=d.r(H8('30032de4'));self.assertEqual(d.text(d.r(reg+0xbe*32+4)),'Colours')

@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 build')
class Exp26MapFooter(Booted):
 """exp26 item 1: Map names the pad (drum / one-shot) or track (melodic) whose lock slot it sets, never a step;
 two footer lines (the title column holds about 15 characters)."""
 FILES={'Projects/Demo/project.xml':D.project([('samtrack','Kit'),('wttrack','Bass')])} if N.BENTO_FW>=168 else None
 def test_drum_pad(self):
  d=self.d;S=_syms();d.press(SEQ);d.run(6);self.assertEqual(d.page(),0x27)
  d.call(S['locks_arm']|1,1);d.run(3);self.assertEqual((d.title(),d.text(SUBTITLE)),('Map: Pad 1','Lock 1'))
  d.call(S['locks_arm']|1,2);d.run(3);self.assertEqual((d.title(),d.text(SUBTITLE)),('Map: Pad 1','Lock 2'))
  d.call(S['locks_mapped']|1,7,0);d.call(S['locks_arm']|1,0);d.run(3)
  self.assertEqual((d.title(),d.text(SUBTITLE)),('Pad 1 \xb7 Lock 2','Decay'))
  for _ in range(70):d.run(3)
  self.assertNotIn('Lock',d.title()+d.text(SUBTITLE))                                  # about three seconds, then normal

@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 build')
class Exp26MapTap(Booted):
 """exp26: Map armed on the piano roll, a tap on Level of the Wavetable INST header maps it (the strip catcher in
 macro_app_hit must not route the finger to a strip of a page that is not shown) and the footer names the track."""
 FILES={'Projects/Demo/project.xml':D.project([('wttrack','Bass'),('samtrack','Kit')])} if N.BENTO_FW>=168 else None
 def test_tap_maps_level(self):
  d=self.d;S=_syms();d.press(SEQ);d.run(6);self.assertEqual(d.page(),0x17)
  d.call(S['locks_arm']|1,3);d.run(2);d.press(INST);d.run(6);self.assertEqual((d.title(),d.text(SUBTITLE)),('Map: Track 1','Lock 1'))
  d.tap(85,30);d.run(6)
  self.assertEqual(d.page(),0x17);self.assertEqual((d.title(),d.text(SUBTITLE)),('Track 1 \xb7 Lock 1','Level'))

@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 build')
class Exp26LaunchWindow(Booted):
 """exp26 (on exp25: Launch pads only play Seq 1 / Seq 2 wherever the rectangle is): the pad window follows the
 cursor through the native scroll event, which sets the global property 71 (stock does the same on its own scroll)."""
 def test_cursor_moves_window_and_property_71(self):
  d=self.d;d.press(LAUNCH);d.run(5);self.assertEqual(d.page(),0x1e);sets=[]
  d.hook(PROP_SET,lambda:sets.append(tuple(d.args()[1:])) if d.args()[2]==0x71 else None);d.u.ctl_remove_cache(0x08040000,0x08200000)
  for _ in range(3):d.press(D.DOWN);d.run(2)
  self.assertEqual(d.r(D.MODEL+0x2540),2);self.assertEqual(sets,[(0xfffffffe,0x71,1),(0xfffffffe,0x71,2)])
  for _ in range(3):d.press(D.UP);d.run(2)
  self.assertEqual(d.r(D.MODEL+0x2540),0);self.assertEqual(sets[-1],(0xfffffffe,0x71,0))

@unittest.skipUnless(N.BENTO_FW>=168,'1.6.8 build')
class Exp26RepaintCap(Booted):
 """exp26 (approved): outside the sequencer pages at most 25 full repaints per second (one per 40 ms); requests in
 between are kept and drawn later, never dropped; sequencer pages repaint on every request. Measured: the Wavetable
 INST page repaints on every frame by itself in the emulator (60 of 60 frames before exp26)."""
 FILES={'Projects/Demo/project.xml':D.project([('wttrack','Bass'),('samtrack','Kit')])} if N.BENTO_FW>=168 else None
 PAINT,QUERY=H8('81701e8'),H8('8170170')   # 1.6.8: paint the whole tree after the clear; "anything to paint?"
 def count(self,frames,dirty=False):
  d=self.d;n=[0];hs=[d.u.hook_add(D.UC_HOOK_CODE,lambda *a:n.__setitem__(0,n[0]+1),begin=self.PAINT,end=self.PAINT)]
  if dirty:  # every query reports "repaint" (a page whose content changes on every frame)
   def q():a=d.args();d.u.mem_write(a[1],b'\x01\x00');d.ret(0)
   hs.append(d.u.hook_add(D.UC_HOOK_CODE,lambda *a:q(),begin=self.QUERY,end=self.QUERY))
  d.u.ctl_remove_cache(0x08040000,0x08200000);t0=d.r(H8('3001fe2c'))
  try:d.run(frames)
  finally:
   for h in hs:d.u.hook_del(h)
  d.u.ctl_remove_cache(0x08040000,0x08200000)
  return n[0],d.r(H8('3001fe2c'))-t0
 def test_wavetable_inst_page_is_capped(self):
  d=self.d;d.press(INST);d.run(6);self.assertEqual(d.page(),9)
  n,ms=self.count(60);self.assertGreater(n,0);self.assertLessEqual(n,ms//40+1,(n,ms))
 def test_a_request_inside_the_40_ms_is_drawn_later(self):
  d=self.d;d.press(INST);d.run(6);n,ms=self.count(60,dirty=True);self.assertLessEqual(n,ms//40+1,(n,ms))
  g=H8('240487e0');d.w(g,d.r(H8('3001fe2c')));d.w(g+4,1)                              # pending, just painted
  m,_=self.count(6);self.assertGreaterEqual(m,1);self.assertEqual(d.r(g+4),0)        # drawn, nothing left pending
 def test_sequencer_page_is_not_capped(self):
  d=self.d;d.press(SEQ);d.run(6);self.assertEqual(d.page(),0x17)
  n,ms=self.count(60,dirty=True);self.assertEqual(n,60,(n,ms))

if __name__=='__main__':unittest.main()

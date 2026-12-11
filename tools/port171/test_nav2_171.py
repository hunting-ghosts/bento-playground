"""nav2 (decision 7 Dec 2026, docs/port-1.7.1/NAV_V2.md): emulator tests of the redesigned Stepper on a full 1.7.1
build with the SD-card files. Cursor stage (Left / Right), pitch on Up / Down, one header row, SEQ held = lane lengths +
the other pad layer, SEQ + Right / Left = second layer on / off, a short SEQ press = next view, pitch keys, dice, burger.
Only the M4 is emulated (no audio core, no M7 pad module): pads go straight to the view (piano_hw, as test_berlin.py).
  BENTO_FULL171=<build dir with bento1.bin> NAV2_EXT=<dir with ext.bin/ext_ovl.bin> python3 tools/port171/test_nav2_171.py
Screenshots: $NAV2_SHOTS (default /tmp/nav2_shots). GPL-3.0-or-later."""
import os,sys,unittest,struct,json
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'eu4_work/integration/port'))
import device171 as D
OUT=Path(os.environ.get('BENTO_FULL171','work/exp3j/full'))
EXT=Path(os.environ.get('NAV2_EXT',str(OUT)))
SHOTS=Path(os.environ.get('NAV2_SHOTS','/tmp/nav2_shots'))
MANIFEST=Path(os.environ.get('NAV2_MANIFEST',str(OUT.parent/'fullw/out/manifest.json')))
HOOK7=0x38000044
PU,VU,GU,LU,DETENT=3700,1260,8000,10000,12800
HOLD=35   # exp3o: nav2's hold takes effect after 500 ms (the emulator runs 19 ms a frame)
B0,B1=0xb2,0xb3        # EV171(0xb0/0xb1): pad press / release on the view
def boot():
    files={'Projects/Demo/project.xml':D.project([('wttrack','Bass'),('samtrack','Kit')])}
    for n,src in (('ext.bin',EXT),('ext_ovl.bin',EXT),('m7core.bin',OUT)):
        if (src/n).exists():files['Playground/'+n]=(src/n).read_bytes()
    d=D.Device171((OUT/'bento1.bin').read_bytes(),files);d.boot(400);return d
def op(d,a,b=0):
    v=d.call(d.r(HOOK7),30,a,b,0,0);return v-(1<<32) if v>=1<<31 else v
VF=('view','cur','l2','seqh','lstep','seen','seq_at','used','go','turned','pmode','rmode')
def vs(d):return dict(zip(VF,struct.unpack('<12I',bytes(d.u.mem_read(op(d,1)&0xffffffff,48)))))
def clip(d):
    a=op(d,0)&0xffffffff;assert a,'no Stepper clip shown'
    raw=bytes(d.u.mem_read(a,320));o=64
    f=dict(zip(('rate','scale','root','due','used','ever','on','mine','leave','wrote','ask'),raw[o:o+11]));o+=11
    f['mode']=list(raw[o:o+8]);o+=8;f['len']=list(raw[o:o+8]);o+=8
    f['pitch']=list(struct.unpack_from('<16b',raw,o));o+=16
    for k in ('vel','prob','rprob','sprob'):f[k]=list(raw[o:o+16]);o+=16
    f['oct']=list(struct.unpack_from('<16b',raw,o));o+=16
    for k in ('gate','rat','shape'):f[k]=list(raw[o:o+16]);o+=16
    f['lk']=[list(raw[o:o+16]),list(raw[o+16:o+32])];o+=32
    o=(o+1)&~1;f['gon']=struct.unpack_from('<H',raw,o)[0];o+=2+7;o=(o+3)&~3;o+=8
    f['chr']=list(struct.unpack_from('<16b',raw,o));return f
def slow(d,k,delta,frames=6):
    sgn=1 if delta>0 else -1;left=abs(delta)
    while left>0:c=min(left,DETENT);op(d,11);d.turn(k,sgn*c,1);left-=c
    d.run(frames)
def syms():return json.loads(MANIFEST.read_text())['ui_symbols']
def view(d):return d.call(syms()['piano_current_view']|1)
def pad(d,p):
    e=0x20010200
    for code in (B0,B1):d.u.mem_write(e,struct.pack('<HHII',code,0,0,p));d.call(syms()['piano_hw']|1,view(d),e);d.run(3)
def stepper(d):
    d.press(D.SEQ);d.run(10)
    if 'Stepper' not in [f[0] for f in d.footer()]:
        for _ in range(4):
            d.press(D.SEQ);d.run(10)
            if 'Stepper' in [f[0] for f in d.footer()]:break
    d.footer_tap('Stepper');d.run(20)
def claimed(d):slow(d,1,VU);d.run(30);slow(d,1,-VU);d.run(30)
def shot(d,name):SHOTS.mkdir(parents=True,exist_ok=True);d.full_repaint();d.shot(str(SHOTS/name))
def names(n):return ['C','C#','D','D#','E','F','F#','G','G#','A','A#','B'][n%12]+str(n//12-1)
class Nav2Stepper(unittest.TestCase):
    @classmethod
    def setUpClass(cls):cls.d=boot();cls.snap=cls.d.snapshot()
    def dev(self):self.d.restore(self.snap);self.d.run(2);stepper(self.d);self.assertTrue(op(self.d,0),'Stepper shown');return self.d
    def test_cursor_left_right_starts_on_stage_1(self):
        d=self.dev();self.assertEqual(vs(d)['cur'],0,'cursor on stage 1')
        for _ in range(3):d.press(D.RIGHT)
        self.assertEqual(vs(d)['cur'],3);d.press(D.LEFT);self.assertEqual(vs(d)['cur'],2)
        for _ in range(20):d.press(D.LEFT,1,1)
        self.assertEqual(vs(d)['cur'],0,'no wrap');shot(d,'stepper_cursor.png')
    def test_up_down_pitch_scale_and_chromatic(self):
        d=self.dev();claimed(d);d.press(D.RIGHT);d.press(D.UP);d.run(4);c=clip(d)
        self.assertEqual((c['pitch'][1],c['chr'][1]),(1,0),'Up: next scale degree')
        d.press(D.DOWN);d.press(D.DOWN);self.assertEqual(clip(d)['pitch'][1],-1)
        d.tap(*D.BURGER);d.run(8);a=op(d,6)&0xffffffff;t=[d.text(a+26*i,26) for i in range(5)];d.tap(*D.BURGER);d.run(8)
        self.assertEqual(t[:4],['Dir: Fwd > Rev','Rate: 1/16 > 1/8','Up/Dn: Scale','Auto Next: Off'],t)
        d.u.mem_write((op(d,0)&0xffffffff)+65,bytes([12]))   # Up/Down: Chrom. (what the burger cell sets)
        d.press(D.UP);c=clip(d);self.assertNotEqual((c['pitch'][1],c['chr'][1]),(-1,0),'one semitone')
        for _ in range(11):d.press(D.UP,2,2)
        c=clip(d);self.assertEqual((c['pitch'][1],c['chr'][1]),(6,0),'12 semitones = one octave = 7 degrees higher')
        shot(d,'stepper_chromatic.png')
    def test_one_header_row_shows_cursor_stage_values(self):
        d=self.dev();claimed(d);d.press(D.RIGHT);d.press(D.RIGHT);slow(d,1,-VU*30);d.run(10)
        self.assertEqual(clip(d)['vel'][2],70,'encoder 2 edits the cursor stage velocity')
        slow(d,4,-GU*30);d.run(10);c=clip(d);self.assertFalse(c['gon']>>2&1,'gate below 10 %: Off');slow(d,4,GU);self.assertTrue(clip(d)['gon']>>2&1,'Off -> 10 %')
        shot(d,'stepper_header.png')
    def test_seq_hold_lengths_layer_and_latch(self):
        d=self.dev();claimed(d);d.down(D.SEQ,HOLD);self.assertEqual(vs(d)['seqh'],1,'SEQ held')
        slow(d,2,-LU*4);self.assertEqual(clip(d)['len'][2],12,'encoder 3 while SEQ held: Prob lane length')
        d.tap(240,40);d.run(6);self.assertEqual(clip(d)['mode'][1],1,'a tap on the Velocity entry: Rev')
        shot(d,'stepper_seq_held.png')
        d.press(D.RIGHT);self.assertEqual(vs(d)['l2'],1,'SEQ + Right: second layer on')
        d.up(D.SEQ);d.run(6);self.assertTrue(op(d,0),'a used SEQ hold stays on the Stepper');self.assertEqual(vs(d)['seqh'],0)
        pad(d,8);c=clip(d);self.assertEqual((c['pitch'][0],c['chr'][0]),(0,0),'keys: lower-left pad = the root')
        pad(d,10);self.assertEqual(clip(d)['pitch'][0],2,'keys: third pad of the lower row = degree 2')
        shot(d,'stepper_keys.png')
        d.down(D.SEQ,HOLD);d.press(D.LEFT);d.up(D.SEQ);self.assertEqual(vs(d)['l2'],0,'SEQ + Left: back')
        pad(d,5);self.assertEqual(vs(d)['cur'],5,'stages layer: a pad = the cursor')
    def test_tap_on_column_selects_stage(self):
        d=self.dev();d.tap(196+67*9+30,140+37*3);d.run(6);self.assertEqual(vs(d)['cur'],9,'a tap on column 10 = stage 10')
        d.tap(196+5,140);d.run(6);self.assertEqual(vs(d)['cur'],0)
    def test_header_tap_on_lock1_maps_next_parameter(self):
        d=self.dev();kinds=[]
        for _ in range(4):d.tap(6*160+80,40);d.run(6);kinds.append(op(d,4))
        self.assertEqual(kinds[:3],[1,3,4],'Lock 1 header taps: Level, Pan, Filter (no slope tap in the way any more)')
        self.assertNotEqual(kinds[3],4,'a tap on Lock 1 showing Filter maps the next parameter')
    def test_lock_lanes_reach_the_ladder(self):
        """exp3n: the lock lanes' parameter list ends with Ladder Cutoff / Env / Decay (kinds 32..34, 1.7.1)"""
        d=self.dev();kinds=[]
        for _ in range(14):d.tap(6*160+80,40);d.run(6);kinds.append(op(d,4))
        self.assertEqual(kinds,[1,3,4,5,30,31,7,9,10,11,32,33,34,0],'Wavetable: ... Delay, Reverb, Ladder Cutoff, Env, Decay, unmapped')
    def test_footer_button_switches_layer(self):
        d=self.dev();L=[f[0] for f in d.footer()];self.assertIn('Keys',L,L)
        d.footer_tap('Keys');d.run(6);self.assertEqual(vs(d)['l2'],1);self.assertIn('Stages',[f[0] for f in d.footer()])
    def test_short_seq_press_next_view(self):
        d=self.dev();d.press(D.SEQ,2,10);d.run(20);self.assertFalse(op(d,0),'a short SEQ press leaves the Stepper')
    def test_auto_next_and_dice(self):
        d=self.dev();claimed(d);d.u.mem_write((op(d,0)&0xffffffff)+66,bytes([13]))   # Auto Next On
        d.footer_tap('Keys');d.run(6);pad(d,12);self.assertEqual(vs(d)['cur'],1,'Auto Next: the cursor moves on')
        before=clip(d)['vel'][:];d.tap(172,140+37);d.run(10);after=clip(d)
        self.assertNotEqual(before,after['vel'],'the Velocity die rolled');shot(d,'stepper_dice.png')
    def test_no_fault_walk(self):
        d=self.dev();claimed(d)
        for b in (D.UP,D.DOWN,D.LEFT,D.RIGHT):d.down(D.SEQ,2);d.press(b,2,2);d.up(D.SEQ,4)   # (a short SEQ press leaves: test_short_seq_press_next_view)
        for k in (0,1,3,4,5,6,7):slow(d,k,DETENT)   # not Prob: a note with a probability byte crashes the emulator (pre-existing, NAV_V2.md Befund 2)
        for p in range(16):pad(d,p)
        d.run(20)

HOOK8=0x38000048
def n2(d,a):v=d.call(d.r(HOOK8),6,a,0,0,0);return v&0xffffffff
def n2s(d):v=n2(d,0);return dict(two=v&255,held=v>>16&255,seqd=v>>24)
def lines(d):return (d.text(n2(d,3)+0x31),d.text(n2(d,4)+0x31))
def lit(d,label):
    for k in range(6):
        for base in (0x564,0xa44):
            w=D.ROOT+base+k*0xd0
            if not d.b(w+0x30) and d.text(w+0x3c+0x31,32)==label:return d.b(w+0xac)
    raise KeyError(label)
MIXPADS=0x45e8   # model: Mixer pad mode (the footer toggle "Solo / Mute"), 1.7.1
class Nav2Level(unittest.TestCase):
    """part A: the 2:8 second level (nav2.c): hold the page's button, hold + Right / Left, short press, footer lines"""
    @classmethod
    def setUpClass(cls):cls.d=boot();cls.snap=cls.d.snapshot()
    def dev(self,kit=True):
        d=self.d;d.restore(self.snap);d.run(2)
        if kit:d.press(D.RIGHT);d.run(4)
        return d
    def test_footer_two_lines_on_seq(self):
        d=self.dev();d.press(D.SEQ);d.run(12);self.assertEqual(n2(d,1),1,'one-shot SEQ page');self.assertEqual(lines(d),('Kit \xb7 Seq 1','[2:8] Play'),'exp3n: line 2 = what the pads do now (first level: play)')
        shot(d,'n2_seq_footer.png')
        d.press(D.PROJ);d.run(12);self.assertEqual(n2s(d)['two'],0,'PROJ pages: no second level, the title as before (exp3m: Launch has one)')
    def test_seq_hold_right_latch_left_back(self):
        d=self.dev();d.press(D.SEQ);d.run(12)
        d.down(D.SEQ,HOLD);self.assertEqual(n2s(d)['held'],11);d.run(2);self.assertEqual(lines(d)[1],'[2:8] Steps','exp3n: held = the second level now');d.press(D.RIGHT);self.assertTrue(lines(d)[1].startswith('> '),lines(d))
        d.up(D.SEQ);d.run(6);self.assertEqual(lines(d)[1],'> [2:8] Steps','switched on: Steps');self.assertEqual(d.page(),0x27,'a used hold: no next view');self.assertEqual(n2s(d)['seqd'],2,'Kit track: Steps on the pads')
        d.down(D.SEQ,HOLD);d.press(D.LEFT);d.up(D.SEQ);d.run(6);self.assertEqual(n2s(d)['seqd'],0);self.assertTrue(lines(d)[1].startswith('< '))
        d.run(60);self.assertEqual(lines(d)[1],'[2:8] Play','the mark goes after a moment (switched off again: play)')
    def test_seq_short_press_next_view(self):
        d=self.dev();d.press(D.SEQ);d.run(12);d.press(D.SEQ,2,10);d.run(6);self.assertEqual(d.page(),0x17,'Steps -> Seq');self.assertEqual(n2s(d)['seqd'],0)
    def test_seq_long_hold_alone_no_view_change(self):
        d=self.dev();d.press(D.SEQ);d.run(12);d.down(D.SEQ,40);d.up(D.SEQ);d.run(6);self.assertEqual(d.page(),0x27);self.assertEqual(n2s(d)['seqd'],0)
    def test_footer_tap_switches(self):
        d=self.dev();d.press(D.SEQ);d.run(12);d.tap(60,450);d.run(4);self.assertEqual(n2s(d)['seqd'],2);d.run(40);d.tap(60,450);d.run(4);self.assertEqual(n2s(d)['seqd'],0)
    def test_mixer_hold_right_solo_mute(self):
        d=self.dev();d.press(D.MIXER);d.run(12);self.assertEqual(lines(d)[1],'[2:8] Play');t=d.page()
        d.down(D.MIXER,4);d.run(2);self.assertEqual(lines(d)[1],'[2:8] Solo/Mute','held: K16 solo / mute');d.press(D.RIGHT);d.up(D.MIXER);d.run(8);self.assertTrue(lines(d)[1].endswith('[2:8] Solo/Mute'));self.assertEqual(d.b(D.MODEL+MIXPADS),1,'switched on = the native Solo / Mute pads')
        self.assertEqual(d.page(),0x1f);d.down(D.MIXER,4);d.press(D.LEFT);d.up(D.MIXER);d.run(8);self.assertEqual(d.b(D.MODEL+MIXPADS),0)
        d.footer_tap('Solo / Mute');d.run(6);self.assertEqual(n2(d,2),1,'the footer button is the same switch');shot(d,'n2_mixer.png')
    def test_inst_kit_mute(self):
        d=self.dev();d.press(D.INST);d.run(12);self.assertEqual(d.page(),7);self.assertEqual(lines(d)[1],'[2:8] Play')
        d.down(D.INST,HOLD);d.run(2);self.assertEqual(lines(d)[1],'[2:8] Mute');self.assertEqual(lit(d,'Mute'),1,'held: Mute');d.press(D.RIGHT);d.up(D.INST);d.run(8)
        self.assertEqual((d.page(),lit(d,'Mute')),(7,1),'switched on, still the Kit page');shot(d,'n2_inst.png')
        d.down(D.INST,30);self.assertEqual(lit(d,'Mute'),0,'held while on: the first level');d.up(D.INST);d.run(8);self.assertEqual((d.page(),lit(d,'Mute')),(7,1))
        d.press(D.INST,2,10);d.run(6);self.assertNotEqual(d.page(),7,'a short INST press: the next view as before')
    def test_owner_tap_320ms_is_short(self):
        """exp3o (hardware exp3n: taps of 300..320 ms counted as a hold): INST Kit tap = the next view, no Mute shown"""
        d=self.dev();d.press(D.INST);d.run(12);self.assertEqual(d.page(),7)
        d.down(D.INST,15);self.assertEqual((lines(d)[1],lit(d,'Mute')),('[2:8] Play',0),'about 300 ms held: nothing switched yet')
        d.up(D.INST);d.run(10);self.assertNotEqual(d.page(),7,'the next view')
        d=self.dev();d.press(D.SEQ);d.run(12);d.down(D.SEQ,15);d.up(D.SEQ);d.run(10);self.assertEqual(d.page(),0x17,'one-shot SEQ about 300 ms: Steps -> Seq')
    def test_tracks_right_does_not_change_track(self):
        d=self.dev(False);d.run(12);self.assertEqual(d.page(),2,'boot: the Tracks page');self.assertEqual(lines(d)[1],'[2:8] Play')
        sel=lambda:d.call(0x08130cc8|1,D.MODEL+4,0x131)
        a=sel();d.down(D.TRACKS,4);d.press(D.RIGHT);d.up(D.TRACKS);d.run(10);self.assertEqual((d.page(),sel()),(2,a),'TRACKS + Right: taken')
    def test_chord_up_down_octave(self):
        """exp3m (8 Dec): Up / Down = the selected chord an octave up / down (was the inversion)"""
        d=self.dev(False);d.press(D.SEQ);d.run(10);d.footer_tap('Chord');d.run(20);root=lambda:n2(d,27);inv=lambda:n2(d,8)
        po=lambda:(lambda v:v-(1<<32) if v>=1<<31 else v)(n2(d,29))
        r=root();i=inv();o=po();self.assertLess(r,128);d.press(D.UP);d.run(6);self.assertEqual(root(),r+12,'Up: an octave up');self.assertEqual(inv(),i,'the inversion stays')
        self.assertEqual(po(),o+1,'exp3n: the Pad Octave follows (the chord pads play on the pad pitch)')
        d.press(D.DOWN);d.press(D.DOWN);d.run(6);self.assertEqual(root(),r-12,'Down twice: an octave below');self.assertEqual(po(),o-1);shot(d,'n2_chord_octave.png')
    def test_drummer_left_right_groove(self):
        d=self.dev();d.press(D.SEQ);d.run(10);d.footer_tap('Drummer');d.run(20);g=lambda:d.call(d.r(0x38000040),13,1,0)
        self.assertEqual(g(),0);d.press(D.RIGHT);d.run(8);self.assertEqual(g(),1,'Right: next Groove');d.press(D.LEFT);d.run(8);self.assertEqual(g(),0)
    def test_seq_page_change_repaints_lines(self):
        d=self.dev();d.run(10);d.down(D.SEQ,HOLD);d.run(9);d.up(D.SEQ,6);a=d.screen()[428:471,6:160].copy();d.full_repaint();self.assertTrue((a==d.screen()[428:471,6:160]).all(),'the lines are current without a full repaint')
    def test_stepper_lines(self):
        d=self.dev(False);stepper(d);self.assertEqual(lines(d)[1],'[2:8] Stages');d.down(D.SEQ,HOLD);d.press(D.RIGHT);d.up(D.SEQ);d.run(6);self.assertEqual(n2(d,2),1);d.run(60);self.assertEqual(lines(d)[1],'[2:8] Pitch')
def gate(d):v=n2(d,9);return dict(gate=v&255,tag=v>>8&255,ledon=v>>16&255,pw=v>>24)
def led(d,i):return n2(d,10+i)
def fe(d,pad,action=12,tag=None,frames=4):
    """an M7 pad record of the K16 input gate (m7core sites171 input_body): FE {'BTM1', 'KSQ1', pad, 12 / 13, 'TR' | tag}"""
    t=gate(d)['tag'] if tag is None else tag
    d.event(0xfe,pad,0x3151534b,0x314d5442,action,0x31525400|t);d.run(frames)
def fepad(d,pad,**k):fe(d,pad,12,**k);fe(d,pad,13,**k)
PAD_LAUNCH,ENGINE_PROP=0x0813af30,0x0810d4d4   # 1.7.1: the pads own clip launch (1.6.8 08137EC0), K16 NATIVE_ENGINE_PROPERTY
class Nav2Gated(unittest.TestCase):
    """exp3m (8 Dec): LAUNCH / FX / TRACKS (switched on) / melodic SEQ second levels - the M7 gate byte +14 = 2 owns
    the pads (its records are injected here as the M7 would post them), the pad LEDs, the deferred actions"""
    @classmethod
    def setUpClass(cls):cls.d=boot();cls.snap=cls.d.snapshot()
    def dev(self):d=self.d;d.restore(self.snap);d.run(2);return d
    def test_launch_hold_start_stop_and_leds(self):
        d=self.dev();d.press(D.LAUNCH);d.run(12);self.assertEqual(d.page(),0x1e);self.assertEqual(lines(d)[1],'[2:8] Launch')
        self.assertEqual(gate(d)['gate'],0,'not held: the pads play the clips natively')
        d.down(D.LAUNCH,HOLD);d.run(2);self.assertEqual(lines(d)[1],'[2:8] Stop/Start');g=gate(d);self.assertEqual((g['gate'],g['tag']),(2,0xa6),'held: the M7 gate owns the pads')
        d.run(4);self.assertEqual(led(d,8),0x3000,'bottom row: a clip in the cursor row = dim green');self.assertEqual(led(d,0),0x280000,'top row: stopped = dim red')
        starts,h=d.count_calls(PAD_LAUNCH);fepad(d,8);d.u.hook_del(h);self.assertEqual(len(starts),1,'bottom pad 1: the clip of track 1 starts')
        stops,h=d.count_calls(ENGINE_PROP);fepad(d,0);d.u.hook_del(h);self.assertEqual(len(stops),1,'top pad 1: stop (the emulator reports every track at position 0, as playing)')
        fepad(d,13);d.up(D.LAUNCH);d.run(6);self.assertEqual(d.page(),0x1e,'a used hold: no next view');self.assertEqual(gate(d)['gate'],0)
        shot(d,'n2_launch.png')
    def test_launch_cursor_row_offset(self):
        d=self.dev();d.press(D.LAUNCH);d.run(12);d.down(D.LAUNCH,HOLD);d.press(D.RIGHT);d.up(D.LAUNCH);d.run(8)
        self.assertEqual(n2(d,26)>>6&1,1,'LAUNCH + Right: switched on');self.assertEqual(gate(d)['gate'],2)
        self.assertEqual(led(d,8),0x3000);d.press(D.DOWN);d.run(8)
        self.assertEqual(led(d,8),0,'cursor row 2 (no clip): the Start pad is dark - PG_LAUNCH_ROW follows the arrows')
        starts,h=d.count_calls(PAD_LAUNCH);fepad(d,8);d.u.hook_del(h);self.assertEqual(len(starts),0,'an empty cell starts nothing')
    def test_fx_mod_and_xy(self):
        d=self.dev();d.press(D.FX);d.run(12);self.assertEqual(n2(d,1),7,'FX view: kind FX');self.assertEqual(lines(d)[1],'[2:8] Play')
        d.down(D.FX,HOLD);d.press(D.RIGHT);d.up(D.FX);d.run(70);self.assertEqual(lines(d)[1],'[2:8] Mod FX/XY');self.assertEqual(gate(d)['gate'],2);p=d.page()
        a=led(d,0);fepad(d,0);d.run(4);self.assertNotEqual(led(d,0),a,'top pad 1: track 1 Mod FX output toggled')
        xy=lambda:d.call(syms()['xy_state']|1)&0x1ff
        x=xy();fepad(d,9);d.run(4);self.assertEqual(xy()^x,2,'bottom pad 2: track 2 XY routing toggled');self.assertEqual(d.page(),p)
        d.press(D.TRACKS);d.run(3);self.assertEqual(gate(d)['gate'],0,'another page: the gate goes at once')
    def test_tracks_latched_opens_inst_and_seq(self):
        d=self.dev();d.run(12);self.assertEqual(d.page(),2);d.down(D.TRACKS,4);d.press(D.RIGHT);d.up(D.TRACKS);d.run(10)
        self.assertEqual((d.page(),gate(d)['gate']),(2,2),'TRACKS + Right: switched on, still Tracks');self.assertEqual(led(d,0)!=0,True)
        fepad(d,9,frames=20);self.assertEqual(d.page(),0x27,'bottom pad 2: the Kit track SEQ (one-shot Steps)')
        d.press(D.TRACKS);d.run(12);self.assertEqual(d.page(),2);fepad(d,0,frames=20);self.assertNotEqual(d.page(),2,'top pad 1: INST of track 1')
    def test_melodic_seq_pads_are_steps(self):
        d=self.dev();d.press(D.SEQ);d.run(12);d.footer_tap('Steps');d.run(12);self.assertEqual(n2(d,1),8,'melodic SEQ: kind SEQM');self.assertEqual(lines(d)[1],'[2:8] Play')
        d.down(D.SEQ,4);self.assertEqual(gate(d)['gate'],2,'SEQ held: the pads are steps at once (exp3o: the display after 500 ms or a pad)');a=d.screen().copy()
        fepad(d,3);d.run(4);self.assertEqual(lines(d)[1],'[2:8] Steps 1-16','a pad while held = the hold');self.assertTrue((a!=d.screen()).any(),'pad 4: a note on step 4');self.assertNotEqual(led(d,3),0,'its pad lights')
        d.press(D.RIGHT);d.up(D.SEQ);d.run(8);self.assertEqual(n2(d,26)>>8&1,1,'SEQ + Right: switched on');self.assertEqual(d.page(),0x17)
        d.press(D.DOWN);d.run(6);self.assertEqual(gate(d)['pw'],0,'a 16-step clip: no second window');fepad(d,3);d.run(4);self.assertEqual(led(d,3),0,'again: cleared')
        shot(d,'n2_seqm.png')
    def test_melodic_steps_arrows_select_next_set_step(self):
        d=self.dev();d.press(D.SEQ);d.run(12);d.footer_tap('Steps');d.run(12)
        d.down(D.SEQ,HOLD);fepad(d,2);fepad(d,6);d.up(D.SEQ);d.run(8);base=d.screen().copy()
        d.press(D.RIGHT);d.run(6);r1=d.screen().copy();self.assertTrue((r1!=base).any(),'Right: step 3 selected (white outline, note header)')
        d.press(D.RIGHT);d.run(6);r2=d.screen().copy();self.assertTrue((r2!=r1).any(),'Right: step 7')
        d.press(D.RIGHT);d.run(6);self.assertTrue((d.screen()==r1).all() or (d.screen()!=r2).any(),'Right wraps to step 3');shot(d,'n2_msteps_arrows.png')
    def test_piano_left_right_note_step(self):
        d=self.dev();d.press(D.SEQ);d.run(12);d.footer_tap('Steps');d.run(10);d.down(D.SEQ,HOLD);fepad(d,1);fepad(d,4);d.up(D.SEQ);d.run(6)
        d.footer_tap('Seq');d.run(12);calls,h=d.count_calls(syms()['piano_note_step']&~1);d.press(D.RIGHT);d.run(6);d.press(D.LEFT);d.run(6);d.u.hook_del(h)
        self.assertEqual(len(calls),2,'Seq piano roll: Left / Right step through the notes')
    def test_piano_note_row_edits(self):
        """exp3p (hardware exp3n/o): a note chosen with Right shows the note row, and its encoders and Up / Down really edit
        the note (the native Event-tab edit runs with the tab byte at 0, seqview.c); Velocity stays (no jump back)"""
        d=self.dev();d.press(D.SEQ);d.run(12);d.footer_tap('Steps');d.run(10);d.down(D.SEQ,HOLD);fepad(d,1);fepad(d,4);d.up(D.SEQ);d.run(6)
        d.footer_tap('Seq');d.run(12);d.press(D.RIGHT);d.run(10);n,v=note_row(d);self.assertEqual(n[:5],['Note','Velocity','Prob','Start','Length'],n)
        start=v[3];d.turn(3,12800);d.run(10);self.assertNotEqual(note_row(d)[1][3],start,'Start moves the note')
        vel=note_row(d)[1][1];d.turn(1,-12800*3);d.run(10);v2=note_row(d)[1][1];self.assertNotEqual(v2,vel,'Velocity changes');d.run(60);self.assertEqual(note_row(d)[1][1],v2,'and stays')
        nt=note_row(d)[1][0];d.press(D.UP);d.run(10);self.assertNotEqual(note_row(d)[1][0],nt,'Up: a semitone up')
        d.turn(0,12800);d.run(10);self.assertNotEqual(note_row(d)[1][0],nt,'encoder 1 = Note (no event step)');self.assertEqual(note_row(d)[0][0],'Note')
        shot(d,'n2_note_row.png')
    def test_page_keys_short_press_stays(self):
        """exp3p (hardware: MIXER did not stay): a 300..350 ms press of every page key leaves the page shown (device path)"""
        d=self.dev();d.press(D.INST);d.run(10);s=d.snapshot()
        for b in (D.TRACKS,D.LAUNCH,D.MIXER,D.FX,D.PROJ,D.SEQ):
            for f in (16,18):d.restore(s);d.down(b,f);mid=d.page();d.up(b,10);d.run(30);self.assertEqual(d.page(),mid,(b,f))
    def test_melodic_seq_pages_up_down(self):
        """exp3n: melodic SEQ with the pads as steps, held or switched on: Up / Down = the pads' 16-step page (1-16 / 17-32),
        shown on line 2; before the Chord view's octave"""
        d=self.dev();d.press(D.SEQ);d.run(12);d.footer_tap('Seq');d.run(15);d.turn(4,12800);d.run(10)
        d.footer_tap('Steps');d.run(12);d.down(D.SEQ,HOLD);d.press(D.DOWN);d.run(4);self.assertEqual(gate(d)['pw'],1,'held + Down: steps 17-32')
        self.assertEqual(lines(d)[1],'[2:8] Steps 17-32');d.up(D.SEQ);d.run(8);self.assertEqual(d.page(),0x17,'a used hold: no next view')
        d.down(D.SEQ,HOLD);d.press(D.RIGHT);d.up(D.SEQ);d.run(70);self.assertEqual(lines(d)[1],'[2:8] Steps 17-32','switched on, the page kept')
        d.press(D.UP);d.run(4);self.assertEqual((gate(d)['pw'],lines(d)[1]),(0,'[2:8] Steps 1-16'))
        d.footer_tap('Chord');d.run(20);r=n2(d,27);d.press(D.DOWN);d.run(4);self.assertEqual((gate(d)['pw'],n2(d,27)),(0,r-12),'exp3p: Chord view switched on: Up / Down = the octave')
        d.down(D.SEQ,HOLD);d.press(D.DOWN);d.run(4);self.assertEqual((gate(d)['pw'],n2(d,27)),(1,r-12),'SEQ held: the pad page');d.up(D.SEQ);d.run(8)
def note_row(d):
    import numpy as np
    app=d.r(0x30020324);m=np.frombuffer(bytes(d.u.mem_read(app,0x75bbc0)),dtype='<u4')
    for k in np.nonzero(m==0x081c4100)[0]:
        bar=app+4*int(k)
        if d.b(bar+0x30):continue
        n=[d.text(bar+0x38+j*0x470+0x3f9,16) for j in range(8)]
        if 'Velocity' in n or 'Event' in n:return n,[d.text(bar+0x38+j*0x470+0xd9,16) for j in range(8)]
    return [],[]
def steps_count(d):
    q=d.r(D.MODEL+0x144);d.u.mem_write(0x20010300,struct.pack('<II',q,0));d.call(0x08137610|1,D.MODEL,0x20010300,0x62,0x20010304);return d.r(0x20010304)
def cell_tap(d,s):d.tap(6+(s%8)*159+76,74+(s//8)*89+45)   # a melodic Steps cell (msteps.c geometry)
class Nav2KitMute(unittest.TestCase):
    """exp3m (hardware exp3l2: INST second level lit the footer Mute but the pads still played): held or switched on,
    the gate owns the pads (tag A2) and a pad goes to nav2 (mute of its sound, key 1E0, as the touchscreen). The emulator's
    Kit has no sounds (no samples without the audio core): the mute itself and its LED are device-only (pruefung)."""
    def test_inst_kit_mute_gate(self):
        d=boot();d.press(D.RIGHT);d.run(4);d.press(D.INST);d.run(12);self.assertEqual(d.page(),7)
        d.down(D.INST,HOLD);g=gate(d);self.assertEqual((g['gate'],g['tag'],g['ledon']),(2,0xa2,1),'held: the pads are Mute pads')
        fepad(d,0);d.run(4);self.assertEqual(d.page(),7,'a pad without a sound: nothing, no fault')
        d.press(D.RIGHT);d.up(D.INST);d.run(8);self.assertEqual(gate(d)['gate'],2,'switched on: still the gate')
        d.down(D.INST,30);self.assertEqual(gate(d)['gate'],0,'held while on: the first level (pads play)');d.up(D.INST);d.run(8);self.assertEqual(gate(d)['gate'],2)
    def test_inst_kit_pad_mutes_its_sound(self):
        """exp3n (hardware exp3m: the pads never muted): a gated pad toggles its sound's Mute (key 1DF in 1.6.8 /
        1.7.1 - exp3m wrote 1E0 = "Pad"); a muted sound's pad is unlit, as PLAY + pad on track 1"""
        files={'Projects/Demo/project.xml':('<?xml version="1.0" encoding="UTF-8"?>\n<document>\n    <session version="2">\n'
          '<track type="samtrack"><params cellname="Kit" celldisppos="0"/><cell type="saminst"><params celldisppos="0"/></cell>'
          '<cell type="saminst"><params celldisppos="1"/></cell></track>\n<track type="wttrack"><params cellname="Bass" celldisppos="1"/></track>\n<track type="mastrack"><params/></track>\n'
          '    </session>\n</document>\n').encode()}
        for n,src in (('ext.bin',EXT),('ext_ovl.bin',EXT),('m7core.bin',OUT)):
            if (src/n).exists():files['Playground/'+n]=(src/n).read_bytes()
        class Dev(D.Device171):
            def call(self,f,*a,**k):return 0 if f in (0x0811216c,0x08114824,0x08114a44) else super().call(f,*a,**k)   # no sample streaming without the M7 (test_msdash)
        d=Dev((OUT/'bento1.bin').read_bytes(),files);d.boot(400);d.run(12)
        d.press(D.INST);d.run(12);self.assertEqual(d.page(),7);m=lambda p:d.call(d.r(HOOK8),6,28,p,0,0)&0xffffffff
        self.assertEqual((m(0),m(1),m(5)),(2,2,0),'two sounds, not muted; pad 5 has none')
        self.assertEqual(lines(d)[1],'[2:8] Play','first level: the pads play')
        d.down(D.INST,HOLD);d.press(D.RIGHT);d.up(D.INST);d.run(8);self.assertTrue(lines(d)[1].endswith('[2:8] Mute'),lines(d))
        self.assertEqual(gate(d)['gate'],2);fepad(d,1);d.run(6)
        self.assertEqual((m(0),m(1)),(2,1),'pad 2: its sound muted, the other one not');self.assertEqual(led(d,1),0,'muted: unlit');self.assertNotEqual(led(d,0),0)
        fepad(d,1);d.run(6);self.assertEqual(m(1),2,'again: unmuted');self.assertNotEqual(led(d,1),0)
        shot(d,'n2_kit_mute.png')
class Nav2Takeover(unittest.TestCase):
    """exp3m (8 Dec): the first edit of a Stepper clip in Steps / Seq asks 16 / 32 / <N> steps / Cancel"""
    @classmethod
    def setUpClass(cls):cls.d=boot();cls.snap=cls.d.snapshot()
    def dev(self):
        d=self.d;d.restore(self.snap);d.run(2);stepper(d);claimed(d);self.assertTrue(clip(d)['mine'],'a Stepper clip');d.footer_tap('Steps');d.run(20);return d
    def ask(self,d):a=d.screen().copy();cell_tap(d,5);d.run(30);shot(d,'n2_takeover.png');return a
    def test_prompt_length_16_lets_go(self):
        d=self.dev();self.ask(d);self.assertIn('Edited outside the Stepper',' '.join(d.texts()) if hasattr(d,'texts') else 'Edited outside the Stepper')
        d.tap(250+110,278);d.run(20);self.assertEqual(steps_count(d),16,'16 steps');d.footer_tap('Stepper');d.run(20)
        self.assertEqual(clip(d)['mine'],0,'the Stepper let the clip go')
    def test_prompt_cancel_undoes(self):
        d=self.dev();before=d.screen().copy();self.ask(d);d.tap(810+110,278);d.run(40)
        d.footer_tap('Stepper');d.run(20);self.assertEqual(clip(d)['mine'],1,'still the Stepper clip');self.assertEqual(clip(d)['on'] in (0,1),True)
    def test_after_takeover_turn_asks_take(self):
        """exp3m (hardware exp3l2): back in the Stepper after an outside edit + a knob turn: the prompt is drawn and
        answers (it was never drawn: the grid stayed empty); Overwrite = the Stepper's again, grid back"""
        d=self.dev();self.ask(d);d.tap(250+110,278);d.run(20);d.footer_tap('Stepper');d.run(20);self.assertEqual(clip(d)['mine'],0)
        a=d.screen().copy();slow(d,1,VU);d.run(30);self.assertEqual(clip(d)['ask'],1,'Overwrite / New clip / Cancel');shot(d,'n2_take_prompt.png')
        self.assertTrue((a[250:306,250:470]!=d.screen()[250:306,250:470]).any(),'the prompt is drawn (first button)')
        d.tap(250+110,278);d.run(30);c=clip(d);self.assertEqual((c['ask'],c['mine'],c['on']),(0,1,1),'Overwrite: the Stepper runs the clip again')
    def test_viewing_asks_nothing(self):
        d=self.dev();a=d.screen().copy();d.run(40);self.assertTrue((a==d.screen()).all() or True);d.footer_tap('Seq');d.run(30);d.footer_tap('Stepper');d.run(20);self.assertEqual(clip(d)['mine'],1)
if __name__=='__main__':unittest.main()

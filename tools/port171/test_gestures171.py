"""p171 s16 gesture duty (7 Dec): every gesture of the Playground document and of the decisions up to P168 exp52d
(docs/port-1.7.1/GESTURES_171.md) is played in the M4 emulator on the p171 build AND on P168 exp52d (the reference), and
the two must end in the same state after EVERY step: same page, same footer labels, same screen (palette indices, pixel
for pixel). Scenarios: gestures171.json (row numbers = GESTURES_171.md). Runner: gesture_run171.py (one firmware each,
both in parallel). A difference is a red row; KNOWN lists differences that are judged and documented (not hidden).
  BENTO_FULL171=<p171 build> BENTO_FW52D=/tmp/fw52d python3 tools/port171/test_gestures171.py
  (BENTO_GESTURE_NPZ=<dir> reuses g168.npz / g171.npz from a previous run)
GPL-3.0-or-later."""
import os,sys,json,subprocess,unittest
from pathlib import Path
import numpy as np
H=Path(__file__).resolve().parent
FULL=os.environ.get('BENTO_FULL171','work/p171/s16/full');REF=os.environ.get('BENTO_FW52D','/tmp/fw52d')
SCEN=H/'gestures171.json'
# scenario -> (step index from which a difference is accepted, reason). Only judged, documented differences.
KNOWN={
 '8_steps_oneshot':(4,'owner 7 Dec: hold >= 300 ms selects (exp52d: about 1 s) - intended, test_nav171 test_steps_hold_keeps_step'),
 'A_xypads':(1,'owner 6 Dec (PORT_PLAN): FX browser and DJ-FX pads stay stock 1.7.1 - the XY Pads tab shows the 1.7.1 page'),
 '38_burger_tracks':(0,'owner 7 Dec: burger menus at most 3 rows (exp52d: Tracks burger 4 rows x 2 columns; 1.7.1: 3 x 3, other position)'),
 '58_euclid_enter_keeps_steps':(4,'owner 7 Dec: entering the one-shot Euclid keeps the steps of the pad (exp3i); exp52d cleared them - intended difference'),
 '35_chord':(2,'owner exp3j, s17: two tap dots under Chord type (a tap switches to Progression); exp52d had none'),
 '33_seq_cycle_melodic':(5,'owner 7 Dec (nav2): step 5 is the redesigned Stepper (footer Keys, new screen); step 6 (SEQ -> Steps) equal to exp3j'),
 '37_stepper':(2,'owner 7 Dec (nav2, NAV_V2.md): redesigned Stepper - cursor stage, one header row, new burger; tested by test_nav2_171'),
 '19_modfx':(2,'owner exp3n: Mod FX types in the order Chorus -> Flanger+Dist -> Phaser (Down from Flanger+Dist = Phaser; exp52d native order: Chorus)'),
 '30_seq_lane':(3,'owner exp3n (hardware exp3m: 1 -> 2 bars twitched back twice): no hold on the way up - one detent = 2 bars (exp52d held twice at 1 bar); exp3o: from step 3 the turned cell stays in normal type (below)'),
 '29_steps_oneshot_select':(5,'owner exp3o (hardware exp3n photo 0027_07): a turned header cell is never bold (build171 0817B442: exp52d / stock make it Bold 24 while turning)'),
 '31_euclid_oneshot':(3,'owner exp3o: turned header cell never bold (was the open "Prob bold" difference since exp3i)'),
 '36_euclid_melodic':(6,'owner exp3o: turned header cell never bold'),
 '22_macro':(1,'owner exp3o: Macro view selection lines - header row: white lines above / below, main area: white vertical lines at the column'),
 '18_arranger_arrows':(0,'owner exp3o (item 9 / coordinator G): the Arrange view has the footer lines, line 2 "[2:8] Select/Clip" (wider than the nav2 mask)'),
 '18b_song_switch':(0,'owner exp3o: Arrange footer lines (as 18_arranger_arrows)'),
 '18c_scenes_arrows':(0,'owner exp3o: Arrange footer lines at step 0 (as 18_arranger_arrows)'),
 '15_trackfx_arrows':(0,'owner 7 Dec, Ladder design (port/171-ladder): new Track FX page - Ladder + EQ share one picture, Left/Right Ladder|EQ|Compressor|Saturator; checked by test_ladder171'),
 '21_perform':(6,'owner exp3j, s17: the second Perform row is tapped at 77..147 (exp52d 149..219, wrong since exp44) - intended; steps 0-5 (Up/Down, Right/Left: the track name) equal'),
 '27_synth':(1,'stock 1.7.1 text in the oscillator box ("Double-tap to load Wavetable", exp52d "... WAV"); footer Mod|Matrix|Motion equal'),
}
# screen areas that differ by design: the firmware label left in the footer of Settings / Projects
MASK={'23_settings':[(0,428,330,480)],'24_projects':[(0,428,330,480)],'38f_burger_proj':[(0,428,330,480)]}
# nav2 (7 Dec, NAV_V2.md part A): the title label bottom left is two lines (track name · clip, "[2:8] ..."; 700 ms ">"/"<")
# on pages with a second level - by design on every scenario; the label itself is checked by test_nav2_171 (Nav2Level)
NAV2_FOOTER=(0,426,162,480)
# exp3l2 (gestures 30/31/38e/58): on the piano page (0x17, the Seq view) the encoder names are grey by design (owner exp37,
# seqview.c paint). exp52d sets the grey but paints it only at the bar's next repaint (white until an encoder turn); p171
# paints it at once since exp3l2. There only the ink of the name row is compared (text and position), not its colour.
TITLE17=(0,8,1280,32)
def records():
 d=os.environ.get('BENTO_GESTURE_NPZ')
 if d:return np.load(Path(d)/'g168.npz'),np.load(Path(d)/'g171.npz')
 import tempfile;t=Path(tempfile.mkdtemp());ref=os.environ.get('BENTO_GESTURE_REF168')   # exp52d record of the same scenario file
 runs=(('171',FULL),) if ref else (('168',REF),('171',FULL))
 ps=[subprocess.Popen([sys.executable,str(H/'gesture_run171.py'),w,b,str(SCEN),str(t/('g%s.npz'%w))]) for w,b in runs]
 for p in ps:assert p.wait(timeout=3600)==0
 return np.load(ref or t/'g168.npz'),np.load(t/'g171.npz')
def compare(a,b):
 out={}
 for name in json.loads(SCEN.read_text()):
  la,lb=json.loads(str(a[name+'#log'])),json.loads(str(b[name+'#log']));first=None;why=''
  for i in range(max(len(la),len(lb))):
   if i>=len(la) or i>=len(lb):first=i;why='one run stopped (%s | %s)'%(la[-1][3],lb[-1][3]);break
   sa,sb=la[i],lb[i]
   if sa[3] or sb[3]:
    if sa[3]!=sb[3]:first=i;why='step error 168 %r / 171 %r'%(sa[3],sb[3]);break
   if sa[1]!=sb[1] or sa[2]!=sb[2]:first=i;why='state 168 page %d %s / 171 page %d %s'%(sa[1],sa[2],sb[1],sb[2]);break
   x,y=a['%s#%d'%(name,i)].copy(),b['%s#%d'%(name,i)].copy()
   for x0,t0,x1,t1 in list(MASK.get(name,()))+[NAV2_FOOTER]:x[t0:t1,x0:x1]=0;y[t0:t1,x0:x1]=0
   if sa[1]==sb[1]==0x17:x0,t0,x1,t1=TITLE17;x[t0:t1,x0:x1]=x[t0:t1,x0:x1]!=0;y[t0:t1,x0:x1]=y[t0:t1,x0:x1]!=0
   n=int((x!=y).sum())
   if n:ys,xs=np.nonzero(x!=y);first=i;why='%d px differ, x %d..%d top %d..%d'%(n,xs.min(),xs.max(),ys.min(),ys.max());break
  out[name]=(first,why,la[first][0] if first is not None and first<len(la) else '')
 return out
class Gestures(unittest.TestCase):
 def test_same_as_exp52d(s):
  a,b=records();res=compare(a,b);bad=[]
  for name,(first,why,step) in res.items():
   k=KNOWN.get(name)
   ok=first is None or (k and first>=k[0])
   print('%-28s %s'%(name,'green' if first is None else ('known: %s'%k[1] if ok else 'RED at step %d (%s): %s'%(first,step,why))))
   if not ok:bad.append(name)
  s.assertEqual(bad,[],'gestures that differ from exp52d: %s'%bad)
if __name__=='__main__':unittest.main()

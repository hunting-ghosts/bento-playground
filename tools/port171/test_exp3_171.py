"""p171 session 10 (package 6): focused emulator coverage of a full 1.7.1 Playground build WITH the SD-card files
(ext.bin, ext_ovl.bin, m7core.bin) and a project (Kit + Wavetable track): chord progression editor (resident since
exp3), Seq-page tabs, Euclid, Stepper, Steps, Track FX, Mixer, Perform/Macro, the drum-kit page, plus a no-fault walk.
Only M4 behaviour is checked (the emulator has no audio core).
  BENTO_FULL171=work/p171/s10/full python3 tools/port171/test_exp3_171.py
GPL-3.0-or-later."""
import os,sys,unittest,struct
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'eu4_work/integration/port'))
import device171 as D
OUT=Path(os.environ.get('BENTO_FULL171','work/p171/s10/full'))
APPVIEW=0x30037248      # 1.6.8 300366E8 (map168 ram-exact): app root; +2C = shown view
PIANO_BAR=0x55f0        # pianoview bar (views171: unchanged)
CELL=0x470              # 1.7.1 slot width (session 9)
def boot():
    files={'Projects/Demo/project.xml':D.project([('samtrack','Kit'),('wttrack','Bass')])}
    for n in ('ext.bin','ext_ovl.bin','m7core.bin'):
        if (OUT/n).exists():files['Playground/'+n]=(OUT/n).read_bytes()
    d=D.Device171((OUT/'bento1.bin').read_bytes(),files);d.boot(400);return d
def labels(d):return [f[0] for f in d.footer()]
def names(d):
    v=d.r(APPVIEW+0x2c);bar=v+PIANO_BAR
    return [d.text(bar+0x38+k*CELL+0x3c8+0x31,20) for k in range(8)]
class Exp3(unittest.TestCase):
    def fresh(s):
        d=boot();return d
    def test_seq_tabs_include_chord_euclid_stepper(s):
        d=s.fresh();d.press(D.RIGHT);d.run(6);d.press(D.SEQ);d.run(12)
        L=labels(d);s.assertIn('Chord',L,L);s.assertIn('Euclid',L,L);s.assertIn('Seq',L,L);s.assertIn('Steps',L,L)
    def test_chord_view_has_the_chord_editor_row(s):
        """resident chord progression editor (exp3): Seq, then Chord -> the chord encoder row (as exp52d test_drummer
        test_chord_view_keeps_its_encoders)."""
        d=s.fresh();d.press(D.RIGHT);d.run(6);d.press(D.SEQ);d.run(12);d.footer_tap('Seq');d.run(20);d.footer_tap('Chord');d.run(20)
        n=names(d);s.assertEqual(n[0],'Chord type',n);s.assertIn('Voicing',n);s.assertEqual(n[7],'Bars',n)
        d.footer_tap('Seq');d.run(20);d.footer_tap('Chord');d.run(20)
        s.assertEqual(names(d)[0],'Chord type','again after Seq')
        for k in range(8):d.turn(k,1);d.run(2)        # every chord encoder once: no fault
        d.run(10)
    def test_euclid_and_stepper_open(s):
        d=s.fresh();d.press(D.SEQ);d.run(12)
        for t in ('Euclid','Stepper','Steps','Seq'):
            if t in labels(d):d.footer_tap(t);d.run(20)
        d.run(10)
    def test_track_fx_mixer_perform_macro(s):
        d=s.fresh();d.press(D.TRACKS);d.run(10);L=labels(d);s.assertIn('Track FX',L,L)
        d.footer_tap('Track FX');d.run(20)
        for k in range(8):d.turn(k,1);d.run(2)
        d.press(D.MIXER);d.run(10);d.press(D.PROJ);d.run(10);L=labels(d);s.assertIn('Macro',L,L)
        d.footer_tap('Macro');d.run(20);d.press(D.FX);d.run(10)
    def test_kit_page_and_pads(s):
        d=s.fresh();d.press(D.INST);d.run(12)
        for k in range(8):d.turn(k,1);d.run(2)
        d.press(D.RIGHT);d.run(8);d.press(D.INST);d.run(12)
    def test_sweep_with_project_no_fault(s):
        d=s.fresh();r=D.sweep(d,buttons=range(16),repeats=1,arrows=False)
        f=[x for x in r if x[1].startswith('FAULT')];s.assertFalse(f,f[:3])
    def test_sweep_on_the_wavetable_track_with_arrows(s):
        d=s.fresh();d.press(D.RIGHT);d.run(6);r=D.sweep(d,buttons=range(16),repeats=1,arrows=True)
        f=[x for x in r if x[1].startswith('FAULT')];s.assertFalse(f,f[:3])
if __name__=='__main__':unittest.main()

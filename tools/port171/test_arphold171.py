"""p171 arphold: the Perform page's Arp cell on a full 1.7.1 Playground build (M4 emulator, with the SD-card files).
  BENTO_FULL171=work/p171ah/s13/full python3 tools/port171/test_arphold171.py
Checks: the Arp cell (key A6, list control) offers Off / On / Latch / Hold in this order on the encoder (small native
steps, so the encoder speed never skips a value), its text reads "Hold" after "Latch", the arp mail the audio core
reads carries on = 3 for Hold and 0 again after turning back to Off; Hold is not a background latch: selecting the Kit
track publishes Off (the audio core then lets every Hold note go, test_m7core_arp171.py). Only M4 behaviour (the
emulator has no audio core). GPL-3.0-or-later."""
import os,sys,unittest
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'eu4_work/integration/port'))
import device171 as D
OUT=Path(os.environ.get('BENTO_FULL171','work/p171ah/s13/full'))
APPVIEW=0x30037248      # app root; +2C = shown view (test_exp3_171)
EC=0x24041fc0           # EuControl: +4 = EuBank; EuBank.reserved[3] (+0x1C) = arp block, mail.on at +8
STEP=2000               # native units per turn (12800 = one detent; small steps keep every list value reachable)
def boot():
    files={'Projects/Demo/project.xml':D.project([('samtrack','Kit'),('wttrack','Bass')])}
    for n in ('ext.bin','ext_ovl.bin','m7core.bin'):
        if (OUT/n).exists():files['Playground/'+n]=(OUT/n).read_bytes()
    d=D.Device171((OUT/'bento1.bin').read_bytes(),files);d.boot(400);return d
def arp_cell(d):
    v=d.r(APPVIEW+0x2c);m=bytes(d.u.mem_read(v,0x30000))
    return [v+o for o in range(0,len(m)-0x100,4) if m[o+0x9c]==0xa6 and m[o+0x9d]==0 and m[o+0x9e]==7]
def mail_on(d):
    b=d.r(EC+4);a=d.r(b+0x1c) if b else 0
    return d.r(a+8) if a else None
class ArpHold(unittest.TestCase):
    def test_hold_after_latch(s):
        d=boot();d.press(D.RIGHT);d.run(6);d.press(D.PROJ);d.run(20)
        s.assertEqual(d.page(),0x1a,'Perform');c=arp_cell(d);s.assertEqual(len(c),1,'one Arp cell');c=c[0]
        seen=[]
        def look():
            t=d.text(c+0xd9,12)
            if not seen or seen[-1][0]!=t:seen.append((t,d.r(c+0xa0),mail_on(d)))
        look()
        for _ in range(20):d.turn(0,STEP);d.run(40);look()
        s.assertEqual([x[0] for x in seen],['Off','On','Latch','Hold'],seen)
        s.assertEqual(seen[-1][1:],(3,3),'cell value 3, the audio core gets on = 3')
        for _ in range(4):d.turn(0,STEP);d.run(20)
        s.assertEqual(d.text(c+0xd9,12),'Hold','Hold is the last value')
        d.press(D.TRACKS);d.run(20);d.press(D.LEFT);d.run(30)
        s.assertEqual(mail_on(d),0,'Kit selected: Hold is no background latch, the arp goes Off (all its notes off)')
        d.press(D.RIGHT);d.run(30);s.assertEqual(mail_on(d),3,'back on the Bass track: its Hold setting again')
        d.press(D.PROJ);d.run(20);s.assertEqual(d.page(),0x1a);c=arp_cell(d)[0];s.assertEqual(d.text(c+0xd9,12),'Hold')
        for _ in range(30):d.turn(0,-STEP);d.run(20)
        s.assertEqual((d.text(c+0xd9,12),mail_on(d)),('Off',0))
if __name__=='__main__':unittest.main(verbosity=2)

"""Playground 1.1 Track FX Ladder - M4 emulator tests on a full 1.7.1 build WITH the SD-card files (ext.bin, ext_ovl.bin,
m7core.bin) and a project (Kit + Wavetable track). The emulator has no audio core: the sound is checked by
test_m7core_ladder171.py (Unicorn, M7 module) and tools/port171/ladder/test_ladder.py (native DSP).
  BENTO_FULL171=work/p171/ld/full python3 tools/port171/test_ladder171.py   [LADDER_SHOTS=dir]
Checks: the Track FX page opens on the Ladder (design 7 Dec: Ladder | EQ | Compressor | Saturator), Left/Right
walk the four sections without wrap, taps on the left / right half of the shared picture pick Ladder / EQ, a tap on an
EQ point picks EQ even on the left half, Compressor / Saturator taps as before, the encoders change the Ladder values
(M4 store 2404A500 and the M7 mail 2404A400), save -> project.xml bento_fx_v1_30..37 -> load brings them back, a project
without them loads the defaults. Screenshots (LADDER_SHOTS) for the comparison with the mockup. GPL-3.0-or-later."""
import os,sys,unittest,struct,re
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[2]/'eu4_work/integration/port'))
import device171 as D
OUT=Path(os.environ.get('BENTO_FULL171','work/p171/ld/full'))
SHOTS=Path(os.environ.get('LADDER_SHOTS','/tmp/ladder'))
UI=0x24041a00;LDUI=0x2404a500;LDMAIL=0x2404a400;CELL=0x470
LNAMES=['Ladder','Cutoff Hz','Reso %','Drive %','Env %','Decay ms','Key Trk %']   # exp3l maintainer: no Mix parameter (encoder 8 empty, Mix stays 100)
LDEF=[0,1200,300,0,0,250,0,100]   # exp3y: Reso, Drive, Env, Key Trk in tenths of a %                                         # exp3l maintainer: Drive 0 %
def boot(xml=None):
    files={'Projects/Demo/project.xml':xml or D.project([('samtrack','Kit'),('wttrack','Bass')])}
    for n in ('ext.bin','ext_ovl.bin','m7core.bin'):
        if (OUT/n).exists():files['Playground/'+n]=(OUT/n).read_bytes()
    d=D.Device171((OUT/'bento1.bin').read_bytes(),files);d.boot(400);return d
def open_fx(d):d.press(D.TRACKS);d.run(10);d.footer_tap('Track FX');d.run(20)
def bank(d):return (d.r(UI+20)>>8)&3
def selected(d):return d.r(UI+8)
def names(d):
    v=d.r(UI+12);bar=v+0x38;return [d.text(bar+0x38+k*CELL+0x3f9,24) for k in range(8)]
def values(d):
    v=d.r(UI+12);bar=v+0x38;return [d.text(bar+0x38+k*CELL+0xd9,24) for k in range(8)]
def lv(d,t=None):
    t=selected(d) if t is None else t;return list(struct.unpack('<8h',d.u.mem_read(LDUI+8+16*t,16)))
def set_to(d,k,want,limit=400):
    """slow single detents on encoder k until the Ladder value reaches want (or passes it)"""
    for _ in range(limit):
        v=lv(d)[k]
        if v==want:return
        d.turn(k,800 if v<want else -800,frames=4)   # a part of a detent (Track FX percent: 1600 units = 1 %, Cutoff: 800 units = one grid point)
        if (lv(d)[k]-want)*(v-want)<0:return
def mail(d,t):return list(struct.unpack('<8h',d.u.mem_read(LDMAIL+8+16*t,16))),d.r(LDMAIL+4)
def read_file(d,path):
    buf,fil,got,dst=0x20010000,0x20011000,0x20011400,0x20012000
    d.u.mem_write(buf,path.encode()+b'\0');d.u.mem_write(fil,bytes(0x400))
    assert d.call(D.F_OPEN,fil,buf,1)==0;x=b''
    while True:
        d.call(D.F_READ,fil,dst,0x1000,got);k=d.r(got);x+=bytes(d.u.mem_read(dst,k))
        if k<0x1000:break
    d.call(D.F_CLOSE,fil);return x
class Ladder(unittest.TestCase):
    @classmethod
    def setUpClass(c):
        c.d0=boot();open_fx(c.d0);c.snap=c.d0.snapshot()
    def dev(s):s.d0.restore(s.snap);return s.d0
    def test_opens_on_ladder_and_screenshot(s):
        d=s.dev();s.assertEqual(d.page(),0x1a);s.assertEqual(bank(d),0,'opens on the Ladder');s.assertEqual(names(d)[:7],LNAMES);s.assertNotEqual(names(d)[7],'Mix %','no Mix encoder')
        s.assertEqual(lv(d),LDEF,'defaults')
        SHOTS.mkdir(parents=True,exist_ok=True);d.full_repaint();d.shot(str(SHOTS/'trackfx_ladder_off.png'))
        # the mockup state: Ladder on, Cutoff about 820, Reso 62, Drive 35, Env +48, Decay 180, Key Trk 50, Mix 100
        d.tap(80,40);d.run(6)
        for k,want in ((1,820),(2,620),(3,350),(4,480),(5,180),(6,500)):set_to(d,k,want)   # exp3y: tenths
        d.run(10);d.full_repaint();d.shot(str(SHOTS/'trackfx_ladder_on.png'))
        v=lv(d);s.assertEqual(v[0],1,'switched on by the tap on the switch');s.assertTrue(abs(v[1]-820)<=80 and all(abs(a-b)<=b//5+2 for a,b in zip(v[2:7],[620,350,480,180,500])),v) # near the mockup state (one detent may step past)
        d.tap(450,300);d.run(6);d.full_repaint();d.shot(str(SHOTS/'trackfx_ladder_on_eq_selected.png'))
    def test_left_right_four_sections(s):
        d=s.dev();seen=[names(d)[0]]
        for _ in range(4):d.press(D.RIGHT);d.run(6);seen.append(names(d)[0])
        s.assertEqual(seen,['Ladder','EQ','Compressor','Saturator','Saturator'],'Right: Ladder, EQ, Compressor, Saturator, no wrap')
        back=[]
        for _ in range(4):d.press(D.LEFT);d.run(6);back.append(names(d)[0])
        s.assertEqual(back,['Compressor','EQ','Ladder','Ladder'])
        d.press(D.RIGHT);d.run(6);SHOTS.mkdir(parents=True,exist_ok=True);d.full_repaint();d.shot(str(SHOTS/'trackfx_eq_selected.png'))
    def test_taps(s):
        d=s.dev()
        d.tap(450,300);d.run(6);s.assertEqual(bank(d),1,'right half of the picture -> EQ')
        d.tap(150,200);d.run(6);s.assertEqual(bank(d),0,'left half -> Ladder')
        d.tap(200,252);d.run(6);s.assertEqual(bank(d),1,'the Low EQ point (120 Hz, x 200) on the left half -> EQ (precedence)')
        d.tap(150,330);d.run(6);s.assertEqual(bank(d),0)
        d.tap(750,250);d.run(6);s.assertEqual(bank(d),2,'Compressor');s.assertEqual(names(d)[0],'Compressor')
        d.tap(1100,250);d.run(6);s.assertEqual(bank(d),3,'Saturator')
        d.tap(320,200);d.run(6);s.assertEqual(bank(d),0,'x 320 is still the Ladder half (middle 333)')
    def test_encoders_change_values_and_mail(s):
        d=s.dev();t=selected(d);before=lv(d)
        d.tap(80,40);d.run(6)                                    # Ladder switch
        for k in range(1,7):
            for _ in range(3):d.turn(k,12800,frames=3)   # three slow detents
        for _ in range(3):d.turn(7,-12800,frames=3)      # encoder 8 (no Mix parameter): nothing changes
        d.run(6);after=lv(d)
        s.assertEqual(after[0],1);s.assertTrue(all(a!=b for a,b in zip(after[1:7],before[1:7])),(before,after));s.assertEqual(after[7],100,'Mix fixed at 100')
        m,serial=mail(d,t);s.assertEqual(m,after,'M7 mail = M4 store');s.assertEqual(serial&1,0);s.assertEqual(d.r(LDMAIL),0x3244414c)
        s.assertEqual(values(d)[4],'%d'%after[4],'Env value text (native whole number; the overlay draws "+n.n")')
        d.turn(4,-12800*40,frames=6);s.assertTrue(lv(d)[4]<0,'Env is bipolar');s.assertEqual(values(d)[4],str(lv(d)[4]))
        for k in range(1,8):d.turn(k,12800*400,frames=2)
        s.assertEqual(lv(d)[1:],[20000,1000,1000,1000,5000,1000,100],'upper bounds')
        for k in range(1,8):d.turn(k,-12800*400,frames=2)
        s.assertEqual(lv(d)[1:],[20,0,0,-1000,5,0,100],'lower bounds (Mix stays 100)')
    def test_save_load(s):
        d=s.dev();d.tap(80,40);d.run(6)
        for k,n in ((1,-10),(2,20),(4,30),(6,25)):d.turn(k,12800*n,frames=3)
        d.run(6);want=lv(d);t=selected(d)
        d.press(D.PROJ);d.run(4);d.footer_tap('Projects');d.run(6);d.footer_tap('Save');d.run(40)
        x=read_file(d,'\\Projects\\Demo\\project.xml').decode('latin1')
        got=dict((int(m[0]),int(m[1])) for m in re.findall(r'bento_fx_v1_([34][0-7])="(-?[0-9]+)"',x));got=[got[(40 if i in (2,3,4,6) else 30)+i] for i in range(8)]   # exp3y: tenths in _42.._46
        s.assertEqual(got,want,'saved on the track with the Ladder')
        s.assertEqual(x.count('bento_fx_v1_30='),1,'only the changed track writes Ladder values')
        e=boot(x.encode('latin1'));open_fx(e);s.assertEqual(lv(e,t),want,'fresh boot + autoload')
        d.load_project(0);open_fx(d);s.assertEqual(lv(d,t),want,'loaded again')
        f=boot(re.sub(r' bento_fx_v1_[34][0-7]="-?[0-9]+"','',x).encode('latin1'));open_fx(f);s.assertEqual(lv(f,t),LDEF,'no Ladder values -> defaults')
        # exp3y migration: an older save (whole % in _32.._36, no _4x) loads x10
        old=re.sub(r' bento_fx_v1_4[2-6]="-?[0-9]+"','',x)
        for i in (2,3,4,6):old=old.replace(' bento_fx_v1_30=',' bento_fx_v1_3%d="%d" bento_fx_v1_30='%(i,want[i]//10),1) if 'bento_fx_v1_3%d='%i not in old else re.sub(r'bento_fx_v1_3%d="-?[0-9]+"'%i,'bento_fx_v1_3%d="%d"'%(i,want[i]//10),old)
        g=boot(old.encode('latin1'));open_fx(g);w=list(want)
        for i in (2,3,4,6):w[i]=want[i]//10*10
        s.assertEqual(lv(g,t),w,'older save (whole %) x10')
    def test_no_fault_walk(s):
        d=s.dev()
        for b in (D.RIGHT,D.RIGHT,D.RIGHT,D.LEFT,D.LEFT,D.LEFT):
            d.press(b);d.run(4)
            for k in range(8):d.turn(k,12800,frames=2)
        d.press(D.TRACKS);d.run(10);d.press(D.MIXER);d.run(10);open_fx(d);s.assertEqual(names(d)[0] in ('Ladder','EQ'),True)
if __name__=='__main__':unittest.main(verbosity=2)

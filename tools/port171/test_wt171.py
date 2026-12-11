"""exp3p (8 Dec): Wavetable synth - init wavetable on a NEW Wavetable track and the WT1 / WT2 / Sub On/Off switches.
  BENTO_FULL171=<full build dir> [M7CORE_ELF=<m7core.elf of that build>] python3 tools/port171/test_wt171.py
M4 (emulator, full build with the SD-card files; no audio core):
  - Tracks "+" -> New -> Wavetable with \\Playground\\Init\\Wavetable.wav on the card: the file thread found the file
    (state 1), the new track (type 18) posts the native WT load (worker job 11, the browser's Load job) of exactly that file
    for its first and second WT cell, and starts with WT1 On, WT2 Off, Sub Off (Off mask 6), their Level 100 %;
  - without the file: state 2, only the stock jobs (empty paths), no switch entry (= stock);
  - header rows: WT1 / WT2 / Sub first (switch type 6), the rest one place right, WTOscReset on the WT rows;
  - encoder and tap toggle only the mask (Level text stays 100.0 %);
  - save -> project.xml bento_wt_off on the new track only -> fresh boot / load restores the mask; the old track (no
    attribute) stays all On.
M7 (Unicorn, the build's bento1.bin + m7core.bin): wt_enter + the two patched level->gain calls (08084A4A WT oscillator,
080A63CC sub) give the stock gain for an On oscillator and 0 for an Off one; a track without entry is untouched.
GPL-3.0-or-later."""
import os,sys,unittest,struct,re
from pathlib import Path
H=Path(__file__).resolve().parent
sys.path.insert(0,str(H.parents[1]/'eu4_work/integration/port'))
import device171 as D
import numpy as np
OUT=Path(os.environ.get('BENTO_FULL171','work/exp3p_b/full'))
WAV=os.environ.get('INIT_WAV')
KNOBS=0x24043500;STATE=KNOBS+0x14;PCM=0x3000ff00;BAR_VT=0x081c4100;CELL=0x470
def wav():
    if WAV:return Path(WAV).read_bytes()
    import struct as S
    n=256*2048;h=b'RIFF'+S.pack('<I',36+3*n)+b'WAVEfmt '+S.pack('<IHHIIHH',16,1,1,48000,144000,3,24)+b'data'+S.pack('<I',3*n)
    return h+bytes(3*n)
def boot(xml=None,init=True):
    files={'Projects/Demo/project.xml':xml or D.project([('samtrack','Kit'),('wttrack','Bass')])}
    if init:files['Playground/Init/Wavetable.wav']=wav()
    for n in ('ext.bin','ext_ovl.bin','m7core.bin'):
        if (OUT/n).exists():files['Playground/'+n]=(OUT/n).read_bytes()
    d=D.Device171((OUT/'bento1.bin').read_bytes(),files);d.jobs=[]
    def drain():   # the file worker's queue (the WT load needs the M7): record and drop
        while d.r(PCM+0x6300)!=d.r(PCM+0x6320):
            i=d.r(PCM+0x6300)%0x484;rec=PCM+0x1ac0+i*16;p=d.r(rec+8)
            d.jobs.append((d.r(rec),d.b(rec+4),d.text(p) if 0x20000000<p<0xd0000000 else ''));d.w(PCM+0x6300,d.r(PCM+0x6300)+1)
        d.ret(0)
    d.hook(0x08114824,drain);d.boot(400);return d
def new_wavetable(d):
    d.press(D.TRACKS);d.run(10)
    if 'Tracks' in [f[0] for f in d.footer()]:d.footer_tap('Tracks');d.run(10)
    d.tap(405,200,hold=2,after=2);d.tap(405,200,hold=2,after=15);d.footer_tap('New');d.run(15)
    d.tap(910,399,hold=2,after=30)   # Wavetable in the Playground's New menu (3 columns)
def track(d,pos):
    buf=0x20013000;d.w(buf,0);d.call(0x08137f6e,0x30025ae0,pos,buf);return d.r(buf)
def entry(d,h):
    for i in range(128):
        e=KNOBS+0x20+i*16
        if d.r(e) and not d.r(e)&1 and d.r(e+4)==h:return d.b(e+8),d.b(e+9),d.b(e+15)&15
def header(d):
    app=d.r(0x30020324);m=np.frombuffer(bytes(d.u.mem_read(app,0x75bbc0)),dtype='<u4')
    for k in np.nonzero(m==BAR_VT)[0]:
        bar=app+4*int(k)
        if d.b(bar+0x30):continue
        n=[d.text(bar+0x38+j*CELL+0x3f9,16) for j in range(8)]
        if n[0] in ('WT1','WT2','Sub'):return n,[d.text(bar+0x38+j*CELL+0xd9,16) for j in range(8)],[d.b(bar+0x38+j*CELL+0x9e) for j in range(8)]
def read_file(d,path):
    buf,fil,got,dst=0x20010000,0x20011000,0x20011400,0x20012000
    d.u.mem_write(buf,path.encode()+b'\0');d.u.mem_write(fil,bytes(0x400))
    assert d.call(D.F_OPEN,fil,buf,1)==0;x=b''
    while True:
        d.call(D.F_READ,fil,dst,0x1000,got);k=d.r(got);x+=bytes(d.u.mem_read(dst,k))
        if k<0x1000:break
    d.call(D.F_CLOSE,fil);return x
PATH='Playground\\Init\\Wavetable.wav'
class M4(unittest.TestCase):
    @classmethod
    def setUpClass(c):
        c.d=boot();c.d.jobs.clear();new_wavetable(c.d);c.snap=c.d.snapshot();c.jobs=list(c.d.jobs)
    def dev(s):s.d.restore(s.snap);return s.d
    def test_new_track_loads_the_init_table_and_switch_init(s):
        d=s.dev();s.assertEqual(d.r(STATE),1,'file thread found the init wavetable')
        h=track(d,2);s.assertTrue(h)
        cells=[x for x in s.jobs if x[2]==PATH]
        s.assertEqual(len(cells),2,s.jobs);s.assertEqual([x[1] for x in cells],[11,11],'the browser Load job')
        s.assertEqual([x[0] for x in cells],[h+1,h+2],'first and second WT cell of the new track')
        s.assertEqual(entry(d,h),(6,0x57,13),'WT1 On, WT2 + Sub Off')
        n,v,t=header(d);s.assertEqual(n[:4],['WT1','Level','Pitch','Position']);s.assertEqual(n[7],'WTOscReset');s.assertEqual(t[0],6)
        s.assertEqual(v[1],'100.0%')
    def test_rows_and_toggles_change_only_the_mask(s):
        d=s.dev();h=track(d,2)
        d.tap(320,330,hold=2,after=10);n,v,t=header(d);s.assertEqual((n[0],v[0],v[1]),('WT2','Off','100.0%'))
        d.turn(0,12800);d.run(6);s.assertEqual(entry(d,h)[0],4,'WT2 On by the encoder');n,v,t=header(d);s.assertEqual((v[0],v[1]),('On','100.0%'))
        d.tap(715,150,hold=2,after=10);n,v,t=header(d)
        s.assertEqual(n[:4],['Sub','Level','Pitch','Waveform']);s.assertEqual(n[5],'Poly Mode');s.assertNotIn('WTOscReset',n);s.assertEqual((v[0],v[1]),('Off','100.0%'))
        d.tap(85,40,hold=2,after=10);s.assertEqual(entry(d,h)[0],0,'Sub On by a tap on the switch');s.assertEqual(header(d)[1][1],'100.0%')
        d.tap(85,40,hold=2,after=10);s.assertEqual(entry(d,h)[0],4)
        s.assertIsNone(entry(d,track(d,1)),'the old Wavetable track has no entry (all On)')
    def test_save_load(s):
        d=s.dev();h=track(d,2)
        d.press(D.PROJ);d.run(4);d.footer_tap('Projects');d.run(6);d.footer_tap('Save');d.run(40)
        x=read_file(d,'\\Projects\\Demo\\project.xml').decode('latin1')
        s.assertEqual(re.findall(r'bento_wt_off="([0-9]+)"',x),['6'],'only the new track saves its switches')
        s.assertEqual(x.count('Wavetable.wav'),2,'both WT cells name the init wavetable')
        e=boot(x.encode('latin1'));h2=track(e,2);s.assertEqual(entry(e,h2)[:2],(6,0x57),'fresh boot + autoload');s.assertIsNone(entry(e,track(e,1)))
        f=boot(re.sub(r' bento_wt_off="[0-9]+"','',x).encode('latin1'));s.assertIsNone(entry(f,track(f,2)),'no attribute -> all On')
class M4NoFile(unittest.TestCase):
    def test_without_the_file_stock(s):
        d=boot(init=False);d.jobs.clear();new_wavetable(d);s.assertEqual(d.r(STATE),2)
        h=track(d,2);s.assertTrue(h);s.assertEqual([x for x in d.jobs if x[2]],[],d.jobs);s.assertIsNone(entry(d,h))
        n,v,t=header(d);s.assertEqual((n[0],v[0]),('WT1','On'))
@unittest.skipUnless(os.environ.get('M7CORE_ELF') or (OUT.parent/'m7core.elf').exists(),'needs the m7core.elf of the build')
class M7(unittest.TestCase):
    @classmethod
    def setUpClass(c):
        from unicorn import Uc,UC_ARCH_ARM,UC_MODE_THUMB
        from unicorn.arm_const import UC_CPU_ARM_MAX
        from unicorn.arm_const import UC_ARM_REG_C1_C0_2,UC_ARM_REG_FPEXC
        sys.path.insert(0,str(H));sys.path.insert(0,str(H/'m7core'));import m7core171 as M
        import subprocess
        elf=os.environ.get('M7CORE_ELF') or str(OUT.parent/'m7core.elf')
        nm=subprocess.run(['clangbin/llvm-nm' if os.path.exists('clangbin/llvm-nm') else 'llvm-nm',elf],capture_output=True,text=True).stdout
        c.sym={l.split()[2]:int(l.split()[0],16) for l in nm.splitlines() if len(l.split())==3}
        u=c.u=Uc(UC_ARCH_ARM,UC_MODE_THUMB);u.ctl_set_cpu_model(UC_CPU_ARM_MAX)
        u.reg_write(UC_ARM_REG_C1_C0_2,0xf<<20);u.reg_write(UC_ARM_REG_FPEXC,0x40000000)
        u.mem_map(0,0x10000);u.mem_map(0x08000000,0x200000);u.mem_write(0x08040000,(OUT/'bento1.bin').read_bytes())
        for a,n in ((0x20000000,0x40000),(0x24000000,0x80000),(0xc1000000,0x100000),(0xe0000000,0x100000)):u.mem_map(a,n)
        u.mem_write(0x20030000,b'\x00\xbf'*8);u.mem_write(0xe000ed14,struct.pack('<I',1<<16))
        c.call(M.MPU_SETUP);mod=(OUT/'m7core.bin').read_bytes();_,SYM=M.build_resident(Path(os.environ.get('STOCK171','fw171/bento1.bin')).read_bytes())
        u.mem_write(0xc1000000,mod);u.mem_write(0x2404a700,struct.pack('<4I',0x4c44374d,1,0xc1000000,len(mod)));c.call(SYM['m7c_poll'])
        assert struct.unpack('<I',u.mem_read(0x2404a724,4))[0]==2,'module not loaded'
    @classmethod
    def call(c,fn,*args,s0=None):
        from unicorn.arm_const import UC_ARM_REG_R0,UC_ARM_REG_SP,UC_ARM_REG_LR,UC_ARM_REG_S0
        for i,v in enumerate(args):c.u.reg_write(UC_ARM_REG_R0+i,v)
        if s0 is not None:c.u.reg_write(UC_ARM_REG_S0,struct.unpack('<I',struct.pack('<f',s0))[0])
        c.u.reg_write(UC_ARM_REG_SP,0x2003f000);c.u.reg_write(UC_ARM_REG_LR,0x20030001);c.u.emu_start(fn|1,0x20030000,count=5_000_000)
    def site(s,at,r4,level):
        """run the patched `bl` at `at` (r4 = oscillator, s0 = evaluated level) and return s0 after it"""
        from unicorn.arm_const import UC_ARM_REG_R4,UC_ARM_REG_SP,UC_ARM_REG_S0
        u=s.u;u.reg_write(UC_ARM_REG_R4,r4);u.reg_write(UC_ARM_REG_S0,struct.unpack('<I',struct.pack('<f',level))[0]);u.reg_write(UC_ARM_REG_SP,0x2003f000)
        u.emu_start(at|1,at+4,count=2_000_000);return struct.unpack('<f',struct.pack('<I',u.reg_read(UC_ARM_REG_S0)))[0],u.reg_read(UC_ARM_REG_R4)
    def stock(s,level):
        from unicorn.arm_const import UC_ARM_REG_S0
        s.call(0x08050180,s0=level);return struct.unpack('<f',struct.pack('<I',s.u.reg_read(UC_ARM_REG_S0)))[0]
    serial=2
    def knobs(s,handle,off):   # every change bumps the table serial, as kick_ui.c update() does
        M7.serial+=2;u=s.u;u.mem_write(KNOBS,struct.pack('<2I',0x35424e4b,M7.serial)+bytes(24)+bytes(128*16))
        if handle:u.mem_write(KNOBS+0x20,struct.pack('<2I',4,handle)+bytes([off,0x57,0,0,0,0,0,13]))
    def test_gain(s):
        root,voice=0x20020000,0x20021000;s.u.mem_write(root,bytes(64));s.u.mem_write(root+12,struct.pack('<I',0x9e))
        for off,want in ((0,(1,1,1)),(6,(1,0,0)),(1,(0,1,1)),(7,(0,0,0))):
            s.knobs(0x9e,off);s.call(s.sym['wt_enter'],root,voice)
            for (at,osc),on in zip(((0x08084a4a,voice+0x7a4),(0x08084a4a,voice+0x994),(0x080a63cc,voice+0x4c)),want):
                for lv in (0.0,0.5,1.0):
                    g,r4=s.site(at,osc,lv);ref=s.stock(lv)
                    s.assertEqual(r4,osc);s.assertAlmostEqual(g,ref if on else 0.0,6,(off,hex(at),hex(osc),lv))
        s.knobs(0,0);s.call(s.sym['wt_enter'],root,voice)
        for at,osc in ((0x08084a4a,voice+0x994),(0x080a63cc,voice+0x4c)):s.assertAlmostEqual(s.site(at,osc,0.7)[0],s.stock(0.7),6,'no entry: stock')
        s.knobs(0x55,7);s.call(s.sym['wt_enter'],root,voice)
        s.assertAlmostEqual(s.site(0x08084a4a,voice+0x7a4,0.7)[0],s.stock(0.7),6,'an entry of another track does not mute this one')
if __name__=='__main__':unittest.main(verbosity=2)

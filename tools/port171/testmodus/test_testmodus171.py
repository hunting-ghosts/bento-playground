"""Testmodus (test recorder) on the 1.7.1 Playground, in the emulator (M4 only, no audio core). GPL-3.0-or-later.
  sh tools/port171/testmodus/build_tm.sh            # ext.bin / ext_ovl.bin with the recorder -> work/tm/full
  BENTO_TM171=work/tm/full python3 tools/port171/testmodus/test_testmodus171.py [-k NAME]
  BENTO_TM_SWEEP=1 ... also runs the 142-path sweep with the recorder on (about 10 min)."""
import os,sys,struct,subprocess,unittest
from pathlib import Path
H=Path(__file__).resolve().parent
sys.path.insert(0,str(H));sys.path.insert(0,str(H.parents[1]/'testlog'))
import tmdev as T
import read_testlog as R
D=T.D
def syms():
    out=subprocess.run(['llvm-readelf','-s','--wide',str(T.OUT/'ext.elf')],capture_output=True,text=True,check=True).stdout;s={}
    for l in out.splitlines():
        f=l.split()
        if len(f)>=8 and f[0].endswith(':') and f[0][:-1].isdigit():
            k=f[7].split('.')[0]
            if k not in s:s[k]=int(f[1],16)
    return s
S=syms()
SHOTS_OFF=24   # St.shots (rec.c: ring_rd,touch_down,tx,ty,page,view,shots)
def glass(fb):
    import numpy as np
    return np.frombuffer(fb,dtype=np.uint8).reshape(1280,480)[::-1,:].T.copy()
class Grab:
    """The frame buffer at every entry of the recorder overlay (tst_frame_o), keyed by the number of shots taken before:
    the shot n was encoded during the entry that saw n-1 shots (nothing draws between the entry and the capture)."""
    def __init__(s,d):
        s.d=d;s.fb={};a=S['tst_frame_o']&~1
        d.u.hook_add(D.UC_HOOK_CODE,s.hit,begin=a,end=a)
    def hit(s,u,a,n,_):
        if s.d.r(S['ovl_cur'])!=12:return
        s.fb[s.d.r(S['st_mem']+SHOTS_OFF)]=bytes(u.mem_read(D.FB,480*1280))
class Testmodus(unittest.TestCase):
    def test_off_by_default_writes_nothing(s):
        d=T.boot(None);d.press(D.PROJ);d.run(80)
        s.assertIsNone(T.read(d,'Playground/Testlog/0001/events.csv'))
        s.assertEqual(d.r(S['tst_mode']),0);s.assertEqual(d.r(S['tst_q']),0,'no ring allocated while Aus')
    def test_session_header_and_events(s):
        d=T.boot(1);d.run(30)
        d.press(D.RIGHT);d.turn(3,12800);d.turn(3,-25600);d.tap(640,240);d.press(D.MIXER);d.run(80)
        c=T.csv(d);s.assertIsNotNone(c);hdr=[l for l in c.splitlines() if l.startswith('#')]
        s.assertIn('# firmware,Playground 1.1 p171',c);s.assertTrue(any(l.startswith('# image_crc32,') for l in hdr))
        r=T.rows(c);ev=[x[1] for x in r]
        s.assertIn(['key_down','Right','9','0'],[x[1:2]+x[4:7] for x in r if x[1]=='key_down'])
        s.assertIn(['key_up','Right','9','0'],[x[1:2]+x[4:7] for x in r if x[1]=='key_up'])
        enc=[x[4:7] for x in r if x[1]=='encoder'];s.assertIn(['4','3','12800'],enc);s.assertIn(['4','3','-25600'],enc)
        td=[x for x in r if x[1]=='touch_down'];tu=[x for x in r if x[1]=='touch_up']
        s.assertTrue(td and tu,ev);s.assertEqual(td[0][5:7],['640','240'])
        pages=[x for x in r if x[1]=='page'];s.assertGreaterEqual(len(pages),2,pages)
        st=[x for x in r if x[1]=='status'];s.assertTrue(st);s.assertIn('bpm=',st[-1][4]);s.assertIn('fps=',st[-1][5])
        # every line: ms, event, page (hex), cpu, a, b, c
        for x in r:s.assertEqual(len(x),7,x);int(x[0]);int(x[2],16);int(x[3])
        s.assertEqual(len(T.read(d,'Playground/Testlog/0001/events.csv'))%4,0,'exp3h2: events.csv stays a multiple of 4 bytes (SD DMA alignment)')
        s.assertRegex(st[-1][4],r'play=\d/\d ','play = M7 record 8E / play positions')
    def test_capture_equals_framebuffer_page_mode(s):
        d=T.boot(2);g=Grab(d);d.run(20)
        d.press(D.PROJ);d.run(40);d.press(D.FX);d.run(40);d.press(D.INST);d.run(40);d.run(60)
        r=T.rows(T.csv(d));shots=[x for x in r if x[1]=='shot'];s.assertGreaterEqual(len(shots),2,[x[1] for x in r])
        checked=0
        for x in shots:
            name=x[4];n=int(name[:4]);b=T.read(d,'Playground/Testlog/0001/'+name);s.assertIsNotNone(b,name)
            if n-1 not in g.fb:continue    # taken during the boot, before the hook
            s.assertEqual(len(b),int(x[5]),'record length = file length')
            w,h,rows,pal=R.decode_bmp(b);s.assertEqual((w,h),(1280,480))
            self_rows=b''.join(rows);ref=glass(g.fb[n-1]).tobytes()
            s.assertEqual(self_rows,ref,'%s differs from the frame buffer'%name)
            s.assertEqual(pal[0xf0+3],tuple((d.r(0x30000004+4*3)>>sh)&255 for sh in (16,8,0)),'palette = CLUT at 30000004');checked+=1
        s.assertGreaterEqual(checked,2)
        why=[x[4] for x in r if x[1]=='shot_why'];s.assertTrue(all(w=='page' for w in why),why)
    def test_key_combination_shot_no_hint(s):
        """RIGHT held + LEFT: one photo, equal to the frame buffer; exp3h3: nothing is drawn into the frame buffer (the
        hint left shadows on the device)."""
        d=T.boot(1);g=Grab(d);d.run(20)
        before=(d.page(),[f[0] for f in d.footer()])
        w=[];h=d.u.hook_add(D.UC_HOOK_MEM_WRITE,lambda u,acc,a,sz,v,_:w.append(a) if (S['tst_frame_o']&~1)<=u.reg_read(D.UC_ARM_REG_PC)<0x3800fff0 and d.r(S['ovl_cur'])==12 else None,begin=D.FB,end=D.FB+480*1280)
        d.down(D.RIGHT,4);d.down(D.LEFT,3);d.up(D.LEFT,4);d.up(D.RIGHT,4);d.run(60)
        d.u.hook_del(h)
        s.assertEqual((d.page(),[f[0] for f in d.footer()]),before,'Right then Left: back where it was')
        r=T.rows(T.csv(d));why=[x[4] for x in r if x[1]=='shot_why'];s.assertEqual(why,['key'],[x[1] for x in r])
        s.assertEqual(w,[],'the recorder wrote into the frame buffer')
        name=[x[4] for x in r if x[1]=='shot'][0];w_,h_,rows,pal=R.decode_bmp(T.read(d,'Playground/Testlog/0001/'+name))
        s.assertEqual(b''.join(rows),glass(g.fb[0]).tobytes())
    def test_ten_second_mode(s):
        d=T.boot(3);d.run(20);t0=d.r(0x3002042c)
        while d.r(0x3002042c)-t0<21000:d.run(20)
        d.run(60);why=[x[4] for x in T.rows(T.csv(d)) if x[1]=='shot_why'];s.assertGreaterEqual(why.count('10s'),2,why)
    def test_settings_cell_and_pads_txt(s):
        d=T.boot(0);d.press(D.PROJ);d.run(10);d.footer_tap('Settings');d.run(20)
        reg=d.r(0x300338fc);s.assertTrue(reg);name=d.text(d.r(reg+0xb9*32+4),16);s.assertEqual(name,'Testmodus')
        labels=[d.text(d.r(d.r(reg+0xb9*32+8)+4*i),16) for i in range(d.r(reg+0xb9*32+12))]
        s.assertEqual(labels,['Aus','Taste','Taste+Seite','Taste+10s','Pruefung'])
        # The encoders do not edit Settings cells in device171 (neither ours nor Pad Velocity / Audio Buffer: the 1.6.8
        # suites call the hook too, test_ext). The value goes through the extension's Settings set hook (hook 3), as perf_ui
        # calls it for a CF on key B9, and back through the get hook (hook 2).
        hk=lambda i:d.r(0x38000028+4*i)
        s.assertEqual(d.call(hk(3),0xb9,2),1);s.assertEqual(d.r(S['tst_mode']),2)
        d.call(hk(2),0xb9,0x20010000);s.assertEqual(d.r(0x20010000),2)
        s.assertEqual(d.call(hk(3),0xb9,9),1);s.assertEqual(d.r(S['tst_mode']),4,'clamped to Pruefung')
        d.run(200);p=T.read(d,'Playground/pads.txt');s.assertIn(b'rekorder %d'%d.r(S['tst_mode']),p)
        s.assertIsNotNone(T.csv(d),'switched on in Settings: the session starts')
    # exp3d2 (hardware: "Testmodus geht immer wieder aus"): never switched off by the recorder, visible in BENTO_DIAG.log
    def low_heap_on(s,left):
        d=T.boot(0);d.run(10);end=d.r(0x3000004c);d.w(0x30000050,end-left)
        hk=lambda i:d.r(0x38000028+4*i);d.press(D.PROJ);d.run(6);d.footer_tap('Settings');d.run(6)
        s.assertEqual(d.call(hk(3),0xb9,1),1);d.run(30);return d
    def test_short_heap_keeps_testmodus_on(s):
        d=s.low_heap_on(0x180000)              # 1.5 MB left: 256 KB ring, 1 MB stays for the firmware
        s.assertEqual(d.r(S['tst_mode']),1,'still on');d.run(80)
        log=T.read(d,'BENTO_DIAG.log').decode('latin1');s.assertIn('test: on at',log);s.assertIn('ring=256kb heap=1',log)
        s.assertIsNotNone(T.csv(d))
    def test_no_heap_small_ring_events_only(s):
        d=s.low_heap_on(0x80000)               # 512 KB left: the 16 KB ring in .bss
        s.assertEqual(d.r(S['tst_mode']),1,'still on')
        d.press(D.RIGHT);d.down(D.RIGHT,4);d.down(D.LEFT,3);d.up(D.LEFT,4);d.up(D.RIGHT,4);d.run(80)
        log=T.read(d,'BENTO_DIAG.log').decode('latin1');s.assertIn('ring=16kb heap=0',log);s.assertIn('test: photo dropped',log)
        r=T.rows(T.csv(d));ev=[x[1] for x in r];s.assertIn('key_down',ev);s.assertIn('shot_drop',ev);s.assertEqual(d.r(S['tst_mode']),1)
    def test_switch_off_logged_and_saved_while_playing(s):
        d=T.boot(2);d.run(20);shm=d.r(0x3000fc50);hk=lambda i:d.r(0x38000028+4*i)
        d.press(D.PROJ);d.run(6);d.footer_tap('Settings');d.run(6)   # the Settings rows own key B9 (as on the device)
        for i in range(40):d.w(shm+0x4888,i*7);d.run(1)          # play positions move: a clip plays
        s.assertEqual(d.call(hk(3),0xb9,0),1)
        for i in range(160):d.w(shm+0x4888,1000+i*7);d.run(1)    # still playing, > 1.5 s
        s.assertIn(b'rekorder 0',T.read(d,'Playground/pads.txt'),'saved although a clip plays')
        log=T.read(d,'BENTO_DIAG.log').decode('latin1');s.assertIn('test: mode at',log);s.assertIn(' 2 -> 0 (Settings)',log)
        r=T.rows(T.csv(d));s.assertIn('mode',[x[1] for x in r])
    def test_file_switch_testmodus_on(s):
        """exp3d2: \\Playground\\testmodus.on switches it on without the Settings cell (empty = Taste+Seite, "3" = 10 s)."""
        for content,mode in ((b'',2),(b'3\r\n',3)):
            d=T.boot(None,extra={'Playground/testmodus.on':content});d.run(60)
            s.assertEqual(d.r(S['tst_mode']),mode);s.assertIsNotNone(T.csv(d),'session folder made')
            log=T.read(d,'BENTO_DIAG.log').decode('latin1');s.assertIn('mode=%d'%mode,log);s.assertIn('src=2',log)
    def test_drum_seq_and_inst_arrows(s):
        """exp3h (07.12.): on the one-shot SEQ and INST pages Left+Right no longer toggles Pads/Steps (it is the photo
        key); the pair leaves the page as it was, a single Left / Right still acts (kit_seq_ui.c kit_seq_arrows)."""
        import hashlib
        for path in ((D.SEQ,),(D.INST,)):
            d=T.boot(1);d.run(10)
            for b in path:d.press(b,2,10)
            d.run(10);snap=d.snapshot()
            st=lambda:(d.page(),tuple(f[0] for f in d.footer()),hashlib.md5(bytes(d.u.mem_read(D.FB,480*1280))).hexdigest())
            for _ in range(3):d.run(4)
            base=st()
            d.down(D.RIGHT,4);d.down(D.LEFT,3);d.up(D.LEFT,4);d.up(D.RIGHT,4);d.run(120)
            s.assertEqual(st()[:2],base[:2],'Right+Left: same page and footer (%s)'%path)
            why=[x[4] for x in T.rows(T.csv(d)) if x[1]=='shot_why'];s.assertIn('key',why)
            if path==(D.INST,):   # INST Kit: Right = next pad (USER_GUIDE); on SEQ Steps Left/Right page a LONG clip (1 bar here: nothing)
                d.restore(snap);d.run(12);b0=st();d.press(D.RIGHT,2,10);d.run(10)
                s.assertNotEqual(st(),b0,'a single Right still selects the next pad on page %02x'%b0[0])
    @unittest.skipUnless(os.environ.get('BENTO_TM_SWEEP'),'BENTO_TM_SWEEP=1')
    def test_sweep_with_recorder_no_fault(s):
        d=T.boot(2);r=D.sweep(d,buttons=range(16),repeats=2,arrows=True)
        f=[x for x in r if x[1].startswith('FAULT')];s.assertFalse(f,f[:3]);s.assertGreaterEqual(len(r),140)
        print('sweep paths',len(r))
if __name__=='__main__':unittest.main()

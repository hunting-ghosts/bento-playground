"""Gefuehrter Pruefdurchgang (Testmodus 4 "Pruefung", guide.c) in the 1.7.1 emulator (M4 only). GPL-3.0-or-later.
  sh tools/port171/testmodus/build_tm.sh <extb> <OUT>
  BENTO_TM171=<OUT> python3 tools/port171/testmodus/test_pruefung171.py [-k NAME]
  BENTO_PR_SHOTS=<dir> keeps the banner screenshots (default /tmp/pruefung171_shots).
One complete run with five tasks: banner pixels = the font rendered here, done (RIGHT held + LEFT), geht nicht (the
combination again while the green "erledigt" shows), task markers in events.csv, photos without the banner, restart resumes from pr.pos, end banner, and the
read_testlog report. Plus the key scan for the double combination (it must leave every base state like a single one)."""
HINT='   · 2x Foto-Taste = geht nicht'   # s17: every task banner ends with the rule (guide.c gd_t_hint)
import hashlib,os,re,shutil,struct,sys,tempfile,unittest
from pathlib import Path
H=Path(__file__).resolve().parent
sys.path.insert(0,str(H));sys.path.insert(0,str(H.parents[1]/'testlog'))
import tmdev as T
import read_testlog as R
import test_testmodus171 as TT
D=T.D;S=TT.S
SHOTS=Path(os.environ.get('BENTO_PR_SHOTS','/tmp/pruefung171_shots'))
TASKS='''# Testliste (5 Aufgaben)
T1|o|Drücke MIXER|Mixer öffnet sich|key=Mixer&page=1f
T2|u|Tippe in die Mitte des Bildschirms|ein Touch|touch
T3|o|Geht nicht: Foto-Taste zweimal|geht nicht|
T4|m|Drücke FX|FX öffnet sich|key=FX&page=0b
T5|o|Letzte Aufgabe: nur Foto|–|
'''.encode('utf-8')
Y={'o':0,'m':224,'u':396}
EXTRA='äöüÄÖÜß–…·°'
def font():
    src=(H/'gd_font.h').read_text()
    off=[int(x) for x in re.search(r'gd_font_off\[[^]]*\]=\{([^}]*)\}',src).group(1).split(',')]
    col=[int(x,16) for x in re.findall(r'0x[0-9a-f]+',src.split('gd_font_col')[1])]
    return off,col
OFF,COL=font()
def banner(text,split,bg,c1,c2):
    """the 32 x 1280 banner guide.c draws (rows top first)"""
    import numpy as np
    codes=[ord(c) if ord(c)<127 else 127+EXTRA.index(c) for c in text]
    img=np.full((32,1280),bg,dtype=np.uint8);x=12
    for i,c in enumerate(codes):
        g=c-32
        for k in range(OFF[g],OFF[g+1]):
            if x>=1280:break
            m=COL[k]
            for y in range(32):
                if m>>y&1:img[y,x]=c1 if i<split else c2
            x+=1
    return img[:,:min(x+12,1280)]   # exp3j2: the banner ends 12 columns after the text
def combo(d,hold=3):
    d.down(D.RIGHT,4);d.down(D.LEFT,hold);d.up(D.LEFT,4);d.up(D.RIGHT,4)
def wait_banner(d,y,ref,frames=12):
    """True when the banner rows equal ref in one of the next frames (Tracks/Mixer repaint the whole screen on some
    frames after the extension's hook; the emulator has one buffer for both surfaces)"""
    for _ in range(frames):
        d.run(1)
        if (d.screen()[y:y+32,:ref.shape[1]]==ref).all():return True
    return False
def rows(d):return T.rows(T.csv(d,1))
class Pruefung(unittest.TestCase):
    def boot(s,extra=None):
        return T.boot(None,extra=dict({'Playground/testmodus.on':b'4','Playground/pruefung.txt':TASKS},**(extra or {})))
    def test_complete_run(s):
        SHOTS.mkdir(parents=True,exist_ok=True)
        d=s.boot();d.run(20)
        s.assertEqual(d.r(S['tst_mode']),4);s.assertEqual(d.r(S['gd_n']),5);s.assertEqual(d.r(S['gd_hash']),R.fnv(TASKS))
        # 1: the banner "1/5  Drücke MIXER" at the top, number blue, text white on grey
        ref=banner('1/5  Drücke MIXER'+HINT,3,0xf3,0xf7,0xf2)
        s.assertTrue(wait_banner(d,0,ref),'banner of task 1');d.shot(str(SHOTS/'1_banner.png'))
        d.press(D.MIXER,2,10);d.run(10)
        s.assertTrue(wait_banner(d,0,ref),'still shown on the Mixer');below=d.screen()[32:43,1050:1270].copy()
        combo(d)
        s.assertNotEqual(int(d.screen()[10,5]),0xf3,'hidden while the combination is down')
        d.run(1)
        flash=banner('1/5  erledigt  Foto 0001   (JETZT nochmal = geht nicht)',0,0xf5,0xf0,0xf0);s.assertTrue(wait_banner(d,0,flash,30),'green "erledigt" after the photo')
        d.shot(str(SHOTS/'2_erledigt.png'));d.run(70)   # the file thread writes the lines
        r=rows(d);done=[x for x in r if x[1]=='task_done'];s.assertEqual(done[0][4:7],['T1','1','1'])
        name=[x[4] for x in r if x[1]=='shot'][0];w,h,img,pal=R.decode_bmp(T.read(d,'Playground/Testlog/0001/'+name))
        top=b''.join(img[:32]);s.assertLess(top.count(0xf3),200,'no banner in the photo');s.assertEqual(name,'0001_1f.bmp')
        s.assertEqual([x for x in r if x[1]=='shot_why'][0][4],'key')
        s.assertTrue(any((d.run(1),(d.screen()[32:43,1050:1270]==below).all())[1] for _ in range(6)),'no "Foto" hint box under the banner (the banner says it)')
        # 2: banner above the footer (P = u)
        ref2=banner('2/5  Tippe in die Mitte des Bildschirms'+HINT,3,0xf3,0xf7,0xf2)
        s.assertTrue(wait_banner(d,Y['u'],ref2,220),'banner of task 2 above the footer');d.shot(str(SHOTS/'3_unten.png'))
        d.tap(640,240);d.run(4);combo(d);d.run(30)
        # 3: geht nicht = the combination again while "erledigt" shows (2 s): a second photo, red banner
        s.assertTrue(wait_banner(d,0,banner('3/5  Geht nicht: Foto-Taste zweimal'+HINT,3,0xf3,0xf7,0xf2),220))
        combo(d);s.assertTrue(wait_banner(d,0,banner('3/5  erledigt  Foto 0003   (JETZT nochmal = geht nicht)',0,0xf5,0xf0,0xf0),30))
        d.run(20);combo(d)
        s.assertTrue(wait_banner(d,0,banner('3/5  geht nicht  Foto 0004',0,0xf4,0xf0,0xf0),30),'red "geht nicht"');d.shot(str(SHOTS/'4_geht_nicht.png'))
        d.run(100)
        r=rows(d);s.assertEqual([x[1:2]+x[4:7] for x in r if x[1].startswith('task_')],
            [['task_list','%08x'%R.fnv(TASKS),'5','1'],['task_start','T1','1','5'],['task_done','T1','1','1'],['task_start','T2','2','5'],
             ['task_done','T2','2','2'],['task_start','T3','3','5'],['task_done','T3','3','3'],['task_fail','T3','3','4'],['task_start','T4','4','5']])
        pos=T.read(d,'Playground/pr.pos');s.assertEqual(pos,b'P1 %08x %08x 3 2 1\r\n'%(d.r(0x38000014),R.fnv(TASKS)))
        log1=T.csv(d,1);bmp1={n:T.read(d,'Playground/Testlog/0001/'+n) for n in [x[4] for x in r if x[1]=='shot']}
        # restart (the card as it is): resumes at task 4
        d2=D.Device171((T.OUT/'bento1.bin').read_bytes(),{});d2.disk=dict(d.disk)
        surf=bytes(d2.u.mem_read(D.SURF,16))
        for o in (0x78,0x88):d2.u.mem_write(T.GFX+o,surf)   # as tmdev.boot (exp3h2)
        d2.boot(400);d2.run(20)
        s.assertEqual(d2.r(S['gd_start']),3);s.assertTrue(wait_banner(d2,Y['m'],banner('4/5  Drücke FX'+HINT,3,0xf3,0xf7,0xf2)),'resumed at task 4')
        d2.shot(str(SHOTS/'6_fortgesetzt.png'))
        d2.press(D.FX,2,10);d2.run(10);combo(d2);d2.run(160)
        combo(d2);d2.run(140)
        end=banner('Prüfung fertig: 4 erledigt, 1 geht nicht. Ausschalten, Testlog hochladen.',0,0xf5,0xf0,0xf0)
        s.assertTrue(wait_banner(d2,0,end,220),'end banner');d2.shot(str(SHOTS/'7_fertig.png'))
        T.drain(d2,120);r2=T.rows(T.csv(d2,2));s.assertEqual([x[1:2]+x[4:7] for x in r2 if x[1].startswith('task_')],
            [['task_list','%08x'%R.fnv(TASKS),'5','4'],['task_start','T4','4','5'],['task_done','T4','4','1'],['task_start','T5','5','5'],
             ['task_done','T5','5','2'],['task_end','','4','1']])
        # the report (read_testlog) over both sessions, as the maintainer uploads them
        tmp=Path(tempfile.mkdtemp());
        try:
            for sess,text,bm in (('0001',log1,bmp1),('0002',T.csv(d2,2),{n:T.read(d2,'Playground/Testlog/0002/'+n) for n in [x[4] for x in r2 if x[1]=='shot']})):
                p=tmp/'Testlog'/sess;p.mkdir(parents=True);(p/'events.csv').write_bytes(text.encode('latin1'))
                for n,b in bm.items():(p/n).write_bytes(b)
            (tmp/'pruefung.txt').write_bytes(TASKS)
            ss,_=R.sessions(tmp);rep=R.task_report(ss,R.parse_tasks(TASKS))
            t={x['id']:x for x in rep['tasks']}
            s.assertEqual(rep['summary'],{'erledigt':4,'geht nicht':1,'abgebrochen':0,'offen':0,'maschinell_abweichend':0})
            s.assertEqual(t['T1']['machine'],'ok');s.assertEqual(t['T1']['photo'],'Testlog/0001/0001_1f.bmp');s.assertIn('Mixer',t['T1']['keys'])
            s.assertEqual(t['T2']['touches'],1);s.assertEqual(t['T2']['machine'],'ok')
            s.assertEqual(t['T3']['result'],'geht nicht');s.assertEqual(t['T3']['photo'],'Testlog/0001/0003_1f.bmp Testlog/0001/0004_1f.bmp');s.assertEqual(t['T4']['machine'],'ok');s.assertEqual(t['T4']['end_page'],'0b')
            s.assertEqual(t['T5']['machine'],'–');s.assertEqual(t['T1']['keys'],['Mixer'],'the closing combination is not counted')
            import io,contextlib;buf=io.StringIO()
            with contextlib.redirect_stdout(buf):R.main([str(tmp)])
            out=buf.getvalue();s.assertIn('== Prüfung: 5 Aufgaben',out);s.assertIn('Claude prüft Foto Testlog/0001/0001_1f.bmp',out);print(out[out.index('== Prüfung'):])
        finally:shutil.rmtree(tmp)
    def test_banner_leaves_no_trace(s):
        """exp3h3 (hardware: the "Foto" hint left a shadow - 1.7.1 does not repaint every region in both buffers): every
        word under the banner is saved and put back. On a page that does not repaint by itself (FX), the photo taken with
        the banner hidden and the screen after switching the Pruefung off equal a full native repaint, pixel for pixel."""
        d=s.boot();d.run(20);d.press(D.FX,2,10);d.run(20)
        s.assertTrue(wait_banner(d,0,banner('1/5  Drücke MIXER'+HINT,3,0xf3,0xf7,0xf2)))
        s.assertEqual([x[1] for x in rows(d) if x[1]=='task_nomem'],[],'the 80 KB for the saved pixels were there')
        combo(d);d.run(100)
        name=[x[4] for x in rows(d) if x[1]=='shot'][0];w,h,img,pal=R.decode_bmp(T.read(d,'Playground/Testlog/0001/'+name))
        d.u.mem_write(S['tst_mode'],bytes(4));d.run(4)   # Pruefung off (as Settings -> Aus): the banner goes
        off=d.screen().copy();d.full_repaint(3);ref=d.screen()
        import numpy as np
        for y in (0,224,396):
            s.assertTrue((off[y:y+32]==ref[y:y+32]).all(),'rows %d..%d after the banner = native repaint'%(y,y+31))
        s.assertTrue((np.frombuffer(b''.join(img),dtype=np.uint8).reshape(480,1280)[0:32]==ref[0:32]).all(),'photo without any banner trace')
    def test_no_task_list(s):
        """Pruefung without pruefung.txt: a red banner says so; the recorder runs as with Taste"""
        d=T.boot(None,extra={'Playground/testmodus.on':b'4'});d.run(20)
        ref=banner('Prüfung: keine Aufgaben (Playground\\pruefung.txt fehlt oder leer)',0,0xf4,0xf0,0xf0)
        s.assertTrue(wait_banner(d,0,ref));combo(d);d.run(100)
        r=rows(d);s.assertIn(['task_list','%08x'%0,'0','1'],[x[1:2]+x[4:7] for x in r if x[1]=='task_list']);s.assertIn('shot',[x[1] for x in r])
    def test_settings_value_and_switch_off(s):
        """Settings Testmodus has "Pruefung" (value 4); switching to Aus takes the banner off"""
        d=s.boot();d.press(D.PROJ);d.run(6);d.footer_tap('Settings');d.run(20)
        reg=d.r(0x300338fc);labels=[d.text(d.r(d.r(reg+0xb9*32+8)+4*i),16) for i in range(d.r(reg+0xb9*32+12))]
        s.assertEqual(labels,['Aus','Taste','Taste+Seite','Taste+10s','Pruefung'])
        s.assertTrue(wait_banner(d,0,banner('1/5  Drücke MIXER'+HINT,3,0xf3,0xf7,0xf2)))
        hk=lambda i:d.r(0x38000028+4*i);s.assertEqual(d.call(hk(3),0xb9,0),1);d.run(10)
        s.assertNotEqual(int(d.screen()[10,5]),0xf3,'banner gone');s.assertEqual(d.r(S['gd']+40),0,'gd.drawn = 0')
    def test_double_combination_is_like_a_single_one(s):
        """"geht nicht" (the combination twice within 2 s) on the 13 base states of the combination scan: the device ends
        exactly where a single combination ends (page, footer, frame buffer, MODEL changed flag); recorder off. (A long
        hold was the first idea: 1.7.1 repeats a held arrow - INST Kit moves the pad, Scenes the scene.)"""
        import combo_scan171 as C
        files={'Projects/Demo/project.xml':D.project([('samtrack','Kit'),('wttrack','Bass')])}
        for n in ('ext.bin','ext_ovl.bin','m7core.bin'):files['Playground/'+n]=(T.OUT/n).read_bytes()
        d=D.Device171((T.OUT/'bento1.bin').read_bytes(),files);d.boot(400);root=d.snapshot()
        st=lambda:(d.page(),tuple(f[0] for f in d.footer()),hashlib.md5(bytes(d.u.mem_read(D.FB,480*1280))).hexdigest()[:10],d.b(D.MODEL+0x4010))
        one=lambda:(d.down(D.RIGHT,6),d.down(D.LEFT,3),d.up(D.LEFT,6),d.up(D.RIGHT,6))
        bad=[]
        for name,path in C.BASES.items():
            d.restore(root)
            for k,v in path:
                if k=='b':d.press(v,2,6)
                else:d.footer_tap(v);d.run(10)
            d.run(10);bs=d.snapshot()
            one();d.run(60);one();d.run(10);twice=st()
            d.restore(bs);one();d.run(91);single=st()   # the same number of frames
            if twice!=single:bad.append((name,single,twice))
        s.assertFalse(bad,bad)
if __name__=='__main__':unittest.main()

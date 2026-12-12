"""p171 s16: run gesture scenarios on ONE firmware in the M4 emulator and record, after every step, the screen (palette
indices), the page and the footer labels. The same scenario file is run on P168 exp52d (device168, the Playground
reference) and on a p171 build (device171); test_gestures171.py compares the two records step by step.
usage: gesture_run171.py 168|171 BUILD_DIR SCENARIOS.json OUT.npz      (BUILD_DIR: p171 full build; 168: exp52d folder)
Step language: a button name (TRACKS LAUNCH SONG MIXER FX PROJ INST SEQ LEFT RIGHT UP DOWN), hold:NAME:frames,
tap:FooterLabel, xy:x:top (short tap), hx:x:top:frames (hold), swipe:x0:top0:x1:top1, sw:x0:top0:x1:top1:frames, turn:enc:detents, burger, wait:frames.
GPL-3.0-or-later."""
import sys,os,json,struct
from pathlib import Path
H=Path(__file__).resolve();sys.path.insert(0,str(H.parents[2]/'eu4_work/integration/port'));sys.path.insert(0,str(H.parent))
import numpy as np
which,build,scen,out=sys.argv[1:5]
if which=='168':
 import device168 as D
 sd=Path(build)/'03_SD_CARD/Playground'
 files={'Projects/Demo/project.xml':D.project([('samtrack','Kit'),('wttrack','Bass')])}
 for n in ('ext.bin','ext_ovl.bin','m7.bin'):files['Playground/'+n]=(sd/n).read_bytes()
 d=D.Device168((Path(build)/'01_TEST_FIRMWARE_EXPERIMENTAL/bento1.bin').read_bytes(),files).boot(400)
elif which=='171tm':   # s17: the Testmodus build with the guided run (mode 4) active, as on the device in exp3j
 sys.path.insert(0,str(H.parent/'testmodus'));import device171 as D,tmdev
 tmdev.OUT=Path(build);pr=os.environ.get('BENTO_PR_TXT');extra={'Playground/pruefung.txt':Path(pr).read_bytes()} if pr else {}
 extra['Playground/testmodus.on']=b'4';d=tmdev.boot(4,extra=extra)
else:
 import device171 as D,test_exp3_171 as T
 T.OUT=Path(build);d=T.boot()
BTN=dict(LEFT=0,UP=1,TRACKS=2,LAUNCH=3,SONG=4,MIXER=5,FX=6,PROJ=7,DOWN=8,RIGHT=9,INST=10,SEQ=11)
def touch(x,top,frames):
 rec=bytearray(0x40);struct.pack_into('<H',rec,0,1);struct.pack_into('<hhB',rec,4,x,480-top,0)
 for _ in range(frames):d.frame(bytes(rec))
def swipe(x0,t0,x1,t1,n=12):
 for k in range(n+1):touch(x0+(x1-x0)*k//n,t0+(t1-t0)*k//n,1)
 d.run(12)
def step(s):
 p=s.split(':')
 if p[0] in BTN:d.press(BTN[p[0]]);d.run(15)
 elif p[0]=='hold':d.down(BTN[p[1]],int(p[2]));d.up(BTN[p[1]],15)
 elif p[0]=='tap':d.footer_tap(s[4:]);d.run(12)
 elif p[0]=='xy':d.tap(int(p[1]),int(p[2]),hold=2,after=12)
 elif p[0]=='hx':d.tap(int(p[1]),int(p[2]),hold=int(p[3]),after=12)
 elif p[0]=='swipe':swipe(*map(int,p[1:5]))
 elif p[0]=='sw':swipe(*map(int,p[1:6]))   # s17: slow swipe, n frames (a finger on the device: 0.5..1 s)
 elif p[0]=='shot':pass   # s17: record the screen only
 elif p[0]=='turn':d.turn(int(p[1]),int(p[2])*12800,frames=15)
 elif p[0]=='burger':d.tap(*D.BURGER);d.run(12)
 elif p[0]=='wait':d.run(int(p[1]))
 else:raise SystemExit('unknown step '+s)
snap=d.snapshot();res={'#pal':np.array(d.palette(),dtype=np.uint8)}
for name,steps in json.loads(Path(scen).read_text()).items():
 d.restore(snap);rec=[]
 for s in steps:
  try:step(s);err=''
  except KeyError as e:err='missing footer %s'%e
  except Exception as e:err='%s: %s'%(type(e).__name__,e)
  rec.append((s,d.page(),'|'.join(f[0] for f in d.footer()),err))
  res['%s#%d'%(name,len(rec)-1)]=d.screen()
  if err:break
 res[name+'#log']=np.array(json.dumps(rec))
np.savez_compressed(out,**res)
print('ok',len(res))

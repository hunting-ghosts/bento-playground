"""RAM survey (docs/ext/DESIGN.md): python3 tools/ext/ram_survey.py IMAGE [BUILD_DIR]. M4 RAM write map over boot + a UI sweep (emulator): RAM painted with a pattern before the native reset; the
ranges that differ afterwards were written by the M4 (or by the harness: its call stacks 3003A000/3003E000)."""
import sys
sys.path.insert(0,sys.argv[2]+'/workspace/eu4_work/integration/port' if len(sys.argv)>2 else '/'.join(__file__.split('/')[:-4])+'/eu4_work/integration/port');import device168 as D
img=open(sys.argv[1],'rb').read()
RANGES=[(0x2404cda0,0x24080000-0x2404cda0),(0x30000000,0x40000),(0x30040000,0x8000),(0x38000000,0x10000)]
PAT=bytes([0xa5,0x5a,0xc3,0x3c])
class P(D.Device168):
  def _hardware(self):
    for a,n in RANGES:self.u.mem_write(a,PAT*(n//4))
    super()._hardware()
TR8=[('samtrack','Kit'),('wttrack','A Long Track Name 0123456789 abcdefgh'),('samtrack','Drums'),('multisamtrack','Keys'),('wttrack','Wave'),('grtrack','Grain'),('slicertrack','Slice'),('looptrack','Loop')]
d=P(img,{'Projects/Demo/project.xml':D.project(TR8),'Projects/Aaa/project.xml':D.project([('samtrack','First Kit'),('wttrack','First Wave')])})
d.boot()
if True:
 for b in (D.TRACKS,D.LAUNCH,D.MIXER,D.FX,D.PROJ,D.INST,D.SEQ):
  for n in range(3):
    d.press(b,2,4)
    for f in [x[0] for x in d.footer()]:
      try:d.footer_tap(f);d.run(3)
      except Exception as e:print('ERR',b,f,str(e)[:120])
 try:
  d.press(D.PROJ);d.footer_tap('Settings');d.run(5);d.load_project(1)
  for b in (D.SEQ,D.INST,D.MIXER):d.press(b);d.turn(0,12800);d.turn(3,-25600);d.tap(400,250)
 except Exception as e:print('ERR2',str(e)[:160])
print("axi_alloc_used=%#x top=%#x"%(d.r(0x30001118),d.r(0x30000050)))
for a,n in RANGES:
  m=bytes(d.u.mem_read(a,n));ref=PAT*(n//4)
  # 256-byte granules
  G=256;runs=[];s=None
  for g in range(0,n,G):
    used=m[g:g+G]!=ref[g:g+G]
    if used:
      if s is not None and s[1]==g:s[1]=g+G
      else:
        if s:runs.append(s)
        s=[g,g+G]
  if s:runs.append(s)
  free=[];prev=0
  for x,y in runs:
    if x>prev:free.append((prev,x))
    prev=y
  if prev<n:free.append((prev,n))
  print('== %08x..%08x'%(a,a+n))
  for x,y in runs:print('  used %08x..%08x %7d'%(a+x,a+y,y-x))
  for x,y in free:print('  FREE %08x..%08x %7d'%(a+x,a+y,y-x))

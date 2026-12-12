"""Emulator helpers for the Testmodus tests (1.7.1 addresses; device171). GPL-3.0-or-later."""
import os,struct,sys
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parents[3]/'eu4_work/integration/port'))
import device171 as D
OUT=Path(os.environ.get('BENTO_TM171','work/tm/full'))
GFX=0x30000eb8
def boot(mode=1,frames=400,project=True,extra=None):
    """A device with the build's SD files, pads.txt "rekorder <mode>" (Testmodus on from boot unless mode is None) and the
    display object's two surfaces = the native surface device171 made for its frame buffer (it draws into one buffer and
    stubs the swap; on the device the driver fills them the same way, 480 x 1280)."""
    files={}
    if project:files['Projects/Demo/project.xml']=D.project([('samtrack','Kit'),('wttrack','Bass')])
    for n in ('ext.bin','ext_ovl.bin','m7core.bin'):
        if (OUT/n).exists():files['Playground/'+n]=(OUT/n).read_bytes()
    if mode is not None:files['Playground/pads.txt']=b'colours 1\r\nrekorder %d\r\n'%mode
    files.update(extra or {})
    d=D.Device171((OUT/'bento1.bin').read_bytes(),files)
    surf=bytes(d.u.mem_read(D.SURF,16))   # exp3h2: the native surface device171 made (08170BC2: addr, u16 w, u16 h, ...)
    for o in (0x78,0x88):d.u.mem_write(GFX+o,surf)
    d.boot(frames);return d
def read(d,path):
    """A file from the emulated card through the firmware's own FatFs (None if f_open fails)."""
    buf=0x20010000;fil=0x20011000;got=0x20011400;dst=0x20012000
    d.u.mem_write(buf,path.replace('/','\\').encode()+b'\0');d.u.mem_write(fil,bytes(0x400))
    if d.call(D.F_OPEN,fil,buf,1):return None
    out=b''
    while True:
        d.w(got,0);r=d.call(D.F_READ,fil,dst,0x4000,got);n=d.r(got)
        if r:break
        out+=bytes(d.u.mem_read(dst,n))
        if n<0x4000:break
    d.call(D.F_CLOSE,fil);return out
def csv(d,session=1):
    t=read(d,'Playground/Testlog/%04d/events.csv'%session)
    return None if t is None else t.decode('latin1')
def rows(text):
    return [l.split(',') for l in text.splitlines() if l and not l.startswith('#')][1:]
def drain(d,frames=60):
    """Run until the recorder's ring is empty (the file thread writes a few KB per pass)."""
    d.run(frames)

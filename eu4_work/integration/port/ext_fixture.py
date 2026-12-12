"""exp54: the SD-card extension (ext.bin + ext_ovl.bin) in a function-level Unicorn fixture (test_integration.Fixture,
test_syncussion_ui.Panel), as the loader leaves it after boot: image at 38000000, loader state "loaded", the SDRAM .bss
zeroed, every overlay image in SDRAM and registered with ovl.c (ovl_img / ovl_len, ovl_state = loaded). Only hook 8 (the
pages) is left in the header copy: the fixtures model no Drummer, Stepper, Settings rows and the rest. So the existing
Track FX and drum synth suites run the page code that moved into the overlays (exp54) through the firmware's real stubs.
The extension's own init (fonts, pads.txt, heap reservation) does not run; the page overlays do not need it.

Used only when FIXTURE_EXT=1 and EXT_BIN (with <stem>_ovl.bin beside it) and EXT_ELF (the ELF build_ext.py kept with
EXT_ELF set) are given. This directory is not translated by make_tree: every address here is a 1.6.8 address.
GPL-3.0-or-later."""
import os,struct,subprocess
from pathlib import Path
from unicorn import UC_HOOK_MEM_WRITE
EXT_BASE=0x38000000;EXT_STATE=0x24048a5c;OVL_AREA=0xc7e00000
def symbols(elf):
 out=subprocess.run(['llvm-readelf','-s','--wide',str(elf)],capture_output=True,text=True,check=True).stdout;s={}
 for l in out.splitlines():
  f=l.split()
  if len(f)>=8 and f[0].endswith(':') and f[0][:-1].isdigit():s.setdefault(f[7],int(f[1],16))
 return s
def wanted():return os.environ.get('FIXTURE_EXT')=='1' and os.environ.get('EXT_BIN') and os.environ.get('EXT_ELF')
def attach(u):
 """Load the extension into Unicorn `u` (when wanted()); returns its symbols or None."""
 if not wanted():return None
 ext=Path(os.environ['EXT_BIN']);img=ext.read_bytes();ovl=(ext.parent/(ext.stem+'_ovl.bin')).read_bytes();s=symbols(os.environ['EXT_ELF'])
 for a,n in ((EXT_BASE,0x10000),(0xc7e00000,0x200000)):
  try:u.mem_map(a,n)
  except Exception:pass   # already mapped
 img=bytearray(img);count=struct.unpack_from('<I',img,32)[0]
 for i in range(count):
  if i!=8:struct.pack_into('<I',img,40+4*i,0)   # only hook 8 (the pages): the fixtures model no Drummer, Stepper, Settings ...
 u.mem_write(EXT_BASE,bytes(img));u.mem_write(EXT_STATE,struct.pack('<I',2))
 lo,hi=s['__xbss_start'],s['__xbss_end'];u.mem_write(lo,bytes(hi-lo))
 u.mem_write(OVL_AREA,ovl);count=struct.unpack_from('<I',ovl,28)[0]
 for i in range(count):
  oid,off,length,_=struct.unpack_from('<4I',ovl,32+16*i)
  u.mem_write(s['ovl_img']+4*oid,struct.pack('<I',OVL_AREA+off));u.mem_write(s['ovl_len']+4*oid,struct.pack('<I',length))
 u.mem_write(s['ovl_state'],struct.pack('<I',1));u.mem_write(s['ovl_cur'],struct.pack('<I',0))
 slot=struct.unpack_from('<I',ovl,20)[0]   # an overlay swap writes code into the slot: drop Unicorn's translated blocks of it
 u.hook_add(UC_HOOK_MEM_WRITE,lambda uc,acc,addr,size,val,ud:uc.ctl_remove_cache(slot,0x38010000),begin=slot,end=slot+3)
 return s

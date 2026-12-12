"""Build \\Playground\\m7.bin (Playground M7 extension, format 1) against one finished 1.6.8 build.

  python3 tools/m7ext/build_m7ext.py --build BUILD_DIR --out m7.bin [--source tools/m7ext/filters.c ...] [--corrupt KIND]

Linked at 00008000 (ITCM) for the Cortex-M7 (hard float), NAT_<address> symbols for the native calls in the sources.
Header (m7ext_api.h): size, sum = rotate-xor of every word with the sum word as 0 (checked by the M7 loader,
port/m7x_audio.cpp), crc = CRC32 of the whole image with the sum and crc words as 0 (checked by the M4, tools/ext/port/m7x.c),
fw_len / fw_crc = length and CRC32 of BUILD_DIR/bento1.bin (the M4 refuses another firmware), bss.
Refuses undefined symbols, images over 11,776 B (the staging area less the muted-pads table), image + bss over 32 KB, entries outside the image.
--corrupt (tests only): sum | crc | fw | magic | entry writes a deliberately wrong file.
m7.bin is a generated file: never in Git; build it from the same build directory as the firmware it goes with.
GPL-3.0-or-later."""
import argparse,re,struct,subprocess,sys,tempfile,zlib
from pathlib import Path
H=Path(__file__).resolve().parent
BASE=0x00008000;MAX=0x2e00;   # exp49c: 2404FF00.. = the muted-pads table (m7ext_api.h M7_MUTES)
ITCM_MAX=0x8000;HOOKS=2;HDR=4*(10+HOOKS+1);CRC_AT=4*(10+HOOKS)
DEFAULT=[H/'filters.c']
def elf_symbols(path):
 out=subprocess.run(['llvm-readelf','-s','--wide',str(path)],capture_output=True,text=True,check=True).stdout;s={}
 for l in out.splitlines():
  f=l.split()
  if len(f)>=8 and f[0].endswith(':') and f[0][:-1].isdigit():s[f[7]]=int(f[1],16)
 return s
def rotsum(img):
 s=0
 for o in range(0,len(img),4):
  w=0 if o==12 else struct.unpack_from('<I',img,o)[0];s=(((s<<1)|(s>>31))&0xffffffff)^w
 return s
def build(build,out,sources=DEFAULT,corrupt=None):
 fw=(build/'bento1.bin').read_bytes();assert len(fw)<=0x081e0000-0x08040000,'not a finished 1.6.8 build'
 tok=set()
 for s in sources:tok|=set(re.findall(r'(?<![A-Za-z0-9_])NFN\((0x[0-9a-fA-F]{8}u?),',Path(s).read_text()))
 with tempfile.TemporaryDirectory() as t:
  t=Path(t);ld=t/'m7.ld'
  ld.write_text(''.join('PROVIDE(NAT_%s = 0x%08x);\n'%(x,int(x.rstrip('uU'),16)|1) for x in sorted(tok))+'INCLUDE "%s"\n'%(H/'m7ext.ld'))
  e=t/'m7.elf';objs=[]
  for i,src in enumerate(sources):
   o=t/('%d.o'%i);objs.append(str(o))
   subprocess.run([sys.executable,'-m','ziglang','cc','-target','thumb-freestanding-eabihf','-mcpu=cortex_m7+fp_armv8d16sp+fpregs+fpregs16+vfp4d16sp',
    '-mfloat-abi=hard','-mfpu=fpv5-sp-d16','-Os','-ffreestanding','-fno-builtin','-fno-stack-protector','-ffunction-sections','-fdata-sections',
    '-nostdlib','-I',str(H),'-c',str(src),'-o',str(o)],check=True)
  subprocess.run(['ld.lld','--gc-sections','--entry=m7_header','-u','m7_header','--script='+str(ld),*objs,'-o',str(e)],check=True)
  sym=elf_symbols(e);b=t/'m7.raw'
  subprocess.run(['llvm-objcopy','-O','binary','--only-section=.header','--only-section=.text','--only-section=.data',str(e),str(b)],check=True)
  img=bytearray(b.read_bytes())
 assert sym['m7_header']==BASE,'header must be first'
 end=sym['__m7_end']-BASE;bss=sym['__m7_bss_end']-sym['__m7_end']
 assert len(img)<=end,(len(img),end);img+=bytes(end-len(img))
 assert end<=MAX and end+bss<=ITCM_MAX,('M7 extension too big',end,bss)
 magic,fmt,_,_,_,_,load,_,count=struct.unpack_from('<9I',img,0)
 assert magic==0x374d4750 and fmt==1 and load==BASE and count==HOOKS
 for i in range(count+1):
  f=struct.unpack_from('<I',img,36+4*i)[0]
  assert f==0 or (f&1 and BASE+HDR<=f-1<BASE+end),('entry outside the image',i,hex(f))
 struct.pack_into('<I',img,8,end);struct.pack_into('<II',img,16,len(fw),zlib.crc32(fw)^(1 if corrupt=='fw' else 0));struct.pack_into('<I',img,28,bss)
 if corrupt=='entry':struct.pack_into('<I',img,40,BASE+end+1)
 if corrupt=='magic':img[0]^=1
 # crc over the image with the sum and crc words as 0; then the sum over the image with the sum word as 0
 struct.pack_into('<I',img,12,0);struct.pack_into('<I',img,CRC_AT,0)
 struct.pack_into('<I',img,CRC_AT,zlib.crc32(bytes(img))^(1 if corrupt=='crc' else 0))
 struct.pack_into('<I',img,12,rotsum(img)^(1 if corrupt=='sum' else 0))
 out.write_bytes(bytes(img))
 return dict(size=end,bss=bss,fw_len=len(fw),fw_crc=zlib.crc32(fw),sum=struct.unpack_from('<I',img,12)[0],symbols=sym)
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--build',type=Path,required=True);p.add_argument('--out',type=Path,required=True)
 p.add_argument('--source',action='append',type=Path);p.add_argument('--corrupt',choices=['sum','crc','fw','magic','entry'])
 a=p.parse_args();r=build(a.build,a.out,a.source or DEFAULT,a.corrupt)
 print('m7.bin %d bytes (+%d bss), linked against bento1.bin %d bytes crc %08x'%(r['size'],r['bss'],r['fw_len'],r['fw_crc']))

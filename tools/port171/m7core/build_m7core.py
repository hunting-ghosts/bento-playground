"""Build \\Playground\\m7core.bin (Playground M7 core, format 2) against one finished 1.7.1 image.

  python3 tools/port171/m7core/build_m7core.py --image bento1.bin --out m7core.bin [--source a.c ...] [--corrupt KIND]

Linked at C1000000 (the M7 CODE region, m7core_api.h) for the Cortex-M7 (hard float); NAT_<address> symbols for the
native calls (NFN) in the sources. Sections named .itcm* go to ITCM 00008000 (stored after .data, copied by the loader).
Header: size, sum = rotate-xor of every word with the sum word as 0 (M7 loader), crc = CRC32 of the image with the sum and
crc words as 0 (M4), fw_len / fw_crc = length and CRC32 of the application image (the M4 refuses another firmware), bss,
itcm_off / itcm_size. Refuses undefined symbols, image + bss over 128 KB, ITCM over 32 KB, entries outside the image.
--corrupt (tests only): sum | crc | fw | magic | entry | init writes a deliberately wrong file.
m7core.bin is a generated file: never in Git; build it from the same image it goes with. GPL-3.0-or-later."""
import argparse,os,re,shutil,struct,subprocess,sys,tempfile,zlib
from pathlib import Path
H=Path(__file__).resolve().parent;sys.path.insert(0,str(H))
LOAD=0xc1000000;REGION=0x20000;ITCM=0x8000;ITCM_MAX=0x8000;HW=13;CRC_AT=4*12
DEFAULT=[H/'probe.c']
CFLAGS=['-target','thumb-freestanding-eabihf','-mcpu=cortex_m7+fp_armv8d16sp+fpregs+fpregs16+vfp4d16sp','-mfloat-abi=hard',
 '-mfpu=fpv5-sp-d16','-Os','-ffreestanding','-fno-builtin','-fno-stack-protector','-ffunction-sections','-fdata-sections','-nostdlib']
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
def movw_movt(img):
 """constants built with movw/movt pairs (the M7 build uses them instead of literal pools)"""
 import capstone
 md=capstone.Cs(capstone.CS_ARCH_ARM,capstone.CS_MODE_THUMB|capstone.CS_MODE_MCLASS);md.skipdata=True;lo={};out=[]
 for i in md.disasm(bytes(img),LOAD):
  if i.mnemonic in ('movw','movt') and '#' in i.op_str:
   r,v=i.op_str.split(',')[0],int(i.op_str.split('#')[1],0)&0xffff
   if i.mnemonic=='movw':lo[r]=v
   elif r in lo:out.append((i.address,(v<<16)|lo.pop(r)))
 return out
def code_halfwords(img,lo,hi):
 """offsets (from LOAD) of the halfwords in .text [lo, hi) that a linear Thumb sweep decodes as instructions. The M7
 build has no literal pools (constants are movw/movt, checked by movw_movt); header, .data and .itcm are never exempt."""
 import capstone
 md=capstone.Cs(capstone.CS_ARCH_ARM,capstone.CS_MODE_THUMB|capstone.CS_MODE_MCLASS);md.skipdata=True;out=set()
 for i in md.disasm(bytes(img[lo-LOAD:hi-LOAD]),lo):
  if i.mnemonic!='.byte':out.update(range(i.address-LOAD,i.address-LOAD+i.size,2))
 return out
ADDR=re.compile(r'0x([0-9a-fA-F]{8})(u?)\b')
def translate(src,tmp):
 """Sources from tools/m7ext (1.6.8 addresses): every 8-digit hex token must be in maps171.MAPS[name] (replaced) or
 maps171.KEEP; anything else refuses the build. Other sources (written for 1.7.1) are used as they are."""
 src=Path(src)
 if src.parent.name!='m7ext':return src
 import maps171
 m=maps171.MAPS.get(src.name);assert m is not None,('no verified 1.7.1 table for',src.name)
 bad=[]
 def sub(x):
  v=int(x[1],16)
  if v in m:return '0x%08x%s'%(m[v],x[2])
  if v in maps171.KEEP:return x[0]
  bad.append(x[0]);return x[0]
 text=ADDR.sub(sub,src.read_text());assert not bad,('untranslated addresses in',src.name,sorted(set(bad)))
 out=tmp/('p171_'+src.name);out.write_text(text);return out
CXXFLAGS=['-std=c++17','-fno-exceptions','-fno-rtti','-nostdlib++','-fno-threadsafe-statics']
def gen_header(t):
 """--multi: the header with every hook of m7core171.HOOKS as a weak m7h_<name> (0 = stays stock) and one init that
 runs all M7C_INIT functions in link order"""
 sys.path.insert(0,str(H.parent));import m7core171
 idx,_=m7core171.hook_table();names=sorted(idx,key=idx.get)
 c=['#include "m7core_api.h"']+['extern void m7h_%s(void) __attribute__((weak));'%n for n in names]+[
  'extern u32 (*const __m7init_start[])(void),(*const __m7init_end[])(void);',
  'static u32 m7c_init_all(void){for(u32 (*const *f)(void)=__m7init_start;f<__m7init_end;f++)if((*f)())return 1;return 0;}',
  '__attribute__((section(".m7_header"),used)) const struct {u32 w[M7C_HDR_WORDS];void *hooks[%d];} m7_header='%len(names),
  ' {{M7C_MAGIC,M7C_FORMAT,0,0,0,0,M7C_LOAD,0,%d,(u32)m7c_init_all,0,0,0},{%s}};'%(len(names),','.join('(void*)m7h_%s'%n for n in names))]
 f=t/'m7c_hdr.c';f.write_text('\n'.join(c)+'\n');return f
APISYMS=H/'apisyms'
def stage(t,sources,includes,tree):
 """copy the top-level source files of every tree directory a module uses to t/stage (same relative layout) and lay
 m7core/apisyms/*.h over each copy: the 1.6.x build-generated *_api.h (fixed cave addresses) become link-time symbols"""
 tree=Path(tree).resolve();dirs=set()
 for p in list(sources)+list(includes):
  p=Path(p).resolve()
  if str(p).startswith(str(tree)+'/'):dirs.add(p if p.is_dir() else p.parent)
 for d in dirs:
  dst=t/'stage'/d.relative_to(tree);dst.mkdir(parents=True,exist_ok=True)
  for f in d.iterdir():
   if f.is_file() and f.suffix in ('.h','.hpp','.c','.cpp','.inc',''):(dst/f.name).write_bytes(f.read_bytes())
   elif f.is_dir() and not (dst/f.name).exists():(dst/f.name).symlink_to(f)   # relative includes into subdirectories
  for f in APISYMS.glob('*.h'):(dst/f.name).write_bytes(f.read_bytes())
 m=lambda p:(t/'stage'/Path(p).resolve().relative_to(tree)) if str(Path(p).resolve()).startswith(str(tree)+'/') else Path(p)
 return [m(x) for x in sources],[m(x) for x in includes]
def build(image,out,sources=DEFAULT,corrupt=None,multi=False,includes=(),defines=(),tree=None,allow_caves=False,per=None):
 """multi: several modules (generated header, M7C_HOOK / M7C_INIT); includes / defines: extra -I / -D for every source
 (.cpp sources are compiled as C++17 without exceptions/RTTI)"""
 fw=Path(image).read_bytes();assert len(fw)<=0x081e0000-0x08040000,'not an application image'
 with tempfile.TemporaryDirectory() as t:
  t=Path(t);ld=t/'m7.ld'
  if per:
   allinc=list(dict.fromkeys(i for v in per.values() for i in v[0]))
   srcmap=dict(zip(sources,stage(t,sources,allinc,tree)[0])) if tree else dict(zip(sources,sources))
   _,stinc=stage(t,[],allinc,tree) if tree else (None,allinc);imap=dict(zip(allinc,stinc))
   per={str(srcmap[k]):([imap[i] for i in v[0]],v[1],*v[2:]) for k,v in per.items()};sources=[srcmap[x] for x in sources]
  elif tree:sources,includes=stage(t,sources,includes,tree)
  pre=list(sources);sources=[translate(s,t) for s in sources]
  if per:per.update({str(n):per[str(o)] for o,n in zip(pre,sources) if str(o) in per and str(n)!=str(o)})   # cpu3: translated m7ext sources keep their module's flags (filters itcm=True was silently ignored)
  if multi:sources=[gen_header(t)]+sources
  tok=set()
  for s in sources:tok|=set(re.findall(r'(?<![A-Za-z0-9_])NFN\((0x[0-9a-fA-F]{8}u?),',Path(s).read_text()))
  sys.path.insert(0,str(H.parent));import m7core171
  _,rs,_=m7core171.resident_of(fw)   # resident part of THIS image (matched byte for byte): stock replays the modules may call
  res=''.join('PROVIDE(RES_%s = %#x);\n'%(n,rs[n]|1) for n in m7core171.REPLAYS)
  ld.write_text(res+''.join('PROVIDE(NAT_%s = 0x%08x);\n'%(x,int(x.rstrip('uU'),16)|1) for x in sorted(tok))+'INCLUDE "%s"\n'%(H/'m7core.ld'))
  e=t/'m7.elf';objs=[]
  for i,src in enumerate(sources):
   o=t/('%d.o'%i);objs.append(str(o))
   cxx=str(src).endswith('.cpp')
   inc_i,def_i,*prv=per.get(str(src),([],[])) if per else (includes,defines)
   extra=(['-DM7C_MULTI'] if multi else [])+['-D'+d for d in def_i]+sum((['-I',str(i)] for i in inc_i),[])
   hot=((len(prv)>1 and prv[1]) or (os.environ.get('M7CORE_ITCM_ALL') and not str(src).endswith(('rt.c','mprof.c')))) and not os.environ.get('M7CORE_NO_ITCM')   # ITCM_ALL: tests (Unicorn identity check)   # cpu1: modules.py itcm=True - code into ITCM 00008000
   # out-of-range calls (ITCM <-> SDRAM / flash) get lld range-extension thunks; calls inside ITCM stay direct BL
   opt=[f for n,f in (x.split('=',1) for x in (os.environ.get('M7CORE_OPT') or '').split(',') if '=' in x) if Path(str(src)).name==n]   # cpu1 experiments: M7CORE_OPT=ladder.c=-O2
   subprocess.run([sys.executable,'-m','ziglang','c++' if cxx else 'cc',*CFLAGS,*opt,*(CXXFLAGS if cxx else []),'-I',str(H),*extra,'-c',str(src),'-o',str(o)],check=True)
   if hot:
    secs=re.findall(r'\]\s+(\.text\S*)\s',subprocess.run(['llvm-readelf','-S','--wide',str(o)],capture_output=True,text=True,check=True).stdout)
    cold=set(getattr(__import__('modules'),'MODULES',{}).get(prv[0][0] if prv else '',{}).get('cold',[]))   # cpu4: cold entries of an ITCM module stay in SDRAM
    secs=[x for x in secs if x[len('.text.'):] not in cold]
    if secs:subprocess.run(['llvm-objcopy',*sum((['--rename-section','%s=.itcm%s'%(x,x)] for x in secs),[]),str(o)],check=True)
   if prv and prv[0][1]:   # module-private runtime names (modules.py 'private')
    subprocess.run(['llvm-objcopy',*sum((['--redefine-sym','%s=%s__%s'%(x,prv[0][0],x)] for x in prv[0][1]),[]),str(o)],check=True)
  subprocess.run(['ld.lld','--gc-sections','--no-undefined','--entry=m7_header','-u','m7_header','--script='+str(ld),*objs,'-o',str(e)],check=True)
  sym=elf_symbols(e);b=t/'m7.raw'
  sh=subprocess.run(['llvm-readelf','-S','--wide',str(e)],capture_output=True,text=True,check=True).stdout
  known={'.header','.text','.data','.itcm','.bss'}
  text_range=(LOAD,LOAD)
  for l in sh.splitlines():
   f=l.replace('[',' ').replace(']',' ').split()
   if len(f)>5 and f[1]=='.text':text_range=(int(f[3],16),int(f[3],16)+int(f[5],16))
   if len(f)>6 and f[1].startswith('.') and 'A' in (f[7] if len(f)>7 else '') and f[1] not in known:raise AssertionError(('unplaced allocated section',f[1]))
  subprocess.run(['llvm-objcopy','-O','binary','--only-section=.header','--only-section=.text','--only-section=.data','--only-section=.itcm',str(e),str(b)],check=True)
  img=bytearray(b.read_bytes())
  if os.environ.get('M7CORE_KEEP_ELF'):shutil.copy(e,os.environ['M7CORE_KEEP_ELF'])   # crash mapping (pc in C10xxxxx)
 assert sym['m7_header']==LOAD,'header must be first'
 # 1.6.x Playground code lived at fixed bank-1 cave addresses (080CF000..080DF000): on 1.7.1 those bytes are stock code
 # (or free). A module that still calls or reads such an address must be converted to a symbol first (apisyms/, mods/).
 # p171 s17: a word made of two instruction halfwords is no literal (exp3k: `add.w r8,r1,#0xc` = 080CF101 in mel_send_mix)
 code=code_halfwords(img,*text_range)
 caves=[(o,struct.unpack_from('<I',img,o)[0]) for o in range(0,len(img)-3,4) if 0x080cf000<=struct.unpack_from('<I',img,o)[0]<0x080df000 and not (o in code and o+2 in code)]
 caves+=[(a-LOAD,v) for a,v in movw_movt(img) if 0x080cf000<=v<0x080df000]
 assert allow_caves or not caves,('fixed 1.6.x cave address in the module image (convert to a symbol)',[(hex(LOAD+o),hex(v)) for o,v in caves][:12])
 end=sym['__m7_end']-LOAD;bss=sym['__m7_bss_end']-sym['__m7_end'];isz=sym['__itcm_size'];ioff=sym['__itcm_lma']-LOAD if isz else 0
 assert len(img)<=end,(len(img),end);img+=bytes(end-len(img))
 assert end+bss<=REGION and isz<=ITCM_MAX,('M7 core too big',end,bss,isz)
 magic,fmt,_,_,_,_,load,_,count=struct.unpack_from('<9I',img,0)
 assert magic==0x374d4750 and fmt==2 and load==LOAD
 hdr=4*(HW+count)
 def inside(f):return f==0 or (f&1 and (LOAD+hdr<=f-1<LOAD+end or (isz and ITCM<=f-1<ITCM+isz)))
 for i in [9]+list(range(HW,HW+count)):
  f=struct.unpack_from('<I',img,4*i)[0];assert inside(f),('entry outside the image',i,hex(f))
 struct.pack_into('<I',img,8,end);struct.pack_into('<II',img,16,len(fw),zlib.crc32(fw)^(1 if corrupt=='fw' else 0))
 struct.pack_into('<I',img,28,bss);struct.pack_into('<II',img,40,ioff,isz)
 if corrupt=='entry':struct.pack_into('<I',img,4*HW,LOAD+end+1)
 if corrupt=='init':struct.pack_into('<I',img,36,LOAD+hdr)    # even address: not Thumb
 if corrupt=='magic':img[0]^=1
 struct.pack_into('<I',img,12,0);struct.pack_into('<I',img,CRC_AT,0)
 struct.pack_into('<I',img,CRC_AT,zlib.crc32(bytes(img))^(1 if corrupt=='crc' else 0))
 struct.pack_into('<I',img,12,rotsum(img)^(1 if corrupt=='sum' else 0))
 Path(out).write_bytes(bytes(img))
 return dict(size=end,bss=bss,itcm=isz,itcm_off=ioff,count=count,fw_len=len(fw),fw_crc=zlib.crc32(fw),sum=struct.unpack_from('<I',img,12)[0],symbols=sym)
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--image',required=True);p.add_argument('--out',required=True)
 p.add_argument('--source',action='append',type=Path);p.add_argument('--corrupt',choices=['sum','crc','fw','magic','entry','init'])
 p.add_argument('--multi',action='store_true');p.add_argument('--tree');p.add_argument('--module',action='append',default=[]);p.add_argument('-I',dest='inc',action='append',default=[]);p.add_argument('-D',dest='defs',action='append',default=[])
 a=p.parse_args()
 if a.module:
  import modules;src,per=modules.resolve_per(a.module,a.tree);r=build(a.image,a.out,src,a.corrupt,True,tree=a.tree,per=per)
 else:r=build(a.image,a.out,a.source or DEFAULT,a.corrupt,a.multi,a.inc,a.defs)
 print('m7core.bin %d bytes (+%d bss, ITCM %d), %d hooks, linked against image %d bytes crc %08x'%(r['size'],r['bss'],r['itcm'],r['count'],r['fw_len'],r['fw_crc']))

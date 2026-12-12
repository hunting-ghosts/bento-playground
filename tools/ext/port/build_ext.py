"""Build \\Playground\\ext.bin (Playground extension, format 1) against one finished 1.6.8 build.

  python3 tools/ext/port/build_ext.py --build BUILD_DIR --out ext.bin [--source tools/ext/port/playground.c ...] (default playground.c; proof.c = the exp24ext proof) [--corrupt KIND]

BUILD_DIR is a build_g3.py output of the 1.6.8 tree (bento1.bin, workspace/eu4_work/integration/ui.elf). The image is
linked at 38000000 with the firmware's ui.elf symbols (--just-symbols) and NAT_<address> symbols for the native calls
in the sources; header fields: size, CRC32 of bytes 16..size, fw_len/fw_crc = length and CRC32 of BUILD_DIR/bento1.bin,
bss. Refuses undefined symbols, images over 64 KB (with bss), and entries outside the image.
--corrupt (tests only): crc | fw | magic | oversize writes a deliberately wrong file.
"""
import argparse,os,re,struct,subprocess,sys,tempfile,zlib
from pathlib import Path
H=Path(__file__).resolve().parent
LTO=os.environ.get('EXT_LTO','1')=='1'
# p171 s17 (space: 12 B resident left): the LTO machine outliner folds repeated instruction runs of the resident code into
# shared resident helpers (-768 B resident on exp3j; overlays unchanged - their code keeps its own sections). Default on
# for the 1.7.1 port only (EXT_FW171), off for the 1.6.x line (byte-identical there); EXT_OUTLINE=0/1 overrides.
OUTLINE='always' if os.environ.get('EXT_OUTLINE','1' if 'EXT_FW171' in os.environ.get('EXT_DEFINES','').split() else '0')=='1' else 'never'
DEFS=['-D'+d for d in os.environ.get('EXT_DEFINES','').split()]+(['-DEXT_CHORD_OVL=1'] if os.environ.get('EXT_CHORD_OVL')=='1' else [])   # p171: EXT_DEFINES='M7X_CORE' (m7core.bin loader, M7CORE.md)   # exp38: link-time optimisation (zig's own lld for its bitcode)
BASE=0x38000000;MAX=0x10000-16;HDR=0x24 # exp28: 3800FFF0.. stays outside (Undo gate word, port/ext_ui.c)
PAGES={'trackfx.c','drumsyn.c','chordedit.c'}   # p171 session 9: + the chord editor (OVL_CHD)   # exp54: page code moved out of the image, compiled with the build's own headers (below)
DEFAULT=[H/'playground.c',H/'m7x.c',H/'drummer_view.c',H/'seqview.c',H/'aeabi.c',H.parents[1]/'drummer/engine/drummer.c',H/'slope.c',H/'fonts.c',H/'clip_claim.c',H/'berlin_view.c',H/'fxpic.c',H/'eucview.c',H/'msteps.c',H/'chordview.c',H/'arrange.c',H/'msdash.c',H/'trackfx.c',H/'drumsyn.c',H/'nav2.c',H/'mprof.c',H/'ovl.c'] # exp39: fxpic.c back and ovl.c - FX pictures and Stepper's view code are code overlays (ext_ovl.bin); exp28; exp30 seqview.c; exp36 m7x.c, slope.c; exp37 fonts.c, clip_claim.c; exp38 berlin_view.c (Stepper v2; fits since the .bss moved to SDRAM) and fxpic.c OUT of the default set (FX view pictures, 4.8 KB: maintainer decision pending; --fxpic builds the other variant: FX pictures instead of Stepper)
if 'TESTMODUS' in os.environ.get('EXT_DEFINES','').split():DEFAULT.insert(DEFAULT.index(H/'ovl.c'),H.parents[1]/'port171/testmodus/rec.c')   # p171 Testmodus (1.7.1 addresses, not translated)
if os.environ.get('EXT_CHORD_OVL')=='1':DEFAULT.insert(DEFAULT.index(H/'chordview.c')+1,H/'chordedit.c')   # p171 session 9: the chord editor in OVL_CHD (firmware built with BENTO_CHORD_OVL)
def elf_symbols(path):
 out=subprocess.run(['llvm-readelf','-s','--wide',str(path)],capture_output=True,text=True,check=True).stdout;s={}
 for l in out.splitlines():
  f=l.split()
  if len(f)>=8 and f[0].endswith(':') and f[0][:-1].isdigit():s[f[7]]=int(f[1],16)
 return s
SLOT_END=0x3800FFF0
# exp39: overlay code calls out as long calls (target("long-calls") on the overlay regions of the sources): lld would
# otherwise share a long-branch thunk placed in one overlay with the others (same addresses); check_slot_refs refuses
# any thunk in the slot and any branch from an overlay past its own end
OVL={'.ovl_fx':1,'.ovl_stp':2,'.ovl_drm':3,'.ovl_euc':4,'.ovl_chd':5,'.ovl_arr':6,'.ovl_arp':7,'.ovl_msd':8,'.ovl_mst':9,'.ovl_tfx':10,'.ovl_dsy':11,'.ovl_tst':12,'.ovl_nav':13}   # section -> overlay id (ovl.h)
SLOTSECS=dict(OVL,**{'.ovl_boot':0})   # p171 Testmodus: + the boot-only code, part of ext.bin itself (loaded with it, run once by init)
ENTRIES={'.ovl_fx':{'fx_picture','pg_rows_o','pg_get_o','pg_set_o','slope_paint_o','tst_strings_o'},'.ovl_stp':{'draw','hw','touch','pads','lights','menu','event','ctext','frame','cclear','hdr_tap'},'.ovl_drm':{'draw_all','ctext','rframe','cclear','hw','touch','menu','drum_header_o'},'.ovl_euc':{'euc_draw','euc_row','seq_header_o','seq_event_o','nr_tick_o','seq_grid_o'},'.ovl_mst':{'mst_draw','mst_tick','mst_touch','mst_hw_o','mst_pad_o'},'.ovl_chd':{'ced_o','cv_draw','cv_tick','cv_touch','cv_pg_header','cv_pg_hw','cv_pg_toggle'},'.ovl_arr':{'arr_tick_o','arr_hw_o','arr_lights_o'},'.ovl_arp':{'arr_paint_o'},'.ovl_msd':{'msd_o','sqb_o'},'.ovl_tfx':{'tfx_o'},'.ovl_nav':{'nav2_o'},'.ovl_dsy':{'dsy_o'},'.ovl_tst':{'tst_frame_o'},'.ovl_boot':{'init'}}  # resident code may reach only these (after ovl_use)
def sections(path):
 out=subprocess.run(['llvm-readelf','-S','--wide',str(path)],capture_output=True,text=True,check=True).stdout;r={}
 for l in out.splitlines():
  m=re.match(r'\s*\[\s*\d+\]\s+(\S+)\s+\S+\s+([0-9a-f]+)\s+[0-9a-f]+\s+([0-9a-f]+)',l)
  if m:r[m.group(1)]=(int(m.group(2),16),int(m.group(3),16))
 return r
def check_slot_refs(e,sym,slot,img):
 """exp39: every reference from the resident part into the slot must be an overlay entry function (the source calls
 those only after ovl_use): branches, literal-pool loads and movw/movt pairs in the disassembly, and the words of every
 data object (pointer tables such as ClaimGfx)."""
 ok={}
 for names in ENTRIES.values():
  for n,a in sym.items():
   if n.split('.')[0] in names and slot<=a<SLOT_END:ok[a&~1]=n
 word=lambda a:struct.unpack_from('<I',img,a-BASE)[0] if BASE<=a<BASE+len(img)-3 else None
 bad=[];into=lambda v:v is not None and slot<=v<SLOT_END and (v&~1) not in ok
 dis=subprocess.run(['llvm-objdump','-d','--no-show-raw-insn','-j','.text','-j','.header',str(e)],capture_output=True,text=True,check=True).stdout
 lo={}
 for l in dis.splitlines():
  m=re.search(r'\b(bl|blx|b|b\.w|b\.?[a-z]{2}(?:\.w)?)\s+0x([0-9a-f]+)',l)
  if m and into(int(m.group(2),16)):bad.append(l.strip())
  m=re.search(r'\bldr(?:\.w)?\s+(\w+),\s*\[pc.*@\s*0x([0-9a-f]+)',l)
  if m and into(word(int(m.group(2),16))):bad.append(l.strip())
  m=re.search(r'\bmovw\s+(\w+),\s*#0x([0-9a-f]+)',l)
  if m:lo[m.group(1)]=int(m.group(2),16)
  m=re.search(r'\bmovt\s+(\w+),\s*#0x([0-9a-f]+)',l)
  if m and m.group(1) in lo and into(int(m.group(2),16)<<16|lo[m.group(1)]):bad.append(l.strip())
 out=subprocess.run(['llvm-readelf','-s','--wide',str(e)],capture_output=True,text=True,check=True).stdout
 for l in out.splitlines():
  f=l.split()
  if len(f)>=8 and f[3]=='OBJECT':
   a,n=int(f[1],16),int(f[2])
   if a>=slot:continue   # p171 Pruefung: an object of an overlay or of the boot code (they share the slot addresses; img holds
                         # the boot bytes there, not this object) - overlays are checked by their relocations below
   for o in range(a,a+n-3,4):
    if into(word(o)):bad.append('%s+%d = %08x'%(f[7],o-a,word(o)))
 for n,a in sym.items():
  if 'Thunk' in n and slot<=a<SLOT_END:bad.append('thunk in the slot: '+n)
 for sec in SLOTSECS:   # an overlay may branch only inside itself or out of the slot
  d=subprocess.run(['llvm-objdump','-d','--no-show-raw-insn','-j',sec,str(e)],capture_output=True,text=True,check=True).stdout
  hi=slot+sections(e).get(sec,(0,0))[1]
  for l in d.splitlines():
   m=re.search(r'\b(bl|blx|b|b\.w|b\.?[a-z]{2}(?:\.w)?)\s+0x([0-9a-f]+)',l)
   if m and hi<=int(m.group(2),16)<SLOT_END:bad.append(sec+': '+l.strip())
 # exp45 (exp44 hardware crash): LTO kept one copy of identical tables of two overlays, so overlay A read overlay B's data.
 # The overlays share their addresses, so this is checked on the link's relocations (--emit-relocs): every relocation in an
 # overlay section whose target symbol lies in the slot must name a symbol of that same section.
 hdr=subprocess.run(['llvm-readelf','-S','--wide',str(e)],capture_output=True,text=True,check=True).stdout
 idx={m.group(2):m.group(1) for m in re.finditer(r'\[\s*(\d+)\]\s+(\S+)',hdr)}
 syms=subprocess.run(['llvm-readelf','-s','--wide',str(e)],capture_output=True,text=True,check=True).stdout;ndx={}
 for l in syms.splitlines():
  f=l.split()
  if len(f)>=8 and f[6].isdigit():ndx.setdefault(f[7],set()).add(f[6])
 rel=subprocess.run(['llvm-readelf','-r','--wide',str(e)],capture_output=True,text=True,check=True).stdout;cur=None;nrel=0
 for l in rel.splitlines():
  m=re.match(r"Relocation section '\.rel\.?a?(\.ovl_\w+)'",l)
  if l.startswith('Relocation section'):cur=m.group(1) if m else None;continue
  f=l.split()
  if not cur or len(f)<5 or not re.match(r'^[0-9a-f]{8}$',f[3]):continue
  v=int(f[3],16)&~1;name=f[4];nrel+=1
  if slot<=v<SLOT_END and idx.get(cur) not in ndx.get(name,{idx.get(name,'?')}) and name!=cur:bad.append('%s uses %s (%08x) of another overlay'%(cur,name,v))
 assert nrel,'no overlay relocations (--emit-relocs missing?)'
 assert not bad,('resident references into the overlay slot that are not overlay entries',bad[:8])
 return ok
def build(build,out,sources,corrupt=None):
 fw=(build/'bento1.bin').read_bytes();ui=build/'workspace/eu4_work/integration/ui.elf'
 assert len(fw)<=0x081e0000-0x08040000 and ui.exists(),'not a finished 1.6.8 build'
 tok=set()
 # exp54: the page sources (PAGES) are compiled without LTO and with long calls, so ext.ld can put ALL of their code and
 # constant data (string literals and the headers' helpers included) into their overlay by object name, and no call of
 # theirs needs a range thunk. They are 1.6.8 firmware code: they include the build's translated headers (eu4_work/integration
 # and eu4_work/drums of BUILD_DIR/workspace) with the firmware's own defines, so structure layouts and native addresses are
 # exactly the linked image's; their headers' NFN calls need NAT_ symbols too
 inc=[build/'workspace/eu4_work/integration',build/'workspace/eu4_work/drums',build/'workspace/chord_work']
 page_flags=[f for d in inc for f in ('-I',str(d))]+['-mlong-calls','-DBENTO_NATIVE_SYMBOLS=1','-DBENTO_SYNCUSSION=1','-DBENTO_UI_SHARED_WEAK=1','-DBENTO_STOCK_INST=1','-DBENTO_MINIMAL_BANK=1','-Wno-unused-function','-Wno-unused-const-variable']
 scan=[Path(s) for s in sources]+([build/'workspace/chord_work'/'device.c',build/'workspace/chord_work'/'native_insert.c'] if any(Path(s).name=='chordedit.c' for s in sources) else [])+([h for d in inc for h in d.glob('*.h')] if any(Path(s).name in PAGES for s in sources) else [])
 for s in scan:tok|=set(re.findall(r'(?<![A-Za-z0-9_])NFN\((0x[0-9a-fA-F]{8}u?),',Path(s).read_text(errors='replace')))
 with tempfile.TemporaryDirectory() as t:
  t=Path(t);ld=t/'ext.ld'
  def link(slot):
   ld.write_text(''.join('PROVIDE(NAT_%s = 0x%08x);\n'%(x,int(x.rstrip('uU'),16)|1) for x in sorted(tok))+'__slot = 0x%08x;\n__slot_end = 0x%08x;\n'%(slot,SLOT_END if slot<SLOT_END else slot+0x10000)+'INCLUDE "%s"\n'%(H/'ext.ld'))
   subprocess.run(([sys.executable,'-m','ziglang','ld.lld','--lto-O2','-mllvm','-enable-machine-outliner='+OUTLINE] if LTO else ['ld.lld'])+['--gc-sections','--no-check-sections','--emit-relocs','--entry=ext_header','-u','ext_header','--just-symbols='+str(ui),'--script='+str(ld),*objs,'-o',str(e)],check=True)
   return sections(e)
  e=t/'ext.elf'
  objs=[]
  for i,src in enumerate(sources):
   o=t/('%d_%s.o'%(i,src.stem));objs.append(str(o))   # exp54: the page objects are placed by name (ext.ld: *_trackfx.o, *_drumsyn.o)
   subprocess.run([sys.executable,'-m','ziglang','cc','-target','thumb-freestanding-eabi','-mcpu=cortex_m4','-mfloat-abi=soft','-Oz',*(['-flto'] if LTO and src.name!='aeabi.c' and src.name not in PAGES else []),
    '-ffreestanding','-fno-builtin','-fno-stack-protector','-ffunction-sections','-fdata-sections','-nostdlib',*DEFS,'-I',str(H),'-I',str(H.parents[1]/'drummer/engine'),*(page_flags if src.name in PAGES else []),'-c',str(src),'-o',str(o)],check=True)
  sec=link(0x38100000)   # exp39: first pass (slot out of the way) measures the overlays, the second links them at the final slot
  need=(max([sec.get(n,(0,0))[1] for n in SLOTSECS]+[0])+15)&~15
  if os.environ.get('EXT_ELF1'):Path(os.environ['EXT_ELF1']).write_bytes(e.read_bytes())
  print('pass 1: resident %d B, overlays %s'%(elf_symbols(e)['__ext_end']-BASE,{n:sec.get(n,(0,0))[1] for n in SLOTSECS}),file=sys.stderr)
  slot=SLOT_END-need;sec=link(slot)
  assert all(sec.get(n,(slot,0))[0]==slot and sec.get(n,(0,0))[1]<=need for n in SLOTSECS),('overlay sizes moved',sec)
  sym=elf_symbols(e);b=t/'ext.raw'
  ovls={}
  for n,i in OVL.items():
   if sec.get(n,(0,0))[1]:
    ob=t/('%d.ovl'%i);subprocess.run(['llvm-objcopy','-O','binary','--only-section='+n,str(e),str(ob)],check=True);ovls[i]=ob.read_bytes()
  if os.environ.get('EXT_ELF'):Path(os.environ['EXT_ELF']).write_bytes(e.read_bytes())   # exp37: keep the ELF (symbol addresses for probes)
  subprocess.run(['llvm-objcopy','-O','binary','--only-section=.header','--only-section=.text','--only-section=.data']+(['--only-section=.ovl_boot'] if sec.get('.ovl_boot',(0,0))[1] else [])+[str(e),str(b)],check=True)
  img=bytearray(b.read_bytes())
  if os.environ.get('EXT_ELF'):Path(os.environ['EXT_ELF']).write_bytes(e.read_bytes())
  entries=check_slot_refs(e,sym,slot,img)
 assert sym['ext_header']==BASE,'header must be first'
 end=sym['__ext_end']-BASE;bss=sym['__ext_bss_end']-sym['__ext_end']
 boot=sym['__boot_end']-slot if '__boot_end' in sym else 0
 if boot:end=slot+boot-BASE;assert bss==0,'bss with boot code'   # p171 Testmodus: the file reaches into the slot (boot-only code)
 xbss=sym['__xbss_end']-sym['__xbss_start'];assert sym['__xbss_start']==0xC7FC0000 and xbss<=0x40000,('SDRAM bss',hex(sym['__xbss_start']),xbss)   # exp38; exp3m: 256 KB at C7FC0000
 assert len(img)<=end,(len(img),end);img+=bytes(end-len(img))
 assert end+bss<=MAX or corrupt=='oversize',('extension too big',end,bss)
 magic,fmt,_,_,_,_,load,_,count=struct.unpack_from('<9I',img,0)
 assert magic==0x31584750 and fmt==1 and load==BASE
 for i in range(count+1):
  f=struct.unpack_from('<I',img,HDR+4*i)[0]
  assert f==0 or (f&1 and BASE+HDR+4*(count+1)<=f-1<BASE+end),('entry outside the image',i,hex(f))
 if corrupt=='oversize':img+=bytes(0x10010-len(img));end=len(img)
 struct.pack_into('<I',img,8,end);struct.pack_into('<II',img,16,len(fw),zlib.crc32(fw)^(1 if corrupt=='fw' else 0));struct.pack_into('<I',img,28,bss)
 struct.pack_into('<I',img,12,zlib.crc32(bytes(img[16:]))^(1 if corrupt=='crc' else 0))
 if corrupt=='magic':img[0]^=1
 out.write_bytes(bytes(img))
 ovl_out=out.parent/(out.stem+'_ovl.bin');ovl_size=0
 if ovls:   # exp39: \Playground\ext_ovl.bin (ovl.c): header, entries {id, offset, length, crc}, images
  crc=struct.unpack_from('<I',img,12)[0];ids=sorted(ovls);off=32+16*len(ids);ent=b'';body=b''
  for i in ids:
   d=ovls[i]+bytes(-len(ovls[i])%4);ent+=struct.pack('<4I',i,off+len(body),len(ovls[i]),zlib.crc32(ovls[i]));body+=d
  f=bytearray(struct.pack('<8I',0x314f4750,1,off+len(body),0,crc,slot,need,len(ids))+ent+body)
  struct.pack_into('<I',f,12,zlib.crc32(bytes(f[16:])));ovl_out.write_bytes(bytes(f));ovl_size=len(f)
  assert len(f)<=0x1a000,('ext_ovl.bin over the ovl.c buffer',len(f))   # exp48: ovl.c OVL_CAP (exp3l: 0x18000, exp51: 0xF000, exp52d: 0x10000, exp54: 0x16000)
 return dict(resident=sym['__ext_end']-BASE,boot=boot,slot=slot,slot_size=need,ovl={i:len(d) for i,d in ovls.items()},ovl_file=ovl_size,size=end,bss=bss,xbss=xbss,fw_len=len(fw),fw_crc=zlib.crc32(fw),crc=struct.unpack_from('<I',img,12)[0],hooks=count,symbols=sym) # exp36: symbols for tests
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--build',type=Path,required=True);p.add_argument('--out',type=Path,required=True)
 p.add_argument('--source',action='append',type=Path);p.add_argument('--berlin',action='store_true',help='kept for old scripts: Stepper is in the default set since exp38');p.add_argument('--fxpic',action='store_true',help='kept for old scripts: since exp39 both are in the default set (overlays)');p.add_argument('--corrupt',choices=['crc','fw','magic','oversize'])
 a=p.parse_args();r=build(a.build,a.out,a.source or DEFAULT,a.corrupt)
 print('ext.bin %d bytes (+%d bss in SRAM4, %d bss in SDRAM), %d hooks, linked against bento1.bin %d bytes crc %08x'%(r['size'],r['bss'],r['xbss'],r['hooks'],r['fw_len'],r['fw_crc']))
 print('overlay slot %08x..%08x (%d B): %s; ext_ovl.bin %d bytes; free %d B'%(r['slot'],SLOT_END,r['slot_size'],', '.join('%s %d B'%({1:'FX',2:'Stepper',3:'Drummer',4:'Euclid+Seq',5:'Chord',6:'Arrange',7:'Arrange drawing',8:'Multisample',9:'Steps',10:'Track FX',11:'Drum synth',12:'Testmodus',13:'nav2'}[i],n) for i,n in r['ovl'].items()),r['ovl_file'],r['slot']-BASE-r['resident'])+(' (boot-only code in the slot: %d B)'%r['boot'] if r['boot'] else ''))

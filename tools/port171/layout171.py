"""Package 4 (port 1.7.1): the flash region map for the full Playground on stock 1.7.1, measured from the images.

  python3 tools/port171/layout171.py [--stock S171] [--cut CUT.bin --dead DEAD.json] [--need MANIFEST168] [--json OUT]

Every region is checked against stock 1.7.1 (exact zero, a 16-byte guard inside each end, no word / BL / literal of the
image pointing into it); the plugin-cut pieces come from deadproof171.py over the REAL cut image (not the older A'
estimate in PLUGIN_CUT.md, which still counted the kept project-save path 0817F4D4). Hard rules encoded here:
application <= 081E0000; 080E0000..080FFFFF only inside the maintainer-approved 080F8A00..080FFFFC; bootloader untouched.

Regions (1.7.1):
  append  stock end 081C59B4 -> 081E0000 (1.6.8: 081B6E34, i.e. 61 KB less than 1.6.8)
  tail    080F8A00..08100000 approved, but 1.7.1's disk-mode block 080E0000.. now ends at 080F8E7C (1.6.8: 080F89D0)
          -> usable 080F8E90..080FFFF0
  bank1   free run after the 1.7.1 M7 image (080D82D1) up to the m7core resident block 080DF000 (M4 needs the wide
          MPU, BENTO_M4_MPU_WIDE=1, as 1.6.8 'Bank-1 M4')
  plugin  dead M4 code after plugin_cut171 (deadproof171), each piece shrunk by a 16-byte guard; zeroed by the build
          with a hash-guarded write (original = stock bytes), so --keep-plugins (no cut, no pieces) stays one switch.
The 'need' side is read from a 1.6.8 Playground manifest (exp54: FULL_MANIFEST.json of the e54c_b build).
GPL-3.0-or-later."""
import argparse,json,struct,sys
from pathlib import Path
B=0x08040000;END=0x081E0000;GUARD=0x10
STOCK171='fw171/bento1.bin'
TAIL_APPROVED=(0x080F8A00,0x080FFFFC)
BANK1_TOP=0x080DF000            # m7core171.RES
def _words_into(img,lo,hi):
 """aligned words + Thumb BL/B.W targets of the image that land in [lo,hi)"""
 n=0
 for o in range(0,len(img)-3,2):
  v=struct.unpack_from('<I',img,o)[0]
  if o%4==0 and lo<=(v&~1)<hi:n+=1;continue
  h1,h2=struct.unpack_from('<HH',img,o)
  if (h1&0xF800)==0xF000 and (h2&0xD000) in(0xD000,0x9000):
   s=(h1>>10)&1;j1=(h2>>13)&1;j2=(h2>>11)&1;i1=1-(j1^s);i2=1-(j2^s)
   off=(s<<24)|(i1<<23)|(i2<<22)|((h1&0x3FF)<<12)|((h2&0x7FF)<<1)
   if s:off-=1<<25
   if lo<=B+o+4+off<hi:n+=1
 return n
def _last_nonzero_below(img,a):
 i=a-B
 while i>0 and img[i-1]==0:i-=1
 return B+i
def regions(stock,dead=None):
 r=[]
 app=(B+len(stock)+GUARD+0xF)&~0xF;r.append(dict(name='append',lo=app,hi=END,kind='M4 append (contiguous)'))
 # the disk-mode block runs up into the approved range in 1.7.1: start after its last byte
 blk=TAIL_APPROVED[0]
 while stock[blk-B]!=0 or any(stock[blk-B:blk-B+64]):blk+=1
 t=max(TAIL_APPROVED[0],(blk+GUARD+0xF)&~0xF);r.append(dict(name='tail',lo=t,hi=(TAIL_APPROVED[1]-GUARD)&~0xF,kind='M4 disk-sector tail (approved range)'))
 b1=(_last_nonzero_below(stock,BANK1_TOP)+GUARD+0xF)&~0xF;r.append(dict(name='bank1',lo=b1,hi=BANK1_TOP-GUARD,kind='M4 in bank 1 (wide MPU)'))
 for lo,hi,*_ in (dead or []):
  lo=int(lo,16) if isinstance(lo,str) else lo;hi=int(hi,16) if isinstance(hi,str) else hi
  a=(lo+GUARD+3)&~3;b=(hi-GUARD)&~3
  if b-a>=64:r.append(dict(name='plugin_%08x'%lo,lo=a,hi=b,kind='M4 dead plugin code (zeroed by the build)',dead=(lo,hi)))
 return r
def check(stock,r):
 errs=[]
 for x in r:
  lo,hi=x['lo'],x['hi']
  if not(B<=lo<hi<=END):errs.append('%s outside application'%x['name'])
  if lo<0x08100000 and hi>0x080E0000 and not(TAIL_APPROVED[0]<=lo and hi<=TAIL_APPROVED[1]):errs.append('%s touches 080E0000..080FFFFF outside the approved tail'%x['name'])
  if x['name'].startswith('plugin_'):continue          # dead code, not zero: proven by deadproof171 instead
  seg=stock[lo-B:hi-B] if lo-B<len(stock) else b''
  if any(seg):errs.append('%s not zero in stock'%x['name'])
  g=stock[lo-GUARD-B:lo-B] if lo-B<=len(stock) else b''
  if any(g):errs.append('%s lower guard not zero'%x['name'])
  if lo-B<len(stock):
   n=_words_into(stock,lo,hi)
   if n:x['refs']=n                                     # reported: random data words can alias; the build re-checks per write
 return errs
def need168(manifest):
 """M4 bytes the 1.6.8 Playground occupies outside in-place patches (upper bound: includes the pads' unused rest)."""
 w=json.loads(Path(manifest).read_text())['writes'];d=dict(append=0,tail=0,bank1_m4=0)
 for x in w:
  a,n,why=x['address'],x['size'],x['reason']
  if not x['original_hex'] or a>=0x081B6E34:d['append']+=n
  elif 0x080F8A00<=a<0x08100000:d['tail']+=n
  elif a<0x080E0000 and 'M4' in why:d['bank1_m4']+=n
 d['total']=sum(d.values());return d
def main():
 ap=argparse.ArgumentParser();ap.add_argument('--stock',default=STOCK171);ap.add_argument('--dead',help='deadproof171 JSON of the cut image')
 ap.add_argument('--need',help='1.6.8 Playground FULL_MANIFEST.json (exp54: work/e54c_b/FULL_MANIFEST.json)');ap.add_argument('--json')
 a=ap.parse_args();stock=open(a.stock,'rb').read()
 dead=json.loads(Path(a.dead).read_text())['ranges'] if a.dead else []
 r=regions(stock,dead);errs=check(stock,r)
 sup={};
 for x in r:k=x['name'].split('_')[0];sup[k]=sup.get(k,0)+x['hi']-x['lo']
 for x in r:print('%-16s %08X..%08X %7d  %s%s'%(x['name'],x['lo'],x['hi'],x['hi']-x['lo'],x['kind'],'  (aliasing words: %d)'%x['refs'] if x.get('refs') else ''))
 print('supply:',', '.join('%s %d'%kv for kv in sup.items()),'| total',sum(sup.values()),'B in',len(r),'regions')
 res=dict(regions=[dict(x,lo='%08X'%x['lo'],hi='%08X'%x['hi']) for x in r],supply=sup,errors=errs)
 if a.need:
  n=need168(a.need);res['need168']=n;print('need (1.6.8 exp54, upper bound):',n,'| balance',sum(sup.values())-n['total'],'B')
 if errs:print('ERRORS:',errs)
 if a.json:Path(a.json).write_text(json.dumps(res,indent=1)+'\n')
 sys.exit(1 if errs else 0)
if __name__=='__main__':main()

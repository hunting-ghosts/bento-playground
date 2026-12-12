"""Dump the native parameter registry after boot: regdump.py 168|171 IMAGE OUT.json
(table pointer 1.6.8 *300326?? / 1.7.1 *300338FC, 32-byte descriptors {u16 key, u8 type, name*})."""
import sys,os,json,struct;sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
v,img,out=sys.argv[1:4]
if v=='171':
    import device171 as D;d=D.Device171(open(img,'rb').read());TAB=0x300338fc;N=0x21a
else:
    import device168 as D;d=D.Device168(open(img,'rb').read());TAB=int(os.environ['TAB168'],16);N=int(os.environ['N168'],16)
d.boot(30);base=d.r(TAB);res={}
for k in range(N):
    e=bytes(d.u.mem_read(base+32*k,32));key,typ=struct.unpack_from('<HB',e);name=struct.unpack_from('<I',e,4)[0]
    if name==0 and key==0 and typ==0:continue
    try:nm=d.text(name,40) if name else None
    except Exception:nm='?%08x'%name
    res['0x%x'%k]=dict(key=key,type=typ,name=nm)
json.dump(res,open(out,'w'),indent=0);print(v,'table %08x'%base,len(res),'descriptors')

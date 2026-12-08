"""p171 core image check: label in the native version label, pad colour tables. check_core171.py IMAGE MANIFEST"""
import sys,struct;sys.path.insert(0,'.')
import device171 as D
img=open(sys.argv[1],'rb').read();d=D.Device171(img);d.boot(60)
m=bytes(d.u.mem_read(d.app,0x75bbc0));lab=b'Playground 1.1 p171'
i=m.find(lab);print('app %08x label in app object at'%d.app,hex(d.app+i) if i>=0 else None, m.count(lab),'copies; stock string present:',m.count(b'1.7.1\0'))
import json;man=json.load(open(sys.argv[2]))
pb=[d.call(0x08145d34,t) for t in range(10)];pd=[d.call(0x08145d94,t) for t in range(10)]
print('bright',['%06x'%x for x in pb]);print('dim   ',['%06x'%x for x in pd])

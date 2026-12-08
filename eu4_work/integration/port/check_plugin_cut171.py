"""p171 package 2: sweep every button/footer/burger/arrow path (device171.sweep) on a cut image; count instructions executed inside
the ranges tools/port171/deadproof171.py proved dead (must be 0); writes IMAGE.sweep.json for a diff against exp1.
usage: check_plugin_cut171.py IMAGE DEADPROOF.json"""
import sys,json
sys.path.insert(0,'p171wt/eu4_work/integration/port')
import device171 as D
img,dp=sys.argv[1],sys.argv[2]
ranges=[(int(a,16),int(b,16)) for a,b,_ in json.load(open(dp))['ranges']]
d=D.Device171(open(img,'rb').read())
hits={}
def f(uc,addr,size,ud):hits[addr]=hits.get(addr,0)+1
for lo,hi in ranges:d.u.hook_add(D.UC_HOOK_CODE,f,begin=lo,end=hi-1)
d.boot(300)
res=D.sweep(d,repeats=3)
faults=[r for r in res if r[1].startswith('FAULT')]
pages=sorted(set(r[1].split()[1] for r in res if r[1].startswith('page')))
print(img,'paths',len(res),'faults',len(faults),'pages',' '.join(pages))
for p,r in faults[:5]:print('  ',p,r)
json.dump([[' > '.join('%s %s'%(k,a) for k,a in p),r] for p,r in res],open(img+'.sweep.json','w'),indent=0)
print('dead-range hits',len(hits),sorted('%08x'%a for a in hits)[:10])

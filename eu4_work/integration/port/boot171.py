"""Boot an image (default stock 1.7.1) in the 1.7.1 harness and save a screenshot: boot171.py [IMAGE] [OUT.png] [frames]"""
import sys,os,time
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import device171 as D
img=sys.argv[1] if len(sys.argv)>1 else 'fw171/bento1.bin'
out=sys.argv[2] if len(sys.argv)>2 else '/tmp/boot171.png';n=int(sys.argv[3]) if len(sys.argv)>3 else 300
t=time.time();d=D.Device171(open(img,'rb').read())
print('constructed %.1fs'%(time.time()-t));d.boot(n)
print('booted %d frames %.1fs page %02x title %r'%(d.frames,time.time()-t,d.page(),d.title()))
print('footer',[f[0] for f in d.footer()]);print('messages',d.messages[-8:]);print('stubs',sorted(set(map(hex,d.stubs)))[:12])
d.shot(out);print('shot',out)

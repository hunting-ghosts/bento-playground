"""exp3n: Ladder Cutoff / Env / Decay as P-lock targets on 1.7.1 (kinds 32..34, step_lock_shared.h). The lock
codec built for BENTO_FW=171 must decode every older word exactly as before (legacy and 30/31 blocks: the boundaries of
eu4_work/integration/test_lock_codec.py) and round-trip the new third block; the values decode to the Ladder's units.
  python3 tools/port171/test_lock_codec171.py
GPL-3.0-or-later."""
import ctypes,subprocess,tempfile,unittest,math
from pathlib import Path
H=Path(__file__).resolve().parents[2]/'eu4_work/integration'
def build(fw):
    d=Path(tempfile.mkdtemp());src=d/'codec.c'
    src.write_text(f'#include "{H/"step_lock_shared.h"}"\n'
        'void decode(unsigned w,unsigned *a,unsigned *b){lock_slots(w,a,b);}\nunsigned encode(unsigned a,unsigned b){return pack_locks(a,b);}\n'
        'int dv(unsigned w){return decode_value(w);}\nunsigned ev(unsigned k,int v){return encode_value(k,v);}\nunsigned kind(unsigned w){return lock_kind(w);}\n')
    lib=d/'codec.so';subprocess.run(['cc','-shared','-fPIC','-O2','-DBENTO_FW=%d'%fw,'-I',str(H),str(src),'-o',str(lib)],check=True)
    L=ctypes.CDLL(str(lib));L.decode.argtypes=[ctypes.c_uint32,ctypes.POINTER(ctypes.c_uint32),ctypes.POINTER(ctypes.c_uint32)]
    L.encode.argtypes=[ctypes.c_uint32,ctypes.c_uint32];L.encode.restype=ctypes.c_uint32;L.ev.restype=ctypes.c_uint32;L.ev.argtypes=[ctypes.c_uint32,ctypes.c_int]
    L.dv.argtypes=[ctypes.c_uint32];L.kind.argtypes=[ctypes.c_uint32];return L
COUNTS=[1,1081,48001,2001,2001]+[1001]*7+[156]+[101]*17+[1001]*2+[1001,201,1000]
def groups(new):
    g=[]
    for extended in (False,True):
        for a in range(30 if extended else 12):
            for b in range(12 if extended and a<=11 else 0,30 if extended else 12):
                if (a and a==b) or (extended and a<=11 and b<=11):continue
                g.append((a,b))
    for a in range(32):
        for b in range(30 if a<30 else 0,32):
            if a!=b:g.append((a,b))
    if new:
        for a in range(35):
            for b in range(32 if a<32 else 0,35):
                if a!=b:g.append((a,b))
    return g
class Codec171(unittest.TestCase):
    @classmethod
    def setUpClass(cls):cls.L=build(171);cls.O=build(168)
    def dec(self,L,w):
        a,b=ctypes.c_uint32(),ctypes.c_uint32();L.decode(w,ctypes.byref(a),ctypes.byref(b));return a.value,b.value
    def test_old_words_unchanged_new_block_round_trips(self):
        base=0
        for a,b in groups(True):
            for va,vb in ((0,0),(COUNTS[a]-1,0),(0,COUNTS[b]-1),(COUNTS[a]-1,COUNTS[b]-1)):
                f=0x51000000|(a<<16)|va if a else 0;s=0x51000000|(b<<16)|vb if b else 0;w=0x80000000|base+va*COUNTS[b]+vb
                with self.subTest(a=a,b=b,va=va,vb=vb):
                    self.assertEqual(self.dec(self.L,w),(f,s))
                    if b:self.assertEqual(self.L.encode(f,s),w)
                    if a<32 and b<32:self.assertEqual(self.dec(self.O,w),(f,s),'1.6.8 codec: the same')
            base+=COUNTS[a]*COUNTS[b]
        self.assertEqual(base,2053805833);self.assertLess(base,1<<31)
    def test_ladder_values(self):
        L=self.L
        for hz in (20,100,1200,5000,20000):
            w=L.ev(32,hz);self.assertEqual(L.kind(w),32);self.assertLess(abs(math.log(L.dv(w)/hz)),0.02,(hz,L.dv(w)))
        for v in (-100,-1,0,48,100):self.assertEqual(L.dv(L.ev(33,v)),v)
        for ms in (5,250,5000):self.assertEqual(L.dv(L.ev(34,ms)),ms)
        self.assertEqual(self.O.kind(0x51200000),0,'1.6.8: kind 32 is not a lock')
if __name__=='__main__':unittest.main()

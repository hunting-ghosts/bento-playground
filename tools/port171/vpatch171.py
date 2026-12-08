"""Write bento_mods/profiles/bento-1.7.1.patch: the 1.7.1 version edits on top of a translated tree (make_tree171.py
without --patch). Every edit is an exact string replacement with an expected count (fail closed).
  python3 tools/port171/vpatch171.py TREE  [--write-patch]   (TREE must be the fresh output of make_tree171.py)
Non-layout edits only (package 1); the bank-1/append layout hunks follow in package 4.
Sources: bento-1.6.8.patch (same reason in 1.7.1 unless noted) and stock 1.7.1 bytes (tools/port171/sbs.py)."""
import sys,subprocess
from pathlib import Path
K16=('eu4_work/drums/','k16_work/bento_controls/')
E=[]
def e(files,old,new,count=1):E.append((files,old,new,count))
# K16 consumer: 1.7.1 keeps the 24-byte event record at r6 and switches on ldrb [r6]-0x11 like 1.6.8 (08144624: 3378113b)
for f in ('bento_mods/AUDIT.json','bento_mods/profiles/bento-1.6.1.json','eu4_work/drums/bento-1.6.1.json',
          'k16_work/bento_controls/bento-1.6.1.json','k16_work/bento_mods/AUDIT.json','k16_work/bento_mods/profiles/bento-1.6.1.json'):
    e([f],'"original": "a5f11103"','"original": "3378113b"')
for d in K16:
    e([d+'build.py'],"(0x08144624,CONSUMER,'a5f11103','consumer')","(0x08144624,CONSUMER,'3378113b','consumer')")
    e([d+'build.py'],"b'1.6K7\\0',b'1.6.1\\0'","b'1.6K7\\0',b'1.7.1\\0'")
    e([d+'consumer.s'],'add.w r0, sp, #608\nstr r0, [sp]\n','// 1.7.1 port (as 1.6.8): the native loop keeps the 24-byte event record at r6 and\n// switches on ldrb [r6]-0x11 (08144624).\nstr r6, [sp]\n')
    e([d+'consumer.s'],'mov r1, r5\nmov r2, r6\nmov r3, r7\n','ldrb r1, [r6]\nldr r2, [r6, #8]\nldr r3, [r6, #12]\n')
    e([d+'consumer.s'],'sub.w r3, r5, #17\n','ldrb r3, [r6]\nsubs r3, #0x11\n')
    # T2: registry key 0x182 count site 0816EE2A is 'movs r0,#0x64; str r0,[sp]' in 1.7.1 (1.6.1/1.6.8: str.w r8,[sp])
    e([d+'conditions.py'],"asm('movs r3,#135; str r3,[sp]',0x0816ee2a),bytes.fromhex('cdf80080')","asm('movs r3,#135; str r3,[sp]',0x0816ee2a),bytes.fromhex('64200090')")
B='eu4_work/integration/build_fx.py'
e([B],"'sub sp,#8; add.w r0,sp,#616; str r0,[sp]; mov r0,r4; mov r1,r5; mov r2,r6; mov r3,r7; bl '+hex(uu['fx_dispatch'])",
      "'sub sp,#8; str r6,[sp]; mov r0,r4; ldrb r1,[r6]; ldr r2,[r6,#8]; ldr r3,[r6,#12]; bl '+hex(uu['fx_dispatch'])")
# session 8 (replaycheck171): 'Use native parameter-row menu for Track FX only' 08139270 - 1.7.1 prologue is
# push {r4-r7,lr}; sub sp,#0xc (1.6.1/1.6.8: push {r4-r6,lr}; sub sp,#8); the 4 displaced bytes return to 08139274
e([B],"+'push {r4,r5,r6,lr}; sub sp,#8; b.w 0x0813927e')","+'push {r4,r5,r6,r7,lr}; sub sp,#0xc; b.w 0x08139274') # 1.7.1 prologue")
e([B]," site(0x08139270,'b.w '+hex(a),'Use native parameter-row menu for Track FX only')"," assert base[0x08139270-BASE:0x08139274-BASE]==asm('push {r4,r5,r6,r7,lr}; sub sp,#0xc',0x08139270) # 1.7.1\n site(0x08139270,'b.w '+hex(a),'Use native parameter-row menu for Track FX only')")
e([B],"replay=ub('push.w {r4-r10,lr}; b.w 0x08138f18')","replay=ub('push.w {r4-r9,lr}; b.w 0x08138f18') # 1.7.1 = 1.6.8 prologue")
e([B],"assert base[0x08138f14-BASE:0x08138f18-BASE]==bytes.fromhex('2de9f047')","assert base[0x08138f14-BASE:0x08138f18-BASE]==bytes.fromhex('2de9f043')")
e([B],"assert struct.unpack_from('<I',menu)[0]==0x1032","assert struct.unpack_from('<I',menu)[0]==0x1036 # 1.7.1 Undo id")
e([B],"assert struct.unpack_from('<I',old_menu)[0]==0x1032","assert struct.unpack_from('<I',old_menu)[0]==0x1036 # 1.7.1 Undo id")
e([B],"assert base[0x08155b9a-BASE:0x08155ba2-BASE]==bytes.fromhex('039e0f2e')","assert base[0x08155b9a-BASE:0x08155b9e-BASE]==bytes.fromhex('ddf80cb0') # 1.7.1 (as 1.6.8): ldr.w fp,[sp,#0xc]")
e([B],"ldr r6,[sp,#0xc]; cmp r6,#0xf; bx lr')","ldr.w fp,[sp,#0xc]; bx lr') # 1.7.1 (as 1.6.8): native cmp.w fp,#0xf follows")
def main():
    t=Path(sys.argv[1])
    for files,old,new,count in E:
        for f in files:
            p=t/f;s=p.read_text();n=s.count(old)
            if n!=count:raise SystemExit('%s: %r found %d times, expected %d'%(f,old[:60],n,count))
            p.write_text(s.replace(old,new))
    if '--write-patch' in sys.argv:
        d=subprocess.run(['git','-C',str(t),'diff'],capture_output=True,check=True,text=True).stdout
        out=Path(__file__).resolve().parents[2]/'bento_mods/profiles/bento-1.7.1.patch';out.write_text(d);print('wrote',out,len(d.splitlines()),'lines')
    print('applied',len(E),'edits')
if __name__=='__main__':main()

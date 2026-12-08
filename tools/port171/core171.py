"""p171 core image: stock 1.7.1 + Playground identity + Playground palette. No code of ours runs.

Every write is guarded by the exact stock 1.7.1 bytes and recorded (CORE171_MANIFEST.json); the build checks that
undoing the writes and cutting the appended label gives stock 1.7.1 back byte for byte.

What it changes (1.7.1 addresses, found 6 Dec 2026, tools/port171):
- CLUT (UI core .data init image) 081C586C: the Playground screen colours (tools/playground_palette.py tables);
- LTDC background colour loads 080446BA/C2/CC (same bytes and addresses as 1.6.1/1.6.8) -> immediates;
- pad LED colour functions bright 08145D34 / dim 08145D94 (1.6.1 08140EF0/08140F50, matched on the 88-byte prefix
  with the BL at +52 masked): an 8-entry table lookup with the maintainer-tuned pad colours. This is the table variant
  WITHOUT the Settings "Colours" rotation: the rotation word 240487F4 lies in the live M7 heap of a 1.7.1 image that
  has no Playground RAM reservation, so the core image must not read it;
- version identity: the two pointers to the native "1.7.1" string (0813442C, 0816B8AC) point at the label appended
  at the image end; the copy at 0816B86E (6 bytes of the string into a stack buffer) becomes `mov r1,r3` + NOPs so the
  whole label is shown (same adapter as tools/preview_identity.py).
Not here: Playground UI code, RAM reservation, extension loader (see docs/port-1.7.1/STATUS.md).

usage: core171.py STOCK171.bin OUT_DIR [--label "Playground 1.1 p171 exp1"]
"""
import sys,os,json,struct,hashlib,argparse
sys.path.insert(0,os.path.join(os.path.dirname(os.path.abspath(__file__)),'..'))
import playground_palette as P

BASE=0x08040000
STOCK171='565ae12695299089b9fadf97dc0a43d63b9f583ed4db52c6d7978a685d7d1576'
CTL171='8100906327093463fb58f531ee28583423a9881ea3a7d5b77874a7700735e99d'
APP_END=0x081E0000
FORBIDDEN=(0x080E0000,0x08100000)   # disk-mode program sector: never written
CLUT=0x081C586C
PAD_BRIGHT_FN,PAD_DIM_FN=0x08145D34,0x08145D94
VERSION_PTRS=(0x0813442C,0x0816B8AC);VERSION_STR=0x0819AA48
COPY=0x0816B86E;COPY_BEFORE=bytes.fromhex('93e803000090adf804106946');COPY_AFTER=bytes.fromhex('194600bf00bf00bf00bf00bf')
sha=lambda b:hashlib.sha256(b).hexdigest()

def pad_table_fn(addr,table,default):
    """r0 = track; > 7: the stock default; else the table entry (no RAM access)."""
    src=("cmp r0,#7\nbhi d\nadr r1,t\nldr.w r0,[r1,r0,lsl #2]\nbx lr\nd: ldr r0,v\nbx lr\n.align 2\n"
         "t: .word "+",".join(hex(x) for x in table)+"\nv: .word "+hex(default))
    return P._asm(src,addr)

def build(stock,label,plugin_cut=False):
    if sha(stock)!=STOCK171:raise SystemExit('not stock 1.7.1 (sha256 %s)'%sha(stock))
    img=bytearray(stock);writes=[]
    def put(addr,before,after,reason):
        o=addr-BASE
        if before is not None and bytes(img[o:o+len(before)])!=before:raise SystemExit('guard failed at %08x'%addr)
        orig=bytes(img[o:o+len(after)])
        if any(addr<w['address']+w['size'] and w['address']<addr+len(after) for w in writes):raise SystemExit('overlap at %08x'%addr)
        img[o:o+len(after)]=after
        writes.append(dict(address=addr,size=len(after),original_hex=orig.hex(),replacement_hex=after.hex(),reason=reason))
    # palette: CLUT
    table={**P.PLAYGROUND,**P.TRACKS}
    new_clut=[table.get(k,w) for k,w in enumerate(P.STOCK_CLUT)]
    if P.find_clut(bytes(img),P.STOCK_CLUT)!=CLUT-BASE:raise SystemExit('CLUT not at %08x'%CLUT)
    put(CLUT,struct.pack('<15I',*P.STOCK_CLUT),struct.pack('<15I',*new_clut),'Playground palette: CLUT')
    for a,before,after in P.BCCR:put(a,before,after,'Playground palette: LTDC background colour')
    # pad LED colours (guard: the 1.6.1 prefix with the BL at +52 masked, then the exact stock bytes are recorded)
    for (a161,stock_prefix,_),fn,tab,dflt in zip(P.PADS,(PAD_BRIGHT_FN,PAD_DIM_FN),(P.PAD_BRIGHT,P.PAD_DIM),(0xffffff,0x64ffff)):
        o=fn-BASE;have=bytearray(img[o:o+88]);have[52:56]=stock_prefix[52:56]
        if bytes(have)!=stock_prefix[:88]:raise SystemExit('pad function guard failed at %08x'%fn)
        code=pad_table_fn(fn,[P._rgb(c) for c in tab],dflt)
        if len(code)>88:raise SystemExit('pad code too long')
        put(fn,None,code,'Playground pad LED colours (table, no rotation; 1.6.1 %08x)'%a161)
    # identity
    if not label.isascii() or not 0<len(label)<=31 or any(ord(c)<32 for c in label):raise SystemExit('bad label')
    if img[VERSION_STR-BASE:VERSION_STR-BASE+6]!=b'1.7.1\0':raise SystemExit('version string not at %08x'%VERSION_STR)
    at=BASE+len(img)
    if at%4:raise SystemExit('stock end not word aligned')
    for p in VERSION_PTRS:put(p,struct.pack('<I',VERSION_STR),struct.pack('<I',at),'identity: version pointer -> label')
    put(COPY,COPY_BEFORE,COPY_AFTER,'identity: show the whole label')
    if plugin_cut:
        import plugin_cut171
        for a,before,after,why in plugin_cut171.writes():put(a,before,after,why)
    text=label.encode()+b'\0';text+=bytes(-len(text)%4)
    img+=text;writes.append(dict(address=at,size=len(text),original_hex='',replacement_hex=text.hex(),reason='identity label (appended)'))
    # checks
    end=BASE+len(img)
    if len(img)%4 or end>APP_END:raise SystemExit('bound/alignment')
    for w in writes:
        if w['address']<FORBIDDEN[1] and FORBIDDEN[0]<w['address']+w['size']:raise SystemExit('write into 080E0000..080FFFFF')
        if w['address']<0x08040000:raise SystemExit('write below application')
    back=bytearray(img[:len(stock)])
    for w in reversed(writes):
        if w['original_hex']=='' :continue
        o=w['address']-BASE;back[o:o+w['size']]=bytes.fromhex(w['original_hex'])
    if bytes(back)!=stock:raise SystemExit('reversal failed')
    return bytes(img),writes

def main():
    ap=argparse.ArgumentParser();ap.add_argument('stock');ap.add_argument('out');ap.add_argument('--label',default='Playground 1.1 p171 exp1')
    ap.add_argument('--controller',default=None);ap.add_argument('--plugin-cut',action='store_true')
    a=ap.parse_args();stock=open(a.stock,'rb').read()
    img,writes=build(stock,a.label,a.plugin_cut)
    os.makedirs(a.out,exist_ok=True)
    open(os.path.join(a.out,'bento1.bin'),'wb').write(img)
    if a.controller:
        c=open(a.controller,'rb').read()
        if sha(c)!=CTL171:raise SystemExit('controller is not the 1.7.1 bento2.bin')
        open(os.path.join(a.out,'bento2.bin'),'wb').write(c)
    m=dict(label=a.label,plugin_cut=a.plugin_cut,stock_sha256=STOCK171,controller_sha256=CTL171,sha256=sha(img),bytes=len(img),end=hex(BASE+len(img)),
           tool_sha256=sha(open(__file__,'rb').read()),writes=writes)
    open(os.path.join(a.out,'CORE171_MANIFEST.json'),'w').write(json.dumps(m,indent=1)+'\n')
    print(a.label,sha(img),len(img),'bytes, end %08x, %d writes; exact reversal verified'%(BASE+len(img),len(writes)))
if __name__=='__main__':main()

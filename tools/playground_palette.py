"""Playground palette for a built bento1.bin (screen colours only, no code).

Changes, all reversible with --revert:
- five CLUT words in the UI core's initialised data (flash source of RAM 30000000,
  stock at 081B3E38; found by its exact stock contents):
  [0]+[1] background (index 0: unset icon pixels), [2] white/text, [3] lines, [4] record red, [6] dim text.
  Index 5 stays unchanged. The eight track colours (7..14) become the Playground
  track colours (design), mapped by track number; --native-tracks keeps them.
- the LTDC background colour (BCCR), written once by HAL_LTDC_Init on the M7 core
  (080446BA/C2/CC load Backcolor Green/Red/Blue from the zeroed handle). The three
  loads become immediates. CLUT[1] and BCCR must match, otherwise glyph edges
  and every alpha level blend towards black.

- the pad LED colour per track (bright 08140EF0, dim 08140F50, used for track
  colours on the pads): both functions become an 8-entry table lookup with the
  Playground track hues made LED-friendly (same hue, saturation x2.2, full value;
  dim = 100/255 of bright). Other indices keep the stock default. Tune after a
  hardware photo.

usage: python playground_palette.py IN.bin OUT.bin [--native-tracks] [--revert]
"""
import struct,sys,hashlib

BASE=0x08040000
STOCK_CLUT=[0xff000000,0xff000000,0xffffffff,0xff333333,0xffbb2222,0xff22bb22,0xff7f7f7f,
            0xff00ccff,0xff0fff00,0xfff00000,0xfffff800,0xffff6600,0xffcc00ff,0xffff00ff,0xff00ffcc]
# [0] = background too: native icons paint their unset pixels with index 0 (0xF0).
# Maintainer (27 Oct): background stays stock black, not the G1-G3 charcoal.
PLAYGROUND={0:0xff000000,1:0xff000000,2:0xffe9eeea,3:0xff3b4142,4:0xfff27979,6:0xffa0aaa9}
# Playground track colours by track number. CLUT index per track (from native renders):
# track 1..8 -> 7, 8, 9, 10, 11, 14, 13, 12.
TRACK_INDEX=[7,8,9,10,11,14,13,12]
# Maintainer choice C (26 Oct): hue wheel with even brightness, opal-inspired hues, starting with blue:
# sky, perano, lovecloud, rose, amber, sun beam, mint, teal.
# R6.9 tried the list rotated one track left; maintainer reverted it (8 Nov).
# R6.15 (9 Nov): palette 3C "Electric pastel" - tracks 1-3 new, 4-8 unchanged.
PLAYGROUND_TRACKS=[0xff699fd8,0xffab9bf0,0xffd49ee0,0xffeca4ac,0xffe3ae83,0xffc9bc7b,0xff93ca9e,0xff75ccc8]
TRACKS=dict(zip(TRACK_INDEX,PLAYGROUND_TRACKS))
import colorsys
def led(argb):
    r,g,b=((argb>>k)&255 for k in (16,8,0));h,s_,v=colorsys.rgb_to_hsv(r/255,g/255,b/255)
    return tuple(round(x*255) for x in colorsys.hsv_to_rgb(h,min(1,s_*2.2),1))
def pad_fn(addr,table,default):
    from keystone import Ks,KS_ARCH_ARM,KS_MODE_THUMB
    src=("cmp r0,#7\nbhi d\nadr r1,t\nldr.w r0,[r1,r0,lsl #2]\nbx lr\nd: ldr r0,v\nbx lr\n.align 2\n"
         "t: .word "+",".join(hex(x) for x in table)+"\nv: .word "+hex(default))
    enc,_=Ks(KS_ARCH_ARM,KS_MODE_THUMB).asm(src,addr);return bytes(enc)
_rgb=lambda c:(c[0]<<16)|(c[1]<<8)|c[2]
# R6.16 (9 Nov, hardware): LEDs do not match the screen - green and red
# LEDs look much stronger than blue. Track 1 looked too cyan and glaring, track 2's
# violet looked like track 3's pink. Hand-set pad values for those tracks (index
# = track-1); the others keep the automatic mapping. Tune further by eye.
# P168 exp3 (owner, 11 Nov, hardware, on (00,38,E0)/(2A,18,F0)): track 1 still too cyan,
# track 2 not violet enough; pure blue may be too bright. The green LED is the strong one,
# so track 1 loses most of its green (38 -> 14: blue with a trace of azure, still apart
# from track 2) and a little blue (E0 -> D8) against glare. Track 2 gets more red and no
# green (violet = blue + red; the automatic value (5C,38,FF) had looked pink because of its
# green, (2A,18,F0) too blue): (48,00,E8). Pad LED values only; the screen colours stay.
# Maintainer-judged on hardware; tracks 3-8 unchanged.
# P168 exp4 (owner, 11 Nov, hardware, on (00,14,D8)/(48,00,E8)): track 1 "a bit too much into the dark
# blue, needs a tiny bit more cyan"; track 2 "off: needs to be darker and bluer, closer to what the first
# Playground had" (first Playground LED 65,73,FF from screen 0xAFB5F1). Maintainer via coordinator: track 2 must
# stay clearly violet against track 1's blue, and both need the PASTEL feel of tracks 3-8 (which contain some
# of every LED channel because they come from the screen colour by led()). So tracks 1-2 are no longer
# hand-picked saturated values: start from led() of their screen colours (0x699FD8 -> 00,7C,FF;
# 0xAB9BF0 -> 5E,38,FF) and pull toward the maintainer's direction:
#   track 1 (12,34,D0): less cyan than 00,7C,FF, a little more than 00,14,D8 (hue 229 deg instead of 234),
#     a trace of red for the pastel feel, a little less blue against glare;
#   track 2 (44,18,D0): bluer (hue 254 instead of 259) and darker than 48,00,E8, a trace of green for the
#     pastel feel, still clearly violet: about 25 deg of hue from track 1, as before.
# The brightness balance below leaves both as they are (drive 294 and 307, under 450 * 1.07; it never
# brightens). Maintainer-judged on hardware; tracks 3-8 unchanged.
PAD_OVERRIDE={0:(0x12,0x34,0xD0),1:(0x44,0x18,0xD0)}
# P168 exp3, run 5 (11 Nov: all tracks should feel evenly bright, pure blue must not stick out).
# No measurement exists, so this is a rule, not a calibration: drive = R + 1.3 G + B (the green LED is
# the strong one, maintainer R6.16); a track whose drive is more than 7 % above 450 (the level of tracks 4
# and 5) is scaled down to it, same hue; nothing is made brighter, so tracks 1 and 2 (242 and 304: one
# or two LEDs only) stay as the maintainer last judged them and the blue is not pushed.
# Result (bright): 3 E1 5A FF -> AA 44 C0, 6 FF DB 25 -> C7 AB 1D, 7 66 FF 85 -> 51 CB 6A,
# 8 10 FF F4 -> 0C C2 BA; tracks 4 (FF 54 67) and 5 (FF 7C 12) unchanged. Maintainer-judged on hardware.
PAD_LEVEL=450
def balanced(c):
    drive=c[0]+1.3*c[1]+c[2]
    return c if drive<=PAD_LEVEL*1.07 else tuple(round(x*PAD_LEVEL/drive) for x in c)
PAD_BRIGHT=[PAD_OVERRIDE.get(i) or balanced(led(c)) for i,c in enumerate(PLAYGROUND_TRACKS)]
# exp19 (22 Nov: pad colours shift between states). The native pad flush (1.6.8 08125B5C, per-channel
# 08125A64) does not send these values as they are: with m = the largest channel and lvl = round(m * brightness / 255)
# (brightness = pad +140, 14 by default), each channel becomes q = round(c * lvl / m) and the LED gets 16 q + 24 for
# q >= 1, else 0 (24 only when m <= 2c). So a colour has lvl steps per channel and the smallest lit step is 40: the old
# dim table (bright * 100/255, lvl 4..5) could not keep the mix - track 2 went from 88,40,200 (violet) to 56,40,104
# (grey), tracks 1 and 8 lost their red. pad_out() is that native arithmetic; PAD_DIM is now chosen ON that grid: about
# 2/3 of the bright level (lvl 7 for the lvl-11 tracks, 9 for the lvl-14 ones) with every channel at the step closest
# to the bright mix. Hue stays, only the level changes. Not a measurement of the LEDs: the bright values stay as the
# maintainer last judged them.
def pad_out(c,brightness=14):
    m=max(c)
    if not m:return (0,0,0)
    lvl=(((m*brightness+0x7f)*0x80808081)>>32)>>7&255
    def ch(x):
        if not x:return 0
        q=((m>>1)+lvl*x)//m&255
        if not q:return 0x18 if m<=2*x else 0
        return min(255,(q+1)*16+8)
    return tuple(ch(x) for x in c)
def pad_dim(bright):
    out=pad_out(bright);top=max(out);lvl=round(((top-24)/16)*0.64);m=round(lvl*255/14+0.5)
    def near(x):
        want=x/top*(16*lvl+24);steps=[0]+[16*q+24 for q in range(1,lvl+1)]
        return steps.index(min(steps,key=lambda v:(abs(v-want),-v)))
    c=tuple(round(near(x)*m/lvl) if near(x) else 0 for x in out)
    c=tuple(m if x==max(c) else x for x in c)
    assert max(pad_out(c))==16*lvl+24 and all((a>0)==(b>0) for a,b in zip(pad_out(c),out)),(bright,c,pad_out(c))
    return c
PAD_DIM=[pad_dim(c) for c in PAD_BRIGHT]
# exp21 (23 Nov, photos of the Tracks page with tracks 1-5 selected, exp20): track 1's pads look lavender (screen:
# blue), track 2 magenta (screen: violet), track 3 hot pink (screen: violet-pink), track 5 orange-red (screen: amber).
# The red LED reads far stronger than its number, and a channel that only reaches the lowest lit step (40) is not a
# "trace": it whitens the colour. So tracks 1, 2, 3 and 5 are now set as LED VALUES on the native grid (16 q + 24), the
# same hue in both states: track 1 without red, tracks 2 and 3 without green and with less red, track 5 without blue
# and with more green. pad_in() finds the table colour that the native arithmetic turns into exactly that LED value.
# Tracks 4, 6, 7, 8 are unchanged (4 was photographed and fits; no photo of 6-8). Maintainer-judged on hardware.
def pad_in(target):
    top=max(target);lvl=(top-24)//16;assert top==16*lvl+24
    for m in range(1,256):
        c=tuple(m if x==top else (0 if not x else round((x-24)//16*m/lvl)) for x in target)
        if pad_out(c)==tuple(target):return c
    raise ValueError(target)
# exp23 (23 Nov afternoon, photos of exp22): track 4 is the most accurate but a bit too bright; track 3 was better
# before (more pastel) but then too close to 4; track 2 is definitely too pink; track 1 came out turquoise and should be
# a deeper, more pastel blue. Lesson: "pastel" needs ALL THREE channels lit (track 4 has that) - the exp21 values above
# removed the weak channels and made the colours saturated. So: track 1 sky blue (red at its lowest step, green about
# half of blue), track 2 periwinkle (red above green, blue much higher so it stops reading pink), track 3 pastel
# violet-pink (more blue, less red than exp20, so it separates from track 4), track 4 bright unchanged and its dim one
# step darker in the same ratios, track 5 as exp21, tracks 6-8 unchanged. (bright, dim) as LED values; None = keep.
# exp24 (exp23 photos): track 1 slightly too white -> bright (40,104,248), dim (40,72,184); track 2 a hint less
# red -> one LED step (16) less red on bright and dim. All four are reachable exactly through pad_in.
# exp25 (exp24 photos): track 1 one step deeper, less icy/white -> green one LED step down, bright (40,88,248), dim
# (40,56,184) (red stays at its lowest step: without it the blue turns saturated, exp23 lesson); track 5 less saturated,
# a more pastel orange and slightly less "fat" -> red one step down, blue lit: bright (232,152,56), dim (152,104,40).
PAD_LED={0:((40,88,248),(40,56,184)),1:((56,56,248),(40,40,184)),2:((152,56,248),(104,40,168)),3:(None,(152,56,72)),4:((232,152,56),(152,104,40))}
for _i,(_b,_d) in PAD_LED.items():
    if _b:PAD_BRIGHT[_i]=pad_in(_b)
    if _d:PAD_DIM[_i]=pad_in(_d)
# exp28 (26 Nov, his own Pad Edit session on exp27): the colours he tuned on the device become the built-in ones.
# These are TABLE values exactly as Pad Edit wrote them (the "pads: tK bright r,g,b dim r,g,b" lines of BENTO_DIAG.log:
# the 0x00RRGGBB words the extension hands to the native pad functions, not LED values), so the pads show exactly what he
# saw (pad_out of the same words). Track 3 (141,35,246 / 86,17,155), 7 and 8 are unchanged.
PAD_TABLE={0:((17,90,245),(16,48,173)),1:((37,29,246),(19,13,174)),3:((255,107,125),(137,47,62)),4:((252,156,45),(151,95,23)),
           5:((199,191,29),(128,122,19))}
for _i,(_b,_d) in PAD_TABLE.items():PAD_BRIGHT[_i]=_b;PAD_DIM[_i]=_d
# exp26 item 2: Settings "Colours" picks which colour of the fixed eight-colour sequence track 1 starts with
# (rotation 1..8, wraps, 1 = the assignment above). One rotation word in RAM (COLOUR_STATE, written by perf_ui.c, 0 at
# every boot: K16 clears 24048000..24048800) is added to the track index in all three native track colour functions:
# the screen colour index 08140EBC (every Playground and native user of the track colour) and the pad LED colours
# bright 08140EF0 / dim 08140F50, so screen and pads stay together. COLOUR_STATE+4 / +8: optional bright / dim tables
# (8 words each) of the SD-card extension's "Pad Edit" (tools/ext/port/playground.c), 0 = the tables below.
# Guards: the first 88 bytes of each pad function (byte 88 on is a RAM literal that differs between 1.6.1 and 1.6.8)
# except the BL at +52 (PAD_BL: its offset differs too; MASK below) and the whole screen function; the new code stays
# inside the guarded bytes. The build records the bytes it replaced from the image itself (PALETTE_MANIFEST), so the
# reversal stays exact; --revert writes the 1.6.1 BL back and is for 1.6.1 images only.
COLOUR_STATE=0x240487F4
TRACK_SCREEN=[0xf7,0xf8,0xf9,0xfa,0xfb,0xfe,0xfd,0xfc]   # stock 08140EBC: track -> palette index (F0 | CLUT index)
SCREEN=(0x08140EBC,bytes.fromhex('072813d8dfe800f0041406080a0c0e10f7207047f9207047fa207047fb207047fe207047fd207047fc207047f2207047f8207047'))
PADS=[  # (address, stock bytes (prefix of the function), Playground bytes)
    (0x08140EF0,bytes.fromhex('08b507281cd8dfe800f0041e070a0c0e111442f6ff5008bd4ff47f00fbe70c48f9e70c48f7e74ff6cc70f4e74ff0ff10f1e70948e4f716fd40b14ff0ff10eae76ff07f40e7e74ff47f40e4e70348e2e700ffff00005fff00'),None),
    (0x08140F50,bytes.fromhex('08b507281cd8dfe800f0041d070a0c0e111441f27d4008bd4ff44810fbe70c48f9e70c48f7e746f24640f4e74ff06410f1e70948e4f7e6fc38b14ff06410eae70648e8e74ff44850e5e70548e3e700bf004646000028730000'),None)]
def _asm(src,addr):
    from keystone import Ks,KS_ARCH_ARM,KS_MODE_THUMB
    enc,_=Ks(KS_ARCH_ARM,KS_MODE_THUMB).asm(src,addr);return bytes(enc)
def pad_fn(addr,table,default,slot):
    # r0 = track; > 7: the stock default. Else (track + rotation) & 7 indexes the extension's table (if set) or ours.
    src=("cmp r0,#7\nbhi d\nldr r2,s\nldr r1,[r2]\nldr r2,[r2,#%d]\nadds r0,r0,r1\nand r0,r0,#7\ncbnz r2,o\nadr r2,t\n"
         "o: ldr.w r0,[r2,r0,lsl #2]\nbx lr\nd: ldr r0,v\nbx lr\n.align 2\ns: .word %#x\n"
         "t: .word "+",".join(hex(x) for x in table)+"\nv: .word "+hex(default))%(slot,COLOUR_STATE)
    return _asm(src,addr)
def screen_fn(addr):
    src=("cmp r0,#7\nbhi d\nldr r1,s\nldr r1,[r1]\nadds r0,r0,r1\nand r0,r0,#7\nadr r1,t\nldrb r0,[r1,r0]\nbx lr\n"
         "d: movs r0,#0xf2\nbx lr\n.align 2\ns: .word %#x\nt: .byte "+",".join(hex(x) for x in TRACK_SCREEN))%COLOUR_STATE
    return _asm(src,addr)
PAD_BL=52
def pads():
    out=[]
    # defaults for indices > 7 as in stock: bright 0xFFFFFF, dim 0x64FFFF (literal 08140FAC)
    for (a,stock,_),tab,dflt,slot in zip(PADS,(PAD_BRIGHT,PAD_DIM),(0xffffff,0x64ffff),(4,8)):
        new=pad_fn(a,[_rgb(c) for c in tab],dflt,slot)
        assert len(new)<=len(stock);out.append((a,stock[:len(new)],new))
    a,stock=SCREEN;new=screen_fn(a);assert len(new)<=len(stock);out.append((a,stock[:len(new)],new))
    return out
BG=PLAYGROUND[1]
def mov_w(rd,imm8):  # T2 MOV.W rd,#imm8
    return struct.pack('<HH',0xF04F,(rd<<8)|imm8)
BCCR=[  # (address, stock bytes, Playground bytes)
    (0x080446BA,bytes.fromhex('92f83500'),mov_w(0,(BG>>8)&255)),   # Green
    (0x080446C2,bytes.fromhex('92f836c0'),mov_w(12,(BG>>16)&255)), # Red
    (0x080446CC,bytes.fromhex('92f83410'),mov_w(1,BG&255)),        # Blue
]

def find_clut(img,words):
    pat=struct.pack('<15I',*words)
    i=img.find(pat)
    if i<0 or img.find(pat,i+1)>=0: return None
    return i

def apply(img,revert=False,tracks=True):
    img=bytearray(img)
    table={**PLAYGROUND,**(TRACKS if tracks else {})}
    measure=[table.get(k,w) for k,w in enumerate(STOCK_CLUT)]
    src,dst=(measure,STOCK_CLUT) if revert else (STOCK_CLUT,measure)
    off=find_clut(img,src)
    if off is None: raise SystemExit('CLUT not found exactly once (already patched, or a different image)')
    img[off:off+60]=struct.pack('<15I',*dst)
    for a,stock,new in BCCR+(pads() if tracks else []):
        o=a-BASE; want,put=(new,stock) if revert else (stock,new)
        n=len(want);have=bytearray(img[o:o+n])
        if not revert and any(a==x[0] for x in PADS) and n>=PAD_BL+4:have[PAD_BL:PAD_BL+4]=want[PAD_BL:PAD_BL+4] # MASK
        if bytes(have)!=want: raise SystemExit(f'guard failed at {a:08X}: {bytes(img[o:o+n]).hex()}')
        img[o:o+n]=put
    return bytes(img),BASE+off

if __name__=='__main__':
    inp,out=sys.argv[1],sys.argv[2]; rev='--revert' in sys.argv
    data=open(inp,'rb').read()
    res,at=apply(data,rev,'--native-tracks' not in sys.argv)
    assert len(res)==len(data) and len(res)%4==0
    open(out,'wb').write(res)
    print(('reverted' if rev else 'Playground palette'),'CLUT at',hex(at),'sha256',hashlib.sha256(res).hexdigest())

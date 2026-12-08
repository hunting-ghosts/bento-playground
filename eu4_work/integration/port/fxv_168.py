"""P168 exp8 FX button views (FX views worker), 1.6.8 native addresses (this directory is not translated by make_tree).

The native FX Settings page view (model page 0B, ctor 08149014, vtable 081A0A20) gets five vtable slots of ours; the
code is port/fxv_ui.c. Every slot is hash-guarded against its stock word and restored by the build's reversal check.
 slot 0  tick   08149427 -> fxv_tick   (native tick first; pending section, row layout, repaint request)
 slot 1  paint  08171C4D -> fxv_paint  (native children first; our part of the Mod FX view)
 slot 6  up     081456A1 -> fxv_up     (default no-op; effect list and track toggles)
 slot 7  accept 081456A3 -> fxv_accept (default 'no touches'; the view takes touches outside its children)
 slot 13 event  08149391 -> fxv_arrows (Left/Right in the Mod FX view; everything else native)
"""
FX_VT=0x081a0a20
SHIMMER_KEYS=0x081a03d0 # exp25: native FX Settings header key rows (4 x 8 u16), row 3 = Shimmer
SLOTS=((0,0x08149427,'fxv_tick'),(1,0x08171c4d,'fxv_paint'),(6,0x081456a1,'fxv_up'),(7,0x081456a3,'fxv_accept'),(13,0x08149391,'fxv_arrows'))
EXPORTS=['fxv_tick','fxv_paint','fxv_up','fxv_accept','fxv_arrows','fxv_toolbar','fxv_go']
def m4(base,BASE,asm,put,uu):
 import struct
 for slot,old,fn in SLOTS:
  a=FX_VT+4*slot
  assert struct.unpack_from('<I',base,a-BASE)[0]==old,hex(a)
  put(a,struct.pack('<I',uu[fn]|1),'P168 exp8 FX views: FX Settings view slot %d -> %s'%(slot,fn))
 # exp25 item 13 (mockup /tmp/sfx/mk.py): the native FX Settings header (provider 081363A0.., key rows at
 # 081A03D0: Mod FX, Delay, Reverb, Shimmer) - the Shimmer row's Shift 1AD / Shim Fbk 1AC move from encoders 1/2 to
 # 7/8. The view copies the rows into its template (+9538) and binds cell i of the active row to encoder i, so moving
 # the cells alone would have left them on encoders 1/2. Guarded by the exact stock row and its one literal.
 row=SHIMMER_KEYS+48
 assert base.count(struct.pack('<I',SHIMMER_KEYS))==1 and base[row-BASE:row+16-BASE]==struct.pack('<8H',0x1ad,0x1ac,0,0,0,0,0,0),'Shimmer key row'
 put(row,struct.pack('<8H',0,0,0,0,0,0,0x1ad,0x1ac),'exp25 Send FX: Shimmer Shift / Shim Fbk on encoders 7 / 8 (native header key row)')

# Native 1.6.8 addresses the test (test_fxviews.py) drives. This directory is not translated by make_tree, so these
# stay exact 1.6.8 addresses (the test file in integration/ would otherwise be address-translated like the sources).
VIEW_CTOR=0x08149014;VIEW_SETUP=0x081490f4;SET_SECTION=0x08172de6
UI_GET=0x08134a70;TRACK_HANDLE=0x08134dbc;MODEL_POST=0x08141ea4;TRACK_COLOUR=0x08142a04;REGISTRY_BUILD=0x08165848
FX_PAGE_NAV=0x08143d44;SLOT_COMMIT=0x08171d94
# run 16: track name getter (key 82), native cell encoder turn (cell, delta; 160 per value step), native fill, native children paint, root tab widgets (+CE divider flag)
NAME_GET=0x08134d6a;CELL_TURN=0x08173fa4;FILL=0x08168d62;CHILD_PAINT=0x08171c4c;ROOT_TAB_FLAGS=0x300366e8+0xa44+0xce
# run 21: the FX view's native event handler (slot 13 default): Left/Right send it the encoder-1 turn (AD)
VIEW_EVENT=0x08149390;HISTORY_RESET=0x0817442c

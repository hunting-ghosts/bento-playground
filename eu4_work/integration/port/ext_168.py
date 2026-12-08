"""Playground extension (code from the SD card in SRAM4), 1.6.8 native sites. See docs/ext/DESIGN.md.

This directory is not translated by make_tree: every address here is a 1.6.8 address.

M4 MPU (native setup 081150E0, HAL ConfigRegion 08115760; MPU_CTRL without PRIVDEFENA, all eight regions in use):
region 7 was 1FF0F000 / 8 KB / XN (a window into the system-memory ROM that no M4 code addresses: its only literal
is the one in this setup, and the emulator has no memory there). It becomes SRAM4 38000000 / 64 KB, read/write,
executable, shareable, bufferable, not cacheable (the M4 has no cache). Regions 0..6 are unchanged: AXI SRAM and D2
SRAM stay XN. In the setup only the region-7 base literal and the 22 bytes that store its size/AP, attributes and
number change; the native HAL call and everything around it stay.

Settings footer title: perf_ui.c (1.6.8) calls ext_title after it wrote the firmware label; hook 0 of a loaded
extension may append to it.
"""
MPU_LIT=0x08115250;MPU_AT=0x08115226;MPU_END=0x0811523c
MPU_OLD='strb.w r7,[sp,#8]; strb.w r4,[sp,#0xf]; strb.w r4,[sp,#0xe]; strb.w r5,[sp,#0xd]; movs r3,#7; strb.w r3,[sp,#1]'
MPU_NEW='movw r3,#0xf; movt r3,#0x300; str r3,[sp,#8]; mov.w r3,#0x1000100; str r3,[sp,#0xc]; movs r3,#7; strb.w r3,[sp,#1]'
EXPORTS=['ext_poll','ext_hook','ext_title','drum_view_tick','drum_view_takes','drum_view_down','drum_view_up','undo_gate','ext_drum','ext_fx_picture','diag_transport','ext_ui','nav_event','bars_bind','bars_registry','piano_one_shot','locks_ratchet_get'] # exp30: + names seqview.c calls
# exp28 Drummer: step view (page 27) class vtable, slot 0 tick; the Undo snapshot call inside the native bulk note delete
STEP_VT=0x081a171c;STEP_TICK=0x0815eed9;DELETE_SNAPSHOT=0x081386e6;SNAPSHOT=0x08134d38
# tests (test_ext.py): MPU setup, MPU register block, loader state word, SRAM4, application image base
MPU_SETUP=0x081150e0;MPU_REGS=0xe000ed90;EXT_STATE=0x24048a5c;EXT_BASE=0x38000000;EXT_SIZE=0x10000;FW_BASE=0x08040000
# exp30 Snare tearing (docs/ext/DESIGN.md "exp30: Snare"): M7 MPU setup 0804FA00 (HAL ConfigRegion 080447C0, enable 4 =
# PRIVDEFENA). Region 9 = the 8 KB FMC NE1 device at 60000000 (Device, shareable, XN, RW); the rest of the FMC NOR/PSRAM
# range 60002000..7FFFFFFF stays in the default map = Normal memory, where the Cortex-M7 may read speculatively. A stray
# speculative read there goes to the FMC with NE1 timings and holds up the SDRAM behind the same controller (LTDC
# frame buffer). Region 9 grows to 512 MB (60000000..7FFFFFFF) with its own unchanged attributes: the device keeps exactly
# its stock memory type, the unused FMC range becomes Device (never read speculatively). Same length: the size byte comes
# from r1 through the 16-bit strb on r0 (= sp) instead of r6 (r6 = 12 is still needed by regions 11/12).
M7_R9=0x0804fafc;M7_R9_END=0x0804fb10
M7_R9_OLD='mov.w r1,#0x60000000; mov r0,sp; str r4,[sp,#0xc]; str r1,[sp,#4]; movs r1,#9; strb.w r6,[sp,#8]; strb.w r1,[sp,#1]'
M7_R9_NEW='mov.w r1,#0x60000000; mov r0,sp; str r4,[sp,#0xc]; str r1,[sp,#4]; movs r1,#28; strb r1,[r0,#8]; movs r1,#9; strb r1,[r0,#1]; nop'
def m7(base,BASE,asm,put):
 old=asm(M7_R9_OLD,M7_R9);new=asm(M7_R9_NEW,M7_R9)
 assert len(old)==len(new)==M7_R9_END-M7_R9 and base[M7_R9-BASE:M7_R9_END-BASE]==old,('M7 MPU region 9 stores',len(old),len(new))
 assert base[M7_R9_END-BASE:M7_R9_END+4-BASE]==asm('bl 0x080447c0',M7_R9_END),'M7 MPU region 9 HAL call'
 put(M7_R9,new,'exp30 Snare tearing: M7 MPU region 9 (FMC NE1 device, Device/S/XN) 8 KB -> 512 MB: no speculative M7 reads into 60002000..7FFFFFFF')
def m4(base,BASE,asm,put,uu):
 import struct
 # region 7 sequence: ldr r3,=1FF0F000; str r3,[sp,#4]; <size/attrs/number>; mov r0,sp; bl ConfigRegion
 assert base[MPU_AT-4-BASE:MPU_AT-BASE]==asm('ldr r3,[pc,#0x2c]; str r3,[sp,#4]',MPU_AT-4),'MPU region 7 base load'
 assert struct.unpack_from('<I',base,MPU_LIT-BASE)[0]==0x1ff0f000,'MPU region 7 literal (also in the M7 and disk-mode setups, which stay)'
 old=asm(MPU_OLD,MPU_AT);new=asm(MPU_NEW,MPU_AT)
 assert len(old)==len(new)==MPU_END-MPU_AT and base[MPU_AT-BASE:MPU_END-BASE]==old,('MPU region 7 stores',len(old),len(new))
 assert base[MPU_END-BASE:MPU_END+6-BASE]==asm('mov r0,sp; bl 0x08115760',MPU_END),'MPU region 7 HAL call'
 put(MPU_LIT,struct.pack('<I',0x38000000),'ext: M4 MPU region 7 base 1FF0F000 -> SRAM4 38000000')
 put(MPU_AT,new,'ext: M4 MPU region 7 64 KB, AP full, executable, S=1 C=0 B=1 (was 8 KB XN)')
 # exp28 Drummer: step view tick (native first, then the extension), and the Undo gate of the native bulk note delete
 assert struct.unpack_from('<I',base,STEP_VT-BASE)[0]==STEP_TICK and struct.unpack_from('<I',base,STEP_VT+48-BASE)[0]==0x0815f3ad,'step view vtable'
 put(STEP_VT,struct.pack('<I',uu['drum_view_tick']|1),'exp28 Drummer: step view tick slot 0 -> drum_view_tick (native tick first)')
 # exp32 Drummer: the view's touch slots 4 (down), 6 (up), 7 (takes); native unless the Drummer view is shown
 for slot,old,name in ((4,0x0815f049,'drum_view_down'),(6,0x0815f1f1,'drum_view_up'),(7,0x081456a3,'drum_view_takes')):
  assert struct.unpack_from('<I',base,STEP_VT+4*slot-BASE)[0]==old,('step view vtable slot',slot)
  put(STEP_VT+4*slot,struct.pack('<I',uu[name]|1),'exp32 Drummer: step view slot %d -> %s (Fill cell tap)'%(slot,name))
 assert base[DELETE_SNAPSHOT-BASE:DELETE_SNAPSHOT+4-BASE]==asm('bl %#x'%SNAPSHOT,DELETE_SNAPSHOT),'bulk delete snapshot call'
 put(DELETE_SNAPSHOT,asm('bl %#x'%uu['undo_gate'],DELETE_SNAPSHOT),'exp28 Drummer: bulk note delete Undo snapshot through undo_gate (skipped only while the Drummer writes)')

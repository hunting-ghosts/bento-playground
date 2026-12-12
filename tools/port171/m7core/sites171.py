"""Package 3 (port 1.7.1): every M7 integration site of the Playground full build as an m7core hook.

The 1.6.x full build (K16 layer + build_fx.py + kick_build.py + step_locks.py + plock_hooks.py + conditions.py) patched
about 45 places in the stock audio core and branched to adapters in bank-1 caves. On 1.7.1 those caves are stock code,
so each site becomes a hook of m7core171.py and its adapter moves into m7core.bin (module 'sites', generated from this
table): the resident part keeps only a register-transparent veneer (`push {r0,r1}; ldr r0,=T+4i; ldr r0,[r0];
str r0,[sp,#4]; pop {r0,pc}`: no register, flag or stack change) and, for mid-function sites, a resident stock replay
as T's start value. Without m7core.bin every site therefore runs exactly the stock instructions.

Entry fields:
  name   hook name (m7core171 HOOKS / m7core_api.h enum)
  kind   'jmp'  : the instructions `old` at `site` become `b.w veneer` (+ nops); T default = resident replay of `old`
                  (or `replay`) and a branch to `back`
         'bl'   : `bl stock` at `site` becomes `bl veneer`; T default = stock
         'vt'   : vtable word at `site` (stock) becomes the veneer; T default = stock
         'patch': plain guarded instruction patch (no hook, no module code)
  body   the module adapter (asm, ';'-separated). Macros: CALL(0xADDR) = call a native from SDRAM (lr = return, no other
         register touched), JMP(0xADDR) / JMP(BACK) / JMP(STOCK) = tail jump (`ldr.w pc,=`), @label = function-local
         label; P/R = integer save/restore (64-byte frame), PF/RF = with d0-d7 (128-byte frame). Calls to our own code are
         plain `bl symbol` (all in SDRAM). Without a body: `fn` names a module function used directly as the hook.
  note   1.6.1 site and the evidence for 1.7.1 (tools/port171 scr6/win.py windows, scr5/fcmp.py functions).
Adapters are the 1.6.x ones (build_fx.py, step_locks.py, plock_hooks.py, conditions.py, kick_build.py, input.s) with
1.7.1 addresses; changed native object offsets are marked in the notes. GPL-3.0-or-later."""
from pathlib import Path
import re
H=Path(__file__).resolve().parent
P='push.w {r0-r12,lr}; mrs r0,APSR; push {r0,r1}; '
R='pop {r0,r1}; msr APSR_nzcvq,r0; pop.w {r0-r12,lr}; '
PF=P+'vpush {d0-d7}; '
RF='vpop {d0-d7}; '+R
ES='push.w {r0-r3,r12,lr}; vpush {d0-d7}; '      # evaluator: it keeps r12/s1-s12 for its callers
ER='vpop {d0-d7}; pop.w {r0-r3,r12,lr}; '
def S(name,kind,site,old=None,back=None,stock=None,replay=None,body=None,fn=None,new=None,note=''):
 return dict(name=name,kind=kind,site=site,old=old,back=back,stock=stock,replay=replay,body=body,fn=fn,new=new,note=note)
INPUT_S=None   # filled by input_body() from the translated tree (k16_work/bento_controls/input.s)
SITES=[
 # --- audio block / sequencer -------------------------------------------------------------------------------------
 S('arp','bl',0x080596ee,stock=0x08067740,
   body=PF+'add.w r0,r8,#8; ldrb r1,[r0,#0x38]; cbz r1,@free; bl arp_clock; @free: ldr r0,[r5,#0x34]; movs r1,#0; bl arp_block; '+RF+'JMP(STOCK)',
   note='P28 arp (1.6.1 08057D26 bl 080654A0): function 08059680 same shape, r8 engine / r5 context (session 5), graph 08067740 40/40'),
 S('rt_seg','bl',0x080622e8,stock=0x080629a0,
   body='push {r0,r1,r2,r3,r4,lr}; ldr r4,[sp,#24]; sub sp,#8; str r4,[sp]; CALL(0x080629a0); str r4,[sp]; ldr r0,[sp,#8]; ldr r1,[sp,#12]; ldr r2,[sp,#16]; ldr r3,[sp,#20]; bl rt_block; add sp,#8; pop {r0,r1,r2,r3,r4,pc}',
   note='R6.13 ratchet hits after each segment (1.6.1 080601E8): renderer 080629A0 60/60, only caller'),
 S('live_render','jmp',0x080629a0,old='push.w {r4,r5,r6,r7,r8,r9,r10,r11,lr}',back=0x080629a4,
   body=PF+'sub sp,#8; ldr r0,[sp,#136]; str r0,[sp]; ldr r0,[sp,#80]; ldr r1,[sp,#84]; ldr r2,[sp,#88]; ldr r3,[sp,#92]; bl live_render; add sp,#8; '+RF+'push.w {r4,r5,r6,r7,r8,r9,r10,r11,lr}; JMP(BACK)',
   note='EU10 timed-note renderer entry (1.6.1 08060820): 258/260 instructions identical (2 = literal data)'),
 S('note_gate','jmp',0x08062ce4,old='ldrb.w r3,[sp,#0x29]',back=0x08062ce8,
   body=PF+'mov r0,r8; ldrh.w r1,[sp,#170]; ldrh.w r2,[sp,#184]; bl live_skip; cmp r0,#0; bne @skip; mov r0,r8; ldrb.w r1,[sp,#169]; bl note_condition; cmp r0,#1; beq @play; cmp r0,#0; beq @skip; '+RF+
        P+'mov r0,r8; ldrb.w r1,[sp,#105]; bl condition_decide; cmp r0,#0; beq @skip2; cmp r0,#1; beq @play2; '+R+'ldrb.w r3,[sp,#0x29]; JMP(BACK); '
        '@play2: '+R+'movs r3,#0; JMP(BACK); @skip2: '+R+'JMP(0x08062b62); @play: '+RF+'movs r3,#0; JMP(BACK); @skip: '+RF+'JMP(0x08062b62)',
   note='EU10 live_skip + exp5 note_condition, then T2 condition_decide (1.6.1 08060B64 -> 080D2000 gate); skip target 080609E2 -> 08062B62 30/30; same renderer function'),
 S('accepted','jmp',0x08062d1a,old='bl 0x08061920; ldr.w r3,[sb,#0x6c0]',back=0x08062d22,
   body=PF+'ldr r4,[sp,#188]; mov r0,r8; mov r1,r4; bl locks_native_filter; str r0,[sp,#188]; mov r0,r8; mov r1,r4; add r2,sp,#72; bl rt_note; mov r0,r8; ldr r1,[sp,#132]; ldrh.w r2,[sp,#170]; ldr r3,[sp,#188]; bl mel_pending; '+RF+
        P+'ldr r0,[sp,#124]; bl lock_pending; ldr r0,[sp,#8]; ldr r1,[sp,#68]; ldr r2,[sp,#64]; bl lock_route; '+R+'CALL(0x08061920); '+
        P+'movs r0,#0; bl lock_pending; '+R+PF+'bl mel_pending_clear; '+RF+'ldr.w r3,[sb,#0x6c0]; JMP(BACK)',
   note='accepted native hit (1.6.1 08060B9A/9E): EU10 locks_native_filter/rt_note/mel_pending, L3 lock_pending/lock_route around the note-on 08061920, P14 mel_pending_clear; frame identical (renderer 258/260)'),
 S('lock_sequence','jmp',0x080631c0,old='ldrb.w r3,[r0,#0x20]',back=0x080631c4,
   body='push.w {r0-r12,lr}; mrs r1,APSR; push {r1,r2}; bl lock_sequence; pop {r1,r2}; msr APSR_nzcvq,r1; pop.w {r0-r12,lr}; ldrb.w r3,[r0,#0x20]; JMP(BACK)',
   note='L3 plock sequence (1.6.1 08061040): window 12/12 both sides'),
 S('restart','jmp',0x080638c0,old='push.w {r4,r5,r6,r7,r8,r9,lr}',back=0x080638c4,
   body=PF+'ldr r0,[sp,#72]; bl live_restart; '+RF+P+'ldr r0,[sp,#8]; bl condition_loop; '+R+'push.w {r4,r5,r6,r7,r8,r9,lr}; JMP(BACK)',
   note='EU10 live_restart + T2 condition_loop (1.6.1 08061740): window 12/12'),
 S('queue','jmp',0x080678a0,old='ldr.w r3,[r0,#0x600]',back=0x080678a4,
   body=P+'ldr r0,[sp,#8]; ldr r1,[sp,#12]; bl lock_queue; ldr r0,[sp,#8]; ldr r1,[sp,#12]; bl mel_queue; '+R+'ldr.w r3,[r0,#0x600]; JMP(BACK)',
   note='L3 lock_queue + P14 mel_queue (1.6.1 08065600): function 60/60'),
 # --- generic melodic voices (P14 / P15) ---------------------------------------------------------------------------
 S('p15_begin','jmp',0x0807cf88,old='mov sl,r5; ldr r7,[sp,#0x20]',back=0x0807cf8c,
   body=PF+'mov r0,r4; mov r1,r8; bl motion_send_begin; mov r0,r4; mov r1,r8; bl mel_send_begin; '+RF+'mov sl,r5; ldr r7,[sp,#0x20]; JMP(BACK)',
   note='P15 begin isolated note sends (1.6.1 0807A7C8): window 12/12'),
 S('p14_ctx','bl',0x0807cfce,stock=0x0807d7c0,
   body=PF+'ldr r0,[sp,#72]; ldr r1,[sp,#76]; bl mel_context; ldr r0,[sp,#72]; ldr r1,[sp,#76]; ldr r2,[sp,#140]; bl mel_send_voice; str r0,[sp,#140]; '+RF+'JMP(STOCK)',
   note='P14 bind per-voice evaluation context (1.6.1 0807A80E bl 0807B000 -> 0807D7C0 30/30)'),
 S('p14_leave','jmp',0x0807cfd2,old='b 0x0807cfa0; nop.w',back=None,replay='b.w 0x0807cfa0',
   body=PF+'bl mel_send_voice_end; bl mel_context_clear; '+RF+'JMP(0x0807cfa0)',
   note='P14 leave per-voice context (1.6.1 0807A812 `b 0807A7E0` -> 0807CFD2 `b 0807CFA0`, 30/30); the 2 bytes after it are padding (nop.w at 0807CFD4, no branch targets 0807CFD4..D8)'),
 S('sends_ad','bl',0x0807d280,stock=0x0807e8a0,fn='motion_send_dispatch',
   note='native A-D send routes on generic instrument tracks (1.6.1 0807AAC0 bl 0807C120 -> 0807E8A0 30/30)'),
 S('p15_publish','jmp',0x0807d320,old='ldr r3,[r4,#0x3c]; cbz r3,0x0807d32c',back=0x0807d324,replay='ldr r3,[r4,#0x3c]; cbz r3,@z; b.w BACK; @z: b.w 0x0807d32c',
   body=PF+'mov r0,r4; bl mel_send_end; '+RF+'ldr r3,[r4,#0x3c]; cbz r3,@z; JMP(BACK); @z: JMP(0x0807d32c)',
   note='P15 publish isolated send submixes (1.6.1 0807AB60): window 12/12; cbz replayed exactly (1.6.x used cmp)'),
 S('p14_gain','jmp',0x0807d964,old='ldrb.w r3,[r5,#0x161]',back=0x0807d968,
   body=PF+'mov r0,r4; mov r1,r7; bl mel_level; '+RF+'ldrb.w r3,[r5,#0x161]; JMP(BACK)',
   note='P14 voice gain before native pan/mix (1.6.1 0807B1A4): window 12/12'),
 S('p14_capture','jmp',0x0807e876,old='mov r0,r7; bl 0x080807a0',back=0x0807e87c,
   body=PF+'mov r0,r7; mov r1,r4; bl mel_attach; '+RF+'mov r0,r7; CALL(0x080807a0); JMP(BACK)',
   note='P14 capture locks on an initialized melodic voice (1.6.1 0807C0F6, callee 0807E020 -> 080807A0 30/30)'),
 S('p14_note','jmp',0x08081360,old='ldr r3,[r0]; push.w {r4,r5,r6,r7,r8,r9,r10,lr}',back=0x08081366,
   body=PF+'ldr r0,[sp,#72]; ldr r1,[sp,#76]; bl mel_note; '+RF+'ldr r3,[r0]; push.w {r4,r5,r6,r7,r8,r9,r10,lr}; JMP(BACK)',
   note='P14 generic melodic note capture (1.6.1 0807EBE0): window 12/12'),
 # --- pad module (CH6 chord pads, R6.6 transpose, P1 fixed velocity) ----------------------------------------------
 *[S('ch6_'+n,'bl',a,stock=0x080a41a0,
     body=args+'; push {r0,r1,r2,r3,r4,lr}; bl '+tr+'; cmp r0,#0; pop {r0,r1,r2,r3,r4,lr}; it ne; bxne lr; b.w '+fn,
     note='CH6 chord pad audition via transpose (1.6.1 %08X): post 080A41A0 (0809ECA0 30/30) with r0 router, r1 record; '
          'r4 = pad index in both (1.7.1 stores velocity at r5+0x34+4*r4); 1.7.1 builds the record differently around the call (type byte, velocity slot) - medium'%o)
   for n,a,o,args,tr,fn in [('press',0x080880fe,0x08084918,'mov r2,r4; movs r3,#0','tr_press','chord_press'),
                            ('press_layer',0x08088134,0x0808494e,'mov r2,r4; movs r3,#1','tr_press','chord_press'),
                            ('release',0x08087946,0x0808414a,'movs r2,#0','tr_release','chord_release'),
                            ('release_layer',0x0808797c,0x08084180,'movs r2,#1','tr_release','chord_release')]],
 S('perf_press','bl',0x08088fd6,stock=0x08087f40,
   body='push {r0,r1,r2,r3,r12,lr}; mov r0,r1; bl perf_press; pop {r0,r1,r2,r3,r12,lr}; JMP(STOCK)',
   note='P1 fixed velocity (1.6.1 080857D6 bl 08084760 -> 08087F40 28/30: pad object offsets +0x32 -> +0x74, +0x490 -> +0x4D0; perf_press reads only the record r1)'),
 *[S('p15_env%d'%k,'bl',a,stock=0x080a5f60,
     body=ES+'movs r1,#%d; bl mel_envelope; cmp r0,#0; '%k+ER+'beq @n; vldr s0,[r0,#0x3c]; bx lr; @n: JMP(STOCK)',
     note='P15 envelope phase entry (1.6.1 %08X bl 0809FD80): window 12/12'%o) for a,o,k in [(0x0808af3a,0x0808773a,7),(0x0808b2ae,0x08087aae,9)]],
 # --- input packets (K16 hold controls, W22 PLAY bank) ------------------------------------------------------------
 S('play_bank','jmp',0x08090dfc,old='movw r7,#0x24f2',back=0x08090e00,body='@W22',
   note='W22 PLAY-bank transitions (1.6.1 0808D0DC `movw r7,#0x141a`): raw-packet handler 08090DA0; input object grew by '
        '0x10D8 between +0x1321 and +0x1328 (1.6.1 +0x1328/+0x1330/+0x141A/+0x144A -> +0x2400/+0x2408/+0x24F2/+0x2522): '
        'modifier mask +0x1338 -> +0x2410; transport pointer +0x8C8 -> +0x8D0 (site context); queue 2401BD3C -> 2401C92C and '
        'enqueue 08082220 -> 08085840 40/40. Transport +0x40 (running) not re-verified'),
 S('pad_input','jmp',0x08090f1e,old='cmp r4,r3; beq 0x08090f10',back=None,replay='cmp r4,r3; beq @e; b.w 0x08090f22; @e: b.w 0x08090f10',body='@INPUT',
   note='K16 hold controls input.s (1.6.1 0808D1FE): loop identical (r4 new, r3 old, r7 pad, fp receiver); PAD_NEXT 08090F10, '
        'PAD_CHANGED 08090F22; modifier mask receiver+0x2410 (see play_bank); MODEL 30025AE0 +0x12C/+0x13C below +0x19CC = unchanged'),
 # --- message loop / sequencer track (L3 step locks, CH11 routes, K7 drum engines) --------------------------------
 S('lock_note','jmp',0x08092950,old='ldrb.w r3,[sp,#0x28]',back=0x08092954,
   body=P+'mov r0,r4; add r1,sp,#104; bl lock_note; '+R+'ldrb.w r3,[sp,#0x28]; JMP(BACK)',
   note='L3 lock_note (1.6.1 0808E9F0): message function 08092900 prologue identical apart from register renaming, r4 = this, record sp+0x28 both'),
 S('route','bl',0x080932ee,stock=0x08096580,
   body='push {r0,r1,r2,lr}; bl kick_route; cmp r0,#0; pop {r0,r1,r2,lr}; beq @n; bx lr; @n: JMP(STOCK)',
   note='CH11 synth destinations in the 0x3F route command (1.6.1 0808F38E): context identical, 08096580 60/60'),
 S('lock_command','jmp',0x080932fc,old='ldr r2,[sp,#0x34]; uxth r3,r2',back=0x08093300,
   body=P+'mov r0,r4; add r1,sp,#104; bl lock_command; cmp r0,#0; bne @u; '+R+'ldr r2,[sp,#0x34]; uxth r3,r2; JMP(BACK); @u: '+R+'JMP(0x08092940)',
   note='L3 plock command (1.6.1 0808F39C, used -> loop 0808E9E0 = 08092940): same function as lock_note'),
 S('sends_end_a','jmp',0x08092c82,old='movs r0,#1; add sp,#0x44',back=0x08092c86,
   body=PF+'mov r0,r4; bl motion_pad_finish; '+RF+'movs r0,#1; add sp,#0x44; JMP(BACK)',
   note='L3 sends_end via Pad Send Motion (1.6.1 0808ED22): window after 12/12'),
 S('sends_begin','jmp',0x08093ba0,old='add.w sb,r6,#0xe30',back=0x08093ba4,
   body=PF+'mov r0,r4; bl motion_pad_start; '+RF+'add.w sb,r6,#0xe30; JMP(BACK)',
   note='L3 sends_begin (1.6.1 0808FC40 `addw r8,r5,#0xe1c` = target of the bne.w at 0808ED1E -> 08092C7E bne.w 08093BA0); '
        'registers renamed, the r1-object offset 0xE1C -> 0xE30 (not used by sends_begin: it gets r4 = this)'),
 S('sends_end_b','jmp',0x08093c40,old='movs r0,#1; add sp,#0x44',back=0x08093c44,
   body=PF+'mov r0,r4; bl motion_pad_finish; '+RF+'movs r0,#1; add sp,#0x44; JMP(BACK)',
   note='L3 sends_end after the track loop (1.6.1 0808FCC2 after bl 08093780 -> 08093C3C bl 08097720)'),
 S('kick_render','jmp',0x080957c0,old='push.w {r4,r5,r6,r7,r8,r9,r10,r11,lr}',back=0x080957c4,
   body=PF+'ldr r0,[sp,#72]; ldr r1,[sp,#76]; ldr r2,[sp,#128]; ldr r3,[sp,#132]; bl kick_render; cmp r0,#0; beq @s; '+RF+'movs r0,#1; bx lr; @s: '+RF+'push.w {r4,r5,r6,r7,r8,r9,r10,r11,lr}; JMP(BACK)',
   note='K7 per-voice render entry (1.6.1 08091820): 60/60; both callers 08093C2E/08093F38 pass r0..r3 + two stack words as 1.6.1'),
 *[S('lock_voice_'+n,'jmp',a,old=old,back=a+4,
     body=P+'vpush {d0-d7}; mov r0,r4; mov r1,r5; bl lock_voice; mov r0,r4; mov r1,r5; bl rt_voice; mov r0,r4; mov r1,r5; bl kick_voice; vpop {d0-d7}; '+R+old+'; JMP(BACK)',
     note='L3 lock_voice + R6.16 rt_voice + K7 kick_voice (1.6.1 %08X): window 12/12'%o)
   for n,a,o,old in [('a',0x08097c7a,0x08093cda,'ldrb.w r3,[r5,#0x625]'),('b',0x08098a7e,0x08094ade,'vldr s15,[r5,#0x104]')]],
 S('evaluate','jmp',0x080a5f60,old='ldr r3,[r0,#0x30]; cmp r3,#0',back=0x080a5f64,body='@EVAL',
   note='parameter evaluator entry (1.6.1 0809FD80, 40/40): P14 per-voice filter guard -> L3 edited_evaluate -> plock lock_evaluate -> native'),
 # --- mixer (P15 sends, CH9 meter) ---------------------------------------------------------------------------------
 S('p15_prepare','bl',0x080a66ec,stock=0x0805d800,
   body=PF+'mov r0,r5; mov r1,r6; bl motion_send_prepare; mov r0,r5; mov r1,r6; bl mel_send_prepare; '+RF+'JMP(STOCK)',
   note='P15 track gain snapshot (1.6.1 080A050C bl 0805BC40 -> 0805D800 30/30): strip render identical up to the site'),
 S('p15_duck','bl',0x080a6706,stock=0x08065880,
   body=PF+'mov r0,r5; bl mel_send_duck; '+RF+'JMP(STOCK)',note='P15 duck snapshot (1.6.1 080A0526 bl 080635E0 -> 08065880 30/30)'),
 *[S('p15_mix','bl',a,stock=0x0805d800,body='push {r3,lr}; mov r3,r5; bl motion_send_mix; pop {r3,pc}',
     note='P15 per-note send bus mix (1.6.1 %08X)'%o) for a,o in [(0x080a6712,0x080a0532),(0x080a671e,0x080a053e)]],
 *[S('ch9_'+n,'patch',a,old=old,new=new,note='CH9 meter after Track FX (1.6.1 %08X): '%o+why)
   for n,a,o,old,new,why in [('offset',0x080a673c,0x080a055c,'vldr s16,[r5,#0x70]; movs r3,#0','movs r3,#0; vmov s16,r3','meter offset 0 (post-level buffer)'),
                             ('buffer',0x080a6746,0x080a0566,'mov r0,r6','mov r0,r4','meter the post-level, post-Track-FX buffer'),
                             ('type2',0x080a67a0,0x080a05c0,'vldr s16,[r5,#0x28]','b 0x080a673c; nop','other track type: same zero offset'),
                             ('type3',0x080a67c0,0x080a05e0,'vldr s16,[r5,#0x40]','b 0x080a673c; nop','other track type: same zero offset')]],
 # exp3n (8 Dec): the Wavetable Analog (A1) sites analog_enter / analog_osc (vtables 080B54A0 / 080B50A4) are gone:
 # the 1.7.1 Playground plays Wavetable as 1010 ships it
 # --- exp3p Wavetable On/Off (WT1 / WT2 / Sub; kick.cpp wt_enter / wt_gain, UI kick_ui.c wt_set) --------------------
 S('wt_enter','vt',0x080b54a0,stock=0x080a0341,
   body='push {r0,r1,r2,r3,r12,lr}; bl wt_enter; pop {r0,r1,r2,r3,r12,lr}; JMP(STOCK)',
   note='exp3p Wavetable voice render (vtable 080B54A0 slot 0 = 080A0340, the former analog_enter site): voice and Off mask of its track'),
 S('wt_gain_osc','bl',0x08084a4a,stock=0x08050180,
   body='push {r4,lr}; CALL(0x08050180); mov r0,r4; bl wt_gain; pop {r4,pc}',
   note='exp3p WT oscillator render 08084980: level -> gain (bl 08050180 after the level evaluate 080A5F60 of osc+B0), r4 = oscillator; gain 0 when Off (stock Level-0 path)'),
 S('wt_gain_sub','bl',0x080a63cc,stock=0x08050180,
   body='push {r4,lr}; CALL(0x08050180); mov r0,r4; bl wt_gain; pop {r4,pc}',
   note='exp3p sub oscillator render 080A63A0 (vtable 080B56EC slot 0): level -> gain (bl 08050180 after the evaluate of sub+44), r4 = sub (voice+4C); gain 0 when Off'),
]
W22=('push.w {r0-r12,lr}; sub sp,#24; mov r11,r4; ldr r8,=0x24048ca0; ldr r0,[r8]; ldr r1,=0x31534d42; cmp r0,r1; bne @done; '
 'movs r6,#0; ldrb r0,[r8,#12]; cmp r0,#1; bne @state; add.w r0,r11,#0x2000; ldrh r0,[r0,#0x410]; cmp r0,#1; bne @state; '
 'ldr.w r0,[r11,#0x8d0]; cbz r0,@state; ldrb r0,[r0,#0x40]; cbz r0,@state; movs r6,#1; @state: ldrb r0,[r8,#13]; cmp r0,r6; beq @done; '
 'ldr r0,=0x2401c92c; ldr r0,[r0]; add.w r1,r0,#0x2000; ldr r2,[r1,#0x1a0]; ldr r3,[r1,#0x180]; subs r2,r2,r3; cmp r2,#224; bhs @full; '
 'movs r1,#254; str r1,[sp]; ldr r1,=0x314d5442; str r1,[sp,#4]; ldr r1,=0x31544d50; str r1,[sp,#8]; str r6,[sp,#12]; movs r1,#11; '
 'str r1,[sp,#16]; ldr r1,=0x31525442; str r1,[sp,#20]; mov r1,sp; CALL(0x08085840); strb r6,[r8,#13]; b @done; '
 '@full: ldr r0,[r8,#8]; adds r0,#1; str r0,[r8,#8]; @done: add sp,#24; pop.w {r0-r12,lr}; movw r7,#0x24f2; JMP(BACK)')
EVAL=('ldr r1,=0x24041fc0; ldr r2,[r1]; ldr r3,=0x324c5545; cmp r2,r3; bne @legacy; ldr r1,[r1,#4]; cbz r1,@legacy; ldr r1,[r1,#16]; '
 'cbz r1,@legacy; ldr r2,[r1,#80]; cbz r2,@legacy; subs r3,r0,r2; movw r2,#0x5c4; cmp r3,r2; beq @check; adds r2,#0x48; cmp r3,r2; '
 'beq @check; adds r2,#0x48; cmp r3,r2; beq @check; adds r2,#0x48; cmp r3,r2; beq @check; adds r2,#0x48; cmp r3,r2; bne @legacy; '
 '@check: '+ES+'bl mel_evaluate; cmp r0,#0; '+ER+'beq @legacy; vldr s0,[r0,#0x3c]; bx lr; '
 '@legacy: ldr r1,=0x24046000; ldr r2,[r1,#16]; cbz r2,@l3; '+ES+'bl edited_evaluate; cmp r0,#0; '+ER+'beq @l3; vldr s0,[r0,#0x3c]; bx lr; '
 '@l3: ldr r1,=0x24048c60; ldr r2,[r1,#4]; cbz r2,@native; ldr r2,[r1,#12]; cbz r2,@native; ldr r2,[r2]; cbz r2,@native; ldr r3,[r0]; '
 'cmp r3,r2; bne @native; '+ES+'bl lock_evaluate; cmp r0,#0; '+ER+'beq @native; vldr s0,[r0,#0x3c]; bx lr; '
 '@native: ldr r3,[r0,#0x30]; cmp r3,#0; JMP(BACK)')
def _asm_block(text,start_marker):
 i=text.index(start_marker)+len(start_marker);j=text.index('"""',i)
 return [l.split('//')[0].strip() for l in text[i:j].splitlines()]
MASK_OLD=('add.w r0,r11,#0x1000','ldrh r0,[r0,#0x338]')
MASK_NEW='add.w r0,r11,#0x2000; ldrh r0,[r0,#0x410]'   # receiver modifier mask: 1.6.1 +0x1338 -> 1.7.1 +0x2410
def input_body(tree):
 """the pad-input chain of the 1.6.x full build at 1.7.1 site 08090F1E, as one adapter:
 Kit/Seq ownership (kit_seq_input.py, the first adapter at the site) -> K16 hold controls input.s, whose modifier-mask
 load is the W21 branch (build_fx.py play_input at input.s+0x42: PLAY held + transport running = silent mute request,
 'consumed' = input.s+0x106) -> stock. Every receiver+0x1338 load becomes +0x2410; enqueue 08085840 is a far CALL."""
 T=Path(tree)
 # 1. Kit/Seq prelude
 ks=[l for l in _asm_block((T/'eu4_work/integration/kit_seq_input.py').read_text(),'payload = code("""') if l]
 out=[]
 k=0
 while k<len(ks):
  l=ks[k].replace(' ','')
  if l=='add.wr0,r11,#0x1000' and ks[k+1].replace(' ','')=='ldrhr0,[r0,#0x338]':out.append(MASK_NEW);k+=2;continue
  x=ks[k]
  if x.replace(' ','')=='bl0x08085840':x='CALL(0x08085840)'
  elif x.replace(' ','')=='b.w0x08090f10':x='JMP(0x08090f10)'
  elif x.replace(' ','')=='b.w0x080d0000':x='b @input'
  elif x.endswith(':'):x='@ks_'+x[:-1]+':'
  else:x=re.sub(r'\b(native|fresh|request|full|consumed)\b',r'@ks_\1',x) if x.split()[0] in ('b','beq','bne','bhi','bhs','blo','bls') else x
  out.append(x);k+=1
 assert not any('0x080d' in x or '0x338' in x for x in out),out
 # exp3m nav2 (8 Dec, NAV_V2.md "A - offen"): gate byte +14 = 2 is the 2:8 second level of the M4 (ext nav2.c):
 # the pads are silent and go to the M4 as the Kit/Seq records (press 12 / release 13, tail byte +15 = nav2's tag), also
 # while a page button (a K16 modifier) is held - the modifier check is skipped for it. Byte +14 = 1 (Kit/Seq) unchanged.
 g=[x.replace(' ','') for x in out]
 i=next(k for k in range(len(g)-5) if g[k:k+6]==['ldrbr0,[r8,#14]','cmpr0,#1','bne@ks_native','ldrhr0,[r8,#4]','tstr0,r10','bne@ks_native'])
 assert out[i+6]==MASK_NEW and g[i+7:i+9]==['cmpr0,#0','bne@ks_native'],out[i:i+9]
 out[i:i+9]=['ldrb r0,[r8,#14]','subs r0,#1','cmp r0,#1','bhi @ks_native','ldrh r1,[r8,#4]','tst r1,r10','bne @ks_native',
             'cbnz r0,@ks_level',MASK_NEW,'cmp r0,#0','bne @ks_native','@ks_level:']
 # 2. input.s with the W21 branch at its fresh-press modifier load
 src=(T/'k16_work/bento_controls/input.s').read_text()
 lines=[l.split('//')[0].strip() for l in src.splitlines()];lines=[l for l in lines if l]
 sub={'@STATE@':'0x24048ca0','@STATE_MAGIC@':'0x31534d42','@EVENT_MAGIC@':'0x314d5442','@EVENT_TAIL@':'0x31525442',
      '@PRODUCER_GLOBAL@':'0x2401c92c','@ENQUEUE@':'0x08085841','@PAD_NEXT@':'0x08090f11','@PAD_CHANGED@':'0x08090f23',
      '@TRACKS_MASK@':'0x2000','@LAUNCH_MASK@':'0x1000','@MIXER_MASK@':'0x400','@MODIFIERS_MASK@':'0x3400'}
 # build_fx.py of the 1.6.x full build also edits the inherited input code (found in package 4, session 8):
 #  'Workflow: remove PROJ from pad modifiers' (and.w #0x3500 -> #0x3400: PROJ is navigation only) and
 #  'P26 LAUNCH hold: pads go to the native Launch page' (beq launch -> beq passthrough, 1.6.1 build 080D005C 18d0 -> 5ad0,
 #  target 080D0114 = passthrough, checked in the 1.6.1 reference image). Both are applied here.
 W21=('add.w r0,r11,#0x2000; ldrh r0,[r0,#0x410]; cmp r0,#1; bne @w21_ordinary; ldr.w r1,[r11,#0x8d0]; cbz r1,@w21_ordinary; '
  'ldrb r1,[r1,#0x40]; cbz r1,@w21_ordinary; add.w r0,r8,#16; ldrb r6,[r0,r7]; cmp r6,#15; bhi @w21_ordinary; '
  'orr.w r9,r9,r10; strh r9,[r8,#4]; ldr r0,=0x2401c92c; ldr r0,[r0]; add.w r1,r0,#0x2000; ldr r2,[r1,#0x1a0]; '
  'ldr r3,[r1,#0x180]; subs r2,r2,r3; cmp r2,#224; bhs @w21_full; movs r1,#254; str r1,[sp]; ldr r1,=0x314d5442; '
  'str r1,[sp,#4]; ldr r1,=0x31544d50; str r1,[sp,#8]; str r6,[sp,#12]; movs r1,#10; str r1,[sp,#16]; ldr r1,=0x31525442; '
  'str r1,[sp,#20]; mov r1,sp; CALL(0x08085840); b @consumed; @w21_full: ldr r0,[r8,#8]; adds r0,#1; str r0,[r8,#8]; '
  'b @consumed; @w21_ordinary: '+MASK_NEW)
 body=[];found=0
 i=0
 while i<len(lines):
  l=lines[i]
  if l=='add.w r0, r11, #@LAUNCH_MASK@' and lines[i+1]=='ldrh r0, [r0, #0x338]':body.append(W21);i+=2;found+=1;continue
  if l=='cmp.w r0, #@LAUNCH_MASK@' and lines[i+1]=='beq launch':body+=['cmp.w r0, #0x1000','beq passthrough'];i+=2;found+=10;continue
  for kk,v in sub.items():l=l.replace(kk,v)
  body.append(l);i+=1
 assert found==11,'input.s modifier-mask load / LAUNCH branch changed'
 assert 'and.w r0, r0, #@MODIFIERS_MASK@' in lines
 txt='; '.join(body)
 assert not re.search(r'@[A-Z_]+@',txt) and '0x338' not in txt and '0x30025ae0' in txt
 for lab in set(re.findall(r'(?:^|; )([a-z_]+):',txt)):txt=re.sub(r'(?<![@\w])%s\b'%lab,'@'+lab,txt)
 return '; '.join(out)+'; @input: '+txt
def hooks():
 """the m7core171.HOOKS entries of these sites (patch entries are separate: patches())"""
 return [s for s in SITES if s['kind']!='patch']
def patches():return [s for s in SITES if s['kind']=='patch']
def _expand(s,body,tree):
 if body=='@W22':body=W22
 elif body=='@EVAL':body=EVAL
 elif body=='@INPUT':body=input_body(tree)
 back=s['back'];stock=s['stock']
 n=[0];lits=[]
 def far(x):   # literal-pool tail jump (LLVM has no `ldr pc,=imm`): ldr.w pc,<label> + a word after the function
  n[0]+=1;l='.Lw_%s_%d'%(s['name'],n[0]);lits.append((l,int(x,16)|1));return 'ldr.w pc,%s'%l
 def call(m):
  n[0]+=1;l='.Lc_%s_%d'%(s['name'],n[0]);return 'adr.w lr,%s; orr lr,lr,#1; %s; %s:'%(l,far(m.group(1)),l)
 body=re.sub(r'CALL\((0x[0-9a-fA-F]{8})\)',call,body)
 body=body.replace('JMP(BACK)','JMP(0x%08x)'%(back or 0)).replace('JMP(STOCK)','JMP(0x%08x)'%((stock or 0)&~1))
 assert 'JMP(0x00000000)' not in body,s['name']
 body=re.sub(r'JMP\((0x[0-9a-fA-F]{8})\)',lambda m:far(m.group(1)),body)
 body=re.sub(r'@([A-Za-z_0-9]+)',lambda m:'.L%s_%s'%(s['name'],m.group(1)),body)
 if lits:body+='; .ltorg; .p2align 2; '+'; '.join('%s: .word %#x'%x for x in lits)
 return body
def gen_module(tree):
 """C source of module 'sites': one naked function per hook with a body, registered with M7C_HOOK"""
 L=['/* generated by tools/port171/m7core/sites171.py - do not edit. GPL-3.0-or-later. */','#include "m7core_api.h"']
 ext=set();seen=set()
 for s in hooks():
  if s['name'] in seen:continue   # shared hook (same body and stock, e.g. p15_mix at two call sites)
  seen.add(s['name'])
  body=_expand(s,'b.w '+s['fn'] if s['fn'] else s['body'],tree)
  for f in re.findall(r'\bb(?:l|\.w)\s+([a-z_][a-z_0-9]*)',body):ext.add(f)
  asm='\\n '.join(x.strip() for x in body.split(';') if x.strip())
  L.append('__attribute__((naked,used)) void m7s_%s(void){__asm__ volatile("%s\\n .ltorg\\n");}'%(s['name'],asm))
  L.append('M7C_HOOK(%s,m7s_%s)'%(s['name'],s['name']))
 return '\n'.join(L)+'\n'
if __name__=='__main__':
 import sys
 print(gen_module(sys.argv[1]) if len(sys.argv)>1 else '\n'.join('%-14s %-5s %08x  %s'%(s['name'],s['kind'],s['site'],s['note'][:90]) for s in SITES))

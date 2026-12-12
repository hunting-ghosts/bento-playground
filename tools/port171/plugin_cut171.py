"""p171 package 2, step 1: switch off 1010's plugin system on stock 1.7.1 (guarded, exactly reversible writes).

Maintainer decision 6 Dec 2026: the plugin loader / SD index / ELF check and the plugin pages go; the FX browser and the DJ FX
pads stay exactly stock (they then list no plugins). This module holds the writes; core171.py --plugin-cut applies them
(and the full build will). Step 1 = the two entry points that make every later plugin path idle:
 1. SD plugin index scan 0817E880 (callers 0812ACC2 boot/card job, 0812D61C card change): the entry becomes the stock
    function's own 'no plugin host' exit (0817E950: bx lr). Nothing is read from /Plugins, the index stays empty, so
    no load job, no ELF check and no M7 load message is ever started (they all start from index entries).
 2. PROJ menu cell 13 (table 081A8BA8, entry 081A8CAC: id 0x100C 'Plugins') becomes the blank cell the same table uses
    for cells 14/15 (id 0, label 0819924C) - exactly the 1.6.8 menu. The Plugins page has no other menu entry.
Step 2 (6 Dec, run 3) - the Plugins page (incl. Developer tab) and the Track FX plugin insert page are no longer built
or reachable; 1010's FX browser (app+72E240, ctor 0814D524) and the DJ FX pads stay exactly stock:
 3. UI action switch 08145392 (action id - 0x1001): 0x100C 'Plugins' (case 08145624 -> page 0x28) and 0x100D Mixer
    'Track FX' (case 081455B8 -> 081383E6 insert page) -> the switch's own default 0814542A.
 4. App event switch 0816BC00 (event - 1): event 0x26 (push Plugins page app+676C60) and 0x27 (push insert page
    app+724440) -> its default 0816C0CC. Event 0x11F (FX browser) unchanged.
 5. App constructor 0816C148: the BLs to the Plugins-page ctor (0816C274 -> 0814B988) and insert-page ctor
    (0816C27C -> 0814E7AC) -> nop.w; the app's view registration (08178EBC, child list) of the same two objects
    (0816BAB2, 0816BABC) -> nop.w. The two objects stay zero in the app object (offsets unchanged); the only code that
    addressed them from outside was these four sites plus the two event cases above (literal + immediate scan).
 6. Model helper 0813488E 'open insert page' (callers: FX browser 0814E276 after choosing an insert plugin,
    081348CC 'back to the insert page', insert page itself) -> bx lr. The FX browser only reaches those with mode 2
    (model+19C8), which only the insert paths set; DJ FX opens it with mode 0/1 (081503FC).
 7. Mixer header template (flash 081AC7D8, records at +74): slot 4 'Solo / Mute' / slot 5 'Track FX' (action 0x100D)
    -> slot 4 empty (+20 = 1, as 1.6.8 0819E92C), slot 5 the unchanged Solo / Mute record = exactly the 1.6.8 layout
    the Playground Mixer (playground_ui.c mixer header: Track inserted, records 0..3 shifted into 1..4) expects.
 8. Project load 0817F614 (from 0812AB0E): plugin settings are still read (0817EB14/0817EFD8/0817F098, 0xB00 B at
    30038828) and saved again by the stock save path 0817F4D4 (unchanged) - only the final 'load the project's
    plugins' call 0817F66E (bl 0817D818, return value unused by the caller) -> nop.w. That is the stock path of a
    device without plugin host (0817D4E0 returns at once), so no load job, no 'A plugin didn't load' message.
 9. Project save 0817F4D4 lists the plugins the tracks use (stock, kept); if one is not in the index it rescans and
    loads them (0817F5FE bl 0817D894) - that call -> nop.w (its value is not used; the function returns its own flag).
10. Card-change job 0812D656 -> 0817D9D4 'load pending plugins': the entry becomes bx lr, the exit the function
    takes when nothing is pending (index+50 = 0).
11. (session 10) M7 host poll 08083560: it calls the ELF loader 08083CE0 only when the request serial shared+7BC0
    changed; the serial's only writer is 0817CF36 (M4 staging, reachable only from the cut load paths - proof in
    tools/port171/deadproof171.py), so the call never runs on a cut image. It becomes 'movs r0,#0; nop' = the result of
    a rejected ELF (stock path 08083760: status 0, request acknowledged). With it the ELF loader/validator, its import
    table and its error strings are statically dead (tools/port171/deadall171.py) and become room for our M4 code.
The M7 main loop, the host's slots/arenas/watchdog and the track render stay stock."""
import struct
INDEX_SCAN=0x0817E880
PROJ_MENU=0x081A8BA8;PLUGINS_CELL=PROJ_MENU+13*20;BLANK_LABEL=0x0819924C
ACT_SWITCH=0x08145392;ACT_DEFAULT=0x0814542A;EV_SWITCH=0x0816BC00;EV_DEFAULT=0x0816C0CC
NOPW=bytes.fromhex('aff30080');BXLR=bytes.fromhex('7047')
MIXER_SLOT4=0x081AC90C
def tbh(table,index,old_target,new_target):
    a=table+2*index
    return (a,struct.pack('<H',(old_target-table)//2),struct.pack('<H',(new_target-table)//2))
def mixer_slots():
    solo=b'Solo / Mute'.ljust(32,b'\0')+bytes(12)+struct.pack('<I',0x10F)
    tfx=b'Track FX'.ljust(32,b'\0')+bytes(12)+struct.pack('<I',0x100D)
    empty=bytes(32)+b'\x01'+bytes(11)+bytes(4)
    return solo+tfx,empty+solo
def writes():
    old,new=mixer_slots()
    return [
     (INDEX_SCAN,bytes.fromhex('344b1b68'),bytes.fromhex('704700bf'),'plugin cut: SD plugin index scan -> stock no-host exit (bx lr)'),
     (PLUGINS_CELL,struct.pack('<5I',0x100C,0x0819B030,0,0,1),struct.pack('<5I',0,BLANK_LABEL,0,0,1),'plugin cut: PROJ menu cell 13 Plugins -> blank (as 1.6.8)'),
     (*tbh(ACT_SWITCH,0x100C-0x1001,0x08145624,ACT_DEFAULT),'plugin cut: action 0x100C Plugins page -> switch default'),
     (*tbh(ACT_SWITCH,0x100D-0x1001,0x081455B8,ACT_DEFAULT),'plugin cut: action 0x100D Mixer Track FX (insert page) -> switch default'),
     (*tbh(EV_SWITCH,0x26-1,0x0816BF16,EV_DEFAULT),'plugin cut: app event 0x26 (push Plugins page) -> switch default'),
     (*tbh(EV_SWITCH,0x27-1,0x0816BF24,EV_DEFAULT),'plugin cut: app event 0x27 (push insert page) -> switch default'),
     (0x0816C274,bytes.fromhex('dff788fb'),NOPW,'plugin cut: app ctor, Plugins page ctor 0814B988 not called'),
     (0x0816C27C,bytes.fromhex('e2f796fa'),NOPW,'plugin cut: app ctor, insert page ctor 0814E7AC not called'),
     (0x0816BAB2,bytes.fromhex('0df003fa'),NOPW,'plugin cut: app view list, Plugins page not registered'),
     (0x0816BABC,bytes.fromhex('0df0fef9'),NOPW,'plugin cut: app view list, insert page not registered'),
     (0x0813488E,bytes.fromhex('10b5'),BXLR,'plugin cut: model helper open-insert-page -> return'),
     (MIXER_SLOT4,old,new,'plugin cut: Mixer header slots 4/5 -> empty + Solo / Mute (1.6.8 layout, no Track FX plugin button)'),
     (0x0817F66E,bytes.fromhex('fef7d3f8'),NOPW,'plugin cut: project load does not load plugins (settings kept)'),
     (0x0817F5FE,bytes.fromhex('fef749f9'),NOPW,'plugin cut: project save does not (re)load the plugins it lists (0817D894); the list is still written'),
     (0x0817D9D4,bytes.fromhex('90f85030'),bytes.fromhex('704700bf'),'plugin cut: card-change plugin load job 0817D9D4 (from 0812D656) -> bx lr (its stock nothing-pending exit)'),
     (0x0808365C,bytes.fromhex('00f040fb'),bytes.fromhex('002000bf'),'plugin cut: M7 host poll never calls the ELF loader 08083CE0 (request serial has no live writer) -> rejected-ELF result r0=0'),
    ]

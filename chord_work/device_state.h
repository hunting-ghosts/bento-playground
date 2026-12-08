#pragma once
/* The chord editor's state (one heap block, pointer in step_lock_ui.c chord_state_slot). Shared by chord_work/device.c in
   all its builds: the resident image (with or without the editor) and, on 1.7.1 (port session 9), the editor overlay in
   ext.bin (tools/ext/port/chordedit.c) - one layout for both, so the resident gates read the same fields. */
#define CHORD_STATE_MAGIC 0x31484342u
typedef struct {
 uint32_t magic,view,piano,active,nav,seq,owner,clip,mode,preset,root,key,scale,duration,selected,auto_voice,grid,status,inserted,live,bank,empty,diatonic,rhythm,held,aud,seen,quiet;char name[24];
 uint32_t context[4];ChordNative native;Progression phrase;
 char titles[3][72],roots[128][8];const char *root_choices[128],*preset_choices[12];
 uint32_t perf_owner,perf_ver,hidden; /* P7: last performance-page chord version applied */
 uint32_t dia_default; /* exp23: the Diatonic choice new chords start with (0 off, 1 Diatonic, 2 Diatonic 7) */
 /* P24: Position "3 / 5" (turn = move the chord, PROJ+turn = end point)
    and Length, both in beats; a longer chord pushes later notes back (5a). */
 uint32_t shift_from;int32_t shift_delta;Chord shift_old;
 uint32_t pos_max,len_max;char pos_text[65][16],len_text[257][12];const char *pos_choices[65],*len_choices[257];
 uint32_t give_at,give_to,give_end; /* exp25 item 9: the next chord's start, where it starts after the edit, the current chord's end before it */
} Device;

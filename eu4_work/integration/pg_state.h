/* Playground page-painting state (playground_ui.c). exp54: in a header so the SD-card extension's Track FX and drum synth
 * page overlays (tools/ext/port/trackfx.c, drumsyn.c, compiled against the 1.6.8 build's translated copy of this file)
 * use the same layout. GPL-3.0-or-later. */
#pragma once
#include "fx_shared.h" /* Playground 1.1: TF_LADDER decides the PG layout - the image and the extension must agree */
#ifndef LABEL_BYTES
#define LABEL_BYTES 0x80u
#endif
typedef struct {
 u32 handle,bitmap,flags,type;
 char name[32];
 u16 meter[2];
} TrackPaint;
typedef struct {
 u32 handle,flags;char name[32];int value[4];u16 meter[2];
} MixerPaint;
typedef struct {
 u32 clip,status,selected,colour;
 char name[16];
} LaunchCellPaint;
typedef struct {
 u32 colour;
 char name[32];
} LaunchHeaderPaint;
typedef struct {
 u32 magic,stamp,view,container,pad,base;
 u8 vel[32],prob[32],note[32],locked[32],cond[32];signed char off[32];
 unsigned short l1[32],l2[32];
 u8 label[LABEL_BYTES];   /* private native label (class 081B35C0) for text */
 u32 label_ready,font,ground; /* ground: background the text cell is drawn on (0 = BG) */
 u32 tracks_view,tracks_valid,outputs_valid,output_stamp;
 TrackPaint tracks[8];
 u32 outputs[4][2];
 u16 output_meter[8][2];
 char output_text[8][64];
 u32 launch_view,launch_cells_valid[2],launch_headers_valid;
 u32 launch_cur_t,launch_cur_r; /* exp10: the clip cursor (track, row) */
 u32 hdr_view,hdr_off; /* exp22: the header strip found in the last view (pg_header_names) */
 u32 launch_select,launch_project,launch_group[8],launch_track[8],launch_row[8];
 LaunchCellPaint launch_cells[64];
 LaunchHeaderPaint launch_headers[8];
 u32 down_col,down_id,down_tick,down_project,down_handle,down_zone,touches,cancelled;
 int down_x,down_y;
 u32 tap_col,tap_handle,tap_zone,tap_tick,tap_project;
 u32 mixer_view,mixer_valid,mixer_values,compressor,mixer_config,mixer_drag,mixer_overlay;
 u32 bars_sticky;
 MixerPaint mixer[8];
 int mix_value[8][4],drag_value,drag_sent;u32 drag_context;
 u32 perform_bar,perform_stamp,perform_valid,perform_hash[8],perform_controls;u32 footer_tick,footer_key;
 char perform_text[8][64],perform_name[12];
 u32 keys_owner,keys_notes[4],keys_held,keys_root,keys_valid,keys_hash,keys_stamp;
 u32 keys_alias_pub,keys_alias_owner,keys_alias_ok;
 char keys_name[16],keys_list[40];
 u32 fx_hash,fx_stamp,fx_valid,fx_touch;
 int fx_x,fx_y;
#ifdef BENTO_SYNCUSSION
 u32 sync_view,sync_valid,sync_hash[3]; /* drum panel paint cache (run 14: the Syncussion switch-tap state is gone) */
 u32 dbl_seq,dbl_steps,steps_fix; /* exp14: steps_fix = until when the one-shot Step Count is re-shown after Double/Halve */ /* exp10: a Double Seq waiting for its automation copy (sequence handle, length before) */
 u32 drum_header; /* exp10: 'DH'<<16 | 1 = the Mix header was the last active drum row (absent = synth) */
#endif
 u8 rt[32]; /* R6.14: ratchet hits per step (last, so earlier offsets stay) */
 u32 mix_up; /* run 18: the Mixer output row as last painted (1 = encoders on the outputs, framed) */
#if BENTO_FW>=168
 u32 eq_key,eq_ok;short eq_y[554],eq_mark[3]; /* run 20: the EQ response as last computed (recomputed only when v1..v7 change) */
 u32 pool_view,settings_pool; /* run 20: the native Tracks view (its sample pool count, shown on Settings) and the count as painted */
#endif
#ifdef TF_LADDER
 u32 ld_key,ld_ok;short ld_y[554]; /* Playground 1.1: the Ladder's own response (tenths of a dB) as last computed */
#endif
#if BENTO_FW>=168
 int fx_type_acc; /* exp3n: encoder 1 on the Mod FX view, turned units not yet a type step (fxv_ui.c, Chorus first) */
#endif
} PG;

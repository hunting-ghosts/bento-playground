/* exp52 (maintainer 4 Dec: "C2 (36)" -> "C2"): the native Note descriptor (key 183, a name table "C-1 (0)" .. "G9 (127)" in
   flash) gets a table of the same names without the MIDI number, once (the registry lives until power-off). Included in
   the overlays that show a Note value (Seq view note row: seqview.c, melodic Steps: msteps.c); both write the same table. */
#pragma once
extern char pg_note_nn[128][6];extern const char *pg_note_np[128];
static void note_names(void){
 u32 r=*(volatile u32*)0x30032de4u;if(!r)return;u8 *dn=(u8*)(r+0x183u*32u);const char *const *nat=*(const char*const**)(dn+8);u32 n=*(u32*)(dn+12);
 if(*(u16*)dn!=0x183u||!nat||nat==pg_note_np||n>127u)return;
 for(u32 i=0;i<=n;i++){const char *q=nat[i];u32 k=0;while(q&&q[k]&&q[k]!=' '&&k<5){pg_note_nn[i][k]=q[k];k++;}pg_note_nn[i][k]=0;pg_note_np[i]=pg_note_nn[i];}
 *(const char*const**)(dn+8)=pg_note_np;
}

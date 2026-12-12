"""m7core modules for 1.7.1 (package 3): what goes into one \\Playground\\m7core.bin.
Each entry: sources (wrapper in tools/port171/m7core/mods + files of the TRANSLATED tree, make_tree171.py output, given
relative to the tree root), include dirs (tree-relative), defines. The tree sources carry 1.7.1 addresses already; every
native address a module uses is checked in the wrapper's evidence note / m7core171.HOOKS. GPL-3.0-or-later."""
from pathlib import Path
H=Path(__file__).resolve().parent
TF='eu4_work/track_fx';V=TF+'/vendor/DaisySP-LGPL'
MODULES={
 # TF2 Track FX (fx_audio + DSP). Natives: mixer vtable 080B573C (fx_audio guard; 1.6.1 080ACA1C, slot 2 080A6981 =
 # 1.6.1 080A07A1 + 0x61E0, its three references are the mixer constructors), mixer layout +0x18 / 0x108 / +0x860 and
 # the strip buffer (+12) - checked at the caller 080A6A28..080A6A74 (identical to 1.6.1 080A0868..080A08B4).
 'tf2':dict(src=['@mods/tf2.cpp','@mods/rt.c','@mods/mprof.c',TF+'/track_fx.cpp',V+'/Source/Dynamics/compressor.cpp',V+'/Source/Filters/biquad.cpp',
                 TF+'/arm_support/math_runtime.cpp',TF+'/ladder.c'], # Playground 1.1: + the Ladder (ladder.h; fx_audio TF_LADDER)
            inc=['eu4_work/integration',TF,TF+'/arm_support',V,V+'/Utility'],
            defs=['TF_SATURATOR=1','TF_NO_RECORD=1','TF_LEAN=1','TF_RECIP=1'],   # cpu2: TF_RECIP = Saturation reciprocal (~1 ULP ok)
            itcm=True), # cpu1 (9 Dec: crackles): the Track FX / Ladder DSP runs from ITCM (no I-cache misses into SDRAM)
 # R6.6 Transpose (seqfx_audio.cpp: 3 natives, all identical code/data per m7natives171.py; the note entries are hooks)
 'seqfx':dict(src=['@mods/seqfx.cpp','@mods/rt.c'],inc=['eu4_work/integration'],defs=[]),
 # C versions of two 1.6.x asm helpers (lock_gain, kick_pitch); goes with the lock / drum modules
 'k16glue':dict(src=['@mods/k16glue.c'],inc=[],defs=[]),
 # Session 5: the rest of the 1.6.x M7 integration code (exports = m7core171.HOOKS 'sym' entries). Not yet tested in
 # Unicorn as modules; their adapters belong to the 1.7.1 full build (package 4). Build releases with BENTO_SYNCUSSION=1.
 'live':dict(src=['@mods/live.cpp','@mods/rt.c'],inc=['eu4_work/integration','k16_work/bento_controls',TF,TF+'/arm_support'],defs=[]),   # cpu4: back to SDRAM (ITCM for the drums)
 'arp':dict(src=['@mods/arp.cpp'],inc=['eu4_work/integration','k16_work/bento_controls'],defs=['BENTO_SYNCUSSION=1']),
 'ratchet':dict(src=['@mods/ratchet.cpp'],inc=['eu4_work/integration','k16_work/bento_controls'],defs=[]),   # cpu4: back to SDRAM (ITCM for the drums)
 'mellock':dict(src=['@mods/mellock.cpp'],inc=['eu4_work/integration','k16_work/bento_controls'],defs=[]),   # cpu4: back to SDRAM (ITCM for the drums)
 'melsend':dict(src=['@mods/melsend.cpp'],inc=['eu4_work/integration','k16_work/bento_controls'],defs=[]),
 'steplock':dict(src=['@mods/steplock.c'],inc=['k16_work/bento_controls'],defs=[]),
 'kick':dict(src=['@mods/drums.cpp','@mods/rt.c','eu4_work/drums/vendor/daisysp/Source/Drums/synthbassdrum.cpp',
             'eu4_work/drums/vendor/daisysp/Source/Drums/synthsnaredrum.cpp','eu4_work/drums/vendor/daisysp/Source/Drums/hihat.cpp',
             'eu4_work/drums/vendor/daisysp/Source/Filters/svf.cpp'],inc=['eu4_work/drums','eu4_work/drums/kick_support','eu4_work/drums/vendor/daisysp/Source',
             'eu4_work/drums/vendor/daisysp/Source/Utility'],defs=['BENTO_SYNCUSSION=1'],itcm=True,cold=['kick_voice','kick_marker','kick_command_probe','kick_route','kick_assignment','kick_selected','kick_parameters','kick_enable','kick_sync_clock','wt_enter','wt_gain'],   # cpu4 (hardware: drums are the largest M7 consumer): drum DSP from ITCM
            # kick.cpp brings its own memset/memcpy and libm approximations (as in its 1.6.x cave); TF2 has others.
            # Each keeps its own: renamed to kick__<name> inside this module's objects (no sound change for either).
            private=['memset','memcpy','sinf','cosf','sqrtf','powf','fabsf','fmaxf','fminf','expf','exp2f','logf','log2f','log10f','tanf','tanhf','atanf','floorf','ceilf','fmodf','frexpf','ldexpf','roundf']),
 # Session 6: K16 plock (lock_command / lock_sequence / lock_evaluate) and T2 conditions (condition_loop / decide)
 'plock':dict(src=['@mods/m_plock.c'],inc=['k16_work/bento_controls'],defs=[]),   # cpu4: back to SDRAM (ITCM for the drums)
 'conditions':dict(src=['@mods/m_conditions.c'],inc=['k16_work/bento_controls'],defs=[]),   # cpu4: back to SDRAM (ITCM for the drums)
 # Session 6: every full-build M7 site adapter (generated from m7core/sites171.py; needs the modules it calls)
 'sites':dict(src=['!sites'],inc=[],defs=[]),
 # the m7ext filters (1.6.8 source, translated by maps171.FILTERS inside build_m7core)
 'filters':dict(src=['@../../m7ext/filters.c'],inc=[],defs=[],itcm=True),   # cpu1: per-voice filters from ITCM
}
ALL=['filters','tf2','seqfx','live','arp','ratchet','mellock','melsend','steplock','k16glue','kick','plock','conditions','sites']
def gen(name,tree):
 """generated module source (written to a temporary directory)"""
 import tempfile,sys
 sys.path.insert(0,str(H));import sites171;sys.path.pop(0)
 d=Path(tempfile.mkdtemp(prefix='m7gen_'));p=d/(name+'_gen.c');p.write_text(sites171.gen_module(tree));return p
def resolve_per(names,tree):
 """(sources, per) with per[source] = (includes, defines) of the module that brought it (modules must not see each
 other's include dirs: two DaisySP copies with different headers live in the tree)"""
 tree=Path(tree);src=[];per={}
 for n in names:
  m=MODULES[n];inc=[tree/x for x in m['inc']]
  for x in m['src']:
   p=gen(x[1:],tree) if x.startswith('!') else (H/x[1:]).resolve() if x.startswith('@') else tree/x
   if p in per:continue
   assert p.exists(),p;src.append(p);per[p]=(inc,list(m['defs']),(n,m.get('private',[])) if not x.endswith('rt.c') else (n,[]),bool(m.get('itcm')) and not x.endswith(('rt.c','mprof.c')))
  for i in inc:assert i.exists(),i
 return src,per
def resolve(names,tree):
 tree=Path(tree);src=[];inc=[];defs=[]
 for n in names:
  m=MODULES[n]
  src+=[(H/x[1:]).resolve() if x.startswith('@') else tree/x for x in m['src']]
  inc+=[tree/x for x in m['inc']];defs+=m['defs']
 dd=lambda l:list(dict.fromkeys(l))   # shared files (rt.c, include dirs, defines) once
 src,inc,defs=dd(src),dd(inc),dd(defs)
 for p in src+inc:assert p.exists(),p
 return src,inc,defs

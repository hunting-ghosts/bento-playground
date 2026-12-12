"""p171 (7 Dec 2026, exp3/exp3b hardware failures): M7 start regression on a full build, in Unicorn (m7boot171.py).
  BENTO_FULL171=work/p171/s12/full python3 tools/port171/test_m7boot171.py      (~6 min)
1. no m7core.bin: the M7 reaches the audio loop, renders blocks, no "heap exhausted", nothing runs/reads in the
   reclaimed ranges below 08100000 (exp3: M4 code at 080A8C60 called by the M7);
2. m7core.bin posted like ext.bin does (mailbox 2404A700): status 2, all hooks in T, thousands of rendered blocks without
   the stack-guard trap (exp3b: guard moved to 24040000 -> trap after 2 blocks);
3. the M7 stack-guard literals 080920F4 / 080AD458 still hold 2404AA88, the heap end literals 24040000.
The M4 side of ext.bin is covered by test_exp3_171.py (device171); the two cores are not emulated together.
GPL-3.0-or-later."""
import os,re,struct,subprocess,sys,unittest
from pathlib import Path
H=Path(__file__).resolve().parent;OUT=Path(os.environ.get('BENTO_FULL171','work/p171/s12/full'))
def run(n,**env):
 e=dict(os.environ,**env);r=subprocess.run([sys.executable,str(H/'m7boot171.py'),str(OUT/'bento1.bin'),str(n)],env=e,capture_output=True,text=True,timeout=1800)
 return r.stdout+r.stderr
class M7Boot(unittest.TestCase):
 def test_literals(s):
  b=(OUT/'bento1.bin').read_bytes();w=lambda a:struct.unpack_from('<I',b,a-0x08040000)[0]
  s.assertEqual([w(a) for a in (0x080920f4,0x080ad458)],[0x2404aa88]*2,'stack guard')
  s.assertEqual([w(a) for a in (0x08040588,0x080ab63c,0x080ab9b0)],[0x24040000]*3,'heap end')
 def test_boot_without_m7core(s):
  o=run(30_000_000,DMA='3',DEADJSON=str(OUT/'LAYOUT_LEFT.json'))
  s.assertNotIn('err Invalid',o,o[-800:]);s.assertIn('hits []',o);s.assertIn('dead reads []',o)
  s.assertGreater(int(re.search(r'dma halves (\d+)',o)[1]),1000,o[-800:])
 def test_boot_with_m7core(s):
  o=run(45_000_000,DMA='3',M7CORE=str(OUT/'m7core.bin'),M7CORE_AT='12000000')
  s.assertIn("M7ST ['0x5453374d', '0x2'",o,o[-800:]);s.assertNotIn('err Invalid',o,o[-800:])
  s.assertGreater(int(re.search(r'dma halves (\d+)',o)[1]),1000,o[-800:])
 def test_boot_with_m7core_ladder_on(s):
  """Playground 1.1: the same start with the Track FX and Ladder mails posted (Ladder ON on all 8 tracks)."""
  o=run(45_000_000,DMA='3',M7CORE=str(OUT/'m7core.bin'),M7CORE_AT='12000000',LADDER='1')
  s.assertIn('ladder mail posted',o);s.assertIn("M7ST ['0x5453374d', '0x2'",o,o[-800:]);s.assertNotIn('err Invalid',o,o[-800:])
  s.assertGreater(int(re.search(r'dma halves (\d+)',o)[1]),1000,o[-800:])
class AudioSafe(unittest.TestCase):
 """cpu2 (9 Dec 2026): Audio Buffer Safe +2.7 ms. Normal: stock TX buffers/length; Safe (request word 'PGAS' in
 SRAM4 3800FFF0): TX rings 24050000 / 24053000 of 0xC00 words, the loop descriptor follows, the M7 module loads and the
 loop keeps rendering."""
 def test_normal_tx_stock(s):
  o=run(30_000_000,DMA='3');s.assertIn('TX 3003c000 3003e000 desc 3003c000 3003e000 txlen 00000800',o,o[-800:])
 def test_safe_with_m7core(s):
  o=run(45_000_000,DMA='3',SAFE='1',M7CORE=str(OUT/'m7core.bin'),M7CORE_AT='12000000')
  s.assertIn('TX 24050000 24053000 desc 24050000 24053000 txlen 00000c00',o,o[-800:])
  s.assertIn("M7ST ['0x5453374d', '0x2'",o,o[-800:]);s.assertNotIn('err Invalid',o,o[-800:])
  s.assertGreater(int(re.search(r'dma halves (\d+)',o)[1]),1000,o[-800:])

if __name__=='__main__':unittest.main()

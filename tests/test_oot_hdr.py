"""HDR / EDR in Ocarina of Time on the Mac (totk_hdr_compose.h oot_hdr_compose_source): what counts as a light and how far
it is pushed, on the GPU by tests/oot_hdr_compose_probe.m. The compose MSL is translated from the player's game, so it is
not in the repository: with OOT_SHADER_SEED (a folder that has 99d1ecbf...metal) its twin is compared with it too."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
COMPOSE = '99d1ecbf2947464bac4f9c0e3d25869a285691217cfd76e57e386f74a64e26f6-b7530f698e76_b.metal'


class OotHdr(unittest.TestCase):
    @unittest.skipUnless(sys.platform == 'darwin', 'Metal probe')
    def test_lights_and_the_rest(self):
        with tempfile.TemporaryDirectory() as directory:
            probe = Path(directory) / 'probe'
            built = subprocess.run(['xcrun', 'clang', '-fobjc-arc', '-Wall', '-Wextra', '-Werror',
                                    str(ROOT / 'tests/oot_hdr_compose_probe.m'), '-framework', 'Foundation',
                                    '-framework', 'Metal', '-o', str(probe)], capture_output=True, text=True, timeout=120)
            self.assertEqual(built.returncode, 0, built.stdout + built.stderr)
            seed = Path(os.environ.get('OOT_SHADER_SEED', '/nonexistent')) / COMPOSE
            result = subprocess.run([str(probe), *([str(seed)] if seed.is_file() else [])], capture_output=True, text=True, timeout=120)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            self.assertIn('pass: Ocarina of Time HDR compose', result.stdout)

    def test_off_unless_chosen(self):
        front = (ROOT / 'games/oot/runtime/frontend.m').read_text()
        start = front[front.index('static void front_hdr_init(void){'):]
        self.assertIn('char word[32]={0};int on=0;', start[:start.index('\n}\n')])


if __name__ == '__main__':
    unittest.main()

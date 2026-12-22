import json
from pathlib import Path
import subprocess
import sys

from tests.native import NativeTest


class HdCacheTest(NativeTest):
    def test_hot_images_and_pixels_survive_capacity_pressure(self):
        root = Path(__file__).resolve().parents[1]
        framework = self.framework()
        result = subprocess.run([sys.executable, str(root / 'tools/benchmark_hd_cache.py'),
                                 '--framework', str(framework)], capture_output=True, text=True)
        self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
        rows = json.loads(result.stdout)
        capacity = [row for row in rows if row['phase'] == 'capacity']
        self.assertEqual(len(capacity), 5)
        self.assertTrue(all(row['misses'] == 0 for row in capacity))

import os
from pathlib import Path
import sys
import unittest
from unittest.mock import patch


class GeneratedExecutionHookTest(unittest.TestCase):
    def setUp(self):
        root = Path(__file__).resolve().parents[1]
        framework = Path(os.environ.get('SNESRECOMP_ROOT', root / 'local/guarded-framework'))
        recompiler = framework / 'recompiler'
        if not (recompiler / 'v2/emit_function.py').is_file():
            self.skipTest('Requires patched pinned framework (SNESRECOMP_ROOT)')
        sys.path.insert(0, str(recompiler))
        try:
            from v2.emit_function import emit_function
        finally:
            sys.path.remove(str(recompiler))
        self.emit_function = emit_function

    def test_entry_hook_follows_the_generated_tierdown_guard(self):
        rom = bytearray(0x8000)
        code = bytes.fromhex('e6 40 a5 40 29 03 d0 f8 60')
        rom[:len(code)] = code
        with patch.dict(os.environ, {'SNESRECOMP_EMIT_SIMPLE_BUS_TIMING': '1'}):
            source = self.emit_function(bytes(rom), bank=0, start=0x8000, entry_m=1,
                                        entry_x=1, end=0x8009, func_name='bank_00_8000',
                                        entry_hooks={0x008000: 'HostSaw'})

        entry = source.index('  L_8000_M1X1:')
        hook = source.index('HostSaw(cpu, 0x008000u);', entry)
        tierdown = source.index('interp_tier_dispatch_tail_ex', entry)
        charge = source.index('cpu->cycles +=', entry)
        self.assertLess(tierdown, hook,
                        'a generated tier-down to the same PC must leave the report to the interpreter')
        self.assertLess(hook, charge)

    def test_aot_trace_reports_only_eligible_instructions_after_guards(self):
        rom = bytearray(0x8000)
        rom[:7] = bytes.fromhex('a9 21 8d 00 01 ea 60')  # LDA, STA, NOP, RTS
        with patch.dict(os.environ, {'SNESRECOMP_EMIT_SIMPLE_BUS_TIMING': '1',
                                     'SNESRECOMP_EMIT_AOT_TRACE': ''}):
            plain = self.emit_function(bytes(rom), bank=0, start=0x8000, entry_m=1, entry_x=1)
            os.environ['SNESRECOMP_EMIT_AOT_TRACE'] = '1'
            traced = self.emit_function(bytes(rom), bank=0, start=0x8000, entry_m=1, entry_x=1)
        self.assertNotIn('[aot]', plain)
        sta = traced.split('  L_8002_M1X1:', 1)[1].split('  L_8005_M1X1:', 1)[0]
        nop = traced.split('  L_8005_M1X1:', 1)[1].split('  L_8006_M1X1:', 1)[0]
        self.assertLess(sta.index('interp_bridge_lle_yield_unwind'), sta.index('[aot]'))
        self.assertLess(sta.index('interp_tier_dispatch_tail_ex'), sta.index('[aot]'))
        self.assertLess(sta.index('[aot]'), sta.index('cpu->cycles +='))
        self.assertNotIn('[aot]', nop)


if __name__ == '__main__':
    unittest.main()

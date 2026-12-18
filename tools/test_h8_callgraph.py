import pathlib
import tempfile
import unittest
from unittest import mock

from h8_callgraph import (
    FunctionResult, SWP_BASE_RE, create_summary, instruction_count,
    parse_direct_calls, render_assembly, run_one,
)

class H8CallGraphTests(unittest.TestCase):
    def test_unique_direct_even_calls_and_rom_bounds(self):
        text = """\
001000: JSR ; xref: call 0x001234
001004: BEQ ; xref: branch 0x00100C
001008: BSR ; xref: call 0x001234
00100A: JSR ; xref: call 0x000005
00100E: JSR ; xref: call 0x0F0000
"""
        self.assertEqual(parse_direct_calls(text), [0x1234])

    def test_swp_base_literal_detection(self):
        self.assertTrue(SWP_BASE_RE.search("MOV.L #H'400000:32,ER0"))
        self.assertFalse(SWP_BASE_RE.search("MOV.B R0L,@(1280:16,ER0)"))

    def test_instruction_count(self):
        self.assertEqual(instruction_count("000000: 0C 89 NOP\n; comment\n000002: 54 70 RTS\n"), 2)

    def test_summary_and_assembly_keep_static_boundary(self):
        with tempfile.TemporaryDirectory() as temp:
            rom = pathlib.Path(temp) / "rom.bin"
            rom.write_bytes(b"MU50 fixture bytes")
            results = [
                FunctionResult(0x1000, "000000: JSR ; xref: call 0x001010\n",
                               [0x1010], True, 1),
                FunctionResult(0x1010, "", [], False, 0, "unresolved branch"),
            ]
            summary = create_summary(results, {0x1010: {0x1000}}, rom, 0x1000, 20)
            self.assertEqual(summary["decoded_functions"], 1)
            self.assertEqual(summary["failed_functions"], {"0x001010": "unresolved branch"})
            self.assertEqual(summary["functions_with_swp_base_literal"], ["0x001000"])
            output = render_assembly(results, 0x1000)
            self.assertIn("only direct in-ROM calls", output)
            self.assertIn("FUNCTIONS NOT DECODED", output)

    def test_run_one_reports_decoder_failure(self):
        with tempfile.TemporaryDirectory() as temp:
            exe, rom = pathlib.Path(temp) / "disasm", pathlib.Path(temp) / "rom"
            exe.write_text("")
            rom.write_bytes(b"x")
            with mock.patch("h8_callgraph.subprocess.run") as run:
                run.return_value = mock.Mock(returncode=2, stdout="", stderr="bad fingerprint")
                result = run_one(exe, rom, 0x8C7A)
            self.assertEqual(result.error, "bad fingerprint")

if __name__ == "__main__":
    unittest.main()

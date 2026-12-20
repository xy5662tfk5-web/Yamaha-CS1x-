from __future__ import annotations
import importlib.util
import pathlib
import unittest

SCRIPT = pathlib.Path(__file__).with_name("build_cs1x_pre12_wave1_candidate_matrix.py")
SPEC = importlib.util.spec_from_file_location("build_cs1x_pre12_wave1_candidate_matrix", SCRIPT)
assert SPEC and SPEC.loader
M = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(M)


def fixture():
    kits = ["TechKt A", "ElctrKtA", "JnglKt A", "HpHpKt A", "8o8Kit A", "9o9Kit A"]
    assignments = {
        "TechKt A": {"kind": "named", "name": "Side Stick"},
        "ElctrKtA": {"kind": "same_as_capital"},
        "JnglKt A": {"kind": "no_assignment"},
        "HpHpKt A": {"kind": "named", "name": "No Wave Label"},
        "8o8Kit A": {"kind": "named", "name": "Cymbal 1"},
        "9o9Kit A": {"kind": "same_as_capital"},
    }
    pre12 = {
        "schema": "yamaha_cs1x_pre12_drum_assignments_v1",
        "source": {"programs": [{"program_number": i + 1, "name": name} for i, name in enumerate(kits)]},
        "rows": [],
    }
    for note in range(13, 97):
        pre12["rows"].append({
            "midi_note": note, "note_name": "C", "octave": 1,
            "capital": "Bass Drum H", "assignments": assignments.copy(),
        })
    catalog = {
        "schema": "qs300_voice_catalog_v1",
        "status": "metadata-only QS300 voice catalogue",
        "source": {"workbook": "fixture.xls"},
        "voices": [{
            "name": "TestDrum",
            "waveform_labels": ["SideStick", "Cymbal 1", "", ""],
            "elements": [
                {"element": 1, "wave_number": 7},
                {"element": 2, "wave_number": 8},
            ],
        }],
    }
    crosswalk = {
        "schema": "qs300_voice_wave_crosswalk_v1",
        "status": "fixture crosswalk",
        "elements": [
            {"wave_number": 7, "descriptor_overlaps": [
                {"descriptor_index": 12, "key_low": 0, "key_high": 127,
                 "sample_control_byte": 0x40, "terminal_range_flag": True}
            ]},
            {"wave_number": 8, "descriptor_overlaps": [
                {"descriptor_index": 13, "key_low": 0, "key_high": 63,
                 "sample_control_byte": 0x80, "terminal_range_flag": True}
            ]},
        ],
    }
    return pre12, catalog, crosswalk


class Cs1xPre12Wave1MatrixTests(unittest.TestCase):
    def test_builds_84_notes_and_six_kits(self):
        pre12, catalog, crosswalk = fixture()
        out = M.build_matrix(pre12, catalog, crosswalk)
        self.assertEqual(out["summary"]["midi_note_count"], 84)
        self.assertEqual(out["summary"]["kit_program_count"], 6)

    def test_normalizes_punctuation_for_exact_label_search(self):
        pre12, catalog, crosswalk = fixture()
        out = M.build_matrix(pre12, catalog, crosswalk)
        cell = out["notes"][0]["assignments"]["TechKt A"]
        self.assertEqual(cell["wave1_search"]["status"], "wave1_name_candidate")
        self.assertEqual(cell["wave1_search"]["wave_numbers"], [7])
        self.assertEqual(cell["wave1_search"]["descriptor_zones"][0]["descriptor_index"], 12)

    def test_preserves_same_as_capital_and_no_assignment_separately(self):
        pre12, catalog, crosswalk = fixture()
        out = M.build_matrix(pre12, catalog, crosswalk)
        cells = out["notes"][0]["assignments"]
        self.assertEqual(cells["ElctrKtA"]["kind"], "same_as_capital")
        self.assertEqual(cells["JnglKt A"]["kind"], "no_assignment")

    def test_no_name_match_does_not_assign_ic21(self):
        pre12, catalog, crosswalk = fixture()
        out = M.build_matrix(pre12, catalog, crosswalk)
        cell = out["notes"][0]["assignments"]["HpHpKt A"]
        self.assertEqual(cell["wave1_search"]["status"], "no_exact_wave1_label_match")
        self.assertNotIn("ic21", cell["wave1_search"])
        self.assertTrue(any("does not imply" in x for x in out["evidence_policy"]))

    def test_incomplete_note_range_is_rejected(self):
        pre12, catalog, crosswalk = fixture()
        pre12["rows"].pop()
        with self.assertRaisesRegex(M.MatrixError, "84 note rows"):
            M.build_matrix(pre12, catalog, crosswalk)

    def test_duplicate_or_wrong_schema_catalog_is_rejected(self):
        pre12, catalog, crosswalk = fixture()
        catalog["schema"] = "not-q300"
        with self.assertRaisesRegex(M.MatrixError, "unexpected schema"):
            M.build_matrix(pre12, catalog, crosswalk)


if __name__ == "__main__":
    unittest.main()

"""Source-level guards for the isolated dry Rings diagnostic.

Run: python3 -m unittest discover -s tests -p test_ric_dry_signal_path.py
These guards do not substitute for target compilation or audible Harbor tests.
"""
from pathlib import Path
import unittest

SRC = Path(__file__).resolve().parents[1] / "firmware" / "src"

class DrySignalPath(unittest.TestCase):
    def test_keyboard_transaction(self):
        seq = (SRC / "seq.c").read_text()
        start = seq.index("ric_dry_key_edges +=")
        end = seq.index("ric_pitch_history_begin", start)
        block = seq[start:end]
        self.assertLess(block.index("keyboard_block();"),
                        block.index("ric_rings_event_transaction_validate("))
        self.assertIn("ric_dry_events +=", block)
        self.assertIn("ric_dry_invalid", block)
        self.assertIn("ric_rings_event_transaction_fail_closed", block)

    def test_dac_probe_is_guarded_and_stereo(self):
        audio = (SRC / "audio.c").read_text()
        start = audio.index("mix_block(out, n);")
        end = audio.index("ric_audio_q15_overlay_pack", start)
        block = audio[start:end]
        self.assertIn("#if FELUCCA_RIC_PANEL_DRY_DIAG", block)
        self.assertIn("if (ric_dry_panel_diag)", block)
        self.assertIn("if (ric_dry_dac_probe)", block)
        ui = (SRC / "ric_ui.c").read_text()
        self.assertIn("ric_dry_dac_probe = (fm1_in.buttons & (1u << panel.btn[B_PLAY])) != 0u;", ui)
        self.assertIn("out[2u * i] = out[2u * i + 1u] = sample;", block)
        self.assertIn("512 : -512", block)
        self.assertLess(block.index("= sample;"), block.index("1 << OUT_SHIFT"))

if __name__ == "__main__":
    unittest.main()

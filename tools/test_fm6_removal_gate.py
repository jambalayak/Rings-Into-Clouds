#!/usr/bin/env python3
"""Unit tests for fm6_removal_gate.py (python -m unittest tools/test_fm6_removal_gate.py)."""
from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

from tools.fm6_removal_gate import inspect_generated, inspect_source, inspect_symbols


class RemovalGateTests(unittest.TestCase):
    def test_retired_fm6_and_digital_user_presets_are_not_loaded(self) -> None:
        root = Path(__file__).resolve().parents[1]
        source = (root / "firmware/src/upreset.c").read_text(encoding="utf-8")
        self.assertIn("r->engine != ENGI_FM6", source)
        self.assertIn("(FELUCCA_FM4 || r->engine != ENGI_DIGITAL)", source)
        self.assertIn("ENGINES[eng_ok(e) ? e : 0u]->name", source)
        self.assertIn("eng_ok(up_rec(k)->engine) ? up_rec(k)->engine : 0u", source)

    def test_fm6_is_not_selectable_but_numeric_ids_stay_reserved(self) -> None:
        root = Path(__file__).resolve().parents[1]
        engines = (root / "firmware/src/engines.c").read_text(encoding="utf-8")
        core = (root / "firmware/src/core.h").read_text(encoding="utf-8")
        order = engines.split("static const uint8_t ENGINE_ORDER", 1)[1].split("};", 1)[0]
        self.assertNotRegex(order, r"(?m)^\s*12\s*,")
        self.assertIn("e != ENGI_FM6", engines)
        self.assertIn("&ENG_FM6", engines)  # retained temporarily until project/preset callers are removed
        self.assertIn("#define NENG_SHOWN (NENGINES - !FELUCCA_FM4 - 1)", core)

    def test_clean_tree_passes(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            source = root / "src"
            generated = root / "generated"
            source.mkdir()
            generated.mkdir()
            (source / "rings.c").write_text("void rings_process(void) {}\n", encoding="utf-8")
            (generated / "rings_tables.h").write_text("/* Rings tables */\n", encoding="utf-8")
            symbols = root / "symbols.txt"
            symbols.write_text("00000000 T rings_process\n", encoding="utf-8")
            self.assertEqual(inspect_source(source), [])
            self.assertEqual(inspect_generated(generated), [])
            self.assertEqual(inspect_symbols(symbols), [])

    def test_fm6_source_reference_fails(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp)
            (source / "engine.c").write_text("fm6_render();\n", encoding="utf-8")
            self.assertTrue(inspect_source(source))

    def test_retired_filename_fails(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            source = Path(tmp)
            (source / "eng_fm6.c").write_text("/* retired */\n", encoding="utf-8")
            self.assertTrue(inspect_source(source))

    def test_generated_fm6_asset_fails(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            generated = Path(tmp)
            (generated / "felucca_fm6.h").write_text("/* asset */\n", encoding="utf-8")
            self.assertTrue(inspect_generated(generated))

    def test_fm6_link_symbol_fails(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            symbols = Path(tmp) / "symbols.txt"
            symbols.write_text("20000000 B fm6_patch\n", encoding="utf-8")
            self.assertTrue(inspect_symbols(symbols))


if __name__ == "__main__":
    unittest.main()

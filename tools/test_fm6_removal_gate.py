#!/usr/bin/env python3
"""Unit tests for fm6_removal_gate.py (python -m unittest tools/test_fm6_removal_gate.py)."""
from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

from tools.fm6_removal_gate import inspect_generated, inspect_source, inspect_symbols


class RemovalGateTests(unittest.TestCase):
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

#!/usr/bin/env python3
"""Source-contract tests for Grain's optional two-slot engine-memory arena."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / "firmware/src/eng_grain.c").read_text()


def function_body(signature):
    start = SOURCE.index(signature)
    brace = SOURCE.index("{", start)
    depth = 0
    for pos in range(brace, len(SOURCE)):
        if SOURCE[pos] == "{":
            depth += 1
        elif SOURCE[pos] == "}":
            depth -= 1
            if depth == 0:
                return SOURCE[brace + 1:pos]
    raise AssertionError(f"unterminated function: {signature}")


class GrainMemoryGuardTests(unittest.TestCase):
    def test_memory_lookup_returns_null_for_invalid_slot(self):
        body = function_body("static gr_part_t *gr_of(")
        self.assertIn("uint32_t p = eng_mem_index(t);", body)
        self.assertIn("p < ENG_MEM_SLOTS ? (gr_part_t *)ENG_MEM(p) : 0", body)

    def test_note_on_checks_memory_before_part_dereference(self):
        body = function_body("static void grain_note_on(")
        self.assertLess(body.index("if (!P)"), body.index("P->g[i].owner"))
        self.assertLess(body.index("if (!P)"), body.index("gr_find("))

    def test_block_checks_memory_before_part_dereference(self):
        body = function_body("static void grain_block(")
        self.assertLess(body.index("if (!P)"), body.index("P->src"))
        self.assertLess(body.index("if (!P)"), body.index("gr_build("))

    def test_render_silences_invalid_memory_before_grain_state_access(self):
        body = function_body("static void grain_render(")
        guard = body.index("if (!P)")
        self.assertLess(guard, body.index("P->nz"))
        self.assertLess(guard, body.index("P->g[i]"))
        self.assertIn("out[i] = 0;", body[guard:])

    def test_all_three_callbacks_use_checked_memory_lookup(self):
        for signature in (
            "static void grain_note_on(",
            "static void grain_block(",
            "static void grain_render(",
        ):
            self.assertIn("gr_of(t)", function_body(signature))


if __name__ == "__main__":
    unittest.main(verbosity=2)

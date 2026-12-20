#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Tests for the opt-in CFG target-cost diagnostic."""
from pathlib import Path
import tempfile
import unittest
import target_budget_cfg as cfg


class GraphTests(unittest.TestCase):
    def test_natural_loop_bodies_match_independent_exhaustive_oracle(self):
        # Exhaust every directed three-node graph. The oracle defines a natural
        # loop body as nodes reachable from the header (without re-entering it)
        # that can also reach the latch. Dominance is checked by deleting each
        # candidate dominator and testing whether the latch remains reachable.
        import itertools

        nodes = range(3)
        edges = list(itertools.product(nodes, repeat=2))

        def reachable(graph, start, blocked=None):
            seen = {start}
            work = [start]
            while work:
                node = work.pop()
                for target in graph[node]:
                    if target == blocked or target in seen:
                        continue
                    seen.add(target)
                    work.append(target)
            return seen

        for mask in range(1 << len(edges)):
            graph = {node: set() for node in nodes}
            for bit, (source, target) in enumerate(edges):
                if mask & (1 << bit):
                    graph[source].add(target)
            live = reachable(graph, 0)
            expected = {node: set() for node in nodes}
            for head in live:
                for tail in live:
                    if head not in graph[tail]:
                        continue
                    dominates = head == 0 or head == tail or tail not in reachable(
                        graph, 0, blocked=head)
                    if not dominates:
                        continue
                    if tail == head:
                        # A self-loop's natural body is the header alone;
                        # do not follow unrelated outgoing paths from it.
                        body = {head}
                    else:
                        # Restrict the header-to-latch region to nodes
                        # dominated by the header. A path may leave the
                        # header's dominated region and later re-enter it;
                        # those outside nodes are not part of this loop.
                        dominated = (set(live) if head == 0 else {
                            node for node in live
                            if node == head or node not in reachable(
                                graph, 0, blocked=head)
                        })
                        forward = set()
                        work = [node for node in graph[head]
                                if node != head and node in dominated]
                        while work:
                            node = work.pop()
                            if node in forward:
                                continue
                            forward.add(node)
                            work.extend(target for target in graph[node]
                                        if target != head and target in dominated
                                        and target not in forward)
                        forward.add(head)
                        reverse = {node: set() for node in nodes}
                        for source, targets in graph.items():
                            for target in targets:
                                reverse[target].add(source)
                        can_reach_tail = reachable(reverse, tail)
                        body = (forward & can_reach_tail) | {head}
                    for node in body:
                        expected[node].add(head)

            insns = [(0x100 + 2 * node, "nop", node) for node in nodes]
            actual = cfg.analyze(insns, graph)["loop_headers"]
            normalized = {
                node: {(address - 0x100) // 2 for address in headers}
                for node, headers in actual.items()
            }
            self.assertEqual(normalized, expected, "graph mask %d" % mask)

    def test_active_fx_stages_are_in_cfg_audit_set(self):
        self.assertIn("perf_flanger", cfg.CFG_FUNCS)
        self.assertIn("perf_phaser", cfg.CFG_FUNCS)

    def test_optional_functions_reuse_existing_reference_budgets(self):
        self.assertEqual(cfg.OPTIONAL["mix_part"], 1754)
        self.assertEqual(cfg.OPTIONAL["uac_tap48"], 642)

    def test_marbles_control_rate_is_not_given_audio_irq_budget(self):
        self.assertIn("marbles_engine_next", cfg.CFG_FUNCS)
        self.assertIn("marbles_engine_next", cfg.NO_IRQ_BUDGET)

    def test_legacy_backward_branch_is_rejected_without_dominance(self):
        insns = [(0x100, "entry", 1),
                 (0x102, "body", 2),
                 (0x104, "if (r0 != 0) goto -2 <fn+0x2 : 102 >", 3),
                 (0x106, "exit", 4)]
        graph = {0: {1, 2}, 1: {2}, 2: {1, 3}, 3: set()}
        positions = {0x100: 0, 0x102: 1, 0x104: 2, 0x106: 3}
        result = cfg.legacy_branch_classification(insns, graph, positions)
        self.assertEqual(result["branches"], 1)
        self.assertEqual(result["natural"], 0)
        self.assertEqual(result["rejected"], 1)
        self.assertEqual(result["cyclic_rejected"], 1)
        self.assertEqual(result["noncyclic_rejected"], 0)
        self.assertEqual(result["rejected_details"], [(0x104, 0x102, True)])
        self.assertEqual(len(result["cyclic_rejected_sccs"]), 1)

    def test_backward_address_branch_without_return_path_is_noncyclic(self):
        # A lower-address conditional target is not a loop when control flow
        # from the target cannot return to the branch source. This occurs in
        # fm1_timer5_irq where guards jump to an earlier shared exit block.
        insns = [(0x100, "entry", 1),
                 (0x102, "shared exit", 2),
                 (0x104, "unused", 3),
                 (0x106, "unused", 4),
                 (0x108, "if (r0 == 0) goto -6 <fn+0x2 : 102 >", 5),
                 (0x10a, "ret", 6)]
        graph = {0: {1, 4}, 1: {5}, 2: set(), 3: set(),
                 4: {1, 5}, 5: set()}
        positions = {address: index for index, (address, _, _) in enumerate(insns)}
        result = cfg.legacy_branch_classification(insns, graph, positions)
        self.assertEqual(result["branches"], 1)
        self.assertEqual(result["natural"], 0)
        self.assertEqual(result["rejected"], 1)
        self.assertEqual(result["cyclic_rejected"], 0)
        self.assertEqual(result["noncyclic_rejected"], 1)
        self.assertEqual(result["rejected_details"], [(0x108, 0x102, False)])
        self.assertEqual(result["cyclic_rejected_sccs"], [])

    def test_rejected_edge_report_identifies_single_entry_cyclic_scc(self):
        # The whole SCC has one external entry (node 1), but node 2 does not
        # dominate node 3, so the internal 3->2 edge is not a natural backedge.
        insns = [(0x100, "entry", 1),
                 (0x102, "dispatch", 2),
                 (0x104, "body A", 3),
                 (0x106, "if (r0 != 0) goto -2 <fn+0x4 : 104 >", 4)]
        graph = {0: {1}, 1: {2, 3}, 2: {1}, 3: {1, 2}}
        positions = {0x100: 0, 0x102: 1, 0x104: 2, 0x106: 3}
        result = cfg.legacy_branch_classification(insns, graph, positions)
        self.assertEqual(result["cyclic_rejected"], 1)
        component, entries, edges = result["cyclic_rejected_sccs"][0]
        self.assertEqual(component, {1, 2, 3})
        self.assertEqual(entries, {1})
        self.assertEqual(edges, [(0x106, 0x104)])
        self.assertEqual(result["residual_irreducible_sccs"], [])

    def test_residual_scc_detects_multi_entry_irreducible_cycle(self):
        # Two independently entered paths feed a cycle whose two entry nodes
        # do not dominate one another. Neither return edge is a natural backedge.
        # Include a separate natural self-loop at node 3. Removing that
        # dominance-confirmed backedge must not hide the irreducible 1/2/3 core.
        graph = {0: {1, 2}, 1: {3}, 2: {3}, 3: {1, 2, 3}}
        insns = [(0x100, "entry", 1),
                 (0x102, "left", 2),
                 (0x104, "right", 3),
                 (0x106, "if (r0 != 0) goto -4 <fn+0x2 : 102 >", 4)]
        positions = {0x100: 0, 0x102: 1, 0x104: 2, 0x106: 3}
        result = cfg.legacy_branch_classification(insns, graph, positions)
        self.assertEqual(len(result["residual_irreducible_sccs"]), 1)
        component, entries = result["residual_irreducible_sccs"][0]
        self.assertEqual(component, {1, 2, 3})
        self.assertEqual(entries, {1, 2})

    def test_rejected_shared_target_is_kept_when_also_natural(self):
        # One edge to this lower-address target is a real loop backedge;
        # another branch reaches it from outside the loop. The target must
        # not be removed from the counterfactual because it is also natural.
        insns = [(0x100, "entry", 1),
                 (0x102, "loop header", 2),
                 (0x104, "loop body", 3),
                 (0x106, "if (r0 != 0) goto -4 <fn+0x2 : 102 >", 4),
                 (0x108, "if (r1 != 0) goto -6 <fn+0x2 : 102 >", 5),
                 (0x10a, "exit", 6)]
        graph = {0: {1, 4}, 1: {2, 5}, 2: {3}, 3: {1, 5},
                 4: {1, 5}, 5: set()}
        positions = {address: index for index, (address, _, _) in enumerate(insns)}
        result = cfg.legacy_branch_classification(insns, graph, positions)
        self.assertEqual(result["natural"], 1)
        self.assertEqual(result["rejected"], 1)
        self.assertEqual(result["rejected_only_targets"], set())
        adjusted = cfg.legacy_cost_without_rejected_heads(insns, set())
        self.assertEqual(adjusted["heads"], 1)
        self.assertGreater(adjusted["cost"], 0)

    def test_rejected_only_head_counterfactual_removes_legacy_loop_weight(self):
        insns = [(0x100, "entry", 1),
                 (0x102, "body", 2),
                 (0x104, "if (r0 != 0) goto -2 <fn+0x2 : 102 >", 3),
                 (0x106, "exit", 4)]
        baseline = cfg.legacy_candidate_summary(insns)
        adjusted = cfg.legacy_cost_without_rejected_heads(insns, {0x102})
        self.assertEqual(baseline["cost"], 2)
        self.assertEqual(adjusted["cost"], 0)
        self.assertEqual(adjusted["heads"], 0)

    def test_depth_mismatch_summary_reports_cost_by_depth_pair(self):
        insns = [(0x100, "entry", 1),
                 (0x102, "body", 2),
                 (0x104, "if (r0 != 0) goto -2 <fn+0x2 : 102 >", 3),
                 (0x106, "exit", 4)]
        mismatch, ranges = cfg.depth_mismatch_summary(insns, [0, 0, 0, 0], set())
        self.assertEqual(mismatch[(1, 0)], 2)
        self.assertEqual(len(ranges[(1, 0)]), 1)
        self.assertEqual(ranges[(1, 0)][0]["start"], 0x102)
        self.assertEqual(ranges[(1, 0)][0]["end"], 0x104)
        self.assertEqual(ranges[(1, 0)][0]["instructions"], 2)
        self.assertEqual(ranges[(1, 0)][0]["legacy_cost"], 2)
        self.assertEqual(ranges[(1, 0)][0]["cfg_cost"], 0)
        self.assertEqual(ranges[(1, 0)][0]["delta"], 2)

    def test_legacy_candidate_summary_reports_address_only_backedge(self):
        insns = [(0x100, "entry", 1),
                 (0x102, "if (r0 != 0) goto -2 <fm1_alnk0_irq : 100 >", 2),
                 (0x104, "exit", 3)]
        summary = cfg.legacy_candidate_summary(insns)
        self.assertEqual(summary["heads"], 1)
        self.assertEqual(summary["spans"], 1)
        self.assertEqual(summary["cost"], 2)

    def test_dominance_excludes_backward_address_without_dominance(self):
        graph = {0: {1, 2}, 1: {3}, 2: {3, 4}, 3: {4}, 4: {1, 5}, 5: set()}
        dom, reachable, _ = cfg.dominators(graph)
        self.assertIn(4, reachable)
        self.assertNotIn(1, dom[4])

    def test_forward_goto_join_does_not_turn_alternate_path_into_cycle(self):
        # Mirrors fm1_alnk0_irq around 0x20091b6-0x20091ce:
        # the conditional branch reaches an alternate call block, which
        # unconditionally jumps forward to a shared join. That path is not
        # cyclic merely because the branch target has a lower address.
        insns = [
            (0x100, "if (r1 == 0) goto 6 <fn+0xc : 10c >", 1),
            (0x102, "call lowest_held", 2),
            (0x104, "r13 = 0", 3),
            (0x106, "goto 10 <fn+0x14 : 114 >", 4),
            (0x10c, "r14 = h[r0+74] (s)", 5),
            (0x10e, "if (r14 == 0) goto -12 <fn+0x2 : 102 >", 6),
            (0x110, "r0 = 0", 7),
            (0x112, "r13 = 1", 8),
            (0x114, "join", 9),
            (0x116, "loop body", 10),
            (0x118, "if (r2 != 0) goto -2 <fn+0x16 : 116 >", 11),
            (0x11a, "exit", 12),
        ]
        graph, positions = cfg.build_cfg(insns, [], {})
        self.assertEqual(graph[3], {8})  # no fallthrough from the forward goto
        # The surrounding IRQ loop returns to the entry before this branch.
        # The rejected edge is therefore inside a cycle, but is not a natural
        # backedge: the branch target does not dominate its source.
        graph[9].add(0)
        result = cfg.legacy_branch_classification(insns, graph, positions)
        self.assertEqual(result["rejected"], 1)
        self.assertEqual(result["cyclic_rejected"], 1)
        self.assertEqual(result["noncyclic_rejected"], 0)

    def test_unconditional_backward_goto_is_natural_loop(self):
        insns = [(0x100, "entry", 1), (0x102, "body", 2),
                 (0x104, "goto -2 <fn+0x2 : 102 >", 3),
                 (0x106, "exit", 4)]
        graph = {0: {1}, 1: {2}, 2: {1}, 3: set()}
        result = cfg.analyze(insns, graph)
        self.assertEqual(result["backedges"], 1)
        self.assertEqual(result["loops"], 1)
        self.assertEqual(result["loop"], 2)
        self.assertEqual(result["cost"], 2)

    def test_forward_address_natural_backedge_is_counted(self):
        # The control-flow backedge goes to a higher address: address order
        # must not decide whether a CFG edge closes a natural loop.
        insns = [(0x100, "entry", 1), (0x102, "latch", 2),
                 (0x104, "body", 3), (0x106, "header", 4),
                 (0x108, "exit", 5)]
        graph = {0: {3}, 1: {3}, 2: {1}, 3: {2, 4}, 4: set()}
        result = cfg.analyze(insns, graph)
        self.assertEqual(result["backedges"], 1)
        self.assertEqual(result["loops"], 1)
        self.assertEqual(result["depths"][1:4], [1, 1, 1])
        self.assertEqual(result["cost"], 3)

    def test_multi_entry_region_is_not_a_natural_loop(self):
        graph = {0: {1, 2}, 1: {3}, 2: {3, 4}, 3: {4}, 4: {1, 5}, 5: set()}
        dom, _, _ = cfg.dominators(graph)
        self.assertNotIn(1, dom[4])

    def test_unreachable_predecessor_does_not_create_scc_entry(self):
        # Node 4 is dead code. Its edge into the reachable cycle must not
        # make the cycle appear irreducible or multi-entry.
        graph = {0: {1}, 1: {2}, 2: {1, 3}, 3: set(), 4: {2}}
        _, reachable, _ = cfg.dominators(graph)
        _, irreducible = cfg.strongly_connected_components(graph, reachable)
        self.assertEqual(irreducible, [])


class StructuredBlockTests(unittest.TestCase):
    def test_conditional_backward_branch_keeps_fallthrough(self):
        listing = self.write_listing("""fm1_alnk0_irq:
 100: 00 00  if (r0 != 0) goto -4 <fn+0x0 : 100 >
 102: 00 00  r1 = 1
 104: 00 00  ret
""")
        insns, blocks = cfg.parse_functions(listing)["fm1_alnk0_irq"]
        graph, _ = cfg.build_cfg(insns, blocks, {})
        # A conditional branch must retain both its taken edge and its
        # sequential edge; otherwise the exit path disappears from the CFG.
        self.assertEqual(graph[0], {0, 1})
        result = cfg.analyze(insns, graph)
        self.assertEqual(result["backedges"], 1)
        self.assertEqual(result["loops"], 1)

    def write_listing(self, text):
        temp = tempfile.NamedTemporaryFile("w", suffix=".dis", delete=False)
        self.addCleanup(lambda: Path(temp.name).unlink(missing_ok=True))
        temp.write(text)
        temp.close()
        return temp.name

    def test_nested_if_else_and_annotated_closes(self):
        listing = self.write_listing("""fm1_alnk0_irq:
 100: 00 00  if (r0 != 0) {
 102: 00 00  if (r1 != 0) {
 104: 00 00  r2 = 1
                                } <INNER : 200 >
 106: 00 00  r2 = 2
                                } else { <OUTER_ELSE : 204 >
 108: 00 00  r2 = 3
                                } <OUTER_END : 208 >
 10a: 00 00  {pc, r15-r4} = [sp++]
""")
        functions = cfg.parse_functions(listing)
        insns, blocks = functions["fm1_alnk0_irq"]
        self.assertEqual(len(blocks), 2)
        graph, _ = cfg.build_cfg(insns, blocks, {})
        self.assertEqual(graph[0], {1, 4})
        self.assertEqual(graph[1], {2, 3})
        self.assertEqual(graph[3], {5})
        self.assertEqual(graph[4], {5})
        self.assertEqual(graph[5], set())

    def test_register_list_braces_are_not_structural_blocks(self):
        listing = self.write_listing("""fm1_alnk0_irq:
 100: 00 00  {pc, r15-r4} = [sp++]
""")
        insns, blocks = cfg.parse_functions(listing)["fm1_alnk0_irq"]
        self.assertEqual(len(insns), 1)
        self.assertEqual(blocks, [])

    def test_unbalanced_if_is_rejected(self):
        listing = self.write_listing("""fm1_alnk0_irq:
 100: 00 00  if (r0 != 0) {
 102: 00 00  r1 = 1
""")
        with self.assertRaisesRegex(ValueError, "unclosed structured if"):
            cfg.parse_functions(listing)


class JumpTableTests(unittest.TestCase):
    def write_listing(self, text):
        temp = tempfile.NamedTemporaryFile("w", suffix=".dis", delete=False)
        self.addCleanup(lambda: Path(temp.name).unlink(missing_ok=True))
        temp.write(text)
        temp.close()
        return temp.name

    def test_tbb_alignment_byte_is_not_an_entry(self):
        listing = self.write_listing("""fm1_alnk0_irq:
 100: 00 00  if (r0 > 2) goto 10 <fm1_alnk0_irq+0x10 : 110 >
 102: 00 00  tbb [r0]
.GJTIS:
 104: 02     < 2 : 0x2 >
 105: 03     < 3 : 0x3 >
 106: 04     < 4 : 0x4 >
 107: ff
 108: 00 00  ret
 10a: 00 00  ret
 10c: 00 00  ret
""")
        tables, counts = cfg.decode_jump_tables(listing)
        self.assertEqual(counts["tbb"], 1)
        self.assertEqual(tables[0x102], [0x108, 0x10a, 0x10c])

    def test_tbh_entries_are_little_endian(self):
        listing = self.write_listing("""fm1_alnk0_irq:
 200: 00 00  if (r0 > 1) goto 8 <fm1_alnk0_irq+0x8 : 20a >
 202: 00 00  tbh [r0]
.GJTIS:
 204: 02 00 < 2 : 0x2 >
 206: 03 00 < 3 : 0x3 >
 208: 00 00  ret
 20a: 00 00  ret
""")
        tables, counts = cfg.decode_jump_tables(listing)
        self.assertEqual(counts["tbh"], 1)
        self.assertEqual(tables[0x202], [0x208, 0x20a])

    def test_missing_table_guard_is_rejected(self):
        listing = self.write_listing("""fm1_alnk0_irq:
 100: 00 00  tbb [r0]
.GJTIS:
 102: 02     < 2 : 0x2 >
 103: 03     < 3 : 0x3 >
 104: 00 00  ret
""")
        with self.assertRaisesRegex(ValueError, "no bounded guard"):
            cfg.decode_jump_tables(listing)


class CostAnalysisTests(unittest.TestCase):
    def make_insns(self, *texts):
        return [(0x100 + index * 2, text, index + 1)
                for index, text in enumerate(texts)]

    def test_overlapping_legacy_spans_collapse_cfg_nested_loops(self):
        # The inner CFG loop is structurally nested, but its latch is laid
        # out beyond the outer loop's latch. The legacy address spans overlap
        # without containment and are therefore merged into one span.
        insns = [(0x100, "entry", 1),
                 (0x104, "outer header", 2),
                 (0x108, "inner header", 3),
                 (0x10a, "outer latch", 4),
                 (0x10c, "inner body", 5),
                 (0x110, "inner latch", 6),
                 (0x112, "exit", 7)]
        graph = {0: {1}, 1: {2, 6}, 2: {3}, 3: {1, 4},
                 4: {5}, 5: {2}, 6: set()}
        result = cfg.analyze(insns, graph)
        legacy_spans = cfg.PRODUCTION["spans"](
            {0x104: 0x10a, 0x108: 0x110})
        self.assertEqual(legacy_spans, [(0x104, 0x110)])
        self.assertEqual(result["loops"], 2)
        self.assertEqual(result["loop_headers"][3], [0x104, 0x108])
        self.assertEqual(result["depths"][3], 2)

    def test_removing_middle_head_splits_a_merged_legacy_span(self):
        # Three overlapping, non-contained address spans collapse into one.
        # Removing the middle head exposes two separate spans. Therefore a
        # per-head cost cannot be calculated independently of span merging.
        heads = {0x100: 0x108, 0x106: 0x10e, 0x10c: 0x114}
        self.assertEqual(cfg.PRODUCTION["spans"](heads), [(0x100, 0x114)])
        del heads[0x106]
        self.assertEqual(cfg.PRODUCTION["spans"](heads),
                         [(0x100, 0x108), (0x10c, 0x114)])

    def test_nested_natural_loops_apply_fourfold_inner_weight(self):
        insns = self.make_insns("entry", "outer", "inner", "latch", "exit")
        graph = {0: {1}, 1: {2, 4}, 2: {3}, 3: {2, 1}, 4: set()}
        result = cfg.analyze(insns, graph)
        self.assertEqual(result["backedges"], 2)
        self.assertEqual(result["loops"], 2)
        self.assertEqual(result["loop"], 3)
        self.assertEqual(result["cost"], 9)
        self.assertEqual(result["loop_details"][1]["latches"], [3])
        self.assertEqual(result["loop_details"][1]["body"], [1, 2, 3])
        self.assertEqual(result["loop_details"][2]["latches"], [3])
        self.assertEqual(result["loop_details"][2]["body"], [2, 3])

    def test_natural_loop_excludes_preheader_and_its_instructions(self):
        insns = self.make_insns("preheader", "header", "body", "latch", "exit")
        graph = {0: {1},  1: {2, 4}, 2: {3}, 3: {1}, 4: set()}
        result = cfg.analyze(insns, graph)
        self.assertEqual(result["loops"], 1)
        self.assertEqual(result["loop"], 3)
        self.assertEqual(result["cost"], 3)

    def test_lower_address_side_block_can_belong_to_natural_loop(self):
        # The side block is laid out before the header but is reached from
        # inside the loop and flows back into its body before the latch.
        insns = [(0x100, "entry", 1),
                 (0x102, "side block before header", 2),
                 (0x104, "loop header", 3),
                 (0x106, "body", 4),
                 (0x108, "side-block branch", 5),
                 (0x10a, "continue", 6),
                 (0x10c, "latch", 7)]
        graph = {0: {2}, 1: {5}, 2: {3}, 3: {4},
                 4: {1}, 5: {6}, 6: {2}}
        result = cfg.analyze(insns, graph)
        self.assertEqual(result["loops"], 1)
        self.assertEqual(result["backedges"], 1)
        self.assertEqual(result["depths"][1:], [1, 1, 1, 1, 1, 1])
        self.assertEqual(result["loop_headers"][1], [0x104])
        # The natural loop's body is not a contiguous address interval:
        # node 1 (0x102) is reached from the loop body, despite preceding
        # the header (0x104) in the disassembly.
        self.assertEqual(result["loop_details"][2]["latches"], [6])
        self.assertEqual(result["loop_details"][2]["body"], [1, 2, 3, 4, 5, 6])
        self.assertEqual(result["loop"], 6)
        self.assertEqual(result["cost"], 6)

    def test_divide_inside_loop_adds_nine_weighted_units(self):
        insns = self.make_insns("entry", "r0 = r1 + r2", "r0 = r1 / r2", "exit")
        graph = {0: {1}, 1: {2}, 2: {1, 3}, 3: set()}
        result = cfg.analyze(insns, graph)
        self.assertEqual(result["loop"], 2)
        self.assertEqual(result["div"], 1)
        self.assertEqual(result["cost"], 10)

    def test_irreducible_cycle_is_reported_not_counted_as_natural_loop(self):
        insns = self.make_insns("entry", "left", "right", "join", "exit")
        graph = {0: {1, 2}, 1: {3}, 2: {3}, 3: {1, 2, 4}, 4: set()}
        result = cfg.analyze(insns, graph)
        self.assertEqual(result["loops"], 0)
        self.assertEqual(result["cost"], 0)
        self.assertEqual(sum(len(component) for component, _ in result["irreducible"]), 3)
        self.assertEqual(len(result["irreducible"]), 1)
        self.assertEqual(len(result["irreducible"][0][1]), 2)


class AttributionTests(unittest.TestCase):
    def test_rejected_head_marginals_reconcile_after_span_recalculation(self):
        insns = [
            (0x100, "entry", 1),
            (0x102, "first body", 2),
            (0x104, "if r0 goto -4 <fn: 100 >", 3),
            (0x106, "second body", 4),
            (0x108, "if r1 goto -2 <fn: 106 >", 5),
        ]
        result = cfg.legacy_head_attribution(insns, {0x100, 0x106})
        self.assertEqual(result["baseline"], 5)
        self.assertEqual(result["final"], 0)
        self.assertEqual(sum(row[2] for row in result["rows"]), 5)
        self.assertEqual(result["baseline"] - result["final"], 5)
        self.assertEqual([row[0] for row in result["rows"]], [0x100, 0x106])

    def test_attribution_is_deterministic_for_overlapping_span_heads(self):
        insns = [
            (0x100, "a", 1),
            (0x102, "b", 2),
            (0x104, "if r0 goto -4 <fn: 100 >", 3),
            (0x106, "c", 4),
            (0x108, "if r1 goto -4 <fn: 102 >", 5),
            (0x10a, "d", 6),
            (0x10c, "if r2 goto -4 <fn: 106 >", 7),
        ]
        first = cfg.legacy_head_attribution(insns, {0x100, 0x102, 0x106})
        second = cfg.legacy_head_attribution(insns, {0x100, 0x102, 0x106})
        self.assertEqual(first, second)
        self.assertEqual(sum(row[2] for row in first["rows"]),
                         first["baseline"] - first["final"])


if __name__ == "__main__":
    unittest.main()

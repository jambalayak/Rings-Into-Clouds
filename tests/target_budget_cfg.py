#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Opt-in CFG-based target-cost diagnostic. Does not update or replace target_budget.py."""
from __future__ import annotations
import argparse
import collections
import re
import runpy
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
PRODUCTION = runpy.run_path(str(ROOT / "target_budget.py"))
FUNCS = PRODUCTION["FUNCS"]
OPTIONAL = PRODUCTION["OPTIONAL"]
# These active noinline FX stages have budget entries but were omitted from the
# legacy estimator FUNCS list. Keep them in this diagnostic until the audit gap is resolved.
CFG_FUNCS = list(dict.fromkeys(FUNCS + ["perf_flanger", "perf_phaser"]))
# Control-rate Marbles work is reported, but is not assigned an audio-IRQ budget.
NO_IRQ_BUDGET = {"marbles_engine_next"}
LABEL = re.compile(r"^([A-Za-z_][A-Za-z_0-9.]*):$")
INSN = re.compile(r"^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*(.*)$")
ADDRESS = re.compile(r"^\s*[0-9a-f]+:")
UNDECODED = re.compile(r"^(?:\.\w+|\(bad\)|unknown\b|unknown_instruction\b)", re.I)
STRUCT_CLOSE = re.compile(r"^\s*}\s*(else\s*\{)?\s*(?:<.*>)?\s*$")
STRUCT_OPEN = re.compile(r"^(?:if|ifs)\s*\(.*\)\s*\{$")
BRANCH_TARGET = re.compile(r"goto\s+[-+]?\d+\s+<[^>]*:\s*([0-9a-f]+)\s*>")
GUARD = re.compile(r"\bif(?:s)?\s*\([^)]*>\s*(\d+)\)\s*goto")
RETURN = re.compile(r"^(?:rts\b|ret\b)|\{[^}]*\bpc\b[^}]*\}\s*=\s*\[sp\+\+\]")
DIVIDE = re.compile(r"= r\d+ / r\d+")


def parse_functions(path):
    """Read target functions and structured if/else ranges; reject malformed source rows."""
    result = {}
    name = None
    insns = []
    blocks = []
    stack = []

    def finish(line_no):
        if name is None or not insns:
            return
        if stack:
            raise ValueError(f"{path}:{line_no}: {name}: unclosed structured if at line {stack[-1]['line']}")
        result[name] = (insns.copy(), blocks.copy())

    with open(path, encoding="utf-8") as source:
        for line_no, line in enumerate(source, 1):
            label = LABEL.match(line.strip())
            if label:
                new_name = label.group(1)
                if not new_name.startswith("."):
                    finish(line_no)
                    name = new_name if new_name in CFG_FUNCS else None
                    insns, blocks, stack = [], [], []
                continue

            if name is None:
                continue
            match = INSN.match(line)
            if match:
                text = match.group(3).strip()
                if text.startswith("<"):
                    continue
                if not text or UNDECODED.match(text):
                    raise ValueError(f"{path}:{line_no}: {name}: undecoded instruction: {text or '(empty)'}")
                index = len(insns)
                insns.append((int(match.group(1), 16), text, line_no))
                if STRUCT_OPEN.match(text):
                    stack.append({"header": index, "then_start": index + 1,
                                  "else": None, "line": line_no})
                continue

            marker = STRUCT_CLOSE.match(line.rstrip("\n"))
            if marker:
                if marker.group(1):
                    if not stack:
                        raise ValueError(f"{path}:{line_no}: {name}: else without if")
                    block = stack[-1]
                    if block["else"] is not None:
                        raise ValueError(f"{path}:{line_no}: {name}: duplicate else")
                    block["then_end"] = len(insns)
                    block["else"] = len(insns)
                else:
                    if not stack:
                        raise ValueError(f"{path}:{line_no}: {name}: unmatched structured close")
                    block = stack.pop()
                    block["end"] = len(insns)
                    blocks.append(block)
                continue

            if ADDRESS.match(line):
                raise ValueError(f"{path}:{line_no}: {name}: unparsed instruction row: {line.strip()}")
    finish(line_no if 'line_no' in locals() else 0)
    return result


def decode_jump_tables(path):
    """Decode bounded TBB/TBH tables and validate every target against instruction starts."""
    lines = Path(path).read_text(encoding="utf-8").splitlines()
    rows = []
    instruction_addresses = set()
    for line_no, line in enumerate(lines):
        match = INSN.match(line)
        if not match:
            continue
        text = match.group(3).strip()
        address = int(match.group(1), 16)
        if not text.startswith("<"):
            instruction_addresses.add(address)
            rows.append((line_no, address, text))

    tables = {}
    counts = collections.Counter()
    for line_no, dispatch, text in rows:
        if not re.match(r"tb[bh]\b", text):
            continue
        kind = text[:3]
        upper_bound = None
        for prior in range(line_no - 1, max(-1, line_no - 33), -1):
            match = INSN.match(lines[prior])
            if match:
                guard = GUARD.search(match.group(3).strip())
                if guard:
                    upper_bound = int(guard.group(1))
                    break
        if upper_bound is None:
            raise ValueError(f"{dispatch:x}: {kind} dispatch has no bounded guard in preceding 32 lines")
        expected = upper_bound + 1
        values = []
        for row in lines[line_no + 1:]:
            if len(values) == expected:
                break
            match = INSN.match(row)
            if not match or not match.group(3).strip().startswith("<"):
                continue
            octets = [int(value, 16) for value in match.group(2).split()]
            if kind == "tbb":
                if len(octets) < 1:
                    raise ValueError(f"{dispatch:x}: malformed TBB entry")
                values.append(octets[0])
            else:
                if len(octets) < 2:
                    raise ValueError(f"{dispatch:x}: malformed TBH entry")
                values.append(octets[0] | (octets[1] << 8))
        if len(values) != expected:
            raise ValueError(f"{dispatch:x}: expected {expected} {kind} entries, found {len(values)}")
        targets = [dispatch + 2 + 2 * value for value in values]
        missing = [target for target in targets if target not in instruction_addresses]
        if missing:
            raise ValueError(f"{dispatch:x}: {kind} targets do not resolve: {', '.join(hex(x) for x in missing)}")
        tables[dispatch] = targets
        counts[kind] += 1
    return tables, counts


def build_cfg(insns, blocks, tables):
    """Build instruction-index CFG, including compiler-structured if/else and TBB/TBH."""
    positions = {address: index for index, (address, _, _) in enumerate(insns)}
    graph = {index: set() for index in range(len(insns))}
    for index, (address, text, _) in enumerate(insns):
        is_return = bool(RETURN.search(text))
        if index + 1 < len(insns) and not is_return:
            graph[index].add(index + 1)
        if re.match(r"tb[bh]\b", text):
            graph[index].clear()
            if address not in tables:
                raise ValueError(f"{address:x}: undecoded {text[:3]} dispatch")
            for target in tables[address]:
                if target not in positions:
                    raise ValueError(f"{address:x}: jump-table target {target:x} is outside function")
                graph[index].add(positions[target])
        if "goto" in text:
            match = BRANCH_TARGET.search(text)
            if not match:
                raise ValueError(f"{address:x}: cannot decode branch target: {text}")
            target = int(match.group(1), 16)
            if target not in positions:
                raise ValueError(f"{address:x}: branch target {target:x} is outside function")
            graph[index].add(positions[target])
            if text.startswith("goto "):
                graph[index].discard(index + 1)

    for block in blocks:
        header = block["header"]
        then_start = block["then_start"]
        end = block["end"]
        else_start = block["else"]
        graph[header].clear()
        then_limit = else_start if else_start is not None else end
        if then_start < then_limit:
            graph[header].add(then_start)
        elif end < len(insns):
            graph[header].add(end)
        if else_start is not None:
            if else_start < end:
                graph[header].add(else_start)
            elif end < len(insns):
                graph[header].add(end)
            if block["then_end"] > then_start:
                then_latch = block["then_end"] - 1
                then_text = insns[then_latch][1]
                has_fallthrough = not (then_text.startswith("goto ") or
                                       re.match(r"tb[bh]\b", then_text) or RETURN.search(then_text))
                if has_fallthrough:
                    graph[then_latch].discard(then_latch + 1)
                    if end < len(insns):
                        graph[then_latch].add(end)
        elif end < len(insns):
            graph[header].add(end)
    return graph, positions


def dominators(graph, entry=0):
    predecessors = {node: set() for node in graph}
    for source, successors in graph.items():
        for target in successors:
            predecessors[target].add(source)
    reachable = {entry}
    work = [entry]
    while work:
        for target in graph[work.pop()]:
            if target not in reachable:
                reachable.add(target)
                work.append(target)
    dom = {node: ({node} if node == entry else set(reachable)) for node in reachable}
    changed = True
    while changed:
        changed = False
        for node in reachable - {entry}:
            incoming = predecessors[node] & reachable
            common = set.intersection(*(dom[pred] for pred in incoming)) if incoming else set()
            updated = {node} | common
            if updated != dom[node]:
                dom[node] = updated
                changed = True
    return dom, reachable, predecessors


def strongly_connected_components(graph, reachable, entry=0):
    """Tarjan SCCs; report cyclic components with multiple external entry nodes."""
    index = 0
    indices, low, stack, on_stack, components = {}, {}, [], set(), []

    def visit(node):
        nonlocal index
        indices[node] = low[node] = index
        index += 1
        stack.append(node)
        on_stack.add(node)
        for target in graph[node] & reachable:
            if target not in indices:
                visit(target)
                low[node] = min(low[node], low[target])
            elif target in on_stack:
                low[node] = min(low[node], indices[target])
        if low[node] == indices[node]:
            component = set()
            while True:
                item = stack.pop()
                on_stack.remove(item)
                component.add(item)
                if item == node:
                    break
            components.append(component)

    for node in reachable:
        if node not in indices:
            visit(node)
    pred = {node: set() for node in graph}
    for source, targets in graph.items():
        for target in targets:
            pred[target].add(source)
    irreducible = []
    for component in components:
        cyclic = len(component) > 1 or any(node in graph[node] for node in component)
        # Only reachable predecessors can enter the reachable SCC. Ignoring
        # this filter lets dead code manufacture false multi-entry regions.
        entries = {node for node in component
                   if (pred[node] - component) & reachable}
        if entry in component:
            entries.add(entry)
        if cyclic and len(entries) > 1:
            irreducible.append((component, entries))
    return components, irreducible


def analyze(insns, graph):
    dom, reachable, predecessors = dominators(graph)
    loops_by_head = {}
    latches_by_head = collections.defaultdict(set)
    backedges = []
    for tail, successors in graph.items():
        for head in successors:
            if head in dom.get(tail, set()):
                backedges.append((tail, head))
                latches_by_head[head].add(tail)
                body = {head, tail}
                work = [tail]
                while work:
                    node = work.pop()
                    # A self-loop has tail == head. Do not expand the header's
                    # predecessors, or its preheader is incorrectly pulled into
                    # the natural loop body.
                    if node == head:
                        continue
                    for pred in predecessors[node]:
                        # The loop header is the boundary: its preheader predecessors
                        # are outside the natural loop and must never be pulled in.
                        if (pred != head and pred in reachable and head in dom.get(pred, set())
                                and pred not in body):
                            body.add(pred)
                            work.append(pred)
                loops_by_head.setdefault(head, set()).update(body)
    depth = {node: sum(node in body for body in loops_by_head.values()) for node in reachable}
    loop_instructions = sum(value > 0 for value in depth.values())
    cost = 0
    divides = calls = 0
    for node, nesting in depth.items():
        if not nesting:
            continue
        weight = 4 ** min(nesting - 1, 3)
        cost += weight
        text = insns[node][1]
        if DIVIDE.search(text):
            divides += 1
            cost += 8 * weight
        calls += text.startswith("call")
    _, irreducible = strongly_connected_components(graph, reachable, entry=0)
    loop_headers = {
        node: sorted(insns[head][0] for head, body in loops_by_head.items() if node in body)
        for node in range(len(insns))
    }
    return {"insns": len(insns), "reachable": len(reachable), "backedges": len(backedges),
            "loops": len(loops_by_head), "loop": loop_instructions, "div": divides,
            "call": calls, "cost": cost, "irreducible": irreducible,
            "depths": [depth.get(node, 0) for node in range(len(insns))],
            "loop_headers": loop_headers,
            "loop_details": {
                head: {
                    "latches": sorted(latches_by_head[head]),
                    "body": sorted(body),
                }
                for head, body in loops_by_head.items()
            }}




def legacy_branch_classification(insns, graph, positions):
    """Classify each legacy conditional backward branch by CFG dominance."""
    dom, reachable, _ = dominators(graph)
    components, _ = strongly_connected_components(graph, reachable)
    component_for = {node: component for component in components for node in component}
    # Remove every dominance backedge before finding residual cyclic SCCs.
    # Multi-entry SCCs in this residual graph expose irreducible cycles that
    # can be hidden inside one large, single-entry function-level SCC.
    residual_graph = {
        node: {target for target in targets
               if target in reachable and target not in dom.get(node, set())}
        for node, targets in graph.items()
    }
    _, residual_irreducible = strongly_connected_components(residual_graph, reachable)
    predecessors = {node: set() for node in graph}
    for source, targets in graph.items():
        for target in targets:
            predecessors[target].add(source)
    candidates = []
    rejected_details = []
    cyclic_rejected = 0
    cyclic_scc_edges = collections.defaultdict(list)
    for index, (address, text, _) in enumerate(insns):
        match = PRODUCTION["TARGET"].search(text)
        if not match:
            continue
        target = int(match.group(1), 16)
        if target >= address or target not in positions:
            continue
        head = positions[target]
        natural = head in dom.get(index, set()) and head in graph.get(index, set())
        cyclic = False
        if not natural:
            component = component_for.get(index, set())
            cyclic = head in component and (len(component) > 1 or index in graph.get(index, set()))
            if cyclic:
                cyclic_rejected += 1
                cyclic_scc_edges[frozenset(component)].append((address, target))
            rejected_details.append((address, target, cyclic))
        candidates.append((address, target, natural))
    rejected = sum(1 for _, _, natural in candidates if not natural)
    natural_targets = {target for _, target, natural in candidates if natural}
    rejected_targets = {target for _, target, natural in candidates if not natural}
    rejected_only_targets = rejected_targets - natural_targets
    cyclic_sccs = []
    for frozen_component, edges in cyclic_scc_edges.items():
        component = set(frozen_component)
        entries = {node for node in component
                   if (predecessors[node] - component) & reachable}
        if 0 in component:
            entries.add(0)
        cyclic_sccs.append((component, entries, edges))
    return {
        "branches": len(candidates),
        "natural": sum(1 for _, _, natural in candidates if natural),
        "rejected": rejected,
        "cyclic_rejected": cyclic_rejected,
        "noncyclic_rejected": rejected - cyclic_rejected,
        "rejected_only_targets": rejected_only_targets,
        "rejected_details": rejected_details,
        "cyclic_rejected_sccs": cyclic_sccs,
        "residual_irreducible_sccs": residual_irreducible,
        "rejected_examples": [(address, target, natural) for address, target, natural in candidates
                              if not natural][:12],
    }



def legacy_candidate_summary(insns):
    """Summarize address-only loop candidates used by the legacy estimator."""
    rows = [(address, text) for address, text, _ in insns]
    if not rows:
        return {"cost": 0, "heads": 0, "spans": 0}
    low = rows[0][0]
    heads = {}
    for address, text in rows:
        match = PRODUCTION["TARGET"].search(text)
        if match:
            target = int(match.group(1), 16)
            if low <= target < address:
                heads[target] = max(heads.get(target, address), address)
    spans = PRODUCTION["spans"](heads)
    legacy = PRODUCTION["cost"](rows)
    return {"cost": legacy["cost"], "heads": len(heads), "spans": len(spans)}



def legacy_cost_without_rejected_heads(insns, rejected_only_targets):
    """Report-only counterfactual: recompute legacy cost without CFG-rejected-only heads."""
    rows = [(address, text) for address, text, _ in insns]
    if not rows:
        return {"cost": 0, "heads": 0, "spans": 0}
    low = rows[0][0]
    heads = {}
    for address, text in rows:
        match = PRODUCTION["TARGET"].search(text)
        if not match:
            continue
        target = int(match.group(1), 16)
        if low <= target < address and target not in rejected_only_targets:
            heads[target] = max(heads.get(target, address), address)
    loops = PRODUCTION["spans"](heads)
    weighted = 0
    for address, text in rows:
        depth = min(sum(head <= address <= end for head, end in loops), 4)
        if not depth:
            continue
        weight = 4 ** (depth - 1)
        weighted += weight
        if DIVIDE.search(text):
            weighted += 8 * weight
    return {"cost": weighted, "heads": len(heads), "spans": len(loops)}




def legacy_head_attribution(insns, rejected_only_targets):
    """Deterministic marginal attribution; each removal recomputes merged spans."""
    rows = [(address, text) for address, text, _ in insns]
    if not rows:
        return {"baseline": 0, "final": 0, "rows": []}
    low = rows[0][0]
    heads = {}
    for address, text in rows:
        match = PRODUCTION["TARGET"].search(text)
        if match:
            target = int(match.group(1), 16)
            if low <= target < address:
                heads[target] = max(heads.get(target, address), address)

    def weighted_cost(selected):
        spans = PRODUCTION["spans"](selected)
        total = 0
        for address, text in rows:
            depth = min(sum(head <= address <= end for head, end in spans), 4)
            if depth:
                weight = 4 ** (depth - 1)
                total += weight * (9 if DIVIDE.search(text) else 1)
        return total

    current = dict(heads)
    baseline = weighted_cost(current)
    rows_out = []
    for target in sorted(rejected_only_targets):
        if target not in current:
            continue
        isolated = dict(heads)
        isolated.pop(target)
        isolated_delta = baseline - weighted_cost(isolated)
        before = weighted_cost(current)
        current.pop(target)
        after = weighted_cost(current)
        rows_out.append((target, isolated_delta, before - after, after))
    return {"baseline": baseline, "final": weighted_cost(current), "rows": rows_out}



def depth_mismatch_summary(insns, cfg_depths, rejected_only_targets):
    """Compare CFG natural-loop depth with filtered legacy address-span depth."""
    rows = [(address, text) for address, text, _ in insns]
    low = rows[0][0] if rows else 0
    heads = {}
    for address, text in rows:
        match = PRODUCTION["TARGET"].search(text)
        if match:
            target = int(match.group(1), 16)
            if low <= target < address and target not in rejected_only_targets:
                heads[target] = max(heads.get(target, address), address)
    loops = PRODUCTION["spans"](heads)
    bins = collections.Counter()
    ranges = collections.defaultdict(list)
    active = None

    def finish_range(item):
        pair, start, start_index, end, count, legacy_cost, cfg_cost, delta = item
        ranges[pair].append({
            "start": start, "end": end, "start_index": start_index,
            "instructions": count, "legacy_cost": legacy_cost,
            "cfg_cost": cfg_cost, "delta": delta,
        })

    for index, (address, text, _) in enumerate(insns):
        legacy_depth = min(sum(head <= address <= end for head, end in loops), 4)
        cfg_depth = min(cfg_depths[index], 4)
        pair = (legacy_depth, cfg_depth)
        if legacy_depth == cfg_depth:
            if active is not None:
                finish_range(active)
                active = None
            continue
        legacy_weight = 4 ** (legacy_depth - 1) if legacy_depth else 0
        cfg_weight = 4 ** (cfg_depth - 1) if cfg_depth else 0
        divide_extra = 8 if DIVIDE.search(text) else 0
        legacy_cost = legacy_weight * (1 + divide_extra)
        cfg_cost = cfg_weight * (1 + divide_extra)
        delta = legacy_cost - cfg_cost
        bins[pair] += delta
        if active is not None and active[0] == pair and active[2] == index - 1:
            active[2] = index
            active[3] = address
            active[4] += 1
            active[5] += legacy_cost
            active[6] += cfg_cost
            active[7] += delta
        else:
            if active is not None:
                finish_range(active)
            active = [pair, address, index, address, 1,
                      legacy_cost, cfg_cost, delta]
    if active is not None:
        finish_range(active)
    return bins, ranges


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("dis", nargs="?", default="build/felucca.dis")
    parser.add_argument("--compare-budget", metavar="PATH",
                        help="report-only comparison against a target_budget.py budget file")
    args = parser.parse_args(argv)
    try:
        budgets = {}
        if args.compare_budget:
            with open(args.compare_budget, encoding="utf-8") as budget_file:
                for line_no, line in enumerate(budget_file, 1):
                    row = line.split("#", 1)[0].split()
                    if not row:
                        continue
                    if len(row) != 2 or not row[1].isdigit():
                        raise ValueError(f"{args.compare_budget}:{line_no}: malformed budget row")
                    budgets[row[0]] = int(row[1])
        functions = parse_functions(args.dis)
        tables, table_counts = decode_jump_tables(args.dis)
        missing = [name for name in CFG_FUNCS if name not in functions and name not in OPTIONAL]
        if missing:
            raise ValueError("missing required target functions: " + ", ".join(missing))
        print(f"cfg: jump tables {table_counts['tbb']} TBB + {table_counts['tbh']} TBH; all destinations resolved")
        totals = {"PASS": 0, "OVER": 0, "MISSING": 0}
        compared = set()
        for name in CFG_FUNCS:
            if name not in functions:
                continue
            insns, blocks = functions[name]
            graph, positions = build_cfg(insns, blocks, tables)
            result = analyze(insns, graph)
            legacy = legacy_candidate_summary(insns)
            branch_class = legacy_branch_classification(insns, graph, positions)
            if legacy["cost"] != result["cost"]:
                print(f"cfg: {name}: legacy address heuristic cost {legacy['cost']} "
                      f"({legacy['heads']} backward-target heads / {legacy['spans']} merged spans); "
                      f"CFG natural loops {result['loops']} heads, cost {result['cost']}")
                print(f"cfg: {name}: legacy conditional backward branches "
                      f"{branch_class['branches']}: {branch_class['natural']} natural, "
                      f"{branch_class['rejected']} rejected by CFG dominance "
                      f"({branch_class['cyclic_rejected']} in cycles, "
                      f"{branch_class['noncyclic_rejected']} not in a cycle)")
                if branch_class["rejected_details"]:
                    print(f"cfg: {name}: all rejected backward branches "
                          "(source -> target; cyclic-SCC membership):")
                    for source, target, cyclic in branch_class["rejected_details"]:
                        print(f"cfg: {name}:   {source:08x} -> {target:08x}; "
                              f"{'inside cyclic SCC' if cyclic else 'not in a cycle'}")
                for component, entries in branch_class["residual_irreducible_sccs"]:
                    component_addresses = sorted(insns[node][0] for node in component)
                    entry_addresses = sorted(insns[node][0] for node in entries)
                    print(f"cfg: {name}: irreducible residual SCC ({len(component)} nodes); "
                          f"entries [{', '.join(f'{address:x}' for address in entry_addresses)}]; "
                          f"members [{', '.join(f'{address:x}' for address in component_addresses[:16])}"
                          f"{' ...' if len(component_addresses) > 16 else ''}]")
                for component, entries, edges in branch_class["cyclic_rejected_sccs"]:
                    component_addresses = sorted(insns[node][0] for node in component)
                    entry_addresses = sorted(insns[node][0] for node in entries)
                    edge_text = ", ".join(f"{source:x}->{target:x}" for source, target in edges)
                    node_text = ", ".join(f"{address:x}" for address in component_addresses[:16])
                    suffix = " ..." if len(component_addresses) > 16 else ""
                    entry_text = ", ".join(f"{address:x}" for address in entry_addresses) or "none"
                    print(f"cfg: {name}: rejected edges inside cyclic SCC (not necessarily loop backedges; {len(component)} nodes); "
                          f"external entries [{entry_text}]; edges [{edge_text}]; "
                          f"members [{node_text}{suffix}]")
                if branch_class["rejected_only_targets"]:
                    counterfactual = legacy_cost_without_rejected_heads(
                        insns, branch_class["rejected_only_targets"])
                    print(f"cfg: {name}: report-only legacy cost excluding rejected-only heads "
                          f"{counterfactual['cost']} "
                          f"({counterfactual['heads']} heads / {counterfactual['spans']} spans); "
                          "not a replacement estimate")
                    attribution = legacy_head_attribution(
                        insns, branch_class["rejected_only_targets"])
                    print(f"cfg: {name}: rejected-head attribution in ascending target order "
                          f"(target, isolated delta, cumulative marginal, remaining cost):")
                    for target, isolated, marginal, remaining in attribution["rows"]:
                        print(f"cfg: {name}:   {target:08x} {isolated:5d} {marginal:5d} {remaining:5d}")
                    print(f"cfg: {name}: attribution reconciles "
                          f"{attribution['baseline']} - {attribution['final']} = "
                          f"{attribution['baseline'] - attribution['final']}")
                    mismatch, mismatch_ranges = depth_mismatch_summary(
                        insns, result["depths"], branch_class["rejected_only_targets"])
                    if mismatch:
                        detail = ", ".join(
                            f"legacy depth {legacy_depth} vs CFG depth {cfg_depth}: {delta:+d}"
                            for (legacy_depth, cfg_depth), delta in sorted(mismatch.items()))
                        print(f"cfg: {name}: filtered-legacy minus CFG depth cost by mismatch: {detail}")
                        for pair, ranges in sorted(mismatch_ranges.items()):
                            sample = ", ".join(
                                f"{item['start']:x}-{item['end']:x} "
                                f"({item['instructions']} insns, delta {item['delta']:+d})"
                                for item in ranges[:8])
                            print(f"cfg: {name}: depth {pair[0]}->{pair[1]} mismatch ranges "
                                  f"({len(ranges)}): {sample}")
                            for item in ranges[:8]:
                                headers = result["loop_headers"][item["start_index"]]
                                rendered = ", ".join(f"{head:x}" for head in headers) or "none"
                                print(f"cfg: {name}: range {item['start']:x}-{item['end']:x}: "
                                      f"{item['instructions']} instructions; "
                                      f"legacy {item['legacy_cost']}, CFG {item['cfg_cost']}, "
                                      f"legacy-CFG {item['delta']:+d}; natural-loop headers: {rendered}")
                        for head, detail in sorted(result["loop_details"].items()):
                            latches = ", ".join(f"{insns[node][0]:x}" for node in detail["latches"])
                            body_nodes = detail["body"]
                            groups = []
                            for node in body_nodes:
                                if not groups or node != groups[-1][-1] + 1:
                                    groups.append([node])
                                else:
                                    groups[-1].append(node)
                            body_ranges = ", ".join(
                                f"{insns[group[0]][0]:x}-{insns[group[-1]][0]:x}"
                                for group in groups)
                            print(f"cfg: {name}: natural loop header {insns[head][0]:08x}; "
                                  f"latches [{latches}]; body {len(body_nodes)} instructions; "
                                  f"ranges [{body_ranges}]")
            if result["reachable"] != result["insns"]:
                raise ValueError(f"{name}: {result['insns'] - result['reachable']} decoded instructions are unreachable")
            irr = sum(len(component) for component, _ in result["irreducible"])
            detail = (f"{result['backedges']} backedges, {result['loops']} loop heads, "
                      f"irreducible {irr}")
            for component, entries in result["irreducible"]:
                component_addresses = sorted(insns[node][0] for node in component)
                entry_addresses = sorted(insns[node][0] for node in entries)
                rendered_nodes = ", ".join(f"{address:x}" for address in component_addresses[:12])
                rendered_entries = ", ".join(f"{address:x}" for address in entry_addresses)
                suffix = " ..." if len(component_addresses) > 12 else ""
                print(f"cfg: {name}: multi-entry cyclic SCC {len(component)} nodes, "
                      f"{len(entries)} entries [{rendered_entries}]; "
                      f"nodes [{rendered_nodes}{suffix}]")
            if args.compare_budget:
                budget = budgets.get(name, OPTIONAL.get(name))
                compared.add(name)
                if name in NO_IRQ_BUDGET:
                    comparison = "control-rate only; no audio-IRQ budget"
                elif budget is None:
                    totals["MISSING"] += 1
                    comparison = "budget MISSING"
                else:
                    limit = budget * 1.10
                    delta = result["cost"] - budget
                    status = "PASS" if result["cost"] <= limit else "OVER"
                    totals[status] += 1
                    percent = f"({delta / budget:+.1%})" if budget else "(n/a)"
                    comparison = (f"budget {budget:5d}, delta {delta:+6d} "
                                  f"{percent}, {status}")
                print(f"cfg: {name:18s} cost {result['cost']:5d}; {comparison}; {detail}")
            else:
                print(f"cfg: {name:18s} {result['insns']:5d} instructions, {result['loop']:4d} in loops, "
                      f"{result['div']} divides, {result['call']:2d} calls there: cost {result['cost']:5d}; "
                      f"{detail}")
        if args.compare_budget:
            unused = sorted(set(budgets) - compared)
            print("cfg: comparison summary: "
                  f"{totals['PASS']} PASS, {totals['OVER']} OVER, "
                  f"{totals['MISSING']} without budget; "
                  f"{len(unused)} budget entries without parsed function")
            if unused:
                print("cfg: budget-only entries: " + ", ".join(unused))
    except (OSError, ValueError, KeyError) as error:
        print(f"cfg: FAIL {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())

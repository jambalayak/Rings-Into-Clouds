#!/usr/bin/env bash
# Scratch-only commit sweep for the Rings + Drums song render.
# Each candidate gets its own detached worktree. The injected proof include
# clears legacy project Tracks 2 and 3 before the master and pre-FX renders.
set -euo pipefail

ROOT="$(git rev-parse --show-toplevel)"
OUT="$ROOT/build/song-mix-proof"
WORKROOT="$(mktemp -d)"
rm -rf "$OUT"
mkdir -p "$OUT"
trap 'rm -rf "$WORKROOT"; git -C "$ROOT" worktree prune >/dev/null 2>&1 || true' EXIT

cat > "$OUT/candidates.txt" <<'EOF'
e72_before|e72b91d3b34a5271cf7bb4a1246053bd9aa127ba
before_npart_live|1b4af41a620d0033ed2bdbd03c5c3c035c1458c2
npart_live_intro|9471f3e70003dd9f1a548b7798a0b493f4f8a125
before_live_seq_loop|94aeb771b77b2fc7fc3e393320d491609aa094da
live_seq_loop|46ad3870ab5d97068d5df2c2c38bcd776d819b30
a2_checkpoint|a2afc60c40c159a8b323e3072c0e122604c08895
pre_fm6_removal|95f89ff5c66a1445206bb043c9a3b79c0582b178
fm6_removal_checkpoint|7879c2b6b3321d5f1e1bf8eb68dbbacac0bcc7c9
head_at_start|231192801384cf23cbbc472058be5e1daa5cfc1a
EOF

while IFS='|' read -r name sha; do
  [ -n "$name" ] || continue
  D="$OUT/$name"
  W="$WORKROOT/$name"
  mkdir -p "$D"
  printf '%s\n' "$sha" > "$D/commit.txt"
  git -C "$ROOT" show -s --format='%H%n%P%n%s' "$sha" >> "$D/commit.txt" 2>&1

  if ! git -C "$ROOT" worktree add --detach "$W" "$sha" > "$D/worktree.log" 2>&1; then
    printf 'worktree add failed\n' > "$D/build-error.txt"
    continue
  fi

  if ! git -C "$W" submodule update --init --recursive >> "$D/worktree.log" 2>&1; then
    python3 - "$D/worktree.log" "$D/build-error.txt" <<'PY'
from pathlib import Path
import re, sys
lines = Path(sys.argv[1]).read_text(errors="replace").splitlines()
err = next((x.strip() for x in lines if re.search(r"fatal:|error:|failed", x, re.I)), "submodule update failed")
Path(sys.argv[2]).write_text(err + "\n")
PY
    git -C "$ROOT" worktree remove --force "$W" >/dev/null 2>&1 || true
    continue
  fi

  cp "$ROOT/tests/proof_dump.inc" "$W/tests/proof_dump.inc"

  if ! python3 - "$W/tests/regress.c" > "$D/patch.log" 2>&1 <<'PY'
from pathlib import Path
import sys
p = Path(sys.argv[1])
s = p.read_text()
marker = "    transport_req = 1;\n    run_to(8u * FS);"
include = '    #include "proof_dump.inc"\n'
if include not in s:
    if s.count(marker) != 1:
        raise SystemExit("regress.c: expected one song-render insertion point")
    s = s.replace(marker, include + marker, 1)
    p.write_text(s)
PY
  then
    cp "$D/patch.log" "$D/build-error.txt"
    git -C "$ROOT" worktree remove --force "$W" >/dev/null 2>&1 || true
    continue
  fi

  diff_names="$(git -C "$W" diff --name-only)"
  diff_stats="$(git -C "$W" diff --numstat)"
  if [ "$diff_names" != "tests/regress.c" ] || [ "$diff_stats" != "$(printf '1\t0\ttests/regress.c')" ]; then
    printf 'unexpected worktree diff\n%s\n%s\n' "$diff_names" "$diff_stats" > "$D/build-error.txt"
    git -C "$ROOT" worktree remove --force "$W" >/dev/null 2>&1 || true
    continue
  fi

  # Record the sequencer tick set: the legacy loop ticks four tracks; the
  # live mapping ticks only project Tracks 1 and 4.
  if ! python3 - "$W/firmware/src/seq.c" > "$D/tick-set.txt" 2> "$D/tick-set-error.log" <<'PY'
from pathlib import Path
import re, sys
s = Path(sys.argv[1]).read_text()
if re.search(r"seq_tick\s*\(\s*&trk\s*\[\s*live_project_track\s*\(", s):
    print("2")
elif re.search(r"seq_tick\s*\(\s*&trk\s*\[\s*i\s*\]", s):
    print("4")
else:
    raise SystemExit("could not classify seq_tick part loop")
PY
  then
    cp "$D/tick-set-error.log" "$D/build-error.txt"
    git -C "$ROOT" worktree remove --force "$W" >/dev/null 2>&1 || true
    continue
  fi

  build_ok=1
  for suffix in a b; do
    if ! (
      cd "$W"
      python3 -c 'import sys; sys.path.insert(0, "tools"); import build; build.generate()'
      eval "$(sed -n -e '/^HALI=/p' -e '/^CC=/p' tests/run_tests.sh)"
      mkdir -p "$D"
      $CC -O2 -w -Ibuild/gen -Ifirmware/src -o "$D/regress_$suffix" tests/regress.c -lm
    ) > "$D/build_$suffix.log" 2>&1; then
      python3 - "$D/build_$suffix.log" "$D/build-error.txt" <<'PY'
from pathlib import Path
import re, sys
lines = Path(sys.argv[1]).read_text(errors="replace").splitlines()
err = next((x.strip() for x in lines if re.search(r"error:|fatal error:|undefined reference|Traceback|No such file", x)), "build command failed; see full log")
Path(sys.argv[2]).write_text(err + "\n")
PY
      build_ok=0
      break
    fi
  done

  if [ "$build_ok" -eq 1 ]; then
    touch "$D/build.ok"
    for suffix in a b; do
      set +e
      (
        cd "$W"
        env -u GOLDEN_UPDATE -u BUDGET_UPDATE \
          VERBOSE=1 JOBS=1 SONG_PROOF_PRE_FX=1 \
          "$D/regress_$suffix" tests/golden.txt tests/cpu_baseline.txt
      ) > "$D/run_$suffix.log" 2>&1
      rc=$?
      set -euo pipefail
      printf '%s\n' "$rc" > "$D/run_$suffix.exit"
    done
    rm -f "$D/regress_a" "$D/regress_b"
  fi

  git -C "$ROOT" worktree remove --force "$W" >/dev/null 2>&1 || true
done < "$OUT/candidates.txt"

python3 - "$OUT" "$ROOT" <<'PY'
from pathlib import Path
import re, subprocess, sys

out = Path(sys.argv[1])
root = Path(sys.argv[2])
golden = "1287ec2e20b5963c"
candidates = []
for line in (out / "candidates.txt").read_text().splitlines():
    if line.strip():
        name, sha = line.split("|", 1)
        candidates.append((name, sha))

rows = []
for name, sha in candidates:
    d = out / name
    built = (d / "build.ok").exists()
    row = {
        "name": name, "sha": sha, "built": built,
        "ticks": (d / "tick-set.txt").read_text().strip() if (d / "tick-set.txt").exists() else "?",
        "master": None, "t1": None, "t4": None,
        "deterministic": False, "run_status": "not run", "error": "",
    }
    if not built:
        p = d / "build-error.txt"
        row["error"] = p.read_text(errors="replace").strip() if p.exists() else "build failed; see logs"
        rows.append(row)
        continue

    logs = [(d / "run_a.log").read_text(errors="replace"),
            (d / "run_b.log").read_text(errors="replace")]
    master_runs, t1_runs, t4_runs = [], [], []
    run_ok = True
    for log in logs:
        m = re.findall(r"(?m)^\s*song/4track_mix\s+([0-9a-f]{16})\b", log)
        a = re.findall(r"SONG_PROOF_TRACK_1_PRE_FX=([0-9a-f]{16})", log)
        b = re.findall(r"SONG_PROOF_TRACK_4_PRE_FX=([0-9a-f]{16})", log)
        if len(m) != 1 or len(a) != 1 or len(b) != 1:
            run_ok = False
        master_runs.extend(m)
        t1_runs.extend(a)
        t4_runs.extend(b)
        summaries = re.findall(
            r"regress:\s+\d+ golden renders \(\d+ changed, \d+ gone\),\s+(\d+) health failures,\s+(\d+) voice / routing checks failed,\s+(\d+) CPU entries over budget \d+ notes,\s+(\d+) crashes",
            log,
        )
        if not summaries or any(any(int(x) != 0 for x in summary) for summary in summaries):
            run_ok = False
        if "NOT DETERMINISTIC" in log or "SONG_PROOF_PRE_FX child failed" in log:
            run_ok = False

    enough = len(master_runs) == 2 and len(t1_runs) == 2 and len(t4_runs) == 2
    deterministic = enough and len(set(master_runs)) == len(set(t1_runs)) == len(set(t4_runs)) == 1
    row["deterministic"] = deterministic
    row["master"] = master_runs[0] if master_runs and len(set(master_runs)) == 1 else ("DIFF:" + ",".join(master_runs) if master_runs else None)
    row["t1"] = t1_runs[0] if t1_runs and len(set(t1_runs)) == 1 else ("DIFF:" + ",".join(t1_runs) if t1_runs else None)
    row["t4"] = t4_runs[0] if t4_runs and len(set(t4_runs)) == 1 else ("DIFF:" + ",".join(t4_runs) if t4_runs else None)
    exits = []
    for suffix in ("a", "b"):
        p = d / f"run_{suffix}.exit"
        exits.append(p.read_text().strip() if p.exists() else "?")
    if not run_ok:
        row["run_status"] = "other regression/proof failure"
    elif any(x != "0" for x in exits):
        row["run_status"] = "song golden mismatch only" if row["master"] != golden else "nonzero exit; inspect log"
    else:
        row["run_status"] = "pass"
    if not deterministic:
        row["error"] = "missing or differing repeated master/pre-FX hashes; inspect run logs"
    rows.append(row)

def esc(x):
    return str(x if x is not None else "—").replace("|", r"\|").replace("\n", " ")

table = [
    "# Rings + Drums song render commit sweep",
    "",
    f"Original golden reference: {golden}. Tracks 2 and 3 step events are cleared before both master and pre-FX renders in every candidate.",
    "",
    "| Commit | Built? | Tick set | Golden match? | Master mix | Track 1 pre-FX | Track 4 pre-FX | Deterministic? | Run / build note |",
    "|---|---:|---:|---:|---|---|---|---:|---|",
]
for r in rows:
    match = "yes" if r["master"] == golden else ("no" if r["master"] else "—")
    ticks = r["ticks"] + " parts" if r["ticks"] in ("2", "4") else "unknown"
    note = r["error"] or r["run_status"]
    table.append("| " + " | ".join([
        r["sha"], "yes" if r["built"] else "no", ticks, match,
        esc(r["master"]), esc(r["t1"]), esc(r["t4"]),
        "yes" if r["deterministic"] else ("no" if r["built"] else "—"),
        esc(note),
    ]) + " |")
(out / "table.md").write_text("\n".join(table) + "\n")

built_rows = [r for r in rows if r["built"] and r["master"] and not str(r["master"]).startswith("DIFF:")]
first_change = None
previous = None
for r in built_rows:
    if previous and r["master"] != previous["master"]:
        first_change = (previous, r)
        break
    previous = r

group_hashes = {}
group_changes = []
for r in built_rows:
    group_hashes.setdefault(r["ticks"], []).append(r)
for ticks, group in group_hashes.items():
    base = group[0]["master"]
    for r in group[1:]:
        if r["master"] != base:
            group_changes.append(f"{r['sha']} ({r['name']}) changed the {ticks}-part master from {base} to {r['master']}")

prefx_diffs = []
for key, label in (("t1", "Track 1"), ("t4", "Track 4")):
    vals = [(r["name"], r["sha"], r[key]) for r in rows if r["built"] and r[key] and not str(r[key]).startswith("DIFF:")]
    unique = sorted({v for _, _, v in vals})
    if len(unique) > 1:
        base = vals[0]
        other = next(v for v in vals[1:] if v[2] != base[2])
        prefx_diffs.append(f"{label}: {base[1]} = {base[2]}; {other[1]} = {other[2]}")

all_built_deterministic = all(r["deterministic"] for r in rows if r["built"])
all_prefx_same = not prefx_diffs and all(
    r["built"] and r["t1"] and r["t4"]
    for r in rows if r["built"]
)
first_is_live_seq = first_change is not None and first_change[1]["name"] == "live_seq_loop"
pre_fm6_idx = [x[0] for x in candidates].index("pre_fm6_removal")
first_idx = [x[0] for x in candidates].index(first_change[1]["name"]) if first_change else -1
before_fm6 = first_is_live_seq and first_idx < pre_fm6_idx
tick_transition = first_change is not None and first_change[0]["ticks"] != first_change[1]["ticks"]
same_set_stable = not group_changes

first_text = ["# First master-mix transition", ""]
if first_change:
    before, after = first_change
    msg = subprocess.check_output(["git", "show", "-s", "--format=%s", after["sha"]], cwd=root, text=True).strip()
    files = subprocess.check_output(["git", "diff-tree", "--no-commit-id", "--name-only", "-r", after["sha"]], cwd=root, text=True).splitlines()
    first_text += [
        f"First adjacent-candidate master change: {before['sha']} ({before['name']}, {before['ticks']} parts, {before['master']}) -> {after['sha']} ({after['name']}, {after['ticks']} parts, {after['master']})",
        f"Commit message: {msg}",
        "Files changed: " + (", ".join(files) if files else "(none reported)"),
        f"Tick-set transition: {'yes' if tick_transition else 'no'}",
        "",
    ]
else:
    first_text += ["No adjacent buildable candidates changed the master hash.", ""]

first_text += ["## Same-tick-set master comparison", ""]
if same_set_stable:
    first_text.append("Master hashes are identical within each tick-set cohort; hashes across the 4-part and 2-part cohorts are not compared.")
else:
    first_text += ["STOP: same-tick-set master changes:", *["- " + x for x in group_changes]]
first_text += ["", "## Retained pre-FX comparison", ""]
if prefx_diffs:
    first_text += ["STOP: retained pre-FX hashes differ:", *["- " + x for x in prefx_diffs]]
elif all_prefx_same:
    first_text.append("Track 1 and Track 4 pre-FX hashes are identical across every buildable candidate.")
else:
    first_text.append("INCOMPLETE: a buildable candidate is missing a retained pre-FX hash.")
first_text += ["", f"Repeated-run determinism: {'yes' if all_built_deterministic else 'no'}", ""]

if before_fm6 and tick_transition and same_set_stable and all_prefx_same and all_built_deterministic:
    decision = "PASS: the first master transition is exactly the live-sequencer tick-set change, before FM6 removal; retained pre-FX hashes are stable and each tick-set cohort is internally stable. Step 5 is eligible."
else:
    decision = "STOP: the revised proof does not satisfy the decision rule. Do not update any golden or budget baseline."
first_text += ["## Decision", "", decision, ""]
(out / "first-change.txt").write_text("\n".join(first_text))

print((out / "table.md").read_text())
print((out / "first-change.txt").read_text())
if not (before_fm6 and tick_transition and same_set_stable and all_prefx_same and all_built_deterministic):
    raise SystemExit(1)
PY

echo "Commit sweep complete. No golden files, budget baselines, firmware, or protected branches were changed."

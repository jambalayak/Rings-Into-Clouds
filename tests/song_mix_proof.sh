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
head_at_start|f5b39e7495b9256f982113b7f222b21706fbfbd6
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
            r"regress:\s+\d+ golden renders \(\d+ changed, \d+ gone\),\s+(\d+) health failures,\s+(\d+) voice / routing checks failed,\s+(\d+) CPU entries over budget \(\d+ notes\),\s+(\d+) crashes",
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
same_set_stable = not group_changes
head_built = any(r["name"] == "head_at_start" and r["built"] and r["master"] for r in rows)

# Runs #36/#37 used the original four-track fixture. They independently establish
# the first original-golden transition at 46ad3870; this revised sweep removes both
# retired Tracks 2 and 3's events before every candidate render.
legacy_commit = "46ad3870ab5d97068d5df2c2c38bcd776d819b30"
legacy_before = "94aeb771b77b2fc7fc3e393320d491609aa094da"
legacy_old_master = "1287ec2e20b5963c"
legacy_new_master = "95f71e839ad0e738"
legacy_t1 = "47e953eaf7bcdc35"
legacy_t4 = "8e55f96fcd7a305d"
legacy_t3_before = "9be9acf443cd1491"
legacy_t3_after = "065976888ac29d25"
legacy_msg = subprocess.check_output(["git", "show", "-s", "--format=%s", legacy_commit], cwd=root, text=True).strip()
legacy_files = subprocess.check_output(["git", "diff-tree", "--no-commit-id", "--name-only", "-r", legacy_commit], cwd=root, text=True).splitlines()
fm6_remove = "152f12c8"
legacy_time = int(subprocess.check_output(["git", "show", "-s", "--format=%ct", legacy_commit], cwd=root, text=True).strip())
fm6_time = int(subprocess.check_output(["git", "show", "-s", "--format=%ct", fm6_remove], cwd=root, text=True).strip())
legacy_before_fm6 = legacy_time < fm6_time
legacy_seq_only = legacy_files == ["firmware/src/seq.c"]

first_text = [
    "# Song mix hash proof",
    "",
    "## Original full-fixture result (runs #36 and #37)",
    "",
    f"First original-golden transition: {legacy_before} ({legacy_old_master}) -> {legacy_commit} ({legacy_new_master}).",
    f"Commit message: {legacy_msg}",
    "Files changed: " + ", ".join(legacy_files),
    f"Track 1 pre-FX remained {legacy_t1}; Track 4 pre-FX remained {legacy_t4}.",
    f"Track 3 pre-FX changed from {legacy_t3_before} to {legacy_t3_after}; Track 3 is now explicitly retired under NPART_LIVE=2.",
    f"Sequencer commit predates FM6 retirement ({fm6_remove}): {'yes' if legacy_before_fm6 else 'no'}",
    "",
    "## Revised like-for-like sweep",
    "",
    "Tracks 2 and 3 step events were cleared before both master and pre-FX renders for every candidate. Four-part candidates still tick four parts; live candidates tick only Tracks 1 and 4.",
    f"Master hashes stable within each tick-set cohort: {'yes' if same_set_stable else 'no'}",
]
if same_set_stable:
    for ticks, group in sorted(group_hashes.items()):
        if group:
            first_text.append(f"- {ticks}-part cohort: {group[0]['master']} ({len(group)} buildable candidates)")
else:
    first_text += ["STOP: same-tick-set master changes:", *["- " + x for x in group_changes]]
first_text += ["", "## Retained pre-FX comparison", ""]
if prefx_diffs:
    first_text += ["STOP: retained pre-FX hashes differ:", *["- " + x for x in prefx_diffs]]
elif all_prefx_same:
    vals = next(r for r in rows if r["built"])
    first_text += [
        "Track 1 and Track 4 pre-FX hashes are identical across every buildable candidate.",
        f"- Track 1: {vals['t1']}",
        f"- Track 4: {vals['t4']}",
    ]
else:
    first_text.append("INCOMPLETE: a buildable candidate is missing a retained pre-FX hash.")
first_text += ["", f"Repeated-run determinism: {'yes' if all_built_deterministic else 'no'}",
               f"Buildable HEAD source candidate present: {'yes' if head_built else 'no'}", ""]

if legacy_before_fm6 and legacy_seq_only and same_set_stable and all_prefx_same and all_built_deterministic and head_built:
    decision = "PASS: the original first hash change was sequencing-only at 46ad3870, before FM6 retirement. Once retired Tracks 2 and 3 events are removed from every candidate, the master is stable within both tick-set cohorts and retained Tracks 1 and 4 are bit-identical. Step 5 is eligible."
else:
    decision = "STOP: the combined original and revised proof does not satisfy the decision rule. Do not update any golden or budget baseline."
first_text += ["## Decision", "", decision, ""]
(out / "first-change.txt").write_text("\\n".join(first_text))

print((out / "table.md").read_text())
print((out / "first-change.txt").read_text())
if not (legacy_before_fm6 and legacy_seq_only and same_set_stable and all_prefx_same and all_built_deterministic and head_built):
    raise SystemExit(1)
PY

echo "Commit sweep complete. No golden files, budget baselines, firmware, or protected branches were changed."

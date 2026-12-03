#!/usr/bin/env bash
# Scratch-only commit sweep for song/4track_mix and retained pre-FX audio.
# Every revision gets its own detached worktree. Only tests/regress.c receives
# one Python-inserted include line; no old revision is repaired.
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

fatal=0
while IFS='|' read -r name sha; do
  [ -n "$name" ] || continue
  D="$OUT/$name"
  W="$WORKROOT/$name"
  mkdir -p "$D"
  printf '%s\n' "$sha" > "$D/commit.txt"
  git -C "$ROOT" show -s --format='%H%n%P%n%s' "$sha" >> "$D/commit.txt" 2>&1

  if ! git -C "$ROOT" worktree add --detach "$W" "$sha" > "$D/worktree.log" 2>&1; then
    printf 'worktree add failed\n' > "$D/build-error.txt"
    fatal=1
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
    fatal=1
    git -C "$ROOT" worktree remove --force "$W" >/dev/null 2>&1 || true
    continue
  fi

  # Verify the sole tracked change in each candidate is the one include line.
  diff_names="$(git -C "$W" diff --name-only)"
  diff_stats="$(git -C "$W" diff --numstat)"
  if [ "$diff_names" != "tests/regress.c" ] || [ "$diff_stats" != "$(printf '1\t0\ttests/regress.c')" ]; then
    printf 'unexpected worktree diff\n%s\n%s\n' "$diff_names" "$diff_stats" > "$D/build-error.txt"
    fatal=1
    git -C "$ROOT" worktree remove --force "$W" >/dev/null 2>&1 || true
    continue
  fi

  # Determine whether this revision's seq_tick loop visits all four parts.
  if ! python3 - "$W/firmware/src/seq.c" > "$D/track2-policy.txt" 2> "$D/track2-policy-error.log" <<'PY'
from pathlib import Path
import re, sys
s = Path(sys.argv[1]).read_text()
if re.search(r"seq_tick\s*\(\s*&trk\s*\[\s*live_project_track\s*\(\s*i\s*\)\s*\]", s):
    print("0")
elif re.search(r"seq_tick\s*\(\s*&trk\s*\[\s*i\s*\]", s):
    print("1")
else:
    raise SystemExit("could not classify seq_tick part loop")
PY
  then
    cp "$D/track2-policy-error.log" "$D/build-error.txt"
    fatal=1
    git -C "$ROOT" worktree remove --force "$W" >/dev/null 2>&1 || true
    continue
  fi
  remove_track2="$(cat "$D/track2-policy.txt")"

  build_ok=1
  for suffix in a b; do
    if ! (
      cd "$W"
      python3 -c 'import sys; sys.path.insert(0, "tools"); import build; build.generate()'
      eval "$(sed -n -e '/^HALI=/p' -e '/^CC=/p' tests/run_tests.sh)"
      OUT="$D"
      mkdir -p "$OUT"
      $CC -O2 -w -Ibuild/gen -Ifirmware/src -o "$OUT/regress_$suffix" tests/regress.c -lm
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
          SONG_PROOF_REMOVE_TRACK2="$remove_track2" \
          "$D/regress_$suffix" tests/golden.txt tests/cpu_baseline.txt
      ) > "$D/run_$suffix.log" 2>&1
      rc=$?
      set -u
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
baseline = "1287ec2e20b5963c"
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
        "remove": (d / "track2-policy.txt").read_text().strip() if (d / "track2-policy.txt").exists() else "?",
        "master": None, "t1": None, "t3": None, "t4": None,
        "deterministic": False, "run_status": "not run", "error": "",
    }
    if not built:
        p = d / "build-error.txt"
        row["error"] = p.read_text(errors="replace").strip() if p.exists() else "build failed; see logs"
        rows.append(row)
        continue

    logs = [(d / "run_a.log").read_text(errors="replace"),
            (d / "run_b.log").read_text(errors="replace")]
    masters, tracks = [], {1: [], 3: [], 4: []}
    run_ok = True
    for log in logs:
        masters.extend(re.findall(r"(?m)^\s*song/4track_mix\s+([0-9a-f]{16})\b", log))
        for t in tracks:
            tracks[t].extend(re.findall(rf"SONG_PROOF_TRACK_{t}_PRE_FX=([0-9a-f]{{16}})", log))
        summaries = re.findall(
            r"regress:\s+\d+ golden renders \(\d+ changed, \d+ gone\),\s+(\d+) health failures,\s+(\d+) voice / routing checks failed,\s+(\d+) CPU entries over budget \(\d+ notes\),\s+(\d+) crashes",
            log,
        )
        if not summaries or any(any(int(x) != 0 for x in summary) for summary in summaries):
            run_ok = False
        if "NOT DETERMINISTIC" in log or "SONG_PROOF_PRE_FX child failed" in log:
            run_ok = False

    enough = len(masters) >= 2 and all(len(tracks[t]) >= 2 for t in tracks)
    deterministic = enough and all(len(set(v)) == 1 for v in [masters, tracks[1], tracks[3], tracks[4]])
    row["deterministic"] = deterministic
    row["master"] = masters[0] if masters and len(set(masters)) == 1 else ("DIFF:" + ",".join(masters) if masters else None)
    row["t1"] = tracks[1][0] if tracks[1] and len(set(tracks[1])) == 1 else ("DIFF:" + ",".join(tracks[1]) if tracks[1] else None)
    row["t3"] = tracks[3][0] if tracks[3] and len(set(tracks[3])) == 1 else ("DIFF:" + ",".join(tracks[3]) if tracks[3] else None)
    row["t4"] = tracks[4][0] if tracks[4] and len(set(tracks[4])) == 1 else ("DIFF:" + ",".join(tracks[4]) if tracks[4] else None)
    exits = []
    for suffix in ("a", "b"):
        p = d / f"run_{suffix}.exit"
        exits.append(p.read_text().strip() if p.exists() else "?")
    if not run_ok:
        row["run_status"] = "other regression/proof failure"
    elif any(x != "0" for x in exits):
        row["run_status"] = "golden mismatch only" if row["master"] != baseline else "nonzero exit; inspect log"
    else:
        row["run_status"] = "pass"
    if not deterministic:
        row["error"] = "missing or differing repeated master/pre-FX hashes; inspect run logs"
    rows.append(row)

def esc(x):
    return str(x if x is not None else "—").replace("|", r"\|").replace("\n", " ")

table = [
    "# Song render commit sweep",
    "",
    f"Original golden reference: {baseline}. Each build uses that revision's tests/run_tests.sh CC/HALI settings and tests/regress.c host render setup.",
    "",
    "| Commit | Built? | T2 step events removed for pre-FX? | Golden match? | Master mix | Track 1 pre-FX | Track 3 pre-FX | Track 4 pre-FX | Deterministic? | Run / build note |",
    "|---|---:|---:|---:|---|---|---|---|---:|---|",
]
for r in rows:
    golden = "yes" if r["master"] == baseline else ("no" if r["master"] else "—")
    removed = "yes" if r["remove"] == "1" else ("no" if r["remove"] == "0" else "unknown")
    commit = r["sha"]
    note = r["error"] or r["run_status"]
    table.append("| " + " | ".join([
        commit, "yes" if r["built"] else "no", removed, golden,
        esc(r["master"]), esc(r["t1"]), esc(r["t3"]), esc(r["t4"]),
        "yes" if r["deterministic"] else ("no" if r["built"] else "—"),
        esc(note),
    ]) + " |")
(out / "table.md").write_text("\n".join(table) + "\n")

built_rows = [r for r in rows if r["built"] and r["master"] and not str(r["master"]).startswith("DIFF:")]
first_change = next((r for r in built_rows if r["master"] != baseline), None)
first_text = ["# First master-mix hash change", ""]
if first_change:
    idx = [x[0] for x in candidates].index(first_change["name"])
    prev = next((r for r in reversed(rows[:idx]) if r["built"] and r["master"]), None)
    msg = subprocess.check_output(["git", "show", "-s", "--format=%s", first_change["sha"]], cwd=root, text=True).strip()
    files = subprocess.check_output(["git", "diff-tree", "--no-commit-id", "--name-only", "-r", first_change["sha"]], cwd=root, text=True).splitlines()
    first_text += [
        f"First sampled commit differing from {baseline}: {first_change['sha']} ({first_change['name']})",
        f"Master hash: {first_change['master']}",
        f"Previous buildable candidate: {prev['sha']} ({prev['name']}) with {prev['master']}" if prev else "No previous buildable candidate.",
        f"Commit message: {msg}",
        "Files changed: " + (", ".join(files) if files else "(none reported)"),
        "",
    ]
else:
    first_text.append("No buildable candidate changed the master hash from the original reference.")
    first_text.append("")

prefx_diffs = []
for key, label in (("t1", "Track 1"), ("t3", "Track 3"), ("t4", "Track 4")):
    vals = [(r["name"], r["sha"], r[key]) for r in rows if r["built"] and r[key] and not str(r[key]).startswith("DIFF:")]
    unique = sorted({v for _, _, v in vals})
    if len(unique) > 1:
        base = vals[0]
        other = next(v for v in vals[1:] if v[2] != base[2])
        prefx_diffs.append(f"{label}: {base[1]} = {base[2]}; {other[1]} = {other[2]}")

all_deterministic = all(r["deterministic"] for r in rows if r["built"])
required = ("e72_before", "before_npart_live", "npart_live_intro", "before_live_seq_loop", "live_seq_loop", "a2_checkpoint", "pre_fm6_removal", "head_at_start")
all_prefx_same = not prefx_diffs and all(
    r["built"] and r["t1"] and r["t3"] and r["t4"]
    for r in rows if r["name"] in required
)
first_idx = [x[0] for x in candidates].index(first_change["name"]) if first_change else -1
pre_fm6_idx = [x[0] for x in candidates].index("pre_fm6_removal")
sequencer_first = first_change is not None and first_change["name"] == "live_seq_loop" and first_idx < pre_fm6_idx

first_text += ["## Retained pre-FX comparison", ""]
if prefx_diffs:
    first_text += ["STOP: retained track hashes differ:", *["- " + x for x in prefx_diffs], ""]
elif all_prefx_same:
    first_text += ["All required buildable candidate hashes for Tracks 1, 3 and 4 are identical.", ""]
else:
    first_text += ["INCOMPLETE: one or more required candidates did not build or did not produce all hashes.", ""]

if sequencer_first and all_prefx_same and all_deterministic:
    decision = "PASS: first master change is the live-sequencer commit, before FM6 removal; retained pre-FX hashes are identical. Step 5 is eligible."
else:
    decision = "STOP: proof does not satisfy the requested decision rule. Do not update any golden or budget baseline."
first_text += ["## Decision", "", decision, ""]
(out / "first-change.txt").write_text("\n".join(first_text))

print((out / "table.md").read_text())
print((out / "first-change.txt").read_text())
if not all_deterministic or prefx_diffs or not sequencer_first or not all_prefx_same:
    raise SystemExit(1)
PY

echo "Commit sweep complete. No golden files, budget baselines, firmware, or protected branches were changed."

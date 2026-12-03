#!/usr/bin/env bash
# Compare the 4-track MASTER MIX on this branch with ef688289 after a
# test-only mutes of retired legacy Tracks 2 and 3. No firmware or package is built.
set -euo pipefail

ROOT="$(git rev-parse --show-toplevel)"
BASE_SHA="${1:-ef68828915be1d67edf1e9c683fcea08916b4593}"
OUT="$ROOT/build/song-mix-proof"
TMP="$(mktemp -d)"
DEV="$TMP/development"
mkdir -p "$OUT"
cleanup() {
  git -C "$ROOT" worktree remove --force "$DEV" >/dev/null 2>&1 || true
  rm -rf "$TMP"
}
trap cleanup EXIT

patch_dev_regress() {
  python3 - "$1" <<'PY'
from pathlib import Path
import sys
p = Path(sys.argv[1])
s = p.read_text()
marker = """    if (jobs_at_once < 1u || jobs_at_once > 64u)
        jobs_at_once = 8;"""
proof = """    if (getenv("SONG_PROOF_ONLY")) {
        job_t proof;
        memset(&proof, 0, sizeof proof);
        proof.kind = J_SONG;
        snprintf(proof.name, sizeof proof.name, "song/4track_mix");
        run_jobs(&proof, 1, 1);
        if (proof.crashed) {
            fprintf(stderr, "SONG_PROOF_MASTER_MIX: render child crashed\\n");
            return 2;
        }
        printf("SONG_PROOF_MASTER_MIX=%016llx\\n", (unsigned long long)proof.r.hash);
        return 0;
    }"""
if "SONG_PROOF_ONLY" not in s:
    if marker not in s:
        raise SystemExit("development regress.c: proof-only insertion point missing")
    s = s.replace(marker, marker + "\n" + proof, 1)
needle2 = "    host_preset(t2, TRK_DEF[1][0], TRK_DEF[1][1]);"
mute2 = "    t2->p[P_LEVEL] = 0; /* proof-only runtime mute: retired legacy Track 2 */"
if mute2 not in s:
    if needle2 not in s:
        raise SystemExit("development regress.c: legacy Track 2 preset line missing")
    s = s.replace(needle2, needle2 + "\n" + mute2, 1)
needle3 = "    host_preset(t3, 3, 0);"
mute3 = "    t3->p[P_LEVEL] = 0; /* proof-only runtime mute: retired legacy Track 3 */"
if mute3 not in s:
    if needle3 not in s:
        raise SystemExit("development regress.c: legacy Track 3 preset line missing")
    s = s.replace(needle3, needle3 + "\n" + mute3, 1)
p.write_text(s)
PY
}

git -C "$ROOT" worktree add --detach "$DEV" "$BASE_SHA"
git -C "$DEV" submodule update --init --recursive

# Match tests/run_tests.sh's host HAL include paths and regression compiler flags.
# fm1_cc.h is committed in the firmware/bsp submodule at chip/fm1_cc.h;
# it is not generated into build/gen or copied between revisions.
HOST_HAL_INC="-Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 -Ifirmware/src"

# Generate each checkout's own host headers and compile the same tests/regress.c
# renderer used by tests/run_tests.sh (no target firmware or package build).
(
  cd "$ROOT"
  python3 -c 'import sys; sys.path.insert(0, "tools"); import build; build.generate()'
  mkdir -p build/host
  cc -O1 -Wall -Wno-unused-function $HOST_HAL_INC -O2 -w -Ibuild/gen -Ifirmware/src \
    -o build/host/song_mix_proof tests/regress.c -lm
)
(
  cd "$DEV"
  python3 -c 'import sys; sys.path.insert(0, "tools"); import build; build.generate()'
  patch_dev_regress "$DEV/tests/regress.c"
  mkdir -p build/host
  cc -O1 -Wall -Wno-unused-function $HOST_HAL_INC -O2 -w -Ibuild/gen -Ifirmware/src \
    -o build/host/song_mix_proof tests/regress.c -lm
)

SONG_PROOF_ONLY=1 "$DEV/build/host/song_mix_proof" > "$OUT/development-track2-muted.log"
SONG_PROOF_ONLY=1 "$ROOT/build/host/song_mix_proof" > "$OUT/branch.log"
DEV_HASH="$(sed -n 's/^SONG_PROOF_MASTER_MIX=//p' "$OUT/development-track2-muted.log" | tail -n 1)"
BRANCH_HASH="$(sed -n 's/^SONG_PROOF_MASTER_MIX=//p' "$OUT/branch.log" | tail -n 1)"
if [[ ! "$DEV_HASH" =~ ^[0-9a-f]{16}$ || ! "$BRANCH_HASH" =~ ^[0-9a-f]{16}$ ]]; then
  echo "MASTER MIX proof did not produce two valid 64-bit hashes" >&2
  cat "$OUT/development-track2-muted.log" "$OUT/branch.log" >&2
  exit 1
fi
{
  printf 'development ef688289 (legacy Tracks 2 and 3 test-muted via LVL=0): %s\n' "$DEV_HASH"
  printf 'scratch branch %s: %s\n' "$(git -C "$ROOT" rev-parse --short HEAD)" "$BRANCH_HASH"
} | tee "$OUT/hashes.txt"
if [[ "$DEV_HASH" != "$BRANCH_HASH" ]]; then
  echo "MASTER MIX proof FAILED: development and scratch-branch hashes differ" >&2
  exit 1
fi
echo "MASTER MIX proof PASSED: both hashes are identical"

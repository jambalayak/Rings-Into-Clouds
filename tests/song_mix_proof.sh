#!/usr/bin/env bash
# Compare retained Track 1 and Track 4 independently against ef688289.
# Other parts are muted only inside this host proof. No firmware/package build.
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

patch_proof_regress() {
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
needle = "    host_drums(td);"
proof_track = """    if (getenv("SONG_PROOF_TRACK")) {
        char *end = 0;
        long only = strtol(getenv("SONG_PROOF_TRACK"), &end, 10);
        uint32_t p;
        if (!end || *end || (only != 1 && only != 4)) {
            fprintf(stderr, "SONG_PROOF_TRACK must be 1 or 4\\n");
            exit(2);
        }
        for (p = 0; p < NPART; p++)
            if (p != (uint32_t)(only - 1))
                trk[p].p[P_LEVEL] = 0; /* proof-only: isolate retained part */
    }"""
if proof_track not in s:
    if needle not in s:
        raise SystemExit("regress.c: song drum setup insertion point missing")
    s = s.replace(needle, needle + "\\n" + proof_track, 1)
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
  patch_proof_regress "$ROOT/tests/regress.c"
  mkdir -p build/host
  cc -O1 -Wall -Wno-unused-function $HOST_HAL_INC -O2 -w -Ibuild/gen -Ifirmware/src \
    -o build/host/song_mix_proof tests/regress.c -lm
)
(
  cd "$DEV"
  python3 -c 'import sys; sys.path.insert(0, "tools"); import build; build.generate()'
  patch_proof_regress "$DEV/tests/regress.c"
  mkdir -p build/host
  cc -O1 -Wall -Wno-unused-function $HOST_HAL_INC -O2 -w -Ibuild/gen -Ifirmware/src \
    -o build/host/song_mix_proof tests/regress.c -lm
)

for TRACK in 1 4; do
  SONG_PROOF_ONLY=1 SONG_PROOF_TRACK="$TRACK" "$DEV/build/host/song_mix_proof" > "$OUT/development-track\${TRACK}.log"
  SONG_PROOF_ONLY=1 SONG_PROOF_TRACK="$TRACK" "$ROOT/build/host/song_mix_proof" > "$OUT/branch-track\${TRACK}.log"
  DEV_HASH="$(sed -n 's/^SONG_PROOF_MASTER_MIX=//p' "$OUT/development-track\${TRACK}.log" | tail -n 1)"
  BRANCH_HASH="$(sed -n 's/^SONG_PROOF_MASTER_MIX=//p' "$OUT/branch-track\${TRACK}.log" | tail -n 1)"
  if [[ ! "$DEV_HASH" =~ ^[0-9a-f]{16}$ || ! "$BRANCH_HASH" =~ ^[0-9a-f]{16}$ ]]; then
    echo "Track $TRACK proof did not produce two valid 64-bit hashes" >&2
    cat "$OUT/development-track\${TRACK}.log" "$OUT/branch-track\${TRACK}.log" >&2
    exit 1
  fi
  {
    printf 'Track %s development ef688289: %s\n' "$TRACK" "$DEV_HASH"
    printf 'Track %s scratch branch %s: %s\n' "$TRACK" "$(git -C "$ROOT" rev-parse --short HEAD)" "$BRANCH_HASH"
  } | tee -a "$OUT/hashes.txt"
  if [[ "$DEV_HASH" != "$BRANCH_HASH" ]]; then
    echo "Track $TRACK proof FAILED: development and scratch-branch hashes differ" >&2
    exit 1
  fi
done
echo "Retained Track 1 and Track 4 proofs PASSED: both pairs of hashes are identical"

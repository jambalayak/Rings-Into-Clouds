#!/usr/bin/env bash
# Host-only proof of retained parts and the master mix with retired Track 2 silent.
# All proof-only source changes are made in temporary CI worktrees, never committed.
set -euo pipefail

ROOT="$(git rev-parse --show-toplevel)"
OUT="$ROOT/build/song-mix-proof"
TMP="$(mktemp -d)"
mkdir -p "$OUT"
cleanup() {
  for name in development base fm6_removed track2_retired; do
    git -C "$ROOT" worktree remove --force "$TMP/$name" >/dev/null 2>&1 || true
  done
  rm -rf "$TMP"
}
trap cleanup EXIT

patch_proof_regress() {
  python3 - "$1" <<'PY'
from pathlib import Path
import sys
p = Path(sys.argv[1])
s = p.read_text()
main_marker = """    if (jobs_at_once < 1u || jobs_at_once > 64u)
        jobs_at_once = 8;"""
main_proof = """    if (getenv("SONG_PROOF_ONLY")) {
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
if "SONG_PROOF_MASTER_MIX" not in s:
    if main_marker not in s:
        raise SystemExit("regress.c: proof-only insertion point missing")
    s = s.replace(main_marker, main_marker + "\\n" + main_proof, 1)

# Suppress step events, rather than zeroing P_LEVEL. Muted tracks still allocate voices
# and can steal from retained parts. Track 2 is omitted in every proof render.
song_marker = """    transport_req = 1;
    run_to(8u * FS);"""
isolate = """    if (getenv("SONG_PROOF_ONLY") || getenv("SONG_PROOF_TRACK")) {
        char *end = 0;
        long only = getenv("SONG_PROOF_TRACK") ? strtol(getenv("SONG_PROOF_TRACK"), &end, 10) : 0;
        if ((end && *end) || (only != 0 && only != 1 && only != 3 && only != 4)) {
            fprintf(stderr, "SONG_PROOF_TRACK must be 1, 3 or 4\\n");
            exit(2);
        }
        memset(t2->step, 0, sizeof t2->step); /* retired Track 2: no events, no voice allocation */
        if (only != 0 && only != 1) memset(t1->step, 0, sizeof t1->step);
        if (only != 0 && only != 3) memset(t3->step, 0, sizeof t3->step);
        if (only != 0 && only != 4) memset(td->step, 0, sizeof td->step);
    }"""
if "retired Track 2: no events" not in s:
    if song_marker not in s:
        raise SystemExit("regress.c: song proof isolation insertion point missing")
    s = s.replace(song_marker, isolate + "\\n" + song_marker, 1)
p.write_text(s)
PY
}

build_checkout() {
  local name="$1" dir="$2"
  (
    cd "$dir"
    python3 -c 'import sys; sys.path.insert(0, "tools"); import build; build.generate()'
    patch_proof_regress "$dir/tests/regress.c"
    mkdir -p build/host
    cc -O1 -Wall -Wno-unused-function -Ifirmware/hal -Ifirmware/bsp/chip \
      -Ifirmware/bsp/boards/fm1 -Ifirmware/src -O2 -w -DFELUCCA_FM4=0 \
      -Ibuild/gen -o build/host/song_mix_proof tests/regress.c -lm
  )
}

add_checkout() {
  local name="$1" sha="$2" dir="$TMP/$1"
  git -C "$ROOT" worktree add --detach "$dir" "$sha"
  git -C "$dir" submodule update --init --recursive
  build_checkout "$name" "$dir"
}

add_checkout base 7879c2b6b3321d5f1e1bf8eb68dbbacac0bcc7c9
add_checkout fm6_removed 14d3b07597e3e205502e03b77d287f26bbd99d55
add_checkout track2_retired 1c64b6bf6eb8989a2d3e8d7212f4e293508be649
add_checkout development ef68828915be1d67edf1e9c683fcea08916b4593
build_checkout current "$ROOT"

: > "$OUT/hashes.txt"
for name in base fm6_removed track2_retired current development; do
  case "$name" in
    base) dir="$TMP/base"; label="7879c2b" ;;
    fm6_removed) dir="$TMP/fm6_removed"; label="14d3b07" ;;
    track2_retired) dir="$TMP/track2_retired"; label="1c64b6b" ;;
    current) dir="$ROOT"; label="$(git -C "$ROOT" rev-parse --short HEAD)" ;;
    development) dir="$TMP/development"; label="ef688289" ;;
  esac
  (
    cd "$dir"
    SONG_PROOF_ONLY=1 build/host/song_mix_proof > "$OUT/$name-master.log"
    printf '%s master mix: %s\n' "$label" "$(sed -n 's/^SONG_PROOF_MASTER_MIX=//p' "$OUT/$name-master.log" | tail -n 1)" | tee -a "$OUT/hashes.txt"
    for track in 1 3 4; do
      SONG_PROOF_ONLY=1 SONG_PROOF_TRACK="$track" build/host/song_mix_proof > "$OUT/$name-track${track}.log"
      hash="$(sed -n 's/^SONG_PROOF_MASTER_MIX=//p' "$OUT/$name-track${track}.log" | tail -n 1)"
      [[ "$hash" =~ ^[0-9a-f]{16}$ ]] || { echo "$label Track $track: invalid hash" >&2; cat "$OUT/$name-track${track}.log" >&2; exit 1; }
      printf '%s Track %s isolated: %s\n' "$label" "$track" "$hash" | tee -a "$OUT/hashes.txt"
    done
  )
done

echo "Proof renders complete. No golden or budget baselines were changed."

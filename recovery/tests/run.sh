#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
BASE=${FM1_BASE:?Set FM1_BASE to the pinned fm1-base checkout}
EUR=${EURORACK:-../third_party/eurorack}
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
cflags=(-std=c11 -O2 -Wall -Wextra -Werror -DPLAT_HOST -I"$BASE/include" -Ifoundation)
cxxflags=(-std=c++11 -O2 -DTEST -DPLAT_HOST -ffp-contract=off -I"$BASE/include" -I"$EUR")
cc "${cflags[@]}" tests/foundation_test.c -lm -o "$out/foundation"
"$out/foundation"
sources=(rings_backend.cc "$EUR/rings/dsp/part.cc" "$EUR/rings/dsp/string.cc" "$EUR/rings/dsp/resonator.cc" "$EUR/rings/dsp/fm_voice.cc" "$EUR/rings/resources.cc" "$EUR/stmlib/dsp/atan.cc" "$EUR/stmlib/dsp/units.cc" "$EUR/stmlib/utils/random.cc")
sources[0]="rings/${sources[0]}"
c++ "${cxxflags[@]}" tests/rings_backend_test.cc "${sources[@]}" -o "$out/backend"
"$out/backend"
cc "${cflags[@]}" -DSKY_RINGS=1 -c tests/foundation_test.c -o "$out/rings_app.o"
c++ "${cxxflags[@]}" "$out/rings_app.o" "${sources[@]}" -o "$out/rings_app"
"$out/rings_app"

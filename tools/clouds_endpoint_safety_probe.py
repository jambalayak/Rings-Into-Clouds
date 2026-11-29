#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Apply narrowly scoped Clouds interpolation endpoint guards in CI workspaces.

The pinned upstream sources and host harness are patched only in the ephemeral
GitHub Actions checkout. This does not edit or replace tracked upstream DSP.
"""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EUR = ROOT / "third_party" / "eurorack"

def replace_once(path, old, new, label):
    source = path.read_text()
    count = source.count(old)
    if count != 1:
        raise SystemExit(f"{label}: expected one match in {path}, found {count}")
    path.write_text(source.replace(old, new, 1))

# Clamp only the normalized lookup arguments that can reach an invalid final
# interpolation cell. 0.99999994f is the largest float below 1.0f.
gp = EUR / "clouds/dsp/granular_processor.cc"
replace_once(gp,
    "Interpolate(lut_xfade_in, dry_wet, 16.0f)",
    "Interpolate(lut_xfade_in, dry_wet >= 1.0f ? 0.99999994f : dry_wet, 16.0f)",
    "Clouds crossfade-in endpoint")
replace_once(gp,
    "Interpolate(lut_xfade_out, dry_wet, 16.0f)",
    "Interpolate(lut_xfade_out, dry_wet >= 1.0f ? 0.99999994f : dry_wet, 16.0f)",
    "Clouds crossfade-out endpoint")

grain = EUR / "clouds/dsp/grain.h"
replace_once(grain,
    "stmlib::Interpolate(lut_window, gain, 4096.0f)",
    "stmlib::Interpolate(lut_window, gain >= 1.0f ? 0.99999994f : gain, 4096.0f)",
    "Clouds grain-window endpoint")

player = EUR / "clouds/dsp/granular_sample_player.h"
replace_once(player,
    "Interpolate(lut_grain_size, parameters.size, 256.0f)",
    "Interpolate(lut_grain_size, parameters.size >= 1.0f ? 0.99999994f : parameters.size, 256.0f)",
    "Clouds grain-size endpoint")

# Add one deterministic boundary-stress test to the ASan/UBSan host harness.
harness = ROOT / "tools/clouds_compact_profile_host.cc"
insert = r'''
static bool RunInterpolationEndpointBoundaryTest() {
  GuardedBuffer large(94320);
  GuardedBuffer small(40944);
  alignas(16) uint8_t storage[sizeof(GranularProcessor)];
  memset(storage, 0, sizeof(storage));
  GranularProcessor* p = new (storage) GranularProcessor();
  p->Init(large.data(), 94320, small.data(), 40944);
  p->set_quality(0);
  p->set_playback_mode(clouds::PLAYBACK_MODE_GRANULAR);
  SetParameters(p->mutable_parameters());
  Parameters* params = p->mutable_parameters();
  params->dry_wet = 1.0f;   // crossfade lookup endpoint
  params->size = 1.0f;     // grain-size lookup endpoint
  params->texture = 1.0f;  // smooth window reaches LUT envelope endpoint
  params->density = 0.90f; // schedules grains so both granular lookups execute
  params->feedback = 0.0f;
  params->reverb = 0.0f;
  p->Prepare();
  if (!ProcessorReady(p)) {
    std::cerr << "endpoint test Prepare failed\n";
    p->~GranularProcessor();
    return false;
  }

  ShortFrame in[clouds::kMaxBlockSize], out[clouds::kMaxBlockSize];
  for (int block = 0; block < 512; ++block) {
    FillInput(in, clouds::kMaxBlockSize,
              static_cast<uint64_t>(block) * clouds::kMaxBlockSize);
    p->Process(in, out, clouds::kMaxBlockSize);
    for (size_t i = 0; i < clouds::kMaxBlockSize; ++i) {
      if (!std::isfinite(static_cast<float>(out[i].l)) ||
          !std::isfinite(static_cast<float>(out[i].r))) {
        std::cerr << "non-finite output at endpoint block=" << block << "\n";
        p->~GranularProcessor();
        return false;
      }
    }
    p->Prepare();
  }
  const bool guards_ok = large.intact() && small.intact();
  p->~GranularProcessor();
  if (!guards_ok) {
    std::cerr << "endpoint test damaged buffer guards\n";
    return false;
  }
  std::cout << "PASS exact-1.0 Clouds crossfade, grain-size and grain-window endpoints\n";
  return true;
}

'''
marker = "static bool RunCompactMatrix() {"
if harness.read_text().count(marker) != 1:
    raise SystemExit("host harness insertion point did not match exactly once")
h = harness.read_text().replace(marker, insert + marker, 1)
call = "#else\n  for (int q = 0; q < 4; ++q) {"
if h.count(call) != 1:
    raise SystemExit("host matrix call point did not match exactly once")
h = h.replace(call, "#else\n  if (!RunInterpolationEndpointBoundaryTest()) return false;\n  for (int q = 0; q < 4; ++q) {", 1)
harness.write_text(h)

out = ROOT / "build/clouds-endpoint-safety-probe"
out.mkdir(parents=True, exist_ok=True)
(out / "endpoint-guard-report.txt").write_text(
    "Clouds interpolation endpoint safety probe (CI workspace only)\n"
    "Pinned upstream source overlays: granular_processor.cc, grain.h, "
    "granular_sample_player.h\n"
    "Guards: crossfade-in/out, grain-window, grain-size normalized indices "
    "clamped only at >= 1.0f to 0.99999994f.\n"
    "Host ASan/UBSan harness adds 512-block exact-endpoint stress test.\n"
    "No generic Interpolate change; no firmware routing or package output.\n"
)
print((out / "endpoint-guard-report.txt").read_text(), end="")

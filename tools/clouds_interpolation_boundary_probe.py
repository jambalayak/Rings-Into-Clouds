#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Apply narrowly scoped endpoint guards to the pinned Clouds interpolation call sites.

This script only writes into build/clouds-compact-profile/compact-patch. It does
not modify upstream submodules or firmware source files.
"""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "build" / "clouds-compact-profile" / "compact-patch"
sys.path.insert(0, str(ROOT / "tools"))
from clouds_compact_profile import apply_compact_profile

FLOAT_BELOW_ONE = "0.99999994f"

def replace_once(path, old, new, label):
    text = path.read_text()
    count = text.count(old)
    if count != 1:
        raise SystemExit(f"{label}: expected one match in {path}, found {count}")
    path.write_text(text.replace(old, new, 1))

def main(patch_root=None):
    patch_root = Path(patch_root) if patch_root is not None else OUT
    profile = apply_compact_profile(ROOT, patch_root)

    # Headers not otherwise rewritten by the compact-profile overlay must be
    # copied into its include-precedence directory before applying the guards.
    upstream = ROOT / "third_party/eurorack"
    for relative in ("clouds/dsp/granular_sample_player.h", "clouds/dsp/grain.h"):
        target = patch_root / relative
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text((upstream / relative).read_text())

    gp = patch_root / "clouds/dsp/granular_processor.cc"
    replace_once(
        gp,
        "    float dry_wet = dry_wet_mod.Next();\n",
        "    float dry_wet = dry_wet_mod.Next();\n"
        f"    if (dry_wet >= 1.0f) dry_wet = {FLOAT_BELOW_ONE};\n",
        "dry/wet crossfade upper endpoint")

    player = patch_root / "clouds/dsp/granular_sample_player.h"
    replace_once(
        player,
        "    float grain_size = Interpolate(lut_grain_size, parameters.size, 256.0f);\n",
        "    // Interpolate reads index + 1; keep normalized 1.0 below the final table slot.\n"
        f"    const float safe_grain_size = parameters.size >= 1.0f ? {FLOAT_BELOW_ONE} : parameters.size;\n"
        "    float grain_size = Interpolate(lut_grain_size, safe_grain_size, 256.0f);\n",
        "grain-size lookup upper endpoint")

    grain = patch_root / "clouds/dsp/grain.h"
    replace_once(
        grain,
        "          window = stmlib::Interpolate(lut_window, gain, 4096.0f);\n",
        "          // The envelope can reach exactly 1.0; Interpolate reads one guard entry.\n"
        f"          const float safe_gain = gain >= 1.0f ? {FLOAT_BELOW_ONE} : gain;\n"
        "          window = stmlib::Interpolate(lut_window, safe_gain, 4096.0f);\n",
        "grain-window lookup upper endpoint")

    # CV pitch is normalized by the ADC path and can reach exactly 1.0.
    # The pinned pitch table has 1,025 values and uses a scale of 1,024.
    cv_scaler = patch_root / "clouds/cv_scaler.cc"
    cv_scaler.parent.mkdir(parents=True, exist_ok=True)
    cv_scaler.write_text((upstream / "clouds/cv_scaler.cc").read_text())
    helper = patch_root / "clouds/cv_scaler_endpoint.h"
    helper.write_text(
        "#ifndef CLOUDS_CV_SCALER_ENDPOINT_H_\\n"
        "#define CLOUDS_CV_SCALER_ENDPOINT_H_\\n"
        '#include "stmlib/dsp/dsp.h"\\n'
        '#include "clouds/resources.h"\\n'
        "namespace clouds {\\n"
        "inline float InterpolatePitchCvSafe(float position) {\\n"
        f"  if (position >= 1.0f) position = {FLOAT_BELOW_ONE};\\n"
        "  return stmlib::Interpolate(lut_quantized_pitch, position, 1024.0f);\\n"
        "}\\n"
        "}  // namespace clouds\\n"
        "#endif  // CLOUDS_CV_SCALER_ENDPOINT_H_\\n")
    replace_once(
        cv_scaler,
        '#include "clouds/resources.h"\\n',
        '#include "clouds/resources.h"\\n#include "clouds/cv_scaler_endpoint.h"\\n',
        "CV scaler endpoint helper include")
    replace_once(
        cv_scaler,
        "  parameters->pitch = stmlib::Interpolate(\\n"
        "      lut_quantized_pitch,\\n"
        "      smoothed_adc_value_[ADC_PITCH_POTENTIOMETER],\\n"
        "      1024.0f);",
        "  parameters->pitch = InterpolatePitchCvSafe(\\n"
        "      smoothed_adc_value_[ADC_PITCH_POTENTIOMETER]);",
        "CV pitch table upper endpoint")

    report = (
        "Clouds interpolation endpoint probe (ephemeral host overlay)\n"
        "Pinned eurorack: 08460a69a7e1f7a81c5a2abcc7189c9a6b7208d4\n"
        "Pinned stmlib: e3bd7c9cc00e4364166f9905c0509b6ffd0535ec\n"
        f"Upper endpoint replacement: {FLOAT_BELOW_ONE} (largest float32 below 1.0)\n"
        "Guarded call sites: dry/wet crossfade, grain-size table, grain-window table, CV pitch table.\n"
        "Scope: generated compact-patch only; no submodule or firmware source changes.\n"
        "Tests: exact 1.0 and immediately-below endpoint audio comparison under ASan/UBSan.\n"
    )
    (patch_root / "interpolation-endpoint-probe.txt").write_text(report)
    print(report, end="")
    return profile

if __name__ == "__main__":
    main()

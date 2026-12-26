#!/usr/bin/env python3
"""Stage 2: explicit persistent-tail Sky output gate, pinned to Stage 1."""
import argparse
from pathlib import Path
import resonator_profile as stage1
import storage_pool_variant as storage

ENGINE = stage1.ENGINE
APP = "firmware/apps/locus/app.c"
HEADER = "firmware/apps/locus/locus.h"
CLOUDS = "third_party/eurorack/clouds/dsp/granular_processor.cc"
CORRELATOR = "third_party/eurorack/clouds/dsp/correlator.cc"
WINDOW = "third_party/eurorack/clouds/dsp/window.h"

def replace(s, a, b):
    a, b = a.encode(), b.encode()
    assert s.count(a) == 1, a
    return s.replace(a, b)

def expected(root):
    engine = stage1.expected(root)
    app = stage1.git(root, "show", f"HEAD:{APP}")
    header = stage1.git(root, "show", f"HEAD:{HEADER}")
    for old, new in [
        ("uint8_t mode, quality, freeze, grain;", "uint8_t mode, quality, freeze, grain, sky_enabled;"),
        ("int cur;\n", "int cur;\n\n// Only the mix worker owns this sample-counted wet-output ramp.\nconst int kSkyRamp = 240;  // approximately 5 ms at the native codec rate\nint sky_ramp;\n"),
        ("  lt->reverb = sm[LP_LOC_VERB] * 0.001f;", "  lt->reverb = 0.0f;  // explicit Clouds reverb disabled; master reverb is separate"),
        ("  lt->grain = grain;", "  lt->grain = grain;\n  lt->sky_enabled = le_sky_enabled != 0;"),
        ("    upsample();\n    for (int i = 0; i < kTick; ++i) {\n      const float l = lt.usb_out * usb_l[i] + lt.res_out * ro[i] + lt.loc_out * loc_l[i];\n      const float r = lt.usb_out * usb_r[i] + lt.res_out * ra[i] + lt.loc_out * loc_r[i];",
         """    upsample();
    // Keep Clouds and both resamplers running even when bypassed. The dry
    // signal is never crossfaded or reset. State follows the ordered worker batches.
    const int target = lt.sky_enabled ? kSkyRamp : 0;
    float wet_gain = sky_ramp == kSkyRamp ? lt.loc_out :
                     lt.loc_out * (sky_ramp * (1.0f / kSkyRamp));
    for (int i = 0; i < kTick; ++i) {
      if (sky_ramp != target) {
        sky_ramp += sky_ramp < target ? 1 : -1;
        wet_gain = sky_ramp == kSkyRamp ? lt.loc_out :
                   lt.loc_out * (sky_ramp * (1.0f / kSkyRamp));
      }
      const float l = lt.usb_out * usb_l[i] + lt.res_out * ro[i] + wet_gain * loc_l[i];
      const float r = lt.usb_out * usb_r[i] + lt.res_out * ra[i] + wet_gain * loc_r[i];"""),
        ("volatile int16_t le_param[LP_COUNT];", "volatile int16_t le_param[LP_COUNT];\nvolatile int16_t le_sky_enabled;"),
        ("0, 0, 500, 500, 0, 600, 500, 500, 300, 0, 300, 0,", "0, 0, 500, 500, 0, 600, 500, 1000, 300, 0, 0, 0,"),
        ("0, 0, 0, 707, 707, 0,                               // Resonator dry output; Sky send retained",
         "0, 0, 0, 707, 707, 707,                             // both gains ready; Sky output gated off at boot"),
        ("  design_filters();", "  le_sky_enabled = 0;\n  sky_ramp = 0;\n  design_filters();"),
    ]:
        engine = replace(engine, old, new)
    header = replace(header, "extern volatile int16_t le_param[LP_COUNT];", "extern volatile int16_t le_param[LP_COUNT];\n/* Main loop writes; take_tick snapshots into ordered mix batches. Not saved. */\nextern volatile int16_t le_sky_enabled;")
    for old,new in [
        ("A_KEYS_GRAIN, A_OCT };", "A_KEYS_GRAIN, A_OCT, A_SKY };"),
        ('static const char* const N_OFFON[] = { "OFF", "ON" };', 'static const char* const N_OFFON[] = { "OFF", "ON" };\nstatic const char* const N_SKY[] = { "BYPASS", "ON" };'),
        ('[L_VERB] = { "REVERB", B_LE, LP_LOC_VERB, F_PCT, 0, 1000, 10, 0 },','[L_VERB] = { "SKY", B_APP, A_SKY, F_ENUM, 0, 1, 1, N_SKY },'),
        ('{ "RESONATOR", "LOCUS", "LOCUS BLEND", "ROUTING", "SEQUENCER",','{ "RESONATOR", "SKY", "SKY BLEND", "ROUTING", "SEQUENCER",'),
        ('"USB>LOC"', '"USB>SKY"'), ('"RES>LOC"', '"RES>SKY"'), ('"LOC>OUT"', '"SKY>OUT"'),
        ('{ "USB", "RES", "LOCUS", "OUT" }','{ "USB", "RES", "SKY", "OUT" }'),
        ("    case A_OCT: return key_oct;", "    case A_OCT: return key_oct;\n    case A_SKY: return le_sky_enabled != 0;"),
        ("    case A_OCT: key_oct = (int)v; break;", "    case A_OCT: key_oct = (int)v; break;\n    case A_SKY: le_sky_enabled = (int16_t)v; break;"),
        ("    st.le[LP_LOC_FREEZE] = 0;", "    st.le[LP_LOC_FREEZE] = 0;\n    st.le[LP_LOC_VERB] = 0;  /* master reverb will be separate */"),
        ('    else {\n        str_cpy(s, "P", sizeof s);','    else if (page == P_LOC_A || page == P_LOC_B)\n        str_cpy(s, le_sky_enabled ? "EDIT: ON" : "EDIT: BYPASS", sizeof s);\n    else {\n        str_cpy(s, "P", sizeof s);'),
        ("    /* the transport, freeze, save */", "    /* EDIT is Sky bypass only on the FX pages; sequencer EDIT stays intact. */\n    if ((page == P_LOC_A || page == P_LOC_B) && (in->pressed & FW_BIT(FW_BTN_EDIT)))\n        le_sky_enabled = (int16_t)!le_sky_enabled;\n\n    /* the transport, freeze, save */"),
        ("fw_led_button(FW_BTN_EDIT, page == P_SEQ && (in->held & FW_BIT(FW_BTN_EDIT)));", "fw_led_button(FW_BTN_EDIT, ((page == P_LOC_A || page == P_LOC_B) && le_sky_enabled) ||\n                  (page == P_SEQ && (in->held & FW_BIT(FW_BTN_EDIT))));"),
    ]:
        app = replace(app, old, new)
    # Native interpolation assumes an index strictly below the last entry.
    # At 100% wet the mathematically correct endpoint is table[16], not [17].
    clouds = stage1.git(root, "show", f"HEAD:{CLOUDS}")
    clouds = replace(clouds,
        "    float fade_in = Interpolate(lut_xfade_in, dry_wet, 16.0f);\n    float fade_out = Interpolate(lut_xfade_out, dry_wet, 16.0f);",
        "    float fade_in = dry_wet >= 1.0f ? lut_xfade_in[16] : Interpolate(lut_xfade_in, dry_wet, 16.0f);\n    float fade_out = dry_wet >= 1.0f ? lut_xfade_out[16] : Interpolate(lut_xfade_out, dry_wet, 16.0f);")
    # Shift by a full word is undefined in C++; aligned candidates need no
    # contribution from the following word.
    correlator = stage1.git(root, "show", f"HEAD:{CORRELATOR}")
    correlator = replace(correlator,
        "    destination_bits |= destination[i + 1] >> (32 - offset_bits);",
        "    if (offset_bits) destination_bits |= destination[i + 1] >> (32 - offset_bits);")
    # WSOLA schedules a fresh window through Start(). Init marks it done;
    # without clearing these two flags OverlapAdd returns without rendering.
    window = stage1.git(root, "show", f"HEAD:{WINDOW}")
    window = replace(window,
        "    phase_ = 0;\n    regenerated_ = false;",
        "    phase_ = 0;\n    done_ = false;\n    half_ = false;\n    regenerated_ = false;")
    return {ENGINE: engine, APP: app, HEADER: header, CLOUDS: clouds, CORRELATOR: correlator, WINDOW: window}

def verify(root, apply=False):
    if apply:
        stage1.verify(root)
        for path, data in expected(root).items():
            (root / path).write_bytes(data)
    for path, data in expected(root).items():
        assert (root/path).read_bytes() == data, path
    original = stage1.git(root, "show", f"HEAD:{storage.PATH}")
    assert original.count(storage.OLD) == 1
    assert (root/storage.PATH).read_bytes() == original.replace(storage.OLD,storage.NEW)
    assert set(stage1.git(root, "diff", "--name-only", "HEAD", "--", "firmware", "third_party", "tools", "host").decode().splitlines()) == {ENGINE, APP, HEADER, CLOUDS, CORRELATOR, WINDOW, storage.PATH}
    assert not stage1.git(root, "ls-files", "--others", "--exclude-standard", "--", "firmware", "third_party", "tools", "host")

if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("root", type=Path)
    p.add_argument("--apply", action="store_true")
    args = p.parse_args()
    verify(args.root.resolve(), args.apply)

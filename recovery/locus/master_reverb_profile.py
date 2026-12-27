#!/usr/bin/env python3
"""Stage 3 mixer overlay, applied only after exact Stage 2 verification."""
import argparse
from pathlib import Path
import sky_profile as sky

def expected(root, reference=False):
    files = sky.expected(root)
    engine = files[sky.ENGINE]
    header = files[sky.HEADER]
    # Embed the reviewed DSP in the existing translation unit, avoiding build
    # manifest changes and preserving the exact upstream file set.
    dsp = (Path(__file__).parent / ("master_reverb_v4_reference.h" if reference else "master_reverb.h")).read_bytes()
    dsp = dsp.replace(b"#pragma once\n", b"", 1)
    engine = sky.replace(engine, "int sky_ramp;", "int sky_ramp;\n" + dsp.decode() + "\nstatic MasterReverb master_reverb FW_POOL;")
    engine = sky.replace(engine, "volatile int16_t le_sky_enabled;", "volatile int16_t le_sky_enabled;\nvolatile int16_t le_master_amount;\nvolatile int16_t le_master_decay;\nvolatile int16_t le_master_enabled;")
    engine = sky.replace(engine, "uint8_t mode, quality, freeze, grain, sky_enabled;", "uint8_t mode, quality, freeze, grain, sky_enabled;\n  float master_amount, master_decay;")
    engine = sky.replace(engine, "  lt->sky_enabled = le_sky_enabled != 0;", "  lt->sky_enabled = le_sky_enabled != 0;\n  lt->master_amount = le_master_enabled ? le_master_amount * 0.001f : 0.f;\n  lt->master_decay = le_master_decay * 0.001f;")
    engine = sky.replace(engine, "      const float l = lt.usb_out * usb_l[i] + lt.res_out * ro[i] + wet_gain * loc_l[i];\n      const float r = lt.usb_out * usb_r[i] + lt.res_out * ra[i] + wet_gain * loc_r[i];", """      float l = lt.usb_out * usb_l[i] + lt.res_out * ro[i] + wet_gain * loc_l[i];
      float r = lt.usb_out * usb_r[i] + lt.res_out * ra[i] + wet_gain * loc_r[i];
      float wet_l, wet_r;
      master_reverb.Process(lt.res_out * ro[i] + wet_gain * loc_l[i],
                            lt.res_out * ra[i] + wet_gain * loc_r[i],
                            lt.master_amount, lt.master_decay, &wet_l, &wet_r);
      if (wet_l != 0.f) l += wet_l;
      if (wet_r != 0.f) r += wet_r;""")
    engine = sky.replace(engine, "  sky_ramp = 0;", "  sky_ramp = 0;\n  master_reverb.Reset();\n  le_master_amount = 0;\n  le_master_decay = 500;\n  le_master_enabled = 0;")
    header = sky.replace(header, "extern volatile int16_t le_sky_enabled;", "extern volatile int16_t le_sky_enabled;\nextern volatile int16_t le_master_amount, le_master_decay, le_master_enabled;")
    app = files[sky.APP]
    for old, new in [
        ("A_OCT, A_SKY };", "A_OCT, A_SKY, A_MASTER_AMOUNT, A_MASTER_DECAY, A_MASTER_ENABLE };"),
        ("    G_MIDI, G_KEYS_GRAIN, G_OCT,\n    PRM_COUNT", "    G_MIDI, G_KEYS_GRAIN, G_OCT, G_MASTER_AMOUNT, G_MASTER_DECAY, G_MASTER_ENABLE,\n    PRM_COUNT"),
        ('    [G_OCT] = { "OCTAVE",', '    [G_MASTER_ENABLE] = { "REV", B_APP, A_MASTER_ENABLE, F_ENUM, 0, 1, 1, N_SKY },\n    [G_MASTER_AMOUNT] = { "REV SEND", B_APP, A_MASTER_AMOUNT, F_PCT, 0, 1000, 10, 0 },\n    [G_MASTER_DECAY] = { "REV DECAY", B_APP, A_MASTER_DECAY, F_PCT, 0, 1000, 10, 0 },\n    [G_OCT] = { "OCTAVE",'),
        ("[P_GLOBAL] = { -1, -1, -1, G_MIDI, G_KEYS_GRAIN, G_OCT, -1 }", "[P_GLOBAL] = { G_MASTER_ENABLE, G_MASTER_AMOUNT, G_MASTER_DECAY, G_MIDI, G_KEYS_GRAIN, G_OCT, -1 }"),
        ("    case A_SKY: return le_sky_enabled != 0;", "    case A_SKY: return le_sky_enabled != 0;\n    case A_MASTER_ENABLE: return le_master_enabled != 0;\n    case A_MASTER_AMOUNT: return le_master_amount;\n    case A_MASTER_DECAY: return le_master_decay;"),
        ("    case A_SKY: le_sky_enabled = (int16_t)v; break;", "    case A_SKY: le_sky_enabled = (int16_t)v; break;\n    case A_MASTER_ENABLE: le_master_enabled = (int16_t)v; break;\n    case A_MASTER_AMOUNT: le_master_amount = (int16_t)v; break;\n    case A_MASTER_DECAY: le_master_decay = (int16_t)v; break;"),
    ]:
        app = sky.replace(app, old, new)
    # Diagnostic-only: no changes to the V2 FDN, scheduler or DMA.
    engine = sky.replace(engine, "float master_amount, master_decay;", "float master_amount, master_decay;\n  uint8_t master_on, master_monitor;")
    engine = sky.replace(engine, "  lt->master_decay = le_master_decay * 0.001f;", "  lt->master_decay = le_master_decay * 0.001f;\n  lt->master_on = le_master_enabled != 0;\n  lt->master_monitor = le_rev_monitor;")
    engine = sky.replace(engine, "volatile int16_t le_master_enabled;", "volatile int16_t le_master_enabled;\nvolatile int16_t le_rev_monitor;\nvolatile uint32_t le_rev_diag[RD_COUNT];")
    header = sky.replace(header, "extern volatile int16_t le_master_amount, le_master_decay, le_master_enabled;", """extern volatile int16_t le_master_amount, le_master_decay, le_master_enabled;
extern volatile int16_t le_rev_monitor; /* 0 mix, 1 wet only, 2 cut */
enum { RD_ON, RD_SEND, RD_DECAY, RD_MON, RD_IN, RD_WET, RD_MIX, RD_OUT,
       RD_TICKS, RD_DSP_TICKS, RD_MIX_TICKS, RD_COUNT };
/* Independent aligned 32-bit values; UI reads asynchronously, not an atomic snapshot. */
extern volatile uint32_t le_rev_diag[RD_COUNT];""")
    engine = sky.replace(engine, "    for (int i = 0; i < kTick; ++i) {\n      if (sky_ramp != target)", """    float peak_in = 0.f, peak_wet = 0.f;
    uint32_t peak_mix = 0, dsp_ticks = 0;
    const uint32_t mix_start = fw_ticks();
    for (int i = 0; i < kTick; ++i) {
      if (sky_ramp != target)""")
    engine = sky.replace(engine, """      master_reverb.Process(lt.res_out * ro[i] + wet_gain * loc_l[i],
                            lt.res_out * ra[i] + wet_gain * loc_r[i],
                            lt.master_amount, lt.master_decay, &wet_l, &wet_r);
      if (wet_l != 0.f) l += wet_l;
      if (wet_r != 0.f) r += wet_r;""", """      const float rev_l = lt.res_out * ro[i] + wet_gain * loc_l[i];
      const float rev_r = lt.res_out * ra[i] + wet_gain * loc_r[i];
      const uint32_t stamp = i == 0 ? fw_ticks() : 0;
      master_reverb.Process(rev_l, rev_r, lt.master_amount, lt.master_decay, &wet_l, &wet_r);
      if (i == 0) dsp_ticks = fw_ticks() - stamp;
      peak_in = std::max(peak_in, std::max(fabsf(rev_l), fabsf(rev_r)));
      peak_wet = std::max(peak_wet, std::max(fabsf(wet_l), fabsf(wet_r)));
      if (lt.master_monitor == 1) { l = wet_l; r = wet_r; }
      else if (lt.master_monitor == 2) { l = 0.f; r = 0.f; }
      else {
        if (wet_l != 0.f) l += wet_l;
        if (wet_r != 0.f) r += wet_r;
      }""")
    engine = sky.replace(engine, """      out_fifo[2 * w + 1] = to_s16(stmlib::SoftLimit(r));
    }
    out_w += kTick;""", """      out_fifo[2 * w + 1] = to_s16(stmlib::SoftLimit(r));
      const int32_t pl = out_fifo[2 * w], pr = out_fifo[2 * w + 1];
      peak_mix = std::max(peak_mix, static_cast<uint32_t>(std::max(pl < 0 ? -pl : pl, pr < 0 ? -pr : pr)));
    }
    le_rev_diag[RD_MIX_TICKS] = fw_ticks() - mix_start;
    le_rev_diag[RD_DSP_TICKS] = dsp_ticks;
    le_rev_diag[RD_ON] = lt.master_on;
    le_rev_diag[RD_SEND] = static_cast<uint32_t>(lt.master_amount * 1000.f + 0.5f);
    le_rev_diag[RD_DECAY] = static_cast<uint32_t>(lt.master_decay * 1000.f + 0.5f);
    le_rev_diag[RD_MON] = lt.master_monitor;
    const uint32_t peaks[3] = {
      static_cast<uint32_t>(std::min(peak_in, 1.f) * 32768.f),
      static_cast<uint32_t>(std::min(peak_wet, 1.f) * 32768.f), peak_mix };
    for (unsigned j = 0; j < 3; ++j) {
      const uint32_t prev = le_rev_diag[RD_IN + j];
      const uint32_t fall = prev - ((prev + 255u) >> 8);
      le_rev_diag[RD_IN + j] = std::max(fall, peaks[j]);
    }
    ++le_rev_diag[RD_TICKS];
    out_w += kTick;""")
    engine = sky.replace(engine, "  le_master_enabled = 0;", "  le_master_enabled = 0;\n  le_rev_monitor = 0;\n  for (unsigned j = 0; j < RD_COUNT; ++j) le_rev_diag[j] = 0;")
    app = sky.replace(app, "A_MASTER_DECAY, A_MASTER_ENABLE };", "A_MASTER_DECAY, A_MASTER_ENABLE, A_REV_MON };")
    app = sky.replace(app, "G_MASTER_DECAY, G_MASTER_ENABLE,\n", "G_MASTER_DECAY, G_MASTER_ENABLE, G_REV_MON,\n")
    app = sky.replace(app, 'static const char* const N_SKY[] = { "BYPASS", "ON" };', 'static const char* const N_SKY[] = { "BYPASS", "ON" };\nstatic const char* const N_REV_MON[] = { "MIX", "WET", "CUT" };')
    app = sky.replace(app, '    [G_MASTER_ENABLE] =', '    [G_REV_MON] = { "MON", B_APP, A_REV_MON, F_ENUM, 0, 2, 1, N_REV_MON },\n    [G_MASTER_ENABLE] =')
    app = sky.replace(app, "G_MASTER_DECAY, G_MIDI, G_KEYS_GRAIN, G_OCT, -1 }", "G_MASTER_DECAY, G_MIDI, G_KEYS_GRAIN, G_OCT, G_REV_MON }")
    app = sky.replace(app, "    case A_MASTER_ENABLE: return", "    case A_REV_MON: return le_rev_monitor;\n    case A_MASTER_ENABLE: return")
    app = sky.replace(app, "    case A_MASTER_ENABLE: le_master_enabled", "    case A_REV_MON: le_rev_monitor = (int16_t)v; break;\n    case A_MASTER_ENABLE: le_master_enabled")
    first = app.index(b"static void draw_global(void)")
    last = app.index(b"static void draw_page(void)", first)
    app = app[:first] + b"""static void diag_value(int x, int y, const char* label, uint32_t value)
{
    char b[24], t[12];
    str_cpy(b, label, sizeof b);
    fmt_int(t, (int32_t)(value & 0x7fffffffu));
    str_cpy(b + str_len(b), t, sizeof b - str_len(b));
    cv_text(x, y, &FONT_S, b, C_GRAY);
}

static void draw_global(void)
{
    cv_begin(240, VIS_H, C_BG);
    diag_value(0, 0, "A", le_rev_diag[RD_ON]);
    diag_value(32, 0, "S", le_rev_diag[RD_SEND] / 10);
    diag_value(88, 0, "D", le_rev_diag[RD_DECAY] / 10);
    diag_value(144, 0, "M", le_rev_diag[RD_MON]);
    diag_value(0, 19, "IN ", le_rev_diag[RD_IN]);
    diag_value(120, 19, "WET ", le_rev_diag[RD_WET]);
    diag_value(0, 38, "MIX ", le_rev_diag[RD_MIX]);
    diag_value(120, 38, "OUT ", le_rev_diag[RD_OUT]);
    diag_value(0, 57, "N ", le_rev_diag[RD_TICKS]);
    diag_value(120, 57, "CPU ", fw_stats.cpu_q8 * 100u >> 8);
    diag_value(0, 76, "DSPt ", le_rev_diag[RD_DSP_TICKS]);
    diag_value(120, 76, "MIXt ", le_rev_diag[RD_MIX_TICKS]);
    cv_blit(0, VIS_Y);
}

""" + app[last:]
    app = sky.replace(app, "    uint32_t i, w = ab_scope_w;", "    uint32_t i, w = ab_scope_w, peak = 0;")
    app = sky.replace(app, "        lr[2u * i + 1u] = r * g >> 15;", """        lr[2u * i + 1u] = r * g >> 15;
        const int32_t dl = lr[2u * i], dr = lr[2u * i + 1u];
        const uint32_t al = (uint32_t)(dl < 0 ? -dl : dl);
        const uint32_t ar = (uint32_t)(dr < 0 ? -dr : dr);
        if (al > peak) peak = al;
        if (ar > peak) peak = ar;""")
    app = sky.replace(app, "    ab_gain = g1;", """    const uint32_t held = le_rev_diag[RD_OUT];
    const uint32_t fall = held - ((held + 31u) >> 5);
    le_rev_diag[RD_OUT] = peak > fall ? peak : fall;
    ab_gain = g1;""")
    # V3: keep the confirmed FDN and controls; change only the return balance.
    engine = sky.replace(engine, "static MasterReverb master_reverb FW_POOL;", "static MasterReverb master_reverb FW_POOL;\nstatic float rev_dry[2][kTick] FW_POOL;\nstatic float rev_io[2][kTick] FW_POOL;")
    engine = sky.replace(engine, """    float peak_in = 0.f, peak_wet = 0.f;
    uint32_t peak_mix = 0, dsp_ticks = 0;
    const uint32_t mix_start = fw_ticks();
    for (int i = 0; i < kTick; ++i) {
      if (sky_ramp != target) {
        sky_ramp += sky_ramp < target ? 1 : -1;
        wet_gain = sky_ramp == kSkyRamp ? lt.loc_out :
                   lt.loc_out * (sky_ramp * (1.0f / kSkyRamp));
      }
      float l = lt.usb_out * usb_l[i] + lt.res_out * ro[i] + wet_gain * loc_l[i];
      float r = lt.usb_out * usb_r[i] + lt.res_out * ra[i] + wet_gain * loc_r[i];
      float wet_l, wet_r;
      const float rev_l = lt.res_out * ro[i] + wet_gain * loc_l[i];
      const float rev_r = lt.res_out * ra[i] + wet_gain * loc_r[i];
      const uint32_t stamp = i == 0 ? fw_ticks() : 0;
      master_reverb.Process(rev_l, rev_r, lt.master_amount, lt.master_decay, &wet_l, &wet_r);
      if (i == 0) dsp_ticks = fw_ticks() - stamp;
      peak_in = std::max(peak_in, std::max(fabsf(rev_l), fabsf(rev_r)));
      peak_wet = std::max(peak_wet, std::max(fabsf(wet_l), fabsf(wet_r)));
      if (lt.master_monitor == 1) { l = wet_l; r = wet_r; }
      else if (lt.master_monitor == 2) { l = 0.f; r = 0.f; }
      else {
        if (wet_l != 0.f) l += wet_l;
        if (wet_r != 0.f) r += wet_r;
      }""", """    float peak_in = 0.f, peak_wet = 0.f;
    uint32_t peak_mix = 0;
    const uint32_t mix_start = fw_ticks();
    // Preserve the exact Stage 2 summation order, including direct USB.
    for (int i = 0; i < kTick; ++i) {
      if (sky_ramp != target) {
        sky_ramp += sky_ramp < target ? 1 : -1;
        wet_gain = sky_ramp == kSkyRamp ? lt.loc_out :
                   lt.loc_out * (sky_ramp * (1.0f / kSkyRamp));
      }
      rev_dry[0][i] = lt.usb_out * usb_l[i] + lt.res_out * ro[i] + wet_gain * loc_l[i];
      rev_dry[1][i] = lt.usb_out * usb_r[i] + lt.res_out * ra[i] + wet_gain * loc_r[i];
      rev_io[0][i] = lt.res_out * ro[i] + wet_gain * loc_l[i];
      rev_io[1][i] = lt.res_out * ra[i] + wet_gain * loc_r[i];
      peak_in = std::max(peak_in, std::max(fabsf(rev_io[0][i]), fabsf(rev_io[1][i])));
    }
    // Time an entire 48-frame reverb pass, not one quantized timer sample.
    // Includes the calibrated dry attenuation and return scaling.
    const uint32_t stamp = fw_ticks();
    for (int i = 0; i < kTick; ++i) {
      const float rev_l = rev_io[0][i], rev_r = rev_io[1][i];
      float wet_l, wet_r;
      master_reverb.Process(rev_l, rev_r, lt.master_amount, lt.master_decay, &wet_l, &wet_r);
      const float duck = 0.65f * master_reverb.send * master_reverb.send;
      if (duck != 0.f) {
        rev_dry[0][i] -= duck * rev_l;
        rev_dry[1][i] -= duck * rev_r;
      }
      rev_io[0][i] = 2.f * wet_l;
      rev_io[1][i] = 2.f * wet_r;
    }
    const uint32_t dsp_ticks = fw_ticks() - stamp;
    for (int i = 0; i < kTick; ++i) {
      float l = rev_dry[0][i], r = rev_dry[1][i];
      const float wet_l = rev_io[0][i], wet_r = rev_io[1][i];
      peak_wet = std::max(peak_wet, std::max(fabsf(wet_l), fabsf(wet_r)));
      if (lt.master_monitor == 1) { l = wet_l; r = wet_r; }
      else if (lt.master_monitor == 2) { l = 0.f; r = 0.f; }
      else {
        if (wet_l != 0.f) l += wet_l;
        if (wet_r != 0.f) r += wet_r;
      }""")
    if not reference:
        # The mix worker owns these scratch arrays exclusively. Downsample
        # has already copied the final kDownTaps-1 history samples into the
        # prefix of down_x. Its 48-frame suffix is dead until the next tick.
        # USB floats are also dead after computing the current dry sample.
        # Keep loc_l/r, res_out and res_aux untouched for audio and tracing.
        engine = sky.replace(engine, "static float rev_dry[2][kTick] FW_POOL;\nstatic float rev_io[2][kTick] FW_POOL;", "")
        engine = sky.replace(engine, "    const uint32_t mix_start = fw_ticks();",
                            "    float* const rev_dry[2] = {usb_l, usb_r};\n"
                            "    float* const rev_io[2] = {down_x[0] + kDownTaps - 1, down_x[1] + kDownTaps - 1};\n"
                            "    const uint32_t mix_start = fw_ticks();")
        engine = sky.replace(engine, "    const uint32_t dsp_ticks = fw_ticks() - stamp;", "    master_reverb.MaybeSleep();\n    const uint32_t dsp_ticks = fw_ticks() - stamp;")
    app = sky.replace(app, '"DSPt "', '"REVt "')
    files[sky.APP] = app
    files[sky.ENGINE], files[sky.HEADER] = engine, header
    return files

def verify(root, apply=False):
    if apply:
        sky.verify(root)
        for path, data in expected(root).items():
            (root / path).write_bytes(data)
    for path, data in expected(root).items():
        assert (root / path).read_bytes() == data, path
    storage = sky.storage
    original = sky.stage1.git(root, "show", f"HEAD:{storage.PATH}")
    assert original.count(storage.OLD) == 1
    assert (root / storage.PATH).read_bytes() == original.replace(storage.OLD, storage.NEW)
    assert set(sky.stage1.git(root, "diff", "--name-only", "HEAD", "--", "firmware", "third_party", "tools", "host").decode().splitlines()) == set(expected(root)) | {storage.PATH}
    assert not sky.stage1.git(root, "ls-files", "--others", "--exclude-standard", "--", "firmware", "third_party", "tools", "host")

if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("root", type=Path)
    p.add_argument("--apply", action="store_true")
    a = p.parse_args()
    verify(a.root.resolve(), a.apply)

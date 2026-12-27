#!/usr/bin/env python3
"""Stage 3 mixer overlay, applied only after exact Stage 2 verification."""
import argparse
from pathlib import Path
import sky_profile as sky

def expected(root):
    files = sky.expected(root)
    engine = files[sky.ENGINE]
    header = files[sky.HEADER]
    # Embed the reviewed DSP in the existing translation unit, avoiding build
    # manifest changes and preserving the exact upstream file set.
    dsp = (Path(__file__).parent / "master_reverb.h").read_bytes()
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
    engine = sky.replace(engine, "  sky_ramp = 0;", "  sky_ramp = 0;\n  for (unsigned j = 0; j < 4; ++j) {\n    master_reverb.pos[j] = 0;\n    master_reverb.damp[j] = 0.f;\n    for (unsigned k = 0; k < 1024; ++k) master_reverb.delay[j][k] = 0;\n  }\n  master_reverb.send = 0.f;\n  le_master_amount = 0;\n  le_master_decay = 500;\n  le_master_enabled = 0;")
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

#!/usr/bin/env python3
"""Compile/link the exact Locus reference without creating a firmware container."""
import argparse
import hashlib
import importlib.util
import json
from pathlib import Path
import re
import subprocess
from concurrent.futures import ThreadPoolExecutor

PIN = "c76385794448a1f688e302674468ca41469696dd"


def symbol(syms, name):
    matches = re.findall(r"^([0-9a-f]+) .*\s" + re.escape(name) + r"$", syms, re.M)
    if len(matches) != 1:
        raise RuntimeError(f"expected one symbol {name}: {matches}")
    return int(matches[0], 16)


def run(root, strict, storage_pool=False, resonator_profile=False, sky_profile=False, master_reverb=False, drums=False, orbiter=False, stage6=False,presets=False,design_fx=False,native_mod=False,mod_store=False,mod_panel=False,env_source=False,lfo_sync=False,midi_keys=False,rotary_panel=False,panel_banks=False,fx_panel=False,reverb_space=False,wet_dry=False,boot_identity=False,visual_depth=False):
    head = subprocess.check_output(["git", "-C", str(root), "rev-parse", "HEAD"], text=True).strip()
    if head != PIN:
        raise RuntimeError(f"unexpected upstream: {head}")
    if visual_depth:
        if not (boot_identity and wet_dry and reverb_space and fx_panel and strict and storage_pool and resonator_profile and sky_profile and master_reverb and drums and orbiter and stage6 and presets and design_fx and native_mod and mod_store and mod_panel and env_source and lfo_sync and midi_keys and rotary_panel and panel_banks):
            raise RuntimeError('Visual depth requires all previous gates')
        from visual_depth_profile import verify
        verify(root)
    elif boot_identity:
        if not (wet_dry and reverb_space and fx_panel and strict and storage_pool and resonator_profile and sky_profile and master_reverb and drums and orbiter and stage6 and presets and design_fx and native_mod and mod_store and mod_panel and env_source and lfo_sync and midi_keys and rotary_panel and panel_banks):
            raise RuntimeError('Boot identity requires all previous gates')
        from boot_identity_profile import verify
        verify(root)
    elif wet_dry:
        if not (reverb_space and fx_panel and strict and storage_pool and resonator_profile and sky_profile and master_reverb and drums and orbiter and stage6 and presets and design_fx and native_mod and mod_store and mod_panel and env_source and lfo_sync and midi_keys and rotary_panel and panel_banks):
            raise RuntimeError('Wet/dry requires all previous gates')
        from wet_dry_profile import verify
        verify(root)
    elif reverb_space:
        if not (fx_panel and strict and storage_pool and resonator_profile and sky_profile and master_reverb and drums and orbiter and stage6 and presets and design_fx and native_mod and mod_store and mod_panel and env_source and lfo_sync and midi_keys and rotary_panel and panel_banks):
            raise RuntimeError('Reverb space requires all previous gates')
        from reverb_space_profile import verify
        verify(root)
    elif fx_panel:
        if not (strict and storage_pool and resonator_profile and sky_profile and master_reverb and drums and orbiter and stage6 and presets and design_fx and native_mod and mod_store and mod_panel and env_source and lfo_sync and midi_keys and rotary_panel and panel_banks):
            raise RuntimeError('FX panel requires all previous gates')
        from fx_panel_profile import verify
        verify(root)
    elif panel_banks:
        if not (strict and storage_pool and resonator_profile and sky_profile and master_reverb and drums and orbiter and stage6 and presets and design_fx and native_mod and mod_store and mod_panel and env_source and lfo_sync and midi_keys and rotary_panel):
            raise RuntimeError("Panel banks require all previous gates")
        from panel_banks_profile import verify
        verify(root)
    elif rotary_panel:
        if not (strict and storage_pool and resonator_profile and sky_profile and master_reverb and drums and orbiter and stage6 and presets and design_fx and native_mod and mod_store and mod_panel and env_source and lfo_sync and midi_keys):
            raise RuntimeError("Rotary panel requires all previous gates")
        from rotary_panel_profile import verify
        verify(root)
    elif midi_keys:
        if not (strict and storage_pool and resonator_profile and sky_profile and master_reverb and drums and orbiter and stage6 and presets and design_fx and native_mod and mod_store and mod_panel and env_source and lfo_sync):
            raise RuntimeError("MIDI keys requires all previous gates")
        from midi_keys_profile import verify
        verify(root)
    elif lfo_sync:
        if not (strict and storage_pool and resonator_profile and sky_profile and master_reverb and drums and orbiter and stage6 and presets and design_fx and native_mod and mod_store and mod_panel and env_source):
            raise RuntimeError("LFO sync requires all previous gates")
        from lfo_sync_profile import verify
        verify(root)
    elif env_source:
        if not (strict and storage_pool and resonator_profile and sky_profile and master_reverb and drums and orbiter and stage6 and presets and design_fx and native_mod and mod_store and mod_panel):
            raise RuntimeError("ENV source requires all previous gates")
        from env_source_profile import verify
        verify(root)
    elif mod_panel:
        if not (strict and storage_pool and resonator_profile and sky_profile and master_reverb and drums and orbiter and stage6 and presets and design_fx and native_mod and mod_store):
            raise RuntimeError('Modulation panel requires all previous gates')
        from mod_panel_profile import verify
        verify(root)
    elif mod_store:
        if not (strict and storage_pool and resonator_profile and sky_profile and master_reverb and drums and orbiter and stage6 and presets and design_fx and native_mod):
            raise RuntimeError('Modulation store requires all previous gates')
        from mod_store_profile import verify
        verify(root)
    elif native_mod:
        if not (strict and storage_pool and resonator_profile and sky_profile and master_reverb and drums and orbiter and stage6 and presets and design_fx):
            raise RuntimeError('Native modulation requires all previous gates')
        from native_mod_profile import verify
        verify(root)
    elif design_fx:
        if not (strict and storage_pool and resonator_profile and sky_profile and master_reverb and drums and orbiter and stage6 and presets):
            raise RuntimeError('Design FX requires all previous gates')
        from design_fx_profile import verify
        verify(root)
    elif presets:
        if not (strict and storage_pool and resonator_profile and sky_profile and master_reverb and drums and orbiter and stage6):
            raise RuntimeError('Preset workflow requires all previous gates')
        from preset_profile import verify
        verify(root)
    elif stage6:
        if not (strict and storage_pool and resonator_profile and sky_profile and master_reverb and drums and orbiter):
            raise RuntimeError('Stage 6 requires all previous gates')
        from stage6_profile import verify
        verify(root)
    elif orbiter:
        if not (strict and storage_pool and resonator_profile and sky_profile and master_reverb and drums):
            raise RuntimeError("Orbiter requires all previous gates")
        from orbiter_profile import verify
        verify(root)
    elif drums:
        if not (strict and storage_pool and resonator_profile and sky_profile and master_reverb):
            raise RuntimeError("Drums require all previous gates")
        from drums_profile import verify
        verify(root)
    elif master_reverb:
        if not (strict and storage_pool and resonator_profile and sky_profile):
            raise RuntimeError('Master reverb requires all previous gates')
        from master_reverb_profile import verify
        verify(root)
    elif sky_profile:
        if not strict or not storage_pool or not resonator_profile:
            raise RuntimeError("Sky requires Stage 1 and strict memory gates")
        from sky_profile import verify
        verify(root)
    elif resonator_profile:
        if not strict or not storage_pool:
            raise RuntimeError("Resonator profile requires storage pool and strict memory gate")
        from resonator_profile import verify
        verify(root)
    elif storage_pool:
        from storage_pool_variant import verify
        verify(root)
        if not strict:
            raise RuntimeError("variant requires strict memory gate")
    else:
        subprocess.run(["git", "-C", str(root), "diff", "--exit-code", "HEAD", "--", "firmware", "third_party", "tools"], check=True)
    # Native builder functions, not a second implementation of the firmware.
    spec = importlib.util.spec_from_file_location("locus_upstream_build", root / "tools/build.py")
    build = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(build)
    build.set_app("locus")
    build.set_fs("48")
    build.PRODUCT = "FM-1_902"
    build.VERSION = "0.2"
    build.fm1pkg_make.SDK = None
    for rel, expected in build.SDK_SHA256.items():
        actual = hashlib.sha256(build.fm1pkg_make.sdk_file(rel)).hexdigest()
        if actual != expected:
            raise RuntimeError(f"SDK checksum mismatch: {rel}: {actual}")
    build.OUT.mkdir(parents=True, exist_ok=True)
    if list(build.OUT.rglob("*.fwsc")):
        raise RuntimeError("unexpected pre-existing firmware container")
    with ThreadPoolExecutor(2) as ex:
        gen = ex.submit(build.generate)
        loader = ex.submit(build.build_loader)
        gen.result()
        ota = loader.result()
    img, syms, dis, rt, headers = build.build_app()
    errors, notes = build.check(img, syms, dis, rt, headers)
    errors += build.mmio_check()
    for note in notes:
        print("ok", note)
    if errors:
        raise RuntimeError(errors)
    # Require real linked integration entry points, not strings in source.
    linked = {name: hex(symbol(syms, name)) for name in (
        "fm1_alnk0_irq", "fw_core1_run", "fw_core1_wait",
        "le_render", "le_prepare", "le_load_us")}
    for name in ("Part7Process", "GranularProcessor7Process"):
        if name not in syms:
            raise RuntimeError(f"missing linked DSP {name}")
    if drums:
        linked["le_drum_hit"] = hex(symbol(syms, "le_drum_hit"))
    ram = symbol(syms, "_bss_end") - 0x01C08000
    pool = symbol(syms, "_pool_end") - symbol(syms, "_pool_start")
    if storage_pool:
        scratch = symbol(syms, "st_buf")
        if not symbol(syms, "_pool_start") <= scratch or scratch + 3840 > symbol(syms, "_pool_end"):
            raise RuntimeError("storage scratch not entirely in POOL")
    result = {
        "source": head, "drums": drums, "orbiter": orbiter, "stage6": stage6, "presets": presets, "storage_pool_variant": storage_pool, "resonator_profile": resonator_profile, "sky_profile": sky_profile, "app_bytes": len(img), "app_slot": build.APP_SLOT,
        "flash_free": build.APP_SLOT - len(img), "ram_used": ram,
        "ram_free": 98304 - ram, "pool_used": pool, "pool_free": 344064 - pool,
        "loader_ota_bytes": len(ota), "app_sha256": hashlib.sha256(img).hexdigest(),
        "loader_ota_sha256": hashlib.sha256(ota).hexdigest(), "linked": linked,
        "project_reserves_pass": (98304 - ram >= 4096 and 344064 - pool >= 8192),
    }
    if min(result["flash_free"], result["ram_free"], result["pool_free"]) < 0:
        raise RuntimeError("region overflow")
    print(json.dumps(result, indent=2))
    (build.OUT / "resonant-sky-reference.json").write_text(json.dumps(result, indent=2) + "\n")
    if list(build.OUT.rglob("*.fwsc")):
        raise RuntimeError("unexpected package generation")
    if not result["project_reserves_pass"]:
        print("::warning::Untouched reference below project reserve floor; no integration/package gate passed")
        if strict:
            raise RuntimeError("project reserve floor violated")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("reference", type=Path)
    parser.add_argument("--require-project-reserves", action="store_true")
    parser.add_argument("--storage-pool-variant", action="store_true")
    parser.add_argument("--resonator-profile", action="store_true")
    parser.add_argument("--sky-profile", action="store_true")
    parser.add_argument("--master-reverb", action="store_true")
    parser.add_argument("--drums", action="store_true")
    parser.add_argument("--orbiter", action="store_true")
    parser.add_argument('--stage6', action='store_true')
    parser.add_argument('--presets', action='store_true')
    parser.add_argument('--design-fx', action='store_true')
    parser.add_argument('--native-mod', action='store_true')
    parser.add_argument('--mod-store', action='store_true')
    parser.add_argument('--mod-panel', action='store_true')
    parser.add_argument('--env-source', action='store_true')
    parser.add_argument('--lfo-sync', action='store_true')
    parser.add_argument('--midi-keys', action='store_true')
    parser.add_argument('--rotary-panel', action='store_true')
    parser.add_argument('--panel-banks',action='store_true')
    parser.add_argument('--fx-panel',action='store_true')
    parser.add_argument('--reverb-space',action='store_true')
    parser.add_argument('--wet-dry',action='store_true')
    parser.add_argument('--boot-identity',action='store_true')
    parser.add_argument('--visual-depth',action='store_true')
    args = parser.parse_args()
    run(args.reference.resolve(), args.require_project_reserves, args.storage_pool_variant, args.resonator_profile, args.sky_profile, args.master_reverb, args.drums, args.orbiter,args.stage6,args.presets,args.design_fx,args.native_mod,args.mod_store,args.mod_panel,args.env_source,args.lfo_sync,args.midi_keys,args.rotary_panel,args.panel_banks,args.fx_panel,args.reverb_space,args.wet_dry,args.boot_identity,args.visual_depth)






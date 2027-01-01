#!/usr/bin/env python3
"""Package only the previously verified native Stage 13J recall stability."""
import hashlib
import json
from pathlib import Path
import struct
import sys

NAME = "RESONANT-SKY-stage13J.fwsc"
PRODUCT = "FM-1_902"
APP_SHA = "b1c8624dca60f6500b82c3a7b4eab4400d3a69d33b11d84e2bcb5ec2df6c0108"
OTA_SHA = "42ac572eb07b1989294bf58abadba442a41c1e7a84fadde6a241f18b68207aa4"

def sha(data):
    return hashlib.sha256(data).hexdigest()

def require(ok, message):
    if not ok:
        raise RuntimeError(message)

def main(root):
    out = root / "build"
    panel = json.loads((out / "stage12e/panel.json").read_text())
    effects = json.loads((out / "stage12f/effects.json").read_text())
    base = json.loads((out / "stage12o/fixed-y.json").read_text())
    p = json.loads((out / "stage12p/layout.json").read_text())
    q = json.loads((out / "stage12q/layout.json").read_text())
    r = json.loads((out / "stage12r/layout.json").read_text())
    report = json.loads((out / "stage13a/presets.json").read_text())
    storage = json.loads((out / "stage13a/storage.json").read_text())
    factory = json.loads((out / "stage13a/factory.json").read_text())
    routing = json.loads((out / "stage12d/routing.json").read_text())
    app = (out / "app.bin").read_bytes()
    ota = (out / "loader/ota.bin").read_bytes()
    require(not list(out.rglob("*.fwsc")), "unexpected preexisting package")
    require(all(panel[k] for k in ("r1_exact", "r2_exact", "shared_dials_pixel_exact")) and panel["app_sha256"] == "ed548ad33ab4c0678954f8992cba843d152bc5d21806b358c24ebeb16e9c6ec7", "matched panel/audio gate")
    require(all(effects[k] for k in ("r1_exact", "formant2_exact", "dry_distinct", "master_modes_distinct", "migration")), "effects gate")
    require(routing["route_slots"] == 28 and routing["route_save"] and routing["v6_migration"] and routing["standard_r2"], "four-route/preset gate")
    require(routing["app_sha256"] == "91f259b3358f67c27a1080a60efc749c4c7aa16eed65a6628d32304760ebffd9", "Stage 12D baseline mismatch")
    require(all(base[k] for k in ("fixed_y","bipolar","smooth","x_independent","default_stream_exact","unpatched_audio_exact","five_banks","preset_migration")), "Stage 12O behavior gate")
    require(p["audio_exact"] and p["screens"] == 9 and p["app_sha256"] == "db2eb3fa7cb50a18de9380a3676d51af57d7eac35ced05ecd985c929ac0cbfe0", "Stage 12P layout/audio gate")
    require(q["audio_exact"] and q["all_modes_scales_fit"] and q["app_sha256"] == "837a585f9d6c03a974aa7ff1c00c268dc2eb83f8b959cb7c6bab56c94b4685a3", "Stage 12Q compact layout gate")
    require(all(r[k] for k in ("audio_exact","signed_readout","encoder_endpoints","all_101_values")) and r["screens"] == 5, "Stage 12R readout gate")
    require(base["app_sha256"] == "71cd7c8cd4420d0dacfba579b4b15ae26276ef16b9962418f66fbf2b09f5343e", "Stage 12O baseline mismatch")
    require(report["ram_free"] == 4164 and report["pool_free"] == 8668, "reserve drift")
    require(report["factory"] == 64 and report["user"] == 16 and report["recall_read_only"] and report["global_preset"], "preset verification gate")
    require(storage["objects"] == 8 and storage["potential_user_slots"] == 16 and storage["legacy_addresses_preserved"], "storage verification gate")
    require(factory["record_size"] == 1184 and len(factory["names"]) == len(set(factory["hashes"])) == 64, "factory bank verification gate")
    require(len(report["family_audio_peaks"]) == 8 and min(report["family_audio_peaks"].values()) > 10, "family audio verification gate")
    perf = json.loads((out / "stage13b/verification.json").read_text())
    qa = json.loads((out / "stage13c/audio-qa.json").read_text())
    require(perf["factory_drum_ready"] == 64 and perf["drums_default_off"] == 55 and perf["drums_default_on"] == 9 and perf["keyboard_focus"] and perf["preset_banner_ms"] == 2000 and perf["user_abi_unchanged"], "performance gate")
    require(qa["factory_count"] == qa["rendered_count"] == 64 and qa["all_audible"] and qa["clipping_samples"] == 0 and not qa["qa_problems"], "all-preset audio gate")
    require(perf["app_sha256"] == qa["app_sha256"] == "05c39507f1d6329c4b9d7df74b43a2f1f858bfe98610443b3ca4c29a10f951a8", "Stage 13C baseline mismatch")
    mixer = json.loads((out / "stage13d/verification.json").read_text())
    require(all(mixer[k] for k in ("audio_exact","all_pages_play","mixer","source_routing","context_edit","save_abi_unchanged")), "Stage 13D behavior gate")
    require(mixer["app_sha256"] == "34fe857a732492a0b373e4c8bf0ef784d7745fa632c757ea684910eb1872af73", "Stage 13D baseline mismatch")
    require(mixer["ram_free"] == 4164 and mixer["pool_free"] == 8668 and mixer["flash_free"] == 161560, "Stage 13D reserve drift")
    require(perf["ram_free"] == qa["ram_free"] == 4164 and perf["pool_free"] == qa["pool_free"] == 8668 and perf["flash_free"] == qa["flash_free"] == 162244, "final reserve drift")
    report.update(perf, factory_count=64, rendered_count=64, clipping_samples=0, all_audible=True)
    report.update(mixer)
    pitch = json.loads((out / "stage13e/verification.json").read_text())
    require(pitch["changed"] == 30 and pitch["pitch_counts"]["0"] == 31 and pitch["factory_count"] == 64 and pitch["user_count"] == 16 and pitch["transport_preserved"] and pitch["user_abi_unchanged"] and pitch["all_audible"] and pitch["clipping_samples"] == 0, "Stage 13E pitch/transport gate")
    require(pitch["app_sha256"] == "7f634f27153cb535976a94ec2acbf713240aa404c46d87a73a044e88fadd072f" and pitch["ram_free"] == 4164 and pitch["pool_free"] == 8668 and pitch["flash_free"] == 161544, "Stage 13E baseline mismatch")
    shortcuts = json.loads((out / "stage13f/verification.json").read_text())
    require(shortcuts["lfo_hold_ms"] == 450 and shortcuts["master_fx_banks"] == 2 and all(shortcuts[k] for k in ("oct_plus_freeze","edit_mixer","all_pages_play","audio_exact","presets_unchanged","user_abi_unchanged")), "Stage 13F shortcuts and banks gate")
    require(shortcuts["ram_free"] == 4148 and shortcuts["pool_free"] == 8668 and shortcuts["flash_free"] == 160144, "Stage 13F reserve drift")
    require(shortcuts["app_sha256"] == "03865db6df33880423cab58f4b2b4c2512815cd4987e47731bb5ea54db989b70", "Stage 13F baseline mismatch")
    report.update(pitch_counts=pitch["pitch_counts"], changed=pitch["changed"], transport_preserved=True)
    report.update(shortcuts)
    live = json.loads((out / "stage13g/verification.json").read_text())
    require(live["home_hold_ms"] == 450 and live["home_cycle"] == ["R1","R2","Drums","Living Sky"] and all(live[k] for k in ("routing_in_glo","scale_guide","live_modulation","base_values_unchanged","audio_exact","user_abi_unchanged")), "Stage 13G behavior gate")
    require(live["ram_free"] == 4100 and live["pool_free"] == 8668 and live["flash_free"] == 157928, "Stage 13G reserve drift")
    require(live["app_sha256"] == "ed1b26bfaaf345dd072d55645014a25389d6f03baf43c6bd8f1014588c7b19af", "Stage 13G baseline hash drift")
    report.update(live)
    h = json.loads((out / "stage13h/verification.json").read_text())
    require(h["app_sha256"] == "0bce753f018a7daf0eb28f874661100ed292d7693c78ed7a979278f7af187e87" and h["effects"] == ["REVERB","CHORUS","OVERDRIVE"] and h["independent_r2_sources"] and h["overdrive_presets"] == 13 and h["factory_rendered"] == 64, "Stage 13H effects/routing gate")
    i = json.loads((out / "stage13i/verification.json").read_text())
    require(i["replaced"]==30 and i["retained_exact"]==34 and i["collections"]=={"Gritty":10,"Groove":10,"Synthwave":10} and i["rendered"]==i["unique_pcm"]==64 and i["all_audible"] and i["clipping_samples"]==0 and i["user_abi_unchanged"], "Stage 13I factory bank gate")
    require(i["ram_free"]==4100 and i["pool_free"]==8692 and i["flash_free"]==158688, "Stage 13I reserve drift")
    require(i["app_sha256"] == "4d4668ff1327ec68324aba45c7c728beb71ed97327de36e3ee4be6915541aa0c", "Stage 13I baseline mismatch")
    j = json.loads((out / "stage13j/verification.json").read_text())
    require(j["recall_interrupts"] == 191 and j["mode_interrupts"] == 12 and all(j[k] for k in ("factory_records_unchanged","transport_preserved","spectral_phase_wrap")) and j["clipping_samples"] == 0 and j["audio_peak"] >= 40, "Stage 13J stress gate")
    require(j["ram_free"] == 4100 and j["pool_free"] == 8692 and j["flash_free"] == 158752, "Stage 13J reserve drift")
    require(sha(app)==j["app_sha256"]==APP_SHA, "app hash differs from tested target")
    report.update(h);report.update(i);report.update(j)
    require(sha(ota) == OTA_SHA, "loader hash differs from tested target")
    require(len(app) == 422812 and report["flash_free"] == 158752, "flash/app size drift")
    report.update(source="299d836d015a7b2195e116bcd46b1eea637f4f0d", app_bytes=len(app),
                  app_slot=581564, loader_ota_bytes=len(ota), loader_ota_sha256=sha(ota),
                  project_reserves_pass=True, route_slots=28, route_save=True, v6_migration=True)
    sys.path.insert(0, str(root / "tools"))
    import fm1pkg_make as pkg
    flash = pkg.flash_image(app, pkg.KEY)
    raw = pkg.ufw(flash, ota, PRODUCT)
    # Parse the native package, check marker identity, header/table/data CRCs,
    # and decode the app from the extracted flash payload.
    identity = "".join(chr((raw[i*48+47]-i-1)&255) for i in range(20) if raw[i*48+47] != 0x7d)
    require(identity == PRODUCT, "product marker mismatch")
    logical = b"".join(raw[i*48:i*48+47] for i in range(20)) + raw[960:]
    hdr = bytearray(logical[:64])
    pkg.enc(hdr, 0, 64)
    hcrc, tcrc, total, count = struct.unpack_from("<HHIH", hdr)
    require(hcrc == pkg.crc16(hdr[2:]) and total == len(logical) and count == 2, "header invalid")
    table = logical[64:64+80*count]
    require(tcrc == pkg.crc16(table), "table CRC")
    for i, (name, expected, typ) in enumerate((("flash.bin", flash, 0), ("ota.bin", ota, 100))):
        e = bytearray(table[i*80:(i+1)*80])
        pkg.enc(e, 0, 80)
        t, idx, crc, _, off, size, _ = struct.unpack_from("<HHHHIII", e)
        data = logical[off:off+size]
        require(t == typ and idx == i and e[64:].split(b"\0")[0].decode() == name, "entry identity")
        require(data == expected and pkg.crc16(data) == crc, "entry payload or CRC")
    app_region = bytearray(flash[0x4000:0x4000+0x120+pkg.APP_SLOT])
    pkg.sfc(app_region, 0, len(app_region), 0, pkg.KEY)
    require(bytes(app_region[0x120:0x120+len(app)]) == app, "decoded app mismatch")
    require(bytes(app_region[0x120+len(app):]) == b"\xff"*report["flash_free"], "flash padding mismatch")
    dest = out / NAME
    dest.write_bytes(raw)
    require(len(raw) == 610152, "container size drift")
    checksum = sha(dest.read_bytes())
    (out / "SHA256SUMS").write_text(f"{checksum}  {NAME}\n")
    report.update(package=NAME, product=PRODUCT, package_bytes=len(raw), package_sha256=checksum,
                  package_crc_checks=True, decoded_app_matches=True)
    (out / "package-verification.json").write_text(json.dumps(report, indent=2)+"\n")
    print(json.dumps(report, indent=2))

if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve())

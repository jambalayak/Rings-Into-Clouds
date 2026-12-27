#!/usr/bin/env python3
"""Package only the previously verified Locus Sky stage-two variant."""
import hashlib
import json
from pathlib import Path
import struct
import sys
from sky_profile import verify

NAME = "RESONANT-SKY-Sky-stage2.fwsc"
PRODUCT = "FM-1_902"
APP_SHA = "94e17c369c0d10b73febc83ffc5a207be16992a052abb1d51327ebd6136cad3a"
OTA_SHA = "42ac572eb07b1989294bf58abadba442a41c1e7a84fadde6a241f18b68207aa4"

def sha(data):
    return hashlib.sha256(data).hexdigest()

def require(ok, message):
    if not ok:
        raise RuntimeError(message)

def main(root):
    verify(root)
    out = root / "build"
    report = json.loads((out / "resonant-sky-reference.json").read_text())
    app = (out / "app.bin").read_bytes()
    ota = (out / "loader/ota.bin").read_bytes()
    require(report["sky_profile"] and report["resonator_profile"] and report["storage_pool_variant"] and report["project_reserves_pass"], "profile/reserve gate")
    require(sha((out/"app.sym").read_bytes()) == "f649bcc45cb47b4edcac3d9507fddb0b7ab5bde81b36eb9f92a4654b982efbc9", "linked symbol table differs from accepted baseline")
    require(report["ram_free"] == 7420 and report["pool_free"] == 19336, "reserve drift")
    require(sha(app) == report["app_sha256"] == APP_SHA, "app hash differs from tested target")
    require(sha(ota) == report["loader_ota_sha256"] == OTA_SHA, "loader hash differs from tested target")
    require(report["flash_free"] == 393484 and len(app) == 188080, "flash/app size drift")
    require(sha((out/"rs-traces/resonator-regression.json").read_bytes()) == "7fefb85c6519ea8a3b031f10bbd1d41928edac03ac04ea3c6474c7a4ce451581", "Stage 1 regression drift")
    require(sha((out/"rs-traces/sky-regression.json").read_bytes()) == "22f886c862af44c2ecbaa697ef41b29af4808d435356e413bc1530653aa8109f", "Stage 2 regression drift")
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
    dest = out / NAME
    dest.write_bytes(raw)
    checksum = sha(dest.read_bytes())
    (out / "SHA256SUMS").write_text(f"{checksum}  {NAME}\n")
    report.update(package=NAME, product=PRODUCT, package_bytes=len(raw), package_sha256=checksum,
                  package_crc_checks=True, decoded_app_matches=True)
    (out / "package-verification.json").write_text(json.dumps(report, indent=2)+"\n")
    print(json.dumps(report, indent=2))

if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve())

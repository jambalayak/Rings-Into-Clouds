#!/usr/bin/env python3
"""Package only verified Stage 13N native image, preserving prior loader."""
import hashlib,json,os,struct,subprocess,sys
from pathlib import Path
def digest(data):return hashlib.sha256(data).hexdigest()
def package_verified(root,work,verification):
    """Package only the app whose native checks and boot/pixel/PCM gates passed."""
    NAME="RESONANT-SKY-stage13N.fwsc"
    PRODUCT="FM-1_902"
    OTA_SHA="42ac572eb07b1989294bf58abadba442a41c1e7a84fadde6a241f18b68207aa4"
    sha=digest
    def require(ok,message):
        if not ok: raise RuntimeError(message)
    out=root/'build'
    final=verification['final']
    require(verification['exact_pcm_presets']==62 and verification['recalls']==192
            and verification['factory_records_preserved']==62 and verification['replaced_slots']==[55,61]
            and set(verification['drone_audio'])=={'55','61'}
            and all(v['clip_samples']==0 and v['seconds']==108 and v['stereo_difference_rms']>=3 for v in verification['drone_audio'].values()) and verification['stops_on_recall']
            and verification['same_frame_recall_wins'] and verification['empty_slot_preserves_play']
            and verification['user_slots']==16 and sum(verification['category_counts'].values())==64,
            "incomplete Stage 13N regression gate")
    require(final['ram_free']>=5956 and final['pool_free']>=10612,"native reserve gate")
    require(not list(out.rglob('*.fwsc')),"unexpected preexisting firmware")
    app=(out/'app.bin').read_bytes()
    ota=(out/'loader/ota.bin').read_bytes()
    require(sha(app)==final['app_sha256'],"app differs from verified native link")
    require(sha(ota)==OTA_SHA,"loader differs from verified Stage 13J")
    require(len(app)+final['flash_free']==581564,"application slot mismatch")
    report=dict(source=os.environ.get('GITHUB_SHA','local'),app_sha256=sha(app),
                app_bytes=len(app),loader_ota_sha256=sha(ota),
                ram_free=final['ram_free'],pool_free=final['pool_free'],flash_free=final['flash_free'],
                exact_pcm_presets=62,recalls=192,category_counts=verification['category_counts'],
                factory_records_preserved=62,replaced_slots=[55,61],drone_audio=verification['drone_audio'],user_slots=16,stops_on_recall=True)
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
    dest = work / NAME
    dest.write_bytes(raw)
    require(len(raw) == 610152, "container size drift")
    checksum = sha(dest.read_bytes())
    (work / "SHA256SUMS").write_text(f"{checksum}  {NAME}\n")
    report.update(package=NAME, product=PRODUCT, package_bytes=len(raw), package_sha256=checksum,
                  package_crc_checks=True, decoded_app_matches=True)
    (work / "package-verification.json").write_text(json.dumps(report, indent=2)+"\n")
    subprocess.run(['sha256sum','-c','SHA256SUMS'],cwd=work,check=True)
    print("PACKAGE VERIFIED",json.dumps(report),flush=True)

if __name__=='__main__':
    root=Path(sys.argv[1]).resolve();work=root/'build/stage13n'
    package_verified(root,work,json.loads((work/'verification.json').read_text()))

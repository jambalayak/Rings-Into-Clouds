#!/usr/bin/env python3
"""Package only verified Stage 13R integrated native image, preserving prior loader."""
import hashlib,json,os,struct,subprocess,sys
from pathlib import Path
def digest(data):return hashlib.sha256(data).hexdigest()
def package_verified(root,work,verification,name="RESONANT-SKY-stage13R.fwsc",minimum_ram=6020):
    """Package only the app whose native checks and boot/pixel/PCM gates passed."""
    NAME=name
    PRODUCT="FM-1_902"
    OTA_SHA="42ac572eb07b1989294bf58abadba442a41c1e7a84fadde6a241f18b68207aa4"
    sha=digest
    def require(ok,message):
        if not ok: raise RuntimeError(message)
    out=root/'build'
    q=verification['grooves']; p=verification['drums']; n=verification['safe_presets']; final=verification.get('browser',{}).get('final',p['final'])
    require(n['recalls']==192 and n['stops_on_recall'] and n['user_slots']==16 and n['exact_pcm_presets']==62,"safe recall gate")
    require(q['replaced_slots']==[38,39] and q['exact_pcm_presets']==62 and q['factory_records_preserved']==62 and q['user_slots']==16,"groove gate")
    require(p['factory_rendered']==64 and p['factory_clipped_samples']==0 and p['factory_records_unchanged'] and {55,61}<=set(p['muted_exact']),"drum gate")
    require(len(p['kit_gain'])==3 and all(4.5<=x['gain_db']<=6.3 for x in p['kit_gain']),"gain gate")
    require(len(p['full_volume_stress'])==9 and all(x['clip_samples']==0 for x in p['full_volume_stress']),"stress gate")
    require([x['slot'] for x in verification['integrated_grooves']]==[38,39] and all(x['seconds']==108 and x['clip_samples']==0 and x['stereo_difference_rms']>=3 for x in verification['integrated_grooves']),"integrated sustained playback gate")
    if 'browser' in verification:
        b=verification['browser']
        # The default remains bit-exact. Stage14D alone supplies a measured,
        # explicitly intentional DSP level change, with the same navigation gates.
        levels=verification.get('independent_levels')
        synth=verification.get('keyboard_synth')
        if synth is not None:
            require(synth['replaced_slots']==[19,24,26,30,32,42,59,63] and synth['unchanged_records']==56 and synth['exact_pcm_presets']==56 and b['exact_pcm_presets']==59 and synth['empty_sequences'] and synth['seven_categories'],"keyboard Synth preservation gate")
            rows=synth['keyboard']
            require(sorted(x['slot'] for x in rows)==synth['replaced_slots'] and len({x['sha256'] for x in rows})==8 and all(x['peak']>=40 and x['rms']>=3 and x['clip_samples']==0 and max(x['idle_rms'],x['play_rms'])<=max(2,x['rms']*0.04) for x in rows),"keyboard Synth audio gate")
        elif levels is None:
            require(b['exact_pcm_presets']==59,"exact PCM gate")
        else:
            require(levels['scope']=='independent-resonator-faders' and levels['factory_rendered']==64 and levels['factory_records_unchanged'] and levels['factory_clipped_samples']==0 and levels['new_silent_presets']==0 and levels['isolation_modes']==5 and 0<=b['exact_pcm_presets']<=64,"independent levels audio gate")
        require(b['stable_slot_ids'] and b['explicit_oct_load'] and b['edit_mixer'] and b['user_slots']==16,"browser gate")
    mixer=verification['drum_mixer']
    require(mixer['exact_pcm_presets']==59 and mixer['unchanged_records']==59 and mixer['storage_roundtrip'] and mixer['all_eight_controls'],"drum mixer regression gate")
    rows=mixer['rows']
    require({(x['kit'],x['lane']) for x in rows}=={(k,l) for k in range(4) for l in range(8)} and len(rows)==32 and all(x['muted_exact'] and x['full_rms']>3 and .42<=x['ratio']<=.58 and x['clip_samples']==0 for x in rows),"drum mixer audio gate")
    atmos=verification['atmosphere']
    require(atmos['slots']==[2,15,21,29,52] and atmos['exact_pcm_presets']==59 and atmos['unchanged_records']==59 and atmos['envelope_trigger_tests'] and atmos['kit_persistence'],"Atmosphere preset preservation and envelope gate")
    require([x['slot'] for x in atmos['playback']]==atmos['slots'] and all(x['seconds']==18 and x['clip_samples']==0 and x['rms']>=3 and x['peak']>=40 for x in atmos['playback']),"Atmosphere playback gate")
    require(minimum_ram>=6004 and final['ram_free']>=minimum_ram and final['pool_free']>=10508,"native reserve gate")
    require(not list(out.rglob('*.fwsc')),"unexpected preexisting firmware")
    app=(out/'app.bin').read_bytes()
    ota=(out/'loader/ota.bin').read_bytes()
    require(sha(app)==final['app_sha256'],"app differs from verified native link")
    require(sha(ota)==OTA_SHA,"loader differs from verified Stage 13J")
    require(len(app)+final['flash_free']==581564,"application slot mismatch")
    report=dict(source=os.environ.get('GITHUB_SHA','local'),app_sha256=sha(app),
                app_bytes=len(app),loader_ota_sha256=sha(ota),
                ram_free=final['ram_free'],pool_free=final['pool_free'],flash_free=final['flash_free'],
                safe_recall_tests=n['recalls'],user_slots=16,stops_on_recall=True,
                grooves=q['grooves'],integrated_grooves=verification['integrated_grooves'],
                drum_gain=p['drum_gain_after'],kit_gain=p['kit_gain'],
                full_volume_stress=p['full_volume_stress'],factory_clipped_samples=p['factory_clipped_samples'],
                sky_independent_routing_included=False)
    if "browser" in verification: report["preset_browser"]=verification["browser"]
    if "keyboard_synth" in verification: report["keyboard_synth"]=verification["keyboard_synth"]
    report["drum_mixer"]=mixer
    report["atmosphere"]=atmos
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
    from stage13q_grooves import wav,build_host
    root=Path(sys.argv[1]).resolve(); work=root/'build/stage13r';work.mkdir(parents=True,exist_ok=True)
    reports={key:json.loads((root/'build'/stage/'verification.json').read_text()) for key,stage in [('safe_presets','stage13n'),('grooves','stage13q'),('drums','stage13p')]}
    # Final host build contains BOTH production overlays. No simulator injection.
    build_host(root,work)
    rows=[]
    for slot in (38,39):
        v=wav(root,work,slot,7200)
        assert v['clip_samples']==0 and v['peak']>=40 and v['rms']>=3 and v['stereo_difference_rms']>=3 and max(v['window_rms'][-20:])>=3,(slot,v)
        rows.append(dict(slot=slot,seconds=108,peak=v['peak'],rms=v['rms'],clip_samples=v['clip_samples'],stereo_difference_rms=v['stereo_difference_rms'],sha256=v['sha256']))
    reports['integrated_grooves']=rows
    (work/'integration-verification.json').write_text(json.dumps(reports,indent=2)+'\n')
    package_verified(root,work,reports)

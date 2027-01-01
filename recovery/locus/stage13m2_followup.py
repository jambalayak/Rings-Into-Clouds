#!/usr/bin/env python3
"""Stage 13M2 follow-up: const mu-law table and bounded canvas candidate.

The original DSP buffer sizes, table values and pixel format are untouched.
The canvas candidate must pass native memory, exact PCM and pixel comparisons.
"""
import argparse
import hashlib
import importlib.util
import json
import os
import re
import subprocess
import struct
import sys
import wave
from pathlib import Path
from stage13a_presets import build_host, run
from compile_reference import symbol

def digest(data):
    return hashlib.sha256(data).hexdigest()

def native(root):
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py')
    build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app()
    errors,_=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check()
    assert not errors,errors
    rows=[line for line in syms.splitlines() if line.rstrip().endswith('_ZN6clouds8lut_ulawE')]
    assert len(rows)==1 and '.text' in rows[0] and int(rows[0].split()[0],16)>=0x02000000,rows
    canvas=[line for line in syms.splitlines() if line.rstrip().endswith('cv_px')]
    assert len(canvas)==1,canvas
    return dict(ram_free=98304-(symbol(syms,'_bss_end')-0x01C08000),
                pool_free=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start')),
                flash_free=build.APP_SLOT-len(img),app_sha256=digest(img),
                lut_symbol=rows[0],canvas_symbol=canvas[0])

def tap(b):
    return [f'btn {b}','frames 1',f'btn {b} up','frames 2']

def render(root,work):
    build_host(root,work)
    pcm=[];pixels={}
    wav=work/'audio.wav';ppm=work/'screen.ppm'
    for slot in range(64):
        run(root,['master 800','frames 10',f'knob PRESET {slot+1}','frames 3',
                  'btn PLAY','frames 1','btn PLAY up','key 7 down','key 11 down',
                  'key 14 down','frames 180','key 7 up','key 11 up','key 14 up',
                  'frames 180',f'wav {wav}',f'screen {ppm}'])
        with wave.open(str(wav),'rb') as w:
            pcm.append(digest(w.readframes(w.getnframes())))
        pixels[f'preset-{slot+1}']=digest(ppm.read_bytes())
        wav.unlink();ppm.unlink()
    setup=['master 800','frames 10','knob PRESET 3','frames 140']
    nav=[]
    for button,count in [('HOME',5),('FX',7),('SEQ',3),('SAVE',2),
                         ('EDIT',2),('LFO',2),('SCL',1),('GLO',3),
                         ('ARP',1),('REC',1)]:
        commands=setup[:]
        for i in range(count):
            commands+=tap(button)
            nav.append((f'{button}-{i}',commands[:]))
    for bank in range(8):
        nav.append((f'orbiter-{bank}',setup+tap('SEQ')+
                    (['knob SELECT '+str(bank),'frames 3'] if bank else [])))
    for name,commands in nav:
        run(root,commands+[f'screen {ppm}'])
        pixels[name]=digest(ppm.read_bytes());ppm.unlink()
    return pcm,pixels

def boot_probe(root,work,gfx):
    # Reuse the exact generated production RGB565 artwork, but make no
    # assumptions about how many strips the new canvas needs.
    header=root/'build/gen/fw_logo.h'
    assert header.is_file(), header
    src=work/'boot.c';exe=work/'boot'
    core=gfx[gfx.index('#define CV_MAX'):gfx.index('static int32_t cv_oy')].replace(' FW_POOL','')
    core+=gfx[gfx.index('static inline uint16_t swap16'):gfx.index('/* canvas rows')]
    start=gfx.index('static void draw_logo(void)')
    core+=gfx[start:gfx.index('\n}\n',start)+3]
    src.write_text(r'''
#include <stdint.h>
#include <assert.h>
#include <stdio.h>
#include "fw_logo.h"
#define C_BLACK 0u
static unsigned next_y, strips;
static void lcd_sync(void) {}
static void lcd_blit(unsigned x,unsigned y,unsigned w,unsigned h,const uint16_t *pixels){
    assert(x==0&&y==next_y&&w==240&&h>0&&y+h<=240);
    for(unsigned i=0;i<w*h;i++){
        uint16_t v=FW_LOGO_PAL[FW_LOGO_PX[y*w+i]];
        assert(pixels[i]==(uint16_t)((v>>8)|(v<<8)));
    }
    ++strips;next_y+=h;
}
'''+core+r'''
int main(void){
    assert(FW_LOGO==1&&FW_LOGO_W==240&&FW_LOGO_H==240);
    draw_logo();assert(next_y==240);
    printf("boot strips=%u, all 57600 pixels exact\n",strips);
}
''')
    subprocess.run([os.environ.get('CC','clang'),'-std=c11','-O2','-fsanitize=address,undefined','-fno-sanitize-recover=all','-I',str(header.parent),str(src),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)

def package_verified(root,work,verification):
    """Package only the app whose native checks and boot/pixel/PCM gates passed."""
    NAME="RESONANT-SKY-stage13M2.fwsc"
    PRODUCT="FM-1_902"
    OTA_SHA="42ac572eb07b1989294bf58abadba442a41c1e7a84fadde6a241f18b68207aa4"
    sha=digest
    def require(ok,message):
        if not ok: raise RuntimeError(message)
    out=root/'build'
    final=verification['final']
    require(verification['exact_pcm_presets']==64 and verification['exact_screen_count']==99
            and verification['boot_pixels_exact']==57600,"incomplete regression gate")
    require(final['ram_free']>=6020 and final['pool_free']>=8692,"native reserve gate")
    require(not list(out.rglob('*.fwsc')),"unexpected preexisting firmware")
    app=(out/'app.bin').read_bytes()
    ota=(out/'loader/ota.bin').read_bytes()
    require(sha(app)==final['app_sha256'],"app differs from verified native link")
    require(sha(ota)==OTA_SHA,"loader differs from verified Stage 13J")
    require(len(app)+final['flash_free']==581564,"application slot mismatch")
    report=dict(source=os.environ.get('GITHUB_SHA','local'),app_sha256=sha(app),
                app_bytes=len(app),loader_ota_sha256=sha(ota),
                ram_free=final['ram_free'],pool_free=final['pool_free'],flash_free=final['flash_free'],
                exact_pcm_presets=64,exact_screen_count=99,boot_pixels_exact=57600,
                canvas_rows=verification['canvas_rows'],canvas_pool_saved=verification['canvas_pool_saved'],
                lut_ram_saved=verification['lut_ram_saved'])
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

def verify_candidates(root,work):
    # All actual audio output is still checked against the original Stage 13M2 hashes.
    # Timing counters are synthetic only for the host pixel test and never in native code.
    base=json.loads((root/'build/stage13m2/verification.json').read_text())
    # Capture screens with the already verified 124-row canvas.
    before,screen_before=render(root,work)
    assert before==base['pcm_sha256'],'wrong Stage 13M2 audio baseline'
    dsp=root/'third_party/eurorack/clouds/dsp'
    for filename in ['mu_law.h','mu_law.cc']:
        p=dsp/filename;s=p.read_text()
        old='int16_t lut_ulaw[256]'
        assert s.count(old)==1 and 'const '+old not in s,filename
        p.write_text(s.replace(old,'const '+old))
    lut=native(root)
    assert lut['ram_free']>=base['ram_free']+512 and lut['pool_free']>=base['pool_free'],lut
    # Prove LUT audio and screen output separately before touching the canvas.
    lookup_pcm,lookup_screens=render(root,work)
    assert before==lookup_pcm,'Sky lookup PCM changed'
    assert screen_before==lookup_screens,('Sky lookup screen changed',[k for k in screen_before if screen_before[k]!=lookup_screens[k]])
    lookup_report=dict(native=lut,ram_saved=lut['ram_free']-base['ram_free'],
                       exact_pcm_presets=64,exact_screen_count=len(lookup_screens))
    (work/'lookup-verification.json').write_text(json.dumps(lookup_report,indent=2)+'\n')
    print('SKY LOOKUP VERIFIED',json.dumps(lookup_report),flush=True)
    gfx=root/'firmware/sys/gfx.c';original=gfx.read_text()
    old='#define CV_MAX (240u * 124u)'
    assert original.count(old)==1
    # Record all actual final-source canvas callers and direct accesses.
    # CI found a 240x120 panel. Never choose fewer than 120 rows.
    # If another literal caller is larger, automatically retain more capacity.
    calls=[];literal_calls=[]
    for folder in [root/'firmware/apps/locus',root/'firmware/sys']:
        for path in sorted(folder.rglob('*')):
            if path.suffix not in {'.c','.h','.inc','.cc','.cpp'} or not path.is_file():continue
            for i,line in enumerate(path.read_text(errors='replace').splitlines(),1):
                if re.search(r'\b(?:cv_begin|cv_px|ui_fb)\b',line):
                    calls.append(f'{path.relative_to(root)}:{i}: {line.strip()}')
                    for w,h in re.findall(r'cv_begin\(\s*(\d+)u?\s*,\s*(\d+)u?\s*,',line):
                        literal_calls.append((int(w)*int(h),str(path.relative_to(root)),i,int(w),int(h)))
    (work/'canvas-callers.txt').write_text('\n'.join(calls)+'\n')
    assert literal_calls
    largest=max(literal_calls)
    rows=max(120,(largest[0]+239)//240)
    assert rows<=124,('pre-existing canvas truncation',largest)
    expected_saved=(124-rows)*240*2
    print('CANVAS AUDIT',json.dumps(dict(rows=rows,largest_literal=largest,expected_pool_saved=expected_saved)),flush=True)
    candidate=original.replace(old,f'#define CV_MAX (240u * {rows}u)').replace('/* the graph strip is 240 x 124 */',f'/* {rows} rows; preserve all audited canvas dimensions */')
    # Trap any truncation during the ASan/UBSan host runs, not just visual diffs.
    guard='    if (w * h > CV_MAX)\n        h = CV_MAX / w;'
    assert candidate.count(guard)==1
    gfx.write_text('#include <assert.h>\n'+candidate.replace(guard,'    assert(w && h && w * h <= CV_MAX);\n'+guard))
    try:
        after,screen_after=render(root,work)
        assert before==after,[i for i in range(64) if before[i]!=after[i]]
        assert screen_before==screen_after,[k for k in screen_before if screen_before[k]!=screen_after[k]]
        subprocess.run([sys.executable,'tools/sim.py'],cwd=root,check=True)
        subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    except BaseException:
        gfx.write_text(original)
        raise
    else:
        gfx.write_text(candidate)
    boot_probe(root,work,candidate)
    final=native(root)
    assert final['ram_free']>=lut['ram_free'] and final['pool_free']>=lut['pool_free']+expected_saved,final
    assert final['flash_free']>=base['flash_free']-1024,final
    report=dict(baseline_ram=base['ram_free'],baseline_pool=base['pool_free'],lut=lut,final=final,
                lut_ram_saved=lut['ram_free']-base['ram_free'],canvas_pool_saved=final['pool_free']-lut['pool_free'],
                exact_pcm_presets=64,exact_screen_count=len(screen_after),boot_pixels_exact=57600,
                canvas_rows=rows,largest_literal_canvas=largest,canvas_callers=len(calls),host_diagnostic_clock='deterministic test only',pcm_sha256=after,screen_sha256=screen_after)
    (work/'verification.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps({k:v for k,v in report.items() if not k.endswith('sha256')},indent=2),flush=True)
    return report

def main(root):
    work=root/'build/stage13m2-followup';work.mkdir(parents=True,exist_ok=True)
    # Global diagnostic pages show CPU-measured ticks. The original host clock
    # reads clock(), so identical input and pixels except timing counters can
    # fail depending on runner scheduling. Fix only the simulator's tick stub.
    host=root/'host/sim.c';source=host.read_text()
    old='uint32_t fw_ticks(void) { return (uint32_t)((uint64_t)clock() * 24000000u / CLOCKS_PER_SEC); }'
    new='uint32_t fw_ticks(void) { static uint32_t tick; tick += 24u; return tick; }'
    assert source.count(old)==1,'unexpected host tick implementation'
    host.write_text(source.replace(old,new))
    try:
        report=verify_candidates(root,work)
    finally:
        host.write_text(source)
    # Verify the uninstrumented host still produces exactly the original audio.
    pcm,_=render(root,work)
    assert pcm==report['pcm_sha256'],'real host diagnostic clock changed audio'
    assert host.read_text()==source
    # Linking the native app again pins the package to the real firmware build.
    final=native(root)
    assert final==report['final'],('native re-link drift',final,report['final'])
    package_verified(root,work,report)

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())

#!/usr/bin/env python3
"""Move immutable chord tables to read-only storage; verify exact host PCM."""
import argparse, hashlib, importlib.util, json, re, subprocess, sys, wave
from pathlib import Path
from stage13a_presets import build_host, run
from compile_reference import symbol

def main(root):
    work=root/'build/stage13m2';work.mkdir(parents=True,exist_ok=True)
    base=json.loads((root/'build/stage13j/verification.json').read_text())
    def render():
        build_host(root,work)
        hashes=[]
        for slot in range(64):
            path=work/'audio.wav'
            run(root,['master 800','frames 10',f'knob PRESET {slot+1}','frames 3','btn PLAY','frames 1','btn PLAY up','key 7 down','key 11 down','key 14 down','frames 180','key 7 up','key 11 up','key 14 up','frames 180',f'wav {path}'])
            with wave.open(str(path),'rb') as w:
                hashes.append(hashlib.sha256(w.readframes(w.getnframes())).hexdigest())
            path.unlink()
        return hashes
    before=render()
    p=root/'third_party/eurorack/rings/dsp/part.cc'
    s=p.read_text();old='float chords[kMaxPolyphony][11][8] = {'
    assert s.count(old)==2
    p.write_text(s.replace(old,'const '+old))
    after=render()
    assert before==after, [i for i in range(64) if before[i]!=after[i]]
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py')
    build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app()
    errors,_=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000)
    pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'))
    assert ram>=base['ram_free']+1408 and pool>=base['pool_free'],(ram,pool)
    report=dict(ram_free=ram,pool_free=pool,ram_saved=ram-base['ram_free'],flash_free=build.APP_SLOT-len(img),exact_pcm_presets=64,pcm_sha256=after)
    (work/'verification.json').write_text(json.dumps(report,indent=2)+'\n')
    print(report)
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())

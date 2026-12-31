#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Render all factory patches using the actual firmware host engine.
No psychoacoustic claim: measure signal, peak, headroom and sustained activity.
The 13B native build is the final target; this step adds no target code.
"""
import argparse, array, hashlib, json, math, sys, wave
from pathlib import Path
from stage13a_presets import run

def stats(path):
    with wave.open(str(path),'rb') as f:
        assert f.getnchannels()==2 and f.getsampwidth()==2
        rate=f.getframerate();x=array.array('h',f.readframes(f.getnframes()))
    if sys.byteorder!='little':x.byteswap()
    # Remove the simulator's initial selection/navigation silence, not the
    # musical silence within a patch. Assess early and late energy separately.
    x=x[rate*2//2:]
    peak=max(abs(v) for v in x)
    rms=math.sqrt(sum(v*v for v in x)/len(x))
    clipping=sum(v in (-32768,32767) for v in x)
    half=rate # half-second stereo windows
    rms_windows=[]
    for i in range(0,len(x)-half+1,half):
        a=x[i:i+half];rms_windows.append(round(math.sqrt(sum(v*v for v in a)/len(a)),2))
    silence=sum(v<4 for v in rms_windows)
    dc=sum(x)/len(x)
    return dict(peak=peak,rms=round(rms,2),peak_dbfs=round(20*math.log10(max(1,peak)/32768),2),
                rms_dbfs=round(20*math.log10(max(1,rms)/32768),2),clip_samples=clipping,
                quiet_windows=silence,windows=len(rms_windows),dc=round(dc,3),
                window_rms=rms_windows)

def main(root):
    out=root/'build/stage13c';out.mkdir(parents=True,exist_ok=True)
    previous=json.loads((root/'build/stage13b/verification.json').read_text())
    assert previous['factory_drum_ready']==64 and previous['user_abi_unchanged']
    names=json.loads((root/'build/stage13a/factory.json').read_text())['names'];assert len(names)==64
    report=[]
    listening={0,1,4,7,10,12,14,15,19,33,39,41,46,49,53,58,62}
    def tap(b):return [f'btn {b}','frames 1',f'btn {b} up','frames 2']
    for i,name in enumerate(names):
        p=out/f'{i+1:02d}.wav'
        lines=['master 800','frames 10',f'knob PRESET {i+1}','frames 3']
        if 41<=i<=48:
            third=10 if i in (43,45) else 11
            lines+=['key 7 down',f'key {third} down','key 14 down','frames 600','key 7 up',f'key {third} up','key 14 up','frames 140']
        else:
            lines+=tap('PLAY')+['frames 650']+tap('PLAY')+['frames 90']
        run(root,lines+[f'wav {p}'])
        s=stats(p);s.update(slot=i+1,name=name,mode='held keys' if 41<=i<=48 else 'PLAY')
        report.append(s)
        print(f"{i+1:02d} {name:20s} peak {s['peak']:5d} RMS {s['rms']:9.2f} clipping {s['clip_samples']} quiet {s['quiet_windows']}/{s['windows']}",flush=True)
        if i not in listening:p.unlink()
    # Every sound must produce signal and no sample may saturate. Do not
    # normalize away intended dynamic differences or reject deliberate rests.
    problems=[{'slot':s['slot'],'name':s['name'],'peak':s['peak'],'rms':s['rms'],'clip_samples':s['clip_samples']}
              for s in report if s['peak']<40 or s['rms']<3 or s['clip_samples']]
    result=dict(factory_count=64,rendered_count=len(report),all_audible=all(s['peak']>=40 and s['rms']>=3 for s in report),
                 clipping_samples=sum(s['clip_samples'] for s in report),
                 app_sha256=previous['app_sha256'],ram_free=previous['ram_free'],pool_free=previous['pool_free'],
                 flash_free=previous['flash_free'],qa_problems=problems,presets=report)
    (out/'audio-qa.json').write_text(json.dumps(result,indent=2)+'\n')
    assert not problems,problems
    assert hashlib.sha256((root/'build/app.bin').read_bytes()).hexdigest()==previous['app_sha256']
    assert not list((root/'build').rglob('*.fwsc'))
    print('STAGE13C PASS all 64 renders, no clipping, final native hash and memory reserves')

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())

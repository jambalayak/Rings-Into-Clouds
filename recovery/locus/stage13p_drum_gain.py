#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 13P: increase native drum mix gain by 6 dB, preserve safety guard.

Independent of Stage 13O routing. Validate before packaging or combining.
No patch records, generator state, other tracks, or DSP allocation changes.
"""
import argparse,hashlib,json,math,subprocess,sys,wave
from pathlib import Path
from stage13a_presets import build_host,run
from stage13c_factory_qa import stats
from stage13m2_followup import native

OLD='drum=MasterReverb::Guard(drum_pcm[i]*(0.25f/32768.f)*drum_level);'
NEW='drum=MasterReverb::Guard(drum_pcm[i]*(0.50f/32768.f)*drum_level);'
HOST=r'''
    if(str_eq(cmd,"stage13pvolumes")){
        for(int i=0;i<64;i++){
            project_slot=i;if(!project_load_slot())abort();
            printf("STAGE13PVOLUME %d %d\n",i+1,le_drum_volume);
        }
    }
    if(str_eq(cmd,"stage13pkit")){
        ls_param[LS_PLAY]=0;le_drum_kit=atoi(a);le_drum_volume=1000;
        le_param[LP_RES_OUT]=0;le_r2_set(LE_R2_VOLUME,0);
        le_sky_enabled=0;le_master_mix=0;le_master_amount=0;le_drum_send=0;
        le_mfx_set(0,0);
    }
    if(str_eq(cmd,"stage13phit"))le_drum_hit(atoi(a),atoi(b));
    if(str_eq(cmd,"stage13pmax"))le_drum_volume=1000;
'''
def tap(b):return [f'btn {b}','frames 1',f'btn {b} up','frames 2']

def measure(root,work,lines):
    path=work/'render.wav'
    run(root,lines+[f'wav {path}'])
    v=stats(path)
    with wave.open(str(path),'rb') as w:
        v['sha256']=hashlib.sha256(w.readframes(w.getnframes())).hexdigest()
    path.unlink()
    return v

def summarize(v):
    return {k:v[k] for k in ('peak','rms','clip_samples','sha256')}

def factory(root,work):
    rows=[]
    for slot in range(1,65):
        lines=['master 800','frames 10',f'knob PRESET {slot}','frames 3']
        lines+=tap('PLAY')+['key 7 down','key 11 down','key 14 down','frames 180',
                            'key 7 up','key 11 up','key 14 up','frames 470']+tap('PLAY')+['frames 150']
        v=measure(root,work,lines)
        rows.append(summarize(v))
        print('factory',slot,'peak',v['peak'],'rms',v['rms'],'clipped',v['clip_samples'],flush=True)
    return rows

def kit_probe(root,work):
    rows=[]
    for kit in range(3):
        lines=['master 800','frames 20',f'stage13pkit {kit}','frames 20']
        for step in range(24):
            if step%4==0:lines+=['stage13phit 0 110']
            if step%4==2:lines+=['stage13phit 1 110','stage13phit 2 100']
            lines+=['stage13phit 3 90','frames 8']
        lines+=['frames 60']
        rows.append(summarize(measure(root,work,lines)))
    return rows

def stress(root,work):
    rows=[]
    # Dense, varied factory grooves at maximum drum level, not merely a
    # muted-resonator lab fixture. 30 s plus tail for each.
    for slot in (5,22,26,38,39,49,51,56,62):
        lines=['master 1000','frames 10',f'knob PRESET {slot}','frames 3','stage13pmax']
        lines+=tap('PLAY')+['frames 2000']+tap('PLAY')+['frames 150']
        v=measure(root,work,lines)
        assert v['clip_samples']==0 and v['peak']>=40 and v['rms']>=3,(slot,v)
        rows.append(dict(slot=slot,**summarize(v)))
    return rows

def main(root):
    work=root/'build/stage13p';work.mkdir(parents=True,exist_ok=True)
    baseline=json.loads((root/'build/stage13n/verification.json').read_text())
    assert baseline['recalls']==192 and baseline['exact_pcm_presets']==62
    engine=root/'firmware/apps/locus/locus_engine.cc'
    source=engine.read_text()
    assert source.count(OLD)==1 and NEW not in source
    host=root/'host/sim.c';original=host.read_text()
    anchor='    if (str_eq(cmd, "rdeja"))'
    assert original.count(anchor)==1
    host.write_text(original.replace(anchor,HOST+anchor))
    try:
        build_host(root,work)
        out=run(root,['stage13pvolumes']).stdout
        volumes={int(p[1]):int(p[2]) for line in out.splitlines()
                 if line.startswith('STAGE13PVOLUME ') for p in [line.split()]}
        assert len(volumes)==64
        pre=kit_probe(root,work);before=factory(root,work)
        engine.write_text(source.replace(OLD,NEW))
        build_host(root,work)
        post=kit_probe(root,work);after=factory(root,work)
        max_mix=stress(root,work)
    finally:
        host.write_text(original)
    assert len(before)==len(after)==64
    changed=[i+1 for i,(a,b) in enumerate(zip(before,after)) if a['sha256']!=b['sha256']]
    muted=[i for i in volumes if volumes[i]==0]
    assert muted and changed and not set(muted)&set(changed),(muted,changed)
    assert all(x['clip_samples']==0 and x['peak']>=40 and x['rms']>=3 for x in after)
    gains=[]
    for kit,(a,b) in enumerate(zip(pre,post)):
        gain=20*math.log10(b['rms']/a['rms'])
        assert 4.5<=gain<=6.3 and b['clip_samples']==0,(kit,gain,b)
        gains.append(dict(kit=kit,gain_db=round(gain,2),before=a,after=b))
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    final=native(root)
    assert final['ram_free']>=baseline['final']['ram_free'] and final['pool_free']>=baseline['final']['pool_free'],final
    assert engine.read_text()==source.replace(OLD,NEW)
    report=dict(baseline=baseline['final'],final=final,drum_gain_before=0.25,drum_gain_after=0.50,
        factory_rendered=64,factory_pcm_changed=changed,muted_exact=muted,kit_gain=gains,
        factory_peak=max(x['peak'] for x in after),factory_clipped_samples=sum(x['clip_samples'] for x in after),
        full_volume_stress=max_mix,factory_records_unchanged=True,sky_routing_not_included=True)
    (work/'verification.json').write_text(json.dumps(report,indent=2)+'\n')
    print('STAGE13P VERIFIED',json.dumps(report),flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())

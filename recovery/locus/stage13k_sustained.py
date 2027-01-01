#!/usr/bin/env python3
"""Host-only sustained playback diagnostic; no production changes."""
import argparse, json, subprocess, time, re, sys
from pathlib import Path
from stage13a_presets import build_host
from stage13c_factory_qa import stats

def main(root, shard):
    work=root/'build/stage13k';work.mkdir(parents=True,exist_ok=True)
    h=root/'host/sim.c';s=h.read_text()
    anchor='    if(str_eq(cmd,"stage13jstress"))rs13j_stress();'
    assert s.count(anchor)==1
    h.write_text(s.replace(anchor,anchor+'''
    if(str_eq(cmd,"stage13kcheck")){
        if(project_active!=atoi(a)||!ls_param[LS_PLAY])abort();
        printf("STAGE13K slot=%d samples=%llu ticks=%u\\n",project_active,(unsigned long long)host_samples,(unsigned)le_ticks());
    }'''))
    build_host(root,work)
    rows=[]
    for slot in range(shard*8,(shard+1)*8):
        path=work/'render.wav'
        lines=['master 800','frames 10',f'knob PRESET {slot+1}','frames 3','btn PLAY','frames 1','btn PLAY up','frames 2']
        for n in range(12):
            keys=[7+n%5,11+n%5,14+n%5]
            lines += [f'key {k} down' for k in keys]+['frames 300']+[f'key {k} up' for k in keys]+['frames 300',f'stage13kcheck {slot}']
        lines += [f'wav {path}','quit']
        print(f'BEGIN slot {slot+1}',flush=True)
        t=time.monotonic()
        r=subprocess.run([str(root/'build/host/sim')],cwd=root,input='\n'.join(lines)+'\n',text=True,capture_output=True,timeout=300)
        print(r.stdout,r.stderr,flush=True)
        assert r.returncode==0,(slot,r.returncode)
        checks=re.findall(r'STAGE13K slot=(\d+) samples=(\d+) ticks=(\d+)',r.stdout)
        assert len(checks)==12 and all(int(x[0])==slot for x in checks)
        assert all(int(b[1])>int(a[1]) and int(b[2])>int(a[2]) for a,b in zip(checks,checks[1:]))
        v=stats(path);path.unlink()
        row=dict(slot=slot+1,simulated_seconds=108,host_seconds=time.monotonic()-t,**v)
        rows.append(row);print(row,flush=True)
        (work/f'shard-{shard}.json').write_text(json.dumps(rows,indent=2)+'\n')
    assert len(rows)==8

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);p.add_argument('shard',type=int,choices=range(8));a=p.parse_args();main(a.reference.resolve(),a.shard)

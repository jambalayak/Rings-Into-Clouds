#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 13Q: two original organic electronic Groove presets.

No borrowed melody, recording, drum sample, or named track. Use existing
R1, R2, shared Sky, and Standard/Perc kits; all other 62 records stay exact.
Stage 13P gain and Stage 13O independent Sky routing are separate overlays.
"""
import argparse,array,hashlib,json,math,re,subprocess,sys,wave
from pathlib import Path
from stage13a_presets import build_host,run
from stage13i_collections import author_source,records
from stage13n_safe_presets import NAMES
from stage13c_factory_qa import stats
from stage13m2_followup import native

def recipe(slot,old,name,settings,melody,drum,why,sky_route):
    root=settings[-1][0];notes=[];flags=[]
    for t in melody.split():
        notes.append(root if t=='-' else root+int(t.rstrip('!')))
        flags.append(0 if t=='-' else 1|(2 if t.endswith('!') else 0))
    bits={x:1<<i for i,x in enumerate('KSTHOCBR')}
    drums=[0 if t=='-' else sum(bits[x] for x in t) for t in drum.split()]
    assert len(notes)==len(flags)==len(drums)==16
    assert all(12<=n<=120 for n in notes)
    return dict(slot=slot,old=old,name=name,group="Groove",settings=settings,
        notes=notes,flags=flags,drums=drums,why=why,future_sky_mask=sky_route)

GROOVES=[
    recipe(38,"Rubber City","Moss Circuit",
        [[124,185],[1,1,46,57,67,37,54],[29,12,40,36,85,1],
         [0,32,26,24,62,54,61,94,12],[2,20,31],[23,72,42],[0,38],
         [45,1,2,3,12,30,48,55,0,1]],
        "0! - 7 - - 10 3 - 0 - 12 - 5 7 - 3",
        "KH H R K SH H RH K H - KH H SC H KR O",
        "Swung broken-house pulse; warm struck strings, octave answer and scattered granular shimmer.",
        6), # Future: R2 + drums into Sky, foreground stays clear.
    recipe(39,"Disco Relay","Lantern Steps",
        [[116,235],[0,1,61,52,73,49,57],[33,-12,36,29,89,1],
         [2,27,30,51,43,42,48,90,7],[2,24,42],[31,80,53],[2,40],
         [48,0,0,2,16,23,46,50,0,1]],
        "0! - 4 7 - - 9 - 2 - 5 - 7 - 4 2",
        "KH - HB K S H - RH K H T H SR - KH O",
        "Organic two-step pulse; pitched mallets, independent low resonant strings, spacious recirculating echo.",
        3), # Future: both resonators into Sky; percussion stays defined.
]

def replace(s,old,new):
    assert s.count(old)==1,(old,s.count(old))
    return s.replace(old,new)

HOST=r'''
    if(str_eq(cmd,"stage13qcheck")){
        uint32_t epoch=project_epoch;
        for(int k=0;k<2;k++){
            project_slot=37+k;if(!project_load_slot()||ls_param[LS_PLAY])abort();
            if(!le_sky_enabled||le_param[LP_LOC_MODE]!=(k?2:0)||
               le_r2_get(LE_R2_VOLUME)!=(k?330:290)||rs_r2_standard||
               le_drum_kit!=(k?2:0)||le_drum_volume!=(k?400:380)||
               ls_param[LS_BPM]!=(k?116:124)||ls_param[LS_SWING]!=(k?235:185)||
               prm_get(O_DRUM)!=1||prm_get(O_STRUM)||prm_get(O_PITCH)||
               !le_mod_valid(&mod_ui)||35+text_w(&FONT_S,rs_factory_names[project_slot])>190)abort();
            unsigned lanes=0;
            for(unsigned j=0;j<16;j++)lanes|=ls_drums[0][j];
            if(!(lanes&1)||!(lanes&2)||!(lanes&8)||!(lanes&128))abort();
            int meter=0;ls_param[LS_PLAY]=1;
            for(unsigned t=0;t<120;t++){
                host_frames(10);int v=le_r2_meter();if(v>meter)meter=v;
            }
            if(!meter)abort();
            printf("STAGE13Q R2 meter %d %d\n",37+k,meter);
        }
        if(project_epoch!=epoch)abort();
        puts("STAGE13Q PASS both independent R2 sources, drum patterns, Sky and preset controls");
    }
    if(str_eq(cmd,"stage13qmute")){
        const int mask=atoi(a);
        if(mask&1)le_r2_set(LE_R2_VOLUME,0);
        if(mask&2)le_drum_volume=0;
        if(mask&4)le_sky_enabled=0;
    }
'''

def install(root,work):
    app=root/'firmware/apps/locus/app.c';host=root/'host/sim.c'
    s=app.read_text();original=host.read_text()
    names=re.search(r'rs_factory_names\[64\]=\{([^\n]+)\};',s)
    assert names and json.loads('['+names[1]+']')==NAMES
    matches,old=records(s);expected={r['slot']:r for r in GROOVES}
    new_names=NAMES[:]
    for r in GROOVES:
        assert new_names[r['slot']-1]==r['old']
        new_names[r['slot']-1]=r['name']
    gen=author_source(GROOVES)
    # Explicit drum accents independent of melodic expression. Secondary
    # percussion and hats are deliberately unaccented in the interstices.
    extra=r'''
    const unsigned is_lantern=r->slot==38;
    for(unsigned p=0;p<LS_PATTERNS;p++)for(unsigned j=0;j<16;j++){
        ls_pat[p].step[j].flags&=~LS_DRUM_ACCENT;
        const unsigned accents=is_lantern?((1u<<0)|(1u<<4)|(1u<<8)|(1u<<12)):
                                                 ((1u<<0)|(1u<<4)|(1u<<10)|(1u<<12));
        if(ls_drums[p][j]&&(accents&(1u<<j)))ls_pat[p].step[j].flags|=LS_DRUM_ACCENT;
    }
    // Slightly more audible percussion room, not a washed-out drum bus.
    le_drum_send=is_lantern?130:100;
    // Remove dormant Orbiter drum trigger routes: Standard is the only
    // drum source while the independent R2 strum/pitch remain explicit.
    for(unsigned i=0;i<3;i++)for(unsigned j=2;j<4;j++)rs_orb_set_route(i,j,ORB_OFF);
'''
    gen=replace(gen,'    if(!le_mod_valid(&mod_ui))abort();',extra+'    if(!le_mod_valid(&mod_ui))abort();')
    anchor='    if (str_eq(cmd, "rdeja"))'
    host.write_text(replace(replace(original,'#include "app.c"','#include "app.c"\n'+gen),anchor,
                            '    if(str_eq(cmd,"stage13qdump"))rs13i_dump();\n'+anchor))
    try:
        build_host(root,work);out=run(root,['stage13qdump']).stdout
    finally:host.write_text(original)
    blobs={int(i):bytes.fromhex(v) for i,v in re.findall(r'^RS13I (\d+) ([0-9a-f]+)$',out,re.M)}
    assert set(blobs)==set(expected) and all(len(v)==len(old[0]) for v in blobs.values())
    for i,m in reversed(list(enumerate(matches))):
        if i+1 in blobs:s=s[:m.start(1)]+','.join(map(str,blobs[i+1]))+s[m.end(1):]
    s,n=re.subn(r'static const char\* const rs_factory_names\[64\]=\{[^\n]+\};',
        'static const char* const rs_factory_names[64]={'+','.join(json.dumps(n) for n in new_names)+'};',s)
    assert n==1
    _,new=records(s)
    assert [i+1 for i,(a,b) in enumerate(zip(old,new)) if a!=b]==[38,39]
    assert len(set(new))==64
    app.write_text(s)

def play():return ['btn PLAY','frames 1','btn PLAY up']

def wav(root,work,slot,frames=360,mute=0,keys=False):
    path=work/'audio.wav'
    lines=['master 800','frames 10',f'knob PRESET {slot}','frames 3']
    if mute:lines+=[f'stage13qmute {mute}']
    lines+=play()
    if keys:lines+=['key 7 down','key 11 down','key 14 down','frames 180',
                    'key 7 up','key 11 up','key 14 up','frames 180']
    else:lines+=[f'frames {frames}']
    run(root,lines+[f'wav {path}'])
    v=stats(path)
    with wave.open(str(path),'rb') as w:
        pcm=w.readframes(w.getnframes());v['sha256']=hashlib.sha256(pcm).hexdigest()
        if frames==7200:
            assert w.getnframes()>=108*w.getframerate()
            x=array.array('h',pcm)
            if sys.byteorder!='little':x.byteswap()
            v['stereo_difference_rms']=round(math.sqrt(sum((a-b)**2 for a,b in zip(x[::2],x[1::2]))/(len(x)//2)),2)
    path.unlink()
    return v

def main(root):
    work=root/'build/stage13q';work.mkdir(parents=True,exist_ok=True)
    baseline=json.loads((root/'build/stage13n/verification.json').read_text())
    assert baseline['recalls']==192 and baseline['exact_pcm_presets']==62
    build_host(root,work)
    old=[wav(root,work,i,keys=True)['sha256'] for i in range(1,65)]
    install(root,work)
    host=root/'host/sim.c';original=host.read_text()
    anchor='    if (str_eq(cmd, "rdeja"))'
    host.write_text(replace(original,anchor,HOST+anchor))
    try:
        build_host(root,work)
        out=run(root,['stage13qcheck']).stdout;print(out,flush=True)
        assert 'STAGE13Q PASS' in out,out
        new=[wav(root,work,i,keys=True)['sha256'] for i in range(1,65)]
        assert [i+1 for i,(a,b) in enumerate(zip(old,new)) if a!=b]==[38,39]
        report=[]
        for r in GROOVES:
            slot=r['slot'];full=wav(root,work,slot,7200)
            assert full['clip_samples']==0 and full['peak']>=40 and full['rms']>=3 and full['stereo_difference_rms']>=3
            assert max(full['window_rms'][-20:])>=3
            reference=wav(root,work,slot,1000)
            effects={}
            for mask,label in ((1,"R2"),(2,"drums"),(4,"Sky"),(7,"R1_only")):
                v=wav(root,work,slot,1000,mask)
                assert v['sha256']!=reference['sha256'] and v['clip_samples']==0,(slot,label,v)
                if mask==7:assert v['peak']>=40 and v['rms']>=3
                effects[label]=True
            report.append(dict(slot=slot,name=r['name'],future_sky_mask=r['future_sky_mask'],
                seconds=108,peak=full['peak'],rms=full['rms'],clip_samples=full['clip_samples'],
                stereo_difference_rms=full['stereo_difference_rms'],audible_sources=effects))
    finally:host.write_text(original)
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    final=native(root)
    assert final['ram_free']>=baseline['final']['ram_free'] and final['pool_free']>=baseline['final']['pool_free'],final
    result=dict(final=final,replaced_slots=[38,39],factory_records_preserved=62,exact_pcm_presets=62,
                user_slots=16,grooves=report,stage13o_routing_not_included=True,stage13p_gain_not_included=True)
    (work/'verification.json').write_text(json.dumps(result,indent=2)+'\n')
    print('STAGE13Q VERIFIED',json.dumps(result),flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())

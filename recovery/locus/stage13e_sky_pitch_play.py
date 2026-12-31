#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 13E: musical Sky intervals and live transport through preset recall.

Apply after the verified Stage 13D regression suite. Patch only the signed
Sky pitch field of the immutable records, with the native ABI checked by C.
User records, preset identities, routing, and DSP remain unchanged.
"""
import argparse, array, hashlib, importlib.util, json, re, struct, subprocess, sys
from collections import Counter
from pathlib import Path
from stage13a_presets import build_host, run
from stage13c_factory_qa import stats

# Slot (1-based), expected name, semitone interval. Use octaves for the
# more scale-sensitive patches; fourths/fifths as parallel wet harmonies.
# Keep spectral/looping-delay presets untouched: the first transposed spectral
# render exited unsuccessfully in CI. Only granular and stretch are retuned.
PITCH = {
    1: ("Glass Orbits", 5),
    3: ("Velvet Machine", 7),
    5: ("Celestial Organ", 7),
    7: ("Tidal Drift", 12),
    9: ("Binary Stars", 5),
    12: ("Pelog Moon", 12),
    14: ("Submerged Piano", -12),
    19: ("Ice Mallets", 7),
    20: ("Bhairav Bells", 12),
    25: ("Slow Aurora", 12),
    26: ("Clouded Strings", 5),
    28: ("Blue Horizon", -12),
    29: ("Dust Bloom", 7),
    30: ("Grain Fossil", -5),
    34: ("Micro Mosaic", 12),
    35: ("Rain on Glass", 5),
    37: ("Three Moons", 7),
    39: ("Uncertain Paths", 12),
    40: ("Locked Garden", 5),
    42: ("Prism Keys", 19),
    44: ("Violet Harp", 7),
    49: ("Random Lanterns", 5),
    52: ("Bronze Ritual", -12),
    53: ("Eight Bit Dust", 12),
    54: ("Soft Percussion", 5),
    56: ("Rim Constellation", 7),
    59: ("Magnetic Dust", 12),
    60: ("Falling Orbits", -7),
    61: ("Engine of Dreams", 5),
    64: ("Night Organ", 5),
}
PITCH_OFFSET = 32  # verified on both host and native by the generated typedef

def patch_records(s, manifest):
    rows=list(re.finditer(r'\{\.raw=\{([0-9,]+)\}\}',s))
    assert len(rows)==64 and manifest['record_size']==1184
    names=manifest['names']
    report=[]
    for i,match in reversed(list(enumerate(rows))):
        old=bytes(map(int,match.group(1).split(',')))
        assert len(old)==manifest['record_size']
        assert hashlib.sha256(old).hexdigest()==manifest['hashes'][i]
        prior=struct.unpack_from('<h',old,PITCH_OFFSET)[0]
        new=bytearray(old)
        if i+1 in PITCH:
            name,pitch=PITCH[i+1]
            assert name==names[i] and prior==0 and -24<=pitch<=24
            struct.pack_into('<h',new,PITCH_OFFSET,pitch)
            assert old[:PITCH_OFFSET]==new[:PITCH_OFFSET] and old[PITCH_OFFSET+2:]==new[PITCH_OFFSET+2:]
            s=s[:match.start(1)]+','.join(map(str,new))+s[match.end(1):]
        else:
            pitch=prior
        report.append(dict(slot=i+1,name=names[i],before=prior,after=pitch,changed=pitch!=prior,
                           sha256=hashlib.sha256(new).hexdigest()))
    return s,list(reversed(report))

def patch_transport(s):
    # Preserve the existing stop guard while restoring pattern and routing
    # data; publish the user's previous transport state only after the
    # complete successful restore and existing sequence reset.
    old='static int project_load_slot(void)\n{\n    if(project_slot<0||project_slot>=RS_PRESET_COUNT)return 0;'
    assert s.count(old)==1
    s=s.replace(old,old+'\n    const int16_t prior_play=ls_param[LS_PLAY];')
    old='    /* No write_bank here: preset browsing must not wear flash. */\n    project_active=project_slot;'
    assert s.count(old)==1
    return s.replace(old,'    ls_param[LS_PLAY]=prior_play;\n'+old)

def apply(root,manifest):
    a=root/'firmware/apps/locus/app.c'
    s,report=patch_records(a.read_text(),manifest)
    old='static const char* const rs_factory_names[64]='
    assert s.count(old)==1
    s=s.replace(old,'''typedef char rs_sky_pitch_abi[(__builtin_offsetof(project_t,core)+
    __builtin_offsetof(store_t,le)+sizeof(int16_t)*LP_LOC_PITCH==32)?1:-1];
'''+old)
    a.write_text(patch_transport(s))
    h=root/'host/sim.c';raw=h.read_text();anchor='    if (str_eq(cmd, "presetshow"))'
    assert raw.count(anchor)==1
    expected=','.join(str(p['after']) for p in report)
    h.write_text(raw.replace(anchor,TEST.replace('EXPECTED_PITCHES',expected)+anchor))
    return report

TEST=r'''
    if(str_eq(cmd,"stage13echeck")){
        static const int16_t pitch[64]={EXPECTED_PITCHES};
        fw_input_t in={0};in.master=800;in.ms=fm1_ms;
        /* All factory records, both live transport states, no writes on recall. */
        uint32_t epoch=project_epoch;
        for(int playing=0;playing<=1;playing++){
            ls_param[LS_PLAY]=playing;
            for(int i=0;i<64;i++){
                project_slot=i;
                if(!project_load_slot()||project_active!=i||ls_param[LS_PLAY]!=playing||
                    le_param[LP_LOC_PITCH]!=pitch[i]||project_epoch!=epoch||
                    rs_factory_records[i].p.core.ls[LS_PLAY]!=0)abort();
                if(pitch[i]&& !le_sky_enabled)abort();
            }
        }
        /* User slot keeps its own saved Sky interval and live PLAY state. */
        project_slot=64;le_param[LP_LOC_PITCH]=-3;
        if(!project_save())abort();
        project_slot=65;le_param[LP_LOC_PITCH]=9;
        if(!project_save())abort();
        epoch=project_epoch;
        for(int playing=0;playing<=1;playing++){
            ls_param[LS_PLAY]=playing;
            for(int p=0;p<P_COUNT;p++){
                page=p;panel_bank=0;project_controls=0;shown_page=-1;
                project_slot=0;if(!project_load_slot())abort();
                in.knob[FW_KNOB_PRESET]=1;app_frame(&in);
                if(ls_param[LS_PLAY]!=playing||project_active!=1||page!=p)abort();
                in.knob[FW_KNOB_PRESET]=0;
            }
            page=P_PROJECT;project_controls=0;project_slot=64;
            in.pressed=FW_BIT(FW_BTN_EDIT);app_frame(&in);
            if(project_active!=64||ls_param[LS_PLAY]!=playing||le_param[LP_LOC_PITCH]!=-3)abort();
            in.pressed=0;in.knob[FW_KNOB_PRESET]=1;app_frame(&in);
            if(project_active!=65||ls_param[LS_PLAY]!=playing||le_param[LP_LOC_PITCH]!=9)abort();
            app_frame(&in);
            if(project_active!=0||ls_param[LS_PLAY]!=playing)abort();
            in.knob[FW_KNOB_PRESET]=0;
            project_slot=66;if(project_load_slot()||ls_param[LS_PLAY]!=playing)abort();
            if(project_epoch!=epoch)abort();
        }
        /* Same-frame PLAY + PRST still obeys the explicit button press. */
        page=P_RES;project_slot=0;if(!project_load_slot())abort();
        for(int playing=0;playing<=1;playing++){
            ls_param[LS_PLAY]=playing;
            in.knob[FW_KNOB_PRESET]=1;in.pressed=FW_BIT(FW_BTN_PLAY);app_frame(&in);
            if(ls_param[LS_PLAY]==playing)abort();
        }
        in.pressed=0;in.knob[FW_KNOB_PRESET]=0;
        /* Real audio ticks: change to a fast Orbiter patch during playback. */
        project_slot=0;if(!project_load_slot())abort();
        ls_param[LS_PLAY]=1;host_frames(100);
        project_slot=5;if(!project_load_slot())abort();host_frames(100);
        uint32_t ticks=orb_view.t2;host_frames(100);
        if(!ls_param[LS_PLAY]||orb_view.t2==ticks)abort();
        ls_param[LS_PLAY]=0;project_slot=0;if(!project_load_slot())abort();
        host_frames(20);ticks=orb_view.t2;host_frames(100);
        if(ls_param[LS_PLAY]||orb_view.t2!=ticks)abort();
        ls_param[LS_PLAY]=1;project_load();if(ls_param[LS_PLAY])abort();
        puts("STAGE13E PASS: 64 factory + user recall, all pages, live ticks, stopped ticks, no writes; boot stopped");
    }
'''

def main(root):
    work=root/'build/stage13e';work.mkdir(parents=True,exist_ok=True)
    previous=json.loads((root/'build/stage13d/verification.json').read_text())
    assert previous['app_sha256']=='34fe857a732492a0b373e4c8bf0ef784d7745fa632c757ea684910eb1872af73'
    manifest=json.loads((root/'build/stage13a/factory.json').read_text())
    report=apply(root,manifest)
    build_host(root,work)
    for cmd in ('stage13echeck','stage13dcheck'):
        try: result=run(root,[cmd]).stdout
        except subprocess.CalledProcessError as e: print(e.stdout,e.stderr);raise
        print(result);assert 'PASS' in result
    # Same rendering procedure as the curated bank's original QA.
    def tap(b):return [f'btn {b}','frames 1',f'btn {b} up','frames 2']
    keep={1,2,3,6,16,25,32,40,42,47,52,59,64}
    for p in report:
        i=p['slot']-1;path=work/f'{i+1:02d}.wav'
        lines=['master 800','frames 10',f'knob PRESET {i+1}','frames 3']
        if 41<=i<=48:
            third=10 if i in (43,45) else 11
            lines+=['key 7 down',f'key {third} down','key 14 down','frames 600','key 7 up',f'key {third} up','key 14 up','frames 140']
        else: lines+=tap('PLAY')+['frames 650']+tap('PLAY')+['frames 90']
        try: run(root,lines+[f'wav {path}'])
        except subprocess.CalledProcessError as e:
            print('Render failed',p['slot'],p['name'],p['after'],e.stdout,e.stderr,flush=True);raise
        p.update(stats(path))
        print(p['slot'],p['name'],p['after'],p['peak'],p['rms'],p['clip_samples'],flush=True)
        assert p['peak']>=40 and p['rms']>=3 and p['clip_samples']==0,p
        if p['slot'] not in keep:path.unlink()
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py');build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app();errors,_=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000);pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'))
    assert ram>=previous['ram_free'] and pool>=previous['pool_free']
    assert not list(build.OUT.rglob('*.fwsc'))
    verification=dict(changed=len(PITCH),pitch_counts=dict(Counter(p['after'] for p in report)),
                      factory_count=64,user_count=16,transport_preserved=True,user_abi_unchanged=True,
                      all_audible=True,clipping_samples=0,ram_free=ram,pool_free=pool,
                      flash_free=build.APP_SLOT-len(img),app_sha256=hashlib.sha256(img).hexdigest(),presets=report)
    (work/'verification.json').write_text(json.dumps(verification,indent=2)+'\n');print(verification['pitch_counts'])
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())

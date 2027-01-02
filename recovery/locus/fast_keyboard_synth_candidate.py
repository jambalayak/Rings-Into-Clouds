#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Keyboard-first Synth presets: compare all untouched records and PCM to Stage 14F."""
import argparse,importlib.util,json,re,subprocess,sys,time,statistics,wave,array,math,hashlib
from pathlib import Path
from verified_checkpoint import digest,fingerprint_toolchain,source_files
from stage13a_presets import build_host,run
from stage13t_continuous_presets import LOAD,CHECK,DIAG,audio,replace
from stage13i_collections import records
from stage13m2_followup import native
from stage14g_package import package_verified

APP='firmware/apps/locus/app.c'
ENGINE='firmware/apps/locus/locus_engine.cc'
HEADER='firmware/apps/locus/locus.h'
PERF=r"""
    if(str_eq(cmd,"stage14bperf")){
        project_slot=rs_category_slot(0);if(!project_load_slot())abort();
        page=P_VIS;shown_page=-1;rs_banner_active=0;
        ls_param[LS_PLAY]=1;host_frames(300);
        printf("LIVING PERF PASS\n");
    }
"""
def perf(root):
    times=[]
    for _ in range(3):
        t=time.perf_counter();v=run(root,['stage14bperf']).stdout
        assert 'LIVING PERF PASS' in v
        times.append(time.perf_counter()-t)
    return statistics.median(times)

def assert_sources(root,manifest,except_app=False):
    expected={n.removeprefix('source/') for n in manifest['files'] if n.startswith('source/') and not n.startswith('source/build/')}
    assert set(dict(source_files(root)))==expected, 'unexpected or missing source files'
    for name,row in manifest['files'].items():
        if not name.startswith('source/'):continue
        relative=name.removeprefix('source/')
        if except_app and relative in (APP,ENGINE,HEADER):continue
        p=root/relative
        assert p.is_file() and not p.is_symlink() and digest(p)==row['sha256'],relative

def verify_keyboard(root,out,module):
    results=[]
    for slot in module.SLOTS:
        path=out/'keyboard.wav'
        init=['master 800','frames 10',f'stage13tload {slot-1}','frames 40']
        def render(commands):
            run(root,init+commands+[f'wav {path}'])
            with wave.open(str(path),'rb') as w:
                channels=w.getnchannels();rate=w.getframerate()
                x=array.array('h',w.readframes(w.getnframes()))
            if sys.byteorder!='little':x.byteswap()
            path.unlink()
            return x,rate*channels
        idle,n=render(['frames 180'])
        playing,_=render(['btn PLAY','frames 1','btn PLAY up','frames 179'])
        note=module.PATCHES[slot][0]
        keys=[7,11,14] if note.startswith(('Pad','Pluck')) else [7]
        sounding,_=render([*[f'key {k} down' for k in keys],'frames 120',*[f'key {k} up' for k in keys],'frames 60'])
        def rms(x):return math.sqrt(sum(v*v for v in x)/len(x))
        # Inspect only the final second of no-input runs, excluding recall transients.
        idle_rms=rms(idle[-n:]);play_rms=rms(playing[-n:])
        peak=max(abs(v) for v in sounding);clip=sum(v in (-32768,32767) for v in sounding)
        # Peak 100 ms RMS captures pluck attacks as well as sustained notes.
        sound_rms=max(rms(sounding[i:i+n//10]) for i in range(n//2,len(sounding)-n//10,n//10))
        assert peak>=40 and sound_rms>=3 and clip==0,(slot,peak,sound_rms,clip)
        assert max(idle_rms,play_rms)<=max(2,sound_rms*0.04),(slot,idle_rms,play_rms,sound_rms)
        results.append(dict(slot=slot,name=note,peak=peak,rms=sound_rms,idle_rms=idle_rms,play_rms=play_rms,clip_samples=clip,sha256=hashlib.sha256(sounding.tobytes()).hexdigest()))
    assert len({r['sha256'] for r in results})==8
    return results

def main(dest,patch_file,out,name):
    assert re.fullmatch(r'RESONANT-SKY-stage[0-9A-Za-z_-]+\.fwsc',name)
    m=json.loads((dest/'manifest.json').read_text())
    assert fingerprint_toolchain()==m['toolchain_sha256']
    root=dest/'source';evidence=dest/'evidence';out.mkdir(parents=True,exist_ok=False)
    assert_sources(root,m)
    spec=importlib.util.spec_from_file_location('ui_candidate',patch_file)
    module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
    assert isinstance(module.HOST,str) and module.HOST.strip() and isinstance(module.COMMAND,str) and module.COMMAND.strip()
    assert isinstance(module.PASS_TAG,str) and module.PASS_TAG.strip()
    app=root/APP;original=app.read_text();new=module.patch(original)
    assert isinstance(new,str) and new!=original
    previous_app=module.previous.patch(original)
    assert new!=previous_app
    changed=sorted(i+1 for i,(a,b) in enumerate(zip(records(previous_app)[1],records(new)[1])) if a!=b)
    assert changed==module.SLOTS
    names=r'rs_factory_names\[64\]=\{([^\n]+)\};'
    a=re.findall(r'"([^"]+)"',re.search(names,previous_app)[1])
    b=re.findall(r'"([^"]+)"',re.search(names,new)[1])
    assert [i+1 for i,(x,y) in enumerate(zip(a,b)) if x!=y]==changed
    assert len(b)==len(set(b))==64
    engine=root/ENGINE;header=root/HEADER
    original_engine=engine.read_text();original_header=header.read_text()
    new_engine=module.engine_patch(original_engine);new_header=module.header_patch(original_header)
    assert new_engine!=original_engine and new_header!=original_header
    app.write_text(new);engine.write_text(new_engine);header.write_text(new_header)
    assert_sources(root,m,except_app=True)
    host=root/'host/sim.c';raw=host.read_text();anchor='    if (str_eq(cmd, "rdeja"))'
    try:
        check=CHECK.replace('c<=7;c++','c<=8;c++').replace('c==7?1:c','c==8?1:c').replace('expected==6?64:','expected==7?64:').replace('project_category!=6||project_slot!=64','project_category!=7||project_slot!=64').replace('six category jumps','seven category jumps')
        host.write_text(replace(raw,anchor,LOAD+check.replace('abort();',DIAG)+module.HOST+anchor))
        build_host(root,out)
        v=run(root,['stage13tcheck']).stdout;assert 'STAGE13T PASS' in v,v
        earlier=run(root,['stage14ccheck']).stdout;assert 'STAGE14C PASS' in earlier,earlier
        prior=run(root,[module.previous.COMMAND]).stdout;assert module.previous.PASS_TAG in prior,prior
        try:v=run(root,[module.COMMAND]).stdout
        except subprocess.CalledProcessError as e:
            print(e.stdout or '',e.stderr or '',flush=True);raise
        assert module.PASS_TAG in v,v
        print(v,flush=True)
        categories=run(root,['stage14echeck']).stdout;assert 'STAGE14E PASS' in categories,categories
        keyboard=verify_keyboard(root,out,module)
        before=json.loads((evidence/'pcm.json').read_text())
        after=[audio(root,out,i)['sha256'] for i in range(1,65)]
        assert len(before)==64
        historical_matches=sum(a==b for a,b in zip(before,after))
        # Stage 14F has identical DSP/telemetry and startup. Verify byte-identical
        # engine/header and compare against its exact app.
        assert module.previous.engine_patch(original_engine)==new_engine
        assert module.previous.header_patch(original_header)==new_header
        app.write_text(module.previous.patch(original))
        host.write_text(replace(raw,anchor,LOAD+anchor))
        try:
            build_host(root,out)
            matched=[audio(root,out,i)['sha256'] for i in range(1,65)]
            assert [i+1 for i,(a,b) in enumerate(zip(matched,after)) if a!=b]==changed,"PCM differs outside the eight replacements"
        finally:app.write_text(new);engine.write_text(new_engine);header.write_text(new_header)
    finally:host.write_text(raw)
    assert_sources(root,m,except_app=True)
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    final=native(root)
    assert final['ram_free']>=6004 and final['pool_free']>=10612
    report=json.loads((evidence/'integration-verification.json').read_text())
    report['browser']['final']=final;report['browser']['exact_pcm_presets']=56
    report['keyboard_synth']=dict(replaced_slots=changed,exact_pcm_presets=56,unchanged_records=56,empty_sequences=True,seven_categories=True,keyboard=keyboard)
    # Long groove playback and historical gates remain inherited from pinned evidence.
    package_verified(root,out,report,name=name)
    provenance=dict(verification_mode='keyboard-synth',comparison_reference='stage14F',historical_pcm_matches=historical_matches,exact_pcm_presets=56,replaced_slots=changed,keyboard=keyboard,baseline_pipeline=m['pipeline_commit'],baseline_source_tree=m['source_tree_sha256'],changed_source=[APP,ENGINE,HEADER],candidate_patch_sha256=digest(patch_file),fresh_tests=['seven-category browsing and 16 user slots','keyboard-only render for eight new patches; no key input and PLAY silence checks','exact PCM for 56 preserved presets','Contour Env and previous UI checks','storage simulator','native reserve and package SHA-256'],inherited_tests=['historical sustained groove and DSP stress tests'],final=final)
    (out/'fast-verification.json').write_text(json.dumps(provenance,indent=2)+'\n')
    pv=out/'package-verification.json';r=json.loads(pv.read_text());r['fast_verification']=provenance
    pv.write_text(json.dumps(r,indent=2)+'\n')
    print('KEYBOARD SYNTH CANDIDATE PASS',json.dumps(provenance),flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('checkpoint',type=Path);p.add_argument('patch',type=Path);p.add_argument('output',type=Path);p.add_argument('name')
    a=p.parse_args();main(a.checkpoint.resolve(),a.patch.resolve(),a.output.resolve(),a.name)

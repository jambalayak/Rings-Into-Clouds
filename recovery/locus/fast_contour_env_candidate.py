#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Living Sky performance and read-only meter verification from a pinned checkpoint.

A candidate is a trusted repository Python module with patch(app_text),
HOST (host-only C test command), COMMAND and PASS_TAG. Only the app and the isolated Sky return meter source/header may change; no preset record changes. Any wider change requires a different lane
or a clean full regression run.
"""
import argparse,importlib.util,json,re,subprocess,sys,time,statistics
from pathlib import Path
from verified_checkpoint import digest,fingerprint_toolchain,source_files
from stage13a_presets import build_host,run
from stage13t_continuous_presets import LOAD,CHECK,DIAG,audio,replace
from stage13i_collections import records
from stage13m2_followup import native
from stage13r_package import package_verified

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
    for field in ('rs_category_names','rs_category_short','rs_factory_order','rs_factory_category','rs_category_offsets'):
        def declaration(text):
            return next(line for line in text.splitlines() if line.startswith('static const ') and field+'[' in line and '={' in line)
        assert declaration(new)==declaration(previous_app),field
    assert records(original)[1]==records(new)[1],"preset record change not allowed in UI lane"
    names=r'rs_factory_names\[64\]=\{[^\n]+\};'
    assert re.search(names,original)[0]==re.search(names,new)[0],"preset names changed"
    engine=root/ENGINE;header=root/HEADER
    original_engine=engine.read_text();original_header=header.read_text()
    new_engine=module.engine_patch(original_engine);new_header=module.header_patch(original_header)
    assert new_engine!=original_engine and new_header!=original_header
    app.write_text(new);engine.write_text(new_engine);header.write_text(new_header)
    assert_sources(root,m,except_app=True)
    host=root/'host/sim.c';raw=host.read_text();anchor='    if (str_eq(cmd, "rdeja"))'
    try:
        host.write_text(replace(raw,anchor,LOAD+CHECK.replace('abort();',DIAG)+module.HOST+PERF+anchor))
        build_host(root,out)
        v=run(root,['stage13tcheck']).stdout;assert 'STAGE13T PASS' in v,v
        earlier=run(root,['stage14ccheck']).stdout;assert 'STAGE14C PASS' in earlier,earlier
        prior=run(root,[module.previous.COMMAND]).stdout;assert module.previous.PASS_TAG in prior,prior
        try:v=run(root,[module.COMMAND]).stdout
        except subprocess.CalledProcessError as e:
            print(e.stdout or '',e.stderr or '',flush=True);raise
        assert module.PASS_TAG in v,v
        print(v,flush=True)
        candidate_perf=perf(root)
        before=json.loads((evidence/'pcm.json').read_text())
        after=[audio(root,out,i)['sha256'] for i in range(1,65)]
        assert len(before)==64
        historical_matches=sum(a==b for a,b in zip(before,after))
        # Retain integrated sustained stereo groove gates after the change.
        rows=[]
        for slot in (38,39):
            v=audio(root,out,slot,7200,False)
            assert v['clip_samples']==0 and v['peak']>=40 and v['rms']>=3 and v['stereo_difference_rms']>=3 and max(v['window_rms'][-20:])>=3
            rows.append(dict(slot=slot,seconds=108,peak=v['peak'],rms=v['rms'],clip_samples=0,stereo_difference_rms=v['stereo_difference_rms'],sha256=v['sha256']))
        # Prior Stage 14E has identical DSP/telemetry and startup. Verify byte-identical
        # engine/header and compare against its exact app.
        assert module.previous.engine_patch(original_engine)==new_engine
        assert module.previous.header_patch(original_header)==new_header
        app.write_text(module.previous.patch(original))
        host.write_text(replace(raw,anchor,LOAD+PERF+anchor))
        try:
            build_host(root,out)
            baseline_perf=perf(root)
            matched=[audio(root,out,i)['sha256'] for i in range(1,65)]
            assert matched==after,"PCM changed versus Stage 14E"
        finally:app.write_text(new);engine.write_text(new_engine);header.write_text(new_header)
    finally:host.write_text(raw)
    assert_sources(root,m,except_app=True)
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    final=native(root)
    assert final['ram_free']>=6004 and final['pool_free']>=10612
    report=json.loads((evidence/'integration-verification.json').read_text())
    report['browser']['final']=final;report['browser']['exact_pcm_presets']=64
    report['integrated_grooves']=rows
    package_verified(root,out,report,name=name)
    host_perf=dict(simulated_seconds=4.5,reference_seconds=baseline_perf,candidate_seconds=candidate_perf,ratio=candidate_perf/baseline_perf,method='median of three host runs; advisory, not native CPU')
    provenance=dict(host_visual_performance=host_perf,verification_mode='contour-env',comparison_reference='stage14E',historical_pcm_matches=historical_matches,matched_startup_pcm_matches=64,baseline_pipeline=m['pipeline_commit'],baseline_source_tree=m['source_tree_sha256'],
        changed_source=[APP,ENGINE,HEADER],candidate_patch_sha256=digest(patch_file),fresh_tests=['Contour Env mode/patch navigation, assignment states, 12 guide entries and text bounds','all six category labels and screenshots','level/reverb controls, Sky return meter, visual modes, guide and cold/saved startup','continuous browser across six pages','all 64 PCM with identical startup policy','two 108-second groove renders','storage simulator','native link and reserves','package CRC and SHA-256'],
        inherited_tests=['historical DSP and memory regressions','earlier preset authoring','drum gain characterization'],final=final)
    (out/'fast-verification.json').write_text(json.dumps(provenance,indent=2)+'\n')
    pv=out/'package-verification.json';r=json.loads(pv.read_text());r['fast_verification']=provenance
    pv.write_text(json.dumps(r,indent=2)+'\n')
    print('CONTOUR ENV CANDIDATE PASS',json.dumps(provenance),flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('checkpoint',type=Path);p.add_argument('patch',type=Path);p.add_argument('output',type=Path);p.add_argument('name')
    a=p.parse_args();main(a.checkpoint.resolve(),a.patch.resolve(),a.output.resolve(),a.name)

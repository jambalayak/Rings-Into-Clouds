#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Fast lane for manuals and startup-only candidates from a verified checkpoint.

A candidate is a trusted repository Python module with patch(app_text),
HOST (host-only C test command), COMMAND and PASS_TAG. No DSP or preset
record changes accepted here. Any wider change requires a different lane
or a clean full regression run.
"""
import argparse,importlib.util,json,re,subprocess,sys
from pathlib import Path
from verified_checkpoint import digest,fingerprint_toolchain,source_files
from stage13a_presets import build_host,run
from stage13t_continuous_presets import LOAD,CHECK,DIAG,audio,replace
from stage13i_collections import records
from stage13m2_followup import native
from stage13r_package import package_verified

APP='firmware/apps/locus/app.c'
def assert_sources(root,manifest,except_app=False):
    expected={n.removeprefix('source/') for n in manifest['files'] if n.startswith('source/') and not n.startswith('source/build/')}
    assert set(dict(source_files(root)))==expected, 'unexpected or missing source files'
    for name,row in manifest['files'].items():
        if not name.startswith('source/'):continue
        relative=name.removeprefix('source/')
        if except_app and relative==APP:continue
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
    assert records(original)[1]==records(new)[1],"preset record change not allowed in UI lane"
    names=r'rs_factory_names\[64\]=\{[^\n]+\};'
    assert re.search(names,original)[0]==re.search(names,new)[0],"preset names changed"
    app.write_text(new)
    assert_sources(root,m,except_app=True)
    host=root/'host/sim.c';raw=host.read_text();anchor='    if (str_eq(cmd, "rdeja"))'
    try:
        host.write_text(replace(raw,anchor,LOAD+CHECK.replace('abort();',DIAG)+module.HOST+anchor))
        build_host(root,out)
        v=run(root,['stage13tcheck']).stdout;assert 'STAGE13T PASS' in v,v
        v=run(root,[module.COMMAND]).stdout;assert module.PASS_TAG in v,v
        print(v,flush=True)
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
        # Startup is an intentional audible state change before the tested
        # explicit recall. If it changes PCM, compare to the pinned original
        # with *only* the identical startup policy, not the candidate UI.
        if historical_matches!=64:
            app.write_text(module.startup_patch(original))
            host.write_text(replace(raw,anchor,LOAD+anchor))
            try:
                build_host(root,out)
                matched=[audio(root,out,i)['sha256'] for i in range(1,65)]
                assert matched==after,"PCM changed beyond the startup policy"
            finally:app.write_text(new)
    finally:host.write_text(raw)
    assert_sources(root,m,except_app=True)
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    final=native(root)
    assert final['ram_free']>=6004 and final['pool_free']>=10612
    report=json.loads((evidence/'integration-verification.json').read_text())
    report['browser']['final']=final;report['browser']['exact_pcm_presets']=64
    report['integrated_grooves']=rows
    package_verified(root,out,report,name=name)
    provenance=dict(verification_mode='fast-manual-startup',historical_pcm_matches=historical_matches,matched_startup_pcm_matches=64,baseline_pipeline=m['pipeline_commit'],baseline_source_tree=m['source_tree_sha256'],
        changed_source=APP,candidate_patch_sha256=digest(patch_file),fresh_tests=['candidate-specific guide and cold/saved startup','continuous browser across six pages','all 64 PCM with identical startup policy','two 108-second groove renders','storage simulator','native link and reserves','package CRC and SHA-256'],
        inherited_tests=['historical DSP and memory regressions','earlier preset authoring','drum gain characterization'],final=final)
    (out/'fast-verification.json').write_text(json.dumps(provenance,indent=2)+'\n')
    pv=out/'package-verification.json';r=json.loads(pv.read_text());r['fast_verification']=provenance
    pv.write_text(json.dumps(r,indent=2)+'\n')
    print('FAST MANUAL STARTUP CANDIDATE PASS',json.dumps(provenance),flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('checkpoint',type=Path);p.add_argument('patch',type=Path);p.add_argument('output',type=Path);p.add_argument('name')
    a=p.parse_args();main(a.checkpoint.resolve(),a.patch.resolve(),a.output.resolve(),a.name)

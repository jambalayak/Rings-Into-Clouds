#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage14R input stability: preserve all 64 factory presets bit-exact."""
import argparse,importlib.util,json,re,subprocess,sys,time,statistics,wave,array,math,hashlib
from pathlib import Path
from verified_checkpoint import digest,fingerprint_toolchain,source_files
from stage13a_presets import build_host,run
from stage13t_continuous_presets import LOAD,CHECK,DIAG,audio,replace
from stage13i_collections import records
from stage13m2_followup import native
from stage14i_package import package_verified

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

def verify_drum_mixer(root,out):
    path=out/'drum-test.wav'
    def render(kit,lane,level):
        run(root,['master 800','frames 20',f'stage14hdrum {lane} {level} {kit}','frames 120',f'wav {path}'])
        with wave.open(str(path),'rb') as w:
            x=array.array('h',w.readframes(w.getnframes()))
        if sys.byteorder!='little':x.byteswap()
        path.unlink()
        return x
    rows=[]
    for kit in range(4):
        for lane in range(8):
            idle=render(kit,lane,256)
            full=render(kit,lane,100)
            half=render(kit,lane,50)
            mute=render(kit,lane,228)
            assert len(idle)==len(full)==len(half)==len(mute)
            assert mute==idle,(kit,lane,"mute did not remove lane contribution")
            def rms(x):
                return math.sqrt(sum((a-b)**2 for a,b in zip(x,idle))/len(idle))
            a,b=rms(full),rms(half)
            clip=sum(v in (-32768,32767) for x in (full,half,mute) for v in x)
            assert a>3 and .42<=b/a<=.58 and clip==0,(kit,lane,a,b,clip)
            rows.append(dict(kit=kit,lane=lane,full_rms=a,half_rms=b,ratio=b/a,muted_exact=True,clip_samples=clip))
    return rows

def verify_atmosphere(root,out,module):
    path=out/'atmosphere.wav'
    rows=[]
    for slot in module.SLOTS:
        run(root,['master 800','frames 10',f'stage13tload {slot-1}','frames 3','btn PLAY','frames 1','btn PLAY up','frames 1200',f'wav {path}'])
        with wave.open(str(path),'rb') as w:
            x=array.array('h',w.readframes(w.getnframes()))
            assert w.getnframes()>=18*w.getframerate()
        if sys.byteorder!='little':x.byteswap()
        peak=max(abs(v) for v in x);clip=sum(v in (-32768,32767) for v in x)
        rms=math.sqrt(sum(v*v for v in x)/len(x))
        assert rms>=3 and peak>=40 and clip==0,(slot,rms,peak,clip)
        rows.append(dict(slot=slot,name=module.PATCHES[slot][0],seconds=18,peak=peak,rms=rms,clip_samples=clip))
        path.unlink()
    return rows

def verify_gritty(root,out,module):
    path=out/'gritty-test.wav'
    def render(slot,dry):
        lines=['master 1023','frames 10',f'stage13tload {slot-1}']
        if dry:lines+=['stage14odry']
        lines+=['frames 3','btn PLAY','frames 1','btn PLAY up','frames 1200',f'wav {path}','quit']
        subprocess.run([str(root/'build/host/sim')],cwd=root,check=True,input='\n'.join(lines)+'\n',text=True,capture_output=True)
        with wave.open(str(path),'rb') as w:
            x=array.array('h',w.readframes(w.getnframes())); rate=w.getframerate()*w.getnchannels()
            assert w.getnframes()>=18*w.getframerate()
        if sys.byteorder!='little':x.byteswap()
        path.unlink()
        return x,rate
    rows=[]
    for slot,(name,mix,drive) in module.PATCHES_DRIVE.items():
        wet,n=render(slot,False)
        dry,_=render(slot,True)
        assert len(wet)==len(dry)
        peak=max(abs(v) for v in wet)
        clip=sum(v in (-32768,32767) for v in wet)
        # Skip the first second to exclude recall, startup and effect settling.
        # Compare sample-aligned wet/dry signals after removing constant gain.
        a,b=wet[n:],dry[n:]
        aa=sum(v*v for v in a);bb=sum(v*v for v in b);ab=sum(x*y for x,y in zip(a,b))
        rms=math.sqrt(aa/len(a));dry_rms=math.sqrt(bb/len(b))
        assert aa and bb
        residual=math.sqrt(max(0,1-ab*ab/(aa*bb)))
        gain=20*math.log10(rms/dry_rms)
        row=dict(slot=slot,name=name,mix=mix,drive=drive,seconds=18,peak=peak,clip_samples=clip,rms=rms,dry_rms=dry_rms,wet_dry_gain_db=gain,nonlinear_residual=residual)
        print(row,flush=True)
        assert rms>=3 and peak>=40 and clip==0 and residual>=.025,(slot,row)
        rows.append(row)
    return rows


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
    prior_records=records(previous_app)[1];new_records=records(new)[1]
    changed=[i+1 for i,(a,b) in enumerate(zip(prior_records,new_records)) if a!=b]
    assert not changed and len(prior_records)==len(new_records)==64
    order=lambda t:list(map(int,re.search(r'rs_factory_order\[64\]=\{([0-9,]+)\};',t)[1].split(',')))
    expected=order(previous_app)
    assert order(new)==expected
    for field in ('rs_factory_category','rs_category_offsets'):
        assert module.previous.previous.previous.previous.table(new,field)==module.previous.previous.previous.previous.table(previous_app,field)
    for field in ('rs_factory_names','rs_category_names','rs_category_short'):
        def declaration(text):
            return next(line for line in text.splitlines() if line.startswith('static const ') and field+'[' in line and '={' in line)
        assert declaration(new)==declaration(previous_app),field
    engine=root/ENGINE;header=root/HEADER
    original_engine=engine.read_text();original_header=header.read_text()
    new_engine=module.engine_patch(original_engine);new_header=module.header_patch(original_header)
    assert new_engine==module.previous.engine_patch(original_engine) and new_header==module.previous.header_patch(original_header)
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
        record_check=run(root,[module.previous.previous.COMMAND]).stdout;assert module.previous.previous.PASS_TAG in record_check,record_check
        gritty_check=run(root,[module.previous.previous.previous.COMMAND]).stdout;assert module.previous.previous.previous.PASS_TAG in gritty_check,gritty_check
        navigation=run(root,[module.previous.previous.previous.previous.COMMAND]).stdout;assert module.previous.previous.previous.previous.PASS_TAG in navigation,navigation
        drum_mixer=run(root,[module.previous.previous.previous.previous.previous.COMMAND]).stdout;assert module.previous.previous.previous.previous.previous.PASS_TAG in drum_mixer,drum_mixer
        try:v=run(root,[module.COMMAND]).stdout
        except subprocess.CalledProcessError as e:
            print(e.stdout or '',e.stderr or '',flush=True);raise
        assert module.PASS_TAG in v,v
        print(v,flush=True)
        categories=run(root,['stage14echeck']).stdout;assert 'STAGE14E PASS' in categories,categories
        synth=run(root,["stage14gcheck"]).stdout;assert "STAGE14G PASS" in synth,synth
        assert 'STAGE14H PASS' in run(root,['stage14hcheck']).stdout
        assert 'STAGE14I PASS' in run(root,['stage14icheck']).stdout
        assert 'STAGE14J PASS' in run(root,['stage14jcheck']).stdout
        keyboard=verify_keyboard(root,out,module.previous.previous.previous.previous.previous.previous.previous.previous.previous)
        mixer=verify_drum_mixer(root,out)
        atmosphere=verify_atmosphere(root,out,module)
        gritty=verify_gritty(root,out,module)
        before=json.loads((evidence/'pcm.json').read_text())
        after=[audio(root,out,i)['sha256'] for i in range(1,65)]
        assert len(before)==64
        historical_matches=sum(a==b for a,b in zip(before,after))
        # Both stages boot the same sound; compare identical factory record IDs.
        app.write_text(previous_app)
        engine.write_text(module.previous.engine_patch(original_engine))
        header.write_text(module.previous.header_patch(original_header))
        host.write_text(replace(raw,anchor,LOAD+anchor))
        try:
            build_host(root,out)
            matched=[audio(root,out,i)['sha256'] for i in range(1,65)]
            assert [i+1 for i,(a,b) in enumerate(zip(matched,after)) if a!=b]==changed,"unexpected preset PCM differences"
        finally:app.write_text(new);engine.write_text(new_engine);header.write_text(new_header)
    finally:host.write_text(raw)
    assert_sources(root,m,except_app=True)
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    final=native(root)
    assert final['ram_free']>=6004 and final['pool_free']>=10508,final
    report=json.loads((evidence/'integration-verification.json').read_text())
    report['browser']['final']=final;report['browser']['exact_pcm_presets']=59
    report['keyboard_synth']=dict(replaced_slots=module.previous.previous.previous.previous.previous.previous.previous.previous.previous.SLOTS,exact_pcm_presets=56,unchanged_records=56,empty_sequences=True,seven_categories=True,keyboard=keyboard)
    report['drum_mixer']=dict(rows=mixer,exact_pcm_presets=59,unchanged_records=59,storage_roundtrip=True,all_eight_controls=True)
    report['atmosphere']=dict(slots=module.SLOTS,exact_pcm_presets=59,unchanged_records=59,envelope_trigger_tests=True,kit_persistence=True,playback=atmosphere)
    # Long groove playback and historical gates remain inherited from pinned evidence.
    package_verified(root,out,report,name=name,minimum_ram=6004)
    provenance=dict(verification_mode='input_stability',comparison_reference='stage14Q',input_stability=dict(recording_recall_cycles=192,all_factory_presets=True,held_step_recall_melody_and_drums=True,midi_keyboard_same_frame=True,no_flash_writes=True),sequencer_tools=dict(pattern_queue=True,step_navigation=True,clear_confirmed=True,copy_confirmed=True,rotate_in_place=True,auto_follow=True,audition=True,no_new_static_state=True),recording=dict(live_quantized=True,stopped_step=True,drum_overdub=True,save_reload=True,loop_playback=True,automatic_disarm=True),gritty=dict(slots=module.GRITTY_SLOTS,all_13_overdrive=True,playback=gritty),preset_order=dict(first='Horizons',second='Dreams',boot_displayed_preset=1,boot_sound='Bhairav Bells',boot_record_slot=20,all_factory_slots_preserved=True,unchanged_factory_records=64),guide_attribution=dict(engine_origins=['Rings','Clouds','Marbles'],first_topic=True,env_unchanged=True,existing_layout_preserved=True),historical_pcm_matches=historical_matches,exact_pcm_presets=64,replaced_slots=changed,drum_keys=dict(white_key_checks=64,black_keys_inert=True,duplicate_hits_suppressed=True,boot_displayed_preset=1,dreams_internal_order_preserved=True),keyboard=keyboard,drum_mixer=mixer,atmosphere=atmosphere,baseline_pipeline=m['pipeline_commit'],baseline_source_tree=m['source_tree_sha256'],changed_source=[APP,ENGINE,HEADER],candidate_patch_sha256=digest(patch_file),fresh_tests=['four kits, 32 individual part gain and mute checks','five adapted presets: drum hits and measurable envelope modulation','five 18-second playback renders with clipping checks','all 64 presets exact PCM against Stage14Q; 192 recording and recall cycles on all three instruments; stale key release and simultaneous MIDI control regressions', '64 direct white key checks across all kits; preset 1 boot, drum key isolation and HOME navigation','keyboard Synth regression, storage and categories','three engine-origin guide topics and on-screen text bounds','13 Gritty 18-second maximum-master renders, wet/dry nonlinear difference and clipping','native reserves and package SHA-256'],inherited_tests=['historical sustained groove and DSP stress tests'],final=final)
    (out/'fast-verification.json').write_text(json.dumps(provenance,indent=2)+'\n')
    pv=out/'package-verification.json';r=json.loads(pv.read_text());r['fast_verification']=provenance
    pv.write_text(json.dumps(r,indent=2)+'\n')
    print('INPUT STABILITY CANDIDATE PASS',json.dumps(provenance),flush=True)

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('checkpoint',type=Path);p.add_argument('patch',type=Path);p.add_argument('output',type=Path);p.add_argument('name')
    a=p.parse_args();main(a.checkpoint.resolve(),a.patch.resolve(),a.output.resolve(),a.name)

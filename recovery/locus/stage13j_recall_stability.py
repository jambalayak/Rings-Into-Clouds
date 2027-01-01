#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Stage 13J: prevent mixed-generation recall and Sky layout races.

Preset apply and the Sky mode/quality handoff are serialized. Spectral
phase conversion explicitly wraps at 16 bits (rather than undefined float
narrowing). No patch data, storage ABI or allocation sizes are changed. A host probe injects an audio callback inside both UI operations.
"""
import argparse, hashlib, importlib.util, json, re, subprocess, sys
from pathlib import Path
from stage13a_presets import build_host, run

def replace(s, old, new):
    assert s.count(old)==1, (old[:120], s.count(old))
    return s.replace(old,new)

def patch_app(s):
    s=replace(s,'static int project_active=-1;',
        '''static int project_active=-1;
/* UI writes the preset; the audio interrupt must see either complete state.
 * This gate is never held during flash reads or writes. */
static volatile uint8_t rs_recall_in_progress;
#ifdef FW_HOST
void rs13j_recall_probe(void);
#endif''')
    s=replace(s,'    restore_core(&p->core);',
        '''    restore_core(&p->core);
#ifdef FW_HOST
    if(rs_recall_in_progress)rs13j_recall_probe();
#endif''')
    s=replace(s,'        restore_project(p);ls_clock_mode=prior_clock;midi_ch=prior_channel;',
        '''        rs_recall_in_progress=1;RING_PUBLISH();
        restore_project(p);ls_clock_mode=prior_clock;midi_ch=prior_channel;''')
    s=replace(s,'        restore_project(&bank.p[local]);',
        '''        rs_recall_in_progress=1;RING_PUBLISH();
        restore_project(&bank.p[local]);''')
    s=replace(s,'    ls_param[LS_PLAY]=prior_play;',
        '''    ls_param[LS_PLAY]=prior_play;
    RING_PUBLISH();rs_recall_in_progress=0;''')
    s=replace(s,'static void app_audio(int32_t* lr, uint32_t frames)\n{',
        '''static void app_audio(int32_t* lr, uint32_t frames)
{
    if(rs_recall_in_progress){
        /* Do not advance any sequencer, queue or DSP with a half-restored
           preset. A short silent block also keeps the interrupt bounded. */
        for(uint32_t i=0;i<2u*frames;i++)lr[i]=0;
        return;
    }''')
    return s

def patch_engine(s):
    s=replace(s,'volatile int ready;',
        '''/* Separate single-writer bytes: audio requests a packed mode/quality;
 * UI alone mutates the Clouds buffer layout. Bit 7 marks a layout rebuild.
 * Reuse the original four-byte ready allocation (three one-byte fields). */
volatile uint8_t ready, sky_requested, sky_committed;''')
    s=replace(s,'''    clouds_proc->set_playback_mode(static_cast<clouds::PlaybackMode>(lt.mode));
    clouds_proc->set_quality(lt.quality);
    clouds::Parameters* cp = clouds_proc->mutable_parameters();''',
        '''    const uint8_t config=static_cast<uint8_t>(lt.mode | (lt.quality<<2));
    sky_requested=config;
    RING_PUBLISH();
    // Never touch Clouds while the foreground is rebuilding its layout.
    // Pending layouts are silent only on the Sky return; the dry mix,
    // resonators, drums, clock, master effects and resamplers still run.
    if(sky_committed==config) {
    clouds::Parameters* cp = clouds_proc->mutable_parameters();''')
    s=replace(s,'    clouds_proc->Process(loc_in, loc_out, kCloudsTick);\n    upsample();',
        '''    clouds_proc->Process(loc_in, loc_out, kCloudsTick);
    } else {
      memset(loc_out,0,sizeof loc_out);
    }
    upsample();''')
    s=replace(s,'''  clouds_proc->Prepare();
  out_w = kLatency;''',
        '''  clouds_proc->Prepare();
  sky_requested=sky_committed=0;
  out_w = kLatency;''')
    s=replace(s,'''void le_prepare(void) {
  if (ready) {
    clouds_proc->Prepare();
  }
}''',
        '''#ifdef FW_HOST
void rs13j_sky_probe(void);
unsigned rs13j_sky_state(void) {
  return (static_cast<unsigned>(sky_requested)<<8)|sky_committed;
}
#endif
void le_prepare(void) {
  if (!ready) return;
  RING_PUBLISH();
  const uint8_t requested=sky_requested;
  if(requested!=sky_committed) {
    sky_committed=0x80u;
    RING_PUBLISH();
    const auto mode=static_cast<clouds::PlaybackMode>(requested&3u);
    const unsigned quality=(requested>>2)&3u;
    clouds_proc->set_playback_mode(mode);
    clouds_proc->set_quality(quality);
#ifdef FW_HOST
    // Deterministic interrupt injection: request a different mode while
    // the initial layout is being rebuilt.
    rs13j_sky_probe();
    if(clouds_proc->playback_mode()!=mode || clouds_proc->quality()!=static_cast<int>(quality)) __builtin_trap();
#endif
    clouds_proc->Prepare();
    RING_PUBLISH();
    sky_committed=requested;
  } else {
    // Upstream spectral buffering and stretch correlation retain their
    // normal steady-state foreground cadence. Audio no longer changes
    // their mode/quality even if it preempts this call.
    clouds_proc->Prepare();
  }
}''')
    return s

HOST=r'''
static unsigned rs13j_probe_recall,rs13j_probe_sky,rs13j_inject_sky;
void rs13j_recall_probe(void){
    int32_t block[2*FW_BLOCK];
    const uint32_t t=le_ticks();
    for(unsigned i=0;i<2*FW_BLOCK;i++)block[i]=12345;
    app_audio(block,FW_BLOCK);
    for(unsigned i=0;i<2*FW_BLOCK;i++)if(block[i])abort();
    if(le_ticks()!=t)abort();
    ++rs13j_probe_recall;
}
extern unsigned rs13j_sky_state(void);
void rs13j_sky_probe(void){
    if(!rs13j_inject_sky)return;
    rs13j_inject_sky=0;
    if((rs13j_sky_state()&255u)!=128u)abort();
    int32_t block[2*FW_BLOCK];
    const int old=le_param[LP_LOC_MODE];
    le_param[LP_LOC_MODE]=(old+1)&3;
    // Two batches to cover the previous-batch Sky pipeline.
    for(unsigned i=0;i<3;i++)app_audio(block,FW_BLOCK);
    if((rs13j_sky_state()&255u)!=128u||
       ((rs13j_sky_state()>>8)&3u)!=(unsigned)((old+1)&3))abort();
    ++rs13j_probe_sky;
}
static void rs13j_stress(void){
    // One uninterrupted session, actual PRST input. Both forward browsing
    // and a permutation of all slots while old voices are still sounding.
    uint32_t epoch=project_epoch;
    ls_param[LS_PLAY]=1;
    unsigned seen[64]={0};
    fw_input_t in={0};
    in.master=800;
    for(unsigned pass=0;pass<3;pass++){
        for(int n=0;n<64;n++){
            int slot=pass==0?n:pass==1?63-n:(n*23)%64;
            int old=project_active;
            if(old==slot)continue;
            int delta=slot-(old<0?-1:old);
            in.knob[FW_KNOB_PRESET]=delta;
            in.ms=fm1_ms;
            app_frame(&in);
            in.knob[FW_KNOB_PRESET]=0;
            if(project_active!=slot||!ls_param[LS_PLAY]||project_epoch!=epoch)abort();
            host_frames(pass==2?3:8);
            if((rs13j_sky_state()&255u)!=(rs13j_sky_state()>>8))abort();
            seen[slot]++;
        }
    }
    for(unsigned i=0;i<64;i++)if(!seen[i])abort();
    // High-speed switches, all 16 mode pairs, with immediate audio input.
    // The mode change probe redirects the request *inside* Prepare.
    for(unsigned a=0;a<4;a++)for(unsigned b=0;b<4;b++){
        le_param[LP_LOC_MODE]=a;host_frames(4);
        le_param[LP_LOC_MODE]=b;host_frames(4);
        if(a!=b){
            rs13j_inject_sky=1;
            le_param[LP_LOC_MODE]=a;host_frames(6);
            if(rs13j_inject_sky)abort();
        }
    }
    if(rs13j_probe_sky!=12||rs13j_probe_recall<180||!ls_param[LS_PLAY])abort();
    ls_param[LS_PLAY]=0;
    // A stopped recall remains stopped; restart still works.
    in.knob[FW_KNOB_PRESET]=1;app_frame(&in);
    if(ls_param[LS_PLAY])abort();
    in.knob[FW_KNOB_PRESET]=0;in.pressed=FW_BIT(FW_BTN_PLAY);app_frame(&in);
    if(!ls_param[LS_PLAY])abort();
    host_frames(100);
    if(project_epoch!=epoch)abort();
    printf("STAGE13J PASS recalls=%u injected_sky=%u\n",rs13j_probe_recall,rs13j_probe_sky);
}
'''

def patch_pvoc(s):
    # The phase accumulator is intentionally modulo 2**16. Direct float ->
    # uint16_t is undefined when the scaled phase exceeds 65535 (confirmed
    # by ASan/UBSan during the live-switch stress). The full pitch range
    # fits comfortably in uint32_t, then unsigned narrowing is defined.
    s=replace(s,'''  num_textures_ = num_textures - 1;  // Last texture is used for storing phases.
  phases_delta_ = phases_ + size_;

  glitch_algorithm_ = 0;''',
        '''  num_textures_ = num_textures - 1;  // Last texture is used for storing phases.
  phases_delta_ = phases_ + size_;
  // These buffers may previously have held granular audio.
  fill(phases_, phases_ + size_, 0);
  fill(phases_delta_, phases_delta_ + size_, 0);

  glitch_algorithm_ = 0;''')
    return replace(s,'''    phases_[i] += static_cast<uint16_t>(
        static_cast<float>(phases_delta_[i]) * pitch_ratio);''',
        '''    phases_[i] += static_cast<uint16_t>(static_cast<uint32_t>(
        static_cast<float>(phases_delta_[i]) * pitch_ratio));''')

def patch_host(s):
    # Place after host_frames, before commands; the probe is declared in app.c.
    s=replace(s,'static void host_put32(FILE *f, uint32_t v)',HOST+'\nstatic void host_put32(FILE *f, uint32_t v)')
    return replace(s,'    if(str_eq(cmd,"stage13icheck")){',
        '    if(str_eq(cmd,"stage13jstress"))rs13j_stress();\n    if(str_eq(cmd,"stage13icheck")){')

def main(root):
    work=root/'build/stage13j';work.mkdir(parents=True,exist_ok=True)
    base=json.loads((root/'build/stage13i/verification.json').read_text())
    a=root/'firmware/apps/locus/app.c';e=root/'firmware/apps/locus/locus_engine.cc';h=root/'host/sim.c'
    src=a.read_text()
    records=lambda s:re.findall(r'\{\.raw=\{([0-9,]+)\}\}',s)
    app=patch_app(src);assert len(records(src))==64 and records(src)==records(app)
    a.write_text(app);e.write_text(patch_engine(e.read_text()));h.write_text(patch_host(h.read_text()))
    pvoc=root/'third_party/eurorack/clouds/dsp/pvoc/frame_transformation.cc'
    pvoc.write_text(patch_pvoc(pvoc.read_text()))
    build_host(root,work)
    try: result=run(root,['stage13jstress',f'wav {work/"stress.wav"}']).stdout
    except subprocess.CalledProcessError as ex:print(ex.stdout,ex.stderr);raise
    print(result,flush=True)
    m=re.search(r'STAGE13J PASS recalls=(\d+) injected_sky=(\d+)',result);assert m,result
    from stage13c_factory_qa import stats
    audio=stats(work/'stress.wav')
    assert audio['peak']>=40 and not audio['clip_samples'],audio
    (work/'stress.wav').unlink()
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    spec=importlib.util.spec_from_file_location('build',root/'tools/build.py');build=importlib.util.module_from_spec(spec);spec.loader.exec_module(build)
    build.set_app('locus');build.set_fs('48');build.PRODUCT='FM-1_902';build.VERSION='0.2';build.fm1pkg_make.SDK=None
    img,syms,dis,rt,headers=build.build_app();errors,_=build.check(img,syms,dis,rt,headers);errors+=build.mmio_check();assert not errors,errors
    from compile_reference import symbol
    ram=98304-(symbol(syms,'_bss_end')-0x01C08000);pool=344064-(symbol(syms,'_pool_end')-symbol(syms,'_pool_start'))
    assert ram>=4096 and pool>=base['pool_free'],(ram,pool,base)
    assert not list(build.OUT.rglob('*.fwsc'))
    report=dict(recall_interrupts=int(m[1]),mode_interrupts=int(m[2]),factory_records_unchanged=True,
        transport_preserved=True,spectral_phase_wrap=True,audio_peak=audio['peak'],clipping_samples=audio['clip_samples'],
        ram_free=ram,pool_free=pool,flash_free=build.APP_SLOT-len(img),app_sha256=hashlib.sha256(img).hexdigest())
    (work/'verification.json').write_text(json.dumps(report,indent=2)+'\n');print(report)

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);main(p.parse_args().reference.resolve())

#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Independent source routing candidate. Never package until native/PCM gates pass."""
import argparse,re,json,subprocess,sys,math,wave,array
from pathlib import Path
from stage13o_preset_routing import factory_data_only, masks_for_names, ASSIGNMENTS
from stage13a_presets import build_host,run
from stage13m2_followup import render,native
from stage13c_factory_qa import stats
def rep(s,a,b):
    assert s.count(a)==1,(a,s.count(a))
    return s.replace(a,b)

STORAGE=r'''
// First worker owns the current bank; second worker reads the previous.
// The parameter snapshot is dead once copied by value in rings_batch.
struct SkyRenderSnapshot { RingsTick rt; R2Tick r2; };
const int kSkyRightHead=sizeof(SkyRenderSnapshot)/sizeof(float);
static_assert(kSkyRightHead>0 && kSkyRightHead<kTick,"Sky route snapshot capacity");
'''
BUFFERS=r'''
// Native linked reserve is verified separately; no quantization of samples.
float sky_route_left[2][kMaxBatch][kTick] FW_POOL;
float sky_route_right[2][kMaxBatch][kTick-kSkyRightHead];
int sky_r1_ramp=240,sky_r2_ramp=240,sky_drum_ramp=0;
inline float sky_route_step(int& ramp,bool on) {
  if(on){if(ramp<240)++ramp;}else if(ramp>0)--ramp;
  return ramp==240?1.f:ramp*(1.f/240.f);
}
inline void sky_right_put(Batch* b,unsigned which,int t,int i,float x){
  if(i<kSkyRightHead)memcpy(reinterpret_cast<uint8_t*>(&b->snapshot[t])+i*sizeof(float),&x,sizeof x);
  else sky_route_right[which][t][i-kSkyRightHead]=x;
}
inline float sky_right_get(const Batch* b,unsigned which,int t,int i){
  if(i>=kSkyRightHead)return sky_route_right[which][t][i-kSkyRightHead];
  float x;memcpy(&x,reinterpret_cast<const uint8_t*>(&b->snapshot[t])+i*sizeof(float),sizeof x);
  return x;
}
'''
PANEL=r'''
static void rs_sky_routing_page(void){
    const int mask=le_sky_route&7;
    if(shown_page==page&&panel_values[0]==mask)return;
    panel_values[0]=mask;
    lcd_fill(0,0,240,240,C_BG);
    cv_begin(240,24,C_BG);
    cv_text(8,4,&FONT_S,"Sky Routing",C_WHITE);cv_rect(0,23,240,1,C_LINE);
    cv_blit(0,0);le_prepare();
    static const char* const labels[]={"RES 1","RES 2","DRUMS"};
    cv_begin(240,90,C_BG);
    for(int i=0;i<3;i++){
        int x=i*80,on=(mask>>i)&1;
        rs_knob_number(x+5,6,i+1,RS_PANEL_JADE);
        rs_fit(x,3,80,labels[i],C_HI);
        rs_dial(x+40,42,17,on,0,1,RS_PANEL_JADE,1);
        rs_fit(x,70,80,on?"SKY":"BYPASS",on?RS_PANEL_CHAMP:C_HI);
    }
    cv_blit(0,24);le_prepare();
}
'''
def engine_overlay(s):
    s=rep(s,"uint8_t mode, quality, freeze, grain, sky_enabled;","uint8_t mode, quality, freeze, grain, sky_enabled, sky_route;")
    s=rep(s,"struct Batch {",STORAGE+"\nstruct Batch {")
    s=rep(s,"  RingsTick rt[kMaxBatch];\n  R2Tick r2[kMaxBatch];","  SkyRenderSnapshot snapshot[kMaxBatch];")
    s=rep(s,"Batch batch[2] FW_POOL;","Batch batch[2] FW_POOL;\n"+BUFFERS)
    s,n=re.subn(r'b->(rt|r2)\[([^\]]+)\]',r'b->snapshot[\2].\1',s)
    assert n>=5,n
    s=rep(s,"    const RingsTick& rt = b->snapshot[t].rt;","""    const RingsTick rt=b->snapshot[t].rt;
    const R2Tick r2=b->snapshot[t].r2;
    const unsigned route=b->lt[t].sky_route&7u;
    const bool full=(route&3u)==3u && sky_r1_ramp==240 && sky_r2_ramp==240;
    // Legacy/full stereo path uses the original mix, without an extra copy.
    if(full)b->lt[t].sky_route|=128u;""")
    s=rep(s,"void r2_mix(const R2Tick& t, int k, float* left, float* right) {","bool r2_mix(const R2Tick& t, int k, float* left, float* right) {")
    s=rep(s,"  if(!r2_control.sounding)return;","  if(!r2_control.sounding)return false;")
    s=rep(s,"  r2_control.meter=static_cast<uint16_t>(std::min(peak,1.f)*1000.f);","  r2_control.meter=static_cast<uint16_t>(std::min(peak,1.f)*1000.f);\n  return true;")
    s=rep(s,"      r2_mix(b->snapshot[t].r2,k,&b->res_out[t][k],&b->res_aux[t][k]);","""      if(full){
        r2_mix(r2,k,&b->res_out[t][k],&b->res_aux[t][k]);
      }else{
        for(int i=0;i<kRingsBlock;++i){
          const float g=sky_route_step(sky_r1_ramp,(route&1u)!=0);
          sky_route_left[which][t][k+i]=g==0.f?0.f:b->res_out[t][k+i]*g;
          sky_right_put(b,which,t,k+i,g==0.f?0.f:b->res_aux[t][k+i]*g);
        }
        const bool active=r2_mix(r2,k,&b->res_out[t][k],&b->res_aux[t][k]);
        const float gain=r2.v[LE_R2_VOLUME]*.001f;
        for(int i=0;i<kRingsBlock;++i){
          const float g=sky_route_step(sky_r2_ramp,(route&2u)!=0);
          if(active&&gain!=0.f&&g!=0.f){
            sky_route_left[which][t][k+i]+=(gain*r2_left[i])*g;
            sky_right_put(b,which,t,k+i,sky_right_get(b,which,t,k+i)+(gain*r2_right[i])*g);
          }
        }
      }""")
    s=rep(s,"  lt->sky_enabled = le_sky_enabled != 0;","  lt->sky_enabled = le_sky_enabled != 0;\n  lt->sky_route=le_sky_route&7u;")
    s=rep(s,"volatile int16_t le_sky_enabled;","volatile int16_t le_sky_enabled;\nvolatile uint8_t le_sky_route=3;")
    s=rep(s,"  le_sky_enabled = 0;","  le_sky_enabled = 0;\n  le_sky_route=3;sky_r1_ramp=sky_r2_ramp=240;sky_drum_ramp=0;")
    # Move single drum synthesis block ahead of the Sky input. Its independent
    # track state and DRY/master gain smoothing remain in original order.
    start=s.index("    const uint32_t drum_stamp = fw_ticks();")
    end=s.index("    le_drum_ticks=fw_ticks()-drum_stamp;",start)+len("    le_drum_ticks=fw_ticks()-drum_stamp;\n")
    drum=s[start:end];s=s[:start]+s[end:]
    s=rep(s,"    const float* ra = b->res_aux[t];","    const float* ra = b->res_aux[t];\n"+drum+"""
    float sky_drum_level=drum_level;
    const bool full=(lt.sky_route&128u)!=0;
    const bool send_drum=(lt.sky_route&4u)!=0;""")
    old="""      down_x[0][kDownTaps - 1 + i] = lt.usb_loc * usb_l[i] + lt.res_loc * ro[i];
      down_x[1][kDownTaps - 1 + i] = lt.usb_loc * usb_r[i] + lt.res_loc * ra[i];"""
    # Gain expression is copied from downstream to retain exact drum balance
    # independent of the P overlay (which may change the coefficient).
    m=re.search(r'drum=MasterReverb::Guard\(drum_pcm\[i\]\*\((0\.(?:25|50)f)/32768\.f\)\*drum_level\);',s)
    assert m,"drum gain anchor"
    gain=m[1]
    s=rep(s,old,"""      const float sl=full?ro[i]:sky_route_left[which][t][i];
      const float sr=full?ra[i]:sky_right_get(b,which,t,i);
      down_x[0][kDownTaps - 1 + i] = lt.usb_loc * usb_l[i] + lt.res_loc * sl;
      down_x[1][kDownTaps - 1 + i] = lt.usb_loc * usb_r[i] + lt.res_loc * sr;
      if(send_drum||sky_drum_ramp){
        const float g=sky_route_step(sky_drum_ramp,send_drum);
        if(drum_active){
          sky_drum_level+=(lt.drum_volume-sky_drum_level)*(1.f/240.f);
          const float d=lt.res_loc*g*MasterReverb::Guard(drum_pcm[i]*(GAIN/32768.f)*sky_drum_level);
          if(d!=0.f){
            down_x[0][kDownTaps-1+i]=MasterReverb::Guard(down_x[0][kDownTaps-1+i]+d);
            down_x[1][kDownTaps-1+i]=MasterReverb::Guard(down_x[1][kDownTaps-1+i]+d);
          }
        }
      }""".replace("GAIN",gain))
    return s
def panel_overlay(s):
    s=rep(s,"P_SEQ_ROUTING, P_SCALE, P_COUNT","P_SEQ_ROUTING, P_SCALE, P_SKY_ROUTING, P_COUNT")
    s=rep(s,"    [P_SCALE] = {-1,-1,-1,-1,-1,-1,-1},","    [P_SCALE] = {-1,-1,-1,-1,-1,-1,-1},\n    [P_SKY_ROUTING] = {-1,-1,-1,-1,-1,-1,-1},")
    s=rep(s,'"Mixer", "Sequencer Routing", "Scale" };','"Mixer", "Sequencer Routing", "Scale", "Sky Routing" };')
    s=rep(s,"page==P_LOC_B ? P_REVERB :","page==P_LOC_B ? P_SKY_ROUTING : page==P_SKY_ROUTING ? P_REVERB :")
    s=rep(s,"fw_led_button(FW_BTN_FX, page == P_LOC_A || page == P_LOC_B || page == P_REVERB || page == P_REV_SENDS);","fw_led_button(FW_BTN_FX, page == P_LOC_A || page == P_LOC_B || page == P_SKY_ROUTING || page == P_REVERB || page == P_REV_SENDS);")
    s=rep(s,"static void draw_page(void)",PANEL+"\nstatic void draw_page(void)")
    s=rep(s,"    if(page==P_REVERB||page==P_REV_SENDS){rs_mfx_page();shown_page=page;return;}","    if(page==P_SKY_ROUTING){rs_sky_routing_page();shown_page=page;return;}\n    if(page==P_REVERB||page==P_REV_SENDS){rs_mfx_page();shown_page=page;return;}")
    s=rep(s,"    }else if(page==P_REVERB||page==P_REV_SENDS){","""    }else if(page==P_SKY_ROUTING){
        if(!changing_page){
            for(unsigned k=0;k<3;k++){
                int delta=in->knob[FW_KNOB_1+k];
                if(delta>0)le_sky_route|=1u<<k;
                else if(delta<0)le_sky_route&=~(1u<<k);
            }
        }
    }else if(page==P_REVERB||page==P_REV_SENDS){""")
    s=rep(s,"p->r2_standard=rs_r2_standard;for(unsigned i=0;i<3;i++)p->reserved[i]=(uint8_t)le_mfx_get(i);","p->r2_standard=rs_r2_standard;for(unsigned i=0;i<3;i++)p->reserved[i]=(uint8_t)(le_mfx_get(i)|(((le_sky_route^3u)>>i&1u)<<7));")
    s=rep(s,"rs_r2_standard=p->r2_standard&3u;le_mfx_set(0,p->reserved[0]==3?2:p->reserved[0]);for(unsigned i=1;i<3;i++)le_mfx_set(i,p->reserved[i]);","""rs_r2_standard=p->r2_standard&3u;
    uint8_t sky_mask=3;
    for(unsigned i=0;i<3;i++)sky_mask^=((p->reserved[i]>>7)&1u)<<i;
    le_sky_route=sky_mask;
    int mfx=p->reserved[0]&127;le_mfx_set(0,mfx==3?2:mfx);
    for(unsigned i=1;i<3;i++)le_mfx_set(i,p->reserved[i]&127);""")
    return s
def apply(root):
    e=root/'firmware/apps/locus/locus_engine.cc';h=root/'firmware/apps/locus/locus.h';a=root/'firmware/apps/locus/app.c'
    en=engine_overlay(e.read_text());he=rep(h.read_text(),"extern volatile int16_t le_sky_enabled;","extern volatile int16_t le_sky_enabled;\nextern volatile uint8_t le_sky_route;")
    app=factory_data_only(panel_overlay(a.read_text()))
    # Fail-before-write: all anchors and revised factory records must match.
    e.write_text(en);h.write_text(he);a.write_text(app)
HOST=r'''
    if(str_eq(cmd,"stage13ocheck")){
        fw_input_t in={0};in.master=800;page=P_LOC_B;panel_bank=1;
        in.pressed=FW_BIT(FW_BTN_FX);app_frame(&in);
        if(page!=P_SKY_ROUTING)abort();
        in.pressed=0;le_sky_route=0;
        for(int k=0;k<3;k++){
            in.knob[FW_KNOB_1+k]=1;app_frame(&in);in.knob[FW_KNOB_1+k]=0;
            if(le_sky_route!=(1u<<(k+1))-1u)abort();
        }
        for(int k=0;k<3;k++){
            in.knob[FW_KNOB_1+k]=-1;app_frame(&in);in.knob[FW_KNOB_1+k]=0;
            if(le_sky_route!=(7u&~((1u<<(k+1))-1u)))abort();
        }
        in.pressed=FW_BIT(FW_BTN_FX);app_frame(&in);
        if(page!=P_REVERB)abort();
        for(unsigned k=0;k<64;k++){
            project_slot=k;
            if(!project_load_slot()||ls_param[LS_PLAY])abort();
            printf("STAGE13O MASK %u %u\n",k+1,(unsigned)le_sky_route);
        }
        for(unsigned k=0;k<8;k++){
            project_slot=64+k;le_sky_route=k;
            le_mfx_set(0,4);le_mfx_set(1,31+k);le_mfx_set(2,81-k);
            if(!project_save())abort();
            le_sky_route=7-k;le_mfx_set(0,0);ls_param[LS_PLAY]=1;
            if(!project_load_slot()||le_sky_route!=k||ls_param[LS_PLAY]||
               le_mfx_get(0)!=4||le_mfx_get(1)!=31+k||le_mfx_get(2)!=81-k)abort();
        }
        puts("STAGE13O UI AND STORAGE PASS");
    }
    if(str_eq(cmd,"stage13osource")){
        int mask=atoi(a),src=atoi(b);
        ls_param[LS_PLAY]=0;
        le_sky_route=mask;le_sky_enabled=1;
        le_param[LP_USB_LOC]=0;le_param[LP_RES_LOC]=1000;
        le_param[LP_RES_EXCITE]=0;
        le_r2_set(LE_R2_VOLUME,700);le_drum_volume=800;
        host_frames(40);le_sky_route_probe=0.f;
        if(src==0)le_event(LE_EV_STRUM,60);
        if(src==1)le_r2_event(60,1);
        if(src==2)le_drum_hit(0,110);
        host_frames(100);
        printf("STAGE13O INPUT %d %d %.9g\n",mask,src,le_sky_route_probe);
    }
    if(str_eq(cmd,"stage13omask"))le_sky_route=atoi(a)&7;
'''
def verify(root):
    work=root/'build/stage13o';work.mkdir(parents=True,exist_ok=True)
    base=json.loads((root/'build/stage13n/verification.json').read_text())
    assert base['stops_on_recall'] and base['recalls']==192
    before,_=render(root,work)
    apply(root)
    after,_=render(root,work)
    selected={x[0] for x in ASSIGNMENTS}
    changed={i+1 for i,(a,b) in enumerate(zip(before,after)) if a!=b}
    assert not changed-selected,(changed-selected)
    app=root/'firmware/apps/locus/app.c';host=root/'host/sim.c'
    engine=root/'firmware/apps/locus/locus_engine.cc';header=root/'firmware/apps/locus/locus.h'
    names=json.loads('['+re.search(r'rs_factory_names\[64\]=\{([^\n]+)\};',app.read_text())[1]+']')
    raw=host.read_text();en=engine.read_text();he=header.read_text()
    anchor='    if (str_eq(cmd, "rdeja"))'
    host.write_text(rep(raw,anchor,HOST+anchor))
    engine.write_text(rep(rep(en,'volatile uint8_t le_sky_route=3;','volatile uint8_t le_sky_route=3;\nfloat le_sky_route_probe;'), '    downsample();','''    for(int i=0;i<kTick;++i)for(int ch=0;ch<2;++ch)
      le_sky_route_probe=std::max(le_sky_route_probe,fabsf(down_x[ch][kDownTaps-1+i]));
    downsample();'''))
    header.write_text(rep(he,'extern volatile uint8_t le_sky_route;','extern volatile uint8_t le_sky_route;\nextern float le_sky_route_probe;'))
    try:
        build_host(root,work)
        out=run(root,['stage13ocheck']).stdout;print(out,flush=True)
        assert 'STAGE13O UI AND STORAGE PASS' in out,out
        masks=[int(m[1]) for m in re.findall(r'STAGE13O MASK (\d+) (\d+)',out)]
        assert masks==masks_for_names(names),(masks,masks_for_names(names))
        inputs=[]
        for mask in range(8):
            for src in range(3):
                out=run(root,['master 800',f'stage13osource {mask} {src}']).stdout
                m=re.search(r'STAGE13O INPUT \d+ \d+ (\S+)',out);assert m,out
                peak=float(m[1])
                assert math.isfinite(peak)
                assert (peak>1e-6 if mask&(1<<src) else peak<=1e-7),(mask,src,peak)
                inputs.append(dict(mask=mask,source=src,peak=peak))
        # Wide feedback candidates: actual factory state, then live changes
        # through all eight source combinations. No extra processor instance.
        path=work/'stress.wav'
        rows=[]
        for slot in sorted(selected):
            lines=['master 800','frames 10',f'knob PRESET {slot}','frames 3',
                   'btn PLAY','frames 1','btn PLAY up','frames 7200']
            run(root,lines+[f'wav {path}']);v=stats(path)
            assert v['clip_samples']==0 and v['peak']>=40 and v['rms']>=3 and max(v['window_rms'][-20:])>=3,(slot,v)
            with wave.open(str(path),'rb') as w:
                assert w.getnchannels()==2 and w.getnframes()>=108*w.getframerate()
                x=array.array('h',w.readframes(w.getnframes()))
            if sys.byteorder!='little':x.byteswap()
            stereo=math.sqrt(sum((a-b)**2 for a,b in zip(x[::2],x[1::2]))/(len(x)//2))
            assert stereo>=3,(slot,stereo)
            rows.append(dict(slot=slot,seconds=108,peak=v['peak'],rms=v['rms'],stereo=stereo,clips=v['clip_samples']))
            path.unlink()
        lines=['master 800','frames 10','knob PRESET 26','frames 3','btn PLAY','frames 1','btn PLAY up']
        for k in range(160):lines += [f'stage13omask {(k*5)%8}','frames 2']
        lines+=['frames 500',f'wav {path}']
        run(root,lines);transition=stats(path);assert transition['clip_samples']==0,transition
        path.unlink()
    finally:
        host.write_text(raw);engine.write_text(en);header.write_text(he)
    subprocess.run([sys.executable,'tools/sim.py','--test'],cwd=root,check=True)
    final=native(root)
    assert final['ram_free']>=4096 and final['pool_free']>=8192,final
    result=dict(final=final,baseline=base['final'],exact_pcm_unselected=50,changed_slots=sorted(changed),
                routes=inputs,ui_storage_pass=True,selected_sustained=rows,transition_steps=160,
                transition_clips=transition['clip_samples'],package_created=False)
    (work/'verification.json').write_text(json.dumps(result,indent=2)+'\n')
    print('STAGE13O NATIVE CANDIDATE VERIFIED',json.dumps(result),flush=True)
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('reference',type=Path);p.add_argument('--apply',action='store_true');args=p.parse_args()
    if args.apply:apply(args.reference.resolve())
    else:verify(args.reference.resolve())

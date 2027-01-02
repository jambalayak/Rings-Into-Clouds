# SPDX-License-Identifier: GPL-3.0-only
"""Stage14D: independent instrument level gains before the common FX buses."""
import stage14c_living_controls as previous
def replace(s,a,b):
    assert s.count(a)==1, a
    return s.replace(a,b)
def patch(s):
    s=previous.patch(s)
    # Remove redundant storage specifier tolerated by the previous compiler.
    s=s.replace("static /* 0 idle, 1 down", "/* 0 idle, 1 down")
    s=replace(s,'"RES>OUT"','"R1 LEVEL"')
    return replace(s,'"Stage 14C",RS_PANEL_CHAMP','"Stage 14D",RS_PANEL_CHAMP')
def header_patch(s):
    s=previous.header_patch(s)
    return replace(s,'LP_RES_OUT,         /* the resonator straight to the outputs */','LP_RES_OUT,         /* R1 level before the shared dry and Sky buses */')
def engine_patch(s):
    s=previous.engine_patch(s)
    # Reuse the existing per-tick snapshot and buffers. Gain each voice
    # independently before summing; no new per-sample or shared state.
    s=replace(s,'      r2_mix(b->r2[t],k,&b->res_out[t][k],&b->res_aux[t][k]);','''      const float r1_gain = b->lt[t].res_out;
      for (int i=k; i<k+kRingsBlock; ++i) {
        b->res_out[t][i] *= r1_gain;
        b->res_aux[t][i] *= r1_gain;
      }
      // R2 already applies its own volume inside r2_mix. Both the direct
      // mix and the existing shared Sky send now receive the post-fader sum.
      r2_mix(b->r2[t],k,&b->res_out[t][k],&b->res_aux[t][k]);''')
    for ch,src in ((0,'ro'),(1,'ra')):
        a=f'lt.res_out * {src}[i]'
        assert s.count(a)==2
        s=s.replace(a,f'{src}[i]')
    return s
COMMAND=previous.COMMAND
PASS_TAG=previous.PASS_TAG
HOST=previous.HOST+r'''
    if(str_eq(cmd,"stage14dsolo")){
        // Fresh host process, no sequencer/drums/USB or master FX.
        // a=source (1=R1,2=R2,3=both), b=R1 level, c=R2 level.
        ls_param[LS_PLAY]=0;
        prm_set(O_RES_OUT,atoi(b));le_r2_set(LE_R2_VOLUME,atoi(c));
        prm_set(D_VOLUME,0);prm_set(O_USB_OUT,0);prm_set(O_USB_LOC,0);prm_set(O_USB_RES,0);
        prm_set(R_MODEL,0);le_param[LP_RES_EXCITE]=0;
        le_mfx_set(0,0);prm_set(G_MASTER_ENABLE,0);
        prm_set(O_RES_LOC,700);prm_set(O_LOC_OUT,700);prm_set(L_BLEND,1000);
        host_frames(20);
        int source=atoi(a);
        if(source&1)le_event(LE_EV_STRUM|LE_EV_PITCH,60);
        if(source&2&&!le_r2_event(67,1))abort();
        host_frames(100);
    }
    if(str_eq(cmd,"stage14dsky")){
        ls_param[LS_PLAY]=0;prm_set(O_RES_OUT,0);le_r2_set(LE_R2_VOLUME,0);
        prm_set(D_VOLUME,0);prm_set(O_USB_OUT,0);prm_set(O_USB_LOC,0);prm_set(O_USB_RES,0);
        prm_set(G_MASTER_ENABLE,0);le_mfx_set(0,0);
        le_sky_enabled=0;prm_set(L_MODE,atoi(b));
        host_frames(20);le_sky_enabled=atoi(a);
    }
'''

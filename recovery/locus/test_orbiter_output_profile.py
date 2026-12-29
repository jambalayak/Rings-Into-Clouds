#!/usr/bin/env python3
"""Compile actual packed-routing and CV helpers; exhaust default gate parity."""
import os, subprocess, tempfile
from pathlib import Path
from orbiter_output_profile import PACK, TRANSPORT, DIRECT
src=r'''
#include <cassert>
#include <cstdint>
enum { OP_STRUM, OP_PITCH, OP_DRUM, OP_MOD, OP_COUNT };
volatile int16_t orb_param[OP_COUNT];
enum { RS_DRUM_OFF, RS_DRUM_STANDARD, RS_DRUM_ORBITER };
struct rs_orbiter_event_t { uint8_t x[4],t1,t2,t3; };
enum { RS_CV_DESTINATIONS=13,LS_PLAY=0 };
volatile int16_t ls_param[1];
volatile struct { uint8_t x[4]; } orb_view;
int32_t rs_mod_sum[RS_CV_DESTINATIONS];
'''+PACK+TRANSPORT+DIRECT+r'''
int main() {
  for(unsigned i=0;i<8;i++){
    rs_orbiter_event_t o={{13,107,47,91},uint8_t(i&1),uint8_t((i>>1)&1),uint8_t((i>>2)&1)};
    assert(rs_orb_gate_count(&o,ORB_STRUM)==o.t1+o.t3);
    assert(rs_orb_gate_count(&o,ORB_ENV)==o.t1+o.t3);
    assert(rs_orb_gate_count(&o,ORB_SKY)==0);
    assert(rs_orb_routed_pitch(&o)==60+(13+107-128)*12/128);
    assert(rs_orb_routed_drums(RS_DRUM_ORBITER,255,&o)==((o.t1?1u<<(13&7):0)|(o.t3?1u<<(107&7):0)));
    assert(rs_orb_routed_drums(RS_DRUM_STANDARD,0x55,&o)==0x55);
    assert(!rs_orb_routed_drums(RS_DRUM_OFF,255,&o));
  }
  for(unsigned i=0;i<7;i++)for(unsigned d=0;d<16;d++){
    for(unsigned j=0;j<7;j++)rs_orb_set_dest(j,0);
    rs_orb_set_source(OP_STRUM,1);rs_orb_set_source(OP_PITCH,1);rs_orb_set_source(OP_DRUM,2);
    rs_orb_set_dest(i,d);
    for(unsigned j=0;j<7;j++)assert(rs_orb_dest(j)==(i==j?d:0));
    assert(rs_orb_source(OP_STRUM)==1&&rs_orb_source(OP_PITCH)==1&&rs_orb_source(OP_DRUM)==2);
    rs_orb_set_source(OP_STRUM,0);rs_orb_set_source(OP_PITCH,0);rs_orb_set_source(OP_DRUM,0);
    assert(rs_orb_dest(i)==d);
  }
  rs_orbiter_event_t o={{0,127,64,96},1,1,1};
  rs_orb_set_dest(0,ORB_OFF);rs_orb_set_dest(1,ORB_STRUM);rs_orb_set_dest(2,ORB_SKY);
  assert(rs_orb_gate_count(&o,ORB_STRUM)==1&&rs_orb_gate_count(&o,ORB_SKY)==1);
  assert(rs_orb_gate_count(&o,ORB_ENV)==0&&rs_orb_direct_active());
  rs_orb_set_dest(0,ORB_KICK);rs_orb_set_dest(1,ORB_KICK+7);rs_orb_set_dest(2,ORB_RANDOM_DRUM);
  assert(rs_orb_routed_drums(RS_DRUM_ORBITER,0,&o)==129);
  for(unsigned i=3;i<7;i++)rs_orb_set_dest(i,ORB_OFF);
  assert(rs_orb_routed_pitch(&o)==60);
  rs_orb_set_dest(4,2);assert(rs_orb_routed_pitch(&o)==71);
  rs_orb_set_dest(6,2);assert(rs_orb_routed_pitch(&o)==68);
  rs_orb_set_dest(3,3);rs_orb_set_dest(5,15);rs_orb_set_dest(6,3);
  orb_param[OP_MOD]=500;ls_param[LS_PLAY]=1;orb_view.x[0]=96;orb_view.x[2]=32;orb_view.x[3]=80;
  rs_orb_direct_cv();
  assert(rs_mod_sum[0]==(32+16)*512*50&&rs_mod_sum[12]==-32*512*50);
  for(unsigned i=1;i<12;i++)assert(!rs_mod_sum[i]);
  ls_param[LS_PLAY]=0;rs_orb_direct_cv();assert(rs_mod_sum[0]==48*512*50);
}
'''
with tempfile.TemporaryDirectory() as work:
    p=Path(work)
    (p/"routing.cpp").write_text(src)
    subprocess.run([os.getenv("CXX","c++"),"-std=c++11","-O2","-fsanitize=address,undefined","-fno-sanitize-recover=all",str(p/"routing.cpp"),"-o",str(p/"routing")],check=True)
    subprocess.run([str(p/"routing")],check=True)
print("PASS production packed routing: defaults, 112 independent assignments, shared source isolation, gate/drum/pitch fan-in and direct CV")

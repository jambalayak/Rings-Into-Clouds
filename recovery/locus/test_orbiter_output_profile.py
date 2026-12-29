#!/usr/bin/env python3
"""Compile actual packed-routing and CV helpers; verify explicit defaults and migration."""
import os, subprocess, tempfile
from pathlib import Path
from orbiter_output_profile import PACK, TRANSPORT, DIRECT, OUTPUTS
src=r'''
#include <cassert>
#include <cstdint>
#include <cstring>
enum { OP_STRUM, OP_PITCH, OP_DRUM, OP_RATE, OP_JITTER, OP_DEJA, OP_DENSITY, OP_LENGTH, OP_STEPS, OP_SPREAD, OP_BIAS, OP_MOD, OP_COUNT };
volatile int16_t orb_param[OP_COUNT];
enum { RS_DRUM_OFF, RS_DRUM_STANDARD, RS_DRUM_ORBITER };
struct rs_orbiter_event_t { uint8_t x[4],t1,t2,t3; };
enum { RS_CV_DESTINATIONS=13,LS_PLAY=0 };
volatile int16_t ls_param[1];
volatile struct { uint8_t x[4]; } orb_view;
int32_t rs_mod_sum[RS_CV_DESTINATIONS];
'''+PACK+TRANSPORT+DIRECT+r'''
// Capture the production output renderer's real text, geometry and encoder badges.
enum { C_BG=0,C_LINE=1,C_WHITE=2,RS_PANEL_JADE=3,RS_PANEL_LILAC=4,RS_PANEL_CHAMP=5 };
int FONT_O=0;
unsigned panel_bank;
unsigned labels, destinations, secondary, badges, groups;
const unsigned order[]={0,1,2,6,3,4,5};
const int starts[]={0,33,66,100,140,173,206};
const char* expected_names[]={"T1","T2","T3","Y","X1","X2","X3"};
const char* expected_dest[]={"R STR","CLK","D RIM","S FDB","R FRQ","S POS","S DNS"};
void cv_begin(int w,int h,int){assert(w==240&&h==55);}
void cv_rect(int,int,int,int,int){}
int text_w(const int*,const char* s){return (int)strlen(s)*5;}
int sky_ink(int ink,unsigned){return ink;}
void cv_text(int x,int y,const int* f,const char* s,int ink){
  if(y==1){
      const char* names[]={"TRIGGERS","MOD","PITCH / CV"};
      const int starts[]={0,100,140}, widths[]={100,40,100};
      const int colors[]={RS_PANEL_JADE,RS_PANEL_CHAMP,RS_PANEL_LILAC};
      unsigned g=groups/2;assert(g<3&&f==&FONT_O&&ink==colors[g]&&!strcmp(s,names[g]));
      assert(x==starts[g]+(widths[g]-text_w(f,s)-1)/2+(int)(groups%2));++groups;return;
  }
  const unsigned slot=y==15?labels++:y==28?destinations++:secondary++;
  assert(slot<7&&(y==15||y==28||y==41));
  const int w=slot==3?40:33;
  assert(x==starts[slot]+(w-text_w(f,s))/2);
  assert(!strcmp(s,y==15?expected_names[slot]:y==28?expected_dest[slot]:"OFF"));
  assert(f==&FONT_O);
  assert(ink==(y==15?C_WHITE:slot<3?RS_PANEL_JADE:slot==3?RS_PANEL_CHAMP:RS_PANEL_LILAC));
}
void rs_knob_number(int x,int y,unsigned k,int ink){
  const unsigned slot=(panel_bank&1)?badges:badges+3;
  assert(panel_bank>=3&&panel_bank<=6&&slot<7&&x==starts[slot]+1&&y==15&&k==badges+1);
  assert(ink==(slot<3?RS_PANEL_JADE:slot==3?RS_PANEL_CHAMP:RS_PANEL_LILAC));++badges;
}
void cv_blit(int x,int y){assert(x==0&&y==185);}
void le_prepare(){}
'''+OUTPUTS+r'''
static void test_menu_order(){
  // Independent expected label sequences, not derived from route IDs.
  const char* triggers[]={"OFF","R STR","S TRG","D KCK","D SNR","D HCL","D HOP","D TOM","D CLP","D BEL","D RIM","D RND","ENV","CLK"};
  const char* cvs[]={"OFF","R PIT","R FRQ","R STR","R BRI","R DMP","R POS","S PIT","S BLD","S DNS","S FDB","S POS","S SIZ","S SPR","S TEX"};
  for(unsigned i=0;i<7;i++){
    const unsigned count=i<3?14:15;
    const char* const* expected=i<3?triggers:cvs;
    unsigned seen=0;
    for(unsigned j=0;j<count;j++){
      const unsigned d=rs_orb_menu_dest(i,j);
      assert(d>=1&&d<=count&&!(seen&(1u<<d)));
      seen|=1u<<d;
      assert(!strcmp(rs_orb_dest_name(i,d),expected[j]));
      assert(rs_orb_menu_step(i,d,0)==d);
      for(int delta=-20;delta<=20;delta++){
        int next=(int)j+delta;
        if(next<0)next=0;
        if(next>=(int)count)next=(int)count-1;
        assert(rs_orb_menu_step(i,d,delta)==rs_orb_menu_dest(i,(unsigned)next));
      }
    }
    assert(seen==((1u<<(count+1))-2u));
  }
}
static void test_panel_order(){
  const unsigned d[]={2,5,13,3,8,11,15};
  rs_orb_set_source(OP_STRUM,1);rs_orb_set_source(OP_PITCH,1);rs_orb_set_source(OP_DRUM,2);
  for(unsigned i=0;i<7;i++)rs_orb_set_dest(i,d[i]);
  const int16_t saved[]={orb_param[0],orb_param[1],orb_param[2]};
  for(unsigned slot=0;slot<7;slot++){
    assert(rs_orb_panel_output(slot)==order[slot]);
    assert(rs_orb_dest(rs_orb_panel_output(slot))==d[order[slot]]);
  }
  for(panel_bank=0;panel_bank<7;panel_bank++){
    labels=destinations=secondary=badges=groups=0;
    rs_orb_outputs();
    assert(labels==7&&destinations==7&&secondary==7&&groups==6);
    assert(badges==((panel_bank==3||panel_bank==5)?3u:(panel_bank==4||panel_bank==6)?4u:0u));
    for(unsigned i=0;i<3;i++)assert(orb_param[i]==saved[i]);
  }
}
static void test_second_routes(){
  for(unsigned i=0;i<7;i++)assert(rs_orb_second(i)==ORB_OFF);
  for(unsigned i=0;i<7;i++){
    rs_orb_set_dest(i,ORB_OFF);
    rs_orb_set_control(OP_RATE+i,999-i);
  }
  for(unsigned i=0;i<7;i++)for(unsigned d=1;d<=(i<3?14u:15u);d++){
    rs_orb_set_route(i,1,d);
    for(unsigned j=0;j<7;j++){
      assert(rs_orb_dest(j)==ORB_OFF);
      assert(rs_orb_second(j)==(i==j?d:ORB_OFF));
      assert(rs_orb_control(OP_RATE+j)==999-j);
    }
    rs_orb_set_control(OP_RATE+i,123);
    assert(rs_orb_second(i)==d);
    rs_orb_set_control(OP_RATE+i,999-i);
    rs_orb_set_route(i,1,ORB_OFF);
  }
  rs_orbiter_event_t o={{0,127,64,96},1,1,1};
  rs_orb_set_dest(0,ORB_STRUM);rs_orb_set_route(0,1,ORB_STRUM);
  rs_orb_set_route(1,1,ORB_STRUM);
  assert(rs_orb_gate_count(&o,ORB_STRUM)==2);
  rs_orb_set_dest(0,ORB_KICK);rs_orb_set_route(0,1,ORB_KICK+1);
  assert(rs_orb_routed_drums(RS_DRUM_ORBITER,0,&o)==3);
  rs_orb_set_dest(3,2);rs_orb_set_route(3,1,2);rs_orb_set_route(4,1,2);
  assert(rs_orb_routed_pitch(&o)==60);
  rs_orb_set_dest(3,3);rs_orb_set_route(3,1,4);
  rs_orb_set_dest(4,5);rs_orb_set_route(4,1,5);
  ls_param[LS_PLAY]=1;orb_view.x[0]=96;orb_view.x[1]=80;
  for(int legacy=0;legacy<=1000;legacy+=250){
    orb_param[OP_MOD]=legacy;
    memset(rs_mod_sum,0,sizeof rs_mod_sum);rs_orb_direct_cv();
    assert(rs_mod_sum[0]==32*51200&&rs_mod_sum[1]==32*51200&&rs_mod_sum[2]==16*51200);
  }
  // An explicit OFF disconnects the output even at a nonzero old depth.
  rs_orb_set_dest(3,ORB_OFF);rs_orb_set_route(3,1,ORB_OFF);
  memset(rs_mod_sum,0,sizeof rs_mod_sum);rs_orb_direct_cv();
  assert(!rs_mod_sum[0]&&!rs_mod_sum[1]&&rs_mod_sum[2]==16*51200);
  for(unsigned i=0;i<7;i++){rs_orb_set_route(i,1,ORB_OFF);rs_orb_set_dest(i,ORB_OFF);}
  for(unsigned i=0;i<OP_COUNT;i++)orb_param[i]=0;memset(rs_mod_sum,0,sizeof rs_mod_sum);
}
static void test_scale(){
  const unsigned counts[]={12,12,12,7,12,12};
  const unsigned mask_at64[]={0xab5,0x5ad,0x2a5,0x33,0x9b3,0x6ac};
  for(unsigned s=0;s<6;s++){
    assert(rs_orb_scale_count[s]==counts[s]);
    assert(rs_orb_scale_mask(s,1)==(1u<<counts[s])-1);
    assert(rs_orb_scale_mask(s,7)==1);
    for(unsigned l=2;l<=7;l++)assert(!(rs_orb_scale_mask(s,l)&~rs_orb_scale_mask(s,l-1)));
    for(unsigned l=1;l<=7;l++)for(int c=-1200;c<=1200;c+=7){
      int q=rs_orb_quantize_cents(c,s,l),pitch=(q%1200+1200)%1200;
      unsigned found=0;for(unsigned j=0;j<counts[s];j++)
        found|=(rs_orb_scale_mask(s,l)&(1u<<j))&&rs_orb_scale_cents[s][j]==pitch;
      assert(found);
      assert(rs_orb_quantize_cents(q,s,l)==q);
      assert(rs_orb_quantize_cents(c+1200,s,l)==q+1200);
    }
    rs_orb_set_dest(6,15);rs_orb_set_source(OP_DRUM,2);rs_orb_set_scale(s);
    assert(rs_orb_scale()==s&&rs_orb_dest(6)==15&&rs_orb_source(OP_DRUM)==2);
  }
  assert(rs_orb_scale_mask(0,4)==0xab5 && rs_orb_scale_mask(1,4)==0x5ad && rs_orb_scale_mask(2,4)==0x2a5);
  assert(rs_orb_quantize_cents(153,3,1)==153);
  assert(rs_orb_quantize_cents(386,4,1)==386);
  assert(rs_orb_quantize_cents(204,5,1)==204);
  orb_param[OP_DRUM]=2|(15<<2);rs_orb_set_control(OP_STEPS,226);rs_orb_set_route(5,1,12);
  rs_orb_migrate_scale();assert(rs_orb_scale()==0&&rs_orb_control(OP_STEPS)==500&&rs_orb_second(5)==12&&rs_orb_dest(6)==15);
  for(unsigned i=0;i<OP_COUNT;i++)orb_param[i]=0;
}
int main() {
  test_scale();
  test_second_routes();
  const unsigned defaults[]={2,5,1,2,1,1,1};
  // Zero-valued old projects become explicit, retaining all source bits.
  rs_orb_set_source(OP_STRUM,1);rs_orb_set_source(OP_PITCH,1);rs_orb_set_source(OP_DRUM,2);
  rs_orb_migrate_destinations();
  for(unsigned i=0;i<7;i++){
    assert(rs_orb_dest(i)==defaults[i]);
    assert(((unsigned)orb_param[rs_orb_word(i)]>>rs_orb_shift(i)&15u)==defaults[i]);
  }
  assert(rs_orb_source(OP_STRUM)==1&&rs_orb_source(OP_PITCH)==1&&rs_orb_source(OP_DRUM)==2);
  for(unsigned i=0;i<8;i++){
    rs_orbiter_event_t o={{13,107,47,91},uint8_t(i&1),uint8_t((i>>1)&1),uint8_t((i>>2)&1)};
    assert(rs_orb_gate_count(&o,ORB_STRUM)==o.t1);
    assert(rs_orb_gate_count(&o,ORB_ENV)==0);
    assert(rs_orb_gate_count(&o,ORB_SKY)==0);
    assert(rs_orb_routed_pitch(&o)==60+(13-64)*12/64);
    assert(rs_orb_routed_drums(RS_DRUM_ORBITER,255,&o)==0);
    assert(rs_orb_routed_drums(RS_DRUM_STANDARD,0x55,&o)==0x55);
    assert(!rs_orb_routed_drums(RS_DRUM_OFF,255,&o));
  }
  orb_param[OP_MOD]=500;ls_param[LS_PLAY]=1;
  for(unsigned i=0;i<4;i++)orb_view.x[i]=127;
  rs_orb_direct_cv();
  for(unsigned i=0;i<RS_CV_DESTINATIONS;i++)assert(!rs_mod_sum[i]);
  assert(!rs_orb_direct_active());
  for(unsigned i=0;i<7;i++)for(unsigned d=1;d<=(i<3?14u:15u);d++){
    for(unsigned j=0;j<7;j++)rs_orb_set_dest(j,ORB_OFF);
    rs_orb_set_source(OP_STRUM,1);rs_orb_set_source(OP_PITCH,1);rs_orb_set_source(OP_DRUM,2);
    rs_orb_set_dest(i,d);
    rs_orb_migrate_destinations();
    for(unsigned j=0;j<7;j++)assert(rs_orb_dest(j)==(i==j?d:ORB_OFF));
    assert(strcmp(rs_orb_dest_name(i,d),"AUT")&&strcmp(rs_orb_dest_full(i,d),"AUTO"));
    assert(rs_orb_source(OP_STRUM)==1&&rs_orb_source(OP_PITCH)==1&&rs_orb_source(OP_DRUM)==2);
    rs_orb_set_source(OP_STRUM,0);rs_orb_set_source(OP_PITCH,0);rs_orb_set_source(OP_DRUM,0);
    assert(rs_orb_dest(i)==d);
  }
  // Mixed legacy zeros and explicit assignments, including explicit OFF.
  orb_param[OP_STRUM]=(int16_t)(1u|(ORB_OFF<<2)|(ORB_KICK<<10));
  orb_param[OP_PITCH]=(int16_t)(1u|(8u<<6));
  orb_param[OP_DRUM]=(int16_t)(2u|(5u<<2));
  rs_orb_migrate_destinations();
  const unsigned mixed[]={ORB_OFF,ORB_CLOCK,ORB_KICK,2,8,ORB_OFF,5};
  for(unsigned i=0;i<7;i++)assert(rs_orb_dest(i)==mixed[i]);
  const int16_t saved[]={orb_param[0],orb_param[1],orb_param[2]};
  rs_orb_migrate_destinations();
  for(unsigned i=0;i<3;i++)assert(orb_param[i]==saved[i]);
  assert(rs_orb_source(OP_STRUM)==1&&rs_orb_source(OP_PITCH)==1&&rs_orb_source(OP_DRUM)==2);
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
  assert(rs_mod_sum[0]==(32+16)*51200&&rs_mod_sum[12]==-32*51200);
  for(unsigned i=1;i<12;i++)assert(!rs_mod_sum[i]);
  ls_param[LS_PLAY]=0;rs_orb_direct_cv();assert(rs_mod_sum[0]==48*51200);
  test_panel_order();
  test_menu_order();
}
'''
with tempfile.TemporaryDirectory() as work:
    p=Path(work)
    (p/"routing.cpp").write_text(src)
    subprocess.run([os.getenv("CXX","c++"),"-std=c++11","-O2","-fsanitize=address,undefined","-fno-sanitize-recover=all",str(p/"routing.cpp"),"-o",str(p/"routing")],check=True)
    subprocess.run([str(p/"routing")],check=True)
print("PASS production packed routing: explicit defaults, zero migration, 102 independent assignments, shared source isolation, gate/drum/pitch fan-in, full-depth direct CV independent of legacy depth, OFF, actual Stage 10X enlarged dual-row geometry/badges, 102 secondary assignments and fan-out, custom menus, 4182 encoder deltas and unchanged packed storage")

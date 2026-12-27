#include "master_reverb.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <chrono>
static MasterReverb rev;
int main() {
  float l,r;
  for(int i=0;i<48000;++i) {
    rev.Process(0.5f,-0.3f,0.f,0.5f,&l,&r);
    assert(l==0.f && r==0.f);
  }
  double energy=0, stereo=0;
  for(int i=0;i<48000;++i) {
    rev.Process(i<2400?0.4f:0.f,i<2400?0.1f:0.f,i<2400?1.f:0.f,0.9f,&l,&r);
    assert(std::isfinite(l)&&std::isfinite(r));
    assert(std::abs(l)<=0.7f&&std::abs(r)<=0.7f);
    if(i>=2400)energy+=l*l+r*r;
    stereo+=(l-r)*(l-r);
  }
  assert(energy>0.01 && stereo>0.01);
  for(int i=0;i<480000;++i)rev.Process(0,0,0,0.5f,&l,&r);
  assert(l==0.f&&r==0.f);
  double bins[4]={},diff=0,total=0;
  auto begin=std::chrono::steady_clock::now();
  for(int i=0;i<192000;++i){
    float x=i<4800?0.25f*std::sin(i*0.071f):0.f;
    rev.Process(x,x,i<4800?1.f:0.f,1.f,&l,&r);
    if(i>=4800){unsigned k=(i-4800)/48000;bins[k]+=l*l+r*r;diff+=(l-r)*(l-r);total+=l*l+r*r;}
  }
  auto us=std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now()-begin).count();
  std::printf("Mono excitation stereo difference ratio %.6f; tail energies %.9f %.9f %.9f %.9f; host ns/sample %.2f\\n",diff/total,bins[0],bins[1],bins[2],bins[3],us*1000.0/192000);
  assert(total>0.01 && diff/total>0.05);
  assert(bins[1]>bins[0]*0.00001);
  std::printf("PASS: default bypass, stereo output, bounded tail and decay; state %zu bytes\n",sizeof(rev));
}

#include "master_reverb.h"
#include <cassert>
#include <cmath>
#include <cstdio>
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
  std::printf("PASS: default bypass, stereo output, bounded tail and decay; state %zu bytes\n",sizeof(rev));
}

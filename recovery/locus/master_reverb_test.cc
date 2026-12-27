#include "master_reverb.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <chrono>
static MasterReverb rev;
static void quality();
int main() {
  rev.Reset();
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
  quality();
}

// Measure amplitude-dependent distortion independently of linear filtering:
// high-level output vs an 18 dB lower identical excitation, scaled by eight.
static MasterReverb stress_hi, stress_lo;
static void quality() {
  stress_hi.Reset(); stress_lo.Reset();
  double ref=0, error=0, e=0, ll=0, rr=0, lr=0;
  float peak=0.f; unsigned over=0, maxcode=0;
  float l,r,x,y;
  const auto start=std::chrono::steady_clock::now();
  for(int i=0;i<480000;++i) {
    const double t=i/48000.;
    const float s=.95*(.5*std::sin(6.2831853*110*t)+.3*std::sin(6.2831853*147*t)+.2*std::sin(6.2831853*233*t));
    const float q=.95*(.5*std::sin(6.2831853*110*t)+.3*std::sin(6.2831853*173*t)+.2*std::sin(6.2831853*277*t));
    stress_hi.Process(s,q,1.f,1.f,&l,&r);
    stress_lo.Process(s*.125f,q*.125f,1.f,1.f,&x,&y);
    if(i>48000) {
      ref+=64*(x*x+y*y); error+=(l-8*x)*(l-8*x)+(r-8*y)*(r-8*y);
      e+=l*l+r*r; ll+=l*l; rr+=r*r; lr+=l*r;
      peak=std::fmax(peak,2.f*std::fmax(std::fabs(l),std::fabs(r)));
      over+=(std::fabs(l)*2.f>1.f||std::fabs(r)*2.f>1.f);
    }
    if(i%48==0) {
      for(unsigned j=0;j<4;++j) {
        const unsigned off[4]={0,557,1416,2609};
        const unsigned len[4]={557,859,1193,1487};
        const unsigned p=stress_hi.pos[j]?stress_hi.pos[j]-1:len[j]-1;
        const unsigned a=static_cast<unsigned>(std::abs(static_cast<int>(stress_hi.delay[off[j]+p])));
        if(a>maxcode)maxcode=a;
      }
    }
  }
  const double residual=std::sqrt(error/ref), corr=lr/std::sqrt(ll*rr);
  std::printf("V4 dense stereo: scaled-signal residual %.6f; return peak %.6f; RMS %.6f; correlation %.6f; over-full-scale frames %u; sampled internal max code %u\n",
      residual,peak,2*std::sqrt(e/(2*431999.)),corr,over,maxcode);
  assert(ref>0 && residual<0.01 && peak<0.85f && over==0 && std::abs(corr)<0.65 && maxcode<28000);
  // Severe common-mode and low-frequency input, then silence. No hard rail
  // codes even if the smooth protection knee is exercised.
  stress_hi.Reset();
  unsigned rail=0; float worst=0.f;
  for(int i=0;i<480000;++i) {
    const float x=i<192000?static_cast<float>(0.9*std::sin(i*0.003927)+0.1):0.f;
    stress_hi.Process(x,x,1.f,1.f,&l,&r);
    assert(std::isfinite(l)&&std::isfinite(r));
    worst=std::fmax(worst,2.f*std::fmax(std::abs(l),std::abs(r)));
    for(unsigned j=0;j<4;++j) {
      const unsigned off[4]={0,557,1416,2609},len[4]={557,859,1193,1487};
      const unsigned p=stress_hi.pos[j]?stress_hi.pos[j]-1:len[j]-1;
      rail+=std::abs(static_cast<int>(stress_hi.delay[off[j]+p]))>=32440;
    }
  }
  std::printf("V4 low-frequency overload: hard rail writes %u; return peak %.6f\n",rail,worst);
  assert(rail==0 && worst<0.9f);
  // Impulse response diffuseness, measured as non-negligible samples in the
  // first 100 ms after initial arrival. Pre-warm send without exciting FDN.
  stress_hi.Reset();
  for(int i=0;i<4800;++i)stress_hi.Process(0,0,1,1,&l,&r);
  unsigned hits=0;double a=0,b=0,c=0;
  for(int i=0;i<192000;++i) {
    stress_hi.Process(i==0?.7f:0.f,i==0?.7f:0.f,1.f,1.f,&l,&r);
    if(i>=557&&i<5357)hits+=(std::abs(l)>1.e-4f||std::abs(r)>1.e-4f);
    const double en=l*l+r*r;
    if(i<48000)a+=en;else if(i<96000)b+=en;else if(i<144000)c+=en;
  }
  std::printf("V4 impulse diffusion occupancy %.4f; one-second energy %.9f %.9f %.9f\n",hits/4800.,a,b,c);
  assert(hits>1200 && a>0 && a>b && b>=c && b>0);
  std::printf("PASS: V4 quantitative linearity, stereo diffusion, overload headroom and decaying impulse\n");
}

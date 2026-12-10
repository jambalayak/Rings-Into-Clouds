// SPDX-License-Identifier: GPL-3.0-only
// Five-model x three-polyphony comparison of packed 24-bit delay storage to float Rings.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstdint>

extern "C" {
void ric_float_init(int,int,float,float,float,float,float,int);
void ric_compact_init(int,int,float,float,float,float,float,int);
void ric_half_init(int,int,float,float,float,float,float,int);
void ric_packed_init(int,int,float,float,float,float,float,int);
void ric_float_process(const float*,float*,float*,size_t,int,uint32_t);
void ric_compact_process(const float*,float*,float*,size_t,int,uint32_t);
void ric_half_process(const float*,float*,float*,size_t,int,uint32_t);
void ric_packed_process(const float*,float*,float*,size_t,int,uint32_t);
size_t ric_float_part_size();
size_t ric_compact_part_size();
size_t ric_half_part_size();
size_t ric_packed_part_size();
void ric_compact_reset_stats(); uint64_t ric_compact_saturations(); float ric_compact_max_abs_delay();
void ric_half_reset_stats(); uint64_t ric_half_saturations(); float ric_half_max_abs_delay();
void ric_packed_reset_stats(); uint64_t ric_packed_saturations(); float ric_packed_max_abs_delay();
}
namespace {
const size_t kBlock=24;
const double kRate=24000000.0/544.0;
struct Profile { const char* name; float structure,brightness,damping,position; double seconds; bool external; };
const Profile kProfiles[]={
 {"neutral",.50f,.50f,.50f,.50f,1.25,false},
 {"dark",.18f,.12f,.72f,.10f,1.25,false},
 {"bright",.86f,.96f,.30f,.90f,1.25,false},
 {"long_decay",.55f,.78f,.995f,.55f,6.0,false},
 {"loud_external",.70f,.92f,.55f,.45f,1.25,true}
};
const int kNotes[]={36,60,84};
const int kPolyphony[]={1,2,4};
struct Metrics {
 double error_energy=0, reference_energy=0, compact_energy=0;
 float max_error=0, reference_peak=0, compact_peak=0;
 uint64_t samples=0, over_1=0;
 void Add(float ref,float value) {
  if(!std::isfinite(ref)||!std::isfinite(value)){std::fprintf(stderr,"FAIL: non-finite output\n");std::exit(1);}
  const float e=ref-value; error_energy+=double(e)*e;
  reference_energy+=double(ref)*ref; compact_energy+=double(value)*value;
  max_error=std::max(max_error,std::fabs(e));
  reference_peak=std::max(reference_peak,std::fabs(ref));
  compact_peak=std::max(compact_peak,std::fabs(value));
  if(std::fabs(value)>1.0f) { ++over_1; }\n  ++samples;
 }
 double Snr()const{return 10.0*std::log10(reference_energy/(error_energy+1e-30));}
 double Ratio()const{return std::sqrt(compact_energy/(reference_energy+1e-30));}
 double RmsError()const{return std::sqrt(error_energy/double(samples));}
};
}
int main(int argc,char**argv){
 if(argc!=2)return 2;
 FILE*csv=std::fopen(argv[1],"w");if(!csv)return 3;
 std::fprintf(csv,"model,polyphony,note,profile,seconds,"
 "qn_snr,qn_ratio,qn_rms_error,qn_max_error,qn_events,"
 "half_snr,half_ratio,half_rms_error,half_max_error,half_events,"
 "packed24_snr,packed24_ratio,packed24_rms_error,packed24_max_error,packed24_nonfinite,packed24_max_abs_delay,"
 "reference_peak,qn_peak,half_peak,packed24_peak,qn_over1,half_over1,packed24_over1,samples\n");
 const size_t fs=ric_float_part_size(), qs=ric_compact_part_size(), hs=ric_half_part_size(), ps=ric_packed_part_size();
 std::printf("Host sizeof(rings::Part): float=%lu QN=%lu binary16=%lu packed24=%lu bytes\n",
  (unsigned long)fs,(unsigned long)qs,(unsigned long)hs,(unsigned long)ps);
 if(!(qs<fs&&hs<fs&&ps<fs)){std::fprintf(stderr,"FAIL: compact Part is not smaller\n");return 1;}
 uint64_t total_qn=0,total_half=0,total_packed_nonfinite=0;
 for(int model=0;model<5;++model)for(int poly:kPolyphony)
 for(int note:kNotes)for(const Profile&p:kProfiles){
  ric_float_init(model,poly,p.structure,p.brightness,p.damping,p.position,float(note),p.external);
  ric_compact_init(model,poly,p.structure,p.brightness,p.damping,p.position,float(note),p.external);
  ric_half_init(model,poly,p.structure,p.brightness,p.damping,p.position,float(note),p.external);
  ric_packed_init(model,poly,p.structure,p.brightness,p.damping,p.position,float(note),p.external);
  ric_compact_reset_stats();ric_half_reset_stats();ric_packed_reset_stats();
  const uint64_t frames=uint64_t(p.seconds*kRate);
  Metrics qn,half,packed;
  const uint32_t seed_base=0x51A7C0DEu+uint32_t(model*1009+poly*131+(note/12)*37+(&p-kProfiles)*11);
  for(uint64_t offset=0,block=0;offset<frames;offset+=kBlock,++block){
   const size_t n=size_t(std::min<uint64_t>(kBlock,frames-offset));
   float input[kBlock]={},fo[kBlock]={},fa[kBlock]={},qo[kBlock]={},qa[kBlock]={},
    ho[kBlock]={},ha[kBlock]={},po[kBlock]={},pa[kBlock]={};
   if(p.external)for(size_t i=0;i<n;++i){double t=double(offset+i)/kRate;input[i]=.92f*std::sin(float(2.0*3.14159265358979323846*173.0*t));}
   const int strum=offset==0?1:0;const uint32_t seed=seed_base+uint32_t(block);
   ric_float_process(input,fo,fa,n,strum,seed);
   ric_compact_process(input,qo,qa,n,strum,seed);
   ric_half_process(input,ho,ha,n,strum,seed);
   ric_packed_process(input,po,pa,n,strum,seed);
   for(size_t i=0;i<n;++i){qn.Add(fo[i],qo[i]);qn.Add(fa[i],qa[i]);
    half.Add(fo[i],ho[i]);half.Add(fa[i],ha[i]);
    packed.Add(fo[i],po[i]);packed.Add(fa[i],pa[i]);}
  }
  const uint64_t qsat=ric_compact_saturations(),hsat=ric_half_saturations(),pnf=ric_packed_saturations();
  total_qn+=qsat;total_half+=hsat;total_packed_nonfinite+=pnf;
  std::fprintf(csv,"%d,%d,%d,%s,%.3f,"
   "%.4f,%.8f,%.9g,%.9g,%llu,%.4f,%.8f,%.9g,%.9g,%llu,"
   "%.4f,%.8f,%.9g,%.9g,%llu,%.9g,%.9g,%.9g,%.9g,%.9g,%llu,%llu,%llu,%llu\n",
   model,poly,note,p.name,p.seconds,
   qn.Snr(),qn.Ratio(),qn.RmsError(),qn.max_error,(unsigned long long)qsat,
   half.Snr(),half.Ratio(),half.RmsError(),half.max_error,(unsigned long long)hsat,
   packed.Snr(),packed.Ratio(),packed.RmsError(),packed.max_error,(unsigned long long)pnf,
   ric_packed_max_abs_delay(),qn.reference_peak,qn.compact_peak,half.compact_peak,packed.compact_peak,
   (unsigned long long)qn.over_1,(unsigned long long)half.over_1,(unsigned long long)packed.over_1,
   (unsigned long long)packed.samples);
  std::printf("model=%d poly=%d note=%d profile=%s QN=%.1fdB HALF=%.1fdB PACKED24=%.1fdB nonfinite=%llu\n",
   model,poly,note,p.name,qn.Snr(),half.Snr(),packed.Snr(),(unsigned long long)pnf);
 }
 std::fclose(csv);
 std::printf("Total QN saturation=%llu binary16 overflow=%llu packed24 nonfinite=%llu\n",
  (unsigned long long)total_qn,(unsigned long long)total_half,(unsigned long long)total_packed_nonfinite);
 return total_packed_nonfinite==0?0:1;
}

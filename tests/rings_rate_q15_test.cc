#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>
#include "firmware/src/rings_rate_fir_q15.h"
static std::vector<float> convert_q15(const std::vector<float>& in,const std::vector<uint32_t>& blocks) {
  ric_rate_converter_t s;ric_rate_converter_init(&s,1u);std::vector<float> out;size_t pos=0,bi=0;
  while(pos<in.size()){uint32_t n=blocks[bi++%blocks.size()];if(n>in.size()-pos)n=(uint32_t)(in.size()-pos);
    for(uint32_t i=0;i<n;i++){float a[2],b[2];uint32_t k=ric_rate_q15_converter_push(&s,in[pos+i],in[pos+i],a,b);for(uint32_t j=0;j<k;j++){assert(std::isfinite(a[j]));out.push_back(a[j]);}}pos+=n;}return out;
}
static std::vector<float> convert_q30(const std::vector<float>& in,const std::vector<uint32_t>& blocks) {
  ric_rate_converter_t s;ric_rate_converter_init(&s,1u);std::vector<float> out;size_t pos=0,bi=0;
  while(pos<in.size()){uint32_t n=blocks[bi++%blocks.size()];if(n>in.size()-pos)n=(uint32_t)(in.size()-pos);
    for(uint32_t i=0;i<n;i++){float a[2],b[2];uint32_t k=ric_rate_converter_push(&s,in[pos+i],in[pos+i],a,b);for(uint32_t j=0;j<k;j++){assert(std::isfinite(a[j]));out.push_back(a[j]);}}pos+=n;}return out;
}
static double rms(const std::vector<float>&v,size_t skip){double p=0;size_t n=0;for(size_t i=skip;i<v.size();++i){p+=v[i]*v[i];++n;}return std::sqrt(p/n);}
int main(){
 assert(sizeof(ric_rate_down_fir_q15)==12096u);
 std::vector<float>dc(136u,0.125f);auto q15dc=convert_q15(dc,{1u,7u,24u,3u});assert(q15dc.size()==125u&&std::fabs(q15dc.back()-0.125f)<0.0001f);
 std::vector<float>pass(48000u),stop(48000u);for(size_t i=0;i<pass.size();++i){pass[i]=0.5f*std::sin(2.0*3.141592653589793*1000.0*i/48000.0);stop[i]=0.5f*std::sin(2.0*3.141592653589793*23000.0*i/48000.0);}
 auto p15=convert_q15(pass,{17u,128u,3u,41u}),s15=convert_q15(stop,{17u,128u,3u,41u});auto p30=convert_q30(pass,{17u,128u,3u,41u}),s30=convert_q30(stop,{17u,128u,3u,41u});
 assert(rms(p15,100u)>0.34&&rms(p15,100u)<0.37);assert(rms(p30,100u)>0.34&&rms(p30,100u)<0.37);assert(rms(s15,100u)<0.0001);assert(rms(s30,100u)<0.0001);assert(std::fabs(rms(s15,100u)-rms(s30,100u))<0.00005);
 auto whole=convert_q15(pass,{128u}),fragmented=convert_q15(pass,{1u,2u,31u,7u,24u,3u,19u});assert(whole.size()==fragmented.size());for(size_t i=0;i<whole.size();++i)assert(std::fabs(whole[i]-fragmented[i])<1e-7f);
 double maxdiff=0;for(size_t i=0;i<p15.size();++i)maxdiff=std::fmax(maxdiff,std::fabs(p15[i]-p30[i]));assert(maxdiff<0.0005);
 std::printf("Q15 experimental downsampler passed: table=%zu bytes, 23kHz RMS Q15=%.9f Q30=%.9f, max passband sample delta=%.9f\n",sizeof(ric_rate_down_fir_q15),rms(s15,100u),rms(s30,100u),maxdiff);
}

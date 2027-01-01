// SPDX-License-Identifier: GPL-3.0-only
// Host feasibility test only; no firmware integration or native memory claim.
#include <cassert>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <type_traits>
struct Patch { float structure,brightness,damping,position; };
struct RingsTick { Patch patch; float note,tune,gain; uint8_t strum,accent,model,poly,excite; };
struct R2Tick { int16_t v[8]; uint8_t note,strum; };
struct Snapshot { RingsTick r1; R2Tick r2; };
static_assert(std::is_trivially_copyable<Snapshot>::value,"snapshot copy");
constexpr unsigned B=2,T=6,N=48,H=sizeof(Snapshot)/sizeof(float);
static_assert(H>0&&H<N,"layout");
struct Bank { Snapshot snapshot[T]; };
Bank bank[B];
float selected_l[B][T][N];
float selected_r_rest[B][T][N-H];
static void put_right(unsigned b,unsigned t,unsigned i,float f) {
    if(i<H) std::memcpy(reinterpret_cast<unsigned char*>(&bank[b].snapshot[t])+i*sizeof(float),&f,sizeof f);
    else selected_r_rest[b][t][i-H]=f;
}
static float get_right(unsigned b,unsigned t,unsigned i) {
    float f;
    if(i<H) std::memcpy(&f,reinterpret_cast<const unsigned char*>(&bank[b].snapshot[t])+i*sizeof(float),sizeof f);
    else f=selected_r_rest[b][t][i-H];
    return f;
}
static int ramp(int current,bool selected) {
    return selected ? (current<240?current+1:240) : (current>0?current-1:0);
}
static float mix(float a,float b,float d,unsigned mask) {
    // Exact legacy addition order when both R1 and R2 are enabled.
    float x=(mask&1)?a:0.f;
    if(mask&2)x+=b;
    if(mask&4)x+=d;
    return x;
}
int main() {
    for(unsigned cycle=0;cycle<1000;++cycle) {
        unsigned b=cycle%2,other=b^1,mask=cycle%8;
        // Producer fully establishes next batch's parameter snapshots.
        for(unsigned t=0;t<T;++t) {
            Snapshot snap={};snap.r1.note=float(cycle*6+t);snap.r2.note=uint8_t(t+60);
            bank[b].snapshot[t]=snap;
        }
        // Worker consumes each snapshot by value before reusing its bytes.
        for(unsigned t=0;t<T;++t) {
            const Snapshot snap=bank[b].snapshot[t];
            for(unsigned i=0;i<N;++i) {
                float a=(snap.r1.note+float(i))*.125f;
                float c=(float(snap.r2.note)-float(i))*.0625f;
                float d=float(i%5)*.03125f;
                selected_l[b][t][i]=mix(a,c,d,mask);
                put_right(b,t,i,mix(-a,c,-d,mask));
            }
        }
        // Consumer reads previous bank independently while producer owns b.
        for(unsigned t=0;t<T;++t) for(unsigned i=0;i<N;++i) {
            float a=(float(cycle*6+t)+float(i))*.125f;
            float c=(float(t+60)-float(i))*.0625f;
            float d=float(i%5)*.03125f;
            assert(selected_l[b][t][i]==mix(a,c,d,mask));
            assert(get_right(b,t,i)==mix(-a,c,-d,mask));
            if(cycle) {
                float p=(float((cycle-1)*6+t)+float(i))*.125f;
                assert(selected_l[other][t][i]==mix(p,c,d,(cycle-1)%8));
                assert(get_right(other,t,i)==mix(-p,c,-d,(cycle-1)%8));
            }
        }
    }
    for(unsigned mask=0;mask<8;++mask) {
        assert(mix(1,0,0,mask)==float(bool(mask&1)));
        assert(mix(0,1,0,mask)==float(bool(mask&2)));
        assert(mix(0,0,1,mask)==float(bool(mask&4)));
    }
    int k=0;for(int i=0;i<300;++i)k=ramp(k,true);assert(k==240);
    for(int i=0;i<120;++i)k=ramp(k,false);assert(k==120);
    for(int i=0;i<20;++i)k=ramp(k,true);assert(k==140);
    for(int i=0;i<300;++i)k=ramp(k,false);assert(k==0);
    assert(6004-sizeof(selected_r_rest)>=4096);
    assert(10612-sizeof(selected_l)>=8192);
    std::printf("PASS: snapshot=%zu bytes, left pool=%zu, right RAM=%zu, projected pool free=%zu, projected RAM free=%zu; 1000 batch handoffs, 8 masks, smoothing reversals\n",
                sizeof(Snapshot),sizeof(selected_l),sizeof(selected_r_rest),10612-sizeof(selected_l),6004-sizeof(selected_r_rest));
}

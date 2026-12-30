// SPDX-License-Identifier: GPL-3.0-only
#include "../app/native_fx.h"
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <numbers>
#include <new>
#include <vector>
#include <numeric>
using namespace muse::android;
constexpr double pi=std::numbers::pi_v<double>;
static bool processing=false;
static size_t allocs=0;
// Count heap activity during all process() calls in the test. The test only
// allocates its own signal buffers outside this window.
void* operator new(size_t n) {
    if(processing)++allocs;
    if(auto p=std::malloc(n?n:1))return p;
    throw std::bad_alloc();
}
void* operator new[](size_t n){return ::operator new(n);}
[[gnu::noinline]] void operator delete(void* p) noexcept{std::free(p);}
[[gnu::noinline]] void operator delete[](void* p) noexcept{std::free(p);}
[[gnu::noinline]] void operator delete(void* p,size_t) noexcept{std::free(p);}
[[gnu::noinline]] void operator delete[](void* p,size_t) noexcept{std::free(p);}
void run(NativeFxProcessor& fx,std::vector<float>& data,size_t block=256) {
    processing=true;
    for(size_t offset=0;offset<data.size()/2;offset+=block)
        fx.process(data.data()+offset*2,std::min(block,data.size()/2-offset));
    processing=false;
}
std::vector<float> sine(size_t rate,double frequency,float amplitude,double seconds=1.) {
    std::vector<float> out(size_t(rate*seconds)*2);
    for(size_t i=0;i<out.size()/2;++i) {
        float s=amplitude*float(std::sin(2*pi*frequency*i/rate));out[i*2]=s;out[i*2+1]=s;
    }
    return out;
}
double rms(const std::vector<float>& data,size_t start=0,size_t channel=0) {
    double sum=0;size_t n=0;
    for(size_t i=start*2+channel;i<data.size();i+=2){sum+=data[i]*data[i];++n;}
    return std::sqrt(sum/n);
}
double maxAbs(const std::vector<float>& data) {
    double result=0;
    for(float sample:data){assert(std::isfinite(sample));result=std::max(result,double(std::abs(sample)));}
    return result;
}
int main()
{
    for(auto rate:{32000,44100,48000,96000}) {
        for(auto kind:{NativeFxKind::Equalizer,NativeFxKind::Compressor,NativeFxKind::Limiter,
                       NativeFxKind::Chorus,NativeFxKind::Delay}) {
            NativeFxProcessor fx;
            fx.prepare(kind,rate);
            auto settings=nativeFxDefaults(kind);
            const auto specs=nativeFxParameters(kind);
            assert(specs.size()<=settings.size());
            for(size_t i=0;i<specs.size();++i) {
                assert(settings[i]>=specs[i].min&&settings[i]<=specs[i].max);
                assert(validNativeFxValue(kind,i,std::numeric_limits<float>::quiet_NaN())==settings[i]);
                assert(validNativeFxValue(kind,i,-1e9f)==specs[i].min);
                assert(validNativeFxValue(kind,i,1e9f)==specs[i].max);
            }
            // Identity/bypass-like parameter state, exact in the direct path.
            if(kind==NativeFxKind::Compressor)settings[5]=0;
            if(kind==NativeFxKind::Limiter){settings[0]=0;settings[2]=0;}
            if(kind==NativeFxKind::Chorus)settings[4]=0;
            if(kind==NativeFxKind::Delay)settings[3]=0;
            fx.setParameters(settings);
            auto original=sine(rate,440,.2f,.15);auto samples=original;
            run(fx,samples,137);
            assert(samples==original);
            // Invalid input sanitization and extreme controls remain finite.
            for(size_t i=0;i<specs.size();++i)settings[i]=specs[i].max;
            fx.setParameters(settings);samples=sine(rate,900,.3f,.2);
            samples[0]=std::numeric_limits<float>::infinity();
            samples[1]=std::numeric_limits<float>::quiet_NaN();
            run(fx,samples,63);
            assert(maxAbs(samples)<=64.);
            // Time-based effects preserve history independently of partitioning.
            fx.setParameters(nativeFxDefaults(kind));fx.reset();samples=sine(rate,700,.1f,.2);auto other=samples;
            NativeFxProcessor second;second.prepare(kind,rate);run(fx,samples,256);run(second,other,37);
            assert(samples==other);
        }
        // Three independent EQ bands deliver their expected boost at low,
        // mid and high frequencies without cross-channel contamination.
        NativeFxProcessor eq;eq.prepare(NativeFxKind::Equalizer,rate);
        auto settings=nativeFxDefaults(NativeFxKind::Equalizer);
        settings[1]=12;eq.setParameters(settings);
        auto low=sine(rate,40,.1f),high=sine(rate,5000,.1f);
        const auto dryLow=rms(low,rate/2),dryHigh=rms(high,rate/2);
        run(eq,low);eq.reset();run(eq,high);
        assert(rms(low,rate/2)/dryLow>3.5&&rms(high,rate/2)/dryHigh<1.01);
        settings=nativeFxDefaults(NativeFxKind::Equalizer);settings[3]=12;
        eq.reset();eq.setParameters(settings);auto mid=sine(rate,1000,.1f);
        const auto dryMid=rms(mid,rate/2);run(eq,mid);assert(rms(mid,rate/2)/dryMid>3.9);
        settings=nativeFxDefaults(NativeFxKind::Equalizer);settings[6]=-12;
        eq.reset();eq.setParameters(settings);auto treble=sine(rate,14000,.1f);
        const auto dryTreble=rms(treble,rate/2);run(eq,treble);assert(rms(treble,rate/2)/dryTreble<.4);
        // Stereo-linked dynamics: steady loud constant at -6dB compressed
        // above -20dB threshold by exactly 4:1; lower channel ratio preserved.
        NativeFxProcessor comp;comp.prepare(NativeFxKind::Compressor,rate);
        settings=nativeFxDefaults(NativeFxKind::Compressor);
        settings[0]=-20;settings[1]=4;settings[2]=2;settings[3]=100;
        comp.setParameters(settings);
        std::vector<float> loud(rate*2);
        for(size_t i=0;i<loud.size();i+=2){loud[i]=.5;loud[i+1]=.25;}
        run(comp,loud);
        const auto expected=.1*std::pow(5.,.25);
        assert(std::abs(loud[loud.size()-2]-expected)<.001);
        assert(std::abs(loud.back()*2-loud[loud.size()-2])<1e-6);
        std::vector<float> quiet(rate*2,.03f);run(comp,quiet);
        assert(quiet[0]<.02&&std::abs(quiet.back()-.03)<.00001);
        NativeFxProcessor lim;lim.prepare(NativeFxKind::Limiter,rate);
        settings=nativeFxDefaults(NativeFxKind::Limiter);settings[0]=-6;settings[2]=12;
        lim.setParameters(settings);auto limiting=sine(rate,400,.7f);run(lim,limiting);
        assert(maxAbs(limiting)<=std::pow(10.,-6./20.)+1e-6&&maxAbs(limiting)>.49);
        // Delay stereo taps: two different exact times, feedback and tail.
        NativeFxProcessor delay;delay.prepare(NativeFxKind::Delay,rate);
        settings=nativeFxDefaults(NativeFxKind::Delay);settings[0]=100;settings[1]=200;settings[2]=50;settings[3]=100;settings[4]=20000;
        delay.setParameters(settings);std::vector<float> impulse(size_t(rate)*2);impulse[0]=1;impulse[1]=.5;
        run(delay,impulse,157);
        assert(impulse[0]==0&&impulse[1]==0);
        const auto left=size_t(rate/10)*2,right=size_t(rate/5)*2+1;
        assert(std::abs(impulse[left]-1)<.001&&std::abs(impulse[right]-.5)<.001);
        assert(impulse[left*2]>.3&&impulse[(right-1)*2+1]>.15);
        assert(delay.hasTail()&&delay.tailSeconds()>1.);
        delay.reset();std::fill(impulse.begin(),impulse.end(),0);run(delay,impulse);assert(maxAbs(impulse)==0);
        // Chorus: mono signal becomes stereo when modulation spread is set.
        NativeFxProcessor chorus;chorus.prepare(NativeFxKind::Chorus,rate);
        settings=nativeFxDefaults(NativeFxKind::Chorus);settings[4]=80;settings[5]=100;
        chorus.setParameters(settings);auto chorusData=sine(rate,440,.2f);
        run(chorus,chorusData);double side=0;
        for(size_t i=rate/4*2;i<chorusData.size();i+=2)side+=std::abs(chorusData[i]-chorusData[i+1]);
        assert(side>10.);
        assert(chorus.hasTail()&&chorus.tailSeconds()>0.);
    }
    assert(allocs==0);
    std::cout<<"Native FX: all five processors passed identity, extreme/NaN, chunk-invariance, four sample rates; EQ bands, linked compression/limiting, exact stereo delay, stereo chorus and zero process allocations verified\n";
}

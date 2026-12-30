// SPDX-License-Identifier: GPL-3.0-only
#include "native_fx.h"
#include <numbers>

namespace muse::android {
namespace {
constexpr double pi=std::numbers::pi_v<double>;
float dbGain(float db) { return std::pow(10.f,db*.05f); }
double onePole(double seconds,double rate) {
    return 1.-std::exp(-1./(std::max(seconds,1e-6)*rate));
}
float finiteSample(float sample)
{
    // Prevent corrupted non-finite states and floating overflow. Normal
    // audio signals retain headroom above unity until the master clip.
    return std::isfinite(sample)?std::clamp(sample,-64.f,64.f):0.f;
}
float cleanState(float sample) {
    sample=finiteSample(sample);
    return std::abs(sample)<1e-25f?0.f:sample;
}
}

void NativeFxProcessor::Biquad::advance(double a)
{
    current.b0+=(target.b0-current.b0)*a;current.b1+=(target.b1-current.b1)*a;
    current.b2+=(target.b2-current.b2)*a;current.a1+=(target.a1-current.a1)*a;
    current.a2+=(target.a2-current.a2)*a;
}
float NativeFxProcessor::Biquad::filter(float input,size_t channel)
{
    const double y=current.b0*input+z1[channel];
    z1[channel]=current.b1*input-current.a1*y+z2[channel];
    z2[channel]=current.b2*input-current.a2*y;
    if(!std::isfinite(y)||!std::isfinite(z1[channel])||!std::isfinite(z2[channel])) {
        z1[channel]=z2[channel]=0;return 0;
    }
    if(std::abs(z1[channel])<1e-25)z1[channel]=0;
    if(std::abs(z2[channel])<1e-25)z2[channel]=0;
    return finiteSample(float(y));
}

void NativeFxProcessor::prepare(NativeFxKind kind,double sampleRate)
{
    m_kind=kind;
    m_rate=std::isfinite(sampleRate)?std::clamp(sampleRate,8000.,192000.):48000.;
    m_smooth=onePole(.010,m_rate);
    m_target=nativeFxDefaults(kind);
    // One fixed bounded allocation per channel, only for time-based FX.
    const size_t count=kind==NativeFxKind::Delay?size_t(std::ceil(m_rate))+4:
        kind==NativeFxKind::Chorus?size_t(std::ceil(.050*m_rate))+4:0;
    for(auto& ring:m_ring)ring.assign(count,0.f);
    m_prepared=true;
    reset();
}

void NativeFxProcessor::reset()
{
    m_pos=0;m_phase=0;m_gain=1;m_feedbackState={};m_processed=false;
    for(auto& ring:m_ring)std::fill(ring.begin(),ring.end(),0.f);
    m_eq={};m_current=m_target;m_derivedDirty=true;
    if(m_kind==NativeFxKind::Equalizer) {
        updateEqTarget();
        for(auto& filter:m_eq)filter.current=filter.target;
    }
}

void NativeFxProcessor::setParameters(const NativeFxValues& values)
{
    for(size_t i=0;i<values.size();++i)m_target[i]=validNativeFxValue(m_kind,i,values[i]);
    if(m_kind==NativeFxKind::Equalizer)updateEqTarget();
    if(!m_processed) {
        m_current=m_target;m_derivedDirty=true;
        for(auto& filter:m_eq)filter.current=filter.target;
    }
}

void NativeFxProcessor::updateEqTarget()
{
    // Standard biquad low shelf, bell, and high shelf; RBJ audio EQ
    // cookbook equations. The shelf slope is S=1; denominator normalized.
    // The target poles remain inside the unit circle and convex linear
    // coefficient transitions preserve second-order denominator stability.
    for(size_t band=0;band<3;++band) {
        const size_t f=band==0?0:band==1?2:5;
        const double gain=m_target[f+1];
        if(gain==0.){m_eq[band].target={};continue;}
        const double w=2*pi*std::clamp(double(m_target[f]),10.,m_rate*.45)/m_rate;
        const double c=std::cos(w),s=std::sin(w),A=std::pow(10.,gain/40.);
        double b0,b1,b2,a0,a1,a2;
        if(band==1) {
            const double alpha=s/(2.*double(m_target[4]));
            b0=1.+alpha*A;b1=-2.*c;b2=1.-alpha*A;
            a0=1.+alpha/A;a1=-2.*c;a2=1.-alpha/A;
        } else {
            const double d=std::sqrt(2.*A)*s;
            if(band==0) {
                b0=A*((A+1)-(A-1)*c+d);
                b1=2*A*((A-1)-(A+1)*c);
                b2=A*((A+1)-(A-1)*c-d);
                a0=(A+1)+(A-1)*c+d;
                a1=-2*((A-1)+(A+1)*c);
                a2=(A+1)+(A-1)*c-d;
            } else {
                b0=A*((A+1)+(A-1)*c+d);
                b1=-2*A*((A-1)+(A+1)*c);
                b2=A*((A+1)+(A-1)*c-d);
                a0=(A+1)-(A-1)*c+d;
                a1=2*((A-1)-(A+1)*c);
                a2=(A+1)-(A-1)*c-d;
            }
        }
        m_eq[band].target={b0/a0,b1/a0,b2/a0,a1/a0,a2/a0};
    }
}

void NativeFxProcessor::updateDerived()
{
    // At steady parameter values avoid needless transcendental math in the
    // real-time loop (e.g. recalculate filter cutoff only during a ramp).
    switch(m_kind) {
    case NativeFxKind::Compressor:
        m_threshold=dbGain(m_current[0]);
        m_attackCoeff=onePole(m_current[2]*.001,m_rate);
        m_releaseCoeff=onePole(m_current[3]*.001,m_rate);
        m_makeupGain=dbGain(m_current[4]);
        break;
    case NativeFxKind::Limiter:
        m_threshold=dbGain(m_current[0]);
        m_releaseCoeff=onePole(m_current[1]*.001,m_rate);
        m_inputGain=dbGain(m_current[2]);
        break;
    case NativeFxKind::Delay:
        m_feedbackCoeff=float(1.-std::exp(-2.*pi*std::clamp(double(m_current[4]),10.,.45*m_rate)/m_rate));
        break;
    default:break;
    }
    m_derivedDirty=false;
}
float NativeFxProcessor::delayed(size_t channel,double frames) const
{
    const auto& ring=m_ring[channel];
    // Write index is the current (not previously written) frame.
    frames=std::clamp(frames,1.,double(ring.size()-3));
    const auto whole=size_t(frames);
    const auto newer=(m_pos+ring.size()-whole)%ring.size();
    const auto older=(newer+ring.size()-1)%ring.size();
    const float fraction=float(frames-whole);
    return ring[newer]+fraction*(ring[older]-ring[newer]);
}

bool NativeFxProcessor::hasTail() const
{
    return (m_kind==NativeFxKind::Delay&&m_target[3]>0)||
           (m_kind==NativeFxKind::Chorus&&m_target[4]>0);
}

double NativeFxProcessor::tailSeconds() const
{
    if(!hasTail())return 0.;
    const double maxDelay=m_kind==NativeFxKind::Delay?std::max(m_target[0],m_target[1])*.001:
            (m_target[0]+m_target[2])*.001;
    const double feedback=std::abs(m_kind==NativeFxKind::Delay?m_target[2]:m_target[3])*.01;
    const double repeats=feedback>0.0001?1.+std::ceil(std::log(.0001)/std::log(feedback)):1.;
    return std::min(40.,maxDelay*repeats+.1);
}

void NativeFxProcessor::process(float* data,size_t frames)
{
    if(!m_prepared||!data||!frames)return;
    const auto specs=nativeFxParameters(m_kind);
    for(size_t i=0;i<frames;++i) {
        const size_t index=i*2;
        // Exact endpoint snapping avoids stale tiny parameter transitions.
        for(size_t j=0;j<specs.size();++j) {
            const auto delta=m_target[j]-m_current[j];
            if(delta==0.f)continue;
            const auto next=m_current[j]+float(m_smooth)*delta;
            if(std::abs(delta)<1e-5f||next==m_current[j])m_current[j]=m_target[j];
            else m_current[j]=next;
            m_derivedDirty=true;
        }
        if(m_derivedDirty)updateDerived();
        const float l=finiteSample(data[index]),r=finiteSample(data[index+1]);
        float outL=l,outR=r;
        switch(m_kind) {
        case NativeFxKind::Equalizer:
            for(auto& band:m_eq) {
                band.advance(m_smooth);
                outL=band.filter(outL,0);outR=band.filter(outR,1);
            }
            break;
        case NativeFxKind::Compressor: {
            const float peak=std::max(std::abs(l),std::abs(r));
            const float wanted=peak>m_threshold?std::pow(m_threshold/peak,1.f-1.f/m_current[1]):1.f;
            m_gain+=float(wanted<m_gain?m_attackCoeff:m_releaseCoeff)*(wanted-m_gain);
            const float wet=m_current[5]*.01f;
            const float scale=(1.f-wet)+wet*m_gain*m_makeupGain;
            outL=l*scale;outR=r*scale;
            break;
        }
        case NativeFxKind::Limiter: {
            const float in=m_inputGain, ceiling=m_threshold;
            const float peak=std::max(std::abs(l),std::abs(r))*in;
            const float wanted=peak>ceiling?ceiling/peak:1.f;
            // Linked sample-peak limiter, zero latency. Fast attack preserves
            // ceiling; smooth release. Not an oversampled true-peak limiter.
            if(wanted<m_gain)m_gain=wanted;
            else m_gain+=float(m_releaseCoeff)*(wanted-m_gain);
            outL=std::clamp(l*in*m_gain,-ceiling,ceiling);
            outR=std::clamp(r*in*m_gain,-ceiling,ceiling);
            break;
        }
        case NativeFxKind::Chorus: {
            const double phi=m_phase*2*pi;
            const double spread=m_current[5]*.01*pi*.5;
            const double base=m_current[0], depth=m_current[2];
            const float wetL=delayed(0,std::max(1.,base+depth*std::sin(phi))*m_rate*.001);
            const float wetR=delayed(1,std::max(1.,base+depth*std::sin(phi+spread))*m_rate*.001);
            const float feedback=m_current[3]*.01f, mix=m_current[4]*.01f;
            m_ring[0][m_pos]=cleanState(l+feedback*wetL);
            m_ring[1][m_pos]=cleanState(r+feedback*wetR);
            outL=l+(wetL-l)*mix;outR=r+(wetR-r)*mix;
            m_pos=(m_pos+1)%m_ring[0].size();
            m_phase+=m_current[1]/m_rate;
            if(m_phase>=1.)m_phase-=1.;
            break;
        }
        case NativeFxKind::Delay: {
            const float wetL=delayed(0,m_current[0]*m_rate*.001);
            const float wetR=delayed(1,m_current[1]*m_rate*.001);
            const float feedback=m_current[2]*.01f, mix=m_current[3]*.01f;
            const float coeff=m_feedbackCoeff;
            m_feedbackState[0]=cleanState(m_feedbackState[0]+coeff*(wetL-m_feedbackState[0]));
            m_feedbackState[1]=cleanState(m_feedbackState[1]+coeff*(wetR-m_feedbackState[1]));
            m_ring[0][m_pos]=cleanState(l+feedback*m_feedbackState[0]);
            m_ring[1][m_pos]=cleanState(r+feedback*m_feedbackState[1]);
            outL=l+(wetL-l)*mix;outR=r+(wetR-r)*mix;
            m_pos=(m_pos+1)%m_ring[0].size();
            break;
        }
        }
        data[index]=finiteSample(outL);data[index+1]=finiteSample(outR);
    }
    m_processed=true;
}
}

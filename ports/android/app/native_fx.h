// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <span>
#include <vector>

namespace muse::android {
// Original native DSP effects. This is not the proprietary MuseFX bundle.
enum class NativeFxKind { Equalizer, Compressor, Limiter, Chorus, Delay };
struct NativeFxParameter {
    const char16_t* name;
    const char16_t* unit;
    float min, max, initial, step;
};
using NativeFxValues = std::array<float,8>;
inline constexpr NativeFxParameter eqNativeParameters[] {
    {u"Low frequency",u"Hz",20,500,120,10},
    {u"Low gain",u"dB",-18,18,0,.5f},
    {u"Mid frequency",u"Hz",80,8000,1000,10},
    {u"Mid gain",u"dB",-18,18,0,.5f},
    {u"Mid Q",u"",.2f,8,1,.1f},
    {u"High frequency",u"Hz",1000,16000,6000,100},
    {u"High gain",u"dB",-18,18,0,.5f},
};
inline constexpr NativeFxParameter compressorNativeParameters[] {
    {u"Threshold",u"dB",-60,0,-18,.5f},
    {u"Ratio",u"",1,20,3,.1f},
    {u"Attack",u"ms",.1f,200,15,.1f},
    {u"Release",u"ms",5,1000,80,5},
    {u"Makeup gain",u"dB",-12,24,0,.5f},
    {u"Mix",u"%",0,100,100,1},
};
inline constexpr NativeFxParameter limiterNativeParameters[] {
    {u"Ceiling",u"dB",-18,0,-1,.1f},
    {u"Release",u"ms",5,1000,80,5},
    {u"Input gain",u"dB",-12,24,0,.5f},
};
inline constexpr NativeFxParameter chorusNativeParameters[] {
    {u"Delay time",u"ms",5,35,18,.5f},
    {u"Modulation frequency",u"Hz",.05f,5,.65f,.05f},
    {u"Modulation depth",u"ms",0,12,4,.1f},
    {u"Feedback",u"%",-50,50,5,1},
    {u"Mix",u"%",0,100,30,1},
    {u"Stereo spread",u"%",0,100,100,1},
};
inline constexpr NativeFxParameter delayNativeParameters[] {
    {u"Left delay",u"ms",1,1000,250,1},
    {u"Right delay",u"ms",1,1000,375,1},
    {u"Feedback",u"%",0,75,30,1},
    {u"Mix",u"%",0,100,25,1},
    {u"Feedback cutoff",u"Hz",100,20000,6000,100},
};
inline constexpr std::span<const NativeFxParameter> nativeFxParameters(NativeFxKind kind)
{
    switch(kind) {
    case NativeFxKind::Equalizer:return eqNativeParameters;
    case NativeFxKind::Compressor:return compressorNativeParameters;
    case NativeFxKind::Limiter:return limiterNativeParameters;
    case NativeFxKind::Chorus:return chorusNativeParameters;
    case NativeFxKind::Delay:return delayNativeParameters;
    }
    return {};
}
inline constexpr NativeFxValues nativeFxDefaults(NativeFxKind kind)
{
    NativeFxValues defaults{};
    const auto specs=nativeFxParameters(kind);
    for(size_t i=0;i<specs.size();++i)defaults[i]=specs[i].initial;
    return defaults;
}
inline float validNativeFxValue(NativeFxKind kind,size_t i,float value)
{
    const auto specs=nativeFxParameters(kind);
    if(i>=specs.size())return 0.f;
    const auto& spec=specs[i];
    return std::isfinite(value)?std::clamp(value,spec.min,spec.max):spec.initial;
}

// One instance per channel/insert; prepare and parameter changes occur on
// the serial audio render owner. Processing supports arbitrary block sizes,
// interleaved stereo, in-place, with persistent state and no heap allocation.
class NativeFxProcessor {
public:
    void prepare(NativeFxKind kind, double sampleRate);
    void reset();
    void setParameters(const NativeFxValues& values);
    void process(float* interleavedStereo,size_t frames);
    NativeFxKind kind() const { return m_kind; }
    bool hasTail() const;
    double tailSeconds() const;
private:
    struct Coefficients { double b0=1,b1=0,b2=0,a1=0,a2=0; };
    struct Biquad {
        Coefficients current,target;
        std::array<double,2> z1{},z2{};
        void advance(double smoothing);
        float filter(float input,size_t channel);
    };
    void updateEqTarget();
    void updateDerived();
    float delayed(size_t channel,double frames) const;
    // Internal effect state. Vectors are sized once in prepare(), never process().
    NativeFxKind m_kind=NativeFxKind::Equalizer;
    double m_rate=48000, m_smooth=.002, m_phase=0;
    NativeFxValues m_current{},m_target{};
    std::array<Biquad,3> m_eq{};
    std::array<std::vector<float>,2> m_ring;
    std::array<float,2> m_feedbackState{};
    size_t m_pos=0;
    float m_gain=1, m_threshold=1, m_inputGain=1, m_makeupGain=1, m_feedbackCoeff=1;
    double m_attackCoeff=1, m_releaseCoeff=1;
    bool m_prepared=false,m_processed=false,m_derivedDirty=true;
};
}

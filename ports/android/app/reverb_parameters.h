// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <algorithm>
#include <cmath>

namespace muse::android {
// Same order, ranges and defaults as upstream ReverbProcessor::Params (4.7.8).
struct ReverbParameter { const char16_t* name; const char16_t* unit; float min, max, initial, step; };
inline constexpr std::array<ReverbParameter, 24> reverbParameters {{
    {u"Quality",u"",1,4,4,1},
    {u"Velvet input",u"",0,1,0,1},
    {u"Velvet output",u"",0,1,1,1},
    {u"Dry level",u"dB",-60,20,-60,1},
    {u"Late level",u"dB",-60,20,-20,1},
    {u"Early reflections",u"dB",-60,20,-20,1},
    {u"Early to late",u"dB",-60,20,-20,1},
    {u"Pre-delay",u"ms",0,500,10,5},
    {u"Stereo spread",u"%",0,150,100,5},
    {u"Modulation frequency",u"Hz",0,10,1,.1f},
    {u"Modulation depth",u"ms",0,1,.2f,.05f},
    {u"Modulation type",u"",0,1,0,1},
    {u"Reverb time",u"ms",100,10000,2200,100},
    {u"Room scale",u"",.5f,4,.8f,.1f},
    {u"Low decay",u"%",50,200,100,5},
    {u"Mid decay",u"%",50,200,100,5},
    {u"High decay",u"%",50,200,60,5},
    {u"Feedback cutoff",u"Hz",500,20000,8000,100},
    {u"Low-mid crossover",u"Hz",50,500,400,10},
    {u"Mid-high crossover",u"Hz",1000,10000,4000,100},
    {u"Low cut",u"Hz",10,25000,10,100},
    {u"High cut",u"Hz",10,25000,25000,100},
    {u"Peak frequency",u"Hz",10,25000,375,100},
    {u"Peak gain",u"dB",-24,24,0,1},
}};
// PeakQ is the final upstream parameter (25 total).
inline constexpr auto allReverbParameters = [] {
    std::array<ReverbParameter,25> r{};
    std::copy(reverbParameters.begin(),reverbParameters.end(),r.begin());
    r[24]={u"Peak Q",u"",.05f,16,1,.1f};
    return r;
}();
using ReverbValues = std::array<float,allReverbParameters.size()>;
inline constexpr ReverbValues reverbDefaults = [] {
    ReverbValues r{};
    for (size_t i=0;i<r.size();++i) r[i]=allReverbParameters[i].initial;
    return r;
}();
inline float validReverbValue(size_t i,float value) {
    const auto& p=allReverbParameters[i];
    if (!std::isfinite(value)) return p.initial;
    value=std::clamp(value,p.min,p.max);
    if (i==0 || i==1 || i==2 || i==11) value=std::round(value);
    return value;
}
}

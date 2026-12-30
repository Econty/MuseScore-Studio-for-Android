// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "native_fx.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>
namespace muse::android {
enum class EffectMode { Novice=0, Amateur=1, Professional=2 };
// Parameter indices match the DSP metadata, not visual row order. Hidden
// controls keep their values and are never reset by changing skill mode.
inline std::vector<size_t> visibleEffectParameters(std::optional<NativeFxKind> kind,EffectMode mode,size_t count)
{
    std::vector<size_t> result;
    if(mode==EffectMode::Professional) {
        for(size_t i=0;i<count;++i)result.push_back(i);
        return result;
    }
    const bool novice=mode==EffectMode::Novice;
    if(!kind)result=novice?std::vector<size_t>{12,13,4,5}
                         :std::vector<size_t>{12,13,4,5,3,7,8,9,10,14,16,21};
    else switch(*kind) {
    case NativeFxKind::Equalizer:result=novice?std::vector<size_t>{1,3,6}:std::vector<size_t>{1,3,6,0,2,5};break;
    case NativeFxKind::Compressor:result=novice?std::vector<size_t>{0,1,4}:std::vector<size_t>{0,1,4,2,3};break;
    case NativeFxKind::Limiter:result=novice?std::vector<size_t>{0}:std::vector<size_t>{0,2};break;
    case NativeFxKind::Chorus:result=novice?std::vector<size_t>{1,2,4}:std::vector<size_t>{1,2,4,0,3};break;
    case NativeFxKind::Delay:result=novice?std::vector<size_t>{0,1,3}:std::vector<size_t>{0,1,3,2};break;
    }
    result.erase(std::remove_if(result.begin(),result.end(),[&](size_t i){return i>=count;}),result.end());
    return result;
}
inline double effectKnobFraction(double value,double low,double high)
{
    return high>low?std::clamp((value-low)/(high-low),0.,1.):0.;
}
inline double effectKnobDragValue(double initial,double dx,double dy,double low,double high,double step)
{
    if(!(high>low))return low;
    const double value=initial+(dx-dy)*(high-low)/150.;
    // Quantize relative to the starting value to avoid a jump at drag onset.
    return std::clamp(step>0.?initial+std::round((value-initial)/step)*step:value,low,high);
}
inline constexpr double effectKnobCellHeight=112.;
struct EffectKnobGrid {size_t columns=1;double cellWidth=0.,height=0.;};
inline EffectKnobGrid effectKnobGrid(double width,size_t count,double desired=116.)
{
    const size_t fit=std::max<size_t>(1,size_t(std::max(0.,std::floor(width/std::max(98.,desired)))));
    const auto columns=std::max<size_t>(1,std::min(count,fit));
    return {columns,width/columns,((count+columns-1)/columns)*effectKnobCellHeight};
}
}

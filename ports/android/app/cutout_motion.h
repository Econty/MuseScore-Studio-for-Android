// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "cutout_flow.h"
#include <cstdint>
namespace muse::android {
struct CutoutMotionFrame {
    std::vector<RectF> bounds;
    std::vector<double> opacity;
    bool animating=false;
};
inline RectF cutoutMotionSweep(const RectF& a,const RectF& b)
{
    const double l=std::min(a.left(),b.left()), t=std::min(a.top(),b.top());
    return {l,t,std::max(a.right(),b.right())-l,std::max(a.bottom(),b.bottom())-t};
}
inline RectF cutoutMotionMix(const RectF& a,const RectF& b,double t)
{
    auto mix=[t](double x,double y){return x+(y-x)*t;};
    return {mix(a.left(),b.left()),mix(a.top(),b.top()),mix(a.width(),b.width()),mix(a.height(),b.height())};
}
// One instance per stable semantic control group. Identity and baseline changes
// reset the group rather than interpolating a different tab/control by index.
class CutoutGroupMotion {
public:
    void clear(){m_slots.clear();m_preferred.clear();m_keys.clear();m_last=0.;}
    CutoutMotionFrame update(const std::vector<RectF>& preferred,const std::vector<RectF>& target,
                             const std::vector<RectF>& hardObstacles,const std::vector<uint64_t>& keys,
                             double nowMs,bool enabled)
    {
        CutoutMotionFrame result{target,std::vector<double>(target.size(),1.),false};
        if(!enabled||preferred.size()!=target.size()||keys.size()!=target.size()) {clear();return result;}
        if(m_preferred!=preferred||m_keys!=keys||m_slots.size()!=target.size()||nowMs<m_last||nowMs-m_last>250.) {
            clear();m_preferred=preferred;m_keys=keys;m_slots.resize(target.size());
            for(size_t i=0;i<target.size();++i)m_slots[i].current=m_slots[i].from=m_slots[i].target=target[i];
            m_last=nowMs;return result;
        }
        const double delta=std::min(16.,std::max(0.,nowMs-m_last));
        m_last=nowMs;
        auto safe=[&](size_t i,const RectF& from,const RectF& to){
            if(!from.isValid()||!to.isValid())return false;
            const auto sweep=cutoutMotionSweep(from,to);
            if(std::any_of(hardObstacles.begin(),hardObstacles.end(),[&](const RectF& r){return cutoutOverlap(sweep,r);}))return false;
            // Reserve both current and destination siblings; their swept
            // corridors may overlap ours, so conservatively snap instead.
            for(size_t j=0;j<target.size();++j) {
                if(i==j)continue;
                if(!target[j].isValid()&&!m_slots[j].current.isValid())continue;
                const auto occupied=target[j].isValid()&&m_slots[j].current.isValid()
                    ?cutoutMotionSweep(target[j],m_slots[j].current)
                    :target[j].isValid()?target[j]:m_slots[j].current;
                if(cutoutOverlap(sweep,occupied))return false;
            }
            return true;
        };
        for(size_t i=0;i<target.size();++i) {
            auto& slot=m_slots[i];
            if(slot.target!=target[i]) {
                slot.from=slot.current;slot.target=target[i];slot.start=nowMs-delta;
                slot.sliding=safe(i,slot.current,slot.target);
                slot.fading=!slot.sliding&&slot.target.isValid()&&slot.current.isValid();
                if(!slot.sliding)slot.current=slot.target;
            }
            if(slot.sliding&&!safe(i,slot.current,slot.target)) {
                slot.sliding=false;slot.fading=slot.target.isValid();slot.current=slot.target;slot.start=nowMs;
            }
            if(slot.sliding) {
                const double t=std::clamp((nowMs-slot.start)/110.,0.,1.);
                const double ease=1.-std::pow(1.-t,3.);
                slot.current=t>=1.?slot.target:cutoutMotionMix(slot.from,slot.target,ease);
                slot.sliding=t<1.;
            }
            if(slot.fading) {
                const double t=std::clamp((nowMs-slot.start)/90.,0.,1.);
                result.opacity[i]=.65+.35*t;
                slot.fading=t<1.;
            }
            result.bounds[i]=slot.current;
            result.animating=result.animating||slot.sliding||slot.fading;
        }
        return result;
    }
private:
    struct Slot {RectF current,from,target;double start=0.;bool sliding=false,fading=false;};
    std::vector<Slot> m_slots;
    std::vector<RectF> m_preferred;
    std::vector<uint64_t> m_keys;
    double m_last=0.;
};
}

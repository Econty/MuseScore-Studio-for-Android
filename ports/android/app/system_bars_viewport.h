// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include "draw/types/geometry.h"
namespace muse::android {
enum class BarInsetsPhase { Stable, Progress, Target };
struct SystemBarInsets {
    int width=0,height=0,left=0,top=0,right=0,bottom=0;
    bool operator==(const SystemBarInsets&)const=default;
};
// With reduced motion, reserve a showing bar immediately at its target,
// keep that reservation until the bar has finished hiding, and never
// animate application geometry in response to progress callbacks.
inline SystemBarInsets applyBarInsets(SystemBarInsets current,SystemBarInsets incoming,BarInsetsPhase phase,bool reduced)
{
    incoming.left=std::max(0,incoming.left);incoming.top=std::max(0,incoming.top);
    incoming.right=std::max(0,incoming.right);incoming.bottom=std::max(0,incoming.bottom);
    if(phase==BarInsetsPhase::Stable)return incoming;
    if(!reduced)return phase==BarInsetsPhase::Progress?incoming:current;
    if(phase==BarInsetsPhase::Progress)return current;
    if(current.width!=incoming.width||current.height!=incoming.height)return incoming;
    incoming.left=std::max(incoming.left,current.left);incoming.top=std::max(incoming.top,current.top);
    incoming.right=std::max(incoming.right,current.right);incoming.bottom=std::max(incoming.bottom,current.bottom);
    return incoming;
}
// OEMs are not required to deliver a sequence of intermediate visible
// insets. Preserve real progress callbacks when they are smooth, but
// interpolate sudden stable/large progress jumps ourselves. Independent
// from window-insets animation APIs and safe on Android 11+.
class SystemBarMotion {
public:
    bool running() const {return m_running;}
    const SystemBarInsets& target() const {return m_target;}
    SystemBarInsets sample(double now,bool reduced)
    {
        if(!m_running)return m_displayed;
        if(reduced){m_displayed=m_target;m_running=false;return m_displayed;}
        // Preserve several visible intermediate frames even on e-ink
        // devices with animations enabled or on a temporarily busy GPU.
        // A delayed render cannot skip an entire transition in one jump.
        m_elapsed+=std::clamp(now-m_lastSample,0.,48.);
        m_lastSample=now;
        const double t=std::clamp(m_elapsed/durationMs,0.,1.);
        const double k=t*t*(3.-2.*t);
        auto mix=[&](int a,int b){return int(std::lround(a+(b-a)*k));};
        m_displayed={m_target.width,m_target.height,mix(m_from.left,m_target.left),
                     mix(m_from.top,m_target.top),mix(m_from.right,m_target.right),mix(m_from.bottom,m_target.bottom)};
        if(t>=1.){m_displayed=m_target;m_running=false;}
        return m_displayed;
    }
    SystemBarInsets report(SystemBarInsets incoming,BarInsetsPhase phase,double now,bool reduced)
    {
        incoming.left=std::max(0,incoming.left);incoming.top=std::max(0,incoming.top);
        incoming.right=std::max(0,incoming.right);incoming.bottom=std::max(0,incoming.bottom);
        sample(now,reduced);
        if(reduced){
            m_displayed=applyBarInsets(m_displayed,incoming,phase,true);
            m_target=m_from=m_displayed;m_running=false;return m_displayed;
        }
        if(phase==BarInsetsPhase::Target)return m_displayed;
        const bool invalid=m_displayed.width<=0||m_displayed.height<=0||incoming.width<=0||incoming.height<=0;
        const bool rotated=(m_displayed.width>m_displayed.height)!=(incoming.width>incoming.height);
        if(invalid||rotated){m_displayed=m_target=m_from=incoming;m_running=false;return m_displayed;}
        if(m_displayed.width!=incoming.width||m_displayed.height!=incoming.height){
            // Some OEMs resize the décor while changing bar visibility. Map
            // the last visible frame to the new pixel space, then animate to
            // the new target rather than treating same-orientation resize
            // as a brand new session.
            auto remap=[&](SystemBarInsets v){
                const double sx=double(incoming.width)/std::max(1,v.width);
                const double sy=double(incoming.height)/std::max(1,v.height);
                return SystemBarInsets{incoming.width,incoming.height,int(std::lround(v.left*sx)),
                    int(std::lround(v.top*sy)),int(std::lround(v.right*sx)),int(std::lround(v.bottom*sy))};
            };
            m_displayed=remap(m_displayed);m_from=remap(m_from);m_target=remap(m_target);
        }
        if(incoming==m_target&&m_running)return m_displayed;
        if(incoming==m_displayed){m_target=m_from=incoming;m_running=false;return m_displayed;}
        const int delta=std::max({std::abs(incoming.left-m_displayed.left),std::abs(incoming.top-m_displayed.top),
                                  std::abs(incoming.right-m_displayed.right),std::abs(incoming.bottom-m_displayed.bottom)});
        // An OEM can report a single progress frame containing the whole
        // transition, too. Ordinary gradual progress remains exact.
        const int jump=std::max(24,std::min(incoming.width,incoming.height)/24);
        if(phase==BarInsetsPhase::Progress&&!m_running&&delta<=jump){
            m_displayed=m_target=m_from=incoming;return m_displayed;
        }
        m_from=m_displayed;m_target=incoming;m_elapsed=0.;m_lastSample=now;m_running=true;
        return m_displayed;
    }
private:
    static constexpr double durationMs=180.;
    SystemBarInsets m_displayed{},m_from{},m_target{};
    double m_elapsed=0.,m_lastSample=0.;
    bool m_running=false;
};
inline RectF systemBarsWorkspace(const RectF& screen,const RectF& cutoutBase,const SystemBarInsets& bars)
{
    const auto baseline=screen.intersected(cutoutBase);
    if(!baseline.isValid()||bars.width<=0||bars.height<=0)return baseline;
    // A configuration rotation may arrive before the next inset callback.
    if((screen.width()>screen.height())!=(bars.width>bars.height))return baseline;
    const double sx=screen.width()/bars.width,sy=screen.height()/bars.height;
    const auto x1=std::clamp(bars.left*sx,0.,screen.width()),x2=std::clamp(bars.right*sx,0.,screen.width());
    const auto y1=std::clamp(bars.top*sy,0.,screen.height()),y2=std::clamp(bars.bottom*sy,0.,screen.height());
    const auto safe=screen.adjusted(x1,y1,-x2,-y2);
    const auto result=baseline.intersected(safe);
    return result.isValid()?result:baseline;
}
// Back gesture is a transient, separate reservation, not a system-bar
// visibility change. The platform reports the safe display edge while the
// icon remains OS-owned; do not relocate it or exclude the back gesture.
inline SystemBarInsets backGestureInsets(int width,int height,int edge,int safe,int indicator,double progress,bool active,bool reduced)
{
    if(!active||width<=0||height<=0||(edge!=0&&edge!=1))return {};
    const int limit=std::max(0,width/3);
    const int base=std::clamp(safe,0,limit),extra=std::clamp(indicator,0,limit-base);
    const double t=std::isfinite(progress)?std::clamp(progress,0.,1.):0.;
    // The indicator starts appearing early: ease into the cutout's full
    // safe edge before allowing the extra clearance to follow progress.
    const double eased=1.-std::pow(1.-t,3.);
    const int reserve=reduced?base+extra:int(std::round((base+extra)*eased));
    return {width,height,edge==0?reserve:0,0,edge==1?reserve:0,0};
}
inline RectF systemAndBackWorkspace(const RectF& screen,const RectF& cutoutBase,
                                    const SystemBarInsets& bars,const SystemBarInsets& back)
{
    // Intersection, never summation: overlapping notch, system bars and
    // a predictive-back clearance cannot double-reserve an edge.
    return systemBarsWorkspace(screen,systemBarsWorkspace(screen,cutoutBase,bars),back);
}
}

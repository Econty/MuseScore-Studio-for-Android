// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace muse::android {
// A typed, reversible timeline. The model commits immediately; only the
// presentation value is sampled. A retarget starts from the *sampled* value.
inline double easeUiMotion(double t) { t=std::clamp(t,0.,1.); return t*t*(3.-2.*t); }
inline double interpolateUi(double a,double b,double t) {return a+(b-a)*t;}
template<size_t N> std::array<double,N> interpolateUi(const std::array<double,N>& a,const std::array<double,N>& b,double t)
{ std::array<double,N> out{};for(size_t i=0;i<N;++i)out[i]=interpolateUi(a[i],b[i],t);return out; }
template<class T> class AnimationTimeline {
public:
    void snap(const T& value) {m_from=m_target=value;m_duration=0.;}
    const T& target() const {return m_target;}
    T value(double now) const {return m_duration>0. ? interpolateUi(m_from,m_target,easeUiMotion((now-m_start)/m_duration)) : m_target;}
    bool active(double now) const {return m_duration>0. && now<m_start+m_duration;}
    void retarget(const T& to,double now,double duration,bool animate=true) {
        if(!animate || duration<=0.) {snap(to);return;}
        if(to==m_target)return;
        m_from=value(now);m_target=to;m_start=now;m_duration=m_from==m_target?0.:duration;
    }
private:
    T m_from{},m_target{};
    double m_start=0.,m_duration=0.;
};
}

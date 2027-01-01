// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "animation_timeline.h"
#include <cstdint>
#include <span>
#include <cmath>
#include <unordered_map>
#include <utility>

namespace muse::android {
class ButtonMotion {
public:
    using Box=std::array<double,4>;
    static constexpr double duration=215.;
    static constexpr size_t maxEntries=2048;
    void begin(double now,bool reduced) {++m_frame;m_now=now;m_reduced=reduced;m_active=false;}
    void end() {std::erase_if(m_buttons,[&](const auto& p){return p.second.seen!=m_frame;});std::erase_if(m_groups,[&](const auto& p){return p.second.seen!=m_frame;});}
    bool active() const {
        // Evaluate final values, not a sticky OR: conflicting duplicate IDs
        // settle in the same frame and must not sustain an idle redraw loop.
        return std::any_of(m_buttons.begin(),m_buttons.end(),[&](const auto& p){return p.second.seen==m_frame&&p.second.track.active(m_now);})
            ||std::any_of(m_groups.begin(),m_groups.end(),[&](const auto& p){return p.second.seen==m_frame&&p.second.track.active(m_now);});
    }
    size_t size() const {return m_buttons.size()+m_groups.size();}
    double button(uint64_t key,bool on,bool enabled=true) {
        const double target=on?1.:0.;
        auto it=m_buttons.find(key);
        if(it==m_buttons.end()) {
            if(size()>=maxEntries)return target;
            it=m_buttons.try_emplace(key).first;
            it->second.track.snap(target);
        }
        auto& state=it->second;
        if(state.seen+1<m_frame||m_reduced||!enabled)state.track.snap(target);
        else if(state.seen==m_frame&&state.track.target()!=target)state.track.snap(target); // conflicting duplicate identity: do not oscillate
        else state.track.retarget(target,m_now,duration);
        state.seen=m_frame;
        m_active|=state.track.active(m_now);
        return state.track.value(m_now);
    }
    Box group(uint64_t key,int selection,const Box& target,bool slide) {
        auto it=m_groups.find(key);
        if(it==m_groups.end()) {
            if(size()>=maxEntries)return target;
            it=m_groups.try_emplace(key).first;
            it->second.track.snap(target);it->second.selection=selection;
        }
        auto& state=it->second;
        // Rotation, scrolling or cutout-driven layout can change geometry
        // without changing selection. Do not turn that into stray movement.
        if(state.seen+1<m_frame||m_reduced||!slide||selection<0||state.selection<0
           ||(state.selection==selection&&state.track.target()!=target))state.track.snap(target);
        else if(state.selection!=selection)state.track.retarget(target,m_now,duration);
        state.seen=m_frame;state.selection=selection;
        m_active|=state.track.active(m_now);
        return state.track.value(m_now);
    }
private:
    struct Button {AnimationTimeline<double> track;uint64_t seen=0;};
    struct Group {AnimationTimeline<Box> track;uint64_t seen=0;int selection=-1;};
    std::unordered_map<uint64_t,Button> m_buttons;
    std::unordered_map<uint64_t,Group> m_groups;
    uint64_t m_frame=0;double m_now=0.;bool m_reduced=false,m_active=false;
};
// The same geometric lane test covers horizontal tab strips and vertical
// rails. Wrapped grids, cutout holes, broken lanes and unrelated controls
// deliberately use the existing per-cell fade rather than a travelling pill.
enum class SelectionLane { None, Horizontal, Vertical };
inline SelectionLane selectionLane(std::span<const ButtonMotion::Box> cells)
{
    if(cells.empty())return SelectionLane::None;
    bool horizontal=true,vertical=true;
    for(size_t i=0;i<cells.size();++i){
        const auto& r=cells[i];
        if(!std::all_of(r.begin(),r.end(),[](double x){return std::isfinite(x);})||r[2]<=0.||r[3]<=0.)
            return SelectionLane::None;
        if(!i)continue;
        const auto& p=cells[i-1];
        const double dx=r[0]-p[0]-p[2],dy=r[1]-p[1]-p[3];
        horizontal&=std::abs(r[1]-p[1])<=1.&&std::abs(r[3]-p[3])<=1.&&dx>=-1.&&dx<=16.;
        vertical&=std::abs(r[0]-p[0])<=1.&&std::abs(r[2]-p[2])<=1.&&dy>=-1.&&dy<=16.;
    }
    return horizontal?SelectionLane::Horizontal:vertical?SelectionLane::Vertical:SelectionLane::None;
}
inline thread_local ButtonMotion* currentButtonMotion=nullptr;
inline thread_local uint64_t currentButtonScope=0;
// Explicit semantic IDs only: never derive identity from physical bounds or
// paint order. Scopes separate simultaneous windows with identical actions.
inline uint64_t mixButtonKey(uint64_t a,uint64_t b) {return a^(b+0x9e3779b97f4a7c15ull+(a<<6)+(a>>2));}
class ButtonMotionScope {
public:
    explicit ButtonMotionScope(uint64_t key):m_previous(currentButtonScope){currentButtonScope=mixButtonKey(m_previous,key);}
    ~ButtonMotionScope(){currentButtonScope=m_previous;}
    ButtonMotionScope(const ButtonMotionScope&)=delete;
private:uint64_t m_previous;
};
class ButtonMotionFrame {
public:
    ButtonMotionFrame(ButtonMotion& motion,double now,bool reduced):m_motion(motion),m_previous(currentButtonMotion),m_scope(currentButtonScope)
    {currentButtonMotion=&motion;currentButtonScope=0;motion.begin(now,reduced);}
    ~ButtonMotionFrame(){m_motion.end();currentButtonMotion=m_previous;currentButtonScope=m_scope;}
    ButtonMotionFrame(const ButtonMotionFrame&)=delete;
private:ButtonMotion& m_motion;ButtonMotion* m_previous;uint64_t m_scope;
};
inline uint64_t buttonMotionKey(uint32_t action,int argument,uint32_t kind=0)
{return mixButtonKey(mixButtonKey(currentButtonScope,(uint64_t(action)<<32)|uint32_t(argument)),kind);}
inline double buttonMotionValue(uint64_t key,bool on,bool enabled=true)
{return currentButtonMotion?currentButtonMotion->button(key,on,enabled):(on?1.:0.);}
}

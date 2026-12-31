// SPDX-License-Identifier: GPL-3.0-only
#include "../app/system_bars_viewport.h"
#include <cassert>
#include <iostream>
using namespace muse;using namespace muse::android;
int main(){
    const RectF screen(0,0,1280,800);
    const SystemBarInsets hidden{1280,800,0,0,0,0},visible{1280,800,0,50,80,42};
    SystemBarMotion m;
    assert(m.report(hidden,BarInsetsPhase::Stable,0.,false)==hidden);
    // HyperOS-like one-shot stable insets: first sample unchanged, then
    // monotone nontrivial values and exact target without a second event.
    assert(m.report(visible,BarInsetsPhase::Stable,10.,false)==hidden&&m.running());
    m.sample(55.,false);
    auto middle=m.sample(100.,false);
    assert(middle.left==0&&middle.right==40&&middle.top==25&&middle.bottom==21);
    assert(m.report(visible,BarInsetsPhase::Stable,100.,false)==middle);
    m.sample(145.,false);
    assert(m.sample(190.,false)==visible&&!m.running());
    assert(m.report(hidden,BarInsetsPhase::Stable,200.,false)==visible);
    int prior=visible.right;
    for(int i=1;i<=18;++i){auto f=m.sample(200.+10*i,false);assert(f.right<=prior);prior=f.right;}
    assert(m.sample(400.,false)==hidden&&!m.running());
    // Genuine animation progress remains exact. A lone jump in a progress
    // event, and a rapid reversal, are interpolated instead of teleporting.
    for(int r:{8,16,24,32}){auto f=hidden;f.right=r;assert(m.report(f,BarInsetsPhase::Progress,410.+r,false)==f);}
    assert(m.report(visible,BarInsetsPhase::Progress,460.,false).right==32&&m.running());
    auto before=m.sample(500.,false);
    assert(m.report(hidden,BarInsetsPhase::Stable,500.,false)==before);
    for(int i=1;i<=4;++i)m.sample(500.+45*i,false);
    assert(m.sample(680.,false)==hidden);
    // Even an OS jump followed by a 500ms slow frame must still draw
    // intermediate positions, not skip directly to the final layout.
    m.report(visible,BarInsetsPhase::Stable,690.,false);
    auto slow=m.sample(1190.,false);
    assert(slow.right>0&&slow.right<visible.right&&m.running());
    for(int i=1;i<=4;++i)m.sample(1190.+500*i,false);
    assert(m.sample(3200.,false)==visible);
    m.report(hidden,BarInsetsPhase::Stable,3300.,true);

    m.report(visible,BarInsetsPhase::Stable,3400.,false);
    assert(m.sample(3401.,true)==visible&&!m.running());
    assert(m.report(hidden,BarInsetsPhase::Stable,3402.,true)==hidden);
    // No permanent back strip. Left/right gestures respect the physical
    // cutout and don't double-subtract the same side navigation bar.
    auto b=backGestureInsets(1280,800,0,70,44,.5,true,false);
    assert(b.left>70&&b.left<114&&b.right==0);
    auto right=backGestureInsets(1280,800,1,70,44,1.,true,false);
    assert(right.right==114&&right.left==0);
    assert(backGestureInsets(1280,800,2,70,44,1.,true,false)==SystemBarInsets{});
    assert(backGestureInsets(1280,800,0,70,44,0.,true,true).left==114);
    assert(backGestureInsets(1280,800,0,70,44,1.,false,false)==SystemBarInsets{});
    assert(systemAndBackWorkspace(screen,RectF(70,0,1210,800),{1280,800,80,0,0,0},{1280,800,114,0,0,0})==RectF(114,0,1166,800));
    assert(systemAndBackWorkspace(screen,screen,visible,{1280,800,114,0,0,0})==RectF(114,50,1086,708));
    const auto portrait=RectF(0,0,800,1280);
    assert(systemAndBackWorkspace(portrait,portrait,hidden,right)==portrait);
    std::cout<<"system inset motion: stable-only, single jump, true progress, reversal, reduced, back gesture and combined geometry PASS\n";
}

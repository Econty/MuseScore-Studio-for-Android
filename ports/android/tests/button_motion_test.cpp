#include "../app/button_motion.h"
#include "../app/radio_indicator_motion.h"
#include <cassert>
#include <cmath>
using namespace muse::android;
int main(){
    AnimationTimeline<double> t;t.snap(0);t.retarget(1,0,170);assert(t.value(0)==0);assert(t.value(85)==.5);assert(t.value(170)==1&&!t.active(170));
    t.retarget(0,85,170);assert(t.value(85)==.5);assert(t.value(255)==0);
    ButtonMotion m;auto scalar=[&](double ms,bool on,bool reduced=false){ButtonMotionFrame f(m,ms,reduced);return buttonMotionValue(buttonMotionKey(5,3),on);};
    assert(scalar(0,true)==1&&!m.active());assert(scalar(10,false)==1&&m.active());assert(scalar(117.5,false)==.5);assert(scalar(117.5,true)==.5);assert(scalar(332.5,true)==1&&!m.active());assert(scalar(340,false,true)==0&&!m.active());
    {ButtonMotionFrame f(m,341,false);} assert(m.size()==0);assert(scalar(342,true)==1&&!m.active());
    ButtonMotion::Box a{0,0,30,20},b{40,0,70,20},c{120,0,25,20};
    auto box=[&](double ms,int i,ButtonMotion::Box x,bool slide=true,bool reduced=false){ButtonMotionFrame f(m,ms,reduced);return m.group(1,i,x,slide);};
    assert(box(400,0,a)==a);assert(box(410,1,b)==a);const auto mid=box(517.5,1,b);assert(mid[0]==20&&mid[2]==50);assert(box(517.5,2,c)==mid);assert(box(732.5,2,c)==c&&!m.active());
    assert(box(733,1,b,false)==b);assert(box(734,2,c,true,true)==c);auto moved=c;moved[1]=20;assert(box(735,2,moved)==moved&&!m.active());
    // Conflicting duplicate paint IDs settle at the last semantic state,
    // without scheduling an idle redraw indefinitely.
    {ButtonMotionFrame f(m,740,false);const auto k=buttonMotionKey(8,4);buttonMotionValue(k,true);buttonMotionValue(k,false);assert(!m.active());}
    {ButtonMotionFrame f(m,745,false);const auto k=buttonMotionKey(8,4);buttonMotionValue(k,true);buttonMotionValue(k,false);assert(!m.active());}
    {ButtonMotionFrame f(m,750,false);const auto a=buttonMotionKey(8,4);ButtonMotionScope scope(11);const auto b=buttonMotionKey(8,4);assert(a!=b);}
    {ButtonMotionFrame f(m,760,false);for(int i=0;i<3000;++i)buttonMotionValue(buttonMotionKey(3,i),true);assert(m.size()<=ButtonMotion::maxEntries);}
    const std::array<ButtonMotion::Box,3> horizontal{{a,b,c}};
    assert(selectionLane(horizontal)==SelectionLane::Horizontal);
    const std::array<ButtonMotion::Box,3> vertical{{{0,0,60,44},{0,44,60,44},{0,88,60,44}}};
    assert(selectionLane(vertical)==SelectionLane::Vertical);
    auto broken=vertical;broken[1][0]=12;assert(selectionLane(broken)==SelectionLane::None);
    broken=vertical;broken[1][1]+=40;assert(selectionLane(broken)==SelectionLane::None);
    broken=vertical;broken[1][2]=0;assert(selectionLane(broken)==SelectionLane::None);
    ButtonMotion rail;
    auto select=[&](double now,int i,bool reduced=false){ButtonMotionFrame f(rail,now,reduced);return rail.group(12,i,vertical[i],true);};
    assert(select(0,0)==vertical[0]);assert(select(10,2)==vertical[0]);auto midway=select(117.5,2);assert(midway[1]==44);
    assert(select(117.5,0)==midway);assert(select(332.5,0)==vertical[0]);assert(select(335,2,true)==vertical[2]&&!rail.active());
    // Actual shared scalar timelines for two circular options. Both
    // directions maintain the centered dot; no moving-group lane is created.
    ButtonMotion radio;
    auto samples=[&](double time,int chosen,bool reduced=false,bool enabled=true){
        ButtonMotionFrame f(radio,time,reduced);
        return std::array{radioIndicatorArtwork(buttonMotionValue(buttonMotionKey(901,0),chosen==0,enabled)),
                          radioIndicatorArtwork(buttonMotionValue(buttonMotionKey(901,1),chosen==1,enabled))};
    };
    const auto start=samples(0.,0);
    assert(start[0].dotDiameterFactor==.5&&start[0].dotOpacity==1.&&start[1].dotDiameterFactor==0.);
    const auto changed=samples(10.,1);
    assert(changed[0].ringOpacity==1.&&changed[1].ringOpacity==0.&&radio.active());
    const auto middle=samples(117.5,1);
    for(const auto& circle:middle)assert(circle.dotDiameterFactor==.25&&circle.dotOpacity==.5&&circle.ringOpacity==.5);
    const auto reversed=samples(117.5,0);
    assert(reversed[0].dotDiameterFactor==middle[0].dotDiameterFactor&&reversed[1].dotOpacity==middle[1].dotOpacity);
    const auto settle=samples(332.5,0);
    assert(settle[0].dotDiameterFactor==.5&&settle[1].ringOpacity==0.&&!radio.active());
    const auto reduced=samples(334.,1,true);
    assert(reduced[0].dotDiameterFactor==0.&&reduced[1].dotDiameterFactor==.5&&!radio.active());
    const auto disabled=samples(335.,0,false,false);
    assert(disabled[0].dotOpacity==1.&&disabled[1].dotOpacity==0.&&!radio.active());
    assert(radio.size()==2); // two scalar tracks, never a moving selection group
    for(int i=0;i<=215;++i){
        const auto art=radioIndicatorArtwork(easeUiMotion(i/215.));
        assert(art.dotOpacity>=0.&&art.dotOpacity<=1.&&art.dotDiameterFactor>=0.&&art.dotDiameterFactor<=.5);
        assert(art.dotDiameterFactor==.5*art.dotOpacity&&art.ringOpacity==art.dotOpacity);
    }
}

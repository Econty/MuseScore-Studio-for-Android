// SPDX-License-Identifier: GPL-3.0-only
#include "../app/splash_scene.h"
#include "../app/splash_strings.h"
#include <cassert>
#include <iostream>
#include <set>
using namespace muse::android::splash;
int main(){
    Scene s;s.resize(1280,800);s.reset();
    for(int n=0;n<180;++n)s.update(1.f/60);
    const auto idle=s.mesh();assert(!idle.empty()&&s.fan.size()==frontCount+backCount+wireCount);
    const auto hit=s.fan.back().edge[28].center;assert(s.hitRibbon(hit));
    s.pointer(hit,true);s.move(hit+Vec{25,30});s.update(.05f);s.release();
    const auto before=s.mesh();
    s.beginFlight();const auto at=s.mesh();assert(before.size()==at.size());
    for(size_t j=0;j<before.size();++j){assert(before[j].x==at[j].x&&before[j].y==at[j].y&&before[j].dx==at[j].dx&&before[j].dy==at[j].dy);}
    const Vec source{2,3},tangent{4,-1};
    float last=source.length();
    for(int i=0;i<=120;++i){
        const float age=i/100.f;
        const auto radius=departureRadius(source,tangent,age,1.f);
        assert(std::abs(radius.length()-source.length()*departureWidthScale(age))<.0001f);
        assert(radius.length()+.0001f>=last);last=radius.length();
    }
    assert(departureWidthScale(0)==1.f&&departureWidthScale(1.05f)==3.f);
    assert(departureRadius(source,tangent,0,1).x==source.x);
    std::set<int> ranks,heard;
    for(auto& p:s.parts)if(!p.wire){assert(ranks.insert(p.rank).second);assert(p.half==.2f);assert(std::abs(p.start-p.rank*launchStep)<.00001f);}
    assert(ranks.size()==ribbonCount&&*ranks.begin()==0&&*ranks.rbegin()==ribbonCount-1);
    float real=0;
    while(!s.finished()&&real<7){
        s.update(1.f/120);real+=1.f/120;
        for(int rank:s.departures)assert(heard.insert(rank).second);
        s.departures.clear();
        const auto& v=s.mesh();for(auto& a:v)assert(std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.dx)&&std::isfinite(a.dy));
    }
    assert(s.finished()&&heard==ranks&&real<maxFlight);
    s.resize(540,900);s.reset();assert(s.layout.portrait&&s.layout.logo.w>0&&s.layout.github.w>0);
    s.beginFlight();for(int i=0;i<100;++i)s.update(.01);assert(!s.mesh().empty());
    s.reset(true);s.beginFlight();s.update(.1f);s.update(.1f);assert(s.finished());
    for(int n=0;n<15;++n){
        const auto pcm=stringPcm(n,33+unsigned(n));assert(pcm.size()>10000);
        assert(pcm.front()==0&&pcm.back()==0);
        int maxv=0;for(auto x:pcm)maxv=std::max(maxv,std::abs(int(x)));assert(maxv>2000&&maxv<32767);
        // Independent autocorrelation near the expected fundamental period.
        const int expect=int(std::lround(stringRate/stringFrequency(n)));double best=-1e30;int lagBest=0;
        for(int lag=std::max(2,expect-3);lag<=expect+3;++lag){double corr=0;for(int i=300;i<2500;++i)corr+=double(pcm[i])*pcm[i+lag];if(corr>best){best=corr;lagBest=lag;}}
        assert(std::abs(lagBest-expect)<=2);
        assert(pcm!=stringPcm(n,931+unsigned(n)));
        if(n>=5)assert(std::abs(stringFrequency(n)/stringFrequency(n-5)-2.)<1e-9);
    }
    std::cout<<"Splash geometry: 220 unique departures, continuous first frame, both orientations and reduced motion; original 15 tuned plucked strings passed\n";
}

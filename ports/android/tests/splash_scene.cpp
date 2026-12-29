// SPDX-License-Identifier: GPL-3.0-only
#include "../app/splash_scene.h"
#include "../app/splash_strings.h"
#include <cassert>
#include <iostream>
#include <set>
#include <string_view>
using namespace muse::android::splash;
int main(){
    const auto luminance=[](unsigned hex) {
        const auto c=rgb(hex);
        const auto linear=[](float v){return v<=.04045f?v/12.92f:std::pow((v+.055f)/1.055f,2.4f);};
        return .2126f*linear(c.r)+.7152f*linear(c.g)+.0722f*linear(c.b);
    };
    const auto contrast=[&](unsigned a,unsigned b){float A=luminance(a),B=luminance(b);return (std::max(A,B)+.05f)/(std::min(A,B)+.05f);};
    const auto dark=paletteFor(Appearance::Dark),light=paletteFor(Appearance::Light),hc=paletteFor(Appearance::HighContrast);
    assert(!dark.light&&light.light&&hc.light&&hc.highContrast);
    assert(luminance(dark.background)<.03f&&luminance(light.background)>.85f);
    for(auto p:{dark,light,hc}){
        assert(contrast(p.credit,p.background)>4.5f&&contrast(p.meta,p.background)>4.5f);
        assert(contrast(p.buttonText,p.buttonFill)>4.5f);
    }
    assert(std::string_view(dark.logoAsset)!=std::string_view(light.logoAsset));
    for(const auto dims:std::array<std::pair<float,float>,5>{{{1280,800},{2400,1080},{1080,2400},{780,1024},{480,300}}}) {
        const auto l=layoutFor(dims.first,dims.second);
        const auto same=[](float a,float b){return std::abs(a-b)<.001f;};
        assert(same(l.progress.x,l.brandContent.x)&&same(l.progress.w,l.brandContent.w));
        assert(same(l.web.x,l.brandContent.x)&&same(l.github.x+l.github.w,l.brandContent.x+l.brandContent.w*(l.portrait?1.f:.86f)));
        assert(l.web.w>l.github.w&&l.web.x+l.web.w<l.github.x);
        for(auto box:{l.web,l.github}) {
            auto c=linkContent(box,l.linksScale);
            assert(c.icon.x>=box.x&&c.icon.x+c.icon.w<c.title.x);
            assert(c.title.x+c.title.w<=box.x+box.w&&c.subtitle.y+c.subtitle.h<box.y+box.h);
            assert(c.radius>0&&c.titleSize>c.subtitleSize);
        }
        assert(same(l.metaBox.x,l.brandContent.x)&&same(l.metaBox.w,l.brandContent.w));
        assert(l.progress.y+l.progress.h<l.web.y);
        assert(same(l.web.y,l.github.y));
        assert(l.metaBox.y>l.web.y&&l.metaBox.y+l.metaBox.h<l.web.y+l.web.h);
        assert(l.web.y+l.web.h<l.h&&l.metaBox.y+l.metaBox.h<l.h);
        assert(l.logo.contains({l.brandContent.x+l.brandContent.w*.5f,l.brandContent.y+l.brandContent.h*.5f}));
    }
    Scene s;s.resize(1280,800);s.reset(false,20261264);
    for(int n=0;n<180;++n)s.update(1.f/60);
    const auto idle=s.mesh();assert(!idle.empty()&&s.fan.size()==frontCount+backCount+wireCount);
    const auto hit=s.fan.back().edge[28].center;assert(s.hitRibbon(hit));
    s.pointer(hit,true);s.move(hit+Vec{25,30});s.update(.05f);s.release();
    const auto before=s.mesh();
    s.beginFlight();const auto at=s.mesh();assert(before.size()==at.size());
    for(size_t j=0;j<before.size();++j){assert(before[j].x==at[j].x&&before[j].y==at[j].y&&before[j].dx==at[j].dx&&before[j].dy==at[j].dy);}
    const Vec source{2,3},tangent{4,-1};
    const float sourceWidth=source.length(),D=570.f;
    assert(departureHalfWidth(sourceWidth,D,1,.2f,0,.5f)==sourceWidth);
    assert(departureRadius(source,tangent,0,1,sourceWidth).x==source.x);
    for(int layer=0;layer<3;++layer){
        assert(departureTipScale(layer,0,0)==1.f);
        assert(departureTipScale(layer,0,.18f)==0.f&&departureTipScale(layer,1,.18f)==0.f);
        assert(departureTipScale(layer,.5f,.18f)==1.f);
        float previous=0;
        for(int i=0;i<=50;++i){
            const float u=i/100.f,v=departureTipScale(layer,u,.18f);
            assert(v>=previous&&std::abs(v-departureTipScale(layer,1-u,.18f))<.0001f);previous=v;
        }
        assert(departureRadius(source,tangent,.5f,1,sourceWidth*departureTipScale(layer,0,.5f)).length()==0.f);
    }
    assert(departureOpacity(4.0f)==1.f&&departureOpacity(maxFlight)==0.f);
    assert(std::abs(departureOpacity(5.4f)-.66f)<.0001f);
    float opacity=1;
    for(int i=0;i<=660;++i){float v=departureOpacity(i/100.f);assert(v<=opacity+.0001f&&v>=0);opacity=v;}

    float prevWidth=sourceWidth,prevTravel=0,prevZoom=1;
    for(int i=0;i<=600;++i){
        const float age=i/100.f;
        const float width=departureHalfWidth(sourceWidth,D,1,.2f,age,.5f);
        const auto radius=departureRadius(source,tangent,age,1,width);
        assert(std::abs(radius.length()-width)<.001f);
        assert(width+.0001f>=prevWidth);prevWidth=width;
        const float travel=departureTravel(age,1200,.2f);
        assert(travel>=prevTravel);prevTravel=travel;
        const float zoom=departureZoom(age);
        assert(zoom>=prevZoom);prevZoom=zoom;
    }
    assert(prevZoom>2.5f);
    assert(departureHalfWidth(sourceWidth,D,1,.2f,1,.5f)>3*departureHalfWidth(sourceWidth,D,0,.2f,1,.5f));
    assert(departureHalfWidth(sourceWidth,D,0,.99f,1,.5f)<departureHalfWidth(sourceWidth,D,0,.2f,1,.5f));
    // A small curved test path: points are exactly preserved at each original
    // arc knot, and equally advanced material coordinates sample the same
    // trajectory instead of a translated, pre-bent strip.
    FlightPath q;
    q.add({0,0});q.add({3,4});q.add({8,4});q.add({8,9});q.add({8,14});
    for(size_t i=0;i<q.arc.size();++i)assert((q.at(q.arc[i])-q.points[i]).length()<.0001f);
    assert((q.at(q.arc[0]+10)-q.at(q.arc[2])).length()<.0001f);
    for(size_t i=1;i+1<q.arc.size();++i) {
        const auto a=q.sample(q.arc[i]-.0001f),b=q.sample(q.arc[i]+.0001f);
        assert((a.tangent-b.tangent).length()<.001f);
        assert(std::abs(a.tangent.length()-1.f)<.0001f);
    }
    // Test the live strip interpolation independently at all original knots.
    const auto& testEdge=s.fan.front().edge;
    for(size_t i=0;i<testEdge.size();++i)assert((sampleEdge(testEdge,float(i)).center-testEdge[i].center).length()<.0001f);
    std::set<int> ranks,slots,heard;
    for(auto& p:s.parts)if(!p.wire){assert(ranks.insert(p.rank).second);assert(slots.insert(p.launchRank).second);assert(p.half==.2f);assert(std::abs(p.start-p.launchRank*launchStep)<.00001f);assert(std::abs(p.rank-p.launchRank)<=4);}
    assert(slots==ranks);
    assert(ranks.size()==ribbonCount&&*ranks.begin()==0&&*ranks.rbegin()==ribbonCount-1);
    float real=0;size_t pathsChecked=0;
    while(!s.finished()&&real<7){
        s.update(1.f/120);real+=1.f/120;
        for(int rank:s.departures)assert(heard.insert(rank).second);
        s.departures.clear();
        const auto& v=s.mesh();for(auto& a:v)assert(std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.dx)&&std::isfinite(a.dy));
        for(const auto& p:s.parts)if(!p.path.points.empty()&&p.captured.size()==p.path.material.size()){
            for(size_t i=0;i<p.captured.size();++i){
                const auto& e=p.captured[i];assert((p.path.at(p.path.material[i])-(e.center+e.radius*p.offset)).length()<.003f);
            }
            ++pathsChecked;
        }
    }
    assert(s.finished()&&heard==ranks&&real<maxFlight&&pathsChecked>220);
    // Distinct automatic seeds for ordinary replays; deterministic injected
    // seeds make the regression independent of the current system clock.
    Scene a,b,c;
    a.resize(960,540);b.resize(960,540);c.resize(960,540);
    a.reset();const auto seed=a.seed();a.reset();assert(a.seed()!=seed);
    a.reset(false,1234);b.reset(false,1234);c.reset(false,5678);
    assert(a.seed()==b.seed()&&a.seed()!=c.seed());
    for(int i=0;i<180;++i){a.update(1.f/60);b.update(1.f/60);c.update(1.f/60);}
    assert((a.fan.back().edge[20].center-b.fan.back().edge[20].center).length()<.0001f);
    assert((a.fan.back().edge[20].center-c.fan.back().edge[20].center).length()>1.f);
    a.beginFlight();b.beginFlight();c.beginFlight();
    int different=0;for(size_t i=0;i<a.parts.size();++i){
        assert(a.parts[i].launchRank==b.parts[i].launchRank);
        different+=a.parts[i].launchRank!=c.parts[i].launchRank;
    }
    assert(different>100);
    for(int i=0;i<110;++i){a.update(1.f/60);b.update(1.f/60);c.update(1.f/60);}
    auto av=a.mesh(),bv=b.mesh(),cv=c.mesh();
    assert(av.size()==bv.size()&&!av.empty()&&!cv.empty());
    for(size_t i=0;i<av.size();++i){assert(av[i].x==bv[i].x&&av[i].y==bv[i].y&&av[i].dx==bv[i].dx&&av[i].dy==bv[i].dy);}
    bool differentPath=false;for(size_t i=0;i<a.parts.size();++i)if(!a.parts[i].path.points.empty()&&!c.parts[i].path.points.empty()){
        const auto& x=a.parts[i].path;const auto& y=c.parts[i].path;
        differentPath|=(x.at(x.arc.back()*.5f)-y.at(y.arc.back()*.5f)).length()>5.f;
    }
    assert(differentPath);
    s.resize(540,900);s.reset(false,42);assert(s.layout.portrait&&s.layout.logo.w>0&&s.layout.github.w>0);
    s.beginFlight();for(int i=0;i<100;++i)s.update(.01);assert(!s.mesh().empty());
    while(!s.finished()){s.update(.016f);s.mesh();}assert(s.finished());
    // Static startup mode never asks Scene to begin a flight, and repeats
    // the same frozen geometry while progress data changes independently.
    s.reset(true,42);
    const auto staticPose=s.mesh(); const auto staticT=s.t;
    for(int i=0;i<12;++i){s.update(0.f);const auto frame=s.mesh();
        assert(s.frozen&&!s.flying&&s.t==staticT&&s.departures.empty()&&frame.size()==staticPose.size());
        for(size_t j=0;j<frame.size();++j)assert(frame[j].x==staticPose[j].x&&frame[j].y==staticPose[j].y&&frame[j].dx==staticPose[j].dx&&frame[j].dy==staticPose[j].dy);
    }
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
    std::cout<<"Splash palette contrast and geometry: 220 unique departures, continuous first frame, seeded distinct replays, smooth spline tangents and arc-length chain travel, layer widths, zero-width tips, translucent finish, push-in camera, both orientations and reduced motion; original 15 tuned plucked strings passed\n";
}

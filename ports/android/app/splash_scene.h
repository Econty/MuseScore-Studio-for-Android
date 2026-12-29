// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <numeric>
#include <random>
#include <cmath>
#include <cstdint>
#include <vector>
#include <utility>

namespace muse::android::splash {
constexpr float pi=3.14159265358979323846f;
constexpr int frontCount=25, backCount=19, slices=5, wireCount=5;
constexpr int ribbonCount=(frontCount+backCount)*slices;
constexpr float flightSpeed=1.2f, launchStep=1.f/60.f, angleStep=.36f*pi/180.f;
constexpr float maxFlight=6.6f; // source animation time, sped up by flightSpeed
constexpr float thickness=2.f;
inline float unit(float x) { return std::clamp(x,0.f,1.f); }
inline float sq(float x) { return x*x; }
inline float smooth(float a,float b,float x) { x=unit((x-a)/(b-a)); return x*x*(3-2*x); }
inline float mix(float a,float b,float t) { return a+(b-a)*t; }
inline float peak(float x) { return 1.f/(1.f+x*x); }
struct Vec {
    float x=0,y=0;
    Vec operator+(Vec b) const {return {x+b.x,y+b.y};}
    Vec operator-(Vec b) const {return {x-b.x,y-b.y};}
    Vec operator*(float f) const {return {x*f,y*f};}
    float length() const {return std::hypot(x,y);}
};
inline Vec mix(Vec a,Vec b,float t){return a+(b-a)*t;}
inline float dot(Vec a,Vec b){return a.x*b.x+a.y*b.y;}
inline Vec normalized(Vec v){const float l=v.length();return l>.00001f?v*(1.f/l):Vec{};}
inline Vec hermite(Vec a,Vec da,Vec b,Vec db,float t) {
    const float t2=t*t,t3=t2*t;
    return a*(2*t3-3*t2+1)+da*(t3-2*t2+t)+b*(-2*t3+3*t2)+db*(t3-t2);
}
inline uint64_t newSceneSeed() {
    // The sequence component makes fast replays distinct, even if the clock
    // or platform entropy source is coarse. No per-frame random jitter.
    static std::atomic<uint64_t> replay{0};
    uint64_t value=uint64_t(std::chrono::steady_clock::now().time_since_epoch().count())
                   ^ (++replay*0x9e3779b97f4a7c15ULL);
    try { std::random_device rd;value^=(uint64_t(rd())<<32)^uint64_t(rd()); } catch(...) {}
    return value?value:1;
}
// A material point travels by arc length along one fixed centreline.  No
// independent time-dependent translation, bend or rotation of the whole strip.
struct FlightPath {
    std::vector<Vec> points;
    std::vector<float> arc;
    std::vector<float> material;
    void add(Vec p) {
        if(points.empty()){points.push_back(p);arc.push_back(0);return;}
        const float d=(p-points.back()).length();
        if(d<.00001f)return;
        points.push_back(p);arc.push_back(arc.back()+d);
    }
    struct Location {Vec position,tangent;};
    Location sample(float s) const {
        if(points.size()<2)return {points.empty()?Vec{}:points.front(),{}};
        s=std::clamp(s,0.f,arc.back());
        const auto hi=std::upper_bound(arc.begin(),arc.end(),s);
        const size_t j=std::min(points.size()-1,size_t(hi-arc.begin())),i=j-1;
        const float length=arc[j]-arc[i],t=(s-arc[i])/length;
        const auto a=points[i],b=points[j];
        const auto da=normalized(points[j]-points[i?i-1:i])*length;
        const auto db=normalized(points[std::min(points.size()-1,j+1)]-points[i])*length;
        const float t2=t*t;
        // Derivative of the same Hermite spline: the strip's cross section
        // rotates with the continuous tangent, rather than adjacent chords.
        const auto tangent=normalized((b-a)*(6*t-6*t2)+da*(3*t2-4*t+1)+db*(3*t2-2*t));
        return {hermite(a,da,b,db,t),tangent};
    }
    Vec at(float s) const {return sample(s).position;}

};
inline float departureTravel(float age,float length,float lane) {
    // Ease into motion, then accelerate the tail out along the same path.
    const float speed=mix(.91f,1.08f,lane)*(1.f+.035f*std::sin(lane*35.f));
    return length*speed*(.47f*(age-.13f*(1.f-std::exp(-age/.13f)))+.16f*age*age+.20f*sq(std::max(0.f,age-1.6f)));
}
inline float departureZoom(float flight){return 1.f+2.5f*smooth(.40f,4.3f,flight);}
// Keep the exact captured cross section on the departure frame. Over a short
// easing interval, sculpt both physical ends to a genuine zero-width point;
// the broad background bands need a longer taper than fine foreground lines.
inline float departureTipScale(int layer,float u,float age) {
    const float taper=layer==1?.15f:layer==2?.09f:.105f;
    const float pointed=smooth(0.f,taper,u)*smooth(1.f,1.f-taper,u);
    return mix(1.f,pointed,smooth(0.f,.18f,age));
}
// During the close-up the rear stays opaque. When the actual editor begins
// coming through, the last bands gently become translucent, then vanish.
inline float departureOpacity(float flight) {
    return (1.f-.34f*smooth(4.10f,5.40f,flight))*(1.f-smooth(5.55f,maxFlight,flight));
}

inline float departureHalfWidth(float original,float depth,int layer,float lane,float age,float across)
{
    const float last=1.f-smooth(.78f,1.f,lane);
    // Rear ribbons become broad, opaque overlapping bands. Foreground
    // ribbons remain slender so those bands can be seen between them.
    const float target=layer==1?std::max(original*mix(2.5f,5.5f,last),depth*mix(.008f,.027f,last)):
                       layer==2?std::max(original*1.35f,depth*.0012f):
                       std::clamp(original*mix(.8f,1.2f,last),depth*.00085f,depth*mix(.0010f,.0018f,last));
    return mix(original,target*(.92f+.08f*std::sin(pi*across)),smooth(0.f,.85f,age));
}
inline Vec departureRadius(Vec source,Vec tangent,float age,float orient,float width)
{
    if(age<=0.f)return source;
    const float start=source.length();
    Vec direction=normalized(source)*orient;
    const Vec normal=normalized(Vec{-tangent.y,tangent.x});
    if(start<=.00001f)direction=normal;
    else if(normal.length()>.00001f)direction=normalized(mix(direction,normal,smooth(0,.27f,age)));
    return direction*width;
}

struct Rgb {float r=0,g=0,b=0;};
inline Rgb mix(Rgb a,Rgb b,float t){return {mix(a.r,b.r,t),mix(a.g,b.g,t),mix(a.b,b.b,t)};}
inline Rgb rgb(unsigned h){return {float(h>>16&255)/255,float(h>>8&255)/255,float(h&255)/255};}
enum class Appearance { Dark, Light, HighContrast };
struct AppearancePalette {
    unsigned background,credit,meta,buttonFill,buttonText,webStroke,githubStroke;
    const char* logoAsset;
    bool light,highContrast;
};
inline constexpr AppearancePalette paletteFor(Appearance appearance) {
    switch(appearance) {
    case Appearance::Light:
        return {0xF1F3F6,0x365B7B,0x5D5289,0xFFFFFF,0x111132,0xBACBDA,0xC4BFE0,
                "branding/splash_brand_light.png",true,false};
    case Appearance::HighContrast:
        return {0xFFFFFF,0x163D65,0x33245B,0xFFFFFF,0x000000,0x42526A,0x42526A,
                "branding/splash_brand_light.png",true,true};
    case Appearance::Dark:
    default:
        return {0x16191F,0xA5DFFF,0xC4BAFF,0x152237,0xE7F3FF,0x33506E,0x53517D,
                "branding/splash_brand.png",false,false};
    }
}

struct Box {
    float x=0,y=0,w=0,h=0;
    bool contains(Vec p) const {return p.x>=x&&p.x<=x+w&&p.y>=y&&p.y<=y+h;}
};
struct LinkPalette { unsigned top, middle, bottom, stroke, icon, title, subtitle; };
inline constexpr LinkPalette linkPalette(Appearance a,bool github) {
    if(a==Appearance::HighContrast)
        return github?LinkPalette{0xffffff,0xffffff,0xffffff,0x42526a,0x33245b,0x000000,0x33245b}:
                      LinkPalette{0xffffff,0xffffff,0xffffff,0x42526a,0x163d65,0x000000,0x163d65};
    if(a==Appearance::Light)
        return github?LinkPalette{0xf7f4ff,0xe9e7fa,0xf3f2fc,0xc7b9fb,0x30288e,0x111132,0x30288e}:
                      LinkPalette{0xf5fdff,0xe2f4f9,0xf0f9fc,0x8bdcf5,0x08a7d4,0x111132,0x175479};
    return github?LinkPalette{0x38436c,0x25304f,0x24304c,0x7771c1,0xe0d8ff,0xf5f2ff,0xd2c8ff}:
                  LinkPalette{0x204961,0x132a3e,0x123145,0x2699bf,0x39d9ee,0xf1f8ff,0xb4e7ff};
}
struct LinkTileContent { Box icon,title,subtitle;float radius,titleSize,subtitleSize; };
inline LinkTileContent linkContent(Box b,float scale) {
    const float iconSize=std::min(30.f*scale,b.h*.50f);
    const float pad=15.f*scale, gap=12.f*scale;
    const float x=b.x+pad+iconSize+gap,w=std::max(1.f,b.x+b.w-x-pad*.55f);
    return {{b.x+pad,b.y+(b.h-iconSize)*.5f,iconSize,iconSize},
            {x,b.y+9.f*scale,w,25.f*scale},
            {x,b.y+34.f*scale,w,20.f*scale},
            12.f*scale,16.f*scale,12.4f*scale};
}
struct Layout {
    float w=1200,h=570,scale=1,rotation=0,k=1,brandScale=1,metaScale=1,creditScale=1,linksScale=1;
    bool portrait=false;
    Vec center{862,279}, brand{72,180}, credit,meta,links;
    Box logo,brandContent,creditBox,progress,metaBox,web,github;
    Vec design(float x,float y) const {return {x/scale,y/scale};}
};
inline Layout layoutFor(float width,float height) {
    Layout l;
    const float aspect=width/std::max(1.f,height);
    l.portrait=aspect<1.19f;
    l.w=l.portrait?760.f:std::max(1200.f,570.f*aspect); l.h=l.w/aspect; l.scale=width/l.w;
    if(l.portrait){
        const float tight=smooth(1230,690,l.h);
        l.brandScale=1.24f-.2f*tight;
        l.brand={(l.w-468*l.brandScale)/2,l.h*(.193f-.063f*tight)-41*l.brandScale};
        l.metaScale=1.48f-.39f*tight;
        l.center={l.w*.5f,l.h*(.73f+.107f*tight)}; l.rotation=1.19f;l.k=std::max(1.12f,l.h/905);
    }else{
        l.brandScale=std::min(1.2f,l.w/1200);
        l.brand={(l.w-1200)*.32f+72,l.h*.405f-41*l.brandScale};
        l.metaScale=std::max(l.brandScale,std::min(1.11f,l.h/570));
        l.center={l.w*(.718f+.092f*smooth(1.91f,1.19f,aspect)),l.h*.49f};
        l.k=std::min(1.59f,std::max({1.f,l.h/570,l.w/1330}));
    }
    l.creditScale=l.portrait?1.42f:1.06f*l.metaScale;
    l.linksScale=l.portrait?std::min(1.59f,l.h/590):l.metaScale;
    // Both 936x164 logo PNGs have visible alpha bounds [6,928) x
    // [16,153). Use the actual visible wordmark width as the single
    // layout column, rather than independent approximate widths.
    const float columnX=l.brand.x+3*l.brandScale, columnWidth=461*l.brandScale;
    l.brandContent={columnX,l.brand.y+8*l.brandScale,columnWidth,68.5f*l.brandScale};
    const float cy=l.brand.y+l.brandScale*81+l.creditScale*21;
    l.credit={columnX,cy};
    l.creditBox={columnX,cy-21*l.creditScale,columnWidth,25*l.creditScale};
    l.progress={columnX,cy+12*l.metaScale,columnWidth,41*l.metaScale};
    const float by=l.portrait?l.progress.y+l.progress.h+13*l.linksScale:
        std::max(l.h-117*l.linksScale,l.progress.y+l.progress.h+16*l.linksScale);
    const float gap=12*l.linksScale;
    // The reference uses a slightly wider web tile, compact lower row.
    // Keep sufficient text space in portrait, and preserve the logo column.
    const float rowWidth=columnWidth*(l.portrait?1.f:.86f);
    const float webWidth=(rowWidth-gap)*.535f;
    const float githubWidth=rowWidth-gap-webWidth;
    l.links={columnX,by};
    // A version is part of its respective link tile, never a loose label.
    const float versionY=by+35*l.linksScale;
    l.meta={columnX,versionY};
    l.metaBox={columnX,versionY,columnWidth,22*l.linksScale};
    l.logo={l.brand.x-14*l.brandScale,l.brand.y-7*l.brandScale,498*l.brandScale,99*l.brandScale};
    l.web={columnX,by,webWidth,66*l.linksScale};
    l.github={columnX+webWidth+gap,by,githubWidth,66*l.linksScale};
    return l;
}
struct Sample {Vec center,radius;Rgb face,rim;};
using Edge=std::vector<Sample>;
inline Sample sampleEdge(const Edge& edge,float index) {
    const int n=int(edge.size())-1;
    const int i=std::min(n-1,std::max(0,int(index))),j=i+1;
    const float t=unit(index-i);
    const auto& a=edge[i];const auto& b=edge[j];
    if(t<=0)return a;
    if(t>=1)return b;
    const auto& prev=edge[std::max(0,i-1)];const auto& next=edge[std::min(n,j+1)];
    const auto smoothVec=[&](Vec Sample::*member) {
        return hermite(a.*member,(b.*member-prev.*member)*.5f,
                       b.*member,(next.*member-a.*member)*.5f,t);
    };
    return {smoothVec(&Sample::center),smoothVec(&Sample::radius),mix(a.face,b.face,t),mix(a.rim,b.rim,t)};
}
struct Blade {int layer=0,index=0; Edge edge;};
struct Part {
    int blade=0,slice=0,rank=0,launchRank=0;float start=0,offset=0,half=1,along=1,across=0;bool wire=false,exited=false;
    Edge captured; // exact live edges captured at this slice's departure, never respawned
    FlightPath path;
};
struct Vertex {float x,y,dx,dy,r,g,b,alpha,er,eg,eb,meta;};
struct Pulse {float u,age;};
struct Point3 {float x,y,z;};
class Scene {
public:
    Layout layout;
    Appearance appearance=Appearance::Dark;
    Rgb accent=rgb(0x70AFEA);
    std::vector<Blade> fan;
    std::vector<Part> parts;
    std::vector<Vertex> vertices;
    std::vector<int> departures;
    float t=0,flight=0,phase=0,cam=1,hover=0,pressure=0,twist=0,ux=0,uy=0;
    Vec cursor,target,origin,drag,dragTarget,localCursor;
    bool flying=false,down=false,active=false,frozen=false,reduced=false;
    uint64_t seed() const{return m_seed;}
    bool finished() const {return flying&&(reduced?flight>=.22f:flight>=maxFlight||(!parts.empty()&&flight>=5.56f&&std::all_of(parts.begin(),parts.end(),[](const Part& p){return p.exited;})));}
    float backgroundAlpha() const {return flying?1.f-smooth(reduced?0.f:4.15f,reduced?.22f:5.56f,flight):1.f;}
    float brandAlpha() const {return flying?1.f-smooth(0,reduced?.2f:.84f,flight):1.f;}
    void resize(float w,float h) {
        auto next=layoutFor(w,h);
        if(layout.w!=next.w||layout.h!=next.h||layout.scale!=next.scale) {
            if(flying) { flight=maxFlight; }
            cursor=target=next.center;drag=dragTarget={};active=down=false;
        }
        layout=next;
    }
    void reset(bool reduce=false,uint64_t replaySeed=0) {
        m_seed=replaySeed?replaySeed:newSceneSeed();
        std::mt19937_64 rng(m_seed);
        const auto vary=[&](float a,float b){return std::uniform_real_distribution<float>(a,b)(rng);};
        m_phaseOffset=vary(-.65f,.65f);m_idleRate=vary(.88f,1.12f);
        m_gateBias=vary(-.025f,.025f);m_laneWarp=vary(.025f,.037f);
        m_wavePhase=vary(-pi,pi);m_speedBias=vary(.94f,1.06f);
        m_approach=vary(.88f,1.12f);m_sweepBias=vary(-.055f,.055f);
        std::iota(m_launchSlots.begin(),m_launchSlots.end(),0);
        // Shuffle only neighboring launch slots: preserves the ordered
        // sweep and occlusion, while changing the sequence in every run.
        for(size_t i=0;i<m_launchSlots.size();i+=5)
            std::shuffle(m_launchSlots.begin()+i,m_launchSlots.begin()+std::min(i+5,m_launchSlots.size()),rng);
        reduced=reduce;flying=false;frozen=reduce;t=reduce?3.8f:0.f;flight=0;
        hover=pressure=twist=ux=uy=0;active=down=false;drag=dragTarget={};cursor=target=layout.center;
        pulses.clear();parts.clear();departures.clear();fan.clear();vertices.clear();update(0);
    }
    void pointer(Vec p,bool press) {if(!active) cursor=p;target=p;active=true;if(press){down=true;origin=local(p);pulse(p);}}
    void move(Vec p) {pointer(p,false);if(down){const auto d=local(p)-origin;dragTarget={155*std::tanh(d.x/162),140*std::tanh(d.y/172)};}}
    void release(bool keepHover=false){down=false;active=keepHover;dragTarget={};}
    void pulse(Vec p) {pulses.push_back({std::clamp((730-local(p).y)/900,.12f,.9f),0});if(pulses.size()>5)pulses.erase(pulses.begin());}
    bool hitRibbon(Vec p) const {
        for(const auto& blade:fan)for(size_t i=0;i<blade.edge.size();i+=2)
            if((blade.edge[i].center-p).length()<std::max(13.f,blade.edge[i].radius.length()+7))return true;
        return false;
    }
    void beginFlight() {
        if(flying)return;
        if(fan.empty())buildFan();
        flying=true;flight=0;release();parts.clear();departures.clear();
        parts.reserve(ribbonCount+wireCount);
        for(int index=0;index<int(fan.size());++index){
            const auto& blade=fan[index];const bool wire=blade.layer==2;const int count=wire?1:slices;
            for(int h=0;h<count;++h){
                const int n=blade.index*slices+h;
                const int rank=wire?std::min(ribbonCount-1,int(std::lround((blade.index+.5f)*ribbonCount/wireCount))):
                    blade.layer?int(std::ceil(float(n+1)*ribbonCount/(backCount*slices)))-1:n*ribbonCount/(frontCount*slices);
                const float angle=(rank-(ribbonCount-1)*.5f)*angleStep;
                const int launchRank=m_launchSlots[rank];
                Part p{index,h,rank,launchRank,launchRank*launchStep,(2.f*h+1)/count-1,1.f/count,std::cos(angle),std::sin(angle),wire,false,{}, {}};
                if(launchRank==0){p.captured=blade.edge;if(!wire)departures.push_back(launchRank);}
                parts.push_back(std::move(p));
            }
        }
    }
    void update(float dt) {
        dt=std::clamp(dt,0.f,.1f);const float prior=flight;
        if(flying)flight+=dt*flightSpeed;
        if(!frozen)t+=dt;
        const float f=1-std::exp(-dt*9.5f);
        cursor=mix(cursor,target,f);pressure=mix(pressure,down?1.f:0.f,f);hover=mix(hover,active?1.f:0.f,f);drag=mix(drag,dragTarget,f);
        for(auto& p:pulses)p.age+=dt;
        std::erase_if(pulses,[](auto p){return p.age>1.97f;});
        phase=(t-2)*pi/3*m_idleRate+m_phaseOffset;cam=sq(1-smooth(-.3f,2.05f,t));localCursor=local(cursor);
        ux=hover*(cursor.x/layout.w-.5f)*2;uy=hover*(cursor.y/layout.h-.5f)*2;
        twist=.14f*ux-.16f*uy+drag.x*.0026f+drag.y*.00175f;
        if(!flying){buildFan();return;}
        if(reduced)return;
        if(prior<=launchStep*(ribbonCount-1)){
            auto old=std::move(fan);buildFan();
            if(old.size()==fan.size())for(auto& p:parts){
                if(!p.captured.empty()||p.start>flight)continue;
                const float a=unit((p.start-prior)/std::max(.00001f,flight-prior));
                auto& A=old[p.blade].edge;auto& B=fan[p.blade].edge;p.captured.resize(B.size());
                for(size_t i=0;i<B.size();++i)p.captured[i]={mix(A[i].center,B[i].center,a),mix(A[i].radius,B[i].radius,a),mix(A[i].face,B[i].face,a),mix(A[i].rim,B[i].rim,a)};
                if(!p.wire)departures.push_back(p.launchRank);
            }
        }
    }
    const std::vector<Vertex>& mesh() {
        vertices.clear();if(vertices.capacity()<84000)vertices.reserve(84000);
        if(reduced&&flying){for(const auto& blade:fan)emitBlade(blade,backgroundAlpha());return vertices;}
        if(!flying){for(const auto& blade:fan)emitBlade(blade,1);return vertices;}
        // Before the first child departs draw the original blade exactly,
        // then draw all its attached slices and already-departed children.
        size_t i=0;
        while(i<parts.size()){
            size_t end=i+1;while(end<parts.size()&&parts[end].blade==parts[i].blade)++end;
            float first=parts[i].start;for(size_t n=i+1;n<end;++n)first=std::min(first,parts[n].start);
            if(flight<=first)emitBlade(fan[parts[i].blade],1);
            else for(size_t n=i;n<end;++n)if(!parts[n].exited)emitPart(parts[n]);
            i=end;
        }
        // One actual camera push-in, applied equally to both layers, their
        // still-attached slices and every detached ribbon. No background
        // screen translation of individual strips.
        const float zoom=departureZoom(flight),pan=smooth(.40f,4.3f,flight);
        const Vec screen{layout.w*.5f,layout.h*.5f};
        // Move the camera into the passage of the ribbons, not just zoom
        // around the original fan pivot. This creates the close-up of opaque
        // bands before the last thin foreground tails uncover the editor.
        const float track=smooth(1.0f,4.0f,flight);
        const Vec aim=layout.portrait?Vec{layout.w*(.38f+.22f*track),layout.h*.53f}
                                      :Vec{layout.w*.53f,layout.h*(.37f+.24f*track)};
        const Vec focus=mix(layout.center,aim,pan);
        const Vec cameraCenter=mix(layout.center,screen,pan);
        if(zoom>1.f)for(auto& v:vertices){const auto p=cameraCenter+(Vec{v.x,v.y}-focus)*zoom;v.x=p.x;v.y=p.y;v.dx*=zoom;v.dy*=zoom;}
        return vertices;
    }
private:
    uint64_t m_seed=1;
    float m_phaseOffset=0,m_idleRate=1,m_gateBias=0,m_laneWarp=.035f,m_wavePhase=0,m_speedBias=1,m_approach=1,m_sweepBias=0;
    std::array<int,ribbonCount> m_launchSlots=[] {std::array<int,ribbonCount> slots{};std::iota(slots.begin(),slots.end(),0);return slots;}();
    std::vector<Pulse> pulses;
    Vec local(Vec p) const {
        const auto d=(p-layout.center)*(1/layout.k);
        return {850+d.x*std::cos(layout.rotation)+d.y*std::sin(layout.rotation),270+d.y*std::cos(layout.rotation)-d.x*std::sin(layout.rotation)};
    }
    Vec project(Point3 p) const {
        const float sc=layout.k*(1+1.86f*cam),a=layout.rotation-.62f*cam,c=std::cos(a)*sc,s=std::sin(a)*sc;
        const float shift=(layout.portrait?100:335)*layout.k*cam;
        return {layout.center.x-shift*std::cos(layout.rotation)+c*(p.x-850)-s*(p.y-270),
                layout.center.y-shift*std::sin(layout.rotation)+s*(p.x-850)+c*(p.y-270)};
    }
    Point3 point(float u,float b,int layer) const {
        float x,y,z,ang,w;const float a=phase;
        if(layer==1){
            ang=5.4f*u-.55f+.35f*std::sin(a-3*u)+twist*.5f;w=182;
            x=555+530*u+150*std::sin(pi*u)+35*std::sin(a+4*u)+w*b*std::cos(ang);
            y=965-1380*u+34*std::cos(a+u*6)-.33f*w*b*std::sin(ang);z=-570+w*b*std::sin(ang);
        }else if(layer==2){
            ang=4.5f*u+.35f+.18f*std::cos(a-3*u)+twist*.6f;
            x=375+690*u+120*std::sin(pi*u)+58*std::cos(a-4*u)+62*b*std::cos(ang);
            y=760-1010*u+42*std::sin(6*u-a)-20*b*std::sin(ang);z=-318+62*b*std::sin(ang);
        }else{
            ang=5.1f*u-.61f+.24f*std::sin(a-u*5)+.12f*std::cos(a*2+u*8)+cam*1.2f+twist;
            const float bend=std::cos(ang)*b,depth=std::sin(ang)*b,theta=.13f-.61f*u+.18f*std::sin(pi*2*u+.8f),arch=35*b*b;
            w=267+22*std::cos(pi*2*u+.3f);
            x=554+58*smooth(.37f,.06f,u)+u*330+149*std::sin(pi*u)+24*std::sin(u*2*pi-.6f)+24*std::sin(a+4*u)+w*bend*std::cos(theta)+arch*std::sin(ang);
            y=730-900*u+40*std::sin(pi*u*2+.4f)+18*std::cos(a-5*u)+w*bend*std::sin(theta)-30*depth;
            z=55*std::cos(u*pi*2+.7f)+18*std::sin(a-4*u)+w*depth-arch*std::cos(ang);
        }
        const float f=1750/(1750-z);
        x=850+(x-850)*f+ux*z*.12f;y=270+(y-270)*f+uy*z*.088f;
        if(!layer){
            const auto d=Vec{x,y}-localCursor;const float q=hover*std::exp(-sq(d.x/174)-sq(d.y/149));
            x+=q*(d.x*(.16f+.27f*pressure)+drag.x*.29f);y+=q*(d.y*(.08f+.18f*pressure)+drag.y*.24f);
            for(const auto& e:pulses){const float off=std::abs(u-e.u)-e.age*.48f;x+=std::sin(off*41)*std::exp(-sq(off/.145f)-e.age*2.9f)*32*smooth(0,.095f,e.age);}
        }
        return {x,y,z};
    }
    std::pair<Rgb,Rgb> colorAt(float u,float s,Point3 p) const {
        const float h=u+.075f*s+.06f*std::cos(phase+u*4);
        const float b=smooth(.1f,.49f,h),c=smooth(.41f,.72f,h),d=smooth(.68f,.96f,h);
        const float R=3+7*b+68*c+123*d,G=229-116*b-63*c+47*d,B=253+2*b-9*c+9*d;
        const float dep=smooth(-260,225,p.z),sweep=std::cos(phase-7*u+1.8f*s);
        const float spec=peak((u-.54f+.26f*std::sin(phase+.7f)-.24f*(s-.5f))/.045f);
        const float bands=peak((u-.24f+.14f*std::cos(phase)-.07f*s)/.028f)+peak((u-.83f+.06f*std::sin(phase)-.07f*s)/.032f);
        const float env=.5f+.5f*std::cos(9*u+4*s+1.1f*std::sin(phase-4*u)),a=.5f+.5f*std::cos(13*u+5*s+1.2f*std::sin(phase-u*6));
        const float run=std::exp(-sq((std::cos(phase-4*u+1.5f*s)-.93f)/.064f))*smooth(-.5f,.2f,std::sin(phase-4*u+1.5f*s));
        const float L=(.235f+.48f*dep+.215f*env+.14f*a+.19f*spec)*(.78f+.24f*sweep);
        float flash=hover*std::exp(-sq((p.x-localCursor.x)/123)-sq((p.y-localCursor.y)/115))*(.78f+pressure*.3f);
        for(const auto& e:pulses)flash+=.79f*std::exp(-sq((std::abs(u-e.u)-e.age*.48f)/.045f)-e.age*1.85f);
        flash=1.13f*std::tanh(flash/1.13f);
        const float luster=(.31f+.78f*a)*(.31f+.8f*dep)+.53f*spec+.46f*bands+.21f*env;
        const float shine=L*(.53f*spec+.46f*bands+.11f*env)+.14f*run;
        const float body=L*.64f+.6f*shine+flash*.14f,lit=shine*118+flash*47,edge=body+.64f*luster+.37f*run;
        const float glow=lit+(.21f+.65f*unit(luster-.4f))*luster*221+run*166+flash*177;
        return {{unit((R*body+lit+6)/255),unit((G*body+lit+9)/255),unit((B*body+lit+22)/255)},
                {unit((R*edge+glow+13)/255),unit((G*edge+glow+16)/255),unit((B*edge+glow+32)/255)}};
    }
    void buildFan() {
        fan.clear();fan.reserve(frontCount+backCount+wireCount);
        for(int layer:{1,2,0}){
            const int total=layer==1?backCount:layer==2?wireCount:frontCount,n=layer==1?32:layer==2?48:56;
            for(int i=0;i<total;++i){
                Blade blade{layer,i,{}};blade.edge.reserve(n+1);
                for(int k=0;k<=n;++k){
                    const float u=float(k)/n;
                    const auto pa=point(u,2*(i+(layer==2?.5f:0.f))/total-1,layer),pb=layer==2?pa:point(u,2.f*(i+1)/total-1,layer);
                    const auto a=project(pa),b=project(pb);Vec radius=(b-a)*(.5f*thickness*(layer==1?1.18f:1.f));
                    Rgb face,rim;
                    if(layer==2){const auto tangent=project(point(float(std::min(n,k+1))/n,2*(i+.5f)/total-1,layer))-project(point(float(std::max(0,k-1))/n,2*(i+.5f)/total-1,layer));
                        radius=Vec{-tangent.y,tangent.x}*(.43f*layout.k*thickness/std::max(.01f,tangent.length()));
                        face={.32f,.64f,.95f};rim={.49f,.79f,1};}
                    else if(layer==1){face={.055f+.12f*u,.19f-.13f*u,.36f+.03f*u};rim={.13f+.25f*u,.38f-.21f*u,.78f};}
                    else{auto col=colorAt(u,(i+.5f)/total,pb);face=col.first;rim=col.second;}
                    blade.edge.push_back({(a+b)*.5f,radius,face,rim});
                }
                fan.push_back(std::move(blade));
            }
        }
    }
    void pair(Vec p,Vec r,Rgb face,Rgb rim,float alpha,float meta,bool first) {
        Vertex a{p.x,p.y,r.x,r.y,face.r,face.g,face.b,-alpha,rim.r,rim.g,rim.b,meta};
        Vertex b=a;b.alpha=alpha;
        if(first&&!vertices.empty()){vertices.push_back(vertices.back());vertices.push_back(a);}
        vertices.push_back(a);vertices.push_back(b);
    }
    void emitBlade(const Blade& b,float alpha) {
        const float a=alpha*(b.layer==1?.88f:b.layer==2?.48f:1.f);
        if(b.edge.size()<2)return;
        const int n=int(b.edge.size()-1)*2;
        for(int i=0;i<=n;++i){const auto e=sampleEdge(b.edge,float(i)*.5f);pair(e.center,e.radius,e.face,e.rim,a,0,i==0);}
    }
    void buildFlightPath(Part& p,const Edge& edge) {
        auto& path=p.path;
        const int n=int(edge.size())-1;
        if(n<1)return;
        const float L=std::max(layout.w,layout.h);
        // Choose the end of the captured sheet that already faces the exit.
        // Every point of the strip will follow its predecessors from tail
        // to head, even while the head is curving towards its exit lane.
        const Vec axis=layout.portrait?Vec{0,-1}:Vec{-1,0};
        const bool leadZero=dot(edge.front().center-edge.back().center,axis)>=0;
        path.material.resize(edge.size());
        for(int i=0;i<=n;++i){
            const int k=leadZero?n-i:i;
            path.add(edge[k].center+edge[k].radius*p.offset);
            path.material[k]=path.arc.back();
        }
        if(path.points.size()<2)return;
        const Vec head=path.points.back(),before=path.points[path.points.size()-2];
        const Vec tangent=normalized(head-before);
        const float lane=float(p.rank)/(ribbonCount-1);
        // Guide each head through the visible fan before exiting. This keeps
        // the movement in view even when the captured tip starts outside
        // the screen. Parallel passage lanes are broad in the rear and
        // narrow in the foreground; the lane offsets preserve depth.
        const float track=(.21f+.58f*lane)+m_gateBias+m_laneWarp*std::sin(lane*8.4f+m_wavePhase);
        const float passage=.64f+.022f*std::sin(lane*4.6f+m_wavePhase);
        const Vec gate=layout.portrait?Vec{layout.w*track,layout.h*passage}:Vec{layout.w*passage,layout.h*track};
        const Vec axisOut=layout.portrait?Vec{0,-1}:Vec{-1,0};
        const Vec across=layout.portrait?Vec{1,0}:Vec{0,1};
        const float approach=std::min(.18f*L,std::max(.05f*L,(gate-head).length()*.34f))*m_approach;
        const Vec guide=tangent.length()>.1f?tangent:axisOut;
        const Vec laneDirection=normalized(axisOut+across*(p.across*.24f+m_sweepBias));
        // Tangent-continuous cubic path from the original head, around an
        // open sweep, into a long flowing exit lane. The curve is fixed at
        // launch; arc-length motion makes the tail trace exactly this route.
        const auto cubic=[&](Vec a,Vec b,Vec c,Vec d,int steps){
            for(int i=1;i<=steps;++i){
                const float u=float(i)/steps,v=1-u;
                path.add(a*(v*v*v)+b*(3*v*v*u)+c*(3*v*u*u)+d*(u*u*u));
            }
        };
        cubic(head,head+guide*approach,gate-laneDirection*(.22f*L),gate,128);
        const float sweep=((lane-.5f)*.20f+.045f*std::sin(5.5f*lane+m_wavePhase)+m_sweepBias)*L;
        const Vec out=gate+axisOut*(1.7f*L)+across*sweep;
        const Vec outDirection=normalized(axisOut+across*(.14f*std::sin(lane*4.3f+m_wavePhase)));
        cubic(gate,gate+laneDirection*(.50f*L),out-outDirection*(.58f*L),out,224);
        const Vec end=out+axisOut*(2.3f*L)+across*(p.across*.32f*L);
        cubic(out,out+outDirection*(.55f*L),end-axisOut*(.70f*L),end,224);
    }
    void emitPart(Part& p) {
        const auto& b=fan[p.blade];const auto& E=p.captured.empty()?b.edge:p.captured;
        const int knots=int(E.size())-1;if(knots<1)return;
        const float age=std::max(0.f,flight-p.start),lane=float(p.rank)/(ribbonCount-1);
        const float shine=smooth(0,.65f,age),release=smooth(0,.27f,age),L=std::max(layout.w,layout.h),D=std::min(layout.w,layout.h);
        if(age>0&&p.path.points.empty())buildFlightPath(p,E);
        const bool moving=age>0&&!p.path.material.empty();
        const float dist=departureTravel(age,L,lane)*(m_speedBias+.022f*std::sin(lane*12.f+m_wavePhase));
        // Double the tessellation of the live fan; triple it for the moving
        // strips, so even the 3.5x close-up has rounded edges and bends.
        const int subdivisions=moving?3:2,n=knots*subdivisions;
        std::array<Vec,257> flow{},tangents{};
        bool allPast=age>1.4f;
        const float pad=D*.13f;
        for(int k=0;k<=n;++k){
            const float index=float(k)/subdivisions;
            if(moving){
                const int i=std::min(knots-1,int(index));
                const float s=mix(p.path.material[i],p.path.material[i+1],index-i)+dist;
                auto location=p.path.sample(s);
                flow[k]=location.position;
                tangents[k]=location.tangent*(p.path.material.back()>p.path.material.front()?1.f:-1.f);
            }else{
                const auto e=sampleEdge(E,index);flow[k]=e.center+e.radius*p.offset;
            }
            allPast=allPast&&(layout.portrait?flow[k].y<-pad:flow[k].x<-pad);
        }
        if(allPast){p.exited=true;return;}
        constexpr std::array<unsigned,4> front={0x1154b8,0x21d5f9,0x9dfaff,0x4c8bff},back={0x211067,0x5551c6,0x8e52e4,0x238ad0};
        for(int k=0;k<=n;++k){
            const float u=float(k)/n;const auto d=moving?tangents[k]:flow[std::min(n,k+1)]-flow[std::max(0,k-1)];
            const auto e=sampleEdge(E,float(k)/subdivisions);
            const float orient=(d.x*e.radius.y-d.y*e.radius.x<0&&age>0)?-1.f:1.f;
            const float width=departureHalfWidth(e.radius.length()*p.half,D,b.layer,lane,age,u)*departureTipScale(b.layer,u,age);
            const auto radius=departureRadius(e.radius*p.half,d,age,orient,width);
            const float f=u*3;const int z=std::min(2,int(f));const auto& palette=b.layer==1?back:front;
            const Rgb hue=mix(rgb(palette[z]),rgb(palette[z+1]),f-z);
            const Rgb face=mix(e.face,hue,shine),rim=mix(e.rim,Rgb{unit(face.r*1.22f+.15f),unit(face.g*1.22f+.16f),1},shine);
            const float naturalAlpha=p.wire?.48f:b.layer==1?mix(.88f,1.f,shine):mix(1.f,.94f,shine);
            const float alpha=naturalAlpha*departureOpacity(flight);
            const float meta=p.wire?0:orient*(float(p.slice+1)+8*std::round(release*128));
            pair(flow[k],radius,face,rim,alpha,meta,k==0);
        }
    }
};
}

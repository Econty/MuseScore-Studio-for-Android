// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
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
// At departure each slice retains its exact original width. Rotate its
// cross-section into the flowing ribbon's normal and smoothly grow to 300%
// of that captured width, then hold it there for the remainder of flight.
inline float departureWidthScale(float age) {return mix(1.f,3.f,smooth(0.f,1.05f,age));}
inline Vec departureRadius(Vec source,Vec tangent,float age,float orient)
{
    if(age<=0.f)return source;
    const float width=source.length();
    if(width<=.00001f)return {};
    Vec direction=source*(orient/width);
    const Vec normal{-tangent.y,tangent.x};
    if(normal.length()>.00001f)direction=mix(direction,normal*(1/normal.length()),smooth(0,.34f,age));
    return direction*(width*departureWidthScale(age)/std::max(.00001f,direction.length()));
}

struct Rgb {float r=0,g=0,b=0;};
inline Rgb mix(Rgb a,Rgb b,float t){return {mix(a.r,b.r,t),mix(a.g,b.g,t),mix(a.b,b.b,t)};}
inline Rgb rgb(unsigned h){return {float(h>>16&255)/255,float(h>>8&255)/255,float(h&255)/255};}
struct Box {
    float x=0,y=0,w=0,h=0;
    bool contains(Vec p) const {return p.x>=x&&p.x<=x+w&&p.y>=y&&p.y<=y+h;}
};
struct Layout {
    float w=1200,h=570,scale=1,rotation=0,k=1,brandScale=1,metaScale=1,creditScale=1,linksScale=1;
    bool portrait=false;
    Vec center{862,279}, brand{72,180}, credit,meta,links;
    Box logo,web,github;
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
    const float cy=l.brand.y+l.brandScale*81+l.creditScale*21;
    const float by=l.portrait?cy+l.creditScale*22:l.h-101*l.linksScale;
    l.credit={l.portrait?l.w/2:l.brand.x+72*l.brandScale,cy};
    l.links={l.portrait?(l.w-359*l.linksScale)*.5f:l.brand.x+4,by};
    l.meta={l.portrait?(l.w-272*l.metaScale)/2:l.brand.x+4,l.portrait?by+55*l.linksScale:by-34*l.metaScale};
    l.logo={l.brand.x-14*l.brandScale,l.brand.y-7*l.brandScale,498*l.brandScale,99*l.brandScale};
    l.web={l.links.x,l.links.y,202*l.linksScale,48*l.linksScale};
    l.github={l.links.x+215*l.linksScale,l.links.y,144*l.linksScale,48*l.linksScale};
    return l;
}
struct Sample {Vec center,radius;Rgb face,rim;};
using Edge=std::vector<Sample>;
struct Blade {int layer=0,index=0; Edge edge;};
struct Part {
    int blade=0,slice=0,rank=0;float start=0,offset=0,half=1,along=1,across=0;bool wire=false,exited=false;
    Edge captured; // exact live edges captured at this slice's departure, never respawned
};
struct Vertex {float x,y,dx,dy,r,g,b,alpha,er,eg,eb,meta;};
struct Pulse {float u,age;};
struct Point3 {float x,y,z;};
class Scene {
public:
    Layout layout;
    std::vector<Blade> fan;
    std::vector<Part> parts;
    std::vector<Vertex> vertices;
    std::vector<int> departures;
    float t=0,flight=0,phase=0,cam=1,hover=0,pressure=0,twist=0,ux=0,uy=0;
    Vec cursor,target,origin,drag,dragTarget,localCursor;
    bool flying=false,down=false,active=false,frozen=false,reduced=false;
    bool finished() const {return flying&&(reduced?flight>=.22f:flight>=maxFlight||(!parts.empty()&&std::all_of(parts.begin(),parts.end(),[](const Part& p){return p.exited;})));}
    float backgroundAlpha() const {return flying?1.f-smooth(reduced?0.f:3.68f,reduced?.22f:5.56f,flight):1.f;}
    float brandAlpha() const {return flying?1.f-smooth(0,reduced?.2f:.84f,flight):1.f;}
    void resize(float w,float h) {
        auto next=layoutFor(w,h);
        if(layout.w!=next.w||layout.h!=next.h||layout.scale!=next.scale) {
            if(flying) { flight=maxFlight; }
            cursor=target=next.center;drag=dragTarget={};active=down=false;
        }
        layout=next;
    }
    void reset(bool reduce=false) {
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
                Part p{index,h,rank,rank*launchStep,(2.f*h+1)/count-1,1.f/count,std::cos(angle),std::sin(angle),wire,false,{}};
                if(rank==0){p.captured=blade.edge;if(!wire)departures.push_back(rank);}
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
        phase=(t-2)*pi/3;cam=sq(1-smooth(-.3f,2.05f,t));localCursor=local(cursor);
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
                if(!p.wire)departures.push_back(p.rank);
            }
        }
    }
    const std::vector<Vertex>& mesh() {
        vertices.clear();if(vertices.capacity()<32000)vertices.reserve(32000);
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
        return vertices;
    }
private:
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
                    const auto a=project(pa),b=project(pb);Vec radius=(b-a)*(.5f*thickness);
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
        const float a=alpha*(b.layer==1?.62f:b.layer==2?.48f:1.f);
        for(size_t i=0;i<b.edge.size();++i){const auto& e=b.edge[i];pair(e.center,e.radius,e.face,e.rim,a,0,i==0);}
    }
    void emitPart(Part& p) {
        const auto& b=fan[p.blade];const auto& E=p.captured.empty()?b.edge:p.captured;
        const int n=int(E.size())-1;if(n<1)return;
        const float age=std::max(0.f,flight-p.start),lane=float(p.rank)/(ribbonCount-1);
        const float shine=smooth(0,.68f,age),release=smooth(0,.34f,age),L=std::max(layout.w,layout.h),D=std::min(layout.w,layout.h);
        const float dist=L*(.365f*age+.025f*age*age+.23f*sq(std::max(0.f,age-2.18f))+.38f*sq(std::max(0.f,age-2.78f)));
        const float wave=smooth(.105f,1.21f,age),phase2=age*2.6f+lane*4.4f+(b.layer?2.4f:0);
        const float arch=smooth(.1f,.94f,age)*smooth(2.6f,1.1f,age),flex=smooth(.105f,1.55f,age);
        std::array<Vec,65> flow{};bool onscreen=age<2.1f;int prev=0;
        const auto pivot=E[n/2].center;
        float pad=D*.052f;
        for(const auto& sample:E)pad=std::max(pad,sample.radius.length()*p.half*3.f+2.f);
        for(int k=0;k<=n;++k){
            const float u=float(k)/n;const auto base=E[k].center+E[k].radius*p.offset;const float arg=phase2+u*(b.layer?8.1f:6.4f);
            const float travel=-dist*p.along+L*(.151f*wave*std::sin(arg)+.38f*arch*(.5f+.5f*std::cos(6*u+1.8f*age-4.3f+(b.layer?2.5f:0))));
            const float bend=dist*p.across+D*.09f*wave*std::cos(arg*.86f);
            auto x=base+Vec{layout.portrait?bend:travel,layout.portrait?travel:bend}+Vec{(base.x-pivot.x)*flex*(layout.portrait?.3f:.62f),(base.y-pivot.y)*flex*(layout.portrait?.62f:.3f)};
            flow[k]=x;if(!onscreen){int mask=(x.x<-pad?1:x.x>layout.w+pad?2:0)|(x.y<-pad?4:x.y>layout.h+pad?8:0);if(!mask||(k&&!(mask&prev)))onscreen=true;prev=mask;}
        }
        if(!onscreen){p.exited=true;return;}
        constexpr std::array<unsigned,4> front={0x1154b8,0x21d5f9,0x9dfaff,0x4c8bff},back={0x391caf,0xbe80ff,0x7a5aff,0x48ceff};
        for(int k=0;k<=n;++k){
            const float u=float(k)/n;const auto d=flow[std::min(n,k+1)]-flow[std::max(0,k-1)];const auto& e=E[k];
            const float orient=(d.x*e.radius.y-d.y*e.radius.x<0&&age>0)?-1.f:1.f;
            const auto radius=departureRadius(e.radius*p.half,d,age,orient);
            const float f=u*3;const int z=std::min(2,int(f));const auto& palette=b.layer?back:front;
            const Rgb hue=mix(rgb(palette[z]),rgb(palette[z+1]),f-z);
            const Rgb face=mix(e.face,hue,shine),rim=mix(e.rim,Rgb{unit(face.r*1.22f+.23f),unit(face.g*1.22f+.22f),1},shine);
            const float alpha=p.wire?.48f:mix(b.layer?.62f:1.f,.91f,shine);
            const float meta=p.wire?0:orient*(float(p.slice+1)+8*std::round(release*128));
            pair(flow[k],radius,face,rim,alpha,meta,k==0);
        }
    }
};
}

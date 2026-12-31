// SPDX-License-Identifier: GPL-3.0-only
#include "../app/cutout_fixture_shapes.h"
#include <cassert>
#include <iostream>
using namespace muse;using namespace muse::android;
int main(){
    const RectF bounds(100,0,100,100);
    const auto circle=fixtureCutoutContour("circle","top",bounds);
    const auto nearCorner=RectF(100,0,12,12);
    assert(cutoutOverlap(nearCorner,bounds));
    assert(std::none_of(circle.begin(),circle.end(),[&](auto r){return cutoutOverlap(nearCorner,r);}));
    const auto slot=flowCutoutRow(RectF(0,0,300,12),{{nearCorner,12}},circle);
    assert(slot.slots[0]==nearCorner);
    // The clear gap between two distinct holes remains usable.
    const auto dual=fixtureCutoutContour("dual","top",bounds);
    const RectF gap(145,40,10,15);
    assert(fitCutoutRow(gap,dual,10)==gap);
    const RectF compactRow(0,0,300,30);
    std::vector<CutoutRowControl> crowded;
    for(int i=0;i<7;++i)crowded.push_back({RectF(40.*i,0,40,30),18.});
    const std::vector<RectF> centerBlock{{100,0,100,30}};
    auto primary=flowCutoutRow(compactRow,crowded,centerBlock,2.);
    assert(!primary.overflow.empty());
    auto packed=packCutoutRow(compactRow,crowded,centerBlock,1.);
    assert(packed.size()==7);
    for(size_t i=0;i<packed.size();++i){
        assert(packed[i].isValid()&&packed[i].width()>=18.&&!cutoutOverlap(packed[i],centerBlock[0]));
        if(i)assert(packed[i].left()>=packed[i-1].right());
    }
    assert(packCutoutRow(RectF(0,0,300,30),crowded,{{10,0,280,30}},1.).empty());
    size_t cases=0;
    for(auto shape:{"circle","island","notch","teardrop","dual"})for(auto edge:{"left","right","top","bottom"})
    for(int step=0;step<31;++step){
        const double d=35.+step*2.,p=double(step)/30.;
        const bool side=std::string_view(edge)=="left"||std::string_view(edge)=="right";
        const bool near=std::string_view(edge)=="left"||std::string_view(edge)=="top";
        const RectF camera=side?RectF(near?0.:400.-d,p*430.,d,170.):RectF(p*230.,near?0.:600.-d,170.,d);
        const auto contour=fixtureCutoutContour(shape,edge,camera);
        assert(!contour.empty());
        for(int y=0;y<600;y+=24){
            const RectF row(0,y,400,20);
            std::vector<CutoutRowControl> items;
            for(int i=0;i<5;++i)items.push_back({RectF(10.+76.*i,y,62.,20.),22.});
            const auto plan=flowCutoutRow(row,items,contour,2.);
            for(size_t i=0;i<plan.slots.size();++i){
                auto collides=[&](const RectF& r){return std::any_of(contour.begin(),contour.end(),[&](auto c){return cutoutOverlap(r,c);});};
                if(!collides(items[i].preferred))assert(plan.slots[i]==items[i].preferred);
                if(!plan.slots[i].isValid())continue;
                assert(!collides(plan.slots[i]));
                for(size_t j=0;j<i;++j)assert(!plan.slots[j].isValid()||!cutoutOverlap(plan.slots[i],plan.slots[j]));
            }
            ++cases;
        }
    }
    std::cout<<"cutout contour: "<<cases<<" real shape row layouts PASS\n";
}

#include "../app/cutout_flow.h"
#include <cassert>
using namespace muse;using namespace muse::android;
int main(){
    const RectF list(0,0,240,300);
    const auto unchanged=cutoutScrollPadding(list,{},30.);
    assert(unchanged.total()==0.);
    const auto away=cutoutScrollPadding(list,{{250.,0.,50.,100.}},30.);
    assert(away.total()==0.);
    const auto upper=cutoutScrollPadding(list,{{0.,0.,70.,90.}},30.);
    assert(upper.leading==90.&&upper.trailing==120.);
    // First row can reach a safe y even on a side cutout at viewport top.
    assert(!cutoutOverlap(RectF(0.,upper.leading,70.,30.),RectF(0.,0.,70.,90.)));
    const auto lower=cutoutScrollPadding(list,{{170.,250.,70.,50.}},30.);
    assert(lower.leading==0.&&lower.trailing==80.);
    // Last row has enough trailing runway to be scrolled above the cutout.
    const double content=300.+lower.total();
    assert(content-list.height()>=50.);
    assert(!cutoutOverlap(RectF(170.,270.-(content-list.height()),70.,30.),RectF(170.,250.,70.,50.)));
    const RectF notch(0,200,80,100);
    const RectF row(0,210,280,30);
    assert(fitCutoutRow(row,{notch},60)==RectF(80,210,200,30));
    const RectF unaffected(0,320,280,30);
    assert(fitCutoutRow(unaffected,{notch},60)==unaffected);
    const RectF centered(120,0,60,100);
    const auto intervals=cutoutRowIntervals(RectF(0,20,300,28),{centered});
    assert(intervals.size()==2&&intervals[0]==RectF(0,20,120,28)&&intervals[1]==RectF(180,20,120,28));
    const RectF a(0,210,70,28),b(90,210,70,28),c(180,210,70,28);
    const auto flow=flowCutoutRow(RectF(0,210,350,28),{{a,36},{b,36},{c,36}},{notch},4);
    assert(flow.slots[1]==b&&flow.slots[2]==c&&flow.slots[0].isValid());
    assert(!cutoutOverlap(flow.slots[0],notch)&&!cutoutOverlap(flow.slots[0],b)&&!cutoutOverlap(flow.slots[0],c));
    const auto crowded=flowCutoutRow(RectF(0,210,250,28),{{a,36},{b,36},{c,36}},{notch},4);
    assert(crowded.overflow.size()==1&&crowded.overflow[0]==0);
    const RectF right(200,210,50,28);
    assert(fitCutoutRow(RectF(0,210,250,28),{right},36)==RectF(0,210,200,28));
    const auto multi=cutoutRowIntervals(RectF(0,210,350,28),{notch,right});
    assert(multi.size()==2&&multi[0]==RectF(80,210,120,28)&&multi[1]==RectF(250,210,100,28));

    const auto fullAway=flowCutoutRow(RectF(0,0,500,30),{{RectF(20,0,70,30),20}},{RectF(50,0,200,30)},2.);
    assert(fullAway.slots[0]==RectF(250,0,70,30));
    // Moving cutouts on all four sides; all preserved siblings stay at
    // their exact base geometry and fitted controls never overlap.
    for(int edge=0;edge<4;++edge) for(int step=0;step<101;++step){
        const double t=step/100.,depth=20.+90.*t,length=55.+100.*(1.-t);
        const RectF cut=edge==0?RectF(0.,600.*t,depth,length):
                        edge==1?RectF(400.-depth,600.*t,depth,length):
                        edge==2?RectF(400.*t,0.,length,depth):
                        RectF(400.*t,600.-depth,length,depth);
        for(int y=0;y<600;y+=30){
            const RectF lane(0.,double(y),400.,24.);
            std::vector<CutoutRowControl> items;
            for(int i=0;i<5;++i)items.push_back({RectF(10.+76.*i,double(y),62.,24.),22.});
            const auto plan=flowCutoutRow(lane,items,{cut},2.);
            for(size_t i=0;i<plan.slots.size();++i){
                const auto r=plan.slots[i];
                if(!cutoutOverlap(items[i].preferred,cut))assert(r==items[i].preferred);
                if(!r.isValid())continue;
                const auto overlap=r.intersected(cut);assert(!overlap.isValid()||overlap.width()<1.e-8||overlap.height()<1.e-8);
                for(size_t j=0;j<i;++j)if(plan.slots[j].isValid()){const auto q=r.intersected(plan.slots[j]);assert(!q.isValid()||q.width()<1.e-8||q.height()<1.e-8);}
            }
        }
    }
}

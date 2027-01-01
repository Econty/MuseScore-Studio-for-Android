// SPDX-License-Identifier: GPL-3.0-only
#include "../app/ui_inline_layout.h"
#include <array>
#include <cassert>
#include <iostream>
using namespace muse::android;
int main(){
 int cases=0;
 for(double width:{18.,24.,36.,48.,64.,120.,300.})
 for(double height:{24.,30.,34.,44.})
 for(double advance:{24.,34.,60.,140.})
 for(auto anchor:{UiInlineAnchor::Baseline,UiInlineAnchor::InkBottom,UiInlineAnchor::OpticalCenter})
 for(double align:{0.,.5,1.}){
   const std::array<UiInlineMetric,2> metrics{{{13.,-1.,-17.,12.,3.,anchor,0.},{advance,-.5,-9.,advance+1.,2.,UiInlineAnchor::Baseline,0.}}};
   auto fit=fitUiInlineGeometry(metrics,width,height,2.,align);
   assert(fit.runs.size()==2&&fit.horizontalScale>0.&&fit.horizontalScale<=1.);
   assert((fit.naturalWidth<=width)==(fit.horizontalScale==1.));
   const auto& a=fit.runs[0];const auto& b=fit.runs[1];const double s=fit.horizontalScale;
   assert(a.x+metrics[0].left*s>=-1e-7 && b.x+metrics[1].right*s<=width+1e-7);
   assert(a.x+metrics[0].right*s<=b.x+metrics[1].left*s+1e-7);
   assert(a.baseline+metrics[0].top>=-1e-7&&a.baseline+metrics[0].bottom<=height+1e-7);
   assert(b.baseline+metrics[1].top>=-1e-7&&b.baseline+metrics[1].bottom<=height+1e-7);
   if(anchor==UiInlineAnchor::InkBottom) assert(std::abs(a.baseline+metrics[0].bottom-b.baseline)<1e-7);
   if(anchor==UiInlineAnchor::Baseline) assert(std::abs(a.baseline-b.baseline)<1e-7);
   if(anchor==UiInlineAnchor::OpticalCenter)assert(std::abs(a.baseline+(metrics[0].top+metrics[0].bottom)/2.-b.baseline-(metrics[1].top+metrics[1].bottom)/2.)<1e-7);
   ++cases;
 }
 std::cout<<"UI_INLINE_LAYOUT PASS "<<cases<<" mixed-font widths/baselines/anchors\n";
}

// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
namespace muse::android {
struct NavigatorGrid {
    double width=0.,height=0.;
    size_t lanes=1;
    bool horizontal=false;
    double stride() const {return horizontal?width:height;}
    size_t groups(size_t pages) const {return (pages+lanes-1)/lanes;}
    double offset(size_t page) const {return (page/lanes)*stride();}
    double cross(size_t page) const {return (page%lanes)*(horizontal?height:width);}
};
inline NavigatorGrid navigatorGrid(double w,double h,double aspect,bool horizontal)
{
    NavigatorGrid g;g.horizontal=horizontal;
    if(horizontal) {
        g.lanes=std::max<size_t>(1,size_t(std::max(0.,std::floor(h/140.))));
        g.height=h/g.lanes;
        g.width=std::clamp(std::max(1.,g.height-30.)*aspect+12.,70.,230.);
    } else {
        g.lanes=std::max<size_t>(1,size_t(std::max(0.,std::floor(w/112.))));
        g.width=w/g.lanes;
        g.height=std::clamp(std::max(1.,g.width-12.)/std::max(.1,aspect)+30.,100.,180.);
    }
    return g;
}
// The visible tile hugs its aspect-fitted page. Top and both sides therefore
// share one inset even if a cell is wider than the page. Caption stays below.
struct NavigatorTileGeometry {
    double tileX=0.,tileY=0.,tileW=0.,tileH=0.;
    double sheetX=0.,sheetY=0.,sheetW=0.,sheetH=0.;
    double captionY=0.,captionH=0.,scale=0.,inset=0.;
};
inline NavigatorTileGeometry navigatorTile(double width,double height,double pageW,double pageH)
{
    NavigatorTileGeometry g;
    if(width<=2.||height<=2.||pageW<=0.||pageH<=0.)return g;
    constexpr double gap=1.;
    const double caption=std::min(20.,std::max(0.,height*.3));
    const double pad=std::min(6.,std::max(0.,std::min(width-2.*gap,height-caption-2.*gap)*.25));
    const double w=std::max(0.,width-2.*(pad+gap));
    const double h=std::max(0.,height-caption-2.*(pad+gap));
    g.scale=std::min(w/pageW,h/pageH);
    if(g.scale<=0.)return g;
    g.inset=pad;
    g.sheetW=pageW*g.scale;g.sheetH=pageH*g.scale;
    g.tileW=g.sheetW+2.*pad;g.tileH=g.sheetH+2.*pad+caption;
    g.tileX=(width-g.tileW)*.5;g.tileY=(height-g.tileH)*.5;
    g.sheetX=g.tileX+pad;g.sheetY=g.tileY+pad;
    g.captionY=g.sheetY+g.sheetH;g.captionH=caption+pad;
    return g;
}

}

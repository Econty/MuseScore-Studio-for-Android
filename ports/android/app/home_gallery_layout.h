// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cmath>
#include "gallery_spacing.h"
namespace muse::android {
struct HomeGalleryHeader {
    double titleWidth,searchX,searchWidth,tabsX,tabsY,tabWidth,toolsX,toolsY,toolsWidth,contentY;
};
// Pack title, categories, search and view tools onto one row where possible.
inline HomeGalleryHeader homeGalleryHeader(double width,double titleTextWidth,double searchWidth,int tabs,double desiredTabWidth,double toolsWidth)
{
    width=std::max(1.,width);
    searchWidth=std::clamp(searchWidth,0.,width*.55);
    toolsWidth=std::clamp(toolsWidth,0.,width);
    const double searchGap=searchWidth>0.?8.:0.,toolGap=toolsWidth>0.?8.:0.,tabGap=12.;
    const double title=std::min(std::max(0.,titleTextWidth+8.),std::max(0.,width-searchWidth-searchGap));
    const double fullTabs=tabs*desiredTabWidth;
    if(title+tabGap+fullTabs+toolGap+toolsWidth+searchGap+searchWidth<=width)
        return {title,width-searchWidth,searchWidth,title+tabGap,3.,desiredTabWidth,width-searchWidth-searchGap-toolsWidth,3.,toolsWidth,43.};
    const bool toolsWithTabs=toolsWidth==0.||tabs*std::min(96.,desiredTabWidth)+toolsWidth+toolGap<=width;
    const double tabWidth=std::min(desiredTabWidth,std::max(1.,(width-(toolsWithTabs?toolsWidth+toolGap:0.))/tabs));
    return {title,width-searchWidth,searchWidth,0.,40.,tabWidth,width-toolsWidth,toolsWithTabs?40.:78.,toolsWidth,toolsWidth>0.&&!toolsWithTabs?116.:78.};
}
// A score card has one uniform inset around the paper and the title/date.
// If a camera cutout compresses the cell, shrink the full card together;
// never stretch the page or let its top edge touch the selection background.
inline constexpr double scoreGalleryPaperAspect=297./210.;
struct ScoreGalleryCard {
    double width,height,padding,pageWidth,pageHeight,titleY,dateY;
};
inline ScoreGalleryCard scoreGalleryCard(double slotWidth,double slotHeight)
{
    constexpr double pad=scoreGalleryPaperPadding;
    constexpr double textHeight=48.;
    const double pageWidth=std::max(0.,std::min(slotWidth-2.*pad,(slotHeight-2.*pad-textHeight)/scoreGalleryPaperAspect));
    const double pageHeight=pageWidth*scoreGalleryPaperAspect;
    return {pageWidth+2.*pad,pageHeight+2.*pad+textHeight,pad,pageWidth,pageHeight,
            pad+pageHeight+6.,pad+pageHeight+30.};
}
inline double scoreGalleryCardHeight(double width)
{
    constexpr double pad=scoreGalleryPaperPadding;
    return std::max(0.,width-2.*pad)*scoreGalleryPaperAspect+2.*pad+48.;
}
struct ScoreGalleryGrid {int columns;double tile,gap;};
inline ScoreGalleryGrid scoreGalleryGrid(double available,bool compact)
{
    const double width=std::max(1.,available),gap=scoreGallerySpacing(compact).columnGap,preferred=compact?126.:164.;
    const int columns=std::max(1,int(std::lround((width+gap)/(preferred+gap))));
    return {columns,(width-(columns-1)*gap)/columns,gap};
}
}

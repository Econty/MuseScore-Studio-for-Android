// SPDX-License-Identifier: GPL-3.0-only
#include "../app/home_gallery_layout.h"
#include <cassert>
#include <iostream>
int main() {
    using namespace muse::android;
    for(bool compact:{false,true}){int previous=0;for(int width=1;width<=2400;++width){
        auto g=scoreGalleryGrid(width,compact);
        assert(g.columns>=previous&&g.tile>0.);
        assert(std::abs(g.columns*g.tile+(g.columns-1)*g.gap-width)<1e-8);previous=g.columns;}}
    for(double w:{160.,220.,300.,390.,530.,660.,960.,1280.,1800.})
    for(double title:{35.,90.,150.,250.})for(double tab:{110.,166.,210.})
    for(double tools:{0.,98.})for(double search:{0.,90.,220.}){
        auto h=homeGalleryHeader(w,title,search,3,tab,tools);
        assert(h.titleWidth<=h.searchX+.001&&h.searchX+h.searchWidth<=w+.001);
        assert(h.tabsX>=0&&h.tabsX+3.*h.tabWidth<=w+.001);
        assert(h.toolsX>=0&&h.toolsX+h.toolsWidth<=w+.001&&h.contentY>=h.tabsY+32.);
        if(h.toolsWidth>0.){assert(h.contentY>=h.toolsY+30.);if(h.tabsY==h.toolsY)assert(h.tabsX+3.*h.tabWidth<=h.toolsX+.001);}
        if(h.tabsY==3.){assert(h.tabsX>=h.titleWidth+12.-.001&&h.tabsX+3.*h.tabWidth<=h.searchX+.001);if(h.toolsWidth>0.)assert(h.toolsX+h.toolsWidth<=h.searchX+.001);}
    }
    // Full-card geometry includes exact equal padding and centered paper.
    for(int w=72;w<=360;++w)for(double height:{92.,150.,scoreGalleryCardHeight(w),scoreGalleryCardHeight(w)+40.}){
        const auto c=scoreGalleryCard(w,height);
        assert(c.pageWidth>0.&&c.pageHeight>0.&&c.width<=w+.001&&c.height<=height+.001);
        assert(std::abs(c.pageHeight/c.pageWidth-297./210.)<1e-8);
        assert(std::abs(c.width-c.pageWidth-2.*c.padding)<1e-8);
        assert(std::abs(c.height-(c.dateY+18.+c.padding))<1e-8);
        const auto fitted=scoreGalleryCard(c.width,c.height);
        assert(std::abs(fitted.width-c.width)<1e-8&&std::abs(fitted.height-c.height)<1e-8);
    }
    auto h=homeGalleryHeader(1150,90,220,3,140,98);assert(h.tabsY==3.&&h.toolsY==3.&&h.contentY==43.);
    assert(scoreGalleryGrid(1170,false).columns>scoreGalleryGrid(585,true).columns);
    std::cout<<"Scores gallery 4800 grid widths and 648 translated layouts PASS\n";
}

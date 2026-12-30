// SPDX-License-Identifier: GPL-3.0-only
#include "../app/learning_grid.h"
#include <cassert>
#include <cmath>
#include <iostream>

int main()
{
    using namespace muse::android;
    for (bool compact : {false,true}) {
        int previous = 0;
        for (int width=1; width<=2200; ++width) {
            const auto grid = learningGrid(width, compact);
            assert(grid.columns >= previous && grid.tile > 0);
            assert(std::abs(grid.columns * grid.tile + (grid.columns-1)*grid.gap - width)<1e-8);
            previous = grid.columns;
        }
    }
    // Header packs onto one row when translated title and search fit;
    // otherwise two compact rows. No title/tab/search overlapping.
    for(double width:{180.,300.,450.,600.,850.,1500.})for(double title:{50.,120.,230.}) {
        const double search=std::clamp(width*.42,35.,220.),tab=std::min(120.,width/2.);
        const auto h=learningHeader(width,title,search,tab);
        assert(h.titleWidth+search<=width+.01);
        if(h.inlineTabs) {
            assert(h.tabsX>=h.titleWidth+12.);
            assert(h.tabsX+2.*tab+search<=width);
            assert(h.contentY==43.);
        } else {
            assert(h.tabsY==40.&&h.contentY==78.);
            assert(2.*tab<=width);
        }
        assert(h.contentY>=h.tabsY+32.);
    }
    // At the same physical width, a lower UI density gives more columns.
    assert(learningGrid(1170, false).columns>learningGrid(585, true).columns);
    std::cout << "Learning grid: all 4400 widths fill exactly; lower scale gains columns\n";
}

// SPDX-License-Identifier: GPL-3.0-only
#include "../app/score_controls_layout.h"
#include <cassert>
#include <iostream>
using namespace muse::android;
int main()
{
    // Short, English-like labels, long German/Russian-like labels and voice modes.
    for (const auto& widths : {std::vector<double>{40.,55.,62.},
                               std::vector<double>{40.,60.,72.,98.,110.,162.,28.,40.,38.},
                               std::vector<double>{72.,95.,120.,160.,175.,230.,45.,67.,75.},
                               std::vector<double>{74.,95.,110.,48.,57.,60.,60.,60.,60.,62.}}) {
        for (double width:{100.,170.,260.,340.,500.,760.,1100.,1800.}) {
            for (double height:{34.,68.,102.,160.}) {
                const auto l=scoreControlsLayout(width,height,widths);
                assert(l.slots.size()==widths.size());
                for(size_t i=0;i<l.slots.size();++i) {
                    const auto a=l.slots[i];
                    assert(a.width>=34. && a.height==34.);
                    assert(a.x>=0. && a.x+a.width<=width+.01);
                    assert(a.y>=0. && a.y+a.height<=l.height+.01);
                    if(l.labelled) {
                        assert(l.height<=height+.01);
                        assert(a.width>=scoreControlsLabelWidth(widths[i]));
                    }
                    for(size_t j=0;j<i;++j) {
                        const auto b=l.slots[j];
                        assert(a.x>=b.x+b.width || b.x>=a.x+a.width || a.y>=b.y+b.height || b.y>=a.y+a.height);
                    }
                }
                if(!l.labelled) assert(l.height==scoreControlsCompactHeight(width,widths.size()));
            }
        }
        double all=0.;
        for(double w:widths)all+=scoreControlsLabelWidth(w);
        assert(scoreControlsLayout(all,34.,widths).labelled);
        assert(!scoreControlsLayout(all-1.,34.,widths).labelled);
        assert(scoreControlsCompactHeight(260.-scoreControlsHeaderInset,widths.size())<=68.);
    }
    std::cout<<"Score controls: measured labels, compact fallback, wrapping and 34-dp hit targets passed\n";
}

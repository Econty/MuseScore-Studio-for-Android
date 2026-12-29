// SPDX-License-Identifier: GPL-3.0-only
#include "../app/form_control_geometry.h"
#include <cassert>
#include <iostream>
using namespace muse;
using namespace muse::android;
int main()
{
    int count=0;
    for(double width:{53.,57.,78.,88.,100.,112.,145.,155.,202.,255.,390.,620.,980.}) {
        for(double height:{18.,24.,28.,32.,39.}) {
            const RectF b(17.,39.,width,height);
            const auto r=formStepperRects(b);
            assert(b.contains(r.decrease)&&b.contains(r.value)&&b.contains(r.increase));
            assert(r.decrease.isValid()&&r.value.isValid()&&r.increase.isValid());
            assert(!r.decrease.intersects(r.value)&&!r.increase.intersects(r.value));
            assert(r.decrease.top()==r.value.top()&&r.increase.top()==r.value.top());
            assert(r.decrease.height()==height&&r.value.height()==height&&r.increase.height()==height);
            assert(r.decrease.right()<r.value.left()&&r.value.right()<r.increase.left());
            assert(r.decrease.width()<=formStepButtonWidth&&r.increase.width()<=formStepButtonWidth);
            assert(std::abs(r.decrease.width()-r.increase.width())<1e-6);
            const auto choice=formFieldRects(b,true),plain=formFieldRects(b,false);
            assert(choice.text.isValid()&&choice.trailing.isValid()&&b.contains(choice.text)&&b.contains(choice.trailing));
            assert(!choice.text.intersects(choice.trailing)&&choice.trailing.width()<=20.);
            assert(plain.text.isValid()&&!plain.trailing.isValid()&&b.contains(plain.text));
            for(bool numeric:{false,true}) {
                const auto row=formRowField(b,numeric);
                assert(b.contains(row)&&row.isValid());
                assert(std::abs(row.right()-b.right())<1e-6);
            }
            ++count;
        }
    }
    std::cout<<"Verified "<<count<<" size combinations: full-height minus/value/plus, compact choice disclosure and right-aligned rows\n";
}

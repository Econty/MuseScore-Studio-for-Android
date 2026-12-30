// SPDX-License-Identifier: GPL-3.0-only
#include "../app/mixer_meter.h"
#include <cassert>
#include <limits>
#include <iostream>
using namespace muse::android;
int main()
{
    const auto atDb=[](double db){return meterDisplay(std::pow(10.,db/20.));};
    assert(meterDisplay(0.).progress==0. && !meterDisplay(0.).clipped);
    assert(meterDisplay(-1.).progress==0. && !meterDisplay(-1.).clipped);
    assert(meterDisplay(std::numeric_limits<double>::quiet_NaN()).progress==0.);
    assert(atDb(-80.).progress==0.);
    assert(std::abs(atDb(-30.).progress-.5)<1e-10);
    assert(std::abs(atDb(-27.).progress-.55)<1e-10);
    assert(std::abs(atDb(-12.).progress-.8)<1e-10);
    assert(!meterDisplay(.999).clipped && meterDisplay(.999).progress<1.);
    assert(meterDisplay(1.).clipped && meterDisplay(1.).progress==1.);
    assert(meterDisplay(1.5).clipped && meterDisplay(1.5).progress==1.);
    assert(meterGradient(0.)==meterGreen);
    assert(meterGradient(.55)==meterYellow);
    assert(meterGradient(.8)==meterOrange);
    assert(meterGradient(1.)==meterOrange);
    assert(meterGradient(.2).g>meterGradient(.2).r);
    assert(meterGradient(.7).r>meterGradient(.7).g);
    std::cout<<"Original meter gradient, linear dBFS pressure and overload verified\n";
}

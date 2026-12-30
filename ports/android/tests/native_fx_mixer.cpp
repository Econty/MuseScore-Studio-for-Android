// SPDX-License-Identifier: GPL-3.0-only
#include "../app/mixer_engine.h"
#include <cassert>
#include <cmath>
#include <iostream>
using namespace muse::android;
int main()
{
    MixerEngine mixer;
    std::array<MixerTrackSettings,1+mixerBusCount> tracks{};
    tracks.front().sendActive={};
    std::array<float,MixerEngine::block> left{},right{};
    std::array<float,MixerEngine::block*2> master{};
    std::array<int16_t,MixerEngine::block*2> pcm{};
    auto process=[&]{
        mixer.begin();mixer.add(0,left.data(),right.data(),left.size());
        mixer.finish(pcm,{},nullptr,master);
    };
    tracks[0].fx[0]=MixerFx::Delay;
    tracks[0].nativeFx[0]=nativeFxDefaults(NativeFxKind::Delay);
    auto& delay=tracks[0].nativeFx[0];
    delay[0]=10;delay[1]=20;delay[2]=0;delay[3]=100;
    mixer.configure(1,tracks);
    assert(mixer.hasTail()&&mixer.tailSeconds()>.02);
    left[0]=.5f;right[0]=.25f;process();
    assert(master[0]==0&&master[1]==0);
    left[0]=right[0]=0;
    process();assert(std::abs(master[(480-256)*2]-.5f)<.00001);
    process();process();assert(std::abs(master[(960-768)*2+1]-.25f)<.00001);
    // Actual slot bypass is dry, and no frozen tail can return.
    tracks[0].fx[0]=MixerFx::DelayBypassed;
    mixer.configure(1,tracks);assert(!mixer.hasTail());
    left[0]=.2;right[0]=.1;process();assert(master[0]==.2f&&master[1]==.1f);
    assert(delay[0]==10&&delay[1]==20&&delay[3]==100);
    tracks[0].fx[0]=MixerFx::Delay;
    mixer.configure(1,tracks);left[0]=right[0]=0;process();assert(master[0]==0&&master[1]==0);
    // New native insert on master follows channel wet/dry, and sample ceiling.
    tracks[0].fx[0]=MixerFx::Empty;
    tracks.back().fx[0]=MixerFx::Limiter;
    tracks.back().nativeFx[0]=nativeFxDefaults(NativeFxKind::Limiter);
    tracks.back().nativeFx[0][0]=-6;
    mixer.configure(1,tracks);left[0]=.95;right[0]=.8;process();
    const float peak=std::pow(10.f,-6.f/20.f);
    assert(std::abs(master[0]-peak)<.00001&&std::abs(master[1]-.8f/.95f*peak)<.00001);
    assert(!mixer.hasTail());
    std::cout<<"Mixer native FX slots: real stereo taps, bypass unchanged and state retained, master limiter and tail routing passed\n";
}

// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <random>
#include <vector>
#include <algorithm>

namespace muse::android::splash {
constexpr int stringRate=24000;
constexpr std::array<double,5> tuning{1.,9./8.,5./4.,3./2.,5./3.};
// Just-intoned D-major pentatonic (D E F# A B), across three octaves.
// Every random choice remains in the same consonant tonal family.
inline double stringFrequency(int note)
{
    note=std::clamp(note,0,14);
    return 146.832384*tuning[note%5]*double(1<<(note/5));
}
// An original damped plucked-string physical model. Harmonic amplitude
// depends on the plucking point; upper harmonics decay faster. No samples,
// melodies, or external music assets are used.
inline std::vector<int16_t> stringPcm(int note,unsigned seed) {
    constexpr double tau=6.283185307179586;
    const double frequency=stringFrequency(note);
    std::minstd_rand rng(seed?seed:1);
    const double pluck=.17+.23*(double(rng())/rng.max());
    const double length=.62+.28*(double(rng())/rng.max());
    std::vector<int16_t> pcm(size_t(stringRate*length));
    std::array<double,14> energy{},decay{},phase{};
    double sum=0;
    for(size_t h=0;h<energy.size();++h){
        const double k=h+1;
        if(frequency*k>stringRate*.46)break;
        energy[h]=std::sin(3.141592653589793*pluck*k)/(k*k);
        decay[h]=std::exp(-(.95+1.8*k)/stringRate);
        sum+=std::abs(energy[h]);
    }
    for(size_t i=0;i<pcm.size();++i){
        double value=0;
        for(size_t h=0;h<energy.size();++h){
            value+=energy[h]*std::sin(phase[h]);phase[h]+=tau*frequency*(h+1)/stringRate;
            if(phase[h]>=tau)phase[h]-=tau;
            energy[h]*=decay[h];
        }
        const double env=std::min({1.,double(i)/35.,double(pcm.size()-i-1)/1200.});
        pcm[i]=int16_t(std::clamp(value/std::max(.01,sum)*env*.79,-.99,.99)*32767);
    }
    return pcm;
}
}

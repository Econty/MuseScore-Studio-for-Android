// SPDX-License-Identifier: GPL-3.0-only
#include "../app/splash_audio.h"
#include <cassert>
#include <cstdlib>
#include <iostream>
using namespace muse::android::splash;
int main(){
    setenv("ALSOFT_DRIVERS","null",1);
    Audio audio;audio.pluck(false,0,-.5f);assert(audio.played()==1);
    for(int rank=0;rank<220;++rank)audio.pluck(true,rank,float(rank%17)/8-1);
    assert(audio.played()==221);
    audio.toggle();audio.pluck(false,0,0);assert(audio.muted()&&audio.played()==221);
    audio.toggle();audio.pluck(false,0,.5f);assert(!audio.muted()&&audio.played()==222);
    audio.close();audio.pluck(false,0,0);assert(audio.played()==223);audio.close();
    std::cout<<"Splash: 220 OpenAL departures, live plucks, mute and context re-open passed\n";
}

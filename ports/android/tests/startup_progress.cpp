// SPDX-License-Identifier: GPL-3.0-only
#include "../app/startup_progress.h"
#include <cassert>
#include <thread>
#include <iostream>
using namespace muse::android;
int main()
{
    StartupProgress progress;
    assert(progress.snapshot().percentage()==0);
    std::atomic<bool> done=false;
    std::thread loading([&]{
        for(uint32_t i=0;i<=400;++i) progress.report(StartupModule::Assets,i,400);
        progress.report(StartupModule::Templates);
        progress.report(StartupModule::Services);
        progress.report(StartupModule::Fonts);
        progress.report(StartupModule::Engraving);
        progress.report(StartupModule::Instruments,1);
        done=true;
    });
    int old=0;
    while(!done){auto s=progress.snapshot();assert(s.percentage()>=old && s.percentage()<100);old=s.percentage();}
    loading.join();
    assert(progress.snapshot().module==StartupModule::Instruments);
    progress.report(StartupModule::Assets,100,400); // stale report
    assert(progress.snapshot().module==StartupModule::Instruments);
    progress.report(StartupModule::Workspace,1);
    progress.report(StartupModule::Score,1);
    assert(progress.snapshot().percentage()==99);
    progress.report(StartupModule::Ready,1);
    assert(progress.snapshot().percentage()==100);
    StartupProgress failed;failed.report(StartupModule::Fonts);
    failed.fail();failed.report(StartupModule::Ready,1);
    assert(failed.snapshot().failed && failed.snapshot().percentage()<100);
    std::cout<<"Startup progress: real work units, monotonic reports, thread-safe snapshot, failure not ready PASS\n";
}

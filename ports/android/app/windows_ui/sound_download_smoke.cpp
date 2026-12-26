#include "sound_download.h"
#include <chrono>
#include <thread>
#include <iostream>
using namespace muse::android;
int wmain(int argc,wchar_t** argv) {
    if(argc<2) return 10;
    std::filesystem::path cache=argv[1];
    std::vector<size_t> packs;
    for(int i=2;i<argc;++i) packs.push_back(std::stoul(argv[i]));
    if(packs.empty()) for(size_t i=0;i<soundPackCount;++i) packs.push_back(i);
    auto job=SoundDownload::start(nullptr,cache,packs,-1);
    while(job->status()==SoundDownload::Status::Running) {
        std::cout<<"received "<<job->received()<<" reconnecting "<<job->reconnecting()<<std::endl;
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
    }
    std::cout<<"status "<<int(job->status())<<" bytes "<<job->received()<<std::endl;
    if(job->status()!=SoundDownload::Status::Ready) return 1;
    for(auto p:packs) if(!soundPackInstalled(cache,p)) return 2;
    return 0;
}

// SPDX-License-Identifier: GPL-3.0-only
// Explicit optional --live fetches one existing public SF3 instrument library.
// It never makes a network request for an unpublished language package.
#include "../app/sound_download.h"
#include <cassert>
#include <iostream>
#include <fstream>
#include <thread>
using namespace muse::android;
using namespace std::chrono_literals;
int main(int argc,char** argv)
{
    assert(argc==2||argc==3);
    std::string tmp=(std::filesystem::temp_directory_path()/"muse-job-XXXXXX").string();
    assert(mkdtemp(tmp.data()));
    const std::filesystem::path root(tmp);
    const auto languages=allPackages(PackageKind::Language);
    const auto installed=languages.front(),missing=languages.back();
    const auto path=packagePath(root,installed);
    std::filesystem::create_directories(path.parent_path());
    std::filesystem::copy_file(std::filesystem::path(argv[1])/path.filename(),path);
    std::vector<PackageId> ids{installed,missing,installed};
    const bool live=argc==3&&std::string_view(argv[2])=="--live";
    PackageId sound{PackageKind::Sound,15};
    if(live)ids.push_back(sound);
    auto job=PackageDownload::start(nullptr,root,ids,-1);
    for(auto start=std::chrono::steady_clock::now();job->status()==PackageStatus::Running;) {
        std::this_thread::sleep_for(20ms);
        if(std::chrono::steady_clock::now()-start>90s)job->cancel();
    }
    assert(job->status()==PackageStatus::NetworkError); // unpublished language
    auto snapshot=job->snapshots();
    assert(snapshot.size()==(live?3:2));
    for(const auto& item:snapshot) {
        if(item.id==installed){assert(item.phase==PackagePhase::Installed&&item.bytes==item.received);}
        else if(item.id==missing){assert(item.phase==PackagePhase::Failed&&!std::filesystem::exists(packagePath(root,missing)));}
        else {assert(item.id==sound);assert(item.phase==PackagePhase::Installed&&item.received==item.bytes);}
    }
        const auto bytes=PackageDownload::readLanguage(nullptr,root,InterfaceLanguage(installed.index));
    assert(bytes.size()==packageSpec(installed)->bytes);
    {
        std::fstream file(path,std::ios::in|std::ios::out|std::ios::binary);
        file.put('!');
    }
    assert(PackageDownload::readLanguage(nullptr,root,InterfaceLanguage(installed.index)).empty());
    std::filesystem::remove_all(root);
    std::cout<<"Shared Linux package job: typed dedup, language offline install, independent failure";
    if(live)std::cout<<", actual HTTPS sound pack and SHA-256 validation";
    std::cout<<" PASS\n";
}

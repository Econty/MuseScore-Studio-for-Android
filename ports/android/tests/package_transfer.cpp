// SPDX-License-Identifier: GPL-3.0-only
#include "../app/package_transfer.h"
#include <openssl/evp.h>
#include <cassert>
#include <fstream>
#include <iostream>
#include <iterator>
using namespace muse::android;
using namespace packageTransfer;
using namespace std::chrono_literals;

std::string sha(std::span<const uint8_t> data)
{
    unsigned size=0;
    unsigned char bytes[EVP_MAX_MD_SIZE];
    assert(EVP_Digest(data.data(),data.size(),bytes,&size,EVP_sha256(),nullptr)==1&&size==32);
    std::string str;
    constexpr char hex[]="0123456789abcdef";
    for(unsigned i=0;i<size;++i){str+=hex[bytes[i]>>4];str+=hex[bytes[i]&15];}
    return str;
}
bool check(const File& f,std::string_view expected)
{
    uint64_t size=0;assert(regularSize(f,size));assert(::lseek(f.fd,0,SEEK_SET)==0);
    std::vector<uint8_t> data(size);
    for(size_t off=0;off<size;) {
        auto n=::read(f.fd,data.data()+off,size-off);
        assert(n>0);off+=size_t(n);
    }
    return sha(data)==expected;
}
int main(int argc,char** argv)
{
    assert(argc==2);
    auto temp=std::filesystem::temp_directory_path()/"muse-transfer-XXXXXX";
    std::string dir=temp.string();
    assert(mkdtemp(dir.data()));
    const std::filesystem::path root(dir);
    std::vector<uint8_t> data(65536);
    for(size_t i=0;i<data.size();++i)data[i]=uint8_t(i%239);
    auto hash=sha(data);
    PackageSpec spec{{PackageKind::Sound,0},"test.sf3","v1","fixture",hash,data.size(),{}};
    auto path=root/"sound"/"test.sf3";
    std::atomic<bool> cancelled=false;
    std::atomic<uint64_t> progress=0;
    std::atomic<PackagePhase> phase=PackagePhase::Queued;
    unsigned calls=0;
    enum Mode { Normal, Interrupt, Fail, IgnoreRange, Corrupt };
    Mode mode=Interrupt;
    auto transfer=[&](const std::string&,const File& f,uint64_t start,uint64_t end,const auto&,auto& received,auto notify){
        ++calls;
        if(mode==IgnoreRange&&start)return TransferResult::Restart;
        if(mode==Fail)return TransferResult::Retry;
        assert(start<=end&&end==data.size());
        const auto count=mode==Interrupt?std::min<uint64_t>(4096,end-start):end-start;
        auto block=std::vector<uint8_t>(data.begin()+start,data.begin()+start+count);
        if(mode==Corrupt)block.back()^=1;
        assert(::write(f.fd,block.data(),block.size())==ssize_t(block.size()));
        received+=count;notify(true);
        if(mode==Interrupt){cancelled=true;return TransferResult::Cancelled;}
        return TransferResult::Complete;
    };
    auto run=[&] {
        return install(spec,path,cancelled,progress,phase,transfer,check,[]{},0ms);
    };
    assert(run()==PackageStatus::Cancelled&&phase==PackagePhase::Paused&&progress==4096);
    assert(!std::filesystem::exists(path));
    auto partial=path.string()+'.'+hash+".part";
    assert(std::filesystem::file_size(partial)==4096);
    cancelled=false;mode=Normal;
    assert(run()==PackageStatus::Ready&&phase==PackagePhase::Installed&&progress==spec.bytes&&calls==2);
    assert(std::filesystem::exists(path)&&!std::filesystem::exists(partial));
    mode=Fail;assert(run()==PackageStatus::Ready&&calls==2); // cached valid copy, no transport
    std::filesystem::remove(path);
    assert(run()==PackageStatus::NetworkError&&calls==7&&phase==PackagePhase::Failed);
    mode=Interrupt;assert(run()==PackageStatus::Cancelled);
    cancelled=false;mode=IgnoreRange;
    assert(run()==PackageStatus::Ready&&phase==PackagePhase::Installed);
    std::filesystem::remove(path);
    mode=Corrupt;
    assert(run()==PackageStatus::IntegrityError&&!std::filesystem::exists(path)&&!std::filesystem::exists(partial));
    // Refuse a symlink partial rather than write through it.
    const auto victim=root/"victim";std::ofstream(victim)<<"keep";
    std::filesystem::create_symlink(victim,partial);
    mode=Normal;
    assert(run()==PackageStatus::StorageError&&std::filesystem::file_size(victim)==4);
    std::filesystem::remove(partial);
    // A real completed locale pack uses identical transaction code plus decode.
    auto language=packageSpec(allPackages(PackageKind::Language).front()).value();
    const auto source=std::filesystem::path(argv[1])/std::string(language.filename);
    std::ifstream in(source,std::ios::binary);
    data.assign(std::istreambuf_iterator<char>(in),{});
    assert(data.size()==language.bytes&&sha(data)==language.sha256);
    spec=language;
    spec.remoteTag="fixture";
    path=packagePath(root,language.id);
    assert(run()==PackageStatus::Ready);
    spec.remoteTag="";mode=Fail;
    auto before=calls;assert(run()==PackageStatus::Ready&&calls==before);
    // Removal shares the installer lock and never follows a symlink.
    {
        const File hold(::open((path.string()+".lock").c_str(),O_RDWR|O_CLOEXEC|O_NOFOLLOW));
        assert(hold.fd>=0&&::flock(hold.fd,LOCK_EX|LOCK_NB)==0);
        assert(removeInstalled(root,language.id)==Removal::Busy&&std::filesystem::exists(path));
    }
    assert(removeInstalled(root,language.id)==Removal::Removed&&!std::filesystem::exists(path));
    assert(removeInstalled(root,language.id)==Removal::Missing);
    std::filesystem::create_symlink(victim,path);
    assert(removeInstalled(root,language.id)==Removal::StorageError&&std::filesystem::file_size(victim)==4);
    std::filesystem::remove(path);
    assert(run()==PackageStatus::NetworkError&&calls==before);
    spec.remoteTag="fixture";mode=Normal;
    assert(run()==PackageStatus::Ready&&check(File(::open(path.c_str(),O_RDONLY)),language.sha256));
    assert(removeInstalled(root,language.id)==Removal::Removed);
    data.back()^=1;
    hash=sha(data);spec.sha256=hash;spec.remoteTag="fixture";mode=Normal;
    assert(run()==PackageStatus::IntegrityError&&!std::filesystem::exists(path)); // matching SHA but invalid locale
    std::filesystem::remove_all(root);
    std::cout<<"Shared artwork-free package transaction: cancel/resume, cache, bounded retry, Range reset, SHA, locale integrity, locked removal, redownload and symlink rejection PASS\n";
}

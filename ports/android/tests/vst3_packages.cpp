// SPDX-License-Identifier: GPL-3.0-only
#include "../app/package_transfer.h"
#include <openssl/evp.h>
#include <cassert>
#include <fstream>
#include <iostream>
using namespace muse::android;
using namespace packageTransfer;
using namespace std::chrono_literals;
static std::string sha(const std::vector<uint8_t>& data)
{
    unsigned n=0;uint8_t digest[EVP_MAX_MD_SIZE]{};
    assert(EVP_Digest(data.data(),data.size(),digest,&n,EVP_sha256(),nullptr)==1&&n==32);
    std::string result;const char* hex="0123456789abcdef";
    for(unsigned i=0;i<n;++i){result+=hex[digest[i]>>4];result+=hex[digest[i]&15];}
    return result;
}
int main(int argc,char** argv)
{
    static_assert(packageCatalogSchema==2);
    assert(allPackages(PackageKind::Vst3).empty()); // no fabricated publishable items
    assert(!packageSpec({PackageKind::Vst3,0}));
    if(!vst3HostEnabled) {
        assert(!vst3TargetCompatible("linux","x86_64"));
        std::cout<<"No VST3 host; no selectable packages\n";return 0;
    }
    assert(vst3TargetCompatible("linux","x86_64"));
    assert(!vst3TargetCompatible("linux","arm64")&&!vst3TargetCompatible("android","arm64-v8a"));
    assert(argc==2);std::ifstream in(argv[1],std::ios::binary);
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)),{});
    assert(data.size()>64);
    auto hash=sha(data);
    PackageSpec spec{{PackageKind::Vst3,999},"fixture.vst3","local-fixture","fixture",hash,data.size(),{},
                     "linux","x86_64","MIT","https://example.invalid/license","Local synthetic ELF fixture"};
    assert(validPackage(spec));
    auto invalid=spec;invalid.platform="android";
    assert(!validPackage(invalid));invalid=spec;invalid.abi="aarch64";assert(!validPackage(invalid));
    invalid=spec;invalid.filename="../fixture.vst3";assert(!validPackage(invalid));
    invalid=spec;invalid.licenseUrl="file:///tmp/LICENSE";assert(!validPackage(invalid));
    invalid=spec;invalid.license="";assert(!validPackage(invalid));
    auto dir=(std::filesystem::temp_directory_path()/"vst3-package-XXXXXX").string();
    assert(mkdtemp(dir.data()));std::filesystem::path root(dir);
    auto path=root/"vst3"/"linux"/"x86_64"/spec.filename;
    std::atomic<bool> cancelled=false;std::atomic<uint64_t> received=0;std::atomic<PackagePhase> phase=PackagePhase::Queued;
    int calls=0;bool interrupt=true;
    auto receive=[&](const std::string&,const File& f,uint64_t start,uint64_t end,const auto&,auto& progress,auto notify){
        ++calls;uint64_t count=interrupt?64:end-start;
        assert(::write(f.fd,data.data()+start,count)==ssize_t(count));progress+=count;notify(true);
        if(interrupt){cancelled=true;return TransferResult::Cancelled;}
        return TransferResult::Complete;
    };
    auto verify=[](const File& f,std::string_view expected) {
        uint64_t size=0;assert(regularSize(f,size));std::vector<uint8_t> b(size);
        assert(::pread(f.fd,b.data(),b.size(),0)==ssize_t(b.size()));
        return sha(b)==expected;
    };
    auto run=[&]{return install(spec,path,cancelled,received,phase,receive,verify,[]{},0ms);};
    assert(run()==PackageStatus::Cancelled&&!std::filesystem::exists(path)&&received==64);
    cancelled=false;interrupt=false;
    assert(run()==PackageStatus::Ready&&phase==PackagePhase::Installed&&calls==2);
    {const File installed(::open(path.c_str(),O_RDONLY));assert(readOnly(installed));}
    // A verified old writable cache is resealed without fetching. An old open
    // FD must not refer to the newly published file.
    assert(::chmod(path.c_str(),0600)==0);
    const File old(::open(path.c_str(),O_RDONLY));
    struct stat before{},after{};assert(::fstat(old.fd,&before)==0);
    assert(run()==PackageStatus::Ready&&calls==2);
    {const File installed(::open(path.c_str(),O_RDONLY));assert(readOnly(installed));assert(::fstat(installed.fd,&after)==0);}
    assert(before.st_ino!=after.st_ino);
    assert(run()==PackageStatus::Ready&&calls==2); // verified offline reuse
    std::filesystem::remove(path);
    auto original=data;data[18]=183; // AArch64 even for valid SHA
    hash=sha(data);spec.sha256=hash;
    assert(run()==PackageStatus::IntegrityError&&!std::filesystem::exists(path));
    data=original;hash=sha(data);spec.sha256=hash;
    std::filesystem::remove_all(root/"vst3");std::filesystem::create_directory(root/"victim");
    std::filesystem::create_directory_symlink(root/"victim",root/"vst3");
    assert(run()==PackageStatus::StorageError&&std::filesystem::is_empty(root/"victim"));
    std::filesystem::remove_all(root);
    std::cout<<"VST3 local fixture: pause/resume, verified offline cache, wrong ABI rejection and symlink rejection passed; no dlopen\n";
}

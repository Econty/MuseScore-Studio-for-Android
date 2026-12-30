// SPDX-License-Identifier: GPL-3.0-only
// Test with real compiled fixtures; no fake catalog entries, no dlopen.
#include "../app/vst3_elf.h"
#include <cassert>
#include <fcntl.h>
#include <sys/stat.h>
#include <iostream>
#include <vector>
#include <algorithm>
#include <fstream>
#include <filesystem>
using namespace muse::android;
static bool accepts(const std::filesystem::path& path,bool android)
{
    const int fd=::open(path.c_str(),O_RDONLY|O_NOFOLLOW);
    assert(fd>=0);struct stat st{};assert(::fstat(fd,&st)==0);
    const bool ok=vst3ElfCompatible(fd,android,uint64_t(st.st_size));
    ::close(fd);return ok;
}
int main(int argc,char** argv) {
    assert(argc==3);
    const std::filesystem::path linuxFixture=argv[1],androidFixture=argv[2];
    assert(accepts(linuxFixture,false)&&!accepts(linuxFixture,true));
    assert(accepts(androidFixture,true)&&!accepts(androidFixture,false));
    std::ifstream in(androidFixture,std::ios::binary);
    std::vector<uint8_t> original((std::istreambuf_iterator<char>(in)),{});
    auto temp=(std::filesystem::temp_directory_path()/"vst3-elf-XXXXXX").string();
    const int fd=mkstemp(temp.data());assert(fd>=0);::close(fd);
    auto reject=[&](auto data) {
        std::ofstream out(temp,std::ios::binary|std::ios::trunc);out.write(reinterpret_cast<const char*>(data.data()),data.size());out.close();
        assert(!accepts(temp,true));
    };
    auto data=original;
    // Remove Android note, replace target min API and corrupt ELF phdr table.
    constexpr char tag[]="Android";
    const auto found=std::search(original.begin(),original.end(),tag,tag+sizeof(tag));
    assert(found!=original.end());
    const size_t offset=size_t(found-original.begin());
    data[offset]='X';reject(data);
    data=original;data[offset+sizeof(tag)]=31;reject(data);
    data=original;Elf64_Ehdr h{};std::memcpy(&h,data.data(),sizeof(h));
    bool segment=false;
    for(size_t i=0;i<h.e_phnum;++i) {
        const size_t address=h.e_phoff+i*sizeof(Elf64_Phdr);
        Elf64_Phdr ph{};std::memcpy(&ph,data.data()+address,sizeof(ph));
        if(ph.p_type!=PT_LOAD)continue;
        ph.p_align=4096;std::memcpy(data.data()+address,&ph,sizeof(ph));segment=true;break;
    }
    assert(segment);reject(data);
    data=original;h.e_phoff=UINT64_MAX;std::memcpy(data.data(),&h,sizeof(h));reject(data);
    std::filesystem::remove(temp);
    std::cout<<"Android native ELF gate: actual NDK module accepted, Linux x86_64 rejected, wrong note/API/alignment/offset rejected\n";
}

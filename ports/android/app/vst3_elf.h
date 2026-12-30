// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <elf.h>
#include <array>
#include <algorithm>
#include <cstring>
#include <cstdint>
#include <string_view>
#include <unistd.h>

namespace muse::android {
// Format gate, not a sandbox or proof of a plug-in's behavior. Approved
// manifest SHA-256 and manual license/source/dependency audit remain mandatory.
// Android explicitly requires Bionic NDK note <= app minSdk and 16 KiB-capable
// load segments. A generic ARM64 Linux/glibc binary never qualifies.
inline bool vst3ElfCompatible(int fd,bool android,uint64_t size)
{
    Elf64_Ehdr h{};
    auto read=[&](void* out,size_t len,uint64_t offset) {
        return offset<=size&&len<=size-offset&&::pread(fd,out,len,off_t(offset))==ssize_t(len);
    };
    if(!read(&h,sizeof(h),0)||std::memcmp(h.e_ident,ELFMAG,SELFMAG)
        ||h.e_ident[EI_CLASS]!=ELFCLASS64||h.e_ident[EI_DATA]!=ELFDATA2LSB||h.e_ident[EI_VERSION]!=EV_CURRENT
        ||h.e_version!=EV_CURRENT||h.e_ehsize!=sizeof(h)||h.e_type!=ET_DYN
        ||h.e_machine!=(android?EM_AARCH64:EM_X86_64))return false;
    if(!android)return true;
    if(h.e_phentsize!=sizeof(Elf64_Phdr)||!h.e_phnum||h.e_phnum>128
        ||h.e_phoff>size||uint64_t(h.e_phnum)*sizeof(Elf64_Phdr)>size-h.e_phoff)return false;
    bool note=false,load=false;
    for(size_t i=0;i<h.e_phnum;++i) {
        Elf64_Phdr ph{};
        if(!read(&ph,sizeof(ph),h.e_phoff+i*sizeof(ph)))return false;
        if(ph.p_type==PT_LOAD) {
            load=true;
            if(ph.p_align<16384 || (ph.p_flags&PF_W&&ph.p_flags&PF_X)
                ||ph.p_offset>size||ph.p_filesz>size-ph.p_offset)return false;
        }
        if(ph.p_type==PT_NOTE) {
            if(ph.p_offset>size||ph.p_filesz>size-ph.p_offset)return false;
            uint64_t offset=ph.p_offset,end=offset+ph.p_filesz;
            while(offset+sizeof(Elf64_Nhdr)<=end) {
                Elf64_Nhdr n{};
                if(!read(&n,sizeof(n),offset))return false;
                offset+=sizeof(n);
                const uint64_t names=(uint64_t(n.n_namesz)+3)&~uint64_t(3);
                const uint64_t descs=(uint64_t(n.n_descsz)+3)&~uint64_t(3);
                if(names>end-offset||descs>end-offset-names)return false;
                if(n.n_type==1&&n.n_namesz==8&&n.n_descsz>=4) {
                    char name[8]{};
                    uint32_t api=0;
                    if(!read(name,sizeof(name),offset)||!read(&api,sizeof(api),offset+names))return false;
                    if(std::memcmp(name,"Android",8)==0) {
                        if(api<21||api>30)return false; // entire supported Android 11+ range
                        note=true;
                    }
                }
                offset+=names+descs;
            }
        }
    }
    return note&&load;
}
}

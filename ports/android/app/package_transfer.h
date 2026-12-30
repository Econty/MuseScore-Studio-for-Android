// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "package_catalog.h"
#include "language_pack.h"
#include "vst3_elf.h"

#include <atomic>
#include <cerrno>
#include <chrono>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

namespace muse::android {
enum class PackageStatus { Running, Ready, NetworkError, StorageError, IntegrityError, Cancelled };
enum class PackagePhase { Queued, Downloading, Waiting, Verifying, Installed, Failed, Paused };
enum class TransferResult { Complete, Retry, Restart, Unavailable, StorageError, Cancelled };

struct PackageProgress {
    PackageId id;
    uint64_t bytes;
    uint64_t received;
    PackagePhase phase;
    PackageStatus status;
};
namespace packageTransfer {
struct File {
    const int fd;
    ~File() { if(fd>=0) ::close(fd); }
    File(int value):fd(value){}
    File(const File&)=delete;
    File& operator=(const File&)=delete;
};
inline bool regularSize(const File& file,uint64_t& bytes)
{
    struct stat st {};
    if(file.fd<0||::fstat(file.fd,&st)!=0||!S_ISREG(st.st_mode)||st.st_size<0)return false;
    bytes=uint64_t(st.st_size);
    return true;
}
enum class Removal { Removed, Missing, Busy, StorageError };
// VST3 has a three-level private cache path. No directory within that
// subtree may be a symlink. Create individually rather than following links
// through create_directories().
inline bool vst3Directories(const std::filesystem::path& path, const PackageSpec& spec, bool create)
{
    const auto abi=path.parent_path(), platform=abi.parent_path(), base=platform.parent_path();
    if(abi.filename()!=spec.abi || platform.filename()!=spec.platform || base.filename()!="vst3")
        return false;
    for(const auto& dir:{base,platform,abi}) {
        std::error_code ec;
        auto type=std::filesystem::symlink_status(dir,ec);
        if(type.type()==std::filesystem::file_type::not_found&&create) {
            ec.clear();
            std::filesystem::create_directory(dir,ec);
            if(ec)return false;
            type=std::filesystem::symlink_status(dir,ec);
        }
        if(ec||!std::filesystem::is_directory(type))return false;
    }
    return true;
}
// Only a catalog-known package in the application's private cache may be
// removed. Share the install lock and never follow a link or remove a
// directory. This operation removes one installed payload, not user scores
// or neighboring files; a retry is safe.
inline Removal removeInstalled(const std::filesystem::path& appRoot,PackageId id)
{
    const auto spec=packageSpec(id);
    const auto path=packagePath(appRoot,id);
    if(!spec||!validPackage(*spec)||path.empty()||path.filename()!=spec->filename)return Removal::StorageError;
    if(id.kind==PackageKind::Vst3&&!vst3Directories(path,*spec,false))return Removal::StorageError;
    std::error_code error;
    for(const auto& dir:{path.parent_path().parent_path(),path.parent_path()}) {
        const auto type=std::filesystem::symlink_status(dir,error);
        if(type.type()==std::filesystem::file_type::not_found)return Removal::Missing;
        if(error||!std::filesystem::is_directory(type))return Removal::StorageError;
    }
    const File lock(::open((path.string()+".lock").c_str(),O_CREAT|O_RDWR|O_CLOEXEC|O_NOFOLLOW,0600));
    uint64_t ignored=0;
    if(!regularSize(lock,ignored))return Removal::StorageError;
    while(::flock(lock.fd,LOCK_EX|LOCK_NB)!=0) {
        if(errno==EINTR)continue;
        return errno==EWOULDBLOCK?Removal::Busy:Removal::StorageError;
    }
    struct stat entry {};
    if(::lstat(path.c_str(),&entry)!=0)return errno==ENOENT?Removal::Missing:Removal::StorageError;
    if(!S_ISREG(entry.st_mode))return Removal::StorageError;
    if(::unlink(path.c_str())!=0)return errno==ENOENT?Removal::Missing:Removal::StorageError;
    const File directory(::open(path.parent_path().c_str(),O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW));
    if(directory.fd>=0)(void)::fsync(directory.fd);
    return Removal::Removed;
}
inline bool compatible(const File& file,const PackageSpec& spec)
{
    if(spec.id.kind==PackageKind::Sound)return true; // exact SHA-256 is authoritative
    if(spec.id.kind==PackageKind::Vst3) {
        uint64_t size=0;
        return validPackage(spec)&&regularSize(file,size)&&size==spec.bytes
            &&vst3ElfCompatible(file.fd,spec.platform=="android",size);

    }
    uint64_t size=0;
    if(!regularSize(file,size)||size!=spec.bytes||size>4*1024*1024||::lseek(file.fd,0,SEEK_SET)<0)return false;
    std::vector<uint8_t> data(size);
    for(size_t offset=0;offset<data.size();) {
        auto n=::read(file.fd,data.data()+offset,data.size()-offset);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)return false;
        offset+=size_t(n);
    }
    auto pack=localization::LanguagePack::decode(data,spec.locale);
    if(!pack)return false;
    for(size_t group=0;group<3;++group)
        for(auto id:localization::packOrders[group])if(pack->value(group,id).empty())return false;
    for(auto id:localization::packPluralIds) {
        auto forms=pack->pluralForms(id);
        if(forms.empty())return false;
        for(const auto& value:forms)if(value.empty())return false;
    }
    return true;
}
// A download .part is ordinary, writable, and never executable by the host.
// Publish only a separate file sealed read-only BEFORE bytes are written,
// using the still-open private FD. Verify exact bytes on that sealed FD,
// fsync, then atomic rename; any failure leaves the prior playable file
// untouched and retains a resumable partial. Applicable to both native hosts.
template<class Hash>
PackageStatus sealVst3(const File& source,const PackageSpec& spec,const std::filesystem::path& path,
                       const std::atomic<bool>& cancelled,Hash hash)
{
    auto temporary=path.string()+".sealed.XXXXXX";
    const File sealed(::mkstemp(temporary.data()));
    if(sealed.fd<0)return PackageStatus::StorageError;
    struct Cleanup {
        std::string path; ~Cleanup(){if(!path.empty())::unlink(path.c_str());}
    } cleanup{temporary};
    if(::fcntl(sealed.fd,F_SETFD,FD_CLOEXEC)!=0||::fchmod(sealed.fd,S_IRUSR)!=0)return PackageStatus::StorageError;
    std::array<uint8_t,65536> bytes{};
    for(uint64_t offset=0;offset<spec.bytes;) {
        if(cancelled)return PackageStatus::Cancelled;
        const auto count=::pread(source.fd,bytes.data(),std::min<uint64_t>(bytes.size(),spec.bytes-offset),off_t(offset));
        if(count<0&&errno==EINTR)continue;
        if(count<=0)return PackageStatus::StorageError;
        for(ssize_t written=0;written<count;) {
            const auto n=::write(sealed.fd,bytes.data()+written,size_t(count-written));
            if(n<0&&errno==EINTR)continue;
            if(n<=0)return PackageStatus::StorageError;
            written+=n;
        }
        offset+=uint64_t(count);
    }
    if(cancelled)return PackageStatus::Cancelled;
    if(!hash(sealed,spec.sha256)||!compatible(sealed,spec))return PackageStatus::IntegrityError;
    if(cancelled)return PackageStatus::Cancelled;
    struct stat expected{},actual{};
    if(::fstat(sealed.fd,&expected)!=0||::lstat(temporary.c_str(),&actual)!=0
        ||expected.st_dev!=actual.st_dev||expected.st_ino!=actual.st_ino||(expected.st_mode&0222)!=0)
        return PackageStatus::StorageError;
    if(::fsync(sealed.fd)!=0||::rename(temporary.c_str(),path.c_str())!=0)return PackageStatus::StorageError;
    cleanup.path.clear();
    const File directory(::open(path.parent_path().c_str(),O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW));
    if(directory.fd>=0)(void)::fsync(directory.fd);
    return PackageStatus::Ready;
}
inline bool readOnly(const File& file) {
    struct stat st{};
    return file.fd>=0&&::fstat(file.fd,&st)==0&&S_ISREG(st.st_mode)&&!(st.st_mode&0222);
}
// A single transaction for either content kind. The transport must write no more
// than the requested range, increment received only for bytes actually written,
// and return Restart for a server ignoring Range. A verified existing file wins
// even without network. On cancellation/temporary error keep the partial file.
template<class Receive,class Hash,class Notify>
PackageStatus install(const PackageSpec& spec,const std::filesystem::path& path,
                      const std::atomic<bool>& cancelled,std::atomic<uint64_t>& received,
                      std::atomic<PackagePhase>& phase,Receive receive,Hash hash,Notify notify,
                      std::chrono::milliseconds initialDelay=std::chrono::milliseconds(500))
{
    using namespace std::chrono_literals;
    const auto setPhase=[&](PackagePhase p){phase=p;notify();};
    const auto finish=[&](PackageStatus status){
        setPhase(status==PackageStatus::Ready?PackagePhase::Installed:
                 status==PackageStatus::Cancelled?PackagePhase::Paused:PackagePhase::Failed);
        return status;
    };
    if(!validPackage(spec)||path.empty()||path.filename()!=spec.filename)return finish(PackageStatus::IntegrityError);
    std::error_code error;
    if(spec.id.kind==PackageKind::Vst3) {
        if(!vst3Directories(path,spec,true))return finish(PackageStatus::StorageError);
    } else {
        std::filesystem::create_directories(path.parent_path(),error);
        if(error)return finish(PackageStatus::StorageError);
    }
    const File lock(::open((path.string()+".lock").c_str(),O_CREAT|O_RDWR|O_CLOEXEC|O_NOFOLLOW,0600));
    uint64_t ignored=0;
    if(!regularSize(lock,ignored))return finish(PackageStatus::StorageError);
    while(!cancelled&&::flock(lock.fd,LOCK_EX|LOCK_NB)!=0) {
        if(errno!=EWOULDBLOCK&&errno!=EINTR)return finish(PackageStatus::StorageError);
        std::this_thread::sleep_for(100ms);
    }
    if(cancelled)return finish(PackageStatus::Cancelled);
    {
        const File existing(::open(path.c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK));
        uint64_t size=0;
        if(regularSize(existing,size)&&size==spec.bytes) {
            setPhase(PackagePhase::Verifying);
            if(hash(existing,spec.sha256)&&compatible(existing,spec)) {
                if(spec.id.kind==PackageKind::Vst3 && !readOnly(existing)) {
                    const auto status=sealVst3(existing,spec,path,cancelled,hash);
                    if(status!=PackageStatus::Ready)return finish(status);
                }
                received=spec.bytes;return finish(PackageStatus::Ready);
            }
        }
    }
    const auto partial=path.string()+'.'+std::string(spec.sha256)+".part";
    const File output(::open(partial.c_str(),O_CREAT|O_RDWR|O_APPEND|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK,0600));
    uint64_t offset=0;
    if(!regularSize(output,offset))return finish(PackageStatus::StorageError);
    if(offset>spec.bytes) {
        if(::ftruncate(output.fd,0)!=0)return finish(PackageStatus::StorageError);
        offset=0;
    }
    received=offset;notify();
    // A complete saved partial may be installed even with no remote configured.
    const auto url=packageUrl(spec);
    auto delay=initialDelay;
    int retries=0;
    bool restarted=false;
    while(offset<spec.bytes&&!cancelled) {
        if(!url)return finish(PackageStatus::NetworkError);
        const auto capacity=std::filesystem::space(path.parent_path(),error);
        if(error||capacity.available<spec.bytes-offset)return finish(PackageStatus::StorageError);
        setPhase(PackagePhase::Downloading);
        const auto result=receive(*url,output,offset,spec.bytes,cancelled,received,[&](bool){notify();});
        if(!regularSize(output,offset)||offset>spec.bytes)return finish(PackageStatus::StorageError);
        received=offset;
        switch(result) {
        case TransferResult::Complete:
            if(offset!=spec.bytes)return finish(PackageStatus::IntegrityError);
            continue;
        case TransferResult::Restart:
            if(restarted||!offset)return finish(PackageStatus::NetworkError);
            if(::ftruncate(output.fd,0)!=0)return finish(PackageStatus::StorageError);
            restarted=true;offset=0;received=0;continue;
        case TransferResult::Unavailable:return finish(PackageStatus::NetworkError);
        case TransferResult::StorageError:return finish(PackageStatus::StorageError);
        case TransferResult::Cancelled:
            (void)::fsync(output.fd);return finish(PackageStatus::Cancelled);
        case TransferResult::Retry:break;
        }
        if(offset==spec.bytes)break;
        if(++retries>=5) {
            (void)::fsync(output.fd);return finish(PackageStatus::NetworkError);
        }
        setPhase(PackagePhase::Waiting);
        for(auto elapsed=0ms;elapsed<delay&&!cancelled;elapsed+=100ms)
            std::this_thread::sleep_for(std::min(100ms,delay-elapsed));
        delay=std::min(delay*2,8000ms);
    }
    if(cancelled){(void)::fsync(output.fd);return finish(PackageStatus::Cancelled);}
    setPhase(PackagePhase::Verifying);
    if(!hash(output,spec.sha256)||!compatible(output,spec)) {
        ::unlink(partial.c_str());received=0;return finish(PackageStatus::IntegrityError);
    }
    if(cancelled)return finish(PackageStatus::Cancelled);
    if (spec.id.kind==PackageKind::Vst3) {
        const auto status=sealVst3(output,spec,path,cancelled,hash);
        if(status!=PackageStatus::Ready)return finish(status);
        (void)::unlink(partial.c_str());
    } else if(::fsync(output.fd)!=0||::rename(partial.c_str(),path.c_str())!=0)return finish(PackageStatus::StorageError);
    const File directory(::open(path.parent_path().c_str(),O_RDONLY|O_DIRECTORY|O_CLOEXEC));
    if(directory.fd>=0)(void)::fsync(directory.fd);
    received=spec.bytes;
    return finish(PackageStatus::Ready);
}
} // namespace packageTransfer
} // namespace muse::android

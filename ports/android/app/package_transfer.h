// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "package_catalog.h"
#include "language_pack.h"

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
// Only a catalog-known package in the application's private cache may be
// removed. Share the install lock and never follow a link or remove a
// directory. This operation removes one installed payload, not user scores
// or neighboring files; a retry is safe.
inline Removal removeInstalled(const std::filesystem::path& appRoot,PackageId id)
{
    const auto spec=packageSpec(id);
    const auto path=packagePath(appRoot,id);
    if(!spec||!validPackage(*spec)||path.empty()||path.filename()!=spec->filename)return Removal::StorageError;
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
    std::filesystem::create_directories(path.parent_path(),error);
    if(error)return finish(PackageStatus::StorageError);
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
    if(::fsync(output.fd)!=0||::rename(partial.c_str(),path.c_str())!=0)return finish(PackageStatus::StorageError);
    const File directory(::open(path.parent_path().c_str(),O_RDONLY|O_DIRECTORY|O_CLOEXEC));
    if(directory.fd>=0)(void)::fsync(directory.fd);
    received=spec.bytes;
    return finish(PackageStatus::Ready);
}
} // namespace packageTransfer
} // namespace muse::android

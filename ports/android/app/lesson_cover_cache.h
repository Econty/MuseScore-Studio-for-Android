// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <array>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fcntl.h>
#include <span>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace muse::android::lessonCover {
inline constexpr size_t maxBytes=128*1024;
inline bool validId(std::string_view id)
{
    if(id.size()!=11)return false;
    for(char c:id)if(!(c>='a'&&c<='z')&&!(c>='A'&&c<='Z')&&!(c>='0'&&c<='9')&&c!='-'&&c!='_')return false;
    return true;
}
// Keep the fallback policy independent of JNI/libcurl so the real
// transport and cache integration test exercises the same official origins.
enum class FetchResult { Complete, Unavailable, Retry, Cancelled };
enum class CoverResult { Loaded, Missing, Retry, Cancelled };
inline constexpr std::array<const char*,2> officialOrigins {
    "https://i.ytimg.com/vi/", "https://img.youtube.com/vi/"
};

inline CoverResult fetchFromOfficialOrigins(std::string_view id, size_t& preferred,
                                           std::vector<uint8_t>& bytes, const auto& fetch,
                                           const auto& validate, const auto& cancelled)
{
    if (!validId(id)) return CoverResult::Missing;
    bool allNetworkFailures = true;
    for (size_t attempt=0; attempt<officialOrigins.size(); ++attempt) {
        if (cancelled()) return CoverResult::Cancelled;
        const size_t origin=(preferred+attempt)%officialOrigins.size();
        const auto url=std::string(officialOrigins[origin])+std::string(id)+"/mqdefault.jpg";
        bytes.clear();
        const auto result=fetch(url,bytes);
        if (result==FetchResult::Cancelled) return CoverResult::Cancelled;
        allNetworkFailures &= result==FetchResult::Retry;
        if (result==FetchResult::Complete && validate(bytes)) {
            preferred=origin;
            return CoverResult::Loaded;
        }
    }
    return allNetworkFailures ? CoverResult::Retry : CoverResult::Missing;
}
inline bool validJpeg(std::span<const uint8_t> bytes)
{
    return bytes.size()>=4 && bytes.size()<maxBytes && bytes[0]==0xff && bytes[1]==0xd8
        && bytes[bytes.size()-2]==0xff && bytes.back()==0xd9;
}
inline std::filesystem::path path(const std::filesystem::path& dir,std::string_view id)
{
    return !dir.empty()&&validId(id)?dir/(std::string(id)+".jpg"):std::filesystem::path{};
}
inline std::vector<uint8_t> read(const std::filesystem::path& dir,std::string_view id)
{
    const auto file=path(dir,id);
    if(file.empty())return {};
    const int fd=::open(file.c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0)return {};
    struct stat info {};
    std::vector<uint8_t> bytes;
    if(::fstat(fd,&info)==0 && S_ISREG(info.st_mode)&&info.st_size>=4&&uint64_t(info.st_size)<maxBytes) {
        bytes.resize(size_t(info.st_size));size_t offset=0;
        while(offset<bytes.size()) {
            const auto n=::read(fd,bytes.data()+offset,bytes.size()-offset);
            if(n<0&&errno==EINTR)continue;
            if(n<=0){bytes.clear();break;}
            offset+=size_t(n);
        }
    }
    ::close(fd);
    return validJpeg(bytes)?bytes:std::vector<uint8_t>{};
}
inline bool write(const std::filesystem::path& dir,std::string_view id,std::span<const uint8_t> bytes)
{
    const auto target=path(dir,id);
    if(target.empty()||!validJpeg(bytes))return false;
    std::error_code error;
    std::filesystem::create_directories(dir,error);
    if(error)return false;
    auto temporary=target.string()+".XXXXXX";
    const int fd=::mkstemp(temporary.data());
    if(fd<0)return false;
    bool ok=true;size_t offset=0;
    while(offset<bytes.size()) {
        const auto n=::write(fd,bytes.data()+offset,bytes.size()-offset);
        if(n<0&&errno==EINTR)continue;
        if(n<=0){ok=false;break;}
        offset+=size_t(n);
    }
    if(ok)ok=::fsync(fd)==0;
    if(::close(fd)!=0)ok=false;
    if(ok)ok=::rename(temporary.c_str(),target.c_str())==0;
    if(!ok)::unlink(temporary.c_str());
    return ok;
}
}

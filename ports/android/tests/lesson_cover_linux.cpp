// SPDX-License-Identifier: GPL-3.0-only
#include "../app/lesson_cover_linux.h"
#include <cassert>
#include <filesystem>
#include <iostream>
#include <cstring>
#include <memory>
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#include <stb_image.h>

struct Video {
    const char16_t* title;
    const char16_t* author;
    const char* id;
    int seconds;
};
constexpr Video videos[] {
#include "../app/learn_videos.inc"
};

int main(int argc,char** argv)
{
    using namespace muse::android::lessonCover;
    // Real integration check with a fresh cache; --all verifies every catalog cover.
    const size_t count=argc>1 && std::strcmp(argv[1],"--all")==0 ? std::size(videos) : 1;
    const auto directory=std::filesystem::temp_directory_path()/("muse-cover-linux-"+std::to_string(::getpid()));
    size_t loaded=0,preferred=0;
    const auto cancelled=[]{return false;};
    const auto fetch=[&](const auto& url,auto& bytes){return fetchLinux(url,bytes,cancelled);};
    for(size_t i=0;i<count;++i) {
        const std::string id=videos[i].id;
        int width=0,height=0,channels=0;
        const auto validate=[&](const std::vector<uint8_t>& bytes) {
            // Same Linux decoder as gles_image_provider.cpp; bound before decode.
            if(!validJpeg(bytes)||!stbi_info_from_memory(bytes.data(),int(bytes.size()),&width,&height,&channels)
               ||width<=0||width>640||height<=0||height>360)return false;
            const auto image=std::unique_ptr<stbi_uc,decltype(&stbi_image_free)>(
                stbi_load_from_memory(bytes.data(),int(bytes.size()),&width,&height,&channels,STBI_rgb_alpha),stbi_image_free);
            return bool(image);
        };
        std::vector<uint8_t> bytes;
        const auto status=fetchFromOfficialOrigins(id,preferred,bytes,fetch,validate,cancelled);
        if(status!=CoverResult::Loaded){
            std::cerr<<id<<": live thumbnail unavailable, status="<<int(status)<<", bytes="<<bytes.size()<<'\n';
            continue;
        }
        assert(write(directory,id,bytes));
        assert(read(directory,id)==bytes);
        ++loaded;
        std::cout<<id<<": HTTP/TLS, decode "<<width<<'x'<<height<<", disk cache "<<bytes.size()<<" bytes PASS"<<std::endl;
    }
    std::filesystem::remove_all(directory);
    std::cout<<loaded<<'/'<<count<<" official thumbnails downloaded, decoded and persisted"<<std::endl;
    return loaded==count ? 0 : 1;
}

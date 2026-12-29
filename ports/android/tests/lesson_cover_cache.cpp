// SPDX-License-Identifier: GPL-3.0-only
#include "../app/lesson_cover_cache.h"
#include <cassert>
#include <iostream>
using namespace muse::android;
int main()
{
    auto dir=std::filesystem::temp_directory_path()/("muse-cover-test-"+std::to_string(::getpid()));
    const std::string id="abcdefghij0";
    const std::vector<uint8_t> sample{0xff,0xd8,1,2,3,0xff,0xd9};
    assert(lessonCover::validId(id) && !lessonCover::validId("../../foo"));
    assert(lessonCover::read(dir,id).empty());
    assert(!lessonCover::write(dir,"../evil.jpg",sample));
    assert(lessonCover::write(dir,id,sample) && lessonCover::read(dir,id)==sample);
    auto truncated=sample;truncated.pop_back();
    assert(!lessonCover::write(dir,id,truncated) && lessonCover::read(dir,id)==sample);
    auto oversize=std::vector<uint8_t>(lessonCover::maxBytes,0xff);
    assert(!lessonCover::write(dir,id,oversize));
    assert(std::filesystem::directory_iterator(dir)->path().filename()==id+".jpg");
    size_t preferred=0,calls=0;
    std::vector<uint8_t> fetched;
    const auto fetch=[&](const auto& url,auto& bytes) {
        ++calls;
        if(url.starts_with(lessonCover::officialOrigins[0]))return lessonCover::FetchResult::Retry;
        assert(url.starts_with(lessonCover::officialOrigins[1]));
        bytes=sample;return lessonCover::FetchResult::Complete;
    };
    const auto validate=[](const auto& bytes){return lessonCover::validJpeg(bytes);};
    const auto cancelled=[]{return false;};
    assert(lessonCover::fetchFromOfficialOrigins(id,preferred,fetched,fetch,validate,cancelled)==lessonCover::CoverResult::Loaded);
    assert(preferred==1 && calls==2 && fetched==sample);
    assert(lessonCover::fetchFromOfficialOrigins(id,preferred,fetched,fetch,validate,cancelled)==lessonCover::CoverResult::Loaded);
    assert(calls==3); // remembers working official CDN
    std::filesystem::remove_all(dir);
    std::cout<<"Lesson cover cache bounds, ID validation, atomic write and offline read PASS\n";
}

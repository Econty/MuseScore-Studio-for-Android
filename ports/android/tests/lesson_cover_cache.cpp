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
    std::filesystem::remove_all(dir);
    std::cout<<"Lesson cover cache bounds, ID validation, atomic write and offline read PASS\n";
}

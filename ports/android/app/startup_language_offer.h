// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <unistd.h>
namespace muse::android {
inline bool validStartupLanguageCode(std::string_view code)
{
    return !code.empty() && code.size() <= 24
        && code.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == std::string_view::npos;
}
inline bool startupLanguageOfferNeeded(std::string_view desired,std::string_view dismissed)
{ return validStartupLanguageCode(desired) && desired != dismissed; }
inline std::string readStartupLanguageDismissal(const std::filesystem::path& path)
{
    std::ifstream input(path);
    char data[26]{};
    input.getline(data,sizeof(data));
    const std::string code(data);
    return input && validStartupLanguageCode(code) ? code : std::string();
}
inline bool saveStartupLanguageDismissal(const std::filesystem::path& path,std::string_view code)
{
    if(!validStartupLanguageCode(code))return false;
    std::string temporary=path.string()+".XXXXXX";
    const int fd=mkstemp(temporary.data());
    if(fd<0)return false;
    bool ok=false;
    if(FILE* file=fdopen(fd,"w")){
        ok=std::fwrite(code.data(),1,code.size(),file)==code.size()&&std::fputc('\n',file)!=EOF;
        ok=std::fclose(file)==0&&ok;
    }else close(fd);
    ok=ok&&std::rename(temporary.c_str(),path.c_str())==0;
    if(!ok)unlink(temporary.c_str());
    return ok;
}
inline void clearStartupLanguageDismissal(const std::filesystem::path& path)
{ std::error_code error;std::filesystem::remove(path,error); }
}

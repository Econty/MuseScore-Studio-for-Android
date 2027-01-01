// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <unistd.h>
#include <string>
#include <string_view>
#include <vector>
namespace muse::android {
using GalleryIds=std::vector<std::string>;
inline bool galleryHas(const GalleryIds& ids,std::string_view id)
{ return std::find(ids.begin(),ids.end(),id)!=ids.end(); }
inline bool validGalleryId(std::string_view id)
{ return !id.empty()&&id.size()<=32&&id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-")==std::string_view::npos; }
// New records retain recent order before the saved sequence; stale IDs vanish.
inline GalleryIds mergeGalleryOrder(const GalleryIds& natural,const GalleryIds& saved)
{
    GalleryIds result;
    for(const auto& id:natural)if(!galleryHas(saved,id))result.push_back(id);
    for(const auto& id:saved)if(galleryHas(natural,id)&&!galleryHas(result,id))result.push_back(id);
    return result;
}
// Move the selected group as a stable block, before/after an unselected ID.
// Dragging over a selected card does not reorder anything.
inline GalleryIds moveGallerySelection(const GalleryIds& order,const GalleryIds& selected,std::string_view target,bool after)
{
    if(!galleryHas(order,target)||galleryHas(selected,target))return order;
    GalleryIds remaining,group;
    for(const auto& id:order)(galleryHas(selected,id)?group:remaining).push_back(id);
    if(group.empty())return order;
    auto at=std::find(remaining.begin(),remaining.end(),target);
    if(after)++at;
    remaining.insert(at,group.begin(),group.end());
    return remaining;
}
// Caller serializes writers with the collection's existing CacheLock.
inline GalleryIds readGalleryOrder(const std::filesystem::path& path)
{
    std::ifstream f(path);
    GalleryIds result;
    char line[34]{};
    while(result.size()<128&&f.getline(line,sizeof(line))){
        std::string id(line);
        if(!validGalleryId(id)||galleryHas(result,id))return {};
        result.push_back(std::move(id));
    }
    if(!f.eof()&&result.size()<128)return {};
    return result;
}
inline bool saveGalleryOrder(const std::filesystem::path& path,const GalleryIds& ids)
{
    if(ids.size()>128)return false;
    GalleryIds unique;
    for(const auto& id:ids){if(!validGalleryId(id)||galleryHas(unique,id))return false;unique.push_back(id);}
    std::string temporary=path.string()+".XXXXXX";
    const int fd=mkstemp(temporary.data());if(fd<0)return false;
    bool ok=false;
    if(FILE* f=fdopen(fd,"w")){
        ok=true;for(const auto& id:ids)ok=ok&&std::fprintf(f,"%s\n",id.c_str())>0;
        ok=std::fclose(f)==0&&ok;
    }else close(fd);
    ok=ok&&std::rename(temporary.c_str(),path.c_str())==0;
    if(!ok)unlink(temporary.c_str());
    return ok;
}
class HomeGallerySelection {
public:
    bool active()const{return !m_ids.empty();}
    bool has(std::string_view id)const{return galleryHas(m_ids,id);}
    const GalleryIds& ids()const{return m_ids;}
    void begin(std::string id){if(validGalleryId(id)&&!has(id))m_ids.push_back(std::move(id));}
    void toggle(std::string id){if(has(id))std::erase(m_ids,id);else begin(std::move(id));}
    void clear(){m_ids.clear();endSweep(true);}
    // A held anchor chooses select or deselect; reversing a swipe restores
    // the pre-gesture selection outside the current contiguous range.
    bool beginSweep(const GalleryIds& order,std::string_view anchor){
        if(!galleryHas(order,anchor)||!validGalleryId(anchor))return false;
        m_base=m_ids;m_anchor=anchor;m_remove=has(anchor);
        return sweepTo(order,anchor);
    }
    bool sweepTo(const GalleryIds& order,std::string_view target){
        if(m_anchor.empty())return false;
        const auto a=std::find(order.begin(),order.end(),m_anchor),b=std::find(order.begin(),order.end(),target);
        if(a==order.end()||b==order.end())return false;
        auto next=m_base;
        for(auto at=std::min(a,b);at<=std::max(a,b);++at){
            if(m_remove)std::erase(next,*at);
            else if(!galleryHas(next,*at))next.push_back(*at);
        }
        if(next==m_ids)return false;
        m_ids=std::move(next);return true;
    }
    void endSweep(bool commit){if(!commit&&!m_anchor.empty())m_ids=m_base;m_base.clear();m_anchor.clear();}
    bool sweeping()const{return !m_anchor.empty();}
    void retain(const GalleryIds& existing){
        const auto stale=[&](const auto& id){return !galleryHas(existing,id);};
        std::erase_if(m_ids,stale);std::erase_if(m_base,stale);
        if(!m_anchor.empty()&&!galleryHas(existing,m_anchor))endSweep(true);
    }
private:
    GalleryIds m_ids;
    GalleryIds m_base;std::string m_anchor;bool m_remove=false;
};
}

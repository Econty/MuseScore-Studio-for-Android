// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstddef>
#include <string_view>

namespace muse::android {
// These are actual sequential initialization boundaries, not elapsed-time
// estimates. Assets are additionally counted individually. Equal module
// weighting is explicit: a slow module may stay at one percentage longer.
enum class StartupModule : uint8_t { Index, Assets, Templates, Services, Fonts, Engraving, Instruments, Workspace, Score, Ready };
inline constexpr size_t startupModuleCount = size_t(StartupModule::Ready);
inline constexpr std::string_view startupModuleSource(StartupModule stage)
{
    constexpr std::string_view names[] {"File","File","Templates","Services","Engraving font","Engraving","Instruments","Workspaces","Score","Done"};
    return names[std::min(size_t(stage),startupModuleCount)];
}
struct StartupSnapshot {
    StartupModule module=StartupModule::Index;
    uint32_t complete=0,total=1;
    bool failed=false;
    double fraction() const {
        return module==StartupModule::Ready ? 1. : (size_t(module)+double(complete)/std::max(1u,total))/startupModuleCount;
    }
    int percentage() const {
        return module==StartupModule::Ready ? 100 : std::min(99,int(fraction()*100.));
    }
};

class StartupProgress
{
public:
    void report(StartupModule module,uint32_t complete=0,uint32_t total=1)
    {
        constexpr uint32_t limit=(1u<<27)-1;
        total=std::clamp(total,1u,limit);
        complete=std::min(complete,total);
        const uint64_t next=(uint64_t(module)<<54)|(uint64_t(complete)<<27)|total;
        auto old=m_value.load(std::memory_order_relaxed);
        for(;;) {
            const auto previous=decode(old);
            const auto proposed=decode(next);
            if(previous.failed || size_t(proposed.module)<size_t(previous.module) || proposed.fraction()+1e-9<previous.fraction())return;
            if(m_value.compare_exchange_weak(old,next,std::memory_order_release,std::memory_order_relaxed))return;
        }
    }
    void fail() { m_value.fetch_or(uint64_t(1)<<63,std::memory_order_release); }
    StartupSnapshot snapshot()const {return decode(m_value.load(std::memory_order_acquire));}
private:
    static StartupSnapshot decode(uint64_t data)
    {
        constexpr uint64_t mask=(1ULL<<27)-1;
        return {StartupModule((data>>54)&0xff),uint32_t((data>>27)&mask),uint32_t(data&mask),bool(data>>63)};
    }
    std::atomic<uint64_t> m_value{1};
};
}

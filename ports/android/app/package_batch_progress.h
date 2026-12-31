// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "package_transfer.h"
#include <span>

namespace muse::android {
struct PackageBatchTotals {
    uint64_t bytes=0,received=0,verified=0;
    size_t packages=0,installed=0;
    unsigned percent() const {
        return bytes?unsigned(std::min<uint64_t>(100,received*100/bytes)):0;
    }
    double fraction() const { return bytes?double(received)/double(bytes):0.; }
};

// UI lifetime of a user-selected download batch, not a worker attempt.
// Preserve installed members and partial offsets across retry/resume; a
// deliberate change of selection starts a new batch. The worker remains the
// authority on actual received bytes and integrity.
class PackageBatchProgress {
public:
    void clear() { m_items.clear(); }
    void begin(std::span<const PackageId> ids) {
        clear();
        for(auto id:ids)if(auto spec=packageSpec(id);spec
            &&std::none_of(m_items.begin(),m_items.end(),[&](auto& x){return x.id==id;}))
            m_items.push_back({id,spec->bytes,0,PackagePhase::Queued,PackageStatus::Running});
    }
    bool canResume(std::span<const PackageId> missing) const {
        if(m_items.empty()||missing.empty())return false;
        size_t remaining=0;
        for(const auto& i:m_items)if(i.phase!=PackagePhase::Installed) {
            ++remaining;
            if(std::find(missing.begin(),missing.end(),i.id)==missing.end())return false;
        }
        return remaining==missing.size();
    }
    void update(std::span<const PackageProgress> snapshots) {
        for(const auto& s:snapshots) {
            auto it=std::find_if(m_items.begin(),m_items.end(),[&](auto& i){return i.id==s.id;});
            if(it==m_items.end()||s.bytes!=it->bytes)continue;
            // The job seeds queued rows from the actual saved partial sizes.
            // Accept real decreases (server ignored Range or invalid partial).
            *it=s;
            it->received=std::min(it->received,it->bytes);
            if(it->phase==PackagePhase::Installed)it->received=it->bytes;
        }
    }
    PackageBatchTotals totals() const {
        PackageBatchTotals out;
        for(const auto& i:m_items) {
            ++out.packages;out.bytes+=i.bytes;out.received+=std::min(i.bytes,i.received);
            if(i.phase==PackagePhase::Installed){++out.installed;out.verified+=i.bytes;}
        }
        return out;
    }
private:
    std::vector<PackageProgress> m_items;
};
} // namespace muse::android

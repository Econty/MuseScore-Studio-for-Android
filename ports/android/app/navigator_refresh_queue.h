// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <cstddef>
#include <optional>
#include <span>

namespace muse::android {
// At most one noncurrent stale thumbnail each note-input frame. Using page
// order and a rotating cursor avoids starvation even under continuous input.
class NavigatorRefreshQueue {
public:
    bool begin(bool noteInput,bool contextChanged) {
        if(!noteInput||contextChanged) { m_next=0; return false; }
        return true;
    }
    std::optional<size_t> choose(std::span<const size_t> stale) {
        if(stale.empty())return {};
        const auto next=std::lower_bound(stale.begin(),stale.end(),m_next);
        const auto selected=next==stale.end()?stale.front():*next;
        m_next=selected+1;
        return selected;
    }
    void reset() {m_next=0;}
private:
    size_t m_next=0;
};
}

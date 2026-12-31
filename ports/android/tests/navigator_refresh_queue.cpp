// SPDX-License-Identifier: GPL-3.0-only
#include "../app/navigator_refresh_queue.h"
#include <cassert>
#include <vector>
using muse::android::NavigatorRefreshQueue;
int main()
{
    NavigatorRefreshQueue q;
    assert(q.begin(true,false));
    std::vector<size_t> stale{2,4,5,8};
    for(size_t expected:{2,4,5,8}) {
        auto next=q.choose(stale);assert(next&&*next==expected);
        stale.erase(std::find(stale.begin(),stale.end(),*next));
    }
    assert(!q.choose(stale));
    stale={2,4,5,8}; // continuous edit: no starvation
    for(size_t expected:{2,4,5,8,2,4}) assert(q.choose(stale)==expected);
    assert(!q.begin(true,true)); // document/theme/layout invalidation: redraw all, reset cursor
    assert(q.begin(true,false)&&q.choose(stale)==2);
    assert(!q.begin(false,false)); // leaving note entry: redraw all immediately
    assert(q.begin(true,false)&&q.choose(stale)==2);
}

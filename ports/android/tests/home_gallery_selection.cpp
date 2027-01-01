// SPDX-License-Identifier: GPL-3.0-only
#include "../app/home_gallery_selection.h"
#include <cassert>
#include <iostream>
int main(){
    using namespace muse::android;
    GalleryIds original{"A","B","C","D","E"},chosen{"B","D"};
    assert((moveGallerySelection(original,chosen,"E",true)==GalleryIds{"A","C","E","B","D"}));
    assert((moveGallerySelection(original,chosen,"A",false)==GalleryIds{"B","D","A","C","E"}));
    assert(moveGallerySelection(original,chosen,"D",true)==original);
    assert((mergeGalleryOrder({"N","B","A","E"},{"E","A","gone","B","A"})==GalleryIds{"N","E","A","B"}));
    HomeGallerySelection selection;assert(!selection.active());selection.begin("A");selection.toggle("C");selection.toggle("A");
    assert(selection.active()&&selection.has("C")&&!selection.has("A"));selection.retain({"D"});assert(selection.ids().empty()&&!selection.active());selection.clear();assert(!selection.active());
    selection.begin("E");assert(selection.beginSweep(original,"B"));
    assert(selection.sweepTo(original,"D")&&selection.has("B")&&selection.has("C")&&selection.has("D")&&selection.has("E"));
    assert(selection.sweepTo(original,"A")&&selection.has("A")&&selection.has("B")&&!selection.has("C")&&!selection.has("D")&&selection.has("E"));
    selection.endSweep(true);assert(selection.beginSweep(original,"B")&&!selection.has("B"));
    assert(selection.sweepTo(original,"A")&&!selection.has("A")&&selection.has("E"));
    selection.endSweep(false);assert(selection.has("A")&&selection.has("B")&&selection.has("E"));
    selection.clear();selection.begin("A");assert(selection.beginSweep(original,"A")&&!selection.active());
    selection.endSweep(true);assert(!selection.active());
    selection.begin("E");assert(!selection.beginSweep(original,"New score")&&selection.has("E"));
    selection.clear();assert(selection.beginSweep(original,"D"));assert(selection.sweepTo(original,"B"));
    selection.retain({"A","B","C","E"});assert(!selection.sweeping()&&!selection.has("D"));
    assert(!validGalleryId("../bad"));
    std::string directory="/tmp/muse-gallery-order-XXXXXX";assert(mkdtemp(directory.data()));
    auto file=std::filesystem::path(directory)/"order";
    assert(saveGalleryOrder(file,original)&&readGalleryOrder(file)==original);
    assert(!saveGalleryOrder(file,{"A","A"})&&readGalleryOrder(file)==original);
    assert(!saveGalleryOrder(file,{"../bad"})&&readGalleryOrder(file)==original);
    assert(saveGalleryOrder(file,{"E","A","C"})&&readGalleryOrder(file)==GalleryIds({"E","A","C"}));
    std::filesystem::remove(file);std::filesystem::remove(directory);
    std::cout<<"Gallery stable block, filtered-order merge, multi-selection PASS\n";
}

// SPDX-License-Identifier: GPL-3.0-only
#include "../app/export_dialog_geometry.h"
#include "../app/scrollbar_geometry.h"
#include <cassert>
#include <array>
using namespace muse;
using namespace muse::android;
int main()
{
    for (double width : { 300., 360., 470., 539., 540., 756., 804., 1200. }) {
        for (double height : { 200., 240., 280., 350., 420., 480., 720. }) {
            const RectF panel(21., 43., width, height);
            const auto g = exportDialogGeometry(panel);
            for (const RectF& r : { g.partsHeader, g.parts, g.selectAll, g.clearSelection,
                                   g.settingsHeader, g.settings, g.cancel, g.submit }) {
                assert(r.isValid() && panel.contains(r));
            }
            const std::array fields { g.partsHeader, g.parts, g.selectAll, g.clearSelection,
                                      g.settingsHeader, g.settings, g.cancel, g.submit };
            for (size_t i = 0; i < fields.size(); ++i)
                for (size_t j = i + 1; j < fields.size(); ++j)
                    assert(!fields[i].intersected(fields[j]).isValid());
            assert(g.submit.height() >= 30 && g.selectAll.height() >= 30);
            assert(panel.contains(g.partsGroup)&&panel.contains(g.settingsGroup));
            assert(!g.partsGroup.intersected(g.settingsGroup).isValid());
            assert(!g.settingsGroup.intersected(g.cancel).isValid()&&!g.settingsGroup.intersected(g.submit).isValid());
            assert(g.partsGroup.contains(g.parts)&&g.partsGroup.contains(g.selectAll)&&g.partsGroup.contains(g.clearSelection));
            assert(g.settingsGroup.contains(g.settings)&&g.settingsGroup.contains(g.settingsHeader));
            if(width>=700.&&height>=350.) {
                assert(g.partsHeader.left()-panel.left()==12.);
                assert(g.settingsHeader.left()-g.partsHeader.right()==18.);
                assert(g.partsHeader.bottom()+6.==g.parts.top());
            }
            for (const auto& viewport : {g.settings, g.parts}) {
                const double contentHeight = viewport.height() * 2.;
                const auto bar = listScrollGeometry(viewport,contentHeight,0.);
                assert(bar.valid());
                const auto row = listScrollContent(viewport,contentHeight).adjusted(0.,0.,-4.,0.);
                assert(row.right() + 4. <= bar.hit.left() + .001);
                assert(!row.intersected(bar.thumb).isValid());
                assert(!row.intersected(bar.hit).isValid());
            }
            if (width >= 540. || height < 300.) assert(g.partsHeader.top() == g.settingsHeader.top());
            else assert(g.settingsHeader.top() > g.clearSelection.bottom());
            const RectF screen(0.,0.,panel.right()+21.,panel.bottom()+43.);
            for(double fraction:{0.,.5,1.}) {
                const RectF anchor(g.settings.left(),g.settings.top()+fraction*std::max(0.,g.settings.height()-30.),
                                   g.settings.width(),std::min(30.,g.settings.height()));
                for(size_t count:{3u,11u,15u}) {
                    const auto popup=exportPopupGeometry(screen,anchor,count);
                    assert(popup.isValid()&&screen.contains(popup));
                    assert(popup.height()>=exportPopupRowHeight+2.*exportPopupPadding);
                    const auto total=exportPopupContentHeight(count);
                    for(size_t focus:{size_t(0),count/2,count-1}) {
                        const auto scroll=exportPopupReveal(count,focus,0.,popup.height());
                        const auto row=popup.top()+exportPopupPadding+focus*exportPopupRowHeight-scroll;
                        assert(row>=popup.top()-1e-6&&row+exportPopupRowHeight<=popup.bottom()+1e-6);
                    }
                    if(total>popup.height()) {
                        const auto rail=listScrollGeometry(popup,total,0.);
                        assert(rail.valid());
                        assert(listScrollContent(popup,total).right()<=rail.hit.left()+.001);
                    }
                }
            }
        }
    }
}

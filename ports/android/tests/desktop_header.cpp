// SPDX-License-Identifier: GPL-3.0-only
#include "../app/desktop_header_layout.h"
#include "../app/compact_toolbar_layout.h"
#include "../app/horizontal_overflow_fade.h"
#include "../app/score_controls_layout.h"
#include "../app/menu_accessory_layout.h"
#include "../app/history_step_style.h"
#include <cassert>
#include <iostream>
using namespace muse::android;
int main()
{
    for (double width : { 260., 320., 400., 600., 800., 1024., 1280., 1920. }) {
        for (double nav : { 185., 205., 246. }) {
            for (double group : { 152., 184., 230. }) {
                const auto result = desktopHeaderLayout(width, nav, group);
                assert(result.groupLeft >= nav - .001);
                if (result.full) {
                    assert(result.groupLeft + desktopOverviewWidth + group <= width - 5.99);
                    assert(result.playbackLeft >= nav && result.playbackLeft + (result.playbackInline?desktopPlaybackWidth:68.) <= result.groupLeft - 7.99);
                } else {
                    assert(result.compactCount >= 0 && result.compactCount <= desktopCompactButtonCount);
                    assert(result.groupLeft + result.compactCount * desktopHeaderButtonWidth <= std::max(nav,width-6.)+.001);
                }
            }
        }
    }
    // Main menu uses the same nominal font size as the navigation tabs.
    // Compact screens uniformly scale measured translated labels and leave
    // the settings button's area clear.
    static_assert(desktopMenuFontSize == 14.);
    for (const double nominal : {420., 585., 700.}) {
        for (const double width : {260., 480., 650., 800., 1280.}) {
            const double scale = desktopMenuScale(width, nominal);
            assert(scale > 0. && scale <= 1.);
            assert(nominal * scale <= width - desktopMenuSettingsReserve + .001);
            if (width >= nominal + desktopMenuSettingsReserve) assert(scale == 1.);
        }
    }
    // Only the transport grip disappeared; the shared score-control grip remains.
    static_assert(panelDockGripWidth == 28. && panelTouchGripSize == 44.);
    const auto header = desktopHeaderLayout(1280, 210, 164);
    assert(header.full && header.groupLeft >= header.playbackLeft + desktopPlaybackWidth + 8.);
    for (double width : {90.,140.,200.,260.,320.,400.,520.,800.,1280.,1920.}) {
        const double nav = desktopNavigationTabLimit(width, 3) * 3 + 8.;
        const auto layout = desktopHeaderLayout(width, nav, 230.);
        assert(layout.groupLeft >= nav && (layout.full || layout.compactCount >= 1));
    }
    assert(!startsHeaderPlaybackDrag(0., 13., true));
    assert(!startsHeaderPlaybackDrag(20., 15., true));
    assert(startsHeaderPlaybackDrag(1., 14., true));
    assert(startsHeaderPlaybackDrag(5., 0., false));
    assert(!startsHeaderPlaybackDrag(3., 3., false));
    static_assert(desktopCompactButtonCount == 5);
    // At intermediate widths when all compact controls fit, Save has no slot.
    assert(desktopHeaderLayout(470, 230, 164).compactCount == 5);
    assert(desktopHeaderLayout(1280, 210, 164).full);
    assert(!desktopHeaderLayout(320, 210, 164).full);
    // Both wide and compact variants offer the upper-right docking target,
    // with an expanded finger band and no generic left/bottom destinations.
    for (double width : {90.,140.,200.,260.,320.,400.,520.,800.,1280.,1920.}) {
        const double nav = desktopNavigationTabLimit(width, 3) * 3 + 8.;
        const auto bar = desktopHeaderLayout(width, nav, 230.);
        const auto dock = playbackHeaderDockTarget(bar, width, 24., 58.);
        assert(dock.valid() && dock.left >= 0. && dock.right <= width);
        const double x = (dock.left + dock.right) / 2.;
        assert(dock.accepts(x, 41.) && dock.accepts(x, 78.));
        assert(!dock.accepts(x, 84.) && !dock.accepts(x, 0.));
        assert(!dock.accepts(dock.left - 13., 41.));
        if (bar.full) assert(dock.left == bar.playbackLeft);
    }
    for (double width:{90.,150.,200.,260.,320.,400.,520.,800.,1280.,1920.}) {
        const auto transport=layoutDockedPlayback(width);
        assert(transport.height>=dockedPlaybackRow);
        for(size_t i=0;i<transport.cells.size();++i) {
            const auto a=transport.cells[i];
            if(i==size_t(DockedPlaybackItem::Mixer)) { assert(a.width==0.); continue; }
            assert(a.width>0.&&a.height==dockedPlaybackRow);
            assert(a.x>=0.&&a.x+a.width<=width+.01);
            assert(a.y>=0.&&a.y+a.height<=transport.height+.01);
            for(size_t j=0;j<i;++j) {
                const auto b=transport.cells[j];
                if(b.width<=0.)continue;
                assert(a.x>=b.x+b.width||b.x>=a.x+a.width||a.y>=b.y+b.height||b.y>=a.y+a.height);
            }
        }
        if(width>=dockedPlaybackNaturalWidth())assert(transport.height==dockedPlaybackRow);
        const auto bar=desktopHeaderLayout(width,desktopNavigationTabLimit(width,3)*3+8.,200.);
        const auto extra=bar.playbackInline?0.:layoutDockedPlayback(width-6.).height+2.;
        const auto dock=dockedPlaybackHeaderTarget(bar,width,30.,66.,extra);
        const auto detached=detachedPlaybackHeaderTarget(bar,width,30.,66.);
        assert(detached.valid()&&detached.top==30.&&detached.bottom==66.);
        assert(detached.accepts((detached.left+detached.right)*.5,50.));
        assert(!detached.accepts((detached.left+detached.right)*.5,91.));
        assert(dock.valid());
        assert(dock.accepts((dock.left+dock.right)*.5,(dock.top+dock.bottom)*.5));
        assert(!dock.accepts((dock.left+dock.right)*.5,dock.bottom+25.));
        if(!bar.playbackInline) assert(dock.top==66.&&dock.bottom==66.+extra&&dock.right==width);
    }
    const auto compact = playbackHeaderDockTarget(desktopHeaderLayout(90., 90., 230.), 90., 24., 58.);
    assert(compact.valid());
    assert(!playbackHeaderDockTarget({}, 0., 24., 58.).valid());
    static_assert(panelDestination(Panel::Playback, DockEdge::Top) == DockEdge::None);
    static_assert(panelDestination(Panel::Playback, DockEdge::Bottom) == DockEdge::None);
    static_assert(panelDestination(Panel::Playback, DockEdge::Left) == DockEdge::None);
    static_assert(playbackHeaderVisible(true,false));
    static_assert(!playbackHeaderVisible(true,true));
    static_assert(!playbackHeaderVisible(false,false));
    static_assert(dockedPlaybackWidths[size_t(DockedPlaybackItem::Grip)]==panelTouchGripSize);
    static_assert(compactPlaybackWidths[size_t(DockedPlaybackItem::Grip)]==panelTouchGripSize);
    // Hiding transport gives the space back without hiding undo/redo.
    const auto shown = desktopHeaderLayout(1280.,210.,164.,true);
    const auto hidden = desktopHeaderLayout(1280.,210.,164.,false);
    assert(hidden.full && hidden.groupLeft == shown.groupLeft && hidden.playbackLeft > shown.playbackLeft);
    assert(hidden.playbackLeft + 68. <= 1274.001);
    assert(desktopHeaderLayout(470.,230.,164.,false).compactCount <= 5);
    for(double width:{90.,150.,200.,260.,320.,500.,800.,1280.,1920.}) {
        for(double count:{3.,6.,9.,10.}) {
            const double content=3.*70.+compactToolbarGroupWidth+2.*compactToolbarCell+44.+count*scoreControlCell+dockedPlaybackNaturalWidth(true);
            const auto start=compactToolbarLayout(width,content,-10.);
            const auto end=compactToolbarLayout(width,content,1e9);
            assert(start.scroll==0.&&end.scroll==end.overflow);
            assert(start.viewportWidth==width);
            assert(end.contentWidth-end.scroll<=end.viewportWidth+.001);
            const auto initialFade=horizontalOverflowFade(start.viewportWidth,start.contentWidth,start.scroll);
            const auto finalFade=horizontalOverflowFade(end.viewportWidth,end.contentWidth,end.scroll);
            assert(initialFade.left==0.&&finalFade.right==0.);
            if(end.overflow>0.) {
                assert(initialFade.width>0.&&initialFade.right>0.&&finalFade.left>0.);
                const auto middleFade=horizontalOverflowFade(width,content,end.overflow/2.);
                assert(middleFade.left>0.&&middleFade.right>0.);
            } else assert(initialFade.width==0.&&initialFade.right==0.&&finalFade.left==0.);
            std::vector<double> labels(size_t(count),75.);
            auto controls=scoreControlsLayout(count*scoreControlCell,34.,labels,false);
            assert(!controls.labelled&&controls.height==34.&&controls.slots.size()==size_t(count));
        }
    }
    const auto shade=horizontalOverflowFade(800.,1000.,0.);
    assert(shade.width==42.&&shade.left==0.&&shade.right==1.);
    assert(horizontalOverflowDissolveAlpha(1.,0.)==255);
    assert(horizontalOverflowDissolveAlpha(1.,1.)==0&&horizontalOverflowDissolveAlpha(0.,0.)==0);
    for(int i=1;i<=100;++i)
        assert(horizontalOverflowDissolveAlpha(1.,i/100.)<=horizontalOverflowDissolveAlpha(1.,(i-1)/100.));
    const auto compactPlayer=layoutDockedPlayback(dockedPlaybackNaturalWidth(true),true);
    assert(compactPlayer.height==34.);
    for(size_t i=0;i<compactPlayer.cells.size();++i) {
        const auto& item=compactPlayer.cells[i];
        if(i==size_t(DockedPlaybackItem::Mixer)) assert(item.width==0.&&item.height==0.);
        else assert(item.height==34.&&item.width>=34.);
    }
    // Both fixed toolbar modes use identical slot sizes and no spacing gaps.
    // The reserved widths are invariant across playback ticks and reduce the
    // old 638/550 dp toolbar widths while preserving all icon hit targets.
    static_assert(dockedPlaybackNaturalWidth()==508.);
    static_assert(size_t(DockedPlaybackItem::Grip)==0);
    static_assert(dockedPlaybackNaturalWidth(true)==508.);
    for(const bool compactMode:{false,true}) {
        const auto packed=layoutDockedPlayback(dockedPlaybackNaturalWidth(compactMode),compactMode);
        double x=0.;
        for(size_t i=0;i<packed.cells.size();++i) {
            const auto cell=packed.cells[i];
            if(i==size_t(DockedPlaybackItem::Mixer))continue;
            assert(cell.x==x&&cell.y==0.&&cell.width>=34.&&cell.height==34.);
            x+=cell.width;
        }
        assert(x==dockedPlaybackNaturalWidth(compactMode));
    }
    assert(compactToolbarGroupWidth == 3.*compactToolbarCell);
    // A row like Switch score has both Ctrl+Tab and a submenu arrow.
    // These are separate painted regions even when the menu is clipped narrow.
    for (double available : { 0., 8., 20., 45., 100., 500. }) {
        const auto both = menuAccessories(64., true, available);
        assert(both.width() <= available + .001);
        assert(both.shortcutRight(100.) <= 100. - both.arrowWidth);
        if (available >= 81.) assert(both.shortcutWidth == 64. && both.gap == 8. && both.arrowWidth == 9.);
    }
    const auto keyOnly = menuAccessories(64., false, 200.);
    assert(keyOnly.width() == 64. && keyOnly.shortcutRight(100.) == 100.);
    const auto arrowOnly = menuAccessories(0., true, 200.);
    assert(arrowOnly.width() == 9. && arrowOnly.shortcutWidth == 0.);
    static_assert(historyStepStyle(0,0) == HistoryStepStyle::Current);
    static_assert(historyStepStyle(0,3) == HistoryStepStyle::Applied);
    static_assert(historyStepStyle(1,3) == HistoryStepStyle::Applied);
    static_assert(historyStepStyle(3,3) == HistoryStepStyle::Current);
    static_assert(historyStepStyle(4,3) == HistoryStepStyle::Undone);
    static_assert(historyStepStyle(4,4) == HistoryStepStyle::Current);
    std::cout << "Desktop header: translated navigation, wide desktop groups and compact non-overlapping slots passed\n";
}

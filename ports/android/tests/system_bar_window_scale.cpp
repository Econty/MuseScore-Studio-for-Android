// SPDX-License-Identifier: GPL-3.0-only
#include "../app/dialog_window.h"
#include <cassert>
using namespace muse;using namespace muse::android;
static bool equal(const PanelPlacements& a,const PanelPlacements& b){
    for(size_t i=0;i<a.size();++i){const auto& x=a[i];const auto& y=b[i];
        if(x.open!=y.open||x.edge!=y.edge||x.x!=y.x||x.y!=y.y||x.width!=y.width||x.height!=y.height||x.layer!=y.layer||x.absolute!=y.absolute)return false;
    }return true;
}
int main(){
    const RectF stage(0,100,1200,700);
    const auto floating=Panel::Properties;
    PanelPlacements layouts{};
    layouts[panelIndex(floating)]={true,DockEdge::None,-60.,180.,300.,320.,3,true};
    layouts[panelIndex(Panel::Palettes)]={true,DockEdge::Left,0.,0.,240.,0.,1};
    for(bool reduced:{false,true}){
        PanelDeck deck;deck.setReducedMotion(reduced);deck.setStage(stage);deck.restore(layouts);
        const auto initial=deck.bounds(floating);const auto before=deck.layout();
        for(const auto scale:{SizeF(.95,1.),SizeF(.8,1.),SizeF(.9,.8),SizeF(1.,1.)}){
            deck.setTransientScale(scale);
            deck.setStage(RectF(stage.left(),stage.top(),stage.width()*scale.width(),stage.height()*scale.height()));
            assert(deck.bounds(floating)==initial.scaled(scale));
            assert(equal(deck.layout(),before));
            assert(deck.bounds(Panel::Palettes).width()==240.);
        }
        assert(deck.bounds(floating)==initial);
        deck.setTransientScale(SizeF(.8,.9));deck.setStage(RectF(0,100,960,630));
        const auto title=deck.bounds(floating).topLeft()+PointF(125,16);
        deck.begin(floating,title,false,10.);deck.update(title+PointF(80.,45.),20.);deck.finish(title+PointF(80.,45.),30.,false);
        const auto edited=deck.bounds(floating);
        deck.setTransientScale(SizeF(1.,1.));deck.setStage(stage);
        assert(deck.bounds(floating)==edited.scaled(SizeF(1.25,1./.9)));
    }
    // Relative initial geometry must restore exactly without converting the
    // stored placement or accumulating scale across repeated show/hide.
    PanelDeck relative;relative.setStage(stage);
    layouts[panelIndex(floating)]={true,DockEdge::None,.35,.45,300.,320.,3,false};
    relative.restore(layouts);const auto original=relative.bounds(floating);
    for(int repeat=0;repeat<10;++repeat){
        relative.setTransientScale(SizeF(.83,.91));relative.setStage(RectF(0,100,996,637));
        assert(relative.bounds(floating)==original.scaled(SizeF(.83,.91)));
        relative.setTransientScale(SizeF(1.,1.));relative.setStage(stage);
        assert(relative.bounds(floating)==original&&equal(relative.layout(),layouts));
    }
    DialogWindow dialog({200,100});
    const auto initial=dialog.layout(stage,{500,300},0.,true);
    dialog.setTransientScale(SizeF(.8,.9));
    assert(dialog.layout(RectF(0,100,960,630),{400,270},20.,true)==initial.scaled(SizeF(.8,.9)));
    dialog.setTransientScale(SizeF(1.,1.));
    assert(dialog.layout(stage,{500,300},40.,true)==initial);
}

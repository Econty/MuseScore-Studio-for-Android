// SPDX-License-Identifier: GPL-3.0-only
#include "../app/home_gallery_motion.h"
#include "../app/home_gallery_layout.h"
#include "../app/learning_grid.h"
#include "../app/home_gallery_selection.h"
#include <cassert>
#include <iostream>
using namespace muse::android;
static bool eq(double a,double b){return std::abs(a-b)<1e-8;}
int main(){
    const GalleryMotionRect a{20,30,120,200},b{165,30,120,200},dest{400,210,120,200};
    double last=0.;for(int i=0;i<=135;++i){const auto t=galleryLiftAmount(i,false);assert(t>=last);last=t;
        const auto x=galleryLiftedBounds(a,40,50,300,100,t), y=galleryLiftedBounds(b,40,50,300,100,t);
        assert(eq(x.x+20*galleryLiftScale(t),300)&&eq(x.y+20*galleryLiftScale(t),100));
        assert(eq(y.x-x.x,145*galleryLiftScale(t)));assert(x.w<=120*1.045+1e-8);}
    assert(eq(last,1.)); const auto held=galleryLiftedBounds(a,40,50,300,100,1.);
    for(int i=0;i<=210;++i){const auto t=gallerySettleAmount(i,false);const auto r=gallerySettledBounds(held,dest,t);assert(r.w>=120.&&r.w<=held.w+1e-8);if(i==210)assert(eq(r.x,dest.x)&&eq(r.y,dest.y)&&eq(r.w,dest.w)&&eq(r.h,dest.h));}
    // Staggered gather, bounded overlapping deck and frame-independent lag.
    assert(galleryGatherAmount(20,0,false)>0.&&galleryGatherAmount(20,1,false)==0.);
    assert(galleryGatherAmount(145,1,false)>0.&&galleryGatherAmount(145,2,false)==0.);
    assert(galleryGatherAmount(galleryGatherDuration,5,false)==1.&&galleryGatherAmount(galleryGatherDuration,127,false)==1.);
    const auto anchor=galleryLiftedBounds(a,40,50,300,100,1.);
    const auto back1=galleryDeckTarget(anchor,1),back5=galleryDeckTarget(anchor,5),back127=galleryDeckTarget(anchor,127);
    assert(back1.x>anchor.x&&back5.x>back1.x&&back5.x<anchor.x+anchor.w*.4);
    assert(eq(back5.x,back127.x)&&eq(back5.y,back127.y)&&eq(back5.w,back127.w));
    assert(eq(back1.w,anchor.w)&&eq(back1.h,anchor.h)&&eq(back5.w,anchor.w)&&eq(back5.h,anchor.h));
    assert(!galleryDeckPaintCard(127,1.,false)&&galleryDeckPaintCard(127,.9,false)&&galleryDeckPaintCard(127,1.,true));
    assert(!galleryDeckDetailedCard(127,false,0.)&&galleryDeckDetailedCard(127,true,.5));
    const auto initial=gallerySettledBounds(b,back1,galleryGatherAmount(0,1,false));
    assert(eq(initial.x,b.x)&&eq(initial.y,b.y)&&eq(initial.w,b.w)&&eq(initial.h,b.h));
    const auto gathered=gallerySettledBounds(b,back1,galleryGatherAmount(galleryGatherDuration,1,false));
    assert(eq(gathered.x,back1.x)&&eq(gathered.y,back1.y)&&eq(gathered.w,back1.w));
    double slow=0.,fast=0.;for(int i=0;i<4;++i)slow=galleryDeckFollow(slow,300,30,5,false);
    for(int i=0;i<12;++i)fast=galleryDeckFollow(fast,300,10,5,false);
    assert(eq(slow,fast)&&fast>0.&&fast<300.);
    assert(galleryDeckFollow(0,300,30,1,false)>galleryDeckFollow(0,300,30,5,false));
    assert(galleryDeckFollow(0,300,0,0,false)==300.);
    for(int i=0;i<100;++i)slow=galleryDeckFollow(slow,300,16,5,false);
    assert(slow==300.);
    assert(galleryFanAmount(20,0,false)>0.&&galleryFanAmount(20,1,false)==0.);
    assert(galleryDeckEase(1.,480.)<1e-6&&galleryDeckEase(479.,480.)>1.-1e-6);
    for(unsigned rank=0;rank<128;++rank){
        const auto start=galleryDeckTarget(anchor,rank);
        const auto drop=gallerySettledBounds(start,dest,galleryFanAmount(galleryFanDuration,rank,false));
        const auto cancel=gallerySettledBounds(start,b,galleryFanAmount(galleryFanDuration,rank,false));
        assert(eq(drop.x,dest.x)&&eq(drop.w,dest.w)&&eq(cancel.y,b.y)&&eq(cancel.h,b.h));
        const auto interrupted=gallerySettledBounds(start,dest,galleryFanAmount(135,rank,false));
        const auto regrab=gallerySettledBounds(interrupted,start,galleryGatherAmount(0,rank,false));
        assert(eq(regrab.x,interrupted.x)&&eq(regrab.y,interrupted.y)&&eq(regrab.w,interrupted.w)&&eq(regrab.h,interrupted.h));
    }
    assert(galleryGatherAmount(0,127,true)==1.&&galleryFanAmount(0,127,true)==1.&&galleryDeckFollow(0,300,0,5,true)==300.);
    // Multi-selection: exact finger-centred paper at 100% original size,
    // no caption backdrop at rest; smooth reappearance on drop/cancel.
    const double normalW=140.;const auto normalShape=scoreGalleryCard(normalW,scoreGalleryCardHeight(normalW));
    const GalleryMotionRect normal{20.,30.,normalShape.width,normalShape.height};
    const GalleryMotionRect paper{normalShape.padding,normalShape.padding,normalShape.pageWidth,normalShape.pageHeight};
    const auto compact=galleryCompactAnchor(normal,paper.y+paper.h/2.,300.,160.);
    assert(eq(compact.w/normal.w,1.)&&eq(compact.h/normal.h,1.));
    assert(eq(compact.x+(paper.x+paper.w/2.),300.)&&eq(compact.y+(paper.y+paper.h/2.),160.));
    const auto fullSurface=galleryCompactSurface({0.,0.,normal.w,normal.h},paper,0.);
    const auto sheetSurface=galleryCompactSurface({0.,0.,normal.w,normal.h},paper,1.);
    assert(eq(fullSurface.w,normal.w)&&eq(fullSurface.h,normal.h));
    assert(eq(sheetSurface.w,paper.w+4.)&&eq(sheetSurface.h,paper.h+4.)&&sheetSurface.y+sheetSurface.h<normalShape.titleY);
    assert(eq(paper.h/paper.w,297./210.));
    assert(galleryCaptionOpacity(0.)==1.&&galleryCaptionOpacity(1.)==0.);
    double oldOpacity=1.;for(int t=0;t<=int(galleryGatherDuration);++t){const double p=galleryGatherAmount(t,2,false);const auto c=galleryCompactAmount(0.,p,true);
        const double opacity=galleryCaptionOpacity(c);assert(opacity<=oldOpacity+1e-8);oldOpacity=opacity;}
    for(unsigned rank=0;rank<128;++rank){const auto t=galleryFanAmount(130,rank,false);const auto partial=gallerySettledBounds(compact,normal,t);
        const double c=1.-t;assert(eq(galleryCompactAmount(c,0.,true),c));
        const auto regrab=gallerySettledBounds(partial,compact,0.);assert(eq(regrab.x,partial.x)&&eq(regrab.w,partial.w));
        assert(eq(galleryCompactAmount(c,1.,true),1.)&&galleryCaptionOpacity(1.-galleryFanAmount(galleryFanDuration,rank,false))==1.);}
    assert(galleryCompactAmount(0.,galleryGatherAmount(0,4,true),true)==1.&&galleryCaptionOpacity(1.-galleryFanAmount(0,4,true))==1.);
    // True sequential follower chain: each rank sees the preceding rank,
    // frame-independent response to the same pointer samples.
    GalleryDeckChain fine,coarse;fine.reset({0,0});coarse.reset({0,0});
    for(int i=0;i<12;++i)galleryAdvanceChain(fine,{30,15},10,false);
    for(int i=0;i<4;++i)galleryAdvanceChain(coarse,{30,15},30,false);
    for(unsigned rank=0;rank<=galleryDeckMaxDepth;++rank){
        assert(eq(fine.position[rank].x,coarse.position[rank].x)&&eq(fine.position[rank].y,coarse.position[rank].y));
        if(rank>0)assert(fine.position[rank].x<fine.position[rank-1].x);
    }
    // Full-sized paper remains full-sized through every gather/fan step.
    // The requested visible tail is not the old clipped 44/124dp stack.
    assert(eq(galleryGatherDurationForRank(3),795.)&&eq(galleryFanDurationForRank(3),765.));
    for(unsigned rank=0;rank<=galleryDeckMaxDepth;++rank){
        for(int ms=0;ms<=int(galleryGatherDuration);ms+=5){
            const auto pose=gallerySettledBounds(normal,galleryDeckTarget(compact,rank),galleryGatherAmount(ms,rank,false));
            assert(eq(pose.w,normal.w)&&eq(pose.h,normal.h));
        }
        for(int ms=0;ms<=int(galleryFanDuration);ms+=5){
            const auto pose=gallerySettledBounds(galleryDeckTarget(compact,rank),normal,galleryFanAmount(ms,rank,false));
            assert(eq(pose.w,normal.w)&&eq(pose.h,normal.h));
        }
    }
    GalleryDeckChain moving;moving.reset({0,0});
    galleryAdvanceChain(moving,{20,10},0,false);
    assert(eq(moving.position[0].x,20.)&&eq(moving.position[1].x,0.)&&eq(moving.position[2].x,0.));
    for(int i=1;i<=80;++i)galleryAdvanceChain(moving,{double(i*10),10.},16.,false);
    assert(moving.position[0].x-moving.position[3].x>190.);
    assert(moving.position[0].x-moving.position[5].x>260.);
    auto turned=fine;galleryAdvanceChain(turned,{30,-60},16,false);
    assert(turned.position[0].x==30.&&turned.position[0].y==-60.&&turned.angle[0]==0.);
    assert(turned.position[1].y<turned.position[2].y);
    for(int i=0;i<50;++i){const GalleryDeckPoint pointer{i%2?500.:-500.,i%3?250.:-300.};galleryAdvanceChain(turned,pointer,16,false);
        for(unsigned rank=1;rank<=galleryDeckMaxDepth;++rank){
            const auto q=turned.position[rank],prev=turned.position[rank-1];
            assert(std::hypot(q.x-pointer.x,q.y-pointer.y)<=320.+1e-8&&std::hypot(q.x-prev.x,q.y-prev.y)<=104.+1e-8);
            assert(std::abs(turned.angle[rank])<=8.);}
    }
    for(int i=0;i<200;++i)galleryAdvanceChain(turned,{10,20},16,false);
    for(unsigned rank=0;rank<=galleryDeckMaxDepth;++rank){assert(eq(turned.position[rank].x,10.)&&eq(turned.position[rank].y,20.));assert(eq(turned.angle[rank],galleryDeckRestTilt(rank)));}
    const double interruptedTilt=turned.angle[3]*(1.-galleryFanAmount(135,3,false));
    assert(eq(interruptedTilt+(0.-interruptedTilt)*galleryGatherAmount(0,0,false),interruptedTilt));
    assert(eq(turned.angle[3]*(1.-galleryFanAmount(galleryFanDuration,3,false)),0.));
    galleryAdvanceChain(turned,{999.,111.},0,true);
    for(unsigned rank=0;rank<=galleryDeckMaxDepth;++rank){assert(turned.position[rank].x==999.&&turned.position[rank].y==111.&&turned.angle[rank]==0.);}
    assert(galleryLiftAmount(200,true)==0.&&gallerySettleAmount(0,true)==1.&&galleryNeighborAmount(0,true)==1.);
    // Edge scroll is independent of lift/settle; reduced mode can scroll at
    // either end while a finger is stationary and stops at the real bounds.
    assert(galleryEdgeScrollDirection(0,400,10,100,200)==-1);
    assert(galleryEdgeScrollDirection(0,400,390,100,200)==1);
    assert(galleryEdgeScrollDirection(0,400,10,0,200)==0);
    assert(galleryEdgeScrollDirection(0,400,390,200,200)==0);
    assert(galleryEdgeScrollDirection(0,400,200,100,200)==0);
    assert(galleryHoldAction(true)==GalleryHoldAction::Reorder&&galleryHoldAction(false)==GalleryHoldAction::SelectRange);
    const GalleryIds order{"A","B","C","D","E"}; HomeGallerySelection selection;selection.begin("B");selection.begin("D");
    assert(galleryHoldAction(selection.has("B"))==GalleryHoldAction::Reorder);
    auto moved=moveGallerySelection(order,selection.ids(),"E",true);assert((moved==GalleryIds{"A","C","E","B","D"}));assert(selection.has("B")&&selection.has("D"));
    selection.toggle("B");assert(!selection.has("B"));assert(selection.beginSweep(order,"A"));assert(selection.sweepTo(order,"C"));assert(selection.has("A")&&selection.has("B")&&selection.has("C")&&selection.has("D"));selection.endSweep(true);selection.clear();assert(!selection.active());
    for(bool compact:{false,true}){
        const auto learn=gallerySpacing(compact),score=scoreGallerySpacing(compact),list=galleryListSpacing(compact);
        const double g=compact?20.:24.;
        constexpr double margin=16.;
        assert(scoreGalleryPaperPadding==4.&&score.inset+scoreGalleryPaperPadding==margin);
        assert(score.columnGap+2.*scoreGalleryPaperPadding==g);
        assert(learn.inset==margin&&learn.columnGap==g&&learn.rowGap==g);
        assert(score.rowGap+2.*scoreGalleryPaperPadding==g);
        assert(list.inset==8.&&list.rowGap==5.);
        for(int w=80;w<2400;++w){
            const double full=w+2.*learn.inset;
            for(bool scrollbarVisible:{false,true}){
                // The overlay rail uses 15dp of the existing margin whether
                // visible or not; thumbnail width must not jump on overflow.
                constexpr double railHit=15.;
                const double gutter=scrollbarVisible?railHit:0.;
                assert(score.inset+scoreGalleryPaperPadding>=gutter&&learn.inset>=gutter);
                // The 5dp painted thumb + 6dp edge stay entirely outside the
                // selection surface; only the invisible hit rail may overlap pad.
                assert(score.inset>=11.);
                const auto a=scoreGalleryGrid(galleryContentWidth(full,score,0.),compact);
                const auto b=learningGrid(galleryContentWidth(full,learn,0.),compact);
                const auto card=scoreGalleryCard(a.tile,scoreGalleryCardHeight(a.tile));
                assert(card.padding==4.&&eq(card.width,a.tile)&&eq(card.pageHeight/card.pageWidth,297./210.));
                // Lift and settle render with one uniform scale; A4 survives.
                for(double scale:{.3,1.,1.045,1.5})assert(eq((card.pageHeight*scale)/(card.pageWidth*scale),297./210.));
                const double firstPaperLeft=score.inset+card.padding;
                const double lastPaperRight=score.inset+(a.columns-1)*(a.tile+a.gap)+card.padding+card.pageWidth;
                assert(eq(firstPaperLeft,margin)&&eq(full-lastPaperRight,margin));
                assert(eq(learn.inset,margin)&&eq(full-(learn.inset+(b.columns-1)*(b.tile+b.gap)+b.tile),margin));
                if(a.columns>1){const double nextPaperLeft=score.inset+a.tile+a.gap+card.padding;
                    assert(eq(nextPaperLeft-(firstPaperLeft+card.pageWidth),g));}
                if(b.columns>1)assert(eq((learn.inset+b.tile+b.gap)-(learn.inset+b.tile),g));
                const double paperTop=score.inset+card.padding,dateBottom=score.inset+card.dateY+18.;
                const double nextPaperTop=score.inset+card.height+score.rowGap+card.padding;
                assert(eq(paperTop,margin)&&eq(nextPaperTop-dateBottom,g));
                const double videoHeight=b.tile*9./16.,authorBottom=learn.inset+videoHeight+learningCaptionHeight;
                const double nextVideoTop=learn.inset+videoHeight+learningCaptionHeight+learn.rowGap;
                assert(eq(nextVideoTop-authorBottom,g));
                for(int rows=1;rows<20;++rows){
                    const double lastDateBottom=score.inset+(rows-1)*(card.height+score.rowGap)+card.dateY+18.;
                    assert(eq(score.contentHeight(rows,card.height)-lastDateBottom,margin));
                    const double finalAuthorBottom=learn.inset+(rows-1)*(videoHeight+learningCaptionHeight+learn.rowGap)+videoHeight+learningCaptionHeight;
                    assert(eq(learn.contentHeight(rows,videoHeight+learningCaptionHeight)-finalAuthorBottom,margin));
                }
            }
        }
    }
    std::cout<<"Home drag lift, pointer anchoring, group order, settle/reduced motion and shared gallery spacing PASS\n";
}

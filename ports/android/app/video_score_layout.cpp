// SPDX-License-Identifier: GPL-3.0-only
// Qt-free adaptation of MuseScore Studio 4.7.8 VideoWriter::prepareScore.
// Called on an independent score snapshot: no live score or undo state changes.
#include "score_session.h"
#include <algorithm>
#include <cmath>
#include "engraving/dom/masterscore.h"
#include "engraving/dom/page.h"
#include "engraving/dom/score.h"

namespace muse::android {
using namespace mu::engraving;
bool ScoreSession::prepareVideoLayout(int width,int height,bool reflow)
{
    if(!m_score||width<=0||height<=0)return false;
    m_score->setLayoutMode(LayoutMode::PAGE);
    m_score->setShowFrames(false);
    m_score->setShowInvisible(false);
    m_score->setShowPageborders(false);
    m_score->setShowUnprintable(false);
    if(reflow){
        m_score->setShowInstrumentNames(false);
        m_score->setShowVBox(false);
    }
    m_score->doLayout();
    if(m_score->pages().empty())return false;
    if(reflow){
        auto& style=m_score->style();
        double dpi=300.;
        if(m_score->nstaves()>3){
            const auto* page=m_score->pages().front();
            const auto contentHeight=page->height()-style.styleD(Sid::pageOddTopMargin)*INCH-style.styleD(Sid::pageOddBottomMargin)*INCH;
            if(contentHeight>0.)dpi=height/(contentHeight+200.)*DPI;
        }
        dpi=std::max(40.,dpi);
        style.set(Sid::pageHeight,height/dpi);
        style.set(Sid::pageWidth,width/dpi);
        // Keep adequate horizontal space even for a custom page with wide margins.
        const double maxMargin=width/dpi*.15;
        const double left=std::clamp(style.styleD(Sid::pageOddLeftMargin),0.,maxMargin);
        const double right=std::clamp(style.styleD(Sid::pageEvenLeftMargin),0.,maxMargin);
        style.set(Sid::pageOddLeftMargin,left);
        style.set(Sid::pageEvenLeftMargin,left);
        style.set(Sid::pagePrintableWidth,width/dpi-left-right);
        style.set(Sid::pageEvenTopMargin,0.);
        style.set(Sid::pageEvenBottomMargin,0.);
        style.set(Sid::pageOddTopMargin,0.);
        style.set(Sid::pageOddBottomMargin,0.);
        style.set(Sid::pageTwosided,false);
        style.set(Sid::showHeader,false);
        style.set(Sid::showFooter,false);
        style.set(Sid::minSystemDistance,Spatium(10));
        style.set(Sid::maxSystemDistance,Spatium(10));
        style.set(Sid::staffLowerBorder,Spatium(5));
        style.set(Sid::staffUpperBorder,Spatium(7));
        m_score->setLayoutAll();
        m_score->doLayout();
    }
    setPlaybackRepeats(true);
    setPlaybackTempo(100);
    setPlaybackChordSymbols(true);
    // Rebuild repeat/timing mapping so cursor follows the same expanded score.
    (void)playbackEventsForAudioExport();
    ++m_paintRevision;
    return !m_score->pages().empty();
}
}

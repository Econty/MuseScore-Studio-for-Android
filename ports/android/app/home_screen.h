// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "editor_controls.h"
#include <map>
#include <chrono>
#include <jni.h>
#include "recent_scores.h"
#include "home_gallery_motion.h"

namespace muse::android {
class HomeScreen
{
public:
    enum class Tab { Recent, Library, Help, Cloud };
    void show(Tab tab);
    const String& libraryQuery() const { return m_libraryQuery; }
    void setLibraryQuery(const String& query);
    void toggleLibraryOrder();
    bool selecting() const { return m_selection.active(); }
    bool selected(std::string_view id) const { return m_selection.has(id); }
    const GalleryIds& selectedIds() const { return m_selection.ids(); }
    void beginSelection(const std::string& id) { m_selection.begin(id); }
    void toggleSelection(const std::string& id) { m_selection.toggle(id); }
    void selectAllVisible();
    void clearSelection();
    bool beginSelectionSweep(const std::string& id){return m_selection.beginSweep(m_visibleIds,id);}
    bool previewSelectionSweep(const PointF& point);
    void finishSelectionSweep(bool commit){m_selection.endSweep(commit);}
    bool selectionEdgeScroll(const PointF& point);
    bool beginReorder(const std::string& anchor,const PointF& point,bool reducedMotion);
    bool previewReorder(const PointF& point);
    GalleryIds finishReorder(bool commit);
    bool animating() const;
    bool galleryTab() const { return m_tab==Tab::Recent||m_tab==Tab::Library; }
    bool inGallery(const PointF& point) const { return m_viewport.contains(point); }
    bool reorderEdgeScroll(const PointF& point);
    bool reorderEdgeScrollAvailable(const PointF& point) const;

    bool prepareLessonCovers(JavaVM* vm, int frameFd, const std::filesystem::path& cache, bool learnVisible);
    void stopLessonPrefetch() { m_download.reset(); m_coverAttempts=0; }
    draw::Pixmap instructor;
    void setGrid(bool grid) { m_grid = grid; m_offset = 0.; }
    void learnTab(int index) { m_advanced = index != 0; m_offset = 0.; }
    static std::string videoUrl(int index);
    static size_t lessonVideoCount();
    size_t loadedLessonCoverCount() const { return m_covers.size(); }
    Tab tab() const { return m_tab; }
    bool scroll(const PointF& start, double delta);
    void paint(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
               const std::vector<RecentScores::Entry>& recent, const std::vector<RecentScores::Entry>& library,
               bool scoreOperationsAvailable, bool scoreAvailable, const String& notice, bool manualOrder, bool reducedMotion);

private:
    std::shared_ptr<class LessonCovers> m_download;
    int m_coverAttempts = 0;
    std::chrono::steady_clock::time_point m_coverAttemptAt {};
    std::map<int, draw::Pixmap> m_covers;
    RectF m_viewport;
    double m_offset = 0.;
    double m_maxOffset = 0.;
    Tab m_tab = Tab::Recent;
    String m_libraryQuery;
    bool m_grid = true;
    bool m_advanced = false;
    enum class Order { Automatic, Recent, Title, Custom };
    Order m_orderMode=Order::Automatic;
    HomeGallerySelection m_selection;
    bool m_hasManualOrder=false,m_reorderChanged=false;
    GalleryIds m_order,m_visibleIds,m_reorderBase,m_reorderPreview;
    std::map<std::string,RectF> m_cardSlots,m_previousSlots;
    struct CardAnimation { RectF from,to; std::chrono::steady_clock::time_point start; };
    std::map<std::string,CardAnimation> m_cardAnimations;
    RectF animatedCard(const std::string& id,const RectF& target,bool reducedMotion);
    using Clock=std::chrono::steady_clock;
    struct LiftedCard {
        RectF start,shown,normal;
        PointF follow;
        Clock::time_point updated{};
        unsigned rank=0;
        double startLift=0.,shownLift=0.,startCompact=0.,shownCompact=0.,startTilt=0.,shownTilt=0.;
    };
    std::map<std::string,LiftedCard> m_liftedCards;
    std::string m_liftAnchor;
    PointF m_liftOrigin,m_liftPointer;
    Clock::time_point m_liftStart{},m_settleStart{},m_chainUpdated{};
    GalleryDeckChain m_chain;
    bool m_liftSettling=false,m_liftReduced=false,m_compactDeck=false;
    void clearLift();
    void advanceCompactChain(Clock::time_point now,bool reducedMotion);
    RectF liftedCard(const std::string& id,const RectF& target,double& lift,double& compactness,double& tilt,bool reducedMotion,Clock::time_point now);


};
}

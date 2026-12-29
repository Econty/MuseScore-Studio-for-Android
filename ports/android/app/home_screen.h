// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "editor_controls.h"
#include <map>
#include <chrono>
#include <jni.h>
#include "recent_scores.h"

namespace muse::android {
class HomeScreen
{
public:
    enum class Tab { Recent, Library, Help, Cloud };
    void show(Tab tab);
    const String& libraryQuery() const { return m_libraryQuery; }
    void setLibraryQuery(const String& query);
    void toggleLibraryOrder();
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
               bool scoreOperationsAvailable, bool scoreAvailable, const String& notice);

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
    bool m_libraryByTitle = false;
};
}

// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "editor_controls.h"
#include <map>
#include <chrono>
#ifndef MUSE_LINUX_UI
#include <jni.h>
#endif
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
#ifndef MUSE_LINUX_UI
    void prepareLessonCovers(JavaVM* vm, int frameFd, const std::filesystem::path& cache, bool learnVisible);
    void stopLessonPrefetch() { m_download.reset(); m_coverAttempts=0; }
#endif
    draw::Pixmap instructor;
    void setGrid(bool grid) { m_grid = grid; m_offset = 0.; }
    void learnTab(int index) { m_advanced = index != 0; m_offset = 0.; }
    static std::string videoUrl(int index);
    Tab tab() const { return m_tab; }
    bool scroll(const PointF& start, double delta);
    void paint(draw::Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
               const std::vector<RecentScores::Entry>& recent, const std::vector<RecentScores::Entry>& library,
               bool scoreOperationsAvailable, bool scoreAvailable, const String& notice);

private:
#ifndef MUSE_LINUX_UI
    std::shared_ptr<class LessonCovers> m_download;
    int m_coverAttempts = 0;
    std::chrono::steady_clock::time_point m_coverAttemptAt {};
#endif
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

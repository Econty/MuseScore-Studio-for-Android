// SPDX-License-Identifier: GPL-3.0-only
#include "list_scrollbar.h"
#include "home_screen.h"
#include "window_theme.h"
#include "form_controls.h"
#include "draw/types/fontstypes.h"
#include "interface_preferences.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <utility>
#include "gles_image_provider.h"
#include "gles_painter.h"
#include "sound_download.h"
#include "learning_grid.h"
#include "ui_cutout_controls.h"

namespace muse::android {
using namespace draw;

namespace {
String librarySortKey(String title)
{
    // The Qt-free framework case helpers narrow UTF-16 characters.
    for (size_t i = 0; i < title.size(); ++i) {
        auto& character = title[i];
        if ((character >= u'A' && character <= u'Z') || (character >= u'А' && character <= u'Я')) {
            character += 32;
        } else if (character == u'Ё') {
            character = u'ё';
        }
    }
    return title;
}

void scoreRow(Painter& painter, std::vector<EditorButton>& buttons, const RecentScores::Entry& entry,
              const RectF& row, const RectF& viewport, Action action, size_t index, bool enabled)
{
    windowTheme::fill(painter, row, Color::WHITE);
    const RectF cover(row.left() + 5., row.top() + 3., 29., row.height() - 6.);
    if (entry.preview.isNull()) {
        windowTheme::fill(painter, cover.adjusted(5., 0., -5., 0.), Color("#E6EBF3"), windowTheme::Shape::Compact);
        label(painter, cover, u"♪", 14, Color("#5D6F8A"), AlignCenter);
    } else {
        const auto& preview = entry.preview;
        const auto scale = std::min(cover.width() / preview.width(), cover.height() / preview.height());
        painter.save();
        painter.translate(cover.center() - PointF(preview.width(), preview.height()) * (scale / 2.));
        painter.scale(scale, scale);
        painter.drawPixmap(PointF(), preview);
        painter.restore();
    }
    const RectF title = row.adjusted(41., 0., -7., 0.);
    painter.save();
    painter.setClipRect(title);
    label(painter, title, entry.title, 13, enabled ? Color("#111132") : Color("#A1A4B0"), AlignVCenter);
    painter.restore();
    if (enabled) {
        buttons.push_back({ row.intersected(viewport), action, static_cast<int>(index), entry.title });
    }
}

struct Video {
    const char16_t* title;
    const char16_t* author;
    const char* id;
    int seconds;
};
constexpr Video videos[] {
#include "learn_videos.inc"
};

void heading(Painter& painter, const RectF& r, const String& value, int size)
{
    Font font(u"Studio UI", Font::Type::Text);
    font.setBold(true);
    font.setPointSizeF(size * 72. / draw::DPI);
    painter.setFont(font);
    painter.setPen(Pen(Color("#111132")));
    painter.drawText(r, AlignVCenter, value);
}

void coverImage(Painter& painter, const RectF& bounds, const Pixmap& pixmap, bool rounded=false)
{
    if (pixmap.isNull()) {
        return;
    }
    const double scale = std::min(bounds.width() / pixmap.width(), bounds.height() / pixmap.height());
    if(rounded)if(auto* provider=dynamic_cast<GlesPainter*>(painter.provider().get())){
        const SizeF size(pixmap.width()*scale,pixmap.height()*scale);
        const RectF image(bounds.center()-PointF(size.width()/2.,size.height()/2.),size);
        provider->drawRoundedPixmap(image,pixmap,windowTheme::radius(image,windowTheme::Shape::Window));
        return;
    }
    painter.save();
    painter.translate(bounds.center() - PointF(pixmap.width(), pixmap.height()) * (scale / 2.));
    painter.scale(scale, scale);
    painter.drawPixmap(PointF(), pixmap);
    painter.restore();
}

std::vector<String> wrap(std::u16string text, size_t count, size_t limit = 0)
{
    std::vector<String> lines;
    while (!text.empty()) {
        size_t end = std::min(text.size(), count);
        const auto newline = text.find(u'\n');
        if (newline <= end) {
            end = newline;
        } else if (end < text.size()) {
            if (limit && lines.size() + 1 == limit) {
                lines.emplace_back((text.substr(0, end - 1) + u"…").c_str());
                break;
            }
            const auto space = text.rfind(u' ', end);
            if (space != std::u16string::npos && space > 0) {
                end = space;
            }
        }
        lines.emplace_back(text.substr(0, end).c_str());
        text.erase(0, end + (end < text.size() && (text[end] == u' ' || text[end] == u'\n')));
    }
    return lines;
}

String dateLabel(std::filesystem::file_time_type date)
{
    const auto instant = std::chrono::system_clock::now()
                         + std::chrono::duration_cast<std::chrono::system_clock::duration>(date - decltype(date)::clock::now());
    const auto time = std::chrono::system_clock::to_time_t(instant);
    std::tm local {};
    localtime_r(&time, &local);
    const auto now = std::time(nullptr);
    std::tm today {};
    localtime_r(&now, &today);
    for (int i = 0; i < 2; ++i) {
        if (local.tm_year == today.tm_year && local.tm_yday == today.tm_yday) {
            return uiText(i ? u"Yesterday" : u"Today");
        }
        --today.tm_mday;
        today.tm_isdst = -1;
        std::mktime(&today);
    }
    char buffer[24];
    std::strftime(buffer, sizeof(buffer), "%d.%m.%Y", &local);
    return String::fromUtf8(buffer);
}
}

size_t HomeScreen::lessonVideoCount() { return std::size(videos); }

std::string HomeScreen::videoUrl(int index)
{
    if (index < 0 || size_t(index) >= std::size(videos)) {
        return {};
    }
    return std::string("https://www.youtube.com/watch?v=") + videos[index].id;
}

bool HomeScreen::prepareLessonCovers(JavaVM* vm, int frameFd, const std::filesystem::path& cache, bool learnVisible)
{
    const auto now=std::chrono::steady_clock::now();
    // At most one retry, only when the user actually opens Learn and
    // after a cooldown. No repeated background networking while offline.
    if (m_download && m_download->finished() && learnVisible && m_coverAttempts<2
        && m_covers.size()<std::size(videos) && now-m_coverAttemptAt>=std::chrono::seconds(30)) {
        // Drain the finished worker before replacing it below.
        for (const auto& [index,bytes]:m_download->take()) {
            ByteArray data(bytes.data(),bytes.size()); const auto size=rasterImageSize(data);
            if(size.width()>0&&size.height()>0&&size.width()<=640&&size.height()<=360) m_covers[index]=Pixmap(data,size);
        }
        if(m_covers.size()<std::size(videos))m_download.reset();
    }
    if (!m_download) {
        std::vector<std::string> ids;
        for (const auto& video : videos) {
            ids.emplace_back(video.id);
        }
        m_download = LessonCovers::start(vm, std::move(ids), frameFd, cache);
        ++m_coverAttempts; m_coverAttemptAt=now;
    }
    for (const auto& [index, bytes] : m_download->take()) {
        const ByteArray data(bytes.data(), bytes.size());
        const auto size = rasterImageSize(data);
        if (size.width() > 0 && size.height() > 0 && size.width() <= 640 && size.height() <= 360) {
            m_covers[index] = Pixmap(data, size);
        }
    }
    return !m_download->finished();
}

void HomeScreen::show(Tab tab)
{
    if (m_tab != tab) {
        // A user returning to Learn after recovering connectivity can make
        // another bounded attempt; do not start endless background retries.
        if (tab==Tab::Help && m_coverAttempts>=2 && m_covers.size()<std::size(videos)
            && std::chrono::steady_clock::now()-m_coverAttemptAt>=std::chrono::seconds(30)) {
            m_coverAttempts=1;
        }
        m_tab = tab;
        m_libraryQuery.clear();
        m_offset = 0.;
    }
}

void HomeScreen::setLibraryQuery(const String& query)
{
    m_libraryQuery = query;
    m_offset = 0.;
}

void HomeScreen::toggleLibraryOrder()
{
    m_libraryByTitle = !m_libraryByTitle;
    m_offset = 0.;
}

bool HomeScreen::scroll(const PointF& start, double delta)
{
    if (!m_viewport.contains(start)) {
        return false;
    }
    const double offset = std::clamp(m_offset + delta, 0., m_maxOffset);
    if (offset == m_offset) {
        return false;
    }
    m_offset = offset;
    return true;
}

void HomeScreen::paint(Painter& painter, std::vector<EditorButton>& buttons, const RectF& screen,
                       const std::vector<RecentScores::Entry>& recent, const std::vector<RecentScores::Entry>& library,
                       bool scoreOperationsAvailable, bool scoreAvailable, const String& notice)
{
    if (!screen.isValid()) {
        m_viewport = {};
        return;
    }

    using Icon = ui::IconCode::Code;
    const Color text("#111132"), secondary("#55556E"), track("#D5DAE3"), accent("#70B6F7");
    const bool learn = m_tab == Tab::Help;
    const bool recentTab = m_tab == Tab::Recent;
    const bool cloud = m_tab == Tab::Cloud;
    const auto cloudTitle = uiText(u"Cloud scores");
    const bool compact = screen.width() < 660. || screen.height() < 520.;
    const double rail = compact ? 43. : 76.;
    const double left = screen.left() + rail + (learn ? 10. : compact ? 10. : 47.);
    const double width = std::max(1., screen.right() - left - (learn ? 10. : compact ? 8. : 20.));
    const double top = screen.top() + (learn ? 7. : compact ? 5. : 48.);
    const double right = left + width;
    painter.fillRect(screen, Color("#E6E9ED"));
    painter.fillRect(RectF(screen.left(), screen.top(), rail, screen.height()), Color("#F5F5F6"));
    double railNext=top;
    const auto navigation = [&](int row, Icon icon, Action action, const char16_t* title, bool selected) {
        const double preferredY=std::max(top+row*44.,railNext);
        RectF area;
        for(double y=preferredY;y+44.<=screen.bottom();y+=8.) {
            area=uiFitControl(painter,RectF(screen.left(),y,rail,44.),std::min(32.,rail),32.);
            if(area.isValid()){railNext=y+44.;break;}
        }
        if(!area.isValid())return;
        if (selected) {
            windowTheme::fill(painter, area.adjusted(3., 2., -3., -2.), Color("#E7EFF6"));
            windowTheme::fill(painter, RectF(area.left() + 1., area.top() + 5., 3., area.height() - 10.), accent, windowTheme::Shape::Track);
        }
        drawEditorIcon(painter, area, icon, true);
        buttons.push_back({ area, action, 0, uiText(title), selected });
    };
    navigation(0, Icon::MUSIC_NOTES, Action::HomeRecent, u"Scores", !learn);
    navigation(1, Icon::LEARN, Action::HomeHelp, u"Learn", learn);
    const double searchWidth = cloud ? 0. : std::clamp(width * .42, 35., 220.);
    RectF search(right - searchWidth, top + 3., searchWidth, 31.);
    const auto titleText=uiText(learn?u"Learn":u"Scores");
    const int titleSize=width<300.?17:learn?24:compact?22:30;
    Font titleFont(u"Studio UI",Font::Type::Text);
    titleFont.setBold(true);titleFont.setPointSizeF(titleSize*72./draw::DPI);
    const double learnTabWidth=std::min(120.,width/2.);
    const auto learnHeader=learningHeader(width,FontMetrics(titleFont).width(titleText),searchWidth,learnTabWidth);
    const RectF headingPreferred(left,top,learn?learnHeader.titleWidth:width-searchWidth-4.,learn?36.:40.);
    // A fully obstructed fixed header cell may wrap downward within its
    // own x interval. Following tabs/content reserve the wrapped height.
    double wrappedHeaderBottom=top;
    const auto fitHeaderCell=[&](const RectF& preferred,double minimum) {
        if(!preferred.isValid())return RectF();
        auto fit=uiFitControl(painter,preferred,std::min(minimum,preferred.width()),24.);
        if(fit.isValid())return fit;
        for(double y=preferred.top()+8.;y+preferred.height()+36.<screen.bottom();y+=8.) {
            fit=uiFitControl(painter,RectF(preferred.left(),y,preferred.width(),preferred.height()),std::min(minimum,preferred.width()),24.);
            if(fit.isValid()){wrappedHeaderBottom=std::max(wrappedHeaderBottom,y+preferred.height());return fit;}
        }
        return RectF();
    };
    const RectF headingRect=fitHeaderCell(headingPreferred,40.);
    // Learn may place tabs between the title and search on this same row.
    // Keep their reserved slots; never move search over an adjacent tab.
    if(!cloud)search=fitHeaderCell(search,35.);
    if(headingRect.isValid()) {
        painter.save();painter.setClipRect(headingRect);
        heading(painter,headingRect,titleText,titleSize);painter.restore();
    }
    if (!cloud && search.isValid()) {
        drawFormSearch(painter,search,m_libraryQuery.empty()?uiText(u"Search"):m_libraryQuery,m_libraryQuery.empty());
        buttons.push_back({ search, Action::LibrarySearch, 0, uiText(u"Search") });
    }

    const bool stacked = !learn && !cloud && width < 530.;
    double tabs = top+(learn?learnHeader.tabsY:compact?42.:88.);
    if(wrappedHeaderBottom>top)tabs=std::max(tabs,wrappedHeaderBottom+4.);
    const int tabCount = learn ? 2 : 3;
    const double tabWidth = std::min(learn ? 120. : 166., (width - (learn || cloud || stacked ? 0. : 98.)) / tabCount);
    const double tabLeft=left+(learn&&wrappedHeaderBottom==top?learnHeader.tabsX:0.);
    std::vector<RectF> tabSlots;
    for (double y=tabs;y+32.<=screen.bottom();y+=8.) {
        std::vector<RectF> preferred;
        for(int i=0;i<tabCount;++i)preferred.emplace_back(tabLeft+i*tabWidth,y,tabWidth-3.,32.);
        auto fitted=uiFitControls(painter,preferred,RectF(tabLeft,y,tabCount*tabWidth,32.),44.);
        if(y==tabs)tabSlots=fitted;
        if(std::all_of(fitted.begin(),fitted.end(),[](const RectF& r){return r.isValid();})){
            tabSlots=std::move(fitted);tabs=y;break;
        }
    }
    for (int i = 0; i < tabCount; ++i) {
        if(size_t(i)>=tabSlots.size()||!tabSlots[i].isValid())continue;
        const bool shortTab = tabWidth < 120.;
        const String title = learn ? uiText(i ? u"Classes" : u"Get started")
                             : i == 0 ? (shortTab ? uiText(u"Recent") : uiText(u"New & recent"))
                             : i == 1 ? (shortTab ? uiText(u"Cloud") : cloudTitle)
                             : uiText(u"Library");
        const bool selected = learn ? m_advanced == bool(i)
                              : i == 0 ? recentTab : i == 1 ? cloud : m_tab == Tab::Library;
        const RectF tab=tabSlots[i];
        painter.save();
        painter.setClipRect(tab);
        windowTheme::segmentedSurface(painter, tab, selected);
        label(painter, tab.adjusted(4., 0., -4., 0.), title, tabWidth < 135. ? 12 : 14, selected ? text : secondary, AlignCenter);
        painter.restore();
        const auto action = learn ? Action::LearnTab : i == 0 ? Action::HomeRecent : i == 1 ? Action::HomeCloud : Action::HomeLibrary;
        buttons.push_back({ tab, action, i, title, selected });
    }
    if (cloud) {
        const double start = tabs + 42.;
        m_viewport = RectF(left, start, width, screen.bottom() - 7. - start);
        if (!m_viewport.isValid()) {
            return;
        }
        const auto lines = [&](const char16_t* key) {
            return wrap(uiText(key).toStdU16String(), size_t(std::max(12., (width - 28.) / 7.6)));
        };
        const auto account = lines(u"Sign in or manage your MuseScore.com account in your browser. The port never reads your password, account cookies or tokens.");
        const auto transfers = lines(u"Download your own MSCZ or MSCX from My scores, then open it below. Changes are local; upload the revised file through MuseScore.com to update the online score.");
#ifdef MUSE_LINUX_UI
        const auto providers = lines(u"Use your file manager to open or save a copy in a synced folder, if configured. The sync client manages upload and conflicts.");
#else
        const auto providers = lines(u"Choose a cloud storage provider in the Android file picker, if installed. Its document provider manages uploads and synchronization.");
#endif
        const auto limitation = lines(u"Native MuseScore.com sign-in and automatic score synchronization are not available in this community port.");
        const auto status = notice.empty() ? std::vector<String>{} : wrap(uiMessage(notice).toStdU16String(), size_t(std::max(12., (width - 28.) / 7.6)));
        const double contentHeight = 256. + 20. * (account.size() + transfers.size() + providers.size() + limitation.size() + status.size());
        m_maxOffset = std::max(0., contentHeight - m_viewport.height());
        m_offset = std::clamp(m_offset, 0., m_maxOffset);
        const double x = left + 12.;
        const double available = std::max(1., width - 24.);
        double y = start - m_offset + 12.;
        painter.save();
        painter.setClipRect(m_viewport);
        painter.fillRect(RectF(left, start - m_offset, width, contentHeight), Color("#F5F5F6"));
        const auto section = [&](const char16_t* title) {
            const auto bounds=uiFitRow(painter,RectF(x,y,available,26.),40.);
            if(bounds.isValid()){painter.save();painter.setClipRect(bounds);heading(painter,bounds,uiText(title),16);painter.restore();}
            y += 30.;
        };
        const auto paragraph = [&](const std::vector<String>& values) {
            for (const auto& line : values) {
                const auto bounds=uiFitRow(painter,RectF(x,y,available,20.),24.);
                if(bounds.isValid()){painter.save();painter.setClipRect(bounds);label(painter,bounds,line,13,secondary);painter.restore();}
                y += 20.;
            }
            y += 8.;
        };
        const auto button = [&](const char16_t* title, Action action, bool enabled) {
            const RectF bounds=uiFitControl(painter,RectF(x,y,std::min(available,300.),36.),44.,26.);
            if (bounds.intersects(m_viewport)) {
                windowTheme::field(painter, bounds, enabled ? Color("#A9B8CF") : track,
                                   action == Action::CloudAccountWebsite ? Color("#B9DDF9") : Color::WHITE);
            }
            if(bounds.isValid())textButton(painter, buttons, bounds, title, action, 0, false, enabled, false, m_viewport);
            y += 44.;
        };
        section(u"MuseScore.com account");
        paragraph(account);
        button(u"Sign in / My scores", Action::CloudAccountWebsite, true);
        paragraph(transfers);
        button(u"Open a score file…", Action::OpenScore, scoreOperationsAvailable);
        section(u"Cloud storage providers");
        paragraph(providers);
        button(u"Save a copy…", Action::SaveCopy, scoreOperationsAvailable && scoreAvailable);
        paragraph(limitation);
        paragraph(status);
        painter.restore();
        drawListScrollBar(painter, m_viewport, contentHeight, m_offset, &buttons);
        return;
    }
    double toolbar = tabs + (stacked ? 32. : 0.);
    if (!learn) {
        std::vector<RectF> slots;
        for(double y=toolbar;y+30.<=screen.bottom();y+=8.) {
            auto fitted=uiFitControls(painter,{RectF(right-96.,y,30.,30.),RectF(right-64.,y,30.,30.),RectF(right-32.,y,30.,30.)},RectF(right-98.,y,98.,30.),24.);
            if(y==toolbar)slots=fitted;
            if(std::all_of(fitted.begin(),fitted.end(),[](const RectF& r){return r.isValid();})){slots=std::move(fitted);toolbar=y;break;}
        }
        if(slots.size()==3&&slots[0].isValid())iconButton(painter, buttons, slots[0], Icon::ARROW_DOWN,
                   Action::LibrarySort, 0, m_libraryByTitle, true, {}, uiText(m_libraryByTitle ? u"Order: A–Z" : u"Order: Recent"));
        if(slots.size()==3&&slots[1].isValid())iconButton(painter, buttons, slots[1], Icon::GRID, Action::HomeGrid, 0,
                   m_grid, true, {}, uiText(u"Grid view"));
        if(slots.size()==3&&slots[2].isValid())iconButton(painter, buttons, slots[2], Icon::LIST, Action::HomeList, 0,
                   !m_grid, true, {}, uiText(u"List view"));
    }
    double bottom = screen.bottom() - (compact ? 5. : 34.);
    const double buttonWidth = std::min(width / (learn ? 1. : 3.) - 4., 144.);
    auto footer = [&](const RectF& rect, const char16_t* title, Action action, bool primary) {
        if(!rect.isValid())return;
        windowTheme::fill(painter, rect, primary ? Color("#91C4F1") : track);
        textButton(painter, buttons, rect, title, action, 0, false, learn || scoreOperationsAvailable);
    };
    if (!learn) {
        std::vector<RectF> slots;
        for(double y=bottom-31.;y>=toolbar+30.;y-=8.) {
            auto fitted=uiFitControls(painter,{RectF(left,y,buttonWidth,31.),RectF(right-2.*buttonWidth-5.,y,buttonWidth,31.),RectF(right-buttonWidth,y,buttonWidth,31.)},RectF(left,y,width,31.),44.);
            if(y==bottom-31.)slots=fitted;
            if(std::all_of(fitted.begin(),fitted.end(),[](const RectF& r){return r.isValid();})){slots=std::move(fitted);bottom=y+31.;break;}
        }
        if(slots.size()==3){
            footer(slots[0],u"Amazing Grace",Action::Example,false);
            footer(slots[1],u"New score",Action::NewScore,true);
            footer(slots[2],u"Open other…",Action::OpenScore,false);
        }
    }
    if (learn) {
        navigation(2, Icon::QUESTION_MARK, Action::Handbook, u"Handbook", false);
    }
    const double status = notice.empty() || learn ? 0. : 24.;
    if(const auto statusRect=uiFitRow(painter,RectF(left,bottom-56.,width,status));statusRect.isValid())label(painter,statusRect,uiMessage(notice),13,secondary);
    const double start = learn ? std::max(top+learnHeader.contentY,tabs+36.) : toolbar+(compact?38.:65.);
    m_viewport = RectF(left, start, width, (learn ? screen.bottom() - 6. : bottom - 39. - status) - start);
    if (!m_viewport.isValid()) {
        return;
    }
    const auto& entries = recentTab ? recent : library;
    const auto query = librarySortKey(m_libraryQuery);
    std::vector<int> matches;
    std::vector<String> course;
    if (learn && m_advanced) {
        const auto description = uiText(u"Welcome to Mastering MuseScore – the most comprehensive resource for learning the world’s most popular music notation software! My name is Marc Sabatella, and I have been helping develop, support, and promote MuseScore since its initial release over ten years ago.\n\nWhether you are just getting started with music notation software, or are a power user eager to explore advanced engraving and playback techniques, my flagship online course Mastering MuseScore covers everything you need to know to get the most out of MuseScore.\n\nIn addition, Mastering MuseScore features a supportive community of musicians, with discussion spaces, live streams, and other related courses and services to help you create your best music. Take advantage of this opportunity to learn MuseScore from one of its most recognized experts!\n\n(Note: Mastering MuseScore is available in English only)").toStdU16String();
        if (query.empty() || librarySortKey(String(description.c_str()) + u" Marc Sabatella " + uiText(u"Marc Sabatella")).contains(query)) {
            course = wrap(description, size_t(std::max(12., (width - 52.) / 7.6)));
        }
    } else if (learn) {
        for (size_t i = 0; i < std::size(videos); ++i) {
            if (query.empty() || librarySortKey(String(videos[i].title) + u" " + uiText(videos[i].title) + u" " + videos[i].author).contains(query)) {
                matches.push_back(int(i));
            }
        }
    } else {
        if (m_grid && recentTab && query.empty()) {
            matches.push_back(-1);
        }
        for (size_t i = 0; i < entries.size(); ++i) {
            if (query.empty() || librarySortKey(entries[i].title).contains(query)) {
                matches.push_back(int(i));
            }
        }
        if (m_libraryByTitle) {
            std::stable_sort(matches.begin() + (!matches.empty() && matches.front() == -1), matches.end(), [&](int a, int b) {
                return librarySortKey(entries[a].title) < librarySortKey(entries[b].title);
            });
        }
    }
    const bool grid = m_grid || learn;
    const double inset=learn&&!m_advanced?8.:0.;
    const double available = std::max(1., width - scrollRailInset - 2.*inset);
    const auto lessonGrid = learningGrid(available, compact);
    const double gap = learn ? lessonGrid.gap : compact ? 14. : 60.;
    const int columns = learn ? lessonGrid.columns : grid ? std::max(1, int((available + gap) / ((compact ? 118. : 172.) + gap))) : 1;
    const double tile = learn ? lessonGrid.tile : std::min(172., (available + gap) / columns - gap);
    const double cover = tile * (learn ? 9. / 16. : 1.30);
    const double rowHeight = !grid ? 49. : cover + (learn ? 76. : 80.);
    const double contentHeight = course.empty() ? ((matches.size() + columns - 1) / columns) * rowHeight+2.*inset
                                                : 225. + 20. * course.size();
    m_maxOffset = std::max(0., contentHeight - m_viewport.height());
    m_offset = std::clamp(m_offset, 0., m_maxOffset);
    const double body = start - m_offset+inset;
    if(learn&&!m_advanced)windowTheme::fill(painter,m_viewport,interfaceLearningViewport,windowTheme::Shape::Window);
    painter.save();
    painter.setClipRect(m_viewport);
    if (!course.empty()) {
        painter.fillRect(RectF(left, body, available, contentHeight), Color("#F5F5F6"));
        const double portrait = compact ? 60. : 110.;
        if(const auto r=uiFitControl(painter,RectF(left+16.,body+16.,portrait,portrait),32.,32.);r.isValid())coverImage(painter,r,instructor);
        const double x = left + portrait + 32.;
        if(const auto r=uiFitRow(painter,RectF(x,body+21.,right-x,19.));r.isValid())label(painter,r,u"Instructor",12,secondary);
        if(const auto r=uiFitRow(painter,RectF(x,body+42.,right-x,32.));r.isValid()){painter.save();painter.setClipRect(r);heading(painter,r,uiText(u"Marc Sabatella"),compact?16:22);painter.restore();}
        if(const auto r=uiFitRow(painter,RectF(x,body+76.,right-x,22.));r.isValid())label(painter,r,u"Creator, Mastering MuseScore",14,text);
        double y = body + 140.;
        for (const auto& line : course) {
            if(const auto r=uiFitRow(painter,RectF(left+20.,y,available-40.,20.));r.isValid()){painter.save();painter.setClipRect(r);label(painter,r,line,14,text);painter.restore();}
            y += 20.;
        }
        const auto courseButton=uiFitControl(painter,RectF(left+16.,y+20.,std::min(260.,available-32.),34.),44.,26.);
        if(courseButton.isValid())textButton(painter, buttons, courseButton,
                   u"Mastering MuseScore", Action::LearnCourse, 0, true, true, false, m_viewport);
    } else if (matches.empty()) {
        const auto emptyRow=uiFitRow(painter,RectF(m_viewport.left(),m_viewport.center().y()-16.,m_viewport.width(),32.));
        if(emptyRow.isValid())label(painter, emptyRow, learn ? u"No results found" : query.empty() && !recentTab
              ? u"Use File → Save to Library from an open score." : u"No scores match this search.", 14, secondary, AlignCenter);
    }
    std::vector<RectF> gridSlots;
    bool useGridSlots=false;
    for (size_t i = 0; i < matches.size(); ++i) {
        const int index = matches[i];
        const double nominalX=left+inset+(i%columns)*(tile+gap);
        const double nominalY=body+(i/columns)*rowHeight;
        const RectF preferred(nominalX,nominalY,grid?tile:available,rowHeight-5.);
        if(grid&&i%columns==0){
            std::vector<RectF> row;
            for(size_t col=0;col<size_t(columns)&&i+col<matches.size();++col)
                row.emplace_back(left+inset+col*(tile+gap),nominalY,tile,rowHeight-5.);
            gridSlots=uiFitControls(painter,row,RectF(left+inset,nominalY,available,rowHeight-5.),72.);
            useGridSlots=std::all_of(gridSlots.begin(),gridSlots.end(),[](const RectF& r){return r.isValid();});
        }
        if(!preferred.intersects(m_viewport))continue;
        // The common row allocator reserves unaffected cards; only blocked
        // siblings may move. When the row cannot hold all cards, fall back
        // to bounds inside each original cell (including vertical fitting)
        // without dropping or reordering any underlying scroll item.
        const auto card=grid&&useGridSlots?gridSlots[i%columns]:
            uiFitControl(painter,preferred,std::min(preferred.width(),grid?72.:55.),std::min(preferred.height(),grid?92.:32.));
        if (!card.isValid() || !card.intersects(m_viewport)) {
            continue;
        }
        const auto action = recentTab ? Action::RecentScore : Action::LibraryScore;
        if (!grid) {
            scoreRow(painter, buttons, entries[index], card, m_viewport, action, index, scoreOperationsAvailable);
            continue;
        }
        const double x=card.left(),y=card.top(),tileWidth=card.width();
        const double coverHeight=std::min({cover,tileWidth*(learn?9./16.:1.30),std::max(1.,card.height()-(learn?71.:75.))});
        const RectF page(x,y,tileWidth,coverHeight);
        if (learn) {
            const auto& video = videos[index];
            const auto coverIt = m_covers.find(index);
            if (coverIt != m_covers.end()) {
                coverImage(painter,page,coverIt->second,true);
            } else {
                windowTheme::fill(painter,page,Color("#D9DFE7"),windowTheme::Shape::Window);
                drawEditorIcon(painter, page, Icon::PLAY_FILL, true);
            }
            painter.save();painter.setClipRect(card.intersected(m_viewport));
            double lineY = page.bottom() + 5.;
            for (const auto& line : wrap(uiText(video.title).toStdU16String(), size_t(std::max(6., tileWidth / 7.8)), 2)) {
                heading(painter, RectF(x,lineY,tileWidth,18.),line,14);
                lineY += 18.;
            }
            char duration[20];
            std::snprintf(duration,sizeof(duration),"%d:%02d",video.seconds/60,video.seconds%60);
            const auto time=String::fromUtf8(duration);
            label(painter,RectF(x,page.bottom()+43.,std::max(0.,tileWidth-48.),20.),String(video.author),12,secondary);
            label(painter,RectF(x+std::max(0.,tileWidth-48.),page.bottom()+43.,std::min(48.,tileWidth),20.),time,12,secondary,AlignRight|AlignVCenter);
            painter.restore();
            buttons.push_back({ card.intersected(m_viewport), Action::LearnVideo, index, uiText(video.title) });
        } else {
            const String title = index < 0 ? uiText(u"New score") : entries[index].title;
            if (index < 0) {
                windowTheme::fill(painter, page.translated(1., 2.), Color("#DDE1E6"), windowTheme::Shape::Window);
                windowTheme::field(painter, page, windowTheme::stroke, Color::WHITE, windowTheme::Shape::Window);
                label(painter, page, u"+", 64, text, AlignCenter);
            } else {
                // A score thumbnail depicts actual rectangular sheet music.
                painter.fillRect(page.translated(1., 2.), Color("#DDE1E6"));
                painter.fillRect(page, Color::WHITE);
                coverImage(painter, page.adjusted(3., 3., -3., -3.), entries[index].preview);
                label(painter, RectF(x, page.bottom() + 38., tileWidth, 18.), dateLabel(entries[index].modified), 12, secondary, AlignCenter);
            }
            label(painter, RectF(x, page.bottom() + 12., tileWidth, 23.), title, 14, text, AlignCenter);
            if (scoreOperationsAvailable) {
                buttons.push_back({ card.intersected(m_viewport), index < 0 ? Action::NewScore : action, std::max(index, 0), title });
            }
        }
    }
    painter.restore();
    drawListScrollBar(painter, m_viewport, contentHeight, m_offset, &buttons);
}
}

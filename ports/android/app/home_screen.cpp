// SPDX-License-Identifier: GPL-3.0-only
#include "list_scrollbar.h"
#include "home_screen.h"
#include "window_theme.h"
#include "draw/types/fontstypes.h"
#include "interface_preferences.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <utility>
#ifndef MUSE_LINUX_UI
#include "gles_image_provider.h"
#include "sound_download.h"
#endif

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

void coverImage(Painter& painter, const RectF& bounds, const Pixmap& pixmap)
{
    if (pixmap.isNull()) {
        return;
    }
    const double scale = std::min(bounds.width() / pixmap.width(), bounds.height() / pixmap.height());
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

std::string HomeScreen::videoUrl(int index)
{
    if (index < 0 || size_t(index) >= std::size(videos)) {
        return {};
    }
    return std::string("https://www.youtube.com/watch?v=") + videos[index].id;
}

#ifndef MUSE_LINUX_UI
void HomeScreen::prepareLessonCovers(JavaVM* vm, int frameFd)
{
    if (!m_download) {
        std::vector<std::string> ids;
        for (const auto& video : videos) {
            ids.emplace_back(video.id);
        }
        m_download = LessonCovers::start(vm, std::move(ids), frameFd);
    }
    for (const auto& [index, bytes] : m_download->take()) {
        const ByteArray data(bytes.data(), bytes.size());
        const auto size = rasterImageSize(data);
        if (size.width() > 0 && size.height() > 0 && size.width() <= 640 && size.height() <= 360) {
            m_covers[index] = Pixmap(data, size);
        }
    }
}
#endif

void HomeScreen::show(Tab tab)
{
    if (m_tab != tab) {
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
    const auto cloudTitle = russianInterface() ? u"Облачные партитуры" : u"Cloud scores";
    const bool compact = screen.width() < 660. || screen.height() < 520.;
    const double rail = compact ? 43. : 76.;
    const double left = screen.left() + rail + (compact ? 10. : 47.);
    const double width = std::max(1., screen.right() - left - (compact ? 8. : 20.));
    const double top = screen.top() + (compact ? 5. : 48.);
    const double right = left + width;
    painter.fillRect(screen, Color("#E6E9ED"));
    painter.fillRect(RectF(screen.left(), screen.top(), rail, screen.height()), Color("#F5F5F6"));
    const auto navigation = [&](int row, Icon icon, Action action, const char16_t* title, bool selected) {
        const RectF area(screen.left(), top + row * 44., rail, 44.);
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
    const RectF search(right - searchWidth, top + 5., searchWidth, 31.);
    heading(painter, RectF(left, top, width - searchWidth - 4., 40.), uiText(learn ? u"Learn" : u"Scores"),
            width < 300. ? 17 : compact ? 22 : 30);
    if (!cloud) {
        windowTheme::field(painter, search, track, Color::WHITE);
        drawEditorIcon(painter, RectF(search.left(), search.top(), 30., 30.), Icon::SEARCH, true);
        label(painter, search.adjusted(30., 0., -4., 0.), m_libraryQuery.empty() ? uiText(u"Search") : m_libraryQuery, 13, secondary);
        buttons.push_back({ search, Action::LibrarySearch, 0, uiText(u"Search") });
    }

    const bool stacked = !learn && !cloud && width < 530.;
    const double tabs = top + (compact ? 42. : 88.);
    const int tabCount = learn ? 2 : 3;
    const double tabWidth = std::min(learn ? 120. : 166., (width - (learn || cloud || stacked ? 0. : 98.)) / tabCount);
    for (int i = 0; i < tabCount; ++i) {
        const bool shortTab = tabWidth < 120.;
        const String title = learn ? uiText(i ? u"Classes" : u"Get started")
                             : i == 0 ? (shortTab ? String(russianInterface() ? u"Недавние" : u"Recent") : uiText(u"New & recent"))
                             : i == 1 ? String(shortTab ? (russianInterface() ? u"Облако" : u"Cloud") : cloudTitle)
                             : uiText(u"Library");
        const bool selected = learn ? m_advanced == bool(i)
                              : i == 0 ? recentTab : i == 1 ? cloud : m_tab == Tab::Library;
        const RectF tab(left + i * tabWidth, tabs, tabWidth - 3., 32.);
        painter.save();
        painter.setClipRect(tab);
        windowTheme::segmentedSurface(painter, tab, selected);
        label(painter, tab.adjusted(4., 0., -4., 0.), title, tabWidth < 135. ? 12 : 14, selected ? text : secondary, AlignCenter);
        painter.restore();
        const auto action = learn ? Action::LearnTab : i == 0 ? Action::HomeRecent : i == 1 ? Action::HomeCloud : Action::HomeLibrary;
        buttons.push_back({ tab, action, i, title, selected });
    }
    if (cloud) {
        const bool ru = russianInterface();
        const double start = tabs + 42.;
        m_viewport = RectF(left, start, width, screen.bottom() - 7. - start);
        if (!m_viewport.isValid()) {
            return;
        }
        const auto lines = [&](const char16_t* en, const char16_t* translated) {
            return wrap(ru ? translated : en, size_t(std::max(12., (width - 28.) / 7.6)));
        };
        const auto account = lines(
            u"Sign in or manage your MuseScore.com account in your browser. The port never reads your password, account cookies or tokens.",
            u"Войдите в свою учётную запись MuseScore.com и управляйте ею в браузере. Порт не читает пароли, cookies и токены аккаунта.");
        const auto transfers = lines(
            u"Download your own MSCZ or MSCX from My scores, then open it below. Changes are local; upload the revised file through MuseScore.com to update the online score.",
            u"Скачайте свою партитуру MSCZ или MSCX в разделе «Мои партитуры», затем откройте её здесь. Правки локальны; обновите партитуру на сайте MuseScore.com вручную.");
#ifdef MUSE_LINUX_UI
        const auto providers = lines(
            u"Use your file manager to open or save a copy in a synced folder, if configured. The sync client manages upload and conflicts.",
            u"Откройте или сохраните копию в настроенной папке синхронизации через файловый менеджер. Загрузкой и конфликтами управляет внешний клиент.");
#else
        const auto providers = lines(
            u"Choose a cloud storage provider in the Android file picker, if installed. Its document provider manages uploads and synchronization.",
            u"Выберите установленное облачное хранилище в системном окне Android. Загрузкой и синхронизацией управляет его поставщик документов.");
#endif
        const auto limitation = lines(
            u"Native MuseScore.com sign-in and automatic score synchronization are not available in this community port.",
            u"Прямой вход в MuseScore.com и автоматическая синхронизация партитур в этом неофициальном порте пока недоступны.");
        const auto status = notice.empty() ? std::vector<String>{} : wrap(notice.toStdU16String(), size_t(std::max(12., (width - 28.) / 7.6)));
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
            heading(painter, RectF(x, y, available, 26.), title, 16);
            y += 30.;
        };
        const auto paragraph = [&](const std::vector<String>& values) {
            for (const auto& line : values) {
                label(painter, RectF(x, y, available, 20.), line, 13, secondary);
                y += 20.;
            }
            y += 8.;
        };
        const auto button = [&](const char16_t* title, Action action, bool enabled) {
            const RectF bounds(x, y, std::min(available, 300.), 36.);
            if (bounds.intersects(m_viewport)) {
                windowTheme::field(painter, bounds, enabled ? Color("#A9B8CF") : track,
                                   action == Action::CloudAccountWebsite ? Color("#B9DDF9") : Color::WHITE);
            }
            textButton(painter, buttons, bounds, String(title), action, 0, false, enabled, false, m_viewport);
            y += 44.;
        };
        section(ru ? u"Учётная запись MuseScore.com" : u"MuseScore.com account");
        paragraph(account);
        button(ru ? u"Войти / Мои партитуры" : u"Sign in / My scores", Action::CloudAccountWebsite, true);
        paragraph(transfers);
        button(ru ? u"Открыть файл…" : u"Open a score file…", Action::OpenScore, scoreOperationsAvailable);
        section(ru ? u"Облачные хранилища" : u"Cloud storage providers");
        paragraph(providers);
        button(ru ? u"Сохранить копию…" : u"Save a copy…", Action::SaveCopy, scoreOperationsAvailable && scoreAvailable);
        paragraph(limitation);
        paragraph(status);
        painter.restore();
        drawListScrollBar(painter, m_viewport, contentHeight, m_offset, &buttons);
        return;
    }
    const double toolbar = tabs + (stacked ? 32. : 0.);
    if (!learn) {
        iconButton(painter, buttons, RectF(right - 96., toolbar, 30., 30.), Icon::ARROW_DOWN,
                   Action::LibrarySort, 0, m_libraryByTitle, true, {}, uiText(m_libraryByTitle ? u"Order: A–Z" : u"Order: Recent"));
        iconButton(painter, buttons, RectF(right - 64., toolbar, 30., 30.), Icon::GRID, Action::HomeGrid, 0,
                   m_grid, true, {}, uiText(u"Grid view"));
        iconButton(painter, buttons, RectF(right - 32., toolbar, 30., 30.), Icon::LIST, Action::HomeList, 0,
                   !m_grid, true, {}, uiText(u"List view"));
    }
    const double bottom = screen.bottom() - (compact ? 5. : 34.);
    const double buttonWidth = std::min(width / (learn ? 1. : 3.) - 4., 144.);
    auto footer = [&](double x, const char16_t* title, Action action, bool primary) {
        const RectF rect(x, bottom - 31., buttonWidth, 31.);
        windowTheme::fill(painter, rect, primary ? Color("#91C4F1") : track);
        textButton(painter, buttons, rect, title, action, 0, false, learn || scoreOperationsAvailable);
    };
    if (!learn) {
        footer(left, u"Amazing Grace", Action::Example, false);
        footer(right - 2. * buttonWidth - 5., u"New score", Action::NewScore, true);
        footer(right - buttonWidth, u"Open other…", Action::OpenScore, false);
    }
    if (learn) {
        navigation(2, Icon::QUESTION_MARK, Action::Handbook, u"Handbook", false);
    }
    const double status = notice.empty() || learn ? 0. : 24.;
    label(painter, RectF(left, bottom - 56., width, status), notice, 13, secondary);
    const double start = toolbar + (compact ? 38. : 65.);
    m_viewport = RectF(left, start, width, (learn ? screen.bottom() - 6. : bottom - 39. - status) - start);
    if (!m_viewport.isValid()) {
        return;
    }
    const auto& entries = recentTab ? recent : library;
    const auto query = librarySortKey(m_libraryQuery);
    std::vector<int> matches;
    std::vector<String> course;
    if (learn && m_advanced) {
        const auto description = russianInterface()
            ? u"Добро пожаловать в Освоение MuseScore — самый полный ресурс для изучения самого популярного в мире программного обеспечения для нотной записи! Меня зовут Марк Сабателла, и я помогаю разрабатывать, поддерживать и продвигать MuseScore с момента его первого выпуска более десяти лет назад.  \n\nНезависимо от того, начинаете ли вы работать с нотным программным обеспечением или являетесь опытным пользователем, стремящимся изучить передовые технологии гравировки и воспроизведения, мой ведущий онлайн-курс Освоение MuseScore охватывает все, что вам нужно знать, чтобы получить максимум от MuseScore. \n\nКроме того, Освоение MuseScore — это сообщество музыкантов, поддерживающих вас, с площадками для дискуссий, живыми трансляциями и другими сопутствующими курсами и услугами, которые помогут вам создавать свою лучшую музыку. Воспользуйтесь этой возможностью и изучите MuseScore у одного из самых признанных экспертов!\n\n(Примечание: Освоение MuseScore доступно только на английском языке)"
            : u"Welcome to Mastering MuseScore – the most comprehensive resource for learning the world’s most popular music notation software! My name is Marc Sabatella, and I have been helping develop, support, and promote MuseScore since its initial release over ten years ago.\n\nWhether you are just getting started with music notation software, or are a power user eager to explore advanced engraving and playback techniques, my flagship online course Mastering MuseScore covers everything you need to know to get the most out of MuseScore.\n\nIn addition, Mastering MuseScore features a supportive community of musicians, with discussion spaces, live streams, and other related courses and services to help you create your best music. Take advantage of this opportunity to learn MuseScore from one of its most recognized experts!\n\n(Note: Mastering MuseScore is available in English only)";
        if (query.empty() || librarySortKey(String(description) + u" Marc Sabatella " + uiText(u"Marc Sabatella")).contains(query)) {
            course = wrap(description, size_t(std::max(12., (width - 52.) / 7.6)));
        }
    } else if (learn) {
        for (size_t i = 0; i < std::size(videos); ++i) {
            if (query.empty() || librarySortKey(String(videos[i].title) + u" " + videos[i].author).contains(query)) {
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
    const double gap = compact ? 14. : learn ? 52. : 60.;
    const double available = std::max(1., width - scrollRailInset);
    const int columns = grid ? std::max(1, int((available + gap) / ((learn ? 244. : compact ? 118. : 172.) + gap))) : 1;
    const double tile = std::min(learn ? 252. : 172., (available + gap) / columns - gap);
    const double cover = tile * (learn ? 9. / 16. : 1.30);
    const double rowHeight = !grid ? 49. : cover + (learn ? 112. : 80.);
    const double contentHeight = course.empty() ? ((matches.size() + columns - 1) / columns) * rowHeight
                                                : 225. + 20. * course.size();
    m_maxOffset = std::max(0., contentHeight - m_viewport.height());
    m_offset = std::clamp(m_offset, 0., m_maxOffset);
    const double body = start - m_offset;
    painter.save();
    painter.setClipRect(m_viewport);
    if (!course.empty()) {
        painter.fillRect(RectF(left, body, available, contentHeight), Color("#F5F5F6"));
        const double portrait = compact ? 60. : 110.;
        coverImage(painter, RectF(left + 16., body + 16., portrait, portrait), instructor);
        const double x = left + portrait + 32.;
        label(painter, RectF(x, body + 21., right - x, 19.), u"Instructor", 12, secondary);
        heading(painter, RectF(x, body + 42., right - x, 32.), uiText(u"Marc Sabatella"), compact ? 16 : 22);
        label(painter, RectF(x, body + 76., right - x, 22.), u"Creator, Mastering MuseScore", 14, text);
        double y = body + 140.;
        for (const auto& line : course) {
            label(painter, RectF(left + 20., y, available - 40., 20.), line, 14, text);
            y += 20.;
        }
        textButton(painter, buttons, RectF(left + 16., y + 20., std::min(260., available - 32.), 34.),
                   u"Mastering MuseScore", Action::LearnCourse, 0, true, true, false, m_viewport);
    } else if (matches.empty()) {
        label(painter, m_viewport, learn ? u"No results found" : query.empty() && !recentTab
              ? u"Use File → Save to Library from an open score." : u"No scores match this search.", 14, secondary, AlignCenter);
    }
    for (size_t i = 0; i < matches.size(); ++i) {
        const int index = matches[i];
        const double x = left + (i % columns) * (tile + gap);
        const double y = body + (i / columns) * rowHeight;
        const RectF card(x, y, grid ? tile : available, rowHeight - 5.);
        if (!card.intersects(m_viewport)) {
            continue;
        }
        const auto action = recentTab ? Action::RecentScore : Action::LibraryScore;
        if (!grid) {
            scoreRow(painter, buttons, entries[index], card, m_viewport, action, index, scoreOperationsAvailable);
            continue;
        }
        const RectF page(x, y, tile, cover);
        if (learn) {
            const auto& video = videos[index];
            const auto coverIt = m_covers.find(index);
            if (coverIt != m_covers.end()) {
                coverImage(painter, page, coverIt->second);
            } else {
                windowTheme::fill(painter, page, Color("#D9DFE7"));
                drawEditorIcon(painter, page, Icon::PLAY_FILL, true);
            }
            double lineY = page.bottom() + 7.;
            for (const auto& line : wrap(video.title, size_t(std::max(6., tile / 8.6)), 2)) {
                heading(painter, RectF(x, lineY, tile, 21.), line, 16);
                lineY += 21.;
            }
            heading(painter, RectF(x, page.bottom() + 55., tile, 19.), String(video.author), 13);
            char duration[20];
            std::snprintf(duration, sizeof(duration), "%d:%02d", video.seconds / 60, video.seconds % 60);
            label(painter, RectF(x, page.bottom() + 78., tile, 18.), String::fromUtf8(duration), 13, secondary);
            buttons.push_back({ card.intersected(m_viewport), Action::LearnVideo, index, String(video.title) });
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
                label(painter, RectF(x, page.bottom() + 38., tile, 18.), dateLabel(entries[index].modified), 12, secondary, AlignCenter);
            }
            label(painter, RectF(x, page.bottom() + 12., tile, 23.), title, 14, text, AlignCenter);
            if (scoreOperationsAvailable) {
                buttons.push_back({ card.intersected(m_viewport), index < 0 ? Action::NewScore : action, std::max(index, 0), title });
            }
        }
    }
    painter.restore();
    drawListScrollBar(painter, m_viewport, contentHeight, m_offset, &buttons);
}
}

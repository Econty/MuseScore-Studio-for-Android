// SPDX-License-Identifier: GPL-3.0-only
#include "home_screen.h"
#include "interface_preferences.h"

#include <algorithm>
#include <array>
#include <utility>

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
    painter.fillRect(row, Color::WHITE);
    const RectF cover(row.left() + 5., row.top() + 3., 29., row.height() - 6.);
    if (entry.preview.isNull()) {
        painter.fillRect(cover.adjusted(5., 0., -5., 0.), Color("#E6EBF3"));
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

struct HelpTopic {
    const char16_t* title;
    std::array<const char16_t*, 3> lines;
};

constexpr HelpTopic topics[] = {
    { u"Open a score", { u"Choose Open on Home or File → Open.", u"Select a score in Android’s file picker.", u"It appears in Recent scores." } },
    { u"Start a new score", { u"Choose New score, then add instruments", u"or start with a template. Open Amazing", u"Grace to try editing an example." } },
    { u"Enter notes", { u"Choose a duration on the toolbar.", u"Turn on note input and tap the staff.", u"With a keyboard, press N to toggle it." } },
    { u"Navigate and play", { u"Drag to move and pinch to zoom.", u"Tap Play to hear your score. Downloaded", u"sounds are available offline." } },
    { u"Select in Timeline", { u"Open View → Timeline (F12). Tap an", u"instrument cell to select its measure.", u"Turn on Range and tap both endpoints." } },
    { u"Customize the editor", { u"Editing and Review save panel layouts.", u"Use Customize Note Input Toolbar in", u"View to choose the tools in each layout." } },
    { u"Keep scores in Library", { u"Use File → Save to Library to keep a", u"local copy. Open Library on Home to", u"browse or search your saved scores." } },
    { u"Save your work", { u"Use File → Save As to choose a name", u"and location in Android’s file picker.", u"Use File → Export for other formats." } }
};
}

void HomeScreen::show(Tab tab)
{
    if (m_tab != tab) {
        m_tab = tab;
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
                       bool scoreOperationsAvailable, const String& notice)
{
    if (!screen.isValid()) {
        m_viewport = {};
        return;
    }

    const Color text("#111132");
    const Color secondary("#55556E");
    const Color track("#D5DAE3");
    const double inset = std::clamp(screen.width() * .035, 12., 32.);
    const double left = screen.left() + inset;
    const double width = screen.width() - 2. * inset;
    const double tabWidth = std::min(138., (width - 12.) / 3.);
    const double tabsY = screen.top() + 6.;
    painter.fillRect(RectF(screen.left(), screen.top(), screen.width(), 44.), Color("#F5F5F6"));
    textButton(painter, buttons, RectF(left, tabsY, tabWidth, 32.), u"Recent scores", Action::HomeRecent, 0, m_tab == Tab::Recent);
    textButton(painter, buttons, RectF(left + tabWidth + 6., tabsY, tabWidth, 32.), u"Library", Action::HomeLibrary, 0, m_tab == Tab::Library);
    textButton(painter, buttons, RectF(left + 2. * (tabWidth + 6.), tabsY, tabWidth, 32.), u"Getting started", Action::HomeHelp,
               0, m_tab == Tab::Help);

    struct LibraryMatch {
        size_t index;
        String key;
    };
    std::vector<LibraryMatch> matches;
    if (m_tab == Tab::Library) {
        const auto query = librarySortKey(m_libraryQuery);
        for (size_t i = 0; i < library.size(); ++i) {
            auto key = librarySortKey(library[i].title);
            if (query.empty() || key.contains(query)) {
                matches.push_back({ i, std::move(key) });
            }
        }
        if (m_libraryByTitle) {
            std::stable_sort(matches.begin(), matches.end(), [](const auto& left, const auto& right) { return left.key < right.key; });
        }
    }
    constexpr double rowHeight = 38.;
    const double contentHeight = m_tab == Tab::Help ? std::size(topics) * 94.
                                 : m_tab == Tab::Library ? 52. + std::max(matches.size() * rowHeight, 48.)
                                 : 93. + std::max(recent.size() * rowHeight, 42.);
    const double statusHeight = notice.empty() ? 0. : 27.;
    if (statusHeight > 0.) {
        label(painter, RectF(left, screen.bottom() - statusHeight, width, statusHeight), notice, 13, secondary);
    }
    m_viewport = RectF(left, screen.top() + 46., width, std::max(0., screen.height() - 51. - statusHeight));
    if (!m_viewport.isValid()) {
        return;
    }
    m_maxOffset = std::max(0., contentHeight - m_viewport.height());
    m_offset = std::clamp(m_offset, 0., m_maxOffset);
    const double body = m_viewport.top() - m_offset;
    const double contentWidth = width - (m_maxOffset > 0. ? 11. : 0.);
    painter.save();
    painter.setClipRect(m_viewport);
    if (m_tab == Tab::Help) {
        for (size_t i = 0; i < std::size(topics); ++i) {
            const double y = body + i * 94.;
            const RectF card(left, y + 3., contentWidth, 87.);
            if (!card.intersects(m_viewport)) {
                continue;
            }
            painter.fillRect(card, Color::WHITE);
            label(painter, card.adjusted(10., 2., -10., -62.), topics[i].title, 15, text);
            for (size_t line = 0; line < topics[i].lines.size(); ++line) {
                label(painter, RectF(left + 10., y + 29. + line * 17., contentWidth - 20., 17.),
                      topics[i].lines[line], 13, secondary);
            }
        }
    } else if (m_tab == Tab::Library) {
        const double orderWidth = std::min(126., contentWidth / 3.);
        const RectF search(left, body + 5., contentWidth - orderWidth - 6., 33.);
        const RectF order(search.right() + 6., search.top(), orderWidth, search.height());
        painter.fillRect(search, Color::WHITE);
        painter.fillRect(order, Color::WHITE);
        textButton(painter, buttons, search, m_libraryQuery.empty() ? uiText(u"Search scores…") : uiText(u"Search:") + u" " + m_libraryQuery,
                   Action::LibrarySearch, 0, false, true, true, m_viewport);
        textButton(painter, buttons, order, m_libraryByTitle ? u"Order: A–Z" : u"Order: Recent", Action::LibrarySort,
                   0, false, true, false, m_viewport);
        if (matches.empty()) {
            label(painter, RectF(left, body + 48., contentWidth, 32.),
                  m_libraryQuery.empty() ? u"Use File → Save to Library from an open score." : u"No scores match this search.", 13, secondary);
        }
        for (size_t row = 0; row < matches.size(); ++row) {
            const RectF bounds(left, body + 47. + row * rowHeight, contentWidth, rowHeight - 3.);
            if (bounds.intersects(m_viewport)) {
                const size_t index = matches[row].index;
                scoreRow(painter, buttons, library[index], bounds, m_viewport, Action::LibraryScore, index, scoreOperationsAvailable);
            }
        }
    } else {
        const double cardWidth = std::min(172., (contentWidth - 16.) / 3.);
        const RectF create(left, body + 8., cardWidth, 36.);
        const RectF open(left + cardWidth + 8., body + 8., cardWidth, 36.);
        const RectF example(left + 2. * (cardWidth + 8.), body + 8., cardWidth, 36.);
        painter.fillRect(create, Color::WHITE);
        painter.fillRect(open, Color::WHITE);
        painter.fillRect(example, Color::WHITE);
        textButton(painter, buttons, create, u"New score…", Action::NewScore, 0, true, scoreOperationsAvailable, false, m_viewport);
        textButton(painter, buttons, open, u"Open…", Action::OpenScore, 0, false, scoreOperationsAvailable, false, m_viewport);
        textButton(painter, buttons, example, u"Amazing Grace", Action::Example, 0, false, scoreOperationsAvailable, false, m_viewport);
        label(painter, RectF(left, body + 48., contentWidth, 34.), u"Recent scores", 17, text);
        if (recent.empty()) {
            label(painter, RectF(left, body + 82., contentWidth, 24.), u"Open a score with the file picker.", 13, secondary);
            label(painter, RectF(left, body + 103., contentWidth, 24.), u"Find instructions under Getting started.", 13, secondary);
        }
        for (size_t i = 0; i < recent.size(); ++i) {
            const RectF bounds(left, body + 85. + i * rowHeight, contentWidth, rowHeight - 3.);
            if (!bounds.intersects(m_viewport)) {
                continue;
            }
            scoreRow(painter, buttons, recent[i], bounds, m_viewport, Action::RecentScore, i, scoreOperationsAvailable);
        }
    }
    painter.restore();
    if (m_maxOffset > 0.) {
        const double thumbHeight = std::min(m_viewport.height(), std::max(20., m_viewport.height() * m_viewport.height() / contentHeight));
        const double thumbY = m_viewport.top() + (m_viewport.height() - thumbHeight) * m_offset / m_maxOffset;
        painter.fillRect(RectF(m_viewport.right() - 5., m_viewport.top(), 4., m_viewport.height()), track);
        painter.fillRect(RectF(m_viewport.right() - 5., thumbY, 4., thumbHeight), Color("#9CA6BB"));
    }
}
}

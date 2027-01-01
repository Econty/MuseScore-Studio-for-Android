// SPDX-License-Identifier: GPL-3.0-only
#include "score_session.h"

#include <algorithm>
#include <chrono>

#include "engraving/dom/masterscore.h"
#include "engraving/dom/text.h"
#include "engraving/editing/editscoreproperties.h"

namespace muse::android {
using namespace mu::engraving;

namespace {
bool isCustomProjectTag(const String& name)
{
    const auto matches = [&](const auto& field) { return name == field.tag; };
    return name != u"platform" && name != u"sourceRevisionId" && name != u"audioComUrl"
           && !std::ranges::any_of(scoreMetadataFields, matches) && !std::ranges::any_of(scoreProjectDetailFields, matches);
}
}

bool validCustomMetadataName(const String& name)
{
    if (name.empty() || name.size() > 256 || name != name.trimmed() || !isCustomProjectTag(name)) {
        return false;
    }
    for (size_t i = 0; i < name.size(); ++i) {
        if (name[i] < u' ' || name[i] == u'\uFFFE' || name[i] == u'\uFFFF') {
            return false;
        }
    }
    return true;
}

bool validProjectCreationDate(const String& value)
{
    if (value.empty()) {
        return true;
    }
    if (value.size() != 10 || value[4] != u'-' || value[7] != u'-') {
        return false;
    }
    for (size_t i = 0; i < value.size(); ++i) {
        if (i != 4 && i != 7 && (value[i] < u'0' || value[i] > u'9')) {
            return false;
        }
    }
    const int year = (value[0] - u'0') * 1000 + (value[1] - u'0') * 100 + (value[2] - u'0') * 10 + value[3] - u'0';
    const unsigned month = (value[5] - u'0') * 10 + value[6] - u'0';
    const unsigned day = (value[8] - u'0') * 10 + value[9] - u'0';
    return year != 0 && std::chrono::year_month_day(std::chrono::year(year), std::chrono::month(month), std::chrono::day(day)).ok();
}

ScoreMetadata ScoreSession::metadata() const
{
    ScoreMetadata info;
    if (m_masterScore) {
        for (const auto& field : scoreMetadataFields) {
            info.*(field.value) = m_masterScore->metaTag(field.tag);
        }
    }
    return info;
}

bool ScoreSession::setMetadata(const ScoreMetadata& info)
{
    if (!m_score || m_score->readOnly() || m_masterScore->readOnly() || info == metadata()) {
        return false;
    }
    applyMetadata(info, false);
    return true;
}

ScoreProjectMetadata ScoreSession::projectMetadata() const
{
    ScoreProjectMetadata info { metadata(), {}, {} };
    if (m_masterScore) {
        for (const auto& field : scoreProjectDetailFields) {
            info.details.*(field.value) = m_masterScore->metaTag(field.tag);
        }
        for (const auto& [name, value] : m_masterScore->metaTags()) {
            if (isCustomProjectTag(name)) {
                info.custom.emplace(name, value);
            }
        }
    }
    return info;
}

bool ScoreSession::setProjectMetadata(const ScoreProjectMetadata& info)
{
    if (!m_score || m_score->readOnly() || m_masterScore->readOnly()) {
        return false;
    }
    const auto before = projectMetadata();
    if (before == info || (before.details.creationDate != info.details.creationDate && !validProjectCreationDate(info.details.creationDate))) {
        return false;
    }
    for (const auto& entry : info.custom) {
        if (!before.custom.contains(entry.first) && !validCustomMetadataName(entry.first)) {
            return false;
        }
    }
    applyMetadata(info.basic, false, &info);
    return true;
}

void ScoreSession::applyNewScoreMetadata(const ScoreMetadata& info)
{
    if (info != ScoreMetadata{}) {
        applyMetadata(info, true);
    }
}

void ScoreSession::applyMetadata(const ScoreMetadata& info, bool newScore, const ScoreProjectMetadata* project)
{
    // An explicitly supplied title, even one identical to a UI key, is user metadata.
    if ((!newScore || !info.title.empty()) && (newScore || info.title != m_masterScore->metaTag(u"workTitle")))
        m_untitledTitleFallback = false;
    auto tags = m_masterScore->metaTags();
    for (const auto& field : scoreMetadataFields) {
        const auto& value = info.*(field.value);
        if ((!newScore || !value.empty()) && value != m_masterScore->metaTag(field.tag)) {
            tags.insert_or_assign(field.tag, value);
        }
    }
    if (project) {
        for (const auto& field : scoreProjectDetailFields) {
            const auto& value = project->details.*(field.value);
            if (value != m_masterScore->metaTag(field.tag)) {
                tags.insert_or_assign(field.tag, value);
            }
        }
        std::erase_if(tags, [&](const auto& entry) { return isCustomProjectTag(entry.first) && !project->custom.contains(entry.first); });
        for (const auto& [name, value] : project->custom) {
            tags.insert_or_assign(name, value);
        }
    }
    edit("Edit project properties", [&] {
        if (tags != m_masterScore->metaTags()) {
            m_masterScore->undo(new ChangeMetaTags(m_masterScore.get(), tags));
        }
        if (!newScore) {
            return;
        }
        const std::pair<TextStyleType, const String&> titleFields[] {
            { TextStyleType::TITLE, info.title },
            { TextStyleType::SUBTITLE, info.subtitle },
            { TextStyleType::COMPOSER, info.composer },
            { TextStyleType::LYRICIST, info.lyricist },
        };
        for (const auto& [style, value] : titleFields) {
            if (value.empty()) {
                continue;
            }
            TextBase* text = m_masterScore->getText(style);
            if (!text) {
                text = m_masterScore->addText(style);
            }
            if (text) {
                text->undoChangeProperty(Pid::TEXT, TextBase::plainToXmlText(value));
            }
        }
    });
}
}

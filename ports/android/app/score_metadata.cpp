// SPDX-License-Identifier: GPL-3.0-only
#include "score_session.h"

#include "engraving/dom/masterscore.h"
#include "engraving/dom/text.h"
#include "engraving/editing/editscoreproperties.h"

namespace muse::android {
using namespace mu::engraving;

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

void ScoreSession::applyNewScoreMetadata(const ScoreMetadata& info)
{
    if (info != ScoreMetadata{}) {
        applyMetadata(info, true);
    }
}

void ScoreSession::applyMetadata(const ScoreMetadata& info, bool newScore)
{
    auto tags = m_masterScore->metaTags();
    for (const auto& field : scoreMetadataFields) {
        const auto& value = info.*(field.value);
        if ((!newScore || !value.empty()) && value != m_masterScore->metaTag(field.tag)) {
            tags.insert_or_assign(field.tag, value);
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

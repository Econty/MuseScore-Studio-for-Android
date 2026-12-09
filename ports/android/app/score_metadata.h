// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <map>

#include "global/types/string.h"

namespace muse::android {
struct ScoreMetadata {
    String title;
    String subtitle;
    String composer;
    String lyricist;
    String arranger;
    String translator;
    String copyright;
    String source;

    bool operator==(const ScoreMetadata&) const = default;
};

struct ScoreMetadataField {
    const char16_t* tag;
    const char16_t* label;
    String ScoreMetadata::* value;
};

struct ScoreProjectDetails {
    String creationDate;
    String workNumber;
    String movementTitle;
    String movementNumber;
    bool operator==(const ScoreProjectDetails&) const = default;
};

struct ScoreProjectMetadata {
    ScoreMetadata basic;
    ScoreProjectDetails details;
    std::map<String, String> custom;
    bool operator==(const ScoreProjectMetadata&) const = default;
};

struct ScoreProjectDetailField {
    const char16_t* tag;
    const char16_t* label;
    String ScoreProjectDetails::* value;
};

inline constexpr ScoreProjectDetailField scoreProjectDetailFields[] {
    { u"creationDate", u"Creation date", &ScoreProjectDetails::creationDate },
    { u"workNumber", u"Work number", &ScoreProjectDetails::workNumber },
    { u"movementTitle", u"Movement title", &ScoreProjectDetails::movementTitle },
    { u"movementNumber", u"Movement number", &ScoreProjectDetails::movementNumber },
};

bool validProjectCreationDate(const String& value);
bool validCustomMetadataName(const String& name);

inline constexpr ScoreMetadataField scoreMetadataFields[] {
    { u"workTitle", u"Title", &ScoreMetadata::title },
    { u"subtitle", u"Subtitle", &ScoreMetadata::subtitle },
    { u"composer", u"Composer", &ScoreMetadata::composer },
    { u"lyricist", u"Lyricist", &ScoreMetadata::lyricist },
    { u"copyright", u"Copyright", &ScoreMetadata::copyright },
    { u"arranger", u"Arranger", &ScoreMetadata::arranger },
    { u"translator", u"Translator", &ScoreMetadata::translator },
    { u"source", u"Source", &ScoreMetadata::source },
};
}

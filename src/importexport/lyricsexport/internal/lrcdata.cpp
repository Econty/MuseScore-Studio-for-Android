/*
 * SPDX-License-Identifier: GPL-3.0-only
 * MuseScore-Studio-CLA-applies
 *
 * MuseScore Studio
 * Music Composition & Notation
 *
 * Copyright (C) 2025 MuseScore Limited and others
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#include "lrcdata.h"

#include <map>
#include <optional>
#include <string_view>
#include <utility>

#include "engraving/dom/lyrics.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/repeatlist.h"

using namespace muse;
using namespace mu::engraving;

namespace mu::iex::lrcexport {
namespace {
using Verse = std::pair<track_idx_t, int>;

std::optional<Verse> firstVerse(const RepeatList& repeats)
{
    std::optional<Verse> first;
    for (const RepeatSegment* repeat : repeats) {
        for (const MeasureBase* measure : repeat->measureList()) {
            if (!measure->isMeasure()) {
                continue;
            }
            for (const Segment* segment = toMeasure(measure)->first(SegmentType::ChordRest);
                 segment; segment = segment->next(SegmentType::ChordRest)) {
                for (const EngravingItem* item : segment->elist()) {
                    if (!item || !item->isChordRest()) {
                        continue;
                    }
                    for (const Lyrics* lyrics : toChordRest(item)->lyrics()) {
                        const Verse verse(item->track(), lyrics->subtype());
                        if ((!first || verse < *first) && !lyrics->plainText().empty()) {
                            if (verse == Verse(0, 0)) {
                                return verse;
                            }
                            first = verse;
                        }
                    }
                }
            }
        }
    }
    return first;
}

String timestamp(double milliseconds)
{
    const int64_t centiseconds = static_cast<int64_t>(milliseconds / 10);
    const auto twoDigits = [](int64_t value) {
        return (value < 10 ? String(u"0") : String()) + String::number(value);
    };
    return twoDigits(centiseconds / 6000) + u":" + twoDigits(centiseconds / 100 % 60) + u"."
           + twoDigits(centiseconds % 100);
}
}

String lrcMetadata(const Score& score)
{
    String result;
    const String title = score.metaTag(u"workTitle");
    const String artist = score.metaTag(u"composer");
    if (!title.empty()) {
        result += u"[ti:" + title + u"]\n";
    }
    if (!artist.empty()) {
        result += u"[ar:" + artist + u"]\n";
    }
    return result;
}

String lrcLyrics(const Score& score, bool enhanced)
{
    const RepeatList& repeats = score.repeatList();
    const auto verse = firstVerse(repeats);
    if (!verse) {
        return {};
    }
    std::map<double, String> lines;
    for (const RepeatSegment* repeat : repeats) {
        const int tickOffset = repeat->utick - repeat->tick;
        for (const MeasureBase* measure : repeat->measureList()) {
            if (!measure->isMeasure()) {
                continue;
            }
            for (const Segment* segment = toMeasure(measure)->first(SegmentType::ChordRest);
                 segment; segment = segment->next(SegmentType::ChordRest)) {
                const EngravingItem* item = segment->element(verse->first);
                if (!item || !item->isChordRest()) {
                    continue;
                }
                for (const Lyrics* lyrics : toChordRest(item)->lyrics()) {
                    if (lyrics->subtype() != verse->second) {
                        continue;
                    }
                    String text = lyrics->plainText();
                    if (!text.empty()) {
                        const double time = score.utick2utime(lyrics->tick().ticks() + tickOffset) * 1000;
                        lines.insert_or_assign(time, std::move(text));
                    }
                }
            }
        }
    }
    String result;
    for (auto& [time, text] : lines) {
        const auto tag = timestamp(time);
        result += u"[" + tag + u"]";
        if (enhanced) {
            for (const char16_t space : std::u16string_view(u" \t\r\n\f\v\u00A0")) {
                text.replace(space, u'-');
            }
            result += u" <" + tag + u"> ";
        }
        result += text + u"\n";
    }
    return result;
}
}

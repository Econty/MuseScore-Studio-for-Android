// SPDX-License-Identifier: GPL-3.0-only
#include "braille_music.h"
#include "score_session.h"

#include <cstdlib>
#include "engraving/dom/chord.h"
#include "engraving/dom/note.h"
#include "engraving/dom/pitchspelling.h"
#include "engraving/dom/score.h"
#include "engraving/dom/utils.h"

namespace muse::android {
using namespace mu::engraving;

String ScoreSession::selectedNoteDescription() const
{
    const auto* selection = m_score ? m_score->selection().element() : nullptr;
    const auto* note = selection && selection->isNote() ? toNote(selection)
                       : selection && selection->isChord() ? toChord(selection)->upNote() : nullptr;
    if (note) {
        return pitch2string(note->epitch(), static_cast<int>(tpc2alter(note->tpc())) < 0);
    }
    return selection ? selection->translatedSubtypeUserName() : String();
}

String ScoreSession::selectedBraille() const
{
    if (!m_score) {
        return {};
    }
    const auto* cr = m_score->selection().firstChordRest();
    if (!cr) {
        return {};
    }
    const auto* item = m_score->selection().element();
    const auto* note = item && item->isNote() ? toNote(item) : cr->isChord() ? toChord(cr)->upNote() : nullptr;
    size_t value = 0;
    bool shortValues = false;
    switch (cr->durationType().type()) {
    case DurationType::V_MEASURE: case DurationType::V_WHOLE: value = 0; break;
    case DurationType::V_HALF: value = 1; break;
    case DurationType::V_QUARTER: value = 2; break;
    case DurationType::V_EIGHTH: value = 3; break;
    case DurationType::V_16TH: shortValues = true; value = 0; break;
    case DurationType::V_32ND: shortValues = true; value = 1; break;
    case DurationType::V_64TH: shortValues = true; value = 2; break;
    case DurationType::V_128TH: shortValues = true; value = 3; break;
    default: return {};
    }
    String cells;
    const auto appendDots = [&cells](std::string_view dots) { cells += brailleCharacter(brailleDots(dots)); };
    if (shortValues) {
        cells += u"⠠⠣⠂";
    }
    if (note) {
        if (!tpcIsValid(note->tpc())) {
            return {};
        }
        const auto alter = static_cast<int>(tpc2alter(note->tpc()));
        const int octave = (note->epitch() - alter) / 12 - 1;
        const int step = tpc2step(note->tpc());
        constexpr std::array<std::u16string_view, 9> octaveSigns { u"⠈⠈", u"⠈", u"⠘", u"⠸", u"⠐", u"⠨", u"⠰", u"⠠", u"⠠⠠" };
        if (octave < 0 || static_cast<size_t>(octave) >= octaveSigns.size() || step < 0 || step >= 7 || std::abs(alter) > 2) {
            return {};
        }
        for (int i = 0; i < std::abs(alter); ++i) {
            appendDots(alter < 0 ? "126" : "146");
        }
        for (const auto sign : octaveSigns[octave]) {
            cells += sign;
        }
        cells += brailleCharacter(brailleEighths[step] | brailleValueDots[value]);
    } else {
        cells += brailleCharacter(brailleRests[value]);
    }
    for (int i = 0; i < cr->dots(); ++i) {
        appendDots("3");
    }
    return cells;
}
}

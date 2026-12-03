// SPDX-License-Identifier: GPL-3.0-only
#include "score_drumset.h"

#include <algorithm>
#include <bitset>
#include <unordered_set>

#include "engraving/dom/chordrest.h"
#include "engraving/dom/instrument.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/part.h"
#include "engraving/dom/score.h"
#include "engraving/dom/staff.h"
#include "engraving/editing/editpart.h"
#include "engraving/rw/xmlreader.h"
#include "engraving/rw/xmlwriter.h"
#include "global/io/buffer.h"
#include "score_session.h"

namespace muse::android {
namespace {
using namespace mu::engraving;

struct DrumsetTarget {
    const Part* part;
    int tick;
    const Instrument* instrument;
};

std::optional<DrumsetTarget> drumsetTarget(const Score* score)
{
    if (!score || score->readOnly()) {
        return std::nullopt;
    }
    const auto& selection = score->selection();
    const Part* part = nullptr;
    Fraction tick(0, 1);
    if (selection.isRange()) {
        if (selection.staffStart() >= score->nstaves() || selection.staffEnd() > score->nstaves()
            || selection.staffStart() >= selection.staffEnd()) {
            return std::nullopt;
        }
        part = score->staff(selection.staffStart())->part();
        if (part != score->staff(selection.staffEnd() - 1)->part()) {
            return std::nullopt;
        }
        tick = selection.tickStart();
    } else if (const auto* item = selection.element()) {
        if (!item->staff()) {
            return std::nullopt;
        }
        part = item->staff()->part();
        tick = item->tick();
    } else if (selection.isNone() && score->parts().size() == 1) {
        part = score->parts().front();
    }
    if (!part) {
        return std::nullopt;
    }
    const auto& instruments = part->instruments();
    auto it = instruments.upper_bound(tick.ticks());
    if (it == instruments.begin()) {
        return std::nullopt;
    }
    --it;
    const auto* instrument = it->second;
    if (!instrument || !instrument->useDrumset() || !instrument->drumset()) {
        return std::nullopt;
    }
    return DrumsetTarget { part, it->first, instrument };
}

bool validDrumset(const Drumset& drumset)
{
    if (drumset.percussionPanelColumns() < 1 || drumset.percussionPanelColumns() > DRUM_INSTRUMENTS) {
        return false;
    }
    bool hasSound = false;
    for (int pitch = 0; pitch < DRUM_INSTRUMENTS; ++pitch) {
        if (!drumset.isValid(pitch)) {
            continue;
        }
        const auto& drum = drumset.drum(pitch);
        if (drum.name.trimmed().empty() || drum.line < -127 || drum.line > 127 || drum.voice < 0 || static_cast<size_t>(drum.voice) >= VOICES
            || drum.notehead < NoteHeadGroup::HEAD_NORMAL || drum.notehead >= NoteHeadGroup::HEAD_GROUPS
            || drum.panelColumn < -1 || drum.panelColumn > 127 || drum.panelRow < -1 || drum.panelRow > 127
            || (drum.stemDirection != DirectionV::AUTO && drum.stemDirection != DirectionV::UP && drum.stemDirection != DirectionV::DOWN)
            || std::any_of(drum.variants.begin(), drum.variants.end(), [](const auto& variant) {
                return variant.pitch < 0 || variant.pitch >= DRUM_INSTRUMENTS;
            })) {
            return false;
        }
        hasSound = true;
    }
    return hasSound;
}
}

const mu::engraving::Drumset* ScoreSession::drumset() const
{
    const auto target = drumsetTarget(m_score);
    return target ? target->instrument->drumset() : nullptr;
}

bool ScoreSession::enterDrumShortcut(char16_t key)
{
    if (!m_score || m_score->readOnly() || !m_score->noteEntryMode() || key < u'A' || key > u'Z') {
        return false;
    }
    auto& input = m_score->inputState();
    const auto* kit = input.isValid() ? input.drumset() : nullptr;
    if (!kit) {
        return false;
    }
    const auto pitch = kit->pitchForShortcut(String(Char(key)));
    if (!kit->isValid(pitch)) {
        return false;
    }
    if (input.usingNoteEntryMethod(NoteEntryMethod::BY_DURATION)) {
        NoteVal note;
        note.pitch = pitch;
        note.headGroup = kit->noteHead(pitch);
        input.setDrumNote(pitch);
        input.setVoice(kit->voice(pitch));
        input.setNotes({ note });
        input.setRest(false);
    } else {
        edit("Enter drum note", [&] { m_score->cmdAddPitch({ .drumPitch = pitch }, false, false); });
    }
    return true;
}

bool ScoreSession::applyDrumset(const mu::engraving::Drumset& drumset)
{
    const auto target = drumsetTarget(m_score);
    if (!target || !validDrumset(drumset)) {
        return false;
    }
    const auto id = target->part->id();
    std::unordered_set<Instrument*> updated;
    edit("Edit drumset", [&] {
        for (auto* score : m_masterScore->scoreList()) {
            Part* linkedPart = score->partById(id);
            if (!linkedPart) {
                continue;
            }
            const auto it = linkedPart->instruments().find(target->tick);
            if (it == linkedPart->instruments().end()) {
                continue;
            }
            auto* instrument = it->second;
            if (!instrument || instrument->id() != target->instrument->id() || !instrument->drumset()
                || *instrument->drumset() == drumset || !updated.insert(instrument).second) {
                continue;
            }
            score->undo(new ChangeDrumset(instrument, drumset, linkedPart));
        }
    });
    return true;
}

std::optional<mu::engraving::Drumset> readDrumset(const ByteArray& data)
{
    if (data.empty() || data.size() > maxDrumsetFileSize) {
        return std::nullopt;
    }
    XmlReader xml(data);
    if (xml.isError() || !xml.readNextStartElement() || xml.name() != "museScore") {
        return std::nullopt;
    }
    Drumset draft;
    std::bitset<DRUM_INSTRUMENTS> existing;
    while (xml.readNextStartElement()) {
        if (xml.name() == "Drum") {
            const int pitch = xml.intAttribute("pitch", -1);
            if (pitch < 0 || pitch >= DRUM_INSTRUMENTS || existing.test(pitch)) {
                return std::nullopt;
            }
            existing.set(pitch);
            draft.loadDrum(xml);
            if (!draft.isValid(pitch)) {
                return std::nullopt;
            }
        } else if (xml.name() == "percussionPanelColumns") {
            const auto columns = xml.readInt();
            if (columns < 1 || columns > DRUM_INSTRUMENTS) {
                return std::nullopt;
            }
            draft.setPercussionPanelColumns(static_cast<size_t>(columns));
        } else {
            xml.skipCurrentElement();
        }
    }
    if (xml.isError() || !validDrumset(draft)) {
        return std::nullopt;
    }
    return draft;
}

ByteArray writeDrumset(const mu::engraving::Drumset& drumset)
{
    ByteArray bytes;
    if (validDrumset(drumset)) {
        io::Buffer buffer(&bytes);
        if (buffer.open(io::IODevice::WriteOnly)) {
            XmlWriter xml(&buffer);
            xml.startDocument();
            xml.startElement("museScore", { { "version", Constants::MSC_VERSION_STR } });
            drumset.save(xml);
            xml.endElement();
            xml.flush();
        }
    }
    return bytes;
}
}

// SPDX-License-Identifier: GPL-3.0-only
#include "window_theme.h"
#include "score_drumset.h"

#include <algorithm>
#include <bitset>
#include <unordered_set>

#include "draw/painter.h"
#include "engraving/dom/chordrest.h"
#include "engraving/dom/instrument.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/note.h"
#include "engraving/dom/part.h"
#include "engraving/dom/score.h"
#include "engraving/dom/staff.h"
#include "engraving/editing/editpart.h"
#include "engraving/iengravingfont.h"
#include "engraving/infrastructure/smufl.h"
#include "engraving/rw/xmlreader.h"
#include "engraving/rw/xmlwriter.h"
#include "global/io/buffer.h"
#include "score_session.h"

namespace muse::android {
namespace {
using namespace mu::engraving;

constexpr NoteHeadGroup headGroups[] {
    NoteHeadGroup::HEAD_NORMAL, NoteHeadGroup::HEAD_CROSS, NoteHeadGroup::HEAD_PLUS, NoteHeadGroup::HEAD_XCIRCLE,
    NoteHeadGroup::HEAD_WITHX, NoteHeadGroup::HEAD_TRIANGLE_UP, NoteHeadGroup::HEAD_TRIANGLE_DOWN, NoteHeadGroup::HEAD_SLASH,
    NoteHeadGroup::HEAD_SLASHED1, NoteHeadGroup::HEAD_SLASHED2, NoteHeadGroup::HEAD_DIAMOND, NoteHeadGroup::HEAD_DIAMOND_OLD,
    NoteHeadGroup::HEAD_CIRCLED, NoteHeadGroup::HEAD_CIRCLED_LARGE, NoteHeadGroup::HEAD_LARGE_ARROW, NoteHeadGroup::HEAD_DO,
    NoteHeadGroup::HEAD_RE, NoteHeadGroup::HEAD_MI, NoteHeadGroup::HEAD_FA, NoteHeadGroup::HEAD_LA, NoteHeadGroup::HEAD_TI,
    NoteHeadGroup::HEAD_HEAVY_CROSS, NoteHeadGroup::HEAD_HEAVY_CROSS_HAT, NoteHeadGroup::HEAD_SWISS_RUDIMENTS_FLAM,
    NoteHeadGroup::HEAD_SWISS_RUDIMENTS_DOUBLE, NoteHeadGroup::HEAD_CUSTOM
};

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

std::span<const mu::engraving::NoteHeadGroup> drumHeadGroups()
{
    return headGroups;
}

const std::vector<mu::engraving::SymId>& drumHeadSymbols()
{
    static const auto symbols = [] {
        constexpr const char16_t* ranges[] {
            u"Noteheads", u"Round and square noteheads", u"Slash noteheads",
            u"Shape note noteheads", u"Shape note noteheads supplement", u"Techniques noteheads"
        };
        std::vector<SymId> result {
            SymId::noteheadBlack, SymId::noteheadHalf, SymId::noteheadWhole, SymId::noteheadDoubleWhole,
            SymId::noteheadXBlack, SymId::noteheadDiamondBlack, SymId::noteheadTriangleUpBlack,
            SymId::noteheadSlashHorizontalEnds, SymId::noteheadCircleX
        };
        std::unordered_set<SymId> included(result.begin(), result.end());
        const auto& smufl = Smufl::smuflRanges();
        for (const auto* range : ranges) {
            const auto it = smufl.find(String(range));
            if (it != smufl.end()) {
                for (const auto symbol : it->second) {
                    if (symbol != SymId::noteheadParenthesisLeft && symbol != SymId::noteheadParenthesisRight
                        && symbol != SymId::noteheadParenthesis && symbol != SymId::noteheadNull && included.insert(symbol).second) {
                        result.push_back(symbol);
                    }
                }
            }
        }
        return result;
    }();
    return symbols;
}

mu::engraving::SymId drumHeadSymbol(const mu::engraving::DrumInstrument& drum, mu::engraving::NoteHeadType duration)
{
    if (duration < NoteHeadType::HEAD_WHOLE || duration >= NoteHeadType::HEAD_TYPES) {
        return SymId::noSym;
    }
    if (drum.notehead == NoteHeadGroup::HEAD_CUSTOM) {
        return drum.noteheads[static_cast<size_t>(duration)];
    }
    if (drum.notehead < NoteHeadGroup::HEAD_NORMAL || drum.notehead >= NoteHeadGroup::HEAD_GROUPS) {
        return SymId::noSym;
    }
    const auto symbol = Note::noteHead(drum.stemDirection == DirectionV::UP ? 1 : 0, drum.notehead, duration);
    return symbol == SymId::noSym ? Note::noteHead(0, NoteHeadGroup::HEAD_NORMAL, duration) : symbol;
}

void setDrumHeadGroup(mu::engraving::DrumInstrument& drum, mu::engraving::NoteHeadGroup group)
{
    if (group == NoteHeadGroup::HEAD_CUSTOM && drum.notehead != group) {
        for (size_t i = 0; i < drum.noteheads.size(); ++i) {
            drum.noteheads[i] = drumHeadSymbol(drum, static_cast<NoteHeadType>(i));
        }
    }
    drum.notehead = group;
}

bool setDrumVariant(mu::engraving::DrumInstrument& drum, std::optional<size_t> index,
                    const mu::engraving::DrumInstrumentVariant& rule)
{
    if (rule.pitch < 0 || rule.pitch >= DRUM_INSTRUMENTS || rule.tremolo < TremoloType::INVALID_TREMOLO
        || rule.tremolo > TremoloType::C64 || (index && *index >= drum.variants.size())) {
        return false;
    }
    const auto sameTrigger = [&](const auto& variant) {
        return variant.tremolo == rule.tremolo && variant.articulationName == rule.articulationName;
    };
    if ((!index || !sameTrigger(drum.variants[*index])) && std::any_of(drum.variants.begin(), drum.variants.end(), sameTrigger)) {
        return false;
    }
    if (index) {
        drum.variants[*index] = rule;
    } else {
        drum.addVariant(rule);
    }
    return true;
}

const mu::engraving::Drumset* ScoreSession::drumset() const
{
    const auto target = drumsetTarget(m_score);
    return target ? target->instrument->drumset() : nullptr;
}

void ScoreSession::paintEngravingSymbol(draw::Painter& painter, mu::engraving::SymId symbol, const RectF& bounds) const
{
    if (!m_score || symbol <= SymId::noSym || symbol >= SymId::lastSym || !bounds.isValid()) {
        return;
    }
    const auto font = m_score->engravingFont();
    if (!font) {
        return;
    }
    const auto box = font->bbox(symbol, 1.);
    if (!box.isValid()) {
        return;
    }
    const double scale = std::min({ 1., bounds.width() / box.width(), bounds.height() / box.height() });
    painter.save();
    painter.setPen(windowTheme::title);
    font->draw(symbol, &painter, scale, bounds.center() - box.center() * scale);
    painter.restore();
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

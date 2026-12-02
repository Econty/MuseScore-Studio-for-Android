// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "draw/types/geometry.h"
#include "global/types/bytearray.h"
#include "global/types/ret.h"
#include "global/types/string.h"

namespace muse::draw {
class Painter;
}
namespace mu::engraving {
class MasterScore;
class InputState;
enum class Pad : char;
enum class NoteEntryMethod : char;
enum class AccidentalType : unsigned char;
enum class SymId;
enum class ClefType : signed char;
enum class DynamicType : unsigned char;
}

#include "score_playback.h"

namespace muse::android {
using AssetReader = std::function<ByteArray(const std::string&)>;

Ret initializeEngraving(const AssetReader& readAsset, const std::string& dataPath);

enum class ScoreTemplate { TrebleClef, Piano };

struct NoteInputCursor {
    size_t page;
    RectF rect;
    size_t voice;
};

class ScoreSession
{
public:
    ScoreSession();
    ~ScoreSession();

    Ret openScore(const std::string& name, const ByteArray& contents);
    Ret openExample();
    Ret newScore(ScoreTemplate scoreTemplate);
    size_t pageCount() const;
    SizeF pageSize(size_t index) const;
    String title() const;
    String composer() const;
    void paintPage(draw::Painter& painter, size_t index, const RectF& visible = {}) const;
    uint64_t paintRevision() const { return m_paintRevision; }
    std::vector<NoteEvent> noteEvents() const;
    std::shared_ptr<const ScorePlayback> playbackEvents() const;
    bool selectItem(size_t page, const PointF& position, double radius, bool notesOnly = false);
    bool hasSelectedNote() const;
    void transposeSelectedNote(bool up);
    void undoRedo(bool undo);
    bool canUndo() const;
    bool canRedo() const;
    bool hasUnsavedChanges() const;
    void markSaved(const ByteArray& archive = {});
    bool hasSelection() const;

    const mu::engraving::InputState* inputState() const;
    bool startNoteInput(mu::engraving::NoteEntryMethod method, size_t page);
    void endNoteInput();
    std::optional<NoteInputCursor> noteInputCursor() const;
    Ret putNote(size_t page, const PointF& position, bool addToChord = false);
    void enterNote(int note, bool addToChord, size_t page);
    void enterRest(size_t page);
    void padNote(mu::engraving::Pad pad);
    void applyAccidental(mu::engraving::AccidentalType accidental);
    void applyArticulation(mu::engraving::SymId symbol);
    void changeVoice(size_t voice);
    void addTie();
    void addSlur();
    void addTriplet();
    void flipSelection();
    void deleteSelection();
    void appendMeasure();
    void toggleVisibility();
    void applyClef(mu::engraving::ClefType clef);
    void applyKeySignature(int fifths);
    void applyTimeSignature(int numerator, int denominator);
    void applyDynamic(mu::engraving::DynamicType dynamic);
    String selectedItemName() const;
    ByteArray saveScore() const;
    ByteArray exportMusicXml() const;

private:
    Ret open(const std::string& path);
    void edit(const char* label, const std::function<void()>& operation);
    std::unique_ptr<mu::engraving::MasterScore> m_score;
    ByteArray m_savedArchive;
    uint64_t m_paintRevision = 0;
    mutable std::shared_ptr<const ScorePlayback> m_playbackEvents;
};
}

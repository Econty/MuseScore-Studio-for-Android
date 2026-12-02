// SPDX-License-Identifier: GPL-3.0-only
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iostream>

#include "draw/bufferedpaintprovider.h"
#include "draw/internal/ifontsengine.h"
#include "draw/painter.h"
#include "global/modularity/ioc.h"
#include "engraving/dom/score.h"

#include "score_session.h"

using namespace muse;

static ByteArray readFile(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    const auto size = input.tellg();
    if (size <= 0) {
        return {};
    }
    ByteArray bytes(static_cast<size_t>(size));
    input.seekg(0);
    input.read(reinterpret_cast<char*>(bytes.data()), size);
    return input ? bytes : ByteArray();
}

static bool testNoteEntry()
{
    using namespace android;
    using namespace mu::engraving;
    ScoreSession score;
    if (!score.newScore(ScoreTemplate::TrebleClef) || score.pageCount() != 1 || !score.noteEvents().empty()
        || score.hasUnsavedChanges() || !score.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0) || !score.noteInputCursor()) {
        std::cerr << "New treble score or note input initialization failed\n";
        return false;
    }
    score.padNote(Pad::NOTE4);
    score.enterNote(0, false, 0);
    const auto firstNote = score.noteEvents();
    if (firstNote.size() != 2 || !score.canUndo() || !score.hasUnsavedChanges()) {
        std::cerr << "Entering a quarter note did not update the score\n";
        return false;
    }
    score.enterRest(0);
    score.padNote(Pad::NOTE8);
    score.padNote(Pad::DOT);
    score.applyAccidental(AccidentalType::SHARP);
    score.enterNote(1, false, 0);
    const auto dotted = score.noteEvents();
    if (dotted.size() != 4 || dotted[2].seconds <= firstNote[1].seconds || dotted[2].pitch % 12 != 3) {
        std::cerr << "Rest, accidental or dotted-note input failed\n";
        return false;
    }
    score.undoRedo(true);
    if (score.noteEvents().size() != 2 || !score.canRedo()) {
        std::cerr << "Undo failed after entering a dotted note\n";
        return false;
    }
    score.undoRedo(false);
    if (score.noteEvents().size() != 4) {
        std::cerr << "Redo failed after entering a dotted note\n";
        return false;
    }
    score.markSaved();
    if (score.hasUnsavedChanges()) {
        std::cerr << "Marking the current revision as saved failed\n";
        return false;
    }
    score.endNoteInput();
    if (score.noteInputCursor()) {
        std::cerr << "Leaving note input mode did not clear the cursor\n";
        return false;
    }
    ScoreSession touchScore;
    if (!touchScore.newScore(ScoreTemplate::Piano) || !touchScore.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0)) {
        std::cerr << "Piano template failed to open in note input mode\n";
        return false;
    }
    const auto cursor = touchScore.noteInputCursor();
    if (!cursor || !touchScore.putNote(cursor->page, cursor->rect.center()) || touchScore.noteEvents().size() != 2) {
        std::cerr << "Pitch entry by touching the staff failed\n";
        return false;
    }
    if (!touchScore.startNoteInput(NoteEntryMethod::BY_DURATION, 0)) {
        return false;
    }
    touchScore.enterNote(4, false, 0);
    touchScore.padNote(Pad::NOTE8);
    if (touchScore.noteEvents().size() != 4) {
        std::cerr << "Entry by duration did not add a note\n";
        return false;
    }
    touchScore.endNoteInput();
    ScoreSession saved;
    if (!saved.openScore("entered-notes.mscz", touchScore.saveScore()) || saved.noteEvents().size() != 4) {
        std::cerr << "Newly entered notes did not survive an MSCZ save and reload\n";
        return false;
    }
    if (!saved.selectItem(0, PointF(0, 0), saved.pageSize(0).height(), true)) {
        std::cerr << "Unable to select a note for the palette test\n";
        return false;
    }
    saved.applyDynamic(DynamicType::F);
    saved.applyClef(ClefType::F);
    saved.applyKeySignature(2);
    saved.applyTimeSignature(3, 4);
    const ByteArray exported = saved.exportMusicXml();
    const std::string xml(exported.constChar(), exported.size());
    if (xml.find("<score-partwise") == std::string::npos || xml.find("<dynamics") == std::string::npos
        || xml.find("<fifths>2</fifths>") == std::string::npos || xml.find("<beats>3</beats>") == std::string::npos) {
        std::cerr << "Palette edits were not present in the MusicXML export\n";
        return false;
    }
    ScoreSession musicXml;
    if (!musicXml.openScore("exported.musicxml", exported) || musicXml.noteEvents().size() != 4) {
        std::cerr << "Exported MusicXML failed to reimport\n";
        return false;
    }
    return true;
}

int main(int argc, char** argv)
{
    if (argc != 2 && argc != 3) {
        std::cerr << "Usage: android_score_smoke ASSETS [SCORE]\n";
        return 2;
    }
    const std::filesystem::path assets(argv[1]);
    const Ret initialized = android::initializeEngraving([&](const std::string& path) { return readFile(assets / path); }, ".");
    if (!initialized) {
        std::cerr << initialized.text() << '\n';
        return 1;
    }
    android::ScoreSession score;
    const std::filesystem::path file = argc == 3 ? argv[2] : "";
    const Ret opened = file.empty() ? score.openExample() : score.openScore(file.filename().string(), readFile(file));
    if (!opened || !score.pageCount() || score.pageSize(0).width() <= 0 || score.pageSize(0).height() <= 0) {
        std::cerr << "Score opening or layout failed " << opened.text() << '\n';
        return 1;
    }
    auto provider = std::make_shared<draw::BufferedPaintProvider>();
    draw::Painter painter(provider, "android score smoke test");
    score.paintPage(painter, 0);
    painter.endDraw();
    const auto data = provider->drawData();
    draw::Font font(u"Leland", draw::Font::Type::MusicSymbol);
    font.setPixelSize(40);
    const auto fonts = modularity::globalIoc()->resolve<draw::IFontsEngine>("android");
    const auto glyphs = fonts->renderBitmaps(font, U"\uE0A4\uE050");
    const auto notes = score.noteEvents();
    if (!data || glyphs.size() != 2 || notes.empty()) {
        std::cerr << "Score painting, FreeType output or MIDI playback failed\n";
        return 1;
    }
    bool selected = false;
    for (size_t i = 0; i < score.pageCount() && !selected; ++i) {
        const SizeF page = score.pageSize(i);
        selected = score.selectItem(i, PointF(page.width() / 2., page.height() / 2.), std::max(page.width(), page.height()), true);
    }
    if (!selected) {
        std::cerr << "Unable to select a note in the score\n";
        return 1;
    }
    auto pitches = [](const std::vector<android::NoteEvent>& events) {
        std::array<size_t, 128> counts {};
        for (const auto& event : events) {
            if (event.velocity > 0) {
                ++counts.at(event.pitch);
            }
        }
        return counts;
    };
    score.transposeSelectedNote(true);
    if (pitches(score.noteEvents()) == pitches(notes)) {
        std::cerr << "Transposing the selected note did not change playback\n";
        return 1;
    }
    score.undoRedo(true);
    if (pitches(score.noteEvents()) != pitches(notes)) {
        std::cerr << "Undo did not restore the original note pitches\n";
        return 1;
    }
    const ByteArray saved = score.saveScore();
    android::ScoreSession roundTrip;
    const Ret reopened = roundTrip.openScore("round-trip.mscz", saved);
    if (!reopened || roundTrip.noteEvents().size() != notes.size()) {
        std::cerr << "MSCZ save and reload failed. Bytes " << saved.size() << ", return code " << reopened.code()
                  << ", original events " << notes.size() << ", reopened events " << roundTrip.noteEvents().size() << '\n';
        return 1;
    }
    if (!testNoteEntry()) {
        return 1;
    }
    std::cout << "Verified note entry, rest, accidental, undo, redo, palette edits and MusicXML round-trip\n";
    std::cout << score.title().toStdString() << " | " << score.pageCount() << " pages | " << notes.size() << " MIDI note events\n";
}

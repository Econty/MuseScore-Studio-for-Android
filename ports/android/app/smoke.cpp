// SPDX-License-Identifier: GPL-3.0-only
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string_view>
#include <unistd.h>
#include <zlib.h>

#include "braille_music.h"
#include "document_guard.h"
#include "interface_preferences.h"
#include "inspector_panel.h"
#include "layout_dialog.h"
#include "score_extension.h"

#include "draw/bufferedpaintprovider.h"
#include "draw/internal/fontsengine.h"
#include "draw/painter.h"
#include "draw/svgrenderer.h"
#include "global/modularity/ioc.h"
#include "global/io/buffer.h"
#include "engraving/dom/box.h"
#include "engraving/dom/chord.h"
#include "engraving/dom/fret.h"
#include "engraving/dom/factory.h"
#include "engraving/dom/fingering.h"
#include "engraving/dom/timesig.h"
#include "engraving/dom/imageStore.h"
#include "engraving/dom/layoutbreak.h"
#include "engraving/dom/page.h"
#include "engraving/dom/realizedharmony.h"
#include "engraving/dom/measure.h"
#include "engraving/dom/masterscore.h"
#include "engraving/dom/mscore.h"
#include "engraving/dom/note.h"
#include "engraving/dom/parenthesis.h"
#include "engraving/dom/score.h"
#include "engraving/dom/segment.h"
#include "engraving/dom/stafftype.h"
#include "engraving/dom/staff.h"
#include "engraving/dom/tuplet.h"
#include "engraving/infrastructure/mscreader.h"
#include "engraving/infrastructure/mscwriter.h"

#include "midi_input.h"
#include "export_page_range.h"
#include "page_export.h"
#include "score_session.h"
#include "project_mixer.h"
#include "midi_import.h"
#include "playback_clicks.h"
#include "score_palettes.h"
#include "palette_drag.h"
#include "palette_drag_preview.h"
#include "editor_text_entry.h"
#include "score_drumset.h"
#include "score_timeline.h"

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

// Host smoke uses explicit developer-staged language assets, never bundled Russian.
static std::filesystem::path smokeAssets;
static bool smokeLanguage(android::InterfaceLanguage language, std::string_view system)
{
    return android::setInterfaceLanguage(language, system, [](const std::string& path) {
        return readFile(smokeAssets / path);
    });
}

static bool testDocumentGuard()
{
    using namespace android;
    char name[] = "./score-guard-XXXXXX";
    const int fd = mkstemp(name);
    if (fd < 0) {
        return false;
    }
    const int readOnly = open(name, O_RDONLY);
    unlink(name);
    const ByteArray original("original"), changed("modified"), shorter("new");
    int ends[2];
    bool ok = readOnly >= 0 && write(fd, original.constData(), original.size()) == ssize_t(original.size())
              && !replaceDocumentBytes(fd, shorter, changed)
              && !replaceDocumentBytes(readOnly, shorter, original)
              && !replaceDocumentBytes(fd, {}, original)
              && matchesDocument(fd, original)
              && replaceDocumentBytes(fd, shorter, original)
              && matchesDocument(fd, shorter)
              && replaceDocumentBytes(fd, changed, shorter)
              && matchesDocument(fd, changed);
    if (pipe(ends) == 0) {
        ok = ok && !matchesDocument(ends[0], original) && !replaceDocumentBytes(ends[1], changed, original);
        close(ends[0]);
        close(ends[1]);
    } else {
        ok = false;
    }
    close(fd);
    close(readOnly);
    if (!ok) {
        std::cerr << "Document overwrite guard failed\n";
    }
    return ok;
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
    const auto anchor = touchScore.chordAnchor(cursor->page);
    if (!anchor || !touchScore.putNote(cursor->page, *anchor + PointF(0., -cursor->rect.height() * .25), true)
        || touchScore.noteEvents().size() != 4 || touchScore.noteEvents()[0].seconds != touchScore.noteEvents()[1].seconds) {
        std::cerr << "Touch chord did not keep the original onset\n";
        return false;
    }
    touchScore.undoRedo(true);
    if (touchScore.noteEvents().size() != 2) {
        return false;
    }
    for (size_t voice = 1; voice < 4; ++voice) {
        touchScore.changeVoice(voice);
        if (!touchScore.putNote(cursor->page, *anchor + PointF(0., -cursor->rect.height() * .25))
            || touchScore.noteEvents().size() != 4 || touchScore.inputState()->voice() != voice) {
            std::cerr << "Touch entry failed for voice " << (voice + 1) << "\n";
            return false;
        }
        touchScore.undoRedo(true);
    }
    touchScore.changeVoice(0);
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
    const uint64_t trackId = 9007199254740993ULL;
    ProjectMixer setup;
    setup.strips[trackId] = { .375f, true, false };
    setup.strips[42] = { 1.5f, false, true };
    setup.strips[42].balance = -.5f;
    setup.strips[42].fx[1] = MixerFx::Reverb;
    for(size_t i=0;i<nativeMixerEffects.size();++i) {
        auto& strip=setup.strips[100+i];
        const auto effect=nativeMixerEffects[i];
        if(!selectMixerEffect(strip,0,effect)||!selectMixerEffect(strip,1,MixerFx::Reverb))return false;
        const auto kind=*nativeFxKind(effect);
        const auto metadata=nativeFxParameters(kind);
        if(metadata.empty())return false;
        strip.nativeFx[0][0]=validNativeFxValue(kind,0,metadata[0].min);
        const auto values=strip.nativeFx[0];
        if(!selectMixerEffect(strip,0,toggleEffect(effect))||activeEffect(strip.fx[0])||strip.nativeFx[0]!=values)return false;
        if(!selectMixerEffect(strip,0,effect)||!activeEffect(strip.fx[0])||strip.nativeFx[0]!=values)return false;
        if(i%2==0)selectMixerEffect(strip,0,toggleEffect(effect));
    }
    setup.strips[42].sendActive[1] = true;
    setup.strips[42].sends[1] = .25f;
    setup.presets[trackId] = 32;
    setup.strips[mixerBusId(3)].volume = .5f;
    const auto midiData = touchScore.exportMidi(false);
    MidiImport midiImport;
    ScoreSession midiScore;
    if (!midiImport.scan(midiData) || midiImport.names.empty() || !midiScore.openSharedScore(midiData)
        || midiScore.noteEvents().size() != touchScore.noteEvents().size() || !midiScore.openScore("input.kar", midiData)
        || midiScore.openSharedScore(ByteArray("MThd", 4)) || midiScore.openScore("bad.mscz", ByteArray("PK00", 4))
        || midiScore.noteEvents().size() != touchScore.noteEvents().size()) {
        std::cerr << "MIDI import or damaged document check failed\n";
        return false;
    }
    midiImport.enabled.assign(midiImport.enabled.size(), false);
    if (!midiImport.convert(midiData).empty()) {
        return false;
    }
    std::cout << "Verified MIDI import, track exclusion, KAR detection and damaged file isolation\n";
    const auto mix = writeProjectMixer(setup);
    if (!saved.openScore("mix.mscz", touchScore.saveScore(false, mix))) {
        return false;
    }
    const auto tracks = readProjectMixer(saved.savedMixer());
    if (tracks.strips != setup.strips || tracks.presets != setup.presets) {
        std::cerr << "Project mixer did not round-trip by part ID\n";
        return false;
    }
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

static bool testClipboardAndColorNotes()
{
    using namespace android;
    using namespace mu::engraving;
    ScoreSession score;
    if (!score.newScore(ScoreTemplate::TrebleClef) || !score.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0)) {
        return false;
    }
    score.padNote(Pad::NOTE4);
    score.enterNote(0, false, 0);
    score.endNoteInput();
    const TimelineCell source { 0, 0 };
    const TimelineCell target { 1, 0 };
    if (!score.selectTimelineRange(source, source) || !score.copySelection()
        || !score.selectTimelineRange(target, target) || !score.pasteSelection() || score.noteEvents().size() != 4) {
        std::cerr << "Paste into the next measure did not preserve the source and add a note\n";
        return false;
    }
    if (!score.selectTimelineRange(target, target) || !score.cutSelection() || score.noteEvents().size() != 2) {
        std::cerr << "Cut did not remove only the selected measure's note\n";
        return false;
    }
    score.undoRedo(true);
    score.markSaved();
    score.clearSelection();
    if (!score.colorNotesByPitch() || !score.hasUnsavedChanges() || score.noteEvents().size() != 4) {
        std::cerr << "Color Notes did not produce an undoable appearance-only change\n";
        return false;
    }
    score.undoRedo(true);
    if (score.hasUnsavedChanges() || score.noteEvents().size() != 4) {
        std::cerr << "Undoing Color Notes did not restore the saved revision\n";
        return false;
    }
    score.closeScore();
    return score.pageCount() == 0 && score.hasClipboard();
}

static bool testCourtesyAccidentals()
{
    using namespace android;
    ScoreSession score;
    const char xml[] = R"xml(<?xml version="1.0"?>
<score-partwise version="4.0"><part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>
<part id="P1"><measure number="1"><attributes><divisions>1</divisions><key><fifths>0</fifths></key>
<time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes>
<note><pitch><step>C</step><alter>1</alter><octave>4</octave></pitch><duration>4</duration><type>whole</type><accidental>sharp</accidental></note></measure>
<measure number="2"><note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note></measure>
</part></score-partwise>)xml";
    if (!score.openScore("courtesy-test.musicxml", ByteArray(xml))) {
        return false;
    }
    score.clearSelection();
    score.markSaved();
    const auto before = score.noteEvents();
    const auto containsNatural = [&] {
        const auto bytes = score.exportMusicXml();
        const std::string_view xmlText(reinterpret_cast<const char*>(bytes.constData()), bytes.size());
        return xmlText.find(">natural</accidental>") != std::string_view::npos;
    };
    if (containsNatural() || !score.addCourtesyAccidentals() || !containsNatural() || !score.hasUnsavedChanges() || score.addCourtesyAccidentals()) {
        std::cerr << "Courtesy Accidentals did not add exactly one required accidental\n";
        return false;
    }
    const auto after = score.noteEvents();
    if (before.size() != after.size() || !std::equal(before.begin(), before.end(), after.begin(),
            [](const auto& a, const auto& b) { return a.pitch == b.pitch; })) {
        std::cerr << "Courtesy Accidentals changed pitches\n";
        return false;
    }
    score.undoRedo(true);
    if (score.hasUnsavedChanges() || containsNatural()) {
        return false;
    }
    std::cout << "Verified courtesy accidentals, unchanged playback pitches and undo\n";
    return true;
}

static bool testScoreDragGrid()
{
    using namespace android;
    using namespace mu::engraving;
    using draw::BufferedPaintProvider;
    const auto expect = [](bool ok, const char* step) {
        if (!ok) std::cerr << "Score grid regression: " << step << '\n';
        return ok;
    };
    const auto equal = [](double a, double b) { return std::abs(a - b) < 1.e-6; };
    MScore::setHRaster(2);
    MScore::setVRaster(2);

    for (bool text : { false, true }) {
        ScoreSession score;
        if (!score.newScore(ScoreTemplate::TrebleClef) || !score.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0)
            || !score.inputState()->cr()) return false;
        auto* core = score.inputState()->cr()->score();
        if (text) {
            score.padNote(Pad::NOTE4);
            score.enterNote(0, false, 0);
        }
        score.endNoteInput();
        score.clearSelection();
        auto selected = score.moveSelection(1, false);
        if (!selected || !expect(score.snapToGrid(), "grid defaults on")) return false;
        if (text) {
            if (!score.beginScoreText(ScoreTextKind::Staff)
                || !score.updateScoreText(u"Grid test", 9, 9)) return false;
            score.finishScoreText(true);
        }
        auto* item = core->selection().element();
        if (!expect(item && (text ? item->isTextBase() : item->isRest()), "select rest or staff text")) return false;
        const auto page = selected->page;
        const double sp = item->spatium();
        const PointF before = item->offset();
        const auto history = score.historyIndex();
        const auto bounds = score.draggableSelection(page);
        const double step = sp / 2.;
        const double total = -.8 * sp;
        const auto expectedY = std::nearbyint((before.y() + total) / step) * step;
        if (!expect(bounds.isValid() && score.beginSelectionDrag(page, bounds.center(), {}), "begin snapped drag")) return false;
        for (int i = 1; i <= 10; ++i) {
            score.updateSelectionDrag(PointF(0., total * i / 10.));
        }
        if (!expect(equal(item->offset().y(), expectedY) && score.historyIndex() == history,
                    "small events accumulate and land on grid without intermediate undo entries")
            || !expect(score.finishSelectionDrag(true) && score.historyIndex() == history + 1, "commit snapped drag as one edit")) return false;
        score.undoRedo(true);
        if (!expect(equal(item->offset().x(), before.x()) && equal(item->offset().y(), before.y()), "undo snapped rest or text")) return false;
        // Render the exact fixed magnet control used by the note toolbar,
        // invoke the shared action and confirm its visual state follows it.
        InspectorPanel inspector;
        auto toolbar = [&] {
            auto provider = std::make_shared<BufferedPaintProvider>();
            draw::Painter painter(provider, "Note toolbar grid snap");
            std::vector<EditorButton> buttons;
            drawGridSnapButton(painter, buttons, score, RectF(0., 0., 30., 34.));
            painter.endDraw();
            return buttons;
        };
        const auto buttons = toolbar();
        if (!expect(buttons.size() == 1 && buttons.front().action == Action::InspectorGridSnap
                    && buttons.front().active, "toolbar magnet is active")) return false;
        inspector.activate(buttons.front().action, buttons.front().argument, score);
        const auto off = toolbar();
        if (!expect(!score.snapToGrid() && off.size() == 1 && !off.front().active, "toolbar shares grid state and clears highlight")) return false;
        const double freeDelta = -.37 * sp;
        if (!expect(score.dragSelection(page, bounds.center(), PointF(0., freeDelta), {})
                    && equal(item->offset().y(), before.y() + freeDelta), "free drag after toggling off")) return false;
        score.undoRedo(true);
        if (!expect(equal(item->offset().y(), before.y()), "undo unsnapped drag")) return false;
        inspector.activate(off.front().action, off.front().argument, score);
        if (!expect(score.beginSelectionDrag(page, bounds.center(), {}), "begin cancelled snapped drag")) return false;
        score.updateSelectionDrag(PointF(0., -sp));
        score.finishSelectionDrag(false);
        if (!expect(equal(item->offset().y(), before.y()) && score.historyIndex() == history, "cancel restores original offset and history")) return false;
    }
    std::cout << "Verified grid toolbar and inspector state, snapped and free rest/text drags, incremental motion, undo and cancel\n";
    return true;
}

static bool testSelectionAndEditHistory()
{
    using namespace android;
    using namespace mu::engraving;
    const auto expect = [](bool ok, const char* step) {
        if (!ok) {
            std::cerr << "Selection regression: " << step << '\n';
        }
        return ok;
    };
    ScoreSession score;
    if (!score.newScore(ScoreTemplate::Piano) || !score.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0)) {
        return false;
    }
    score.padNote(Pad::NOTE4);
    score.enterNote(0, false, 0);
    score.enterNote(2, false, 0);
    score.endNoteInput();
    score.clearSelection();
    const auto firstBar = score.moveSelection(1, false);
    if (!expect(firstBar && score.hasSelectedNote(), "select note")) {
        return false;
    }
    const auto original = score.noteEvents();
    const size_t history = score.historyIndex();
    const auto selected = score.draggableSelection(firstBar->page);
    score.clearSelection();
    // Touch preview checks the hit without selecting or editing anything,
    // so a fast swipe over an unselected note cannot leave an undo entry.
    if (!expect(selected.isValid() && score.canSelectDraggableItem(firstBar->page, selected.center(), 5.)
                && !score.hasSelectedNote() && score.historyIndex() == history, "non-mutating touch drag preview")
        || !expect(score.selectDraggableItem(firstBar->page, selected.center(), 5.)
                   && score.hasSelectedNote(), "start a drag on an unselected note")
        || !expect(score.beginSelectionDrag(firstBar->page, selected.center(), {}), "begin note drag")) {
        return false;
    }
    score.updateSelectionDrag(PointF(0., -30.));
    const auto midway = score.draggableSelection(firstBar->page);
    score.updateSelectionDrag(PointF(0., -65.));
    const auto end = score.draggableSelection(firstBar->page);
    if (!expect(midway.center().y() < selected.center().y() && end.center().y() < midway.center().y()
                && score.historyIndex() == history, "note moves before release without adding history entries")) {
        return false;
    }
    score.finishSelectionDrag(false);
    if (!expect(score.draggableSelection(firstBar->page) == selected && score.historyIndex() == history,
                "cancel drag restores the note and history")
        || !expect(score.dragSelection(firstBar->page, selected.center(), PointF(0., -65.), {}), "drag note")) {
        return false;
    }
    const auto pitchesMatch = [](const auto& left, const auto& right) {
        return std::equal(left.begin(), left.end(), right.begin(), right.end(),
                          [](const auto& lhs, const auto& rhs) { return lhs.pitch == rhs.pitch; });
    };
    if (!expect(!original.empty() && !pitchesMatch(score.noteEvents(), original), "change pitch by dragging")) {
        return false;
    }
    score.goToHistory(history);
    if (!expect(score.historyIndex() == history && pitchesMatch(score.noteEvents(), original)
                && !score.historyLabel(history).empty() && score.canRedo(), "jump back in history")) {
        return false;
    }
    score.goToHistory(history + 1);
    if (!expect(score.historyIndex() == history + 1, "jump forward in history")) {
        return false;
    }
    score.goToHistory(history);
    score.clearSelection();
    const auto first = score.moveSelection(1, false);
    const RectF firstNote = first ? score.draggableSelection(first->page) : RectF();
    const auto second = score.moveSelection(1, false);
    if (!expect(first && second && first->center != second->center, "keyboard navigation")) {
        return false;
    }
    ScoreSession restScore;
    if (!restScore.newScore(ScoreTemplate::TrebleClef)) {
        return false;
    }
    const auto rest = restScore.moveSelection(1, false);
    const auto restBounds = rest ? restScore.draggableSelection(rest->page) : RectF();
    if (!expect(rest && restBounds.isValid() && !restScore.hasSelectedNote()
                && restScore.beginSelectionDrag(rest->page, restBounds.center(), {}), "begin rest drag")) {
        return false;
    }
    restScore.updateSelectionDrag(PointF(0., 40.));
    if (!expect(restScore.draggableSelection(rest->page).center().y() > restBounds.center().y()
                && restScore.finishSelectionDrag(true), "move a rest before release and commit its position")) {
        return false;
    }
    restScore.undoRedo(true);
    if (!expect(restScore.draggableSelection(rest->page) == restBounds, "undo rest movement")) {
        return false;
    }
    if (!expect(firstNote.isValid() && score.selectItem(first->page, firstNote.center(), 6., true, SelectionMode::Add)
                && score.hasSelectedNote(), "add a note")) {
        return false;
    }
    score.clearSelection();
    const auto secondBar = score.measureLocation(1);
    if (!expect(secondBar && score.selectItem(first->page, firstNote.center(), 4., false, SelectionMode::Range)
                && score.selectItem(secondBar->page, secondBar->center, 4., false, SelectionMode::Range)
                && !score.selectionRangeRects(first->page).empty()
                && score.selectionRangeRects(first->page).front().contains(firstNote.center())
                && score.timelineSelection() && score.timelineSelection()->lastTick > 1920, "extend score range")) {
        return false;
    }
    score.selectSection();
    if (!expect(score.timelineSelection() && score.timelineSelection()->endStaff == 2, "expand to section and both staves")) {
        return false;
    }
    score.selectAll();
    if (!expect(score.timelineSelection() && score.timelineSelection()->endStaff == 2, "select all staves")) {
        return false;
    }
    score.toggleSelectionFilter(0);
    if (!expect(!score.selectionFilters().front().included, "exclude voice one")) {
        return false;
    }
    score.resetSelectionFilters();
    if (!expect(score.selectionFilters().front().included, "reset selection filter")) {
        return false;
    }

    const TimelineCell source { 0, 0 };
    const TimelineCell destination { 1, 0 };
    ScoreSession target;
    if (!expect(target.newScore(ScoreTemplate::Piano) && score.selectTimelineRange(source, source)
                && score.copySelection() && !target.setClipboard("text/plain", ByteArray("other"))
                && target.setClipboard(score.clipboardMime(), score.clipboardBytes()), "transfer score fragment")) {
        return false;
    }
    for (int scale : { -1, 1 }) {
        if (!expect(target.selectTimelineRange(destination, destination) && target.pasteSelection(scale)
                    && target.noteEvents().size() == original.size(), "paste at half or double duration")) {
            return false;
        }
        const auto notes = target.noteEvents();
        const double duration = notes[1].seconds - notes[0].seconds;
        const double expected = (original[1].seconds - original[0].seconds) * (scale < 0 ? .5 : 2.);
        if (!expect(std::abs(duration - expected) < .06, "scale pasted note length")) {
            return false;
        }
        target.undoRedo(true);
    }
    std::cout << "Verified score range and multi-selection, note dragging, history, filters and fragment duration scaling\n";
    return true;
}

static bool testScoreSetup()
{
    using namespace android;
    using namespace mu::engraving;
    const auto& catalog = instrumentCatalog();
    auto findInstrument = [&](const std::string& id) {
        return static_cast<size_t>(std::find_if(catalog.begin(), catalog.end(), [&](const CatalogEntry& entry) {
            return entry.identifier == id;
        }) - catalog.begin());
    };
    const size_t violin = findInstrument("violin");
    const size_t clarinet = findInstrument("bb-clarinet");
    const size_t piano = findInstrument("piano");
    if (violin == catalog.size() || clarinet == catalog.size() || piano == catalog.size()) {
        std::cerr << "Expected instruments are missing from the catalog\n";
        return false;
    }

    ScoreSession score;
    const std::array instruments { violin, piano };
    const NewScoreSettings settings { 8, 6, 8, -2, 1, 90 };
    if (!score.newScoreFromInstruments(instruments, settings) || !score.pageCount()) {
        std::cerr << "Unable to create a score from selected instruments\n";
        return false;
    }
    const auto initialParts = score.scoreInstruments();
    const auto musicXml = score.exportMusicXml();
    const std::string xml(musicXml.constChar(), musicXml.size());
    if (xml.find("<beats>6</beats>") == std::string::npos || xml.find("<beat-type>8</beat-type>") == std::string::npos
        || xml.find("<fifths>-2</fifths>") == std::string::npos || xml.find("<per-minute>90</per-minute>") == std::string::npos
        || xml.find("implicit=\"yes\"") == std::string::npos) {
        std::cerr << "New score settings were not exported to MusicXML\n";
        return false;
    }
    if (initialParts.size() != 2 || initialParts[1].staffCount != 2 || !score.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0)) {
        std::cerr << "The new score did not preserve the instrument staff layout or allow note entry\n";
        return false;
    }
    score.enterNote(0, false, 0);
    score.endNoteInput();
    const auto notes = score.noteEvents();
    const std::array<InstrumentRow, 3> plan {{
        { initialParts[1].id, {}, false }, { 0, clarinet, true }, { initialParts[0].id, {}, false }
    }};
    if (!score.applyInstrumentRows(plan) || score.scoreInstruments().size() != 3 || !score.scoreInstruments()[1].soloist
        || score.scoreInstruments()[2].id != initialParts[0].id || !score.canUndo()) {
        std::cerr << "Instrument plan or single-step undo failed\n";
        return false;
    }
    score.undoRedo(true);
    if (score.scoreInstruments() != initialParts) { return false; }
    const std::array orchestral { plan.front(), plan.back() };
    const auto previousOrder = score.instrumentOrderIndex();
    if (!score.applyInstrumentRows(orchestral, 1) || score.instrumentOrderIndex() != 1
        || score.scoreInstruments().front().id != initialParts.back().id) {
        std::cerr << "Desktop orchestral instrument order failed\n";
        return false;
    }
    score.undoRedo(true);
    if (score.instrumentOrderIndex() != previousOrder || score.scoreInstruments() != initialParts) {
        std::cerr << "Undo did not restore the instrument order\n";
        return false;
    }
    const std::array duplicate { plan.front(), plan.front() };
    const std::array single { plan.back() };
    if (score.applyInstrumentRows(duplicate) || !score.applyInstrumentRows(single)
        || score.scoreInstruments().size() != 1 || score.scoreInstruments().front().id != initialParts.front().id) {
        std::cerr << "Instrument row validation or removal failed\n";
        return false;
    }
    score.undoRedo(true);
    if (score.scoreInstruments() != initialParts || score.noteEvents().size() != notes.size()) {
        std::cerr << "Undo after instrument removal did not restore the score\n";
        return false;
    }
    const auto previousEmpty = score.emptyStaffOptions(1);
    if (!score.setEmptyStaffOptions(1, 2, true) || score.emptyStaffOptions(1) != std::pair { 2, true }
        || !score.canUndo()) {
        std::cerr << "Instrument empty staff policy failed\n";
        return false;
    }
    score.undoRedo(true);
    if (score.emptyStaffOptions(1) != previousEmpty) { return false; }
    const std::array added { clarinet };
    if (notes.size() != 2 || !score.addInstruments(added) || !score.editInstrument(2, InstrumentEdit::MoveUp)
        || !score.editInstrument(2, InstrumentEdit::ShowHide)) {
        std::cerr << "Instrument editing or note entry failed\n";
        return false;
    }
    auto parts = score.scoreInstruments();
    if (parts.size() != 3 || parts[2].name != initialParts[1].name || parts[2].visible
        || score.noteEvents().size() != notes.size()) {
        std::cerr << "Instrument editing did not preserve the original notes and staff order\n";
        return false;
    }
    score.undoRedo(true);
    score.undoRedo(true);
    score.undoRedo(true);
    parts = score.scoreInstruments();
    if (parts.size() != 2 || !parts[1].visible || parts[1].name != initialParts[1].name) {
        std::cerr << "Undo did not restore the previous instrument setup\n";
        return false;
    }
    score.undoRedo(false);
    score.undoRedo(false);
    score.undoRedo(false);
    if (!score.editInstrument(2, InstrumentEdit::Remove)) {
        std::cerr << "Unable to remove an instrument\n";
        return false;
    }
    ScoreSession loaded;
    if (!loaded.openScore("instruments.mscz", score.saveScore()) || loaded.scoreInstruments().size() != 2
        || loaded.noteEvents().size() != notes.size()) {
        std::cerr << "Instrument edits or notes did not survive save and reopen\n";
        return false;
    }

    for (size_t i = 0; i < scoreTemplates().size(); ++i) {
        if (!score.newScoreFromTemplate(i) || !score.pageCount() || score.scoreInstruments().empty()) {
            std::cerr << "Unable to open template " << scoreTemplates()[i].identifier << '\n';
            return false;
        }
    }
    std::cout << "Verified " << scoreTemplates().size() << " score templates and editing a score with chosen instruments\n";
    return !scoreTemplates().empty();
}

static bool testInstrumentAndPartSetup()
{
    using namespace android;
    using namespace mu::engraving;
    const auto& catalog = instrumentCatalog();
    const auto find = [&](const std::string& id) {
        return static_cast<size_t>(std::find_if(catalog.begin(), catalog.end(), [&](const auto& item) {
            return item.identifier == id;
        }) - catalog.begin());
    };
    const size_t violin = find("violin"), flute = find("flute"), clarinet = find("bb-clarinet");
    const std::array instruments { violin, flute };
    const std::array<size_t, 1> soloists { 1 };
    const NewScoreSettings settings { 5, 6, 8, -1, 1, 92, 4, true };
    ScoreSession score;
    if (violin == catalog.size() || flute == catalog.size() || clarinet == catalog.size()
        || !score.newScoreFromInstruments(instruments, settings, {}, soloists)
        || !score.scoreInstruments()[1].soloist || score.measureCount() != 6) {
        std::cerr << "Wizard setup failed (catalog " << catalog.size() << ", indices " << violin << " " << flute << " " << clarinet << ", parts " << score.scoreInstruments().size() << ", measures " << score.measureCount() << ")\n";
        return false;
    }
    const auto setupXml = score.exportMusicXml();
    const std::string_view settingsXml(setupXml.constChar(), setupXml.size());
    if (settingsXml.find("<beat-unit-dot") == std::string_view::npos || settingsXml.find("<per-minute>92</per-minute>") == std::string_view::npos) {
        std::cerr << "Dotted tempo did not survive MusicXML export\n";
        return false;
    }
    if (!score.setInstrumentName(0, false, u"Solo violin") || !score.setInstrumentName(0, true, u"Vln.")
        || score.instrumentName(0, false) != u"Solo violin" || score.instrumentName(0, true) != u"Vln.") {
        std::cerr << "Editing instrument names failed\n";
        return false;
    }
    // Exercise the actual keyboard model and painter used by the native textbox.
    EditorTextEntry entry;
    entry.open(u"Сопрано", 256, true);
    entry.append(U'\n');
    entry.insert(u"Альт\r\nТенор");
    const String longName = u"Сопрано\nАльт\nТенор";
    const String shortName = u"С\nА<br>"; // escaped literal must remain literal, not a markup break
    if (entry.value() != longName || !entry.multiline() || entry.preferredFieldHeight(300.) <= 3 * 15.) {
        std::cerr << "Multiline typing or CRLF paste failed\n";
        return false;
    }
    for (bool platformKeyboard : { false, true }) {
        auto provider = std::make_shared<draw::BufferedPaintProvider>();
        draw::Painter painter(provider, "Multiline instrument text field");
        std::vector<EditorButton> buttons;
        entry.paint(painter, buttons, RectF(0., 0., 640., 480.), RectF(20., 20., 532., platformKeyboard ? 155. : 350.),
                    u"Long instrument name", u"Done", {}, platformKeyboard);
        painter.endDraw();
        const auto data = provider->drawData();
        std::array<double, 3> y { -1., -1., -1. };
        if (!data) return false;
        const auto visit = [&](auto&& self, const draw::DrawData::Item& item) -> void {
            for (const auto& part : item.datas) for (const auto& text : part.texts) {
                if (text.text == u"Сопрано") y[0] = text.rect.top();
                if (text.text == u"Альт") y[1] = text.rect.top();
                if (text.text == u"Тенор") y[2] = text.rect.top();
            }
            for (const auto& child : item.chilren) self(self, child);
        };
        visit(visit, data->item);
        const bool enterKey = std::any_of(buttons.begin(), buttons.end(), [](const EditorButton& b) { return b.action == Action::TextCharacter && b.argument == '\n'; });
        if (!(y[0] >= 0. && y[0] < y[1] && y[1] < y[2]) || enterKey == platformKeyboard) {
            std::cerr << "Three separate text lines or app Enter key were not rendered\n";
            return false;
        }
    }
    entry.moveHorizontal(-1, true);
    if (entry.selectedText() != u"р") return false;
    entry.deleteForward();
    entry.append(U'р');
    if (entry.value() != longName) return false;
    entry.replace(shortName, 0, 1);
    entry.append(U'Т');
    if (entry.value() != u"Т\nА<br>") return false;
    entry.selectAll();
    entry.insert(shortName);
    if (entry.value() != shortName || !score.setInstrumentName(0, false, longName)
        || !score.setInstrumentName(0, true, entry.value())) return false;
    ScoreSession multilineReopened;
    if (!multilineReopened.openScore("multiline-instruments.mscz", score.saveScore())
        || multilineReopened.instrumentName(0, false) != longName
        || multilineReopened.instrumentName(0, true) != shortName) {
        std::cerr << "Multiline instrument names or escaped literal did not survive MSCZ round trip\n";
        return false;
    }
    std::cout << "Verified 2/3-line instrument text input, caret selection, CRLF paste, separate painted rows and MSCZ names\n";
    if (!score.createCustomPart(u"Ensemble") || score.partNames().size() != 1 || !score.partInstrumentIds(0).empty()) {
        std::cerr << "Creating an empty part failed\n";
        return false;
    }
    const auto master = score.masterInstruments();
    if (!score.changePartInstrument(0, master[0].id, true) || !score.changePartInstrument(0, master[1].id, true)
        || score.partInstrumentIds(0).size() != 2 || score.partStaves(0).size() != 2) {
        std::cerr << "Adding multiple instruments to a part failed\n";
        return false;
    }
    if (!score.selectInstrumentStaff(0, 0) || !score.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0)) {
        return false;
    }
    score.padNote(Pad::NOTE8);
    score.enterPanelPitch(60, 0, false);
    score.enterPanelPitch(62, 0, false);
    score.endNoteInput();
    if (!score.canInsertInstrumentChange() || !score.replaceInstrument(0, clarinet, true)) {
        std::cerr << "Inserting an instrument change at the selected note failed\n";
        return false;
    }
    if (!score.editInstrumentStaff(0, 0, StaffEdit::AppendLinked) || score.instrumentStaves(0).size() != 2
        || score.partStaves(0).size() != 3 || !score.editInstrumentStaff(0, 0, StaffEdit::SetBracket, int(BracketType::BRACE))) {
        std::cerr << "Creating a linked staff with a brace failed\n";
        return false;
    }
    if (!score.editInstrumentStaff(0, 1, StaffEdit::Remove) || score.instrumentStaves(0).size() != 1 || score.partStaves(0).size() != 2) {
        std::cerr << "Removing a linked staff failed\n";
        return false;
    }
    score.undoRedo(true);
    if (score.instrumentStaves(0).size() != 2 || score.partStaves(0).size() != 3) {
        std::cerr << "Undo did not restore linked staves in the master and part\n";
        return false;
    }
    if (!score.replaceInstrument(1, clarinet, false) || !score.renamePart(0, u"Musicians")
        || !score.switchPart(0) || !score.closePartTab(0) || score.isPartTabOpen(0)) {
        std::cerr << "Replacing the primary instrument, renaming and closing the part failed\n";
        return false;
    }
    score.openAllParts();
    const auto staves = score.partStaves(0);
    if (!score.isPartTabOpen(0) || !score.setPartStaffVisible(0, staves.back().id)
        || score.partStaves(0).back().visible || !score.copyPart(0, u"Copy") || score.partNames().size() != 2
        || score.partInstrumentIds(1).size() != 2 || score.partStaves(1).back().visible) {
        std::cerr << "Open all, local staff visibility or copying of a custom part failed\n";
        return false;
    }
    if (!score.setPartStaffVisible(1, score.partStaves(1).front().id, 3)
        || score.partStaves(1).front().voices[3] || !score.resetPart(1) || !score.partStaves(1).back().visible) {
        std::cerr << "Voice visibility or resetting part layout failed\n";
        return false;
    }
    if (!score.changePartInstrument(1, master[1].id, false) || score.partInstrumentIds(1).size() != 1) {
        std::cerr << "Removing an instrument from a custom part failed\n";
        return false;
    }
    ScoreSession reopened;
    if (!reopened.openSharedScore(score.saveScore()) || reopened.partNames() != score.partNames()
        || reopened.partInstrumentIds(0).size() != 2 || reopened.partInstrumentIds(1).size() != 1) {
        std::cerr << "Instrument and part changes did not survive an MSCZ round trip\n";
        return false;
    }

    const auto& templates = scoreTemplates();
    const auto piano = std::find_if(templates.begin(), templates.end(), [](const auto& entry) {
        return entry.identifier.ends_with("/04-Piano.mscz");
    });
    ScoreSession templated;
    if (piano == templates.end() || !templated.newScoreFromTemplate(static_cast<size_t>(piano - templates.begin()), {}, &settings)
        || templated.measureCount() != 6 || templated.masterInstruments().front().staffCount != 2
        || !templated.selectInstrumentStaff(0, 0)) {
        std::cerr << "Applying custom settings to a template failed\n";
        return false;
    }
    const auto measure = templated.measureSettings();
    if (!measure || measure->actualNumerator != 1 || measure->actualDenominator != 8 || !measure->excludeFromNumbering) {
        std::cerr << "Template pickup was not applied\n";
        return false;
    }
    std::cout << "Verified wizard settings, instrument changes, linked staves and customized parts, undo and MSCZ round trip\n";
    return true;
}

static bool testProjectMetadata()
{
    using namespace android;
    const ScoreMetadata info {
        .title = u"Весна & <лето>",
        .subtitle = u"Suite № 2",
        .composer = u"Композитор",
        .lyricist = u"Автор текста",
        .arranger = u"Arranger 🎼",
        .translator = u"Переводчик 譯者",
        .copyright = u"© 2026",
        .source = u"https://example.org/score",
    };
    for (const bool useTemplate : { false, true }) {
        ScoreSession score;
        const size_t firstInstrument = 0;
        const auto created = useTemplate ? score.newScoreFromTemplate(0, info)
                             : score.newScoreFromInstruments({ &firstInstrument, 1 }, { .measures = 4 }, info);
        if (!created || score.metadata() != info || !score.hasUnsavedChanges()) {
            std::cerr << "Score setup did not apply the project metadata\n";
            return false;
        }
        auto archive = score.saveScore();
        io::Buffer input(&archive);
        mu::engraving::MscReader::Params params;
        params.device = &input;
        mu::engraving::MscReader reader(params);
        const auto xml = reader.open() ? reader.readScoreFile() : ByteArray();
        if (xml.empty() || std::string_view(xml.constChar(), xml.size()).find("<text>Весна &amp; &lt;лето&gt;</text>") == std::string::npos) {
            std::cerr << "The title frame did not preserve Unicode and special characters\n";
            return false;
        }
        ScoreSession reopened;
        if (!reopened.openScore("metadata.mscz", archive) || reopened.metadata() != info || reopened.hasUnsavedChanges()
            || reopened.setMetadata(info) || !reopened.createParts() || !reopened.switchPart(0)) {
            std::cerr << "The project metadata did not survive reopening or switching to a part\n";
            return false;
        }
        const auto before = reopened.projectMetadata();
        auto edited = before;
        edited.basic.title = u"Updated work title";
        edited.basic.composer.clear();
        edited.details = { u"2023-02-29", u"Op. 12", u"Весна & лето", u"Ⅱ" };
        if (reopened.setProjectMetadata(edited) || reopened.projectMetadata() != before) {
            std::cerr << "An invalid creation date changed project properties\n";
            return false;
        }
        edited.details.creationDate = u"2024-02-29";
        edited.custom.insert_or_assign(u"composer", u"Reserved tag");
        if (reopened.setProjectMetadata(edited) || reopened.projectMetadata() != before) {
            std::cerr << "A custom property overwrote a standard metadata field\n";
            return false;
        }
        edited.custom.erase(u"composer");
        edited.custom.insert_or_assign(u"Каталог & архив", u"Первое издание <2026> 🎼");
        edited.custom.insert_or_assign(u"Edition", u"Original");
        if (!reopened.setProjectMetadata(edited) || reopened.projectMetadata() != edited || !reopened.hasUnsavedChanges()) {
            std::cerr << "Editing the project properties from a linked part failed\n";
            return false;
        }
        reopened.undoRedo(true);
        if (reopened.projectMetadata() != before || reopened.activePart() != 0) {
            std::cerr << "Undo did not restore the project properties\n";
            return false;
        }
        reopened.undoRedo(false);
        ScoreSession saved;
        if (!saved.openScore("updated.mscz", reopened.saveScore()) || saved.projectMetadata() != edited || saved.partNames().empty()) {
            std::cerr << "The updated project properties or parts did not survive saving\n";
            return false;
        }
        auto changed = edited;
        changed.custom.erase(u"Edition");
        changed.custom.erase(u"Каталог & архив");
        changed.custom.insert_or_assign(u"Catalogue", u"Второе издание");
        if (!saved.setProjectMetadata(changed)) {
            return false;
        }
        saved.undoRedo(true);
        if (saved.projectMetadata() != edited) {
            return false;
        }
        saved.undoRedo(false);
        if (!reopened.openScore("renamed.mscz", saved.saveScore()) || reopened.projectMetadata() != changed) {
            std::cerr << "Renaming and removing custom fields did not survive saving\n";
            return false;
        }
    }
    std::cout << "Verified project properties, Unicode title frames, linked parts, undo, redo and MSCZ round-trips\n";
    return true;
}

static bool testDesktopStaffSetupParity()
{
    using namespace android;
    ScoreSession score;
    if(!score.newScore(ScoreTemplate::Piano) || !score.selectInstrumentStaff(0,0))return false;
    const auto original=score.instrumentStaffPopup(0,0);
    if(!original)return false;
    const auto verify=[&](bool valid,const char* message){ if(!valid)std::cerr<<"Staff popup: "<<message<<"\n";return valid; };
    if(!verify(score.setInstrumentStaffPopup(0,0,StaffPopupOption::Small)
        && score.instrumentStaffPopup(0,0)->small != original->small,"small staff") ||
       !verify(score.setInstrumentStaffPopup(0,0,StaffPopupOption::Cutaway)
        && score.instrumentStaffPopup(0,0)->cutaway != original->cutaway,"cutaway") ||
       !verify(score.setInstrumentStaffPopup(0,0,StaffPopupOption::HideEmpty,2)
        && score.instrumentStaffPopup(0,0)->hideEmpty==2,"hide empty staff") ||
       !verify(score.setInstrumentStaffPopup(0,0,StaffPopupOption::ShowWhenSystemEmpty)
        && score.instrumentStaffPopup(0,0)->showWhenSystemEmpty!=original->showWhenSystemEmpty,"show in empty system"))return false;
    for(int i=0;i<4;++i)score.undoRedo(true);
    if(!verify(score.instrumentStaffPopup(0,0)==original,"undo all staff popup edits"))return false;
    const auto count=score.instrumentStaves(0).size();
    if(!verify(score.addLinkedInstrumentStaff(0,0)&&score.instrumentStaves(0).size()==count+1,"create linked staff"))return false;
    score.undoRedo(true);
    if(!verify(score.instrumentStaves(0).size()==count,"undo linked staff"))return false;
    if(!score.selectInstrumentStaff(0,0))return false;
    const auto part=score.instrumentPartSettings(0);
    if(!part)return false;
    LayoutDialog dialog(LayoutDialogKind::Staff,score);
    const auto render=[&] {
        auto provider=std::make_shared<draw::BufferedPaintProvider>();
        draw::Painter painter(provider,"Staff/Part properties");
        std::vector<EditorButton> buttons;
        const RectF panel(0,0,788,673);
        dialog.paint(painter,buttons,panel,panel,score);
        painter.endDraw();
        return buttons;
    };
    auto buttons=render();
    const auto findField=[&](String title)->std::optional<int>{
        for(const auto& button:buttons)if(button.action==Action::LayoutText&&dialog.textLabel(size_t(button.argument))==title)return button.argument;
        return {};
    };
    const auto longName=findField(u"Long instrument name:");
    const auto pitch=findField(u"Amateur range: lowest pitch");
    const auto scale=findField(u"Scale (%)");
    if(!verify(longName&&pitch&&scale&&dialog.textMultiline(*longName),"painted editable form fields"))return false;
    if(!verify(dialog.setTextValue(*longName,u"First\nSecond",score)
        && dialog.setTextValue(*pitch,u"C3",score)&&dialog.setTextValue(*scale,u"110",score),"stage fields"))return false;
    if(!verify(score.instrumentPartSettings(0)==part,"editing draft is non-destructive"))return false;
    const auto apply=std::find_if(buttons.begin(),buttons.end(),[](const auto& b){return b.action==Action::LayoutApply&&b.argument==1;});
    const auto beforeApply=score.historyIndex();
    if(!verify(apply!=buttons.end()&&dialog.apply(score)&&score.historyIndex()==beforeApply+1,"apply staff-part staged settings as one undo command"))return false;
    if(!verify(score.instrumentPartSettings(0)->minAmateur==48&&score.instrumentName(0,false)==u"First\nSecond"
        && score.staffSettings()&&std::abs(score.staffSettings()->scale-110.)<.001,"actual range, multiline name, scale"))return false;
    // The native engraving setter performs transposition and spelling preference, not a display-only change.
    auto draft=*score.instrumentPartSettings(0);
    draft.interval=4;draft.up=false;draft.preferSharpFlat=2;
    if(!verify(score.applyInstrumentPartSettings(0,draft)&&score.instrumentPartSettings(0)->interval==4&&!score.instrumentPartSettings(0)->up,
        "native instrument transposition"))return false;
    score.undoRedo(true);
    if(!verify(score.instrumentPartSettings(0)->interval==part->interval,"undo transposition"))return false;
    ScoreSession reopened;
    if(!verify(reopened.openScore("staff-properties.mscz",score.saveScore())&&reopened.instrumentName(0,false)==u"First\nSecond"
        && reopened.instrumentPartSettings(0)->minAmateur==48,"MSCZ part settings round trip"))return false;
    const auto& catalog=instrumentCatalog();
    const auto clarinet=std::find_if(catalog.begin(),catalog.end(),[](const auto& row){return row.identifier=="bb-clarinet";});
    if(clarinet==catalog.end()||!score.selectInstrumentStaff(0,0))return false;
    const auto priorInstrument=score.scoreInstruments()[0].templateId;
    const auto beforeReplacement=score.historyIndex();
    {
        LayoutDialog canceled(LayoutDialogKind::Staff,score);
        if(!verify(canceled.stageInstrumentReplacement(size_t(clarinet-catalog.begin()),score),"stage replacement template"))return false;
    } // original Cancel discards the draft, not the existing instrument
    if(!verify(score.scoreInstruments()[0].templateId==priorInstrument&&score.historyIndex()==beforeReplacement,"cancel replacement without modifying score"))return false;
    LayoutDialog replacement(LayoutDialogKind::Staff,score);
    if(!verify(replacement.stageInstrumentReplacement(size_t(clarinet-catalog.begin()),score)&&replacement.apply(score)
         && score.scoreInstruments()[0].templateId!=priorInstrument && score.historyIndex()==beforeReplacement+1,"apply replacement as one undo command"))return false;
    score.undoRedo(true);
    if(!verify(score.scoreInstruments()[0].templateId==priorInstrument,"undo replacement"))return false;
    std::cout<<"Verified native staff gear settings, linked staff, painted Staff/Part properties, pitch range, transposition, staged replacement and persistence\n";
    return true;
}

static bool testLayoutDialogScrolling()
{
    using namespace android;
    using Area = LayoutDialog::ScrollArea;
    ScoreSession score;
    const auto& catalog = instrumentCatalog();
    const auto flute = std::find_if(catalog.begin(), catalog.end(), [](const auto& item) { return item.identifier == "flute"; });
    if (flute == catalog.end()) return false;
    std::array<size_t, 8> instruments;
    instruments.fill(size_t(flute - catalog.begin()));
    if (!score.newScoreFromInstruments(instruments, { .measures = 4 })
        || !score.selectTimelineRange({ 1, 0 }, { 1, 0 })) return false;
    const RectF screen(0., 0., 760., 420.);
    const RectF staffScreen(0., 0., 760., 270.);
    const auto render = [&](LayoutDialog& dialog, bool small = false) {
        auto provider = std::make_shared<draw::BufferedPaintProvider>();
        draw::Painter painter(provider, "Scrollable layout dialog");
        std::vector<EditorButton> buttons;
        const auto bounds = small ? staffScreen : screen;
        dialog.paint(painter, buttons, bounds, bounds, score);
        painter.endDraw();
        return buttons;
    };
    const auto has = [](const auto& buttons, Action action, int argument) {
        return std::any_of(buttons.begin(), buttons.end(), [=](const auto& b) {
            return b.action == action && b.argument == argument;
        });
    };
    const auto noPages = [](const auto& buttons) {
        return std::none_of(buttons.begin(), buttons.end(), [](const auto& b) { return b.action == Action::LayoutMore; });
    };
    const auto row = [](const auto& buttons, const LayoutDialog& dialog, Area area) -> std::optional<EditorButton> {
        const auto it = std::find_if(buttons.begin(), buttons.end(), [&](const auto& b) {
            return b.action != Action::BlockInput && dialog.scrollAreaAt(b.bounds.center()) == area;
        });
        return it == buttons.end() ? std::nullopt : std::optional<EditorButton>(*it);
    };
    LayoutDialog style(LayoutDialogKind::Style, score);
    auto buttons = render(style);
    const auto sidebar = row(buttons, style, Area::Sidebar);
    const auto content = row(buttons, style, Area::Content);
    if (!sidebar || !content || !noPages(buttons) || !has(buttons, Action::LayoutTab, 0)
        || !style.scrollbarAt(Area::Sidebar, { sidebar->bounds.right() + 5., sidebar->bounds.center().y() })) {
        std::cerr << "Style dialog scroll regions or scrollbar missing\n";
        return false;
    }
    const auto leftBefore = sidebar->bounds;
    if (!style.scroll(Area::Content, 19.)) return false;
    buttons = render(style);
    const auto leftAfter = row(buttons, style, Area::Sidebar);
    const auto rightAfter = row(buttons, style, Area::Content);
    if (!leftAfter || leftBefore != leftAfter->bounds || !rightAfter || rightAfter->bounds == content->bounds
        || !noPages(buttons) || !style.pageScroll(1)) return false;
    buttons = render(style);
    if (!style.dragScrollbar(Area::Sidebar, 10000.) || !noPages(buttons)) return false;
    buttons = render(style);
    if (has(buttons, Action::LayoutTab, 0) || !has(buttons, Action::LayoutTab, 39)
        || style.scroll(Area::Sidebar, 1.)) return false;
    style.change(Action::LayoutTab, 39, score);
    buttons = render(style);
    if (!has(buttons, Action::LayoutTab, 39) || !noPages(buttons)) return false;
    if (!style.dragScrollbar(Area::Sidebar, -10000.)) return false;
    buttons = render(style);
    if (!has(buttons, Action::LayoutTab, 0)) return false;

    // Desktop radio choices have actual style bindings, not decorative controls.
    LayoutDialog scoreStyle(LayoutDialogKind::Style, score);
    render(scoreStyle);
    scoreStyle.scroll(Area::Content, 10000.);
    buttons = render(scoreStyle);
    const auto selectChoice = [&](const String& title) {
        const auto it = std::find_if(buttons.begin(), buttons.end(), [&](const auto& b) {
            return b.action == Action::LayoutPick && b.title == title && b.argument < -10000;
        });
        if (it == buttons.end()) return false;
        scoreStyle.change(it->action, it->argument, score);
        return true;
    };
    if (!selectChoice(u"Eighth") || !selectChoice(u"Hide") || !scoreStyle.apply(score)) {
        std::cerr << "Score style radio buttons unavailable or apply failed\n";
        for (const auto& b : buttons) if (b.action == Action::LayoutPick) std::cerr << b.title.toStdString() << " " << b.argument << "\n";
        return false;
    }
    const auto styleValues = score.layoutStyle();
    if (styleValues[size_t(StyleField::Studio_swingUnit)].text.empty()
        || (styleValues[size_t(StyleField::Studio_firstSystemInstNameVisibility)].number != 2.
            && styleValues[size_t(StyleField::Studio_subsSystemInstNameVisibility)].number != 2.)) {
        std::cerr << "Score style radio values not committed: " << styleValues[size_t(StyleField::Studio_swingUnit)].text.toStdString() << ' '
                  << styleValues[size_t(StyleField::Studio_firstSystemInstNameVisibility)].number << ' '
                  << styleValues[size_t(StyleField::Studio_subsSystemInstNameVisibility)].number << '\n';
        return false;
    }
    score.undoRedo(true);
    if (!score.selectTimelineRange({ 1, 0 }, { 1, 0 })) return false;

    LayoutDialog text(LayoutDialogKind::TextStyles, score);
    buttons = render(text);
    if (!row(buttons, text, Area::Sidebar) || !noPages(buttons)
        || !text.scroll(Area::Sidebar, 10000.)) return false;
    buttons = render(text);
    const int lastStyle = -int(scoreTextStyles().size());
    if (!has(buttons, Action::LayoutPick, lastStyle) || has(buttons, Action::LayoutPick, -1)
        || !noPages(buttons)) return false;
    text.change(Action::LayoutPick, lastStyle, score);
    buttons = render(text);
    if (!has(buttons, Action::LayoutPick, lastStyle)) return false;
    const auto search = std::find_if(buttons.begin(), buttons.end(), [](const auto& b) { return b.title == u"Find text style"; });
    if (search == buttons.end() || !text.setTextValue(search->argument, u"Title", score)) return false;
    buttons = render(text);
    if (row(buttons, text, Area::Sidebar) || !noPages(buttons)) return false;

    LayoutDialog staff(LayoutDialogKind::Staff, score);
    buttons = render(staff, true);
    if (!row(buttons, staff, Area::Content) || !noPages(buttons) || !staff.scroll(Area::Content, 10000.)) return false;
    buttons = render(staff, true);
    if (staff.scroll(Area::Content, 1.) || !noPages(buttons)) return false;

    LayoutDialog measure(LayoutDialogKind::Measure, score);
    buttons = render(measure);
    if (!row(buttons, measure, Area::Sidebar) || !noPages(buttons) || !has(buttons, Action::LayoutPick, 100)
        || !measure.scroll(Area::Sidebar, 10000.)) return false;
    buttons = render(measure);
    if (has(buttons, Action::LayoutPick, 100) || !has(buttons, Action::LayoutPick, 100 + 7 * 3 + 1)
        || !noPages(buttons) || !has(buttons, Action::LayoutAdjust, 1)) return false;
    measure.change(Action::LayoutPick, 100 + 7 * 3 + 1, score);
    if (!measure.apply(score) || !score.measureSettings() || !score.measureSettings()->staves.back().stemless) return false;
    std::cout << "Verified independent scroll areas, scrollbar drag/clamp, filtered text styles, staff and measure table without pagination\n";
    return true;
}

// Every formerly missing desktop binding is exercised through a painted native
// Style dialog control, read back from the engraving engine, and undone.
static bool testDesktopStyleParity()
{
    using namespace android;
    struct Entry { StyleField field; const char* name; };
    static constexpr Entry entries[] {
#define LAYOUT_STYLE(field, sid, ...) { StyleField::field, #field },
#include "layout_styles.inc"
#undef LAYOUT_STYLE
    };
    ScoreSession score;
    if (!score.newScore(ScoreTemplate::Piano)
        || !score.startNoteInput(mu::engraving::NoteEntryMethod::BY_NOTE_NAME, 0)) return false;
    // A real opening note followed by empty measures exercises multimeasure
    // rests without collapsing an entirely empty score into one system-less measure.
    score.padNote(mu::engraving::Pad::NOTE4);
    score.enterNote(0, false, 0);
    score.endNoteInput();
    const auto same = [](const StyleSetting& a, const StyleSetting& b) {
        return std::abs(a.number - b.number) < .000001 && std::abs(a.second - b.second) < .000001 && a.text == b.text;
    };
    const auto tabFor = [&](StyleField field) {
        int tab = -1;
        std::u16string_view previous;
        for (size_t i = 0; i <= size_t(field); ++i) {
            const auto name = std::u16string_view(styleFieldSpec(StyleField(i)).section);
            if (name != previous) { ++tab; previous = name; }
        }
        return tab;
    };
    // Use rendered reset hit targets, both at narrow and desktop sizes.
    for (const auto field : { StyleField::StaffLineWidth, StyleField::Parity_slurShowTabSimple,
                             StyleField::Parity_hairpinPosAbove }) {
        auto defaults = score.layoutStyle(true);
        const auto i = size_t(field);
        auto baseline = score.layoutStyle();
        const bool pair = field == StyleField::Parity_slurShowTabSimple;
        baseline[i] = defaults[i];
        if (pair) baseline[i + 1] = defaults[i + 1];
        if (!score.applyLayoutStyle(baseline)) return false;
        LayoutDialog dialog(LayoutDialogKind::Style, score);
        dialog.change(Action::LayoutTab, tabFor(field), score);
        const RectF screen(0., 0., 620., 820.);
        const auto visible = [&](Action action, int argument) -> std::optional<EditorButton> {
            for (int n = 0; n < 30; ++n) {
                auto provider = std::make_shared<draw::BufferedPaintProvider>();
                draw::Painter painter(provider, "Style reset arrow");
                std::vector<EditorButton> buttons;
                dialog.paint(painter, buttons, screen, screen, score);
                painter.endDraw();
                for (const auto& button : buttons) {
                    if (button.action == action && button.argument == argument && button.bounds.isValid()) return button;
                }
                if (!dialog.scroll(LayoutDialog::ScrollArea::Content, 250.)) break;
            }
            return {};
        };
        const int editId = pair ? int(i + 1) : field == StyleField::Parity_hairpinPosAbove ? int(i) + 1000 : int(i);
        auto control = visible(pair ? Action::LayoutPick : Action::LayoutText, editId);
        if (!control) { std::cerr << "Style reset editor not painted: " << i << '\n'; return false; }
        // The neutral arrow must not be a live button, in the same viewport.
        const auto arrowInViewport = [&]() {
            auto provider = std::make_shared<draw::BufferedPaintProvider>();
            draw::Painter painter(provider, "Style reset arrow state");
            std::vector<EditorButton> buttons;
            dialog.paint(painter, buttons, screen, screen, score);
            painter.endDraw();
            return std::any_of(buttons.begin(), buttons.end(), [&](const auto& button) {
                return button.action == Action::LayoutReset && button.argument == int(i + 1);
            });
        };
        if (arrowInViewport()) return false;
        if (pair) dialog.change(control->action, control->argument, score);
        else {
            const double old = field == StyleField::Parity_hairpinPosAbove ? defaults[i].second : defaults[i].number;
            if (!dialog.setTextValue(control->argument, String::number(old + .1, 6), score)) return false;
        }
        if (!arrowInViewport()) { std::cerr << "Style reset arrow inactive after edit: " << i << '\n'; return false; }
        auto reset = visible(Action::LayoutReset, int(i + 1));
        if (!reset) return false;
        dialog.change(reset->action, reset->argument, score);
        if (arrowInViewport() || !dialog.apply(score) || !same(score.layoutStyle()[i], defaults[i])
            || (pair && !same(score.layoutStyle()[i+1], defaults[i+1]))) return false;
    }
    std::cout << "Verified rendered style reset arrow default/edited/reset states, scalar, XY and paired tablature at narrow width\n";
    auto changes = score.layoutStyle();
    size_t tested = 0;
    for (const auto& entry : entries) {
        if (!std::string_view(entry.name).starts_with("Parity_") && !std::string_view(entry.name).starts_with("Visual_")) continue;
        const auto field = entry.field;
        const auto id = size_t(field);
        const auto& spec = styleFieldSpec(field);
        auto prepared = score.layoutStyle();
        const auto on = [&](StyleField dep, double value = 1.) { prepared[size_t(dep)].number = value; };
        const auto section = std::u16string_view(spec.section);
        if (section == u"System") {
            on(StyleField::Studio_dividerLeft);
            on(StyleField::Studio_dividerRight);
        }
        on(StyleField::MultiMeasureRests, section == u"Rests" && field != StyleField::Visual_multiVoiceRestTwoSpaceOffset
           && field != StyleField::Visual_mergeMatchingRests ? 1. : 0.);
        if (section == u"Rests") {
            on(StyleField::Parity_minEmptyMeasures, 1.);
            on(StyleField::Parity_singleMeasureMMRestUseNormalRest);
            on(StyleField::Parity_mmRestConstantWidth, field == StyleField::Parity_mmRestReferenceWidth ? 1. : 0.);
            on(StyleField::Parity_oldStyleMultiMeasureRests, field == StyleField::Parity_mmRestOldStyleMaxMeasures ? 1. : 0.);
        } else if (section == u"Lyrics") {
            on(StyleField::Extra_lyricsLimitDashCount);
            on(StyleField::Parity_lyricsMaxDashCount, 2.);
        } else if (section == u"Dynamics & hairpins") {
            on(StyleField::Parity_dynamicsOverrideFont);
        } else if (section == u"Tablature") {
            on(StyleField::Parity_tabShowTiedFret);
        } else if (section == u"Chord symbols") {
            on(StyleField::Parity_displayCapoChords);
        } else if (section == u"Ottavas") {
            on(StyleField::Parity_ottavaLineStyle);
        } else if (section == u"Pedal lines") {
            on(StyleField::Parity_pedalLineStyle);
        } else if (section == u"Text lines") {
            on(StyleField::Parity_textLineLineStyle);
        } else if (section == u"System text lines") {
            on(StyleField::Parity_systemTextLineLineStyle);
        }
        if (!score.applyLayoutStyle(prepared)) {
            std::cerr << "Could not prepare style dependencies for " << entry.name << '\n';
            return false;
        }
        const auto baseline = score.layoutStyle();
        auto expected = baseline[id];
        LayoutDialog dialog(LayoutDialogKind::Style, score);
        dialog.change(Action::LayoutTab, tabFor(field), score);
        const RectF screen(0., 0., 1024., 670.);
        const auto paint = [&]() {
            auto provider = std::make_shared<draw::BufferedPaintProvider>();
            draw::Painter painter(provider, "Desktop style parity");
            std::vector<EditorButton> buttons;
            dialog.paint(painter, buttons, screen, screen, score);
            painter.endDraw();
            return buttons;
        };
        // Scroll to the actual control in the form, preserving the parent layout's
        // independent sidebar/content offsets rather than dispatching invisible IDs.
        const auto visibleControl = [&](Action action, int argument) -> std::optional<EditorButton> {
            auto buttons = paint();
            for (int n = 0; n < 30; ++n) {
                const auto it = std::find_if(buttons.begin(), buttons.end(), [&](const auto& button) {
                    return button.action == action && button.argument == argument && button.bounds.isValid();
                });
                if (it != buttons.end()) return *it;
                if (!dialog.scroll(LayoutDialog::ScrollArea::Content, 350.)) break;
                buttons = paint();
            }
            return {};
        };
        bool ok = false;
        if (spec.kind == StyleKind::Toggle) {
            const auto button = visibleControl(Action::LayoutPick, int(id));
            expected.number = expected.number == 0. ? 1. : 0.;
            if (button) { dialog.change(button->action, button->argument, score); ok = true; }
        } else if (isNumericStyle(spec.kind)) {
            const auto button = visibleControl(Action::LayoutText, int(id));
            const auto next = [&](double value) {
                if (value + spec.step <= spec.maximum && value + spec.step >= spec.minimum) return value + spec.step;
                if (value - spec.step >= spec.minimum && value - spec.step <= spec.maximum) return value - spec.step;
                return spec.minimum;
            };
            expected.number = next(expected.number);
            if (button) ok = dialog.setTextValue(button->argument, String::number(expected.number * spec.displayScale, 6), score);
            if (ok && spec.kind == StyleKind::Point) {
                expected.second = next(expected.second);
                // Secondary editor is the actual Y-spinbox, not an independent fake property.
                const auto y = visibleControl(Action::LayoutText, int(id) + 1000);
                ok = y && dialog.setTextValue(y->argument, String::number(expected.second, 6), score);
            }
        } else {
            const auto options = styleFieldOptions(field);
            const auto selected = [&](const StyleOption& option) {
                return option.text ? expected.text == option.text : expected.number == option.value;
            };
            const auto it = std::find_if(options.begin(), options.end(), [&](const StyleOption& option) { return !selected(option); });
            if (it != options.end()) {
                const int arg = -30000 - int(id) * 16 - int(it - options.begin());
                if (spec.kind == StyleKind::Combo) {
                    const auto combo = visibleControl(Action::LayoutPick, int(id));
                    if (combo) dialog.change(combo->action, combo->argument, score);
                }
                const auto button = visibleControl(Action::LayoutPick, arg);
                if (button) {
                    dialog.change(button->action, button->argument, score);
                    if (it->text) expected.text = it->text;
                    else expected.number = it->value;
                    ok = true;
                }
            }
        }
        if (!ok || !dialog.apply(score) || !same(score.layoutStyle()[id], expected)) {
            const auto current = score.layoutStyle()[id];
            std::cerr << "Desktop style parity control or apply failed: " << entry.name
                      << " expected " << expected.number << "," << expected.second << "," << expected.text.toStdString()
                      << " got " << current.number << "," << current.second << "," << current.text.toStdString() << '\n';
            return false;
        }
        changes[id] = score.layoutStyle()[id];
        score.undoRedo(true);
        if (!same(score.layoutStyle()[id], baseline[id])) {
            std::cerr << "Desktop style parity undo failed: " << entry.name << '\n';
            return false;
        }
        ++tested;
    }
    // Serialise all changed properties through standard MSCZ and MSS, without
    // depending on a private test-only model or rewriting the score XML.
    if (tested != 126 || !score.applyLayoutStyle(changes)) return false;
    const auto expected = score.layoutStyle();
    ScoreSession reopened, imported;
    if (!reopened.openScore("desktop-style-parity.mscz", score.saveScore())
        || !imported.newScore(ScoreTemplate::Piano) || !imported.importStyle(score.exportStyle())) return false;
    for (const auto& entry : entries) {
        if (!std::string_view(entry.name).starts_with("Parity_") && !std::string_view(entry.name).starts_with("Visual_")) continue;
        const auto i = size_t(entry.field);
        if (!same(reopened.layoutStyle()[i], expected[i]) || !same(imported.layoutStyle()[i], expected[i])) {
            std::cerr << "Desktop style parity MSCZ/MSS round-trip failed: " << entry.name << '\n';
            return false;
        }
    }
    std::cout << "Verified 122 missing desktop style bindings plus capo-display dependency and three QML-only desktop controls through painted controls, undo and MSCZ/MSS round-trips\n";
    return true;
}

static bool testLayoutDialogs()
{
    using namespace android;
    ScoreSession score;
    if (!score.newScore(ScoreTemplate::Piano) || !score.createParts()
        || !score.selectTimelineRange({ 1, 0 }, { 1, 0 })) {
        return false;
    }
    if (!smokeLanguage(InterfaceLanguage::Russian, "en")) return false;
    bool valid = uiText(u"Page Settings…") == u"Параметры страницы…"
                 && uiText(u"System Layout…") == u"Тактов на систему…";
    size_t sectionCount = 0;
    std::u16string_view previous;
    for (size_t i = 0; i < size_t(StyleField::Count); ++i) {
        const auto& field = styleFieldSpec(StyleField(i));
        if (previous != field.section) {
            previous = field.section;
            ++sectionCount;
        }
        valid &= uiText(field.section) != field.section && uiText(field.label) != field.label;
    }
    valid &= sectionCount == 40;
    for (auto kind : { LayoutDialogKind::Page, LayoutDialogKind::Style, LayoutDialogKind::Measure,
                       LayoutDialogKind::Staff, LayoutDialogKind::Systems, LayoutDialogKind::TextStyles }) {
        LayoutDialog dialog(kind, score);
        const size_t pages = kind == LayoutDialogKind::Style ? sectionCount : 1;
        for (size_t page = 0; page < pages; ++page) {
            if (page) { dialog.change(Action::LayoutTab, int(page), score); }
            for (auto size : { dialog.preferredSize(), SizeF(370., 215.) }) {
                const RectF screen(0., 0., size.width(), size.height());
                auto provider = std::make_shared<draw::BufferedPaintProvider>();
                draw::Painter painter(provider, "Layout dialogs");
                std::vector<EditorButton> buttons;
                dialog.paint(painter, buttons, screen, screen, score);
                painter.endDraw();
                valid &= std::any_of(buttons.begin(), buttons.end(), [](const auto& b) { return b.action == Action::LayoutCancel; });
                for (const auto& b : buttons) {
                    valid &= b.bounds.isValid() && screen.contains(b.bounds.center());
                }
            }
        }
    }
    setInterfaceLanguage(InterfaceLanguage::English, "en");
    LayoutDialog page(LayoutDialogKind::Page, score);
    if (!valid || page.setTextValue(0, u"nan", score) || !page.setTextValue(0, u"215,9", score)) {
        std::cerr << "Layout dimensions, labels or numeric validation failed\n";
        return false;
    }
    page.change(Action::LayoutPick, 3, score);
    page.change(Action::LayoutPick, -1, score);
    if (page.textValue(0) != u"8.5" || !page.apply(score) || !score.switchPart(0)
        || std::abs(score.pageSettings().width - 215.9) > .001 || !score.switchPart(std::nullopt)) {
        std::cerr << "Layout units or part propagation failed\n";
        return false;
    }
    LayoutDialog style(LayoutDialogKind::Style, score);
    const auto id = size_t(StyleField::Extra_staffUpperBorder);
    if (!style.setTextValue(id, u"8.25", score) || !style.apply(score) || score.layoutStyle()[id].number != 8.25) {
        std::cerr << "Style editing failed\n";
        return false;
    }
    LayoutDialog text(LayoutDialogKind::TextStyles, score);
    const auto sizeField = size_t(TextStyleField::Size);
    if (!text.setTextValue(sizeField, u"26", score)) { return false; }
    text.change(Action::LayoutPick, -2, score);
    if (!text.setTextValue(sizeField, u"17", score)) { return false; }
    text.change(Action::LayoutPick, -1, score);
    if (text.textValue(sizeField) != u"26" || !text.apply(score)
        || score.textStyleSettings(scoreTextStyles().at(1).id)->fields[sizeField]->number != 17.) {
        std::cerr << "Text style changes were lost during navigation\n";
        return false;
    }
    LayoutDialog locks(LayoutDialogKind::Systems, score);
    locks.change(Action::LayoutPick, 1, score);
    if (!locks.apply(score)) { return false; }
    locks.change(Action::LayoutPick, 2, score);
    if (!locks.apply(score)) { return false; }
    std::cout << "Verified six layout dialogs, Russian labels, inch conversion, linked parts, styles and system locks\n";
    return true;
}

// Compare actual emitted input/button targets across widths, not just a mockup.
static bool testUnifiedFormControls()
{
    using namespace android;
    ScoreSession score;
    if (!score.newScore(ScoreTemplate::Piano)) return false;
    const auto field=StyleField::StaffLineWidth;
    int tab=-1;
    std::u16string_view previous;
    for(size_t i=0;i<=size_t(field);++i) {
        const auto section=std::u16string_view(styleFieldSpec(StyleField(i)).section);
        if(section!=previous){++tab;previous=section;}
    }
    const int id=int(field);
    for(const auto language:{InterfaceLanguage::English,InterfaceLanguage::Russian}) {
        if (!smokeLanguage(language,"en")) return false;
        for(double width:{370.,620.,980.}) {
            LayoutDialog dialog(LayoutDialogKind::Style,score);
            dialog.change(Action::LayoutTab,tab,score);
            const RectF screen(0.,0.,width,760.);
            std::optional<EditorButton> minus,value,plus;
            bool triangles=false;
            for(int attempt=0;attempt<20;++attempt) {
                auto provider=std::make_shared<draw::BufferedPaintProvider>();
                draw::Painter painter(provider,"Canonical Style controls");
                std::vector<EditorButton> buttons;
                dialog.paint(painter,buttons,screen,screen,score);
                painter.endDraw();
                const auto data=provider->drawData();
                if(data){
                    const auto visit=[&](auto&& self,const draw::DrawData::Item& item)->void{
                        for(const auto& part:item.datas)for(const auto& text:part.texts)
                            triangles|=text.text==u"▲"||text.text==u"▼";
                        for(const auto& child:item.chilren)self(self,child);
                    };
                    visit(visit,data->item);
                }
                minus.reset();plus.reset();value.reset();
                for(const auto& b:buttons) {
                    if(b.action==Action::LayoutAdjust&&b.argument==-id-1)minus=b;
                    if(b.action==Action::LayoutAdjust&&b.argument==id+1)plus=b;
                    if(b.action==Action::LayoutText&&b.argument==id)value=b;
                }
                if(minus&&plus&&value)break;
                if(!dialog.scroll(LayoutDialog::ScrollArea::Content,240.))break;
            }
            if(triangles||!minus||!value||!plus||minus->bounds.intersects(value->bounds)||plus->bounds.intersects(value->bounds)
                ||minus->bounds.right()>value->bounds.left()||value->bounds.right()>plus->bounds.left()
                ||minus->bounds.top()!=plus->bounds.top()||minus->bounds.height()!=plus->bounds.height()
                ||minus->title!=uiText(u"Decrease")||plus->title!=uiText(u"Increase")){
                std::cerr<<"Canonical Style stepper layout/semantics failed at width "<<width<<"\n";
                setInterfaceLanguage(InterfaceLanguage::English,"en");
                return false;
            }
            const auto starting=dialog.textValue(id);
            dialog.change(plus->action,plus->argument,score);
            if(dialog.textValue(id)==starting)return false;
            dialog.change(minus->action,minus->argument,score);
            if(dialog.textValue(id)!=starting)return false;
        }
    }
    setInterfaceLanguage(InterfaceLanguage::English,"en");
    std::cout<<"Canonical Style input and both step targets verified in English and Russian at 370, 620 and 980 widths\n";
    return true;
}

static bool testLayoutEditing()
{
    if (!testLayoutDialogs() || !testLayoutDialogScrolling() || !testDesktopStaffSetupParity() || !testDesktopStyleParity() || !testUnifiedFormControls()) { return false; }
    using namespace android;
    using namespace mu::engraving;
    ScoreSession score;
    const auto& catalog = instrumentCatalog();
    const auto flute = std::find_if(catalog.begin(), catalog.end(), [](const auto& entry) { return entry.identifier == "flute"; });
    const size_t instrument = static_cast<size_t>(flute - catalog.begin());
    if (!score.newScoreFromInstruments({ &instrument, 1 }, { .measures = 12 })) {
        return false;
    }
    const auto originalPage = score.pageSettings();
    auto page = originalPage;
    page.width = 215.9;
    page.height = 279.4;
    page.left = 19.;
    page.right = 23.;
    page.firstPage = 5;
    page.staffSpace = 1.55;
    if (!score.applyPageSettings(page) || std::abs(score.pageSettings().width - page.width) > 1e-6
        || !score.hasUnsavedChanges() || score.pageSettings().firstPage != 5) {
        std::cerr << "Page format did not apply\n";
        return false;
    }
    score.undoRedo(true);
    if (score.pageSettings() != originalPage || score.hasUnsavedChanges()) {
        std::cerr << "Page settings did not undo as one operation\n";
        return false;
    }
    score.undoRedo(false);
    auto style = score.layoutStyle();
    style[static_cast<size_t>(StyleField::OddFooterCenter)].text = u"$p · Вёрстка";
    style[static_cast<size_t>(StyleField::StaffDistance)].number = 9.;
    style[static_cast<size_t>(StyleField::MusicFont)].text = u"Bravura";
    ScoreSession imported;
    if (!score.applyLayoutStyle(style) || !imported.newScore(ScoreTemplate::TrebleClef)
        || !imported.importStyle(score.exportStyle()) || imported.layoutStyle() != score.layoutStyle()
        || std::abs(imported.pageSettings().width - page.width) > .01
        || imported.importStyle(ByteArray("<museScore><Style><pageWidth>0</pageWidth></Style></museScore>"))
        || imported.importStyle(ByteArray("<museScore><Style>"))) {
        std::cerr << "Style file interchange or validation failed\n";
        return false;
    }
    if (!score.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0)) {
        return false;
    }
    score.enterNote(0, false, 0);
    score.endNoteInput();
    const auto notes = score.noteEvents();
    if (notes.empty() || !score.selectTimelineRange({ 0, 0 }, { 0, 0 }) || !score.measureSettings() || !score.staffSettings()) {
        std::cerr << "Unable to select a staff and measure\n";
        return false;
    }
    auto measure = *score.measureSettings();
    measure.stretch = 1.5;
    measure.numbering = android::MeasureNumber::Show;
    auto staff = *score.staffSettings();
    staff.scale = 85.;
    staff.extraDistance = 1.;
    if (!score.applyMeasureSettings(measure) || score.measureSettings()->stretch != 1.5
        || !score.applyStaffSettings(staff) || std::abs(score.staffSettings()->scale - staff.scale) > 1e-6) {
        std::cerr << "Measure or staff properties did not apply\n";
        return false;
    }
    if (!score.itemProperty(ItemProperty::Visible).supported) {
        return false;
    }
    const auto offset = score.itemProperty(ItemProperty::OffsetX);
    score.changeItemProperty(ItemProperty::OffsetX, .5);
    if (std::abs(score.itemProperty(ItemProperty::OffsetX).number - offset.number - .5) > 1e-6) {
        std::cerr << "Changing the selection offset failed\n";
        return false;
    }
    score.undoRedo(true);
    score.clearSelection();
    if (!score.transposeScore({ .interval = 4 }) || score.noteEvents().front().pitch != notes.front().pitch + 2) {
        std::cerr << "Transposing by a major second failed\n";
        return false;
    }
    score.undoRedo(true);
    if (score.noteEvents().front().pitch != notes.front().pitch) {
        return false;
    }
    const auto select = [&](size_t index) { return score.selectTimelineRange({ index, 0 }, { index, 0 }); };
    for (const auto& [index, command] : { std::pair{ 0, LayoutCommand::LineBreak }, std::pair{ 4, LayoutCommand::PageBreak },
                                         std::pair{ 8, LayoutCommand::SectionBreak }, std::pair{ 2, LayoutCommand::HorizontalFrame },
                                         std::pair{ 5, LayoutCommand::VerticalFrame }, std::pair{ 6, LayoutCommand::TextFrame },
                                         std::pair{ 10, LayoutCommand::FretFrame } }) {
        if (!select(index) || !score.runLayoutCommand(command)) {
            std::cerr << "A layout break or frame did not apply, command " << static_cast<int>(command) << '\n';
            return false;
        }
    }
    auto bytes = score.saveScore();
    io::Buffer buffer(&bytes);
    MscReader::Params params;
    params.device = &buffer;
    MscReader reader(params);
    const auto xml = reader.open() ? reader.readScoreFile() : ByteArray();
    constexpr std::string_view layoutElements[] { "<LayoutBreak", "<HBox", "<VBox", "<TBox", "<FBox" };
    if (xml.empty() || !std::all_of(std::begin(layoutElements), std::end(layoutElements), [&](std::string_view tag) {
        return std::string_view(xml.constChar(), xml.size()).find(tag) != std::string_view::npos;
    })) {
        std::cerr << "Breaks or frames were missing from the saved score\n";
        return false;
    }
    score.clearSelection();
    if (!score.setMeasuresPerSystem(4)) {
        return false;
    }
    auto locked = score.saveScore();
    io::Buffer lockBuffer(&locked);
    params.device = &lockBuffer;
    MscReader lockReader(params);
    const auto lockXml = lockReader.open() ? lockReader.readScoreFile() : ByteArray();
    if (lockXml.empty() || std::string_view(lockXml.constChar(), lockXml.size()).find("<systemLock>") == std::string_view::npos
        || !imported.openScore("layout.mscz", locked) || imported.noteEvents().size() != notes.size()
        || imported.pageSettings().firstPage != page.firstPage) {
        std::cerr << "System locks or layout were lost after saving\n";
        return false;
    }
    std::cout << "Verified page format, styles, score layout, staff and measure properties, element offsets and transposition\n";
    return true;
}

static bool testMeasureAndStaffProperties()
{
    using namespace android;
    using namespace mu::engraving;
    const auto select = [](ScoreSession& score, size_t index = 0) {
        return score.selectTimelineRange({ index, 0 }, { index, 0 });
    };

    ScoreSession piano;
    if (!piano.newScore(ScoreTemplate::Piano) || !piano.createParts() || !select(piano, 1) || !piano.measureSettings()) {
        return false;
    }
    const auto original = *piano.measureSettings();
    if (original.staves.size() != 2 || !original.hasPrevious || !original.hasNext) {
        return false;
    }
    auto pickup = original;
    pickup.actualNumerator = 3;
    pickup.actualDenominator = 8;
    pickup.numberOffset = 2;
    pickup.staves[0].stemless = true;
    pickup.staves[0].hideWhenEmpty = SettingOverride::Off;
    pickup.staves[1].visible = false;
    auto invalid = pickup;
    invalid.actualDenominator = 6;
    if (piano.applyMeasureSettings(invalid)) {
        return false;
    }
    invalid = pickup;
    invalid.staves[0].visible = false;
    if (piano.applyMeasureSettings(invalid) || !piano.applyMeasureSettings(pickup) || !select(piano, 1)) {
        std::cerr << "Measure duration or staff flags failed validation or apply\n";
        return false;
    }
    const auto edited = *piano.measureSettings();
    const auto next = piano.selectAdjacentMeasure(edited.startTick, 1);
    const auto back = next ? piano.selectAdjacentMeasure(next->startTick, -1) : std::nullopt;
    if (edited.actualNumerator != 3 || edited.actualDenominator != 8 || edited.nominalNumerator != original.nominalNumerator
        || edited.nominalDenominator != original.nominalDenominator || edited.numberOffset != 2 || edited.staves != pickup.staves
        || !next || next->actualDenominator != original.actualDenominator || back != edited) {
        std::cerr << "Actual duration, nominal meter, numbering, staves or measure navigation failed\n";
        return false;
    }
    piano.undoRedo(true);
    if (!select(piano, 1) || piano.measureSettings() != original) {
        std::cerr << "Measure duration and staff flags did not undo together\n";
        return false;
    }
    piano.undoRedo(false);
    if (!piano.switchPart(0) || !select(piano) || !piano.measureSettings()) {
        std::cerr << "Could not navigate to the physical measure in the linked part\n";
        return false;
    }
    const auto linkedMeasure = piano.selectAdjacentMeasure(piano.measureSettings()->startTick, 1);
    if (!linkedMeasure || linkedMeasure->actualDenominator != 8 || !piano.switchPart(std::nullopt)) {
        std::cerr << "Actual duration did not reach the linked part\n";
        if (linkedMeasure) {
            std::cerr << "Linked measure " << linkedMeasure->number << ": "
                      << linkedMeasure->actualNumerator << '/' << linkedMeasure->actualDenominator << '\n';
        }
        return false;
    }
    ScoreSession reopened;
    if (!reopened.openScore("measure.mscz", piano.saveScore()) || !select(reopened, 1) || reopened.measureSettings() != edited) {
        std::cerr << "Measure properties did not round-trip in MSCZ\n";
        return false;
    }

    ScoreSession staffScore;
    if (!staffScore.newScore(ScoreTemplate::TrebleClef) || !select(staffScore) || !staffScore.staffSettings()) {
        return false;
    }
    const auto baseStaff = *staffScore.staffSettings();
    auto staff = baseStaff;
    staff.typeName = u"Контрольный стан";
    staff.lineColor = u"#356A89";
    staff.showClef = false;
    staff.showTime = false;
    staff.showLedgerLines = false;
    staff.stemless = true;
    staff.cutaway = true;
    staff.hideInitialBarline = true;
    staff.mergeRests = SettingOverride::On;
    staff.noteHeadScheme = static_cast<int>(NoteHeadScheme::HEAD_PITCHNAME);
    if (!staffScore.applyStaffSettings(staff) || staffScore.staffSettings() != staff) {
        std::cerr << "Staff type and notation options failed to apply\n";
        return false;
    }
    auto local = *staffScore.measureSettings();
    local.staves[0].stemless = true;
    if (!staffScore.applyMeasureSettings(local)) {
        return false;
    }
    staffScore.undoRedo(true);
    if (!select(staffScore) || staffScore.measureSettings()->staves[0].stemless || !staffScore.measureSettings()->staves[0].visible) {
        std::cerr << "Undo confused inherited staff appearance with local measure flags\n";
        return false;
    }
    staffScore.undoRedo(true);
    if (!select(staffScore) || staffScore.staffSettings() != baseStaff) {
        return false;
    }
    staffScore.undoRedo(false);
    if (!reopened.openScore("staff.mscz", staffScore.saveScore()) || !select(reopened) || reopened.staffSettings() != staff) {
        std::cerr << "Staff style or display flags did not round-trip in MSCZ\n";
        return false;
    }
    const auto reset = reopened.staffResetPreset();
    const auto standard = reopened.staffSettings(reset);
    if (!reset || !standard || standard->cutaway != staff.cutaway || standard->mergeRests != staff.mergeRests
        || standard->lineColor == staff.lineColor || !reopened.applyStaffSettings(*standard, reset)
        || reopened.staffSettings() != standard) {
        std::cerr << "Resetting the staff preset changed staff-level settings or failed to restore appearance\n";
        return false;
    }
    reopened.undoRedo(true);
    if (!select(reopened) || reopened.staffSettings() != staff) {
        return false;
    }

    const ByteArray tabScore(R"xml(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="4.60">
  <Score>
    <Part>
      <Staff><StaffType group="tablature"><name>tab6StrSimple</name><lines>6</lines><stemless>1</stemless></StaffType></Staff>
      <trackName>Classical Guitar</trackName>
      <Instrument id="classical-guitar">
        <trackName>Classical Guitar</trackName>
        <StringData><frets>19</frets><string>40</string><string>45</string><string>50</string><string>55</string><string>59</string><string>64</string></StringData>
        <Channel><program value="24"/></Channel>
      </Instrument>
    </Part>
    <Staff id="1"><Measure><voice><Rest><durationType>measure</durationType><duration>4/4</duration></Rest></voice></Measure></Staff>
  </Score>
</museScore>)xml");
    ScoreSession guitar;
    if (!guitar.openScore("tab.mscx", tabScore) || !select(guitar) || !guitar.staffSettings() || !guitar.staffSettings()->tablature) {
        std::cerr << "Could not open the tablature settings fixture\n";
        return false;
    }
    const auto originalTab = *guitar.staffSettings()->tablature;
    auto tabStaff = *guitar.staffSettings();
    auto& tab = *tabStaff.tablature;
    tab.noteValues = TabNoteValues::Symbols;
    tab.repeatSymbols = static_cast<int>(TablatureSymbolRepeat::MEASURE);
    tab.useNumbers = false;
    tab.onLines = false;
    tab.upsideDown = true;
    tab.showRests = true;
    tab.showFingerings = true;
    tab.fretTextStyle = false;
    const auto fretFonts = tablatureFontNames(false);
    const auto durationFonts = tablatureFontNames(true);
    if (fretFonts.size() < 2 || durationFonts.size() < 2) {
        return false;
    }
    tab.fretPreset = 1;
    tab.fretFontSize = 12.;
    tab.fretOffset = .5;
    tab.durationFont = durationFonts[1];
    tab.durationFontSize = 17.;
    tab.durationOffset = -.25;
    if (!guitar.applyStaffSettings(tabStaff) || guitar.staffSettings()->tablature != tab
        || !reopened.openScore("tab-edited.mscz", guitar.saveScore()) || !select(reopened)
        || reopened.staffSettings()->tablature != tab) {
        std::cerr << "Tablature notation or fonts failed to apply or survive MSCZ\n";
        return false;
    }
    guitar.undoRedo(true);
    if (!select(guitar) || guitar.staffSettings()->tablature != originalTab) {
        return false;
    }
    const int picked = static_cast<int>(StaffTypes::TAB_6FULL);
    const int mismatched = static_cast<int>(StaffTypes::TAB_4COMMON);
    const auto presets = guitar.staffPresetOptions();
    const auto full = guitar.staffSettings(picked);
    if (!full || guitar.staffSettings(mismatched) || guitar.applyStaffSettings(*full, mismatched)
        || std::none_of(presets.begin(), presets.end(), [picked](const auto& option) { return option.first == picked; })
        || !guitar.applyStaffSettings(*full, picked) || guitar.staffSettings()->tablature != full->tablature
        || !reopened.openScore("tab-preset.mscz", guitar.saveScore()) || !select(reopened)
        || reopened.staffResetPreset() != picked || reopened.staffSettings()->tablature != full->tablature) {
        std::cerr << "Compatible tablature preset selection failed or was lost in MSCZ\n";
        return false;
    }
    std::cout << "Verified measure duration, numbering, local staff flags, linked parts, staff presets and tablature fonts\n";
    return true;
}

static ByteArray syntheticGuitarFixture()
{
    // Synthetic guitar score; the curve editor must draw and edit real native points.
    const ByteArray guitarFixture(R"xml(<?xml version="1.0" encoding="UTF-8"?>
<museScore version="4.60"><Score><Part>
<Staff><StaffType group="tablature"><name>tab6StrSimple</name><lines>6</lines><stemless>1</stemless></StaffType></Staff>
<trackName>Guitar</trackName><Instrument id="classical-guitar"><trackName>Guitar</trackName>
<StringData><frets>19</frets><string>40</string><string>45</string><string>50</string><string>55</string><string>59</string><string>64</string></StringData><Channel><program value="24"/></Channel>
</Instrument></Part><Staff id="1"><Measure><voice>
<FretDiagram><string no="0"><dot>3</dot></string><string no="1"><dot>2</dot></string></FretDiagram>
<TremoloBar><point time="0" pitch="0" vibrato="0"/><point time="30" pitch="-100" vibrato="0"/><point time="60" pitch="0" vibrato="0"/></TremoloBar>
<Chord><durationType>quarter</durationType><Note><pitch>64</pitch><tpc>18</tpc><fret>0</fret><string>0</string></Note></Chord>
<Rest><durationType>half</durationType><dots>1</dots></Rest>
</voice></Measure></Staff></Score></museScore>)xml");
    return guitarFixture;
}

static bool testTouchTabFret()
{
    using namespace android;
    using namespace mu::engraving;
    const auto guitarFixture=syntheticGuitarFixture();
    // A touch chooses the entire fret, unlike typing desktop digits.
    // Verify exact replacement, alternate strings, invalid fret and undo.
    ScoreSession tabEntry;
    if (!tabEntry.openScore("guitar-entry.mscx", guitarFixture)
        || !tabEntry.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0)
        || !tabEntry.tabInput() || tabEntry.tabInput()->strings != 6
        || tabEntry.tabInput()->maxFret != 19 || tabEntry.enterTabFret(20)
        || !tabEntry.enterTabFret(12) || tabEntry.tabInput()->currentFret != 12
        || !tabEntry.enterTabFret(3) || tabEntry.tabInput()->currentFret != 3) {
        std::cerr << "Exact touch fret entry failed\n"; return false;
    }
    auto* firstChord = toChord(tabEntry.inputState()->cr());
    if (!firstChord || firstChord->notes().size() != 1 || firstChord->notes().front()->pitch() != 67) {
        std::cerr << "Existing TAB note did not change to expected E-string fret 3\n"; return false;
    }
    tabEntry.moveTabString(1);
    if (!tabEntry.tabInput() || tabEntry.tabInput()->string != 1 || !tabEntry.enterTabFret(2)) {
        std::cerr << "Second string fret entry failed\n"; return false;
    }
    firstChord = toChord(tabEntry.inputState()->cr());
    if (firstChord->notes().size() != 2
        || std::none_of(firstChord->notes().begin(), firstChord->notes().end(), [](const auto* n) {
            return n->string() == 1 && n->fret() == 2 && n->pitch() == 61;
        })) {
        std::cerr << "TAB chord did not preserve explicit string and pitch\n"; return false;
    }
    tabEntry.undoRedo(true);
    if (tabEntry.noteEvents().empty()) {
        std::cerr << "TAB undo lost score playback notes\n"; return false;
    }
    tabEntry.undoRedo(false);
    ScoreSession tabRoundTrip;
    if (!tabRoundTrip.openScore("guitar-entry.mscz", tabEntry.saveScore())
        || !tabRoundTrip.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0)
        || !tabRoundTrip.tabInput() || toChord(tabRoundTrip.inputState()->cr())->notes().size() != 2) {
        std::cerr << "TAB chord did not survive MSCZ round-trip\n"; return false;
    }
    const auto* oldPosition = tabRoundTrip.inputState()->segment();
    tabRoundTrip.advanceTabInput();
    if (tabRoundTrip.inputState()->segment() == oldPosition) {
        std::cerr << "TAB touch cursor did not advance\n"; return false;
    }
    tabRoundTrip.endNoteInput();
    if (tabRoundTrip.tabInput()) return false;
    std::cout << "Verified touch TAB exact fret, string chord, undo/redo, save and advance\n";
    return true;
}

static bool testSpecializedInspector()
{
    using namespace android;
    using namespace mu::engraving;
    using Field = ItemProperty;
    const ByteArray fixture(R"xml(<?xml version="1.0"?>
<score-partwise version="4.0">
<work><work-title>UI regression fixture</work-title></work>
<part-list><score-part id="P1"><part-name>Test</part-name></score-part></part-list>
<part id="P1">
<measure number="1"><attributes><divisions>4</divisions><key><fifths>0</fifths></key><time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes>
<note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>quarter</type><notations><articulations><staccato/></articulations></notations></note>
<note><pitch><step>D</step><octave>4</octave></pitch><duration>4</duration><type>quarter</type><notations><ornaments><trill-mark/></ornaments></notations></note>
<note><pitch><step>E</step><octave>4</octave></pitch><duration>4</duration><type>quarter</type></note>
<note><pitch><step>F</step><octave>4</octave></pitch><duration>4</duration><type>quarter</type></note>
</measure>
<measure number="2"><note><rest measure="yes"/><duration>16</duration></note><barline location="right"><bar-style>light-heavy</bar-style></barline></measure>
</part>
</score-partwise>
)xml");
    ScoreSession score;
    if (!score.openSharedScore(fixture) || !score.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0)) return false;
    auto* cr = score.inputState()->cr();
    auto* core = cr ? cr->score() : nullptr;
    score.endNoteInput();
    if (!core) return false;
    auto select = [&](auto predicate) -> EngravingItem* {
        for (auto* page : core->pages()) {
            for (auto* item : page->elements()) {
                if (predicate(item)) {
                    core->select(item);
                    return item;
                }
            }
        }
        return nullptr;
    };
    auto equal = [&](Field field, double n) {
        const auto v = score.itemProperty(field);
        return v.supported && !v.mixed && std::abs(v.number - n) < 1e-6;
    };
    auto click = [&](InspectorPanel& inspector, Action action, const String& title) {
        auto provider = std::make_shared<draw::BufferedPaintProvider>();
        draw::Painter painter(provider, "Specialized inspector");
        std::vector<EditorButton> buttons;
        double scroll = 0.;
        inspector.paint(painter, buttons, RectF(0., 0., 300., 3000.), scroll, score);
        painter.endDraw();
        for (auto& button : buttons) {
            if (button.action == action && button.title == title) {
                inspector.activate(action, button.argument, score);
                return true;
            }
        }
        std::cerr << "Missing specialized inspector action " << title.toStdString() << "\n";
        return false;
    };
    auto* articulation = select([](auto* item) { return item->isArticulation() && !item->isOrnament(); });
    InspectorPanel anchor;
    if (!articulation || !click(anchor, Action::InspectorHead, u"Above") || !equal(Field::NativeArticulationAnchor, 0.)
        || articulation->getProperty(Pid::ARTICULATION_ANCHOR).toInt() != 0) return false;
    score.undoRedo(true);
    if (articulation->getProperty(Pid::ARTICULATION_ANCHOR).toInt() == 0) return false;
    auto* ornament = select([](auto* item) { return item->isOrnament(); });
    if (!ornament) return false;
    const auto initial = ornament->getProperty(Pid::INTERVAL_ABOVE);
    score.changeItemProperty(Field::NativeOrnamentAboveStep, 0., int(IntervalStep::THIRD));
    score.changeItemProperty(Field::NativeOrnamentAboveType, 0., int(IntervalType::MINOR));
    if (ornament->getProperty(Pid::INTERVAL_ABOVE).value<OrnamentInterval>() != OrnamentInterval(IntervalStep::THIRD, IntervalType::MINOR)) return false;
    score.undoRedo(true);
    score.undoRedo(true);
    if (ornament->getProperty(Pid::INTERVAL_ABOVE) != initial) return false;
    auto* meter = select([](auto* item) { return item->isTimeSig(); });
    if (!meter) return false;
    const auto before = meter->getProperty(Pid::SCALE).value<ScaleF>();
    if (!score.changeItemPropertyText(Field::NativeTimeScaleX, u"1.5") || !equal(Field::NativeTimeScaleX, 1.5)
        || meter->getProperty(Pid::SCALE).value<ScaleF>().height() != before.height()) return false;
    score.undoRedo(true);
    if (meter->getProperty(Pid::SCALE).value<ScaleF>() != before) return false;
    auto* barline = select([](auto* item) { return item->isBarLine() && !item->generated(); });
    InspectorPanel bar;
    if (!barline || !score.changeItemPropertyText(Field::BarlineFrom, u"2")
        || !click(bar, Action::InspectorMore, u"Show more")
        || !click(bar, Action::InspectorBarlineDefaults, u"Set as staff default")) return false;
    if (barline->staff()->getProperty(Pid::STAFF_BARLINE_SPAN_FROM).toInt() != 2) return false;
    score.undoRedo(true);
    if (barline->staff()->getProperty(Pid::STAFF_BARLINE_SPAN_FROM).toInt() == 2) return false;
    // Undo may replace generated barline geometry or change the inspector
    // selection context. Select the same explicit end barline again and expand.
    barline = select([](auto* item) { return item->isBarLine() && !item->generated(); });
    InspectorPanel presetPanel;
    if (!barline || !click(presetPanel, Action::InspectorMore, u"Show more")) return false;
    const auto priorFrom = score.itemProperty(Field::BarlineFrom).number;
    if (!click(presetPanel, Action::InspectorBarlinePreset, u"Tick 1")
        || !equal(Field::BarlineFrom, -1.) || !equal(Field::BarlineTo, -7.)) {
        std::cerr << "Barline span preset did not apply the original endpoints\n"; return false;
    }
    score.undoRedo(true);
    barline = select([](auto* item) { return item->isBarLine() && !item->generated(); });
    if (!barline || !equal(Field::BarlineFrom, priorFrom)) return false;

    // Actual sixteenth-note beam allows feathering, unlike an eighth-note beam.
    const ByteArray beamFixture(R"xml(<?xml version="1.0"?>
<score-partwise version="4.0"><part-list><score-part id="P1"><part-name>Test</part-name></score-part></part-list>
<part id="P1"><measure number="1"><attributes><divisions>4</divisions><time><beats>1</beats><beat-type>4</beat-type></time></attributes>
<note><pitch><step>C</step><octave>4</octave></pitch><duration>1</duration><type>16th</type><beam number="1">begin</beam><beam number="2">begin</beam></note>
<note><pitch><step>D</step><octave>4</octave></pitch><duration>1</duration><type>16th</type><beam number="1">continue</beam><beam number="2">continue</beam></note>
<note><pitch><step>C</step><octave>4</octave></pitch><duration>1</duration><type>16th</type><beam number="1">continue</beam><beam number="2">continue</beam></note>
<note><pitch><step>D</step><octave>4</octave></pitch><duration>1</duration><type>16th</type><beam number="1">end</beam><beam number="2">end</beam></note></measure></part></score-partwise>)xml");
    if (!score.openSharedScore(beamFixture) || !score.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0)) return false;
    score.endNoteInput();
    if (!score.canFeatherBeam() || !score.setBeamFeathering(2)
        || !equal(Field::BeamGrowLeft, 0.) || !equal(Field::BeamGrowRight, 1.)) return false;
    score.undoRedo(true);
    if (!equal(Field::BeamGrowLeft, 1.) || !equal(Field::BeamGrowRight, 1.)) return false;
    const auto guitarFixture=syntheticGuitarFixture();
    if (!testTouchTabFret()) return false;
    if (!score.openScore("synthetic-guitar.mscx", guitarFixture) || !score.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0)) {
        std::cerr << "Cannot open synthetic guitar test score\n"; return false;
    }
    cr = score.inputState()->cr();
    core = cr ? cr->score() : nullptr;
    score.endNoteInput();
    if (!core || !select([](auto* item) { return item->isTremoloBar(); })) {
        std::cerr << "No synthetic tremolo bar\n"; return false;
    }
    const auto curve = score.inspectorTremoloPoints();
    if (!curve || curve->size() != 3) { std::cerr << "Synthetic tremolo curve: expected 3 points, got " << (curve ? int(curve->size()) : -1) << "\n"; return false; }
    InspectorPanel curvePanel;
    auto provider = std::make_shared<draw::BufferedPaintProvider>();
    draw::Painter painter(provider, "Tremolo curve grid");
    std::vector<EditorButton> buttons;
    double scroll = 0.;
    curvePanel.paint(painter, buttons, RectF(0.,0.,300.,3000.), scroll, score);
    painter.endDraw();
    const int pointArg = 3 * 33 + 8;
    const auto hit = std::find_if(buttons.begin(), buttons.end(), [pointArg](const auto& b) {
        return b.action == Action::InspectorTremoloPoint && b.argument == pointArg;
    });
    if (hit == buttons.end()) { std::cerr << "Tremolo curve grid has no clickable point cell\n"; return false; }
    curvePanel.activate(hit->action, hit->argument, score);
    const auto edited = score.inspectorTremoloPoints();
    if (!edited || edited->size() != 4 || std::find(edited->begin(), edited->end(), std::pair<int,int>{15,100}) == edited->end()) {
        std::cerr << "Tremolo point edit did not insert time=15 pitch=100\n";
        if (edited) for (auto [time,pitch] : *edited) std::cerr << time << ':' << pitch << ' ';
        std::cerr << '\n'; return false;
    }
    score.undoRedo(true);
    // Engraving undo restores the score state, but selection of this non-note
    // element may be cleared. Reselect the native element before reading it.
    auto* restoredTremolo = select([](auto* item) { return item->isTremoloBar(); });
    if (!restoredTremolo || score.inspectorTremoloPoints() != curve) {
        std::cerr << "Tremolo curve undo mismatch after reselecting the native item\n"; return false;
    }

    auto* fret = select([](auto* item) { return item->isFretDiagram(); });
    if (!fret) { std::cerr << "No synthetic fret diagram\n"; return false; }
    score.changeItemProperty(Field::FretShowFingerings, 0., 1);
    const auto fingers = score.inspectorFingerings();
    if (fingers.size() != 6) { std::cerr << "Expected 6 fret fingers, got " << fingers.size() << "\n"; return false; }
    if (!score.editInspectorFingering(2, 3) || score.inspectorFingerings()[2] != 3
        || fret->getProperty(Pid::FRET_FINGERING).value<std::vector<int>>()[2] != 3) {
        std::cerr << "Fret per-string input failed to apply to engine\n"; return false;
    }
    score.undoRedo(true);
    fret = select([](auto* item) { return item->isFretDiagram(); });
    if (!fret || score.inspectorFingerings() != fingers
        || fret->getProperty(Pid::FRET_FINGERING).value<std::vector<int>>() != fingers) {
        std::cerr << "Fret per-string undo mismatch after reselecting the native item\n"; return false;
    }
    std::cout << "Verified specialized articulation, ornament, barline, time signature, tremolo and fret controls\n";
    return true;
}

static bool testElementInspector()
{
    using namespace android;
    using namespace mu::engraving;
    const ByteArray fixture(R"xml(<?xml version="1.0" encoding="UTF-8"?>
<score-partwise version="4.0">
  <part-list><score-part id="P1"><part-name>Flute</part-name></score-part></part-list>
  <part id="P1">
    <measure number="1">
      <attributes><divisions>6</divisions><time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes>
      <direction><direction-type><metronome><beat-unit>quarter</beat-unit><per-minute>120</per-minute></metronome></direction-type><sound tempo="120"/></direction>
      <direction placement="below"><direction-type><dynamics><mp/></dynamics></direction-type></direction>
      <note><pitch><step>F</step><alter>1</alter><octave>4</octave></pitch><duration>2</duration><type>eighth</type><accidental>sharp</accidental>
        <time-modification><actual-notes>3</actual-notes><normal-notes>2</normal-notes></time-modification><notations><tuplet type="start" number="1" bracket="yes"/></notations>
      </note>
      <note><pitch><step>G</step><octave>4</octave></pitch><duration>2</duration><type>eighth</type>
        <time-modification><actual-notes>3</actual-notes><normal-notes>2</normal-notes></time-modification>
      </note>
      <note><pitch><step>A</step><octave>4</octave></pitch><duration>2</duration><type>eighth</type>
        <time-modification><actual-notes>3</actual-notes><normal-notes>2</normal-notes></time-modification><notations><tuplet type="stop" number="1"/></notations>
      </note>
      <note><pitch><step>C</step><octave>5</octave></pitch><duration>18</duration><type>half</type><dot/><notations><fermata type="upright"/></notations></note>
    </measure>
  </part>
</score-partwise>)xml");
    ScoreSession score;
    const auto selectFirstNote = [](ScoreSession& session) -> Chord* {
        if (!session.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0)) {
            return nullptr;
        }
        auto* item = session.inputState()->cr();
        session.endNoteInput();
        return item && item->isChord() ? toChord(item) : nullptr;
    };
    if (!score.openSharedScore(fixture)) {
        return false;
    }
    auto* chord = selectFirstNote(score);
    if (!chord || !chord->tuplet() || !chord->upNote()->accidental()) {
        std::cerr << "Inspector test could not select a note with an accidental in a triplet\n";
        return false;
    }
    const auto selected = [&](ItemProperty field) { return score.itemProperty(field); };
    const auto equal = [](ScoreSession& session, ItemProperty field, double value) {
        const auto actual = session.itemProperty(field);
        return actual.supported && !actual.mixed && std::abs(actual.number - value) < 1e-6;
    };
    InspectorPanel inspector;
    double scroll = 0.;
    auto render = [&](double height, double width = 240.) {
        auto provider = std::make_shared<draw::BufferedPaintProvider>();
        draw::Painter painter(provider, "Android Properties panel");
        std::vector<EditorButton> buttons;
        inspector.paint(painter, buttons, RectF(15., 32., width, height), scroll, score);
        painter.endDraw();
        return buttons;
    };
    auto click = [&](Action action, const String& title) {
        const auto buttons = render(2000.);
        for (const auto& button : buttons) {
            if (button.action == action && button.title == title) {
                inspector.activate(button.action, button.argument, score);
                return true;
            }
        }
        return false;
    };
    const auto resetArrow = [&](ItemProperty field, bool activate = false) {
        const auto buttons = render(2000.);
        for (const auto& button : buttons) {
            if (button.action == Action::InspectorReset && button.argument == int(field)) {
                if (activate) inspector.activate(button.action, button.argument, score);
                return true;
            }
        }
        return false;
    };
    // Check the actual score objects and page drawing, not just the inspector's Boolean.
    const auto drawnPaths = [](ScoreSession& session, bool printing) {
        size_t count = 0;
        auto provider = std::make_shared<draw::BufferedPaintProvider>();
        draw::Painter painter(provider, "Notehead parentheses");
        if (printing) session.paintPrintedPage(painter, 0);
        else session.paintPage(painter, 0, RectF(PointF(), session.pageSize(0)));
        painter.endDraw();
        const auto data = provider->drawData();
        if (!data) return count;
        const auto visit = [&](auto&& self, const draw::DrawData::Item& item) -> void {
            for (const auto& part : item.datas) count += part.paths.size();
            for (const auto& child : item.chilren) self(self, child);
        };
        visit(visit, data->item);
        return count;
    };
    const auto parenthesesPresent = [](Note* note) {
        const auto* group = note->parenthesisInfo();
        return group && group->leftParen() && group->rightParen()
               && group->leftParen()->pageBoundingRect().isValid()
               && group->rightParen()->pageBoundingRect().isValid();
    };
    const size_t normalPaths = drawnPaths(score, false);
    const size_t normalPrintPaths = drawnPaths(score, true);
    auto* note = chord->upNote();
    if (!click(Action::InspectorParentheses, u"Notehead with parentheses")
        || !equal(score, ItemProperty::NoteParentheses, 1.)
        || !parenthesesPresent(note)
        || drawnPaths(score, false) != normalPaths + 2
        || drawnPaths(score, true) != normalPrintPaths + 2) {
        std::cerr << "Notehead parentheses must create and draw two engraving objects\n";
        return false;
    }
    const auto archiveWithParentheses = score.saveScore();
    ScoreSession parenthesesReopened;
    if (!parenthesesReopened.openScore("parenthesized.mscz", archiveWithParentheses)) return false;
    const auto* reopenedChord = selectFirstNote(parenthesesReopened);
    if (!reopenedChord || !parenthesesPresent(reopenedChord->upNote())
        || !equal(parenthesesReopened, ItemProperty::NoteParentheses, 1.)) {
        std::cerr << "Notehead parentheses did not survive MSCZ save/reopen\n";
        return false;
    }
    if (!click(Action::InspectorParentheses, u"Normal notehead")
        || !equal(score, ItemProperty::NoteParentheses, 0.) || note->parenthesisInfo()
        || drawnPaths(score, false) != normalPaths) return false;
    score.undoRedo(true);
    if (!parenthesesPresent(note)) return false;
    score.undoRedo(false);
    if (note->parenthesisInfo()) return false;
    score.undoRedo(true);
    score.undoRedo(true);
    if (note->parenthesisInfo()) return false;
    if (resetArrow(ItemProperty::NoteParentheses)
        || !click(Action::InspectorParentheses, u"Notehead with parentheses")
        || !resetArrow(ItemProperty::NoteParentheses, true)) return false;
    if (note->parenthesisInfo() || !equal(score, ItemProperty::NoteParentheses, 0.)
        || resetArrow(ItemProperty::NoteParentheses)) return false;
    score.undoRedo(true);
    if (!parenthesesPresent(note) || !resetArrow(ItemProperty::NoteParentheses)) return false;
    score.undoRedo(true);
    if (note->parenthesisInfo()) return false;
    // A range containing several notes is handled by the same desktop command.
    if (!score.selectTimelineRange({ 0, 0 }, { 0, 0 })) return false;
    score.changeItemProperty(ItemProperty::NoteParentheses, 0., 1);
    auto selectedNotes = note->score()->selection().uniqueNotes(muse::nidx, false);
    if (selectedNotes.size() < 2
        || !std::all_of(selectedNotes.begin(), selectedNotes.end(), parenthesesPresent)) return false;
    score.changeItemProperty(ItemProperty::NoteParentheses, 0., 0);
    if (std::any_of(selectedNotes.begin(), selectedNotes.end(), [](Note* n) { return n->parenthesisInfo(); })) return false;
    score.undoRedo(true);
    if (!std::all_of(selectedNotes.begin(), selectedNotes.end(), parenthesesPresent)) return false;
    score.undoRedo(true);
    chord = selectFirstNote(score);
    if (!chord || chord->upNote()->parenthesisInfo()) return false;
    std::cout << "Verified notehead parentheses buttons, visible and printed curves, reset, range, undo/redo, MSCZ round-trip\n";
    const auto isHead = [](const EditorButton& button) {
        return button.action == Action::InspectorHead && button.argument / 100 == int(ItemProperty::NoteHead);
    };
    for (double width : { 202., 240., 300. }) {
        auto controls = render(2000., width);
        auto firstHead = std::find_if(controls.begin(), controls.end(), isHead);
        if (firstHead == controls.end()) return false;
        inspector.scrollHeadGrid(firstHead->bounds.center(), -10000.);
        std::unordered_set<int> seen;
        do {
            controls = render(2000., width);
            for (const auto& button : controls) {
                if (!isHead(button) || !seen.insert(button.argument).second) continue;
                const auto previous = selected(ItemProperty::NoteHead).number;
                inspector.activate(button.action, button.argument, score);
                if (!equal(score, ItemProperty::NoteHead, button.argument % 100)) {
                    std::cerr << "Notehead control did not apply " << button.argument % 100 << '\n';
                    return false;
                }
                if (previous != button.argument % 100) score.undoRedo(true);
            }
            firstHead = std::find_if(controls.begin(), controls.end(), isHead);
        } while (firstHead != controls.end() && inspector.scrollHeadGrid(firstHead->bounds.center(), 80.));
        if (seen.size() != 26) {
            std::cerr << "Missing notehead buttons in scrolling grid: " << seen.size() << '\n';
            return false;
        }
    }
    if (!click(Action::InspectorMore, u"Show more")) return false;
    if (!click(Action::InspectorMore, u"Show less")) return false;
    // Regression: in a short panel the nested appearance form completely
    // covers the inspector. Its Back control must not scroll out of sight,
    // and returning must preserve the main inspector's scroll and selection.
    {
        constexpr double dockHeight = 140., dockWidth = 240.;
        scroll = 40.;
        auto controls = render(dockHeight, dockWidth);
        const auto findPopup = [](const auto& buttons, const String& title) {
            return std::find_if(buttons.begin(), buttons.end(), [&](const EditorButton& b) {
                return b.action == Action::InspectorPopup && b.title == title;
            });
        };
        for (int attempt = 0; attempt < 20 && findPopup(controls, u"Appearance") == controls.end(); ++attempt) {
            scroll += 40.;
            controls = render(dockHeight, dockWidth);
        }
        const auto open = findPopup(controls, u"Appearance");
        if (open == controls.end() || scroll <= 0.) return false;
        const double previousScroll = scroll;
        const auto originalColor = selected(ItemProperty::Color);
        inspector.activate(open->action, open->argument, score);
        controls = render(dockHeight, dockWidth);
        const auto initialBack = findPopup(controls, u"Back");
        if (initialBack == controls.end() || initialBack->bounds.height() < 30.) return false;
        const auto backBounds = initialBack->bounds;
        scroll += 10000.;
        controls = render(dockHeight, dockWidth);
        const auto scrolledBack = findPopup(controls, u"Back");
        if (scrolledBack == controls.end() || scrolledBack->bounds != backBounds || scroll != previousScroll) return false;
        for (const auto& button : controls) {
            if (button.action != Action::InspectorPopup && button.action != Action::BlockInput
                && button.bounds.intersected(backBounds).isValid()) return false;
        }
        inspector.activate(scrolledBack->action, scrolledBack->argument, score);
        controls = render(dockHeight, dockWidth);
        if (scroll != previousScroll || findPopup(controls, u"Back") != controls.end()
            || !equal(score, ItemProperty::Color, originalColor.number)) return false;
        scroll = 0.;
        render(2000.);
        std::cout << "Verified fixed inspector Back control, popup scroll, parent scroll and selection\n";
    }
    if (!click(Action::InspectorPopup, u"Appearance") || !click(Action::InspectorColor, selected(ItemProperty::Color).text)) {
        std::cerr << "Color popup did not open\n";
        return false;
    }
    inspector.activate(Action::InspectorColor, 0xff0000, score);
    if (!equal(score, ItemProperty::Color, 0xff0000) || !click(Action::InspectorPopup, u"Back")) {
        return false;
    }
    score.undoRedo(true);
    if (!click(Action::InspectorPopup, u"Appearance")) return false;
    const auto measureWidth = selected(ItemProperty::MeasureWidth);
    const auto leading = selected(ItemProperty::LeadingSpace);
    if (!measureWidth.supported || !leading.supported
        || !score.changeItemPropertyText(ItemProperty::MeasureWidth, u"120")
        || !equal(score, ItemProperty::MeasureWidth, 120.)) {
        std::cerr << "Measure width or leading space binding could not be edited\n";
        return false;
    }
    if (!resetArrow(ItemProperty::MeasureWidth, true)
        || !equal(score, ItemProperty::MeasureWidth, 100.)
        || resetArrow(ItemProperty::MeasureWidth)) return false;
    score.undoRedo(true);
    if (!equal(score, ItemProperty::MeasureWidth, 120.) || !resetArrow(ItemProperty::MeasureWidth)) return false;
    score.undoRedo(true);
    if (!equal(score, ItemProperty::MeasureWidth, measureWidth.number)) return false;
    score.changeItemProperty(ItemProperty::LeadingSpace, .25);
    if (!equal(score, ItemProperty::LeadingSpace, leading.number + .25)) return false;
    score.undoRedo(true);
    const auto originalZ = selected(ItemProperty::Z);
    if (originalZ.supported && (!click(Action::InspectorArrange, u"Forwards") || selected(ItemProperty::Z).number <= originalZ.number)) {
        std::cerr << "Arrange forwards did not change order\n";
        return false;
    }
    if (originalZ.supported) score.undoRedo(true);
    const bool gridBefore = score.snapToGrid();
    if (!click(Action::InspectorGridSnap, u"Snap to grid") || score.snapToGrid() == gridBefore
        || !click(Action::InspectorGridSnap, u"Snap to grid") || score.snapToGrid() != gridBefore) return false;
    if (!click(Action::InspectorPopup, u"Back") || !click(Action::InspectorTab, u"Stem")) return false;
    const auto oldFlags = score.layoutStyle()[size_t(StyleField::Studio_useStraightNoteFlags)].number;
    if (!click(Action::InspectorFlagStyle, oldFlags ? u"Traditional" : u"Straight")
        || score.layoutStyle()[size_t(StyleField::Studio_useStraightNoteFlags)].number == oldFlags) {
        std::cerr << "Flag style did not change score style\n";
        return false;
    }
    score.undoRedo(true);
    if (!click(Action::InspectorMore, u"Show more") || !click(Action::InspectorMore, u"Show less")) return false;
    if (!click(Action::InspectorTab, u"Beam")) return false;
    if (selected(ItemProperty::BeamGrowLeft).supported && selected(ItemProperty::BeamGrowRight).supported) {
        // Original inspector does not enable feathering on eighth-note triplets.
        if (score.canFeatherBeam() || click(Action::InspectorFeathering, u"Accelerate")) return false;
    }
    const auto beamLeft = selected(ItemProperty::BeamLeft);
    if (beamLeft.supported) {
        score.changeItemProperty(ItemProperty::BeamLeft, .5);
        if (!equal(score, ItemProperty::BeamLeft, beamLeft.number + .5)) {
            std::cerr << "Cannot set beam endpoint height\n";
            return false;
        }
        score.undoRedo(true);
    }
    const auto originalBeam = selected(ItemProperty::BeamMode);
    if (!originalBeam.supported || !click(Action::InspectorTab, u"Beam")
        || !click(Action::InspectorBeamMode, u"No beam") || !equal(score, ItemProperty::BeamMode, int(BeamMode::NONE))) {
        std::cerr << "Beam tab did not update the selected chord\n";
        return false;
    }
    score.undoRedo(true);
    if (!equal(score, ItemProperty::BeamMode, originalBeam.number)
        || score.changeItemPropertyText(ItemProperty::NoteTuning, u"45c")
        || score.changeItemPropertyText(ItemProperty::NoteTuning, u"201")
        || !score.changeItemPropertyText(ItemProperty::NoteTuning, u"12,5")
        || !equal(score, ItemProperty::NoteTuning, 12.5)) {
        std::cerr << "Inspector undo or numeric input failed\n";
        return false;
    }
    score.undoRedo(true);
    if (!click(Action::InspectorPopup, u"Playback")) {
        std::cerr << "Playback inspector unavailable for a note\n";
        return false;
    }
    const double tuning = selected(ItemProperty::NoteTuning).number;
    inspector.activate(Action::InspectorAdjust, int(ItemProperty::NoteTuning) + 1, score);
    if (!equal(score, ItemProperty::NoteTuning, tuning + 1.)) {
        return false;
    }
    inspector.activate(Action::InspectorReset, int(ItemProperty::NoteTuning), score);
    if (!equal(score, ItemProperty::NoteTuning, tuning)) {
        std::cerr << "Reset did not restore the note tuning\n";
        return false;
    }
    if (!click(Action::InspectorPopup, u"Back")) {
        return false;
    }
    if (!smokeLanguage(InterfaceLanguage::Russian, "en")) return false;
    const auto narrow = render(2000., 202.);
    setInterfaceLanguage(InterfaceLanguage::English, "en");
    if (std::none_of(narrow.begin(), narrow.end(), [](const auto& b) {
        return b.action == Action::InspectorPopup && b.title == u"Воспроизведение" && b.bounds.width() >= 170.;
    })) {
        std::cerr << "The narrow Russian inspector did not reflow\n";
        return false;
    }
    scroll = 10000.;
    const auto scrolled = render(120.);
    if (scroll <= 0. || scrolled.empty() || std::any_of(scrolled.begin(), scrolled.end(), [](const auto& button) {
        return button.bounds.top() < 32. || button.bounds.bottom() > 152.001;
    })) {
        std::cerr << "Inspector hit regions escaped the viewport\n";
        return false;
    }
    score.clearSelection();
    const auto display = render(600.);
    const auto visible = score.showsInvisible();
    const auto formatting = score.showsUnprintable();
    int visibilityActions = 0;
    for (const auto& control : display) {
        if (control.action == Action::ShowInvisible) {
            score.toggleShowInvisible();
            if (score.showsInvisible() == visible) return false;
            score.toggleShowInvisible();
            ++visibilityActions;
        } else if (control.action == Action::ShowUnprintable) {
            score.toggleShowUnprintable();
            if (score.showsUnprintable() == formatting) return false;
            score.toggleShowUnprintable();
            ++visibilityActions;
        } else if (control.action == Action::ShowScoreMarks) {
            const auto mark = static_cast<ScoreDisplayMark>(control.argument);
            const bool initial = score.showsMark(mark);
            score.toggleShowMark(mark);
            if (score.showsMark(mark) == initial) return false;
            score.toggleShowMark(mark);
            ++visibilityActions;
        }
    }
    if (visibilityActions != 6 || !click(Action::InspectorPopup, u"Hide empty staves settings")
        || !click(Action::InspectorPopup, u"Back")) return false;
    if (scroll != 0. || std::none_of(display.begin(), display.end(), [](const auto& b) { return b.action == Action::ShowInvisible; })
        || !selectFirstNote(score)) {
        std::cerr << "Inspector did not switch between score and selection\n";
        return false;
    }
    const auto initialHead = selected(ItemProperty::NoteHead);
    const auto initialWidth = selected(ItemProperty::TupletWidth);
    const auto initialTuning = selected(ItemProperty::NoteTuning);
    score.changeItemProperty(ItemProperty::NoteHead);
    score.changeItemProperty(ItemProperty::TupletWidth, .2);
    score.changeItemProperty(ItemProperty::NoteTuning, 27.);
    score.changeItemProperty(ItemProperty::AccidentalBrackets);
    if (!initialHead.supported || !initialWidth.supported || !initialTuning.supported
        || !equal(score, ItemProperty::NoteHead, initialHead.number + 1.)
        || !equal(score, ItemProperty::TupletWidth, initialWidth.number + .2)
        || !equal(score, ItemProperty::AccidentalBrackets, 1.)
        || !equal(score, ItemProperty::NoteTuning, initialTuning.number + 27.)
        || selected(ItemProperty::FontFamily).supported) {
        std::cerr << "Note, accidental, playback and parent tuplet properties did not apply\n";
        return false;
    }
    const auto tunedPlayback = score.playbackEvents();
    if (std::none_of(tunedPlayback->events.begin(), tunedPlayback->events.end(), [](const PlaybackEvent& event) {
        return event.type == PlaybackEvent::Type::Note && event.dataB > 0 && std::abs(event.tuningCents - 27.f) < 1e-6;
    })) {
        std::cerr << "The edited note tuning was lost in playback\n";
        return false;
    }
    score.clearSelection();
    if (!score.selectTimelineRange({ 0, 0 }, { 0, 0 }) || !selected(ItemProperty::NoteHead).mixed) {
        std::cerr << "The inspector did not report mixed notehead shapes\n";
        return false;
    }
    // This score contains only one measure. Deleting it must remain disabled.
    if (!click(Action::InspectorPopup, u"Insert measures")) {
        std::cerr << "Measure tools unavailable for a range\n";
        return false;
    }
    const auto range = render(2000.);
    if (std::none_of(range.begin(), range.end(), [](const auto& b) {
        return b.action == Action::MeasureEdit && b.argument == int(MeasureEdit::InsertAfter);
    }) || std::any_of(range.begin(), range.end(), [](const auto& b) {
        return b.action == Action::MeasureEdit && b.argument == int(MeasureEdit::Delete);
    })) {
        std::cerr << "Incorrect measure commands for a one-measure score\n";
        return false;
    }
    if (!score.changeItemPropertyText(ItemProperty::NoteTuning, u"-10") || !equal(score, ItemProperty::NoteTuning, -10.)) {
        std::cerr << "Absolute input across mixed notes failed\n";
        return false;
    }
    score.undoRedo(true);
    score.changeItemProperty(ItemProperty::NoteHead);
    if (!equal(score, ItemProperty::NoteHead, initialHead.number)) {
        return false;
    }
    score.undoRedo(true);
    score.clearSelection();
    chord = selectFirstNote(score);
    if (!chord || !equal(score, ItemProperty::NoteHead, initialHead.number + 1.)) {
        return false;
    }
    auto* core = chord->score();
    auto* segment = chord->segment();
    const auto selectAnnotation = [](Score* engraving, Segment* s, auto predicate) {
        const auto& annotations = s->annotations();
        const auto item = std::find_if(annotations.begin(), annotations.end(), predicate);
        if (item == annotations.end()) {
            return false;
        }
        engraving->select(*item, SelectType::SINGLE);
        return true;
    };
    if (!selectAnnotation(core, segment, [](const auto* item) { return item->isDynamic(); })) {
        return false;
    }
    const auto scale = selected(ItemProperty::DynamicSymbolScale);
    score.changeItemProperty(ItemProperty::DynamicSymbolScale, .2);
    if (!scale.supported || !equal(score, ItemProperty::DynamicSymbolScale, scale.number + .2)
        || !selectAnnotation(core, segment, [](const auto* item) { return item->isTempoText(); })) {
        std::cerr << "Unable to edit the selected dynamic or select the tempo marking\n";
        return false;
    }
    if (selected(ItemProperty::WrittenTempo).number != 0.) {
        score.changeItemProperty(ItemProperty::WrittenTempo);
    }
    const auto tempo = selected(ItemProperty::Tempo);
    const auto duration = score.playbackEvents()->durationSeconds;
    score.changeItemProperty(ItemProperty::Tempo, 60.);
    score.changeItemProperty(ItemProperty::FrameType);
    score.changeItemProperty(ItemProperty::TextAlignH);
    const bool edited = score.changeItemPropertyText(ItemProperty::FrameBorder, u"#35718B");
    const auto frame = selected(ItemProperty::FrameType);
    const auto align = selected(ItemProperty::TextAlignH);
    if (!tempo.supported || !equal(score, ItemProperty::Tempo, tempo.number + 60.)
        || !(score.playbackEvents()->durationSeconds < duration)
        || !edited || selected(ItemProperty::FrameBorder).number != 0x35718b
        || score.changeItemPropertyText(ItemProperty::FrameFill, u"bad color")) {
        std::cerr << "Tempo override, text frame, alignment or color validation failed\n";
        return false;
    }
    score.undoRedo(true);
    if (selected(ItemProperty::FrameBorder).number == 0x35718b) {
        return false;
    }
    score.undoRedo(false);

    ScoreSession reopened;
    if (!reopened.openScore("inspector.mscz", score.saveScore())) {
        return false;
    }
    auto* savedChord = selectFirstNote(reopened);
    if (!savedChord || !equal(reopened, ItemProperty::NoteHead, initialHead.number + 1.)
        || !equal(reopened, ItemProperty::NoteTuning, initialTuning.number + 27.)
        || !equal(reopened, ItemProperty::TupletWidth, initialWidth.number + .2)
        || !selectAnnotation(savedChord->score(), savedChord->segment(), [](const auto* item) { return item->isTempoText(); })
        || !equal(reopened, ItemProperty::Tempo, tempo.number + 60.)
        || !equal(reopened, ItemProperty::FrameType, frame.number) || !equal(reopened, ItemProperty::TextAlignH, align.number)
        || !equal(reopened, ItemProperty::FrameBorder, 0x35718b)) {
        std::cerr << "Inspector settings were lost when reopening MSCZ\n";
        return false;
    }
    std::cout << "Verified inspector targets, mixed selection, undo, playback tempo, and MSCZ round-trips\n";
    return true;
}

static bool testDrumsetEditing()
{
    using namespace android;
    using namespace mu::engraving;
    const auto& catalog = instrumentCatalog();
    const auto entry = std::find_if(catalog.begin(), catalog.end(), [](const auto& item) { return item.identifier == "drumset"; });
    if (entry == catalog.end()) {
        return false;
    }
    const size_t index = static_cast<size_t>(entry - catalog.begin());
    ScoreSession score;
    if (!score.newScoreFromInstruments({ &index, 1 }, { .measures = 4 }) || !score.drumset() || !score.createParts()) {
        std::cerr << "Could not open the percussion instrument and its linked part\n";
        return false;
    }
    const auto original = *score.drumset();
    constexpr int snare = 38;
    if (!original.isValid(snare)) {
        return false;
    }
    auto kit = original;
    auto& drum = kit.drum(snare);
    drum.name = u"Малый барабан";
    drum.shortcut = u"J";
    drum.line = 5;
    drum.notehead = NoteHeadGroup::HEAD_DIAMOND;
    drum.stemDirection = DirectionV::DOWN;
    drum.voice = 1;
    const auto startingHead = drumHeadSymbol(drum, NoteHeadType::HEAD_HALF);
    setDrumHeadGroup(drum, NoteHeadGroup::HEAD_CUSTOM);
    if (drumHeadSymbol(drum, NoteHeadType::HEAD_HALF) != startingHead || drumHeadSymbols().size() < 100) {
        std::cerr << "Custom noteheads did not inherit their glyphs or the SMuFL catalog was unavailable\n";
        return false;
    }
    constexpr int accentPitch = 37;
    constexpr int rollPitch = 40;
    constexpr int accentRollPitch = 41;
    const std::array heads { SymId::noteheadDiamondWhole, SymId::noteheadHalf, SymId::noteheadXBlack, SymId::noteheadDoubleWhole };
    drum.noteheads = heads;
    if (!setDrumVariant(drum, std::nullopt, { accentPitch, TremoloType::INVALID_TREMOLO, u"accent" })
        || !setDrumVariant(drum, std::nullopt, { 39, TremoloType::R16, {} })
        || !setDrumVariant(drum, 1, { rollPitch, TremoloType::R16, {} })
        || !setDrumVariant(drum, std::nullopt, { accentRollPitch, TremoloType::R16, u"accent" })
        || setDrumVariant(drum, std::nullopt, { 42, TremoloType::R16, u"accent" })
        || setDrumVariant(drum, std::nullopt, { 128, TremoloType::R32, {} })) {
        std::cerr << "Variant creation, updates or validation failed\n";
        return false;
    }
    kit.setPercussionPanelColumns(7);
    const auto file = writeDrumset(kit);
    const auto decoded = readDrumset(file);
    if (!decoded || writeDrumset(*decoded) != file || decoded->drum(snare).noteheads != heads || decoded->drum(snare).variants != drum.variants) {
        std::cerr << "Drumset DRM round-trip failed for " << file.size() << " bytes, parsed " << decoded.has_value() << '\n';
        return false;
    }
    if (readDrumset(ByteArray("<museScore><Drum pitch=\"128\"><name>Invalid</name></Drum></museScore>"))
        || readDrumset(ByteArray("<museScore><Drum pitch=\"38\"><voice>5</voice><name>Invalid</name></Drum></museScore>"))
        || !score.applyDrumset(*decoded) || !score.drumset() || writeDrumset(*score.drumset()) != file) {
        std::cerr << "Drumset validation or editing failed\n";
        return false;
    }
    if (!score.switchPart(0) || !score.drumset() || writeDrumset(*score.drumset()) != file) {
        std::cerr << "Drumset changes did not reach the linked part\n";
        return false;
    }
    score.undoRedo(true);
    if (!score.drumset() || writeDrumset(*score.drumset()) != writeDrumset(original)) {
        std::cerr << "Drumset undo did not restore the linked mapping\n";
        return false;
    }
    score.undoRedo(false);
    if (!score.switchPart(std::nullopt) || !score.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0)) {
        return false;
    }
    score.padNote(Pad::NOTE4);
    if (!score.enterDrumShortcut(u'J')) {
        std::cerr << "The edited drum shortcut could not be used in the score\n";
        return false;
    }
    score.endNoteInput();
    score.clearSelection();
    if (!score.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0) || !score.inputState()->cr()) {
        return false;
    }
    auto* engraving = score.inputState()->cr()->score();
    score.endNoteInput();
    Note* snareNote = nullptr;
    for (auto* s = engraving->firstMeasure()->first(SegmentType::ChordRest); s && !snareNote; s = s->next1(SegmentType::ChordRest)) {
        for (track_idx_t track = 0; track < VOICES; ++track) {
            auto* item = s->element(track);
            if (item && item->isChord() && toChord(item)->upNote()->pitch() == snare) {
                snareNote = toChord(item)->upNote();
                break;
            }
        }
    }
    const auto exactlyOnePitch = [&](int expected) {
        const auto events = score.noteEvents();
        const auto onset = std::find_if(events.begin(), events.end(), [](const auto& event) { return event.velocity > 0; });
        return onset != events.end() && onset->pitch == expected
               && std::count_if(events.begin(), events.end(), [](const auto& event) { return event.velocity > 0; }) == 1;
    };
    if (!snareNote || snareNote->headGroup() != NoteHeadGroup::HEAD_CUSTOM
        || snareNote->noteHead() != SymId::noteheadXBlack || !exactlyOnePitch(snare)) {
        std::cerr << "The edited glyph or unmarked MIDI pitch was not used for the note\n";
        return false;
    }
    engraving->select(snareNote, SelectType::SINGLE);
    score.applyArticulation(SymId::articAccentAbove);
    if (!exactlyOnePitch(accentPitch)) {
        std::cerr << "An accented note did not trigger its variant\n";
        return false;
    }
    score.applySingleTremolo(TremoloType::R16);
    if (!exactlyOnePitch(accentRollPitch)) {
        std::cerr << "A note with both markings did not trigger the combined variant\n";
        return false;
    }
    score.applyArticulation(SymId::articAccentAbove);
    if (!exactlyOnePitch(rollPitch)) {
        std::cerr << "A tremolo did not trigger its playback variant\n";
        return false;
    }
    score.applySingleTremolo(TremoloType::R16);
    if (!exactlyOnePitch(snare)) {
        std::cerr << "Toggling tremolo did not restore ordinary playback\n";
        return false;
    }
    score.undoRedo(true);
    if (!exactlyOnePitch(rollPitch)) {
        std::cerr << "Undo did not restore the tremolo and its variant\n";
        return false;
    }
    ScoreSession reopened;
    if (!reopened.openScore("percussion.mscz", score.saveScore())
        || reopened.noteEvents().empty() || reopened.noteEvents().front().pitch != rollPitch
        || !reopened.drumset() || writeDrumset(*reopened.drumset()) != file || !reopened.switchPart(0)
        || !reopened.drumset() || writeDrumset(*reopened.drumset()) != file) {
        std::cerr << "Drum settings or the MIDI pitch changed after saving\n";
        return false;
    }
    std::cout << "Verified four custom drum glyphs, articulation and tremolo variants, linked parts, undo, DRM and MSCZ\n";
    return true;
}

static bool testTextStyles()
{
    using namespace android;
    using namespace mu::engraving;
    ScoreSession score;
    ScoreSession imported;
    const int title = static_cast<int>(TextStyleType::TITLE);
    if (scoreTextStyles().empty() || !score.newScore(ScoreTemplate::Piano) || !imported.newScore(ScoreTemplate::TrebleClef)) {
        return false;
    }
    const auto initial = score.textStyleSettings(title);
    if (!initial) {
        return false;
    }
    auto changed = *initial;
    const auto field = [&](TextStyleField key) -> StyleSetting& { return *changed.fields[static_cast<size_t>(key)]; };
    field(TextStyleField::Family).text = u"FreeSerif";
    field(TextStyleField::Size).number = 31.;
    field(TextStyleField::Bold).number = 1.;
    field(TextStyleField::Italic).number = 1.;
    field(TextStyleField::HorizontalAlign).number = 2.;
    field(TextStyleField::VerticalAlign).number = 2.;
    field(TextStyleField::OffsetX).number = .75;
    field(TextStyleField::OffsetY).number = 1.25;
    field(TextStyleField::Color).text = u"#375AD4";
    field(TextStyleField::FrameShape).number = 1.;
    field(TextStyleField::FramePadding).number = .5;
    if (!score.applyTextStyle(changed) || score.textStyleSettings(title)->fields != changed.fields) {
        std::cerr << "Text style attributes using the same style value were not applied together\n";
        return false;
    }
    score.undoRedo(true);
    if (score.textStyleSettings(title)->fields != initial->fields) {
        std::cerr << "Text style settings did not undo as one action\n";
        return false;
    }
    score.undoRedo(false);
    if (!imported.importStyle(score.exportStyle()) || imported.textStyleSettings(title)->fields != changed.fields
        || !imported.openScore("text-styles.mscz", score.saveScore()) || imported.textStyleSettings(title)->fields != changed.fields) {
        std::cerr << "Text styles did not survive .mss and .mscz interchange\n";
        return false;
    }
    std::cout << "Verified text style fonts, weight, placement, frames, undo and file interchange\n";
    return true;
}

static bool testLinkedParts()
{
    using namespace android;
    using namespace mu::engraving;
    const auto& catalog = instrumentCatalog();
    const auto violin = std::find_if(catalog.begin(), catalog.end(), [](const auto& entry) { return entry.identifier == "violin"; });
    const auto flute = std::find_if(catalog.begin(), catalog.end(), [](const auto& entry) { return entry.identifier == "flute"; });
    const std::array chosen { static_cast<size_t>(violin - catalog.begin()), static_cast<size_t>(flute - catalog.begin()) };
    ScoreSession score;
    if (!score.newScoreFromInstruments(chosen, { .measures = 4 }) || score.availableParts().size() != 2
        || !score.createParts(score.availableParts().front().id) || !score.createParts()
        || score.partNames().size() != 2 || score.createParts()) {
        std::cerr << "Unable to generate unique linked parts\n";
        return false;
    }
    for (size_t part = 0; part < 2; ++part) {
        if (!score.switchPart(part) || !score.pageCount() || score.scoreInstruments().size() != 1
            || !score.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0)) {
            std::cerr << "Unable to open a linked part for editing\n";
            return false;
        }
        score.enterNote(static_cast<int>(part), false, 0);
        score.endNoteInput();
        score.clearSelection();
        const auto partNote = score.moveSelection(1, false);
        const auto noteBounds = partNote ? score.draggableSelection(partNote->page) : RectF();
        if (!partNote || !noteBounds.isValid()
            || std::abs(score.notePlaybackSecondsAt(partNote->page, noteBounds.center(), 4.).value_or(-1.)) > 1e-6
            || score.activePart() != part || score.noteEvents().size() != 2 || score.playbackEvents()->trackNames.size() != 1) {
            std::cerr << "Playback did not isolate the linked part\n";
            return false;
        }
    }

    ScoreSession single;
    if (!single.openScore("flute.mscz", score.exportPart()) || single.scoreInstruments().size() != 1
        || !single.partNames().empty() || single.noteEvents().size() != 2) {
        std::cerr << "The separate MSCZ did not contain just the selected part\n";
        return false;
    }
    if (!score.selectTimelineRange({ 0, 0 }, { 0, 0 }) || !single.openScore("part-selection.mscz", score.saveSelection())
        || single.scoreInstruments().size() != 1 || single.timelineData().measures.size() != 1
        || !single.partNames().empty() || single.noteEvents().size() != 2 || score.activePart() != 1) {
        std::cerr << "Saving a range in a linked part changed the source or included unselected material\n";
        return false;
    }
    ScoreSession reopened;
    if (!reopened.openScore("linked-parts.mscz", score.saveScore()) || reopened.partNames().size() != 2
        || reopened.noteEvents().size() != 4 || !reopened.switchPart(1) || reopened.noteEvents().size() != 2) {
        std::cerr << "Linked parts or their notes did not survive saving the full score\n";
        return false;
    }
    if (!reopened.isPartTabOpen(1) || !reopened.closePartTab(1) || reopened.activePart() || reopened.isPartTabOpen(1)
        || reopened.hasUnsavedChanges() || reopened.partNames().size() != 2 || reopened.noteEvents().size() != 4
        || !reopened.switchPart(1) || !reopened.isPartTabOpen(1) || reopened.noteEvents().size() != 2) {
        std::cerr << "Closing and reopening a part tab changed the score\n";
        return false;
    }
    const auto before = reopened.noteEvents().front().pitch;
    const auto page = reopened.pageSize(0);
    if (!reopened.selectItem(0, PointF(page.width() / 2., page.height() / 2.), page.height(), true)) {
        return false;
    }
    reopened.transposeSelectedNote(true);
    const auto after = reopened.noteEvents().front().pitch;
    reopened.switchPart(std::nullopt);
    const auto fullEvents = reopened.noteEvents();
    const auto fullPlayback = reopened.playbackEvents();
    if (after != before + 1 || std::none_of(fullEvents.begin(), fullEvents.end(), [&](const android::NoteEvent& event) {
        return event.velocity > 0 && event.pitch == after
               && fullPlayback->channels[event.channel].track == 1;
    }) || !reopened.switchPart(1)) {
        std::cerr << "Editing the reopened part did not update the corresponding notes in the full score\n";
        return false;
    }
    if (!reopened.removePart(1) || reopened.activePart() || reopened.partNames().size() != 1 || reopened.noteEvents().size() != 4) {
        std::cerr << "Removing a part changed the full score or left the removed tab active\n";
        return false;
    }
    reopened.undoRedo(true);
    if (reopened.partNames().size() != 2 || !reopened.switchPart(1)) {
        std::cerr << "Undo did not restore the removed linked part\n";
        return false;
    }
    reopened.undoRedo(false);
    if (reopened.activePart() || reopened.partNames().size() != 1 || reopened.noteEvents().size() != 4) {
        std::cerr << "Redo did not safely return to the full score\n";
        return false;
    }
    std::cout << "Verified linked editing, isolated playback, MSCZ export and undo for separate parts\n";
    return true;
}

static bool testPlaybackCursorAndExchange()
{
    using namespace android;
    const ByteArray xml(R"xml(<?xml version="1.0" encoding="UTF-8"?>
<score-partwise version="4.0">
  <work><work-title>Весна</work-title></work>
  <part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>
  <part id="P1">
    <measure number="1">
      <attributes><divisions>1</divisions><key><fifths>-2</fifths></key><time><beats>4</beats><beat-type>4</beat-type></time>
      <clef><sign>G</sign><line>2</line></clef></attributes>
      <barline location="left"><repeat direction="forward"/></barline>
      <direction><direction-type><metronome><beat-unit>quarter</beat-unit><per-minute>120</per-minute></metronome></direction-type><sound tempo="120"/></direction>
      <direction><direction-type><rehearsal>A</rehearsal></direction-type></direction>
      <note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type>
        <lyric number="1"><syllabic>single</syllabic><text>Весна</text></lyric></note>
    </measure>
    <measure number="2">
      <note><pitch><step>E</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note>
      <barline location="right"><repeat direction="backward"/></barline>
    </measure>
  </part>
</score-partwise>)xml");
    ScoreSession score;
    if (!score.openSharedScore(xml) || score.noteEvents().size() != 8) {
        std::cerr << "The repeat fixture did not produce four played notes\n";
        return false;
    }
    // Find both printed notes via the same hit-test used in the UI. A
    // playback seek must not modify selection, undo history or the score.
    score.clearSelection();
    const auto firstLocation = score.moveSelection(1, false);
    const auto firstNote = firstLocation ? score.draggableSelection(firstLocation->page) : RectF();
    const auto secondLocation = score.moveSelection(1, false);
    const auto secondNote = secondLocation ? score.draggableSelection(secondLocation->page) : RectF();
    const auto selectionBeforeSeek = score.timelineSelection();
    const auto historyBeforeSeek = score.historyIndex();
    if (!firstLocation || !secondLocation || !firstNote.isValid() || !secondNote.isValid() || !selectionBeforeSeek
        || std::abs(score.notePlaybackSecondsAt(firstLocation->page, firstNote.center(), 4.).value_or(-1.)) > 1e-6
        || std::abs(score.notePlaybackSecondsAt(secondLocation->page, secondNote.center(), 4.).value_or(-1.) - 2.) > 1e-6
        || std::abs(score.notePlaybackSecondsAt(secondLocation->page, secondNote.center(), 4., PlaybackLoop {4., 8.}).value_or(-1.) - 6.) > 1e-6
        || score.notePlaybackSecondsAt(firstLocation->page, firstNote.center(), 4., PlaybackLoop {2., 4.})
        || score.notePlaybackSecondsAt(firstLocation->page, PointF(-1000., -1000.), 4.)
        || score.notePlaybackSecondsAt(score.pageCount(), firstNote.center(), 4.)
        || score.timelineSelection() != selectionBeforeSeek || score.historyIndex() != historyBeforeSeek || score.hasUnsavedChanges()) {
        std::cerr << "Score note seeking did not resolve the first and looped repeat occurrences without editing\n";
        return false;
    }
    score.clearSelection();
    const auto start = score.playbackCursor(.25);
    const auto later = score.playbackCursor(.75);
    const auto repeated = score.playbackCursor(4.25);
    if (!start || !later || !repeated || !start->rect.isValid() || start->page != later->page
        || start->rect.x() >= later->rect.x() || repeated->page != start->page
        || std::abs(repeated->rect.x() - start->rect.x()) > 1e-6 || score.playbackCursor(-1.)) {
        std::cerr << "The playback cursor did not move through the measure and return at the repeat\n";
        return false;
    }
    const auto timeline = score.timelineData();
    const auto second = score.playbackCursor(2.25);
    if (!second || timeline.measures.size() != 2 || timeline.measureAtTick(start->tick) != 0
        || timeline.measureAtTick(second->tick) != 1 || timeline.measureAtTick(repeated->tick) != 0
        || timeline.measureAtTick(-1)) {
        std::cerr << "Timeline could not map playback to the right measure across a repeat\n";
        return false;
    }
    const auto mark = [&](size_t index, TimelineMark kind) { return timeline.measures[index].marks[static_cast<size_t>(kind)]; };
    if (mark(0, TimelineMark::Tempo) != u"120" || mark(0, TimelineMark::Key) != u"2♭"
        || mark(0, TimelineMark::Time) != u"4/4" || mark(0, TimelineMark::Rehearsal) != u"A"
        || mark(0, TimelineMark::Repeats) != u"|:" || mark(1, TimelineMark::Repeats) != u":|") {
        std::cerr << "Timeline metadata missing or incorrect\n";
        return false;
    }
    const auto rehearsals = score.rehearsalLocations();
    if (rehearsals.size() != 1 || rehearsals.front().label != u"A" || rehearsals.front().measure != 0
        || rehearsals.front().number != 1 || !score.lyricsText().contains(u"Весна")
        || !score.moveSelection(1, false) || !score.selectSimilar(true) || !score.hasSelectedNote()) {
        std::cerr << "Could not locate rehearsal marks, extract lyrics or select similar notes\n";
        return false;
    }
    score.clearSelection();
    if (!score.startNoteInput(mu::engraving::NoteEntryMethod::BY_NOTE_NAME, 0) || !score.timelineSelection()
        || timeline.measureAtTick(score.timelineSelection()->firstTick) != 0) {
        std::cerr << "Timeline did not follow the selected note\n";
        return false;
    }
    score.endNoteInput();
    if (!score.selectTimelineRange({ 1, 0 }, { 0, 0 }) || score.selectTimelineRange({ 0, 10 }, { 1, 10 })) {
        std::cerr << "Timeline could not create a score selection for a valid range and reject an invalid part\n";
        return false;
    }
    const auto selection = score.timelineSelection();
    if (!selection || timeline.measureAtTick(selection->firstTick) != 0 || timeline.measureAtTick(selection->lastTick) != 1
        || selection->firstStaff != 0 || selection->endStaff != 1 || score.hasUnsavedChanges()) {
        std::cerr << "Timeline range boundaries did not match the score selection\n";
        return false;
    }
    if (!score.selectTimelineRange({ 1, 0 }, { 1, 0 })
        || std::abs(score.selectionPlaybackSeconds().value_or(-1.) - 2.) > 1e-6
        || std::abs(score.playbackEvents()->durationSeconds - 8.) > 1e-6
        || score.playbackBeat(second->tick) != u"2:1" || score.playbackBpm(second->tick) != 120) {
        std::cerr << "Transport did not report the expected start, duration or beat across a repeat\n";
        return false;
    }
    const auto lyrics = score.exportLyrics();
    if (lyrics.empty() || std::string_view(lyrics.constChar(), lyrics.size()) != "[ti:Весна]\n[00:00.00]Весна\n[00:04.00]Весна\n") {
        std::cerr << "LRC export did not preserve Unicode text and repeated playback timing\n";
        return false;
    }
    const auto enhanced = score.exportLyrics(true);
    if (std::string_view(enhanced.constChar(), enhanced.size()) != "[ti:Весна]\n[00:00.00] <00:00.00> Весна\n[00:04.00] <00:04.00> Весна\n") {
        std::cerr << "Enhanced LRC lost per-word timestamps or repeats\n";
        return false;
    }
    const auto loop = score.selectionPlaybackLoop();
    if (!loop || std::abs(loop->startSeconds - 2.) > 1e-6 || std::abs(loop->endSeconds - 4.) > 1e-6) {
        std::cerr << "The loop boundary included the repeat after the selected measure\n";
        return false;
    }
    ScoreSession fragment;
    const auto selectedBeforeSave = score.timelineSelection();
    const auto archive = score.saveSelection();
    if (!fragment.openScore("selection.mscz", archive) || fragment.timelineData().measures.size() != 1
        || fragment.noteEvents().empty() || fragment.noteEvents().front().pitch != 64
        || score.hasUnsavedChanges() || score.timelineSelection() != selectedBeforeSave) {
        std::cerr << "Saving the selected measure exported neighboring content or changed the source\n";
        return false;
    }
    const auto midiLyrics = [](const ByteArray& contents) {
        const std::string_view bytes(contents.constChar(), contents.size());
        if (!bytes.starts_with("MThd") || bytes.size() < 22 || bytes.substr(14, 4) != "MTrk") {
            return size_t(0);
        }
        const size_t trackSize = (size_t(contents[18]) << 24) | (size_t(contents[19]) << 16) | (size_t(contents[20]) << 8) | contents[21];
        if (trackSize != bytes.size() - 22) {
            return size_t(0);
        }
        constexpr std::string_view lyric = "\xff\x05\x0b" "Весна ";
        size_t count = 0;
        for (size_t pos = 22; (pos = bytes.find(lyric, pos)) != std::string_view::npos; pos += lyric.size()) {
            ++count;
        }
        return count;
    };
    if (midiLyrics(score.exportMidi(false)) != 1 || midiLyrics(score.exportMidi(true)) != 2 || score.exportLyrics() != lyrics
        || score.hasUnsavedChanges()) {
        std::cerr << "MIDI export did not handle repeat options, track length or UTF-8 lyric events\n";
        return false;
    }
    const auto midiWithRpn = score.exportMidi(true, true);
    const auto midiWithoutRpn = score.exportMidi(true, false);
    constexpr std::string_view rpnSequence("\x00\x64\x00\x00\x65\x00\x00\x06\x0C", 9);
    if (midiLyrics(midiWithoutRpn) != 2 || midiWithRpn.size() <= midiWithoutRpn.size()
        || std::string_view(midiWithRpn.constChar(), midiWithRpn.size()).find(rpnSequence) == std::string_view::npos
        || std::string_view(midiWithoutRpn.constChar(), midiWithoutRpn.size()).find(rpnSequence) != std::string_view::npos) {
        std::cerr << "The MIDI RPN setting did not remove the pitch-bend range controllers\n";
        return false;
    }
    const auto expanded = score.playbackEvents();
    PlaybackClicks clicks(*expanded, 48000, 0., true);
    std::array<int16_t, 2048> block {};
    if (expanded->beats.size() != 16 || expanded->beats[8].index != 0
        || std::abs(expanded->beats[8].seconds - 4.) > 1e-6 || clicks.leadFrames() != 96000
        || clicks.count(block) != 1024 || !block[2] || block[2] != block[3]) {
        std::cerr << "Count-in or unfolded metronome timing mismatch\n";
        return false;
    }
    block.fill(0);
    clicks.mix(block, 24000 - 512);
    if (block[510 * 2] || !block[513 * 2] || block[513 * 2] != block[513 * 2 + 1]) {
        std::cerr << "Metronome failed to mix a beat inside an audio buffer\n";
        return false;
    }
    score.setPlaybackRepeats(false);
    const auto linear = score.playbackEvents();
    const auto exportAudio = score.playbackEventsForAudioExport();
    const auto linearCursor = score.playbackCursor(2.25);
    if (!linear || linear->beats.size() != 8 || linear == expanded || std::abs(linear->durationSeconds - 4.) > 1e-6 || score.noteEvents().size() != 4
        || !exportAudio || std::abs(exportAudio->durationSeconds - 8.) > 1e-6 || !linearCursor || linearCursor->tick != second->tick
        || score.playbackEvents() != linear || score.exportLyrics() != lyrics
        || std::abs(score.notePlaybackSecondsAt(secondLocation->page, secondNote.center(), 4.).value_or(-1.) - 2.) > 1e-6
        || score.notePlaybackSecondsAt(secondLocation->page, secondNote.center(), 4., PlaybackLoop {4., 8.})
        || std::abs(score.selectionPlaybackSeconds().value_or(-1.) - 2.) > 1e-6 || score.hasUnsavedChanges()) {
        std::cerr << "Repeat switch did not keep playback timing, cursor and exports independent. Preview duration "
                  << (linear ? linear->durationSeconds : -1.) << ", note events " << score.noteEvents().size()
                  << ", audio export duration " << (exportAudio ? exportAudio->durationSeconds : -1.)
                  << ", matched cursor " << (linearCursor && linearCursor->tick == second->tick)
                  << ", matched lyrics " << (score.exportLyrics() == lyrics) << '\n';
        return false;
    }
    score.setPlaybackRepeats(true);
    if (score.noteEvents().size() != 8) {
        std::cerr << "Re-enabling playback repeats did not restore the full performance\n";
        return false;
    }
    const auto originalNotes = score.noteEvents();
    score.setPlaybackTempo(50);
    const auto slowCursor = score.playbackCursor(4.5);
    const auto slowLoop = score.selectionPlaybackLoop();
    const auto slowNotes = score.noteEvents();
    const auto scaledPitchAndTime = [](const NoteEvent& original, const NoteEvent& slow) {
        return original.pitch == slow.pitch && original.velocity == slow.velocity && original.channel == slow.channel
               && std::abs(original.seconds * 2. - slow.seconds) <= 1e-6;
    };
    if (score.setPlaybackTempo(24) || score.playbackTempo() != 50 || score.playbackBpm(second->tick) != 60
        || PlaybackClicks(*score.playbackEvents(), 48000, 0., true).leadFrames() != 192000
        || !std::equal(originalNotes.begin(), originalNotes.end(), slowNotes.begin(), slowNotes.end(), scaledPitchAndTime)
        || !slowCursor || slowCursor->tick != second->tick
        || !slowLoop || std::abs(slowLoop->startSeconds - 4.) > 1e-6 || std::abs(slowLoop->endSeconds - 8.) > 1e-6
        || std::abs(score.notePlaybackSecondsAt(secondLocation->page, secondNote.center(), 4.).value_or(-1.) - 4.) > 1e-6
        || std::abs(score.notePlaybackSecondsAt(secondLocation->page, secondNote.center(), 4., PlaybackLoop {8., 16.}).value_or(-1.) - 12.) > 1e-6
        || std::abs(score.selectionPlaybackSeconds().value_or(-1.) - 4.) > 1e-6
        || std::abs(score.playbackEvents()->durationSeconds - 16.) > 1e-6
        || std::abs(score.playbackEventsForAudioExport()->durationSeconds - 8.) > 1e-6
        || score.exportLyrics() != lyrics || midiLyrics(score.exportMidi(true)) != 2 || score.hasUnsavedChanges()
        || !score.setPlaybackTempo(200) || score.playbackBpm(second->tick) != 240
        || std::abs(score.playbackEvents()->durationSeconds - 4.) > 1e-6) {
        std::cerr << "Listening tempo did not preserve note pitch, align cursor and selection, or retain export timing\n";
        return false;
    }
    score.setPlaybackTempo(100);
    const std::array exports { score.saveScore(), score.exportMusicXml(true), score.exportMei() };
    for (size_t i = 0; i < exports.size(); ++i) {
        ScoreSession imported;
        const auto opened = imported.openSharedScore(exports[i]);
        if (!opened || imported.title() != u"Весна"
            || imported.noteEvents().size() != score.noteEvents().size()) {
            std::cerr << "Score interchange failed for format " << i << " (size " << exports[i].size()
                      << ", status " << opened.code() << ", title " << imported.title().toStdString()
                      << ", note events " << imported.noteEvents().size() << ")\n";
            return false;
        }
    }
    std::cout << "Verified Timeline metadata, score selection, repeated playback, MSCZ, MXL and MEI interchange, and LRC and MIDI export\n";
    return true;
}

static bool testMidiEntryAndAudition()
{
    using namespace android;
    using namespace mu::engraving;
    MidiInput midi;
    std::vector<MidiMessage> events;
    const auto receive = [&](MidiMessage message) { events.push_back(message); };
    const uint8_t first[] { 0x90, 60, 0xf8 };
    const uint8_t second[] { 82, 61, 0, 0xf0, 35, 41, 0xf7, 0xb1, 64, 127, 64, 0, 0xc0, 5, 6 };
    midi.read(first, receive);
    midi.read(second, receive);
    if (events.size() != 6 || events[0].status != 0x90 || events[0].first != 60 || events[0].second != 82
        || events[1].first != 61 || events[1].second != 0 || events[2].status != 0xb1
        || events[3].second != 0 || events[4].status != 0xc0 || events[5].first != 6) {
        std::cerr << "MIDI packet framing or running status failed\n";
        return false;
    }

    ScoreSession score;
    if (!score.newScore(ScoreTemplate::Piano) || !score.startNoteInput(NoteEntryMethod::REALTIME_MANUAL, 0)) {
        return false;
    }
    score.padNote(Pad::NOTE4);
    const auto tick = score.inputState()->tick();
    score.midiNote(60, 82);
    score.midiNote(64, 70);
    if (!score.holdsMidiNotes() || !score.realtimeIntervalMs() || score.inputState()->tick() != tick
        || !score.inputState()->cr()->isChord() || toChord(score.inputState()->cr())->notes().size() != 2) {
        std::cerr << "Real-time MIDI notes must form a chord at the current input position\n";
        return false;
    }
    const auto audition = score.auditionNotes(60, 82, 500);
    if (!audition || audition->events.size() != 2 || audition->channels.size() != 1
        || audition->events[1].seconds != .5 || audition->events[0].dataA != 60 || audition->events[0].dataB != 82 || audition->events[1].dataB != 0) {
        std::cerr << "Note audition did not prepare a timed instrument event\n";
        return false;
    }
    score.advanceRealtime();
    if (score.inputState()->tick() <= tick || !score.inputState()->cr()->isChord()
        || !toChord(score.inputState()->cr())->upNote()->tieBack()) {
        std::cerr << "Manual real-time advance did not extend the held notes\n";
        return false;
    }
    score.midiNote(60, 0);
    score.midiNote(64, 0);
    if (score.holdsMidiNotes()) {
        std::cerr << "MIDI note-off left keys sounding\n";
        return false;
    }
    score.endNoteInput();
    if (!score.startNoteInput(NoteEntryMethod::REALTIME_AUTO, 0) || !score.realtimeIntervalMs()) {
        return false;
    }
    score.clearMidiNotes();
    std::cout << "Verified MIDI packet framing, chords, held/released notes, real-time advance and audition events\n";
    return true;
}

static bool testRhythmAndStructure()
{
    using namespace android;
    using namespace mu::engraving;
    ScoreSession score;
    NewScoreSettings settings;
    settings.measures = 4;
    const auto& catalog = instrumentCatalog();
    const auto piano = std::find_if(catalog.begin(), catalog.end(), [](const auto& instrument) { return instrument.identifier == "piano"; });
    if (piano == catalog.end()) {
        return false;
    }
    const std::array instruments { static_cast<size_t>(piano - catalog.begin()) };
    {
        ScoreSession beginning;
        auto tripleMeter = settings;
        tripleMeter.numerator = 3;
        tripleMeter.keyFifths = -2;
        if (!beginning.newScoreFromInstruments(instruments, tripleMeter)
            || !beginning.editMeasures(MeasureEdit::InsertAtStart, 2) || beginning.measureCount() != 6) {
            std::cerr << "Inserting at the start without a selection failed\n";
            return false;
        }
        const auto inserted = beginning.measureSettings(0);
        if (!inserted || inserted->actualNumerator != 3 || inserted->actualDenominator != 4
            || inserted->nominalNumerator != 3 || inserted->nominalDenominator != 4) {
            std::cerr << "Inserting at the start changed the initial time signature\n";
            return false;
        }
        const auto timeline = beginning.timelineData();
        if (timeline.measures.empty() || timeline.measures.front().marks[static_cast<size_t>(TimelineMark::Key)] != u"2♭") {
            std::cerr << "Inserting at the start changed the initial key signature\n";
            return false;
        }
        beginning.undoRedo(true);
        if (beginning.measureCount() != 4) {
            std::cerr << "Undo of insertion at the start failed\n";
            return false;
        }
    }
    const auto select = [&](size_t first, size_t last) { return score.selectTimelineRange({ first, {} }, { last, {} }); };
    if (!score.newScoreFromInstruments(instruments, settings)
        || !select(1, 1) || !score.editMeasures(MeasureEdit::InsertBefore, 2) || score.measureCount() != 6
        || !select(3, 4) || !score.editMeasures(MeasureEdit::Delete) || score.measureCount() != 4
        || !select(0, 1) || !score.editMeasures(MeasureEdit::Join) || score.measureCount() != 3) {
        std::cerr << "Measure insertion, removal or joining failed\n";
        return false;
    }
    score.undoRedo(true);
    if (score.measureCount() != 4 || !select(0, 0) || !score.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0)) {
        std::cerr << "Undo of structural change failed\n";
        return false;
    }
    score.padNote(Pad::NOTE4);
    score.enterPanelPitch(60, 0, false);
    score.enterPanelPitch(62, 0, false);
    score.endNoteInput();
    if (!score.editMeasures(MeasureEdit::Split) || score.measureCount() != 5) {
        std::cerr << "Measure split at selected note failed\n";
        return false;
    }
    score.undoRedo(true);
    if (!select(0, 0) || !score.startNoteInput(NoteEntryMethod::REPITCH, 0)) {
        std::cerr << "Could not activate Repitch\n";
        return false;
    }
    const int entryTick = score.inputState()->tick().ticks();
    const auto notesBefore = score.noteEvents();
    score.enterPanelPitch(64, 0, false);
    if (score.inputState()->tick().ticks() <= entryTick || score.noteEvents().size() != notesBefore.size()
        || score.noteEvents().front().pitch != 64) {
        std::cerr << "Repitch should keep rhythm and replace the selected pitch\n";
        return false;
    }
    score.endNoteInput();
    if (!select(2, 2) || !score.startNoteInput(NoteEntryMethod::RHYTHM, 0)) {
        return false;
    }
    score.padNote(Pad::NOTE8);
    if (!score.inputState()->segment()->measure()->first(SegmentType::ChordRest)->element(0)->isChord()) {
        std::cerr << "Rhythm input did not commit a duration\n";
        return false;
    }
    score.endNoteInput();
    if (!select(3, 3) || !score.startNoteInput(NoteEntryMethod::TIMEWISE, 0)) {
        return false;
    }
    const auto originalLength = score.inputState()->segment()->measure()->ticks();
    score.enterPanelPitch(66, 0, false);
    if (score.inputState()->segment()->measure()->ticks() <= originalLength
        || score.noteEvents().back().pitch != 66) {
        std::cerr << "Timewise input did not insert time at an absolute keyboard pitch\n";
        return false;
    }
    score.endNoteInput();

    score.togglePartialTie(true);
    const auto notation = score.exportMusicXml();
    if (notation.empty() || !score.canUndo()) {
        std::cerr << "Partial tie export failed\n";
        return false;
    }

    ScoreSession tuplets;
    if (!tuplets.newScoreFromInstruments(instruments, settings) || !tuplets.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0)) {
        return false;
    }
    tuplets.padNote(Pad::NOTE4);
    if (!tuplets.addTuplet(5, 4) || !tuplets.inputState()->cr()->tuplet()
        || tuplets.inputState()->cr()->tuplet()->ratio() != Fraction(5, 4)) {
        std::cerr << "Custom tuplet was not inserted with the requested ratio\n";
        return false;
    }
    tuplets.enterPanelPitch(65, 0, false);
    tuplets.addGraceNote(NoteType::ACCIACCATURA);
    if (!tuplets.inputState()->cr() || tuplets.noteEvents().size() < 2) {
        std::cerr << "Grace note was not included in playback\n";
        return false;
    }
    tuplets.endNoteInput();

    ScoreSession repeats;
    if (!repeats.newScoreFromInstruments(instruments, settings)
        || !repeats.selectTimelineRange({ 0, {} }, { 1, {} }) || !repeats.toggleRepeatBarline(true)
        || !repeats.selectTimelineRange({ 0, {} }, { 1, {} }) || !repeats.toggleRepeatBarline(false)
        || !repeats.selectTimelineRange({ 1, {} }, { 1, {} }) || !repeats.setRehearsalMark(u"B", false)) {
        std::cerr << "Repeat barlines and rehearsal mark failed\n";
        return false;
    }
    const auto marks = repeats.rehearsalLocations();
    ScoreSession expanded;
    if (marks.size() != 1 || marks.front().label != u"B"
        || !expanded.openSharedScore(repeats.saveUnrolledScore()) || expanded.measureCount() != 6 || repeats.measureCount() != 4) {
        std::cerr << "Unrolling repeats failed or modified the source score\n";
        return false;
    }
    std::cout << "Verified structural measure editing, Repitch, Rhythm, Timewise, custom tuplet, grace and unrolled score\n";
    return true;
}

static bool testIrregularMeasureMarks()
{
    using namespace android;
    ScoreSession score;
    if (!score.newScore(ScoreTemplate::TrebleClef)) return false;
    // The normal 4/4 measures now include a short 3/4 and a long 5/4 measure.
    for (const auto& [index, numerator] : std::array { std::pair { 0U, 3 }, std::pair { 1U, 5 } }) {
        if (!score.selectTimelineRange({ index, 0 }, { index, 0 })) return false;
        auto settings = score.measureSettings();
        if (!settings) return false;
        settings->actualNumerator = numerator;
        settings->actualDenominator = 4;
        if (!score.applyMeasureSettings(*settings)) return false;
    }
    score.clearSelection();
    const auto capture = [](ScoreSession& session, bool printing) {
        std::array<int, 2> marks {};
        for (size_t page = 0; page < session.pageCount(); ++page) {
            auto provider = std::make_shared<draw::BufferedPaintProvider>();
            draw::Painter painter(provider, "Irregular measure marks");
            if (printing) session.paintPrintedPage(painter, page);
            else session.paintPage(painter, page, RectF(PointF(), session.pageSize(page)));
            painter.endDraw();
            const auto data = provider->drawData();
            if (!data) continue;
            const auto visit = [&](auto&& self, const draw::DrawData::Item& item) -> void {
                for (const auto& part : item.datas) {
                    if (data->states.at(part.state).pen.color() != draw::Color("#808080")) continue;
                    for (const auto& text : part.texts) {
                        if (text.text == u"-") ++marks[0];
                        if (text.text == u"+") ++marks[1];
                    }
                }
                for (const auto& child : item.chilren) self(self, child);
            };
            visit(visit, data->item);
        }
        return marks;
    };
    InspectorPanel inspector;
    const auto control = [&](double width, const String& title, bool expected, bool click) {
        auto provider = std::make_shared<draw::BufferedPaintProvider>();
        draw::Painter painter(provider, "Irregular measures eye");
        std::vector<EditorButton> buttons;
        double scroll = 0.;
        inspector.paint(painter, buttons, RectF(15., 32., width, 760.), scroll, score);
        painter.endDraw();
        const auto it = std::find_if(buttons.begin(), buttons.end(), [](const EditorButton& button) {
            return button.action == Action::ShowScoreMarks && button.argument == int(ScoreDisplayMark::IrregularMeasures);
        });
        if (it == buttons.end() || it->title != title || it->active != expected || it->bounds.width() < width - 30.) return false;
        if (click) score.toggleShowMark(static_cast<ScoreDisplayMark>(it->argument));
        return true;
    };
    if (!score.showsMark(ScoreDisplayMark::IrregularMeasures)) score.toggleShowMark(ScoreDisplayMark::IrregularMeasures);
    const auto shown = capture(score, false);
    const bool formatting = score.showsUnprintable();
    if (shown != std::array<int, 2> { 1, 1 } || capture(score, true) != std::array<int, 2> {}) {
        std::cerr << "Irregular measure marks missing or leaked into print\n";
        return false;
    }
    if (!control(300., u"Irregular measures", true, true)
        || score.showsMark(ScoreDisplayMark::IrregularMeasures) || score.showsUnprintable() != formatting
        || capture(score, false) != std::array<int, 2> {}
        || !control(202., u"Irregular measures", false, false)) return false;
    ScoreSession reopened;
    if (!reopened.openScore("irregular-marks.mscz", score.saveScore())
        || reopened.showsMark(ScoreDisplayMark::IrregularMeasures)
        || capture(reopened, false) != std::array<int, 2> {}) return false;
    if (!smokeLanguage(InterfaceLanguage::Russian, "en")) return false;
    const bool russian = control(202., u"Такты нестандартной длительности", false, true);
    setInterfaceLanguage(InterfaceLanguage::English, "en");
    if (!russian || !control(300., u"Irregular measures", true, false)
        || capture(score, false) != shown || capture(score, true) != std::array<int, 2> {}) return false;
    std::cout << "Verified irregular-measure eye, short/long marks, Russian narrow panel, saved display flag and print exclusion\n";
    return true;
}

static bool testFormattingIndicators()
{
    using namespace android;
    using namespace mu::engraving;
    constexpr std::array<char32_t, 6> icons { U'\uF483', U'\uF484', U'\uF485', U'\uF486', U'\uF487', U'\uF4AE' };
    using Counts = std::array<int, icons.size()>;
    const auto check = [](bool condition, const char* reason) {
        if (!condition) {
            std::cerr << "Formatting indicators: " << reason << '\n';
        }
        return condition;
    };
    const auto fonts = modularity::globalIoc()->resolve<draw::IFontsEngine>("android");
    bool glyphsValid = true;
    const auto capture = [&](ScoreSession& session, bool printing) {
        Counts counts {};
        for (size_t page = 0; page < session.pageCount(); ++page) {
            auto provider = std::make_shared<draw::BufferedPaintProvider>();
            draw::Painter painter(provider, "Formatting indicator regression");
            if (printing) {
                session.paintPrintedPage(painter, page);
            } else {
                session.paintPage(painter, page, RectF(PointF(), session.pageSize(page)));
            }
            painter.endDraw();
            const auto data = provider->drawData();
            if (!data) {
                glyphsValid = false;
                continue;
            }
            const auto visit = [&](auto&& self, const draw::DrawData::Item& item) -> void {
                for (const auto& part : item.datas) {
                    const auto& state = data->states.at(part.state);
                    for (const auto& text : part.texts) {
                        for (const auto code : text.text.toStdU32String()) {
                            const auto it = std::find(icons.begin(), icons.end(), code);
                            if (it == icons.end()) {
                                continue;
                            }
                            ++counts[size_t(it - icons.begin())];
                            glyphsValid &= state.font.type() == draw::Font::Type::Icon
                                           && state.font.family().id() == u"MusescoreIcon";
                            const auto glyph = fonts->renderBitmaps(state.font, std::u32string(1, code));
                            glyphsValid &= glyph.size() == 1;
                            if (glyph.size() == 1) {
                                const auto& mask = glyph.front().alpha;
                                glyphsValid &= glyph.front().rect.isValid() && !mask.empty()
                                               && std::any_of(mask.constData(), mask.constData() + mask.size(),
                                                              [](auto pixel) { return pixel != 0; });
                            }
                        }
                    }
                }
                for (const auto& child : item.chilren) {
                    self(self, child);
                }
            };
            visit(visit, data->item);
        }
        return counts;
    };

    ScoreSession score;
    if (!check(score.newScore(ScoreTemplate::TrebleClef), "create score")
        || !check(score.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0), "start note entry")) {
        return false;
    }
    auto* input = score.inputState()->cr();
    if (!check(input != nullptr, "input staff cursor")) {
        return false;
    }
    auto* core = input->score();
    score.padNote(Pad::NOTE1);
    for (int i = 0; i < 8; ++i) {
        score.enterNote(0, false, 0);
    }
    score.endNoteInput();
    for (const auto& [measure, command] : std::array {
             std::pair { 1U, LayoutCommand::LineBreak },
             std::pair { 3U, LayoutCommand::PageBreak },
             std::pair { 5U, LayoutCommand::SectionBreak } }) {
        if (!check(score.selectTimelineRange({ measure, {} }, { measure, {} })
                   && score.runLayoutCommand(command), "apply layout break through editor")) {
            return false;
        }
    }
    ScorePalettes palettes;
    bool noBreak = false;
    for (const auto& group : palettes.groups(true)) {
        for (const auto& cell : group->cells) {
            if (cell->element->isLayoutBreak() && toLayoutBreak(cell->element.get())->layoutBreakType() == LayoutBreakType::NOBREAK) {
                noBreak = score.selectTimelineRange({ 6, {} }, { 6, {} }) && score.applyPaletteElement(*cell->element);
            }
        }
    }
    if (!check(noBreak, "apply no-break through palette")) {
        return false;
    }
    score.clearSelection();
    score.markSaved();
    if (!score.showsUnprintable()) {
        score.toggleShowUnprintable();
    }
    const auto shown = capture(score, false);
    if (!check(glyphsValid && std::all_of(shown.begin(), shown.begin() + 4, [](int count) { return count > 0; }),
               "real renderer and FreeType must draw all four break icons")
        || !check(capture(score, true) == Counts {}, "printed pages must omit formatting icons")) {
        return false;
    }
    // A layout break must have a hit shape in page-local coordinates.
    LayoutBreak* lineBreak = nullptr;
    size_t breakPage = 0;
    for (size_t page = 0; page < core->pages().size() && !lineBreak; ++page) {
        auto* sheet = core->pages().at(page);
        for (auto* item : sheet->items(sheet->ldata()->bbox())) {
            if (item->isLayoutBreak() && toLayoutBreak(item)->layoutBreakType() == LayoutBreakType::LINE) {
                lineBreak = toLayoutBreak(item);
                breakPage = page;
                break;
            }
        }
    }
    if (!check(lineBreak != nullptr, "line break is in the page paint/hit-test index")) {
        return false;
    }
    const auto point = lineBreak->pageBoundingRect().center();
    const auto revision = score.paintRevision();
    if (!check(lineBreak->pageBoundingRect().isValid()
               && score.selectItem(breakPage, point, 1.) && core->selection().element() == lineBreak,
               "shown formatting icon is selectable")) {
        return false;
    }
    score.clearSelection();
    score.toggleShowUnprintable();
    if (!check(!score.showsUnprintable() && score.paintRevision() > revision && capture(score, false) == Counts {},
               "hide removes real draw commands and invalidates page cache")
        || !check(!score.selectItem(breakPage, point, 1.) || core->selection().element() != lineBreak,
                  "hidden formatting icon is not selectable")) {
        return false;
    }
    score.clearSelection();
    score.toggleShowUnprintable();
    if (!check(capture(score, false) == shown && capture(score, true) == Counts {} && !score.hasUnsavedChanges(),
               "show restores icons without changing score or print")) {
        return false;
    }

    // System locks and staff visibility share the IndicatorIcon layout path,
    // unlike LayoutBreak which lives on the measure.
    const auto& catalog = instrumentCatalog();
    const auto index = [&](const std::string& id) {
        return size_t(std::find_if(catalog.begin(), catalog.end(), [&](const auto& entry) { return entry.identifier == id; }) - catalog.begin());
    };
    const std::array instruments { index("violin"), index("flute") };
    ScoreSession indicators;
    if (!check(indicators.newScoreFromInstruments(instruments, { .measures = 8 })
               && indicators.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0), "create two-staff score")) {
        return false;
    }
    indicators.padNote(Pad::NOTE1);
    indicators.enterNote(0, false, 0);
    indicators.endNoteInput();
    if (!check(indicators.setMeasuresPerSystem(4, true)
               && indicators.selectTimelineRange({ 0, 1 }, { 0, 1 })
               && indicators.runLayoutCommand(LayoutCommand::HideEmpty), "lock system and hide an empty staff")) {
        return false;
    }
    indicators.clearSelection();
    if (!indicators.showsUnprintable()) {
        indicators.toggleShowUnprintable();
    }
    const auto systemIcons = capture(indicators, false);
    if (!check(glyphsValid && systemIcons[4] > 0 && systemIcons[5] > 0
               && capture(indicators, true) == Counts {}, "draw system-lock and staff-visibility icons without printing them")) {
        return false;
    }
    indicators.toggleShowUnprintable();
    if (!check(capture(indicators, false) == Counts {}, "hide end-of-system visibility and lock icons")) {
        return false;
    }
    std::cout << "Verified layout break, system-lock and staff visibility icons; real glyphs, hit testing, hide/show and print exclusion\n";
    return true;
}

static bool testScoreLayoutModes()
{
    using namespace android;
    using namespace mu::engraving;
    ScoreSession score;
    if (!score.openExample() || score.measureCount() == 0) {
        return false;
    }
    score.setLayoutMode(LayoutMode::PAGE);
    const SizeF paper = score.paperSize();
    const size_t pages = score.pageCount();
    const size_t measures = score.measureCount();
    const auto playback = score.playbackEvents();
    constexpr LayoutMode modes[] {
        LayoutMode::LINE, LayoutMode::SYSTEM, LayoutMode::HORIZONTAL_FIXED, LayoutMode::FLOAT, LayoutMode::PAGE
    };
    for (const auto mode : modes) {
        const uint64_t revision = score.paintRevision();
        if (!score.setLayoutMode(mode) || score.layoutMode() != mode || score.paintRevision() == revision
            || score.hasUnsavedChanges() || score.measureCount() != measures || score.playbackEvents() != playback
            || score.setLayoutMode(mode)) {
            std::cerr << "Layout switch did not preserve score content and invalidate painting\n";
            return false;
        }
        if (score.paperSize() != paper ||
            ((mode == LayoutMode::LINE || mode == LayoutMode::HORIZONTAL_FIXED) &&
             (score.pageCount() != 1 || score.pageSize(0).width() <= paper.width())) ||
            (mode == LayoutMode::SYSTEM && score.pageCount() != 1) ||
            (mode == LayoutMode::PAGE && score.pageCount() != pages)) {
            std::cerr << "Unexpected score geometry after changing layout mode\n";
            return false;
        }
        const auto first = score.measureLocation(0);
        const auto last = score.measureLocation(measures - 1);
        const auto cursor = score.playbackCursor(.25);
        if (!first || !last || score.measureLocation(measures) || !cursor || !cursor->rect.isValid()
            || first->page >= score.pageCount() || last->page >= score.pageCount() || cursor->page >= score.pageCount()) {
            std::cerr << "Measure and playback navigation failed after changing layout mode\n";
            return false;
        }

        auto provider = std::make_shared<draw::BufferedPaintProvider>();
        draw::Painter painter(provider, "Score layout mode");
        score.paintPage(painter, cursor->page, cursor->rect.adjusted(-250., -250., 250., 250.));
        painter.endDraw();
        const auto data = provider->drawData();
        if (!data || data->empty()) {
            std::cerr << "Visible score painting failed after changing layout mode\n";
            return false;
        }

        const bool invisible = score.showsInvisible();
        const bool unprintable = score.showsUnprintable();
        score.toggleShowInvisible();
        score.toggleShowUnprintable();
        if (score.showsInvisible() == invisible || score.showsUnprintable() == unprintable || score.hasUnsavedChanges()) {
            std::cerr << "Display options did not remain independent of score edits\n";
            return false;
        }
        score.toggleShowInvisible();
        score.toggleShowUnprintable();
    }

    score.setLayoutMode(LayoutMode::LINE);
    for (const auto& contents : { score.exportMusicXml(true), score.exportMei() }) {
        ScoreSession reopened;
        if (score.layoutMode() != LayoutMode::LINE || score.hasUnsavedChanges() || !reopened.openSharedScore(contents)
            || reopened.measureCount() != measures || reopened.playbackEvents()->events.empty()) {
            std::cerr << "Export from continuous view did not restore the active layout or round-trip the score\n";
            return false;
        }
    }
    std::cout << "Verified five layout modes, measure navigation, cursor geometry, and export from continuous view\n";
    return true;
}

static bool testTablatureImport(const std::filesystem::path& root)
{
    using android::ScoreSession;
    const std::pair<const char*, const char*> fixtures[] {
        { "guitarpro/tests/data/volta.gp3", "score.gtp" },
        { "guitarpro/tests/data/volta.gp3", "score.gp3" },
        { "guitarpro/tests/data/slide-out-down.gp4", "score.gp4" },
        { "guitarpro/tests/guitarbendimporter_data/slight_bend.gp5", "score.gp5" },
        { "guitarpro/tests/data/text.gpx", "score.gpx" },
        { "guitarpro/tests/data/dotted-tuplets.gpx", "score.gpx" },
        { "guitarpro/tests/guitarbendimporter_data/bend_release.gp", "score.gp" },
        { "guitarpro/tests/data/ptb-baseline.ptb", "score.ptb" },
        { "tabledit/tests/data/guitar.tef", "score.tef" },
    };
    ScoreSession named, shared, saved;
    for (const auto& [fixture, filename] : fixtures) {
        const auto contents = readFile(root / fixture);
        const auto explicitResult = named.openScore(filename, contents);
        const auto sharedResult = shared.openSharedScore(contents);
        if (!explicitResult || !sharedResult || named.pageCount() == 0 || named.measureCount() == 0 || named.noteEvents().empty()
            || named.measureCount() != shared.measureCount() || named.noteEvents().size() != shared.noteEvents().size()
            || named.hasUnsavedChanges() || !saved.openSharedScore(shared.saveScore())
            || saved.measureCount() != named.measureCount() || saved.noteEvents().size() != named.noteEvents().size()) {
            std::cerr << "Tablature import or MSCZ round-trip failed for " << fixture << ", " << filename
                      << ", explicit open status " << explicitResult.code() << ", shared open status " << sharedResult.code()
                      << ", original note events " << named.noteEvents().size() << ", reopened note events "
                      << saved.noteEvents().size() << '\n';
            return false;
        }
    }
    if (shared.openSharedScore(ByteArray("BCFZ\x04\x00\x00\x00", 8))
        || shared.openSharedScore(ByteArray("BCFS")) || shared.openScore("broken.gp5", ByteArray("FICH"))
        || shared.openScore("broken.tef", ByteArray("bad tef")) || shared.measureCount() != saved.measureCount()) {
        std::cerr << "A truncated tablature was accepted or replaced the current score\n";
        return false;
    }
    std::cout << "Verified opening Guitar Pro, Power Tab and TablEdit by name and content, MSCZ round-trips and truncated files\n";
    return true;
}

static bool testInlineScoreText()
{
    using namespace android;
    using namespace mu::engraving;
    const auto expect = [](bool value, const char* step) {
        if (!value) {
            std::cerr << "Score text regression: " << step << '\n';
        }
        return value;
    };
    const auto has = [](const ByteArray& bytes, std::string_view needle) {
        return std::string_view(bytes.constChar(), bytes.size()).find(needle) != std::string_view::npos;
    };
    ScoreSession score;
    if (!score.newScore(ScoreTemplate::TrebleClef) || !score.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0)) {
        return false;
    }
    auto* engraving = score.inputState()->cr()->score();
    score.padNote(Pad::NOTE4);
    for (int pitch = 0; pitch < 4; ++pitch) {
        score.enterNote(pitch, false, 0);
    }
    score.endNoteInput();
    const auto selectFirst = [&] { return score.selectTimelineRange({ 0, 0 }, { 0, 0 }); };
    const auto type = [&](const String& text) { return score.updateScoreText(text, text.size(), text.size()); };
    if (!expect(score.beginScoreText(ScoreTextKind::Title) && type(u"New score title"), "title input")) {
        return false;
    }
    score.finishScoreText(true);
    if (!expect(selectFirst() && score.beginScoreText(ScoreTextKind::Staff) && score.scoreTextPosition()
                && score.updateScoreText(u"Poco 🌙", 0, 4), "staff text and UTF-16 selection")) {
        return false;
    }
    score.changeScoreTextFormat(ScoreTextFormat::Bold);
    if (!expect(type(u"Poco 🌙\nPiù mosso"), "multiline staff text")) {
        return false;
    }
    score.finishScoreText(true);
    if (!expect(score.beginScoreText(ScoreTextKind::Edit) && score.scoreTextState()->value == u"Poco 🌙\nPiù mosso",
                "reopen staff text")) {
        return false;
    }
    if (!expect(type(u"Discard this"), "temporary replacement")) {
        return false;
    }
    score.finishScoreText(false);
    if (!expect(has(score.exportMusicXml(), "Più mosso") && !has(score.exportMusicXml(), "Discard this"),
                "cancel direct text edit")) {
        return false;
    }
    const auto staffStyle = score.itemProperty(ItemProperty::TextStyle);
    const int expression = static_cast<int>(TextStyleType::EXPRESSION);
    if (!expect(staffStyle.supported && staffStyle.number != expression
                && !score.itemPropertyChoice(ItemProperty::TextStyle, expression).empty(), "staff text style choices")) {
        return false;
    }
    score.changeItemProperty(ItemProperty::TextStyle, expression - staffStyle.number);
    if (!expect(score.itemProperty(ItemProperty::TextStyle).number == expression, "apply text style to selected staff text")) {
        return false;
    }
    score.undoRedo(true);
    if (!expect(score.itemProperty(ItemProperty::TextStyle).number == staffStyle.number, "undo text style change")) {
        return false;
    }
    if (!expect(selectFirst() && score.beginScoreText(ScoreTextKind::Lyrics) && type(u"Al")
                && score.advanceScoreText(ScoreTextAdvance::Hyphen) && type(u"le")
                && score.advanceScoreText(ScoreTextAdvance::Melisma)
                && score.advanceScoreText(ScoreTextAdvance::VerseDown) && type(u"Verse two"), "lyric entry and navigation")) {
        return false;
    }
    score.finishScoreText(true);
    auto xml = score.exportMusicXml();
    if (!expect(has(xml, "<syllabic>begin</syllabic>") && has(xml, "<syllabic>end</syllabic>")
                && has(xml, "<extend") && has(xml, "Verse two") && has(xml, "font-weight=\"bold\""), "lyrics and rich text export")) {
        return false;
    }
    if (!expect(selectFirst() && score.beginScoreText(ScoreTextKind::Chord) && type(u"Cmaj7")
                && score.advanceScoreText(ScoreTextAdvance::Next) && type(u"Dm7"), "chord entry across notes")) {
        return false;
    }
    score.finishScoreText(true);
    if (!expect(score.addFretDiagram() && score.fretDiagramState()->shapeCount > 0, "lookup shape for selected chord")) {
        return false;
    }
    if (!expect(score.editFretDiagram(FretEdit::Offset, 24) && !score.fretDiagramState()->shapeIndex
                && score.cycleFretShape() && score.fretDiagramState()->shapeIndex, "choose a fretboard shape")) {
        return false;
    }
    score.undoRedo(true);
    if (!expect(score.fretDiagramState() && !score.fretDiagramState()->shapeIndex && score.fretDiagramState()->offset == 24,
                "undo fretboard shape")) {
        return false;
    }
    if (!expect(selectFirst() && score.beginScoreText(ScoreTextKind::Roman) && type(u"V7"), "Roman analysis")) {
        return false;
    }
    score.finishScoreText(true);
    if (!expect(selectFirst() && score.beginScoreText(ScoreTextKind::Nashville) && type(u"4m"), "Nashville numbers")) {
        return false;
    }
    score.finishScoreText(true);
    if (!expect(selectFirst() && score.beginScoreText(ScoreTextKind::FiguredBass) && type(u"6\n4"), "figured bass input")) {
        return false;
    }
    score.finishScoreText(true);
    if (!expect(selectFirst() && score.addFretDiagram() && score.editFretDiagram(FretEdit::Dot, 1, 2, FretDotType::SQUARE)
                && !score.fretDiagramState()->dots.empty() && score.fretDiagramState()->dots.front().type == FretDotType::SQUARE
                && score.editFretDiagram(FretEdit::Marker, 0) && score.editFretDiagram(FretEdit::Barre, 2, 1)
                && score.editFretDiagram(FretEdit::Offset, 1) && score.beginScoreText(ScoreTextKind::Chord)
                && type(u"Cmaj7"), "fretboard diagram editing")) {
        return false;
    }
    score.finishScoreText(true);
    xml = score.exportMusicXml();
    if (!expect(has(xml, "<harmony") && has(xml, "<figured-bass") && has(xml, "<frame"),
                "export harmonies, figured bass and fretboard diagram")) {
        return false;
    }
    if (!expect(selectFirst() && score.runLayoutCommand(LayoutCommand::FretFrame), "fretboard legend")) {
        return false;
    }
    const auto* frame = engraving->selection().element();
    if (!expect(frame && frame->isFBox(), "select the inserted fretboard legend")) {
        return false;
    }
    const auto* legend = toFBox(frame);
    const auto originalOrder = score.fretLegendOrder();
    auto newOrder = originalOrder;
    std::reverse(newOrder.begin(), newOrder.end());
    if (!expect(newOrder.size() >= 2 && score.reorderFretLegend(newOrder) && score.fretLegendOrder() == newOrder,
                "reorder fretboard legend")) {
        return false;
    }
    score.undoRedo(true);
    if (!expect(legend->diagramsOrder() == originalOrder, "undo fretboard legend order")) {
        return false;
    }
    ScoreSession reloaded;
    if (!expect(reloaded.openScore("text-and-harmony.mscz", score.saveScore()) && has(reloaded.exportMusicXml(), "<frame"),
                "MSCZ text and fretboard round-trip")) {
        return false;
    }
    const auto withChords = reloaded.noteEvents();
    const auto midiWithChords = reloaded.exportMidi(true);
    const auto fullPlayback = reloaded.playbackEvents();
    reloaded.setPlaybackChordSymbols(false);
    const auto melody = reloaded.noteEvents();
    if (!expect(!reloaded.playbackChordSymbols() && !melody.empty() && melody.size() < withChords.size()
                && reloaded.playbackEvents()->durationSeconds == fullPlayback->durationSeconds
                && reloaded.playbackEventsForAudioExport()->events.size() == fullPlayback->events.size()
                && reloaded.exportMidi(true) == midiWithChords && !reloaded.hasUnsavedChanges(), "mute chord symbol playback only")) {
        return false;
    }
    reloaded.setPlaybackChordSymbols(true);
    if (!expect(reloaded.noteEvents().size() == withChords.size(), "restore chord symbol playback")) {
        return false;
    }
    const bool writtenPitch = reloaded.concertPitch();
    reloaded.runUtility(ScoreUtility::ToggleConcertPitch);
    if (!expect(reloaded.concertPitch() != writtenPitch, "concert pitch mode")) {
        return false;
    }
    reloaded.undoRedo(true);
    if (!expect(reloaded.concertPitch() == writtenPitch, "undo concert pitch")) {
        return false;
    }
    const auto beforeRealization = reloaded.noteEvents().size();
    reloaded.selectAll();
    reloaded.runUtility(ScoreUtility::RealizeHarmony);
    if (!expect(reloaded.noteEvents().size() > beforeRealization, "realize chord symbols as notes")) {
        return false;
    }
    reloaded.undoRedo(true);
    reloaded.selectAll();
    if (!expect(reloaded.realizeHarmony(true, Voicing::ROOT_ONLY, HDuration::SEGMENT_DURATION), "realize chord symbols with overrides")) {
        return false;
    }
    return true;
}

static bool testPalettes()
{
    using namespace android;
    using namespace mu::engraving;
    using Group = ScorePalettes::Group;
    const auto expect = [](bool value, const char* step) {
        if (!value) {
            std::cerr << "Palette regression: " << step << '\n';
        }
        return value;
    };
    ScorePalettes palettes;
    const auto& master = palettes.groups(true);
    if (!expect(master.size() == 29 && palettes.groups(false).size() == master.size(), "desktop palette families")) {
        return false;
    }
    const auto find = [&](Group::Type group) {
        return *std::find_if(master.begin(), master.end(), [group](const auto& value) { return value->type == group; });
    };
    if (!expect(find(Group::Type::KeySig)->cells.size() == 16 && find(Group::Type::TimeSig)->cells.size() == 19
                && find(Group::Type::Dynamic)->cells.size() > 30, "expanded key, meter and dynamics palettes")) {
        return false;
    }
    if (!smokeLanguage(InterfaceLanguage::Russian, "en")) return false;
    const auto clefs = palettes.search(u"КЛЮЧИ", false);
    const auto treble = palettes.search(u"скрипичный", false);
    setInterfaceLanguage(InterfaceLanguage::English, "en");
    if (!expect(!clefs.empty() && !treble.empty(), "localized group and clef search")) {
        return false;
    }
    const auto symbols = palettes.search(u"gClef", true);
    const auto render = [](const ScorePalettes::Cell& cell, const RectF& bounds) {
        auto provider = std::make_shared<draw::BufferedPaintProvider>();
        draw::Painter painter(provider, "Android palette preview");
        bool painted = ScorePalettes::paint(painter, cell, bounds);
        painter.endDraw();
        return painted ? provider->drawData() : draw::DrawDataPtr();
    };
    const auto countDraws = [](auto&& visit, const draw::DrawData::Item& item) -> size_t {
        size_t count = 0;
        for (const auto& part : item.datas) {
            count += part.paths.size() + part.polygons.size() + part.texts.size() + part.pixmaps.size();
        }
        for (const auto& child : item.chilren) {
            count += visit(visit, child);
        }
        return count;
    };
    const auto fonts = modularity::globalIoc()->resolve<draw::IFontsEngine>("android");
    size_t cellsChecked = 0, iconsChecked = 0;
    for (bool masterPalette : { false, true }) {
        for (const auto& group : palettes.groups(masterPalette)) {
            for (const auto& cell : group->cells) {
                const auto data = render(*cell, RectF(PointF(), group->grid));
                if (!data || !countDraws(countDraws, data->item)) {
                    std::cerr << "Empty palette symbol: " << group->name.toStdString() << " / " << cell->name.toStdString() << '\n';
                    return false;
                }
                if (!expect(cell->paletteMag == group->mag && cell->previewGrid == group->grid, "original group preview context")) {
                    return false;
                }
                if (cell->element->isFingering()) {
                    const String text = toFingering(cell->element.get())->plainText();
                    if (!expect(text.size() == 1 && text[0] != 0, "fingering digits and letters are actual text, not an empty character buffer")) {
                        return false;
                    }
                }
                if (cell->element->isActionIcon()) {
                    const auto* icon = toActionIcon(cell->element.get());
                    const auto glyphs = fonts->renderBitmaps(icon->iconFont(), std::u32string(1, icon->icon()));
                    if (!expect(icon->icon() && glyphs.size() == 1 && !glyphs.front().alpha.empty()
                                && std::any_of(glyphs.front().alpha.constData(), glyphs.front().alpha.constData() + glyphs.front().alpha.size(),
                                               [](auto pixel) { return pixel != 0; }), "original action icon glyph")) {
                        return false;
                    }
                    ++iconsChecked;
                }
                ++cellsChecked;
            }
        }
    }
    if (!expect(!symbols.empty() && render(*symbols.front(), RectF(PointF(), symbols.front()->previewGrid)),
                "preview drawing and SMuFL search")) {
        return false;
    }

    // Empty C-major key signature is visible as a staff in the palette.
    // Dragging it must fall back to the staff rather than an invisible ghost.
    {
        const auto& key = find(Group::Type::KeySig)->cells[14];
        auto provider = std::make_shared<draw::BufferedPaintProvider>();
        draw::Painter painter(provider, "C-major key signature drag ghost");
        const auto bounds = RectF(PointF(), key->previewGrid);
        const bool bare = ScorePalettes::paint(painter, *key, bounds, false);
        const bool withStaff = ScorePalettes::paint(painter, *key, bounds);
        painter.endDraw();
        if (!expect(!bare && withStaff && provider->drawData() && countDraws(countDraws, provider->drawData()->item),
                    "C-major drag ghost falls back to a visible staff")) { return false; }
    }

    // Wide and narrow meter glyphs must use the SAME transform regardless
    // of their individual bounding boxes. Include 16/32, which is possible
    // in a personal palette even though the built-in meter list lacks it.
    const auto meterGroup = find(Group::Type::TimeSig);
    auto tallDigits = std::make_shared<ScorePalettes::Cell>(*meterGroup->cells.front());
    auto wideMeter = Factory::makeTimeSig(gpaletteScore->dummy()->segment());
    wideMeter->setSig(Fraction(16, 32), TimeSigType::NORMAL);
    tallDigits->element = wideMeter;
    tallDigits->laidOut = false;
    const auto nominal = RectF(PointF(), meterGroup->grid);
    const auto narrow = RectF(0., 0., meterGroup->grid.width() / 2., meterGroup->grid.height());
    const auto glyphScales = [&](const ScorePalettes::Cell& cell, const RectF& bounds) {
        std::vector<double> scales;
        const auto data = render(cell, bounds);
        if (data) {
            const auto visit = [&](auto&& self, const draw::DrawData::Item& item) -> void {
                for (const auto& part : item.datas) {
                    if (!part.texts.empty()) { scales.push_back(data->states.at(part.state).transform.m11()); }
                }
                for (const auto& child : item.chilren) { self(self, child); }
            };
            visit(visit, data->item);
        }
        return scales;
    };
    const auto defaultScales = glyphScales(*meterGroup->cells.front(), nominal);
    const auto wideScales = glyphScales(*tallDigits, nominal);
    const auto narrowScales = glyphScales(*tallDigits, narrow);
    const auto sameScale = [](const auto& values, double expected) {
        return !values.empty() && std::all_of(values.begin(), values.end(), [&](double scale) {
            return std::abs(scale - expected) < 1e-6;
        });
    };
    if (!expect(!defaultScales.empty() && sameScale(wideScales, defaultScales.front())
                && sameScale(narrowScales, .5 * defaultScales.front())
                && std::abs(ScorePalettes::previewSpatium(*tallDigits, nominal) - ScorePalettes::paletteSpatium * .8) < 1e-6,
                "2/4 and 16/32 use identical glyph scale; narrow viewport scales uniformly")) {
        return false;
    }
    std::cout << "Verified all " << cellsChecked << " default/master palette previews with " << iconsChecked
              << " original action glyphs and equal 2/4 versus 16/32 magnification\n";

    // Optional visual diagnostic: render every original-sized cell through
    // the same production ScorePalettes::paint() into vector contact sheets.
    if (const char* output = std::getenv("MUSE_PALETTE_CONTACT_SHEETS")) {
        std::filesystem::path dir(output);
        std::filesystem::create_directories(dir);
        std::ofstream index(dir / "index.tsv");
        const auto meterPair = renderSvgDrawing(SizeF(nominal.width() * 2., nominal.height()), false, [&](draw::Painter& painter) {
            ScorePalettes::paint(painter, *meterGroup->cells.front(), nominal);
            ScorePalettes::paint(painter, *tallDigits, nominal.translated(PointF(nominal.width(), 0.)));
            painter.fillRect(RectF(nominal.width() - .5, 0., 1., nominal.height()), draw::Color("#DEE0E4"));
        });
        {
            std::ofstream meterFile(dir / "2-4-vs-16-32.svg", std::ios::binary);
            meterFile.write(meterPair.constChar(), meterPair.size());
            if (!expect(meterFile.good() && !meterPair.empty(), "meter pair visual diagnostic")) { return false; }
        }
        for (bool masterPalette : { false, true }) {
            size_t i = 0;
            for (const auto& group : palettes.groups(masterPalette)) {
                if (group->cells.empty()) { ++i; continue; }
                const auto gridSize = ScorePalettes::previewGrid(group->cells, group->grid);
                const size_t columns = std::max<size_t>(1, size_t(900. / gridSize.width()));
                const size_t rows = (group->cells.size() + columns - 1) / columns;
                const SizeF size(columns * gridSize.width(), rows * gridSize.height());
                const auto svg = renderSvgDrawing(size, false, [&](draw::Painter& painter) {
                    for (size_t c = 0; c < group->cells.size(); ++c) {
                        const RectF rect(c % columns * gridSize.width(), c / columns * gridSize.height(),
                                         gridSize.width(), gridSize.height());
                        ScorePalettes::paint(painter, *group->cells[c], rect);
                        const draw::Color line("#DEE0E4");
                        painter.fillRect(RectF(rect.left(), rect.bottom() - 1., rect.width(), 1.), line);
                        painter.fillRect(RectF(rect.right() - 1., rect.top(), 1., rect.height()), line);
                    }
                });
                const auto file = std::string(masterPalette ? "master-" : "default-") + std::to_string(i++) + ".svg";
                std::ofstream stream(dir / file, std::ios::binary);
                stream.write(svg.constChar(), svg.size());
                if (!expect(stream.good() && !svg.empty(), "visual palette contact sheet")) { return false; }
                index << file << '\t' << group->name.toStdString() << '\t' << group->cells.size()
                      << '\t' << size.width() << '\t' << size.height() << '\n';
            }
        }
    }

    ScoreSession score;
    if (!score.newScore(ScoreTemplate::TrebleClef) || !score.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0)) {
        return false;
    }
    const auto* selected = score.inputState()->cr();
    auto* core = selected ? selected->score() : nullptr;
    score.padNote(Pad::NOTE4);
    score.enterNote(0, false, 0);
    score.enterNote(2, false, 0);
    score.endNoteInput();
    if (!core) {
        return false;
    }
    const auto note = [&] {
        return score.selectItem(0, PointF(0, 0), score.pageSize(0).height(), true);
    };
    if (!expect(!startsPaletteDrag(PointF(2., 1.), false, false)
                && !startsPaletteDrag(PointF(5., 50.), false, false)
                && startsPaletteDrag(PointF(50., 5.), false, false)
                && startsPaletteDrag(PointF(-50., 5.), false, false)
                && startsPaletteDrag(PointF(5., 50.), false, true)
                && startsPaletteDrag(PointF(0., 10.), true, false),
                "touch swipe scrolls, deliberate touch/mouse movement begins placement")) {
        return false;
    }
    // Palette drag loupe previews the exact single-selection hit without selecting or editing.
    // Probe a real note, empty space and invalid page; then drop at the unchanged sample point.
    if (!expect(note() && core->selection().element(), "select note for palette drop preview")) {
        return false;
    }
    const auto sample = core->selection().element()->pageBoundingRect().center();
    const auto* selectedBeforePreview = core->selection().element();
    const auto revisionBeforePreview = score.paintRevision();
    const auto preview = score.itemBoundsAt(0, sample, 14.);
    if (!expect(preview && preview->isValid() && !score.itemBoundsAt(0, PointF(-1000., -1000.), 14.)
                && !score.itemBoundsAt(score.pageCount(), sample, 14.)
                && core->selection().element() == selectedBeforePreview && score.paintRevision() == revisionBeforePreview,
                "palette target preview is read-only and rejects missing targets")
        || !expect(score.selectItem(0, sample, 14.) && core->selection().element()
                   && core->selection().element()->pageBoundingRect() == *preview,
                   "palette drop uses the same target as the loupe")) {
        return false;
    }
    const auto meter = find(Group::Type::TimeSig)->cells[3];
    const auto breath = find(Group::Type::Breath)->cells.front();
    // Real drop preview must use an isolated document, not add a temporary
    // command to the active score. Compare a real engine drop and move between
    // targets, checking source notes, selection, revision and undo state.
    {
        const auto originalXml = score.exportMusicXml();
        const auto originalRevision = score.paintRevision();
        const auto originalSelection = core->selection().element();
        const bool originalUndo = score.canUndo();
        const bool originalRedo = score.canRedo();
        const auto sourceUnchanged = [&] {
            return score.exportMusicXml() == originalXml && score.paintRevision() == originalRevision
                   && core->selection().element() == originalSelection
                   && score.canUndo() == originalUndo && score.canRedo() == originalRedo;
        };
        PaletteDragPreview drag;
        if (!expect(drag.update(score, breath, 0, sample, 14.) && drag.score() && sourceUnchanged(),
                    "isolated breath hover preview renders without source edit")) return false;
        const auto* scratch = drag.score();
        const auto scratchRevision = scratch->paintRevision();
        if (!expect(drag.update(score, breath, 0, sample, 14.) && drag.score() == scratch
                    && scratch->paintRevision() == scratchRevision, "same hit reuses the already engraved preview")) return false;
        ScoreSession committed;
        if (!expect(committed.openScore("palette-preview-reference.mscz", score.saveScore(false))
                    && committed.selectItem(0, sample, 14.) && committed.applyPaletteElement(*breath->element)
                    && committed.exportMusicXml() == scratch->exportMusicXml(),
                    "hover and release produce the same MusicXML engraving")) return false;
        drag.clearTarget();
        if (!expect(!drag.score() && sourceUnchanged(), "moving off score removes transient result")) return false;
        const auto accidental = find(Group::Type::Accidental)->cells.front();
        if (!expect(drag.update(score, accidental, 0, sample, 14.) && drag.score() && sourceUnchanged(),
                    "accidental preview is an actual engine edit in scratch only")) return false;
        // Exercise both the direct symbol and magnified drawing transform for
        // the rejected/free portion of the gesture.
        auto provider = std::make_shared<draw::BufferedPaintProvider>();
        draw::Painter painter(provider, "Palette ghost and lens");
        if (!expect(ScorePalettes::paintDragGhost(painter, *accidental, PointF(90., 100.))
                    && ScorePalettes::paintDragGhost(painter, *accidental, PointF(90., 30.), 2.),
                    "free and magnified ghosts render actual notation")) return false;
        painter.endDraw();
        if (!expect(provider->drawData() && countDraws(countDraws, provider->drawData()->item),
                    "ghosts produce drawing data")) return false;
        drag.reset();
        if (!expect(!drag.score() && sourceUnchanged(), "cancel does not leave preview or change undo")) return false;
        std::cout << "Verified actual snapped palette preview, independent scratch undo, placement and free/magnified glyphs\n";
    }

    const auto grace = find(Group::Type::GraceNote)->cells.front();
    const auto bend = find(Group::Type::Guitar);
    const auto bendCell = std::find_if(bend->cells.begin(), bend->cells.end(), [](const auto& cell) { return cell->name == u"standard bend"; });
    if (!expect(note() && score.applyPaletteElement(*meter->element) && note() && score.applyPaletteElement(*breath->element)
                && note() && score.applyPaletteElement(*grace->element), "apply and lay out meter, breath and grace note")) {
        return false;
    }
    if (!expect(bendCell != bend->cells.end() && note() && score.applyPaletteElement(*(*bendCell)->element), "apply a guitar bend")) {
        return false;
    }
    if (!expect(palettes.add(meter) && palettes.add(breath) && palettes.add(grace) && palettes.add(symbols.front()),
                "add entries to a custom palette")) {
        return false;
    }
    ScorePalettes reloaded;
    if (!expect(reloaded.read(palettes.write()) && reloaded.personal().cells.size() == 4
                && reloaded.personal().cells[2]->element->isActionIcon()
                && reloaded.personal().cells[0]->drawStaff == meter->drawStaff
                && std::abs(reloaded.personal().cells[0]->mag * reloaded.personal().cells[0]->paletteMag - meter->mag * meter->paletteMag) < 1e-6
                && toActionIcon(reloaded.personal().cells[2]->element.get())->icon() != 0, "desktop-format MPAL round-trip including preview metrics")) {
        return false;
    }
    return expect(reloaded.remove(1) && reloaded.personal().cells.size() == 3, "remove a custom palette entry");
}

static bool expectAndroidFeature(bool passed, const char* feature)
{
    if (!passed) {
        std::cerr << "Android feature failed: " << feature << '\n';
    }
    return passed;
}

static bool testAndroidPreferencesAndExtensions()
{
    using namespace android;
    auto directory = (std::filesystem::temp_directory_path() / "musescore-prefs-XXXXXX").string();
    if (!mkdtemp(directory.data())) {
        return expectAndroidFeature(false, "create a temporary preferences directory");
    }
    const auto path = std::filesystem::path(directory) / "interface.cfg";
    std::ofstream(path) << "1 115 0\n";
    const auto first = loadInterfacePreferences(path);
    std::ofstream(path) << "2 100 1 0\n";
    const auto second = loadInterfacePreferences(path);
    std::ofstream(path) << "3 95 0 7 2 1 1 0 0\n";
    const auto third = loadInterfacePreferences(path);
    std::ofstream(path) << "4 100 1 5 0 0 0 1 1 0 99 0 0 -1 10\n";
    const auto invalid = loadInterfacePreferences(path);
    std::ofstream(path) << "4 100 1 5 0 1 1 0 1 0 3 125 6 160 60\n";
    const auto legacy = loadInterfacePreferences(path);
    std::ofstream(path) << "5 100 1 5 0 1 0 1 0 3 125 6 160 60 0 0 16777216 -1 2 0 99 0\n";
    const auto invalidFill = loadInterfacePreferences(path);
    auto changed = second;
    changed.startWithNewScore = true;
    changed.disableAnimations = true;
    changed.outlineWindowDrag = true;
    changed.compactToolbars = false;
    changed.effectMode=2;
    changed.roundScorePages=false;
    changed.accent = 2;
    changed.defaultZoom = 130;
    changed.zoomPrecision = 9;
    changed.previewMs = 500;
    changed.recoverySeconds = 120;
    changed.language = InterfaceLanguage::Russian;
    changed.theme = InterfaceTheme::Dark;
    changed.invertScore = true;
    changed.onlyInvertInDarkTheme = true;
    changed.paper = { 0xF4F2EA, 4, true, "wallpaper-Ab1Cd2" };
    changed.snapToGrid = true; changed.horizontalGrid = 4; changed.verticalGrid = 8;
    changed.fill(true) = { 0x123456, 6, true };
    auto light = changed;
    light.theme = InterfaceTheme::Light;
    auto always = light;
    always.onlyInvertInDarkTheme = false;
    changed.auditionNotes = false;
    changed.followPlayback = false;
    static_assert(interfaceDensity(3., 0) == 1. && interfaceDensity(2.5, 20) == .5);
    const bool saved = saveInterfacePreferences(path, changed) && loadInterfacePreferences(path) == changed;
    // v13 adds visual page corner rounding; v12 defaults to rounded.
    std::ifstream v13(path);
    std::string legacyV12;
    std::getline(v13,legacyV12);
    legacyV12.replace(0,2,"12");
    legacyV12.erase(legacyV12.rfind(' '));
    std::ofstream(path)<<legacyV12<<'\n';
    auto v12Expected=changed;
    v12Expected.roundScorePages=true;
    const bool pageRoundingMigration=loadInterfacePreferences(path)==v12Expected;
    // v12 adds global effect mode; older configurations default to Novice.
    std::string legacyV11=legacyV12;
    legacyV11.replace(0,2,"11");
    legacyV11.erase(legacyV11.rfind(' '));
    std::ofstream(path)<<legacyV11<<'\n';
    auto v11Expected=v12Expected;
    v11Expected.effectMode=0;
    const bool effectMigration=loadInterfacePreferences(path)==v11Expected;
    std::string legacyV10=legacyV11;
    legacyV10.replace(0,2,"10");
    legacyV10.erase(legacyV10.rfind(' '));
    std::ofstream(path)<<legacyV10<<'\n';
    auto v10Expected=v11Expected;
    v10Expected.compactToolbars=true;
    const bool toolbarMigration=loadInterfacePreferences(path)==v10Expected;
    std::string legacyV9=legacyV10;
    legacyV9.replace(0,2,"9");
    legacyV9.erase(legacyV9.rfind(' '));
    std::ofstream(path)<<legacyV9<<'\n';
    auto v9Expected=v10Expected;
    v9Expected.outlineWindowDrag=false;
    const bool legacyMotion=loadInterfacePreferences(path)==v9Expected;
    auto legacyV8=legacyV9;
    legacyV8[0]='8';
    legacyV8.erase(legacyV8.rfind(' '));
    std::ofstream(path)<<legacyV8<<'\n';
    auto v8Expected=v9Expected;
    v8Expected.disableAnimations=false;
    const bool motionMigration=pageRoundingMigration && first.roundScorePages && second.roundScorePages && effectMigration && first.effectMode==0 && toolbarMigration && legacyMotion && first.compactToolbars && second.compactToolbars && loadInterfacePreferences(path)==v8Expected
        && !first.disableAnimations && !second.outlineWindowDrag
        && saveInterfacePreferences(path,changed) && loadInterfacePreferences(path)==changed;
    auto disabledGrid = changed;
    disabledGrid.snapToGrid = false;
    const bool gridPreferences = first.snapToGrid && second.snapToGrid
        && loadInterfacePreferences(path.parent_path() / "absent.cfg").snapToGrid
        && saveInterfacePreferences(path, disabledGrid) && loadInterfacePreferences(path) == disabledGrid;
    auto invalidCustom = changed;
    invalidCustom.paper.customWallpaper = "../outside";
    const bool safeWallpaper = saveInterfacePreferences(path, invalidCustom)
                               && loadInterfacePreferences(path).paper.customWallpaper.empty()
                               && validWallpaperName(changed.paper.customWallpaper)
                               && !validWallpaperName("wallpaper-../abc");
    for (const int percent : { 0, 20, 75, 120 }) {
        changed.scale = percent;
        if (!expectAndroidFeature(saveInterfacePreferences(path, changed) && loadInterfacePreferences(path) == changed,
                                  "persist desktop pixel mode and manual scale")) {
            return false;
        }
    }
    std::error_code error;
    std::filesystem::remove_all(directory, error);
    if (!smokeLanguage(changed.language, "en")) return false;
    const bool translated = uiText(u"Preferences") == u"Настройки" && uiText(u"Example Score") == u"Example Score";
    const bool historyInitial = ScoreSession().historyLabel(0) == u"Исходное состояние";
    const bool russianAutonyms = interfaceLanguageDisplayName(InterfaceLanguage::English) == u"English"
        && interfaceLanguageDisplayName(InterfaceLanguage::Russian) == u"Русский"
        && interfaceLanguageDisplayName(InterfaceLanguage::System) == uiText(u"System default");
    setInterfaceLanguage(InterfaceLanguage::English, "ru");
    const auto extension = readScoreExtension("MuseScore Android Extension 1\r\nSpell pitches\r\nspell-pitches\r\n");
    return expectAndroidFeature(motionMigration, "v8/v9 migration; v10 persists animation and outline preferences")
           && expectAndroidFeature(first.scale == 115 && !first.windowGestures && first.splashSeconds == 5, "read v1 interface preferences")
           && expectAndroidFeature(second.scale == 100 && second.windowGestures && second.splashSeconds == 0, "read v2 interface preferences")
           && expectAndroidFeature(third.language == InterfaceLanguage::Russian && third.theme == InterfaceTheme::Dark
                                   && third.defaultZoom == 100 && third.recoverySeconds == 30, "upgrade v3 interface preferences")
           && expectAndroidFeature(invalid.accent == defaultAccent && invalid.defaultZoom == 100 && invalid.zoomPrecision == 6
                                   && invalid.previewMs == 230 && invalid.recoverySeconds == 30, "reject invalid preference values")
           && expectAndroidFeature(legacy.paper.rgb == warmPaper && !legacy.auditionNotes && legacy.defaultZoom == 125
                                   && legacy.followPlayback && legacy.recoverySeconds == 60, "preserve warm paper and v4 fields")
           && expectAndroidFeature(invalidFill.paper.rgb == defaultPaper && !invalidFill.paper.useImage
                                   && invalidFill.paper.wallpaper == 0 && invalidFill.backgrounds[0].wallpaper == 7, "validate wallpaper and RGB")
           && expectAndroidFeature(changed.shouldInvertScore() && !light.shouldInvertScore() && always.shouldInvertScore()
                                   && !second.shouldInvertScore(), "follow desktop score inversion rules")
           && expectAndroidFeature(changed.fill(true).color() == draw::Color("#123456")
                                   && light.fill(true).color() == draw::Color("#BCC1CC"), "keep separate theme backgrounds")
           && expectAndroidFeature(saved && safeWallpaper, "persist preferences and reject unsafe wallpaper paths")
           && expectAndroidFeature(gridPreferences, "grid defaults enabled and explicit off persists")
           && expectAndroidFeature(translated, "switch locale and fall back")
           && expectAndroidFeature(historyInitial && ScoreSession().historyLabel(0) == u"Initial state", "initial history state follows locale")
           && expectAndroidFeature(russianAutonyms && interfaceLanguageDisplayName(InterfaceLanguage::English) == u"English"
                                   && interfaceLanguageDisplayName(InterfaceLanguage::Russian) == u"Русский", "language picker uses autonyms")
           && expectAndroidFeature(uiText(u"Preferences") == u"Preferences", "explicit language overrides device language")
           && expectAndroidFeature(interfaceColor(draw::Color("#FAFAFA"), InterfaceTheme::Dark).red() < 60, "dark canvas color")
           && expectAndroidFeature(interfaceColor(draw::Color("#111132"), InterfaceTheme::HighContrast).red() == 0, "high contrast ink")
           && expectAndroidFeature(extension && extension->name == u"Spell pitches" && extension->utility == ScoreUtility::SpellPitches,
                                   "read a supported score extension")
           && expectAndroidFeature(!readScoreExtension("MuseScore Android Extension 1\nInvalid\nexec\n"), "reject unknown extension commands")
           && expectAndroidFeature(!readScoreExtension("MuseScore Android Extension 1\nValid\nspell-pitches\nexec\n"), "reject extra extension input");
}

static bool testMusicBraille()
{
    using namespace android;
    using namespace mu::engraving;
    const auto quarter = decodeBrailleMusic(brailleDots("1456"), false);
    const auto sixtyFourth = decodeBrailleMusic(brailleDots("1456"), true);
    const auto rest = decodeBrailleMusic(brailleDots("1236"), false);
    if (!expectAndroidFeature(quarter && quarter->step == 0 && quarter->duration == Pad::NOTE4
                              && sixtyFourth && sixtyFourth->duration == Pad::NOTE64 && rest && rest->step < 0
                              && rest->duration == Pad::NOTE4 && !decodeBrailleMusic(0, false), "decode Music Braille notes and rests")) {
        return false;
    }
    ScoreSession score;
    if (!score.newScore(ScoreTemplate::TrebleClef) || !score.startNoteInput(NoteEntryMethod::BY_NOTE_NAME, 0)) {
        return false;
    }
    score.padNote(quarter->duration);
    score.enterNote(quarter->step, false, 0);
    score.endNoteInput();
    if (!score.selectItem(0, PointF(0, 0), score.pageSize(0).height(), true)) {
        return false;
    }
    const auto braille = score.selectedBraille();
    return expectAndroidFeature(!braille.empty() && braille[braille.size() - 1] == brailleCharacter(brailleDots("1456")),
                                "read the entered score note as Music Braille");
}

static bool testEastAsianFallback(const std::string& collection)
{
    using namespace android;
    const auto fonts = std::static_pointer_cast<draw::FontsEngine>(
        modularity::globalIoc()->resolve<draw::IFontsEngine>("android"));
    draw::Font text(u"FreeSans", draw::Font::Type::Text);
    text.setPixelSize(16);
    constexpr char32_t sample[] { U'谱', U'あ', U'악', U'𠮷' };
    for (char32_t character : sample) {
        if (!expectAndroidFeature(!fonts->inFont(text, character), "test character requires font fallback")) {
            return false;
        }
    }
    int matches = 0;
    fonts->setSystemFontResolver([&](char32_t character, bool, bool) -> draw::FontsEngine::SystemFont {
        for (char32_t candidate : sample) {
            if (candidate == character) {
                ++matches;
                return { collection, character == U'악' ? 1 : character == U'谱' ? 2 : 0 };
            }
        }
        return {};
    });
    const bool drawn = [&] {
        for (char32_t character : sample) {
            const std::u32string value(1, character);
            const auto bitmaps = fonts->renderBitmaps(text, value);
            const auto paths = fonts->renderOutlines(text, value);
            if (!expectAndroidFeature(fonts->inFont(text, character) && fonts->horizontalAdvance(text, character) > 0.
                                      && bitmaps.size() == 1 && !bitmaps.front().alpha.empty()
                                      && paths.size() == 1 && paths.front().path.elementCount() > 10,
                                      "system glyph has metrics, a bitmap and a non-placeholder outline")) {
                return false;
            }
        }
        const auto mixed = fonts->renderOutlines(text, U"A谱あ악𠮷B");
        if (!expectAndroidFeature(mixed.size() == 6 && mixed.back().position.x() > mixed[1].position.x()
                                  && matches == 4, "mixed font runs retain glyph order and reuse the matched font")) {
            return false;
        }

        ScoreSession score;
        const size_t instrument = 0;
        ScoreMetadata metadata;
        metadata.title = u"曲谱 あ 악 𠮷";
        if (!score.newScoreFromInstruments({ &instrument, 1 }, { .measures = 4 }, metadata)) {
            return false;
        }
        const auto svg = renderSvgPage(score, 0, false);
        const auto pdf = renderPdfPage(score, 0);
        ScoreSession reopened;
        return expectAndroidFeature(reopened.openScore("cjk.mscz", score.saveScore()) && reopened.metadata() == metadata
                                    && !svg.empty() && !pdf.commands.empty() && !pdf.needsRaster, "CJK score persists and exports as vectors");
    }();
    fonts->setSystemFontResolver({});
    return drawn;
}

static bool testEmbeddedSvg()
{
    using namespace android;
    using namespace mu::engraving;
    constexpr std::string_view svg = R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 96 60">
        <g transform="translate(5, 4)">
            <path fill="#993366" fill-opacity="0.5" fill-rule="evenodd"
                  d="M0 0h72v42H0z M12 8h30v20H12z"/>
            <path fill="none" stroke="#1eaf70" stroke-width="2" stroke-dasharray="3 1 2"
                  d="M0 40 C24 24 48 55 72 38"/>
        </g>
    </svg>)svg";
    constexpr std::string_view malformed = "<svg><rect></svg>";
    const auto image = ByteArray::fromRawData(svg.data(), svg.size());
    z_stream compressor {};
    if (deflateInit2(&compressor, Z_DEFAULT_COMPRESSION, Z_DEFLATED, 16 + MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
        return false;
    }
    ByteArray compressed(compressBound(image.size()) + 32);
    compressor.next_in = const_cast<Bytef*>(image.constData());
    compressor.avail_in = static_cast<uInt>(image.size());
    compressor.next_out = compressed.data();
    compressor.avail_out = static_cast<uInt>(compressed.size());
    const bool gzipOk = deflate(&compressor, Z_FINISH) == Z_STREAM_END;
    compressed.resize(compressor.total_out);
    deflateEnd(&compressor);
    if (!expectAndroidFeature(gzipOk
                              && draw::SvgRenderer(image).defaultSize() == SizeF(96., 60.)
                              && draw::SvgRenderer(compressed).defaultSize() == SizeF(96., 60.)
                              && draw::SvgRenderer(ByteArray::fromRawData(malformed.data(), malformed.size())).defaultSize() == SizeF(),
                              "validate SVG viewport, SVGZ and malformed XML")) {
        return false;
    }
    if (!expectAndroidFeature(imageStore.add("known.svg", ByteArray("abc", 3))->hashName()
                              == "a448017aaf21d8525fc10ae87aa6729d.svg", "match desktop image hashes")) {
        return false;
    }
    const auto svgName = imageStore.add("figure.svg", image)->hashName();
    const auto svgzName = imageStore.add("figure.svgz", compressed)->hashName();

    ScoreSession seed;
    const size_t instrument = 0;
    ScoreMetadata metadata;
    metadata.title = u"Embedded SVG test";
    if (!seed.newScoreFromInstruments({ &instrument, 1 }, { .measures = 4 }, metadata)) {
        return false;
    }
    auto source = seed.saveScore();
    io::Buffer original(&source);
    MscReader::Params readParams;
    readParams.device = &original;
    MscReader reader(readParams);
    if (!reader.open()) {
        return false;
    }
    const auto scoreXml = reader.readScoreFile();
    const auto style = reader.readStyleFile();
    std::string withImage(scoreXml.constChar(), scoreXml.size());
    const auto frameEnd = withImage.find("</VBox>");
    if (!expectAndroidFeature(frameEnd != std::string::npos, "find the title frame for the SVG fixture")) {
        return false;
    }
    for (const auto& name : { svgName, svgzName }) {
        withImage.insert(frameEnd, "<Image><path>" + name + R"(</path><size w="9" h="5.625"/></Image>)");
    }
    ByteArray archive;
    io::Buffer output(&archive);
    MscWriter::Params writeParams;
    writeParams.device = &output;
    writeParams.mainFileName = u"figure.mscx";
    MscWriter writer(writeParams);
    if (!writer.open()) {
        return false;
    }
    writer.writeStyleFile(style);
    writer.writeScoreFile(ByteArray(reinterpret_cast<const uint8_t*>(withImage.data()), withImage.size()));
    writer.addImageFile(String::fromStdString(svgName), image);
    writer.addImageFile(String::fromStdString(svgzName), compressed);
    writer.close();
    if (writer.hasError()) {
        return false;
    }

    ScoreSession score;
    if (!expectAndroidFeature(bool(score.openScore("figure.mscz", archive)), "open embedded SVG and SVGZ from an MSCZ archive")) {
        return false;
    }
    const auto exported = renderSvgPage(score, 0, false);
    const std::string_view vector(exported.constChar(), exported.size());
    const auto pdf = renderPdfPage(score, 0);
    if (!expectAndroidFeature(vector.find("fill=\"rgb(153,51,102)\"") != std::string_view::npos
                              && vector.find("fill-rule=\"evenodd\"") != std::string_view::npos
                              && vector.find("stroke=\"rgb(30,175,112)\"") != std::string_view::npos
                              && vector.find("stroke-dasharray=") != std::string_view::npos
                              && pdf.commands.find("0.6000 0.2000 0.4000 rg") != std::string::npos
                              && !pdf.needsRaster, "retain SVG fill, stroke and paths in SVG and PDF export")) {
        return false;
    }

    metadata.title = u"Saved embedded SVG";
    if (!score.setMetadata(metadata)) {
        return false;
    }
    if (!score.selectTimelineRange({ 1, 0 }, { 1, 0 })) {
        return false;
    }
    auto selection = score.saveSelection();
    io::Buffer fragmentBuffer(&selection);
    readParams.device = &fragmentBuffer;
    MscReader fragment(readParams);
    if (!expectAndroidFeature(fragment.open() && fragment.imageFileNames().empty(), "exclude images outside the saved selection")) {
        return false;
    }
    auto saved = score.saveScore();
    io::Buffer savedBuffer(&saved);
    readParams.device = &savedBuffer;
    MscReader reopened(readParams);
    if (!reopened.open()) {
        return false;
    }
    const auto images = reopened.imageFileNames();
    return expectAndroidFeature(images.size() == 2 && reopened.readImageFile(String::fromStdString(svgName)) == image
                                && reopened.readImageFile(String::fromStdString(svgzName)) == compressed,
                                "preserve the original SVG and SVGZ when saving an edited score");
}

static bool testPageExportRange()
{
    using android::parseExportPageRange;
    if (!expectAndroidFeature(parseExportPageRange(u" 7, 1, 3–5, 4-6 , 7 ", 7) == std::vector<size_t> { 0, 2, 3, 4, 5, 6 }
                              && parseExportPageRange(u"2", 2) == std::vector<size_t> { 1 }
                              && parseExportPageRange(u"18—20", 20) == std::vector<size_t> { 17, 18, 19 },
                              "select individual pages and merge overlapping ranges in score order")) {
        return false;
    }
    for (const auto invalid : { u"", u"0", u"8", u"4-3", u"2,", u",2", u"1,,2", u"1 2", u"3-", u"1-9", u"1;3", u"99999999999999999999999999" }) {
        if (!expectAndroidFeature(!parseExportPageRange(invalid, 7), "reject malformed or out-of-range export pages")) {
            return false;
        }
    }
    return expectAndroidFeature(!parseExportPageRange(u"1", 0), "reject a page selection when there are no pages");
}

int main(int argc, char** argv)
{
    const bool testTablature = argc == 4 && std::string_view(argv[2]) == "--tablature";
    const bool testCjk = argc == 4 && std::string_view(argv[2]) == "--cjk-font";
    const bool testForms = argc == 3 && std::string_view(argv[2]) == "--form-controls";
    const bool testTouchTab = argc == 3 && std::string_view(argv[2]) == "--touch-tab";
    if (argc != 2 && argc != 3 && !testTablature && !testCjk) {
        std::cerr << "Usage: android_score_smoke ASSETS [SCORE | --tablature SRC/IMPORTEXPORT | --cjk-font NOTO_SANS_CJK_TTC | --form-controls | --touch-tab]\n";
        return 2;
    }
    const std::filesystem::path assets(argv[1]);
    smokeAssets = assets;
    const Ret initialized = android::initializeEngraving([&](const std::string& path) { return readFile(assets / path); }, ".");
    if (!initialized) {
        std::cerr << initialized.text() << '\n';
        return 1;
    }
    if (testTablature) {
        return testTablatureImport(argv[3]) ? 0 : 1;
    }
    if (testCjk) {
        return testEastAsianFallback(argv[3]) ? 0 : 1;
    }
    if (testTouchTab) return testTouchTabFret() ? 0 : 1;
    if (testForms) {
        return testUnifiedFormControls() && testLayoutDialogs() && testLayoutDialogScrolling()
               && testDesktopStaffSetupParity() && testDesktopStyleParity() ? 0 : 1;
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
    const auto reopenedNotes = roundTrip.noteEvents();
    if (!reopened || roundTrip.needsFormatUpgrade() || reopenedNotes.size() != notes.size() || pitches(reopenedNotes) != pitches(notes)
        || roundTrip.measureCount() != score.measureCount() || roundTrip.partNames() != score.partNames()
        || roundTrip.metadata() != score.metadata()) {
        std::cerr << "MSCZ save and reload failed. Bytes " << saved.size() << ", return code " << reopened.code()
                  << ", original events " << notes.size() << ", reopened events " << reopenedNotes.size() << '\n';
        return 1;
    }
    if (!testDocumentGuard() || !testMeasureAndStaffProperties() || !testNoteEntry() || !testRhythmAndStructure() || !testMidiEntryAndAudition() || !testClipboardAndColorNotes() || !testCourtesyAccidentals() || !testSelectionAndEditHistory() || !testScoreDragGrid() || !testScoreSetup() || !testInstrumentAndPartSetup()
        || !testProjectMetadata() || !testLayoutEditing() || !testLinkedParts()
        || !testPlaybackCursorAndExchange() || !testFormattingIndicators() || !testIrregularMeasureMarks() || !testScoreLayoutModes() || !testTextStyles() || !testDrumsetEditing()
        || !testElementInspector() || !testSpecializedInspector() || !testInlineScoreText() || !testPalettes()
        || !testAndroidPreferencesAndExtensions() || !testMusicBraille() || !testEmbeddedSvg() || !testPageExportRange()) {
        return 1;
    }
    std::cout << "Verified note entry, rest, accidental, undo, redo, palette edits and MusicXML round-trip\n";
    std::cout << score.title().toStdString() << " | " << score.pageCount() << " pages | " << notes.size() << " MIDI note events\n";
}

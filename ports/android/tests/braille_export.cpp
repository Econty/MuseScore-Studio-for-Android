// SPDX-License-Identifier: GPL-3.0-only
#include <filesystem>
#include <fstream>
#include <iostream>
#include "score_session.h"

using namespace muse;
using namespace muse::android;

static ByteArray readFile(const std::filesystem::path& path)
{
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    const auto size = input.tellg();
    if (size <= 0) return {};
    ByteArray bytes(static_cast<size_t>(size));
    input.seekg(0);
    input.read(reinterpret_cast<char*>(bytes.data()), size);
    return input ? bytes : ByteArray();
}

int main(int argc, char** argv)
{
    if (argc != 2 && argc != 3) return 2;
    const auto assets = std::filesystem::path(argv[1]);
    if (!initializeEngraving([&](const std::string& path) { return readFile(assets / path); }, ".")) return 3;
    // Original synthetic fixture: quarter C4, chord F4-A4, eighth rest, etc.
    constexpr auto xml = R"(<?xml version="1.0" encoding="UTF-8"?>
<score-partwise version="4.0">
<part-list><score-part id="P1"><part-name>Flute</part-name></score-part></part-list>
<part id="P1"><measure number="1"><attributes><divisions>4</divisions><key><fifths>1</fifths></key><time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes>
<note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><voice>1</voice><type>quarter</type></note>
<note><pitch><step>F</step><alter>0</alter><octave>4</octave></pitch><duration>4</duration><voice>1</voice><type>quarter</type><accidental>natural</accidental></note>
<note><chord/><pitch><step>A</step><octave>4</octave></pitch><duration>4</duration><voice>1</voice><type>quarter</type></note>
<note><rest/><duration>2</duration><voice>1</voice><type>eighth</type></note>
<note><pitch><step>G</step><octave>4</octave></pitch><duration>6</duration><voice>1</voice><type>quarter</type><dot/></note>
<backup><duration>16</duration></backup><note><pitch><step>D</step><octave>4</octave></pitch><duration>16</duration><voice>2</voice><type>whole</type></note>
</measure><measure number="2"><note><rest measure="yes"/><duration>16</duration><voice>1</voice></note><barline location="right"><bar-style>light-heavy</bar-style></barline></measure></part>
</score-partwise>)";
    ScoreSession session;
    if (!session.openScore("braille-test.musicxml", ByteArray::fromRawData(xml, std::char_traits<char>::length(xml)))) return 4;
    session.selectAll();
    const bool selection = session.hasSelection();
    const auto before = session.exportMusicXml();
    const auto notes = session.noteEvents();
    const auto dirty = session.hasUnsavedChanges();
    const auto out = session.exportBraille();
    if (out.empty() || out != session.exportBraille() || before != session.exportMusicXml()
        || notes.size() != session.noteEvents().size() || dirty != session.hasUnsavedChanges() || !selection || selection != session.hasSelection()) return 5;
    const std::string ascii(reinterpret_cast<const char*>(out.constData()), out.size());
    std::cout << ascii;
    if (ascii.find("#d4") == std::string::npos || ascii.find("?") == std::string::npos ||
        ascii.find("x") == std::string::npos || ascii.find("<K") == std::string::npos || ascii.find("<>") == std::string::npos) return 6;
    if (argc == 3) {
        const auto dest = std::filesystem::path(argv[2]);
        std::ofstream(dest / "synthetic.musicxml") << xml;
        std::ofstream(dest / "port.brf", std::ios::binary).write(ascii.data(), ascii.size());
    }
    return 0;
}

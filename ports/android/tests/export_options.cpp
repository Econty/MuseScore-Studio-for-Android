// SPDX-License-Identifier: GPL-3.0-only
#include "../app/score_session.h"
#include "../app/page_export.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <iostream>
#include <unistd.h>
using namespace muse;
using namespace muse::android;
int main(int argc, char** argv)
{
    assert(argc == 2);
    const auto assets = std::filesystem::path(argv[1]);
    const auto initialized = initializeEngraving([&](const std::string& path) {
        std::ifstream file(assets / path, std::ios::binary);
        const std::string bytes((std::istreambuf_iterator<char>(file)), {});
        return ByteArray(bytes.data(), bytes.size());
    }, ".");
    assert(initialized);
    // Synthetic two-measure notation with a manual page break.
    constexpr auto xml = R"xml(<?xml version="1.0" encoding="UTF-8"?>
<score-partwise version="4.0"><part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>
<part id="P1"><measure number="1"><attributes><divisions>1</divisions><key><fifths>0</fifths></key><time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes><note><pitch><step>C</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note></measure>
<measure number="2"><print new-page="yes"/><note><pitch><step>G</step><octave>4</octave></pitch><duration>4</duration><type>whole</type></note></measure></part></score-partwise>)xml";
    ScoreSession score;
    assert(score.openScore("export-options.musicxml", ByteArray(xml, std::char_traits<char>::length(xml))));
    const auto text = [](const ByteArray& bytes) { return std::string(bytes.constChar(), bytes.size()); };
    const auto all = text(score.exportMusicXml(false, MusicXmlExportLayout::AllLayout));
    const auto breaks = text(score.exportMusicXml(false, MusicXmlExportLayout::AllBreaks));
    const auto manual = text(score.exportMusicXml(false, MusicXmlExportLayout::ManualBreaks));
    const auto none = text(score.exportMusicXml(false, MusicXmlExportLayout::None));
    assert(!all.empty() && !breaks.empty() && !manual.empty() && !none.empty());
    assert(all.find("<defaults>") != std::string::npos && none.find("<defaults>") == std::string::npos);
    assert(breaks.find("new-page=\"yes\"") != std::string::npos && manual.find("new-page=\"yes\"") != std::string::npos);
    assert(none.find("new-page=\"yes\"") == std::string::npos && none.find("new-system=\"yes\"") == std::string::npos);
    assert(text(score.exportMusicXml()).find("<defaults>") != std::string::npos);
    const auto layout = text(score.exportMei(true, true));
    const auto clean = text(score.exportMei(false, false));
    assert(layout.find("<pb") != std::string::npos && clean.find("<pb") == std::string::npos);
    assert(layout.find("mscore-") != std::string::npos && clean.find("mscore-") == std::string::npos);
    assert(!score.exportMusicXml(true).empty() && !score.exportMidi(true).empty());
    const auto pdf = renderPdfPage(score, 0, false, false);
    const auto transparent = renderPdfPage(score, 0, true, true);
    assert(!pdf.commands.empty() && !transparent.commands.empty() && pdf.commands != transparent.commands);
    RasterPage raster { Size(2, 1), { 255, 0, 0, 128, 0, 255, 0, 255 } };
    grayscaleRaster(raster);
    assert(raster.rgba == std::vector<uint8_t>({ 76, 76, 76, 128, 150, 150, 150, 255 }));
    const auto png = encodePng(raster, 600);
    assert(!png.empty());
    char temp[] = "/tmp/muse-export-test-XXXXXX";
    const int fd = mkstemp(temp);
    assert(fd >= 0);
    PdfWriter writer(fd);
    assert(writer.addPage({192., 96.}, PdfPage{"", {}, true}, &raster) && writer.finish());
    close(fd);
    std::ifstream pdfBytes(temp, std::ios::binary);
    const std::string contents((std::istreambuf_iterator<char>(pdfBytes)), {});
    unlink(temp);
    assert(contents.find("/SMask") != std::string::npos && contents.find("/DeviceGray") != std::string::npos);
    std::cout << "MusicXML layout modes, MEI breaks/IDs, compressed XML/MIDI, PDF transparency and grayscale PNG/PDF raster verified.\n";
}

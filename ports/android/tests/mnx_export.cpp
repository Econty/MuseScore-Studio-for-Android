// SPDX-License-Identifier: GPL-3.0-only
#include "../app/score_session.h"
#include <nlohmann/json.hpp>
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
<part id="P1"><measure number="1"><attributes><divisions>2</divisions><key><fifths>0</fifths></key><time><beats>4</beats><beat-type>4</beat-type></time><clef><sign>G</sign><line>2</line></clef></attributes><note><pitch><step>C</step><octave>4</octave></pitch><duration>1</duration><type>eighth</type><beam number="1">begin</beam></note><note><pitch><step>D</step><octave>4</octave></pitch><duration>1</duration><type>eighth</type><beam number="1">end</beam></note><note><pitch><step>E</step><octave>4</octave></pitch><duration>2</duration><type>quarter</type></note><note><rest><display-step>A</display-step><display-octave>4</display-octave></rest><duration>4</duration><type>half</type></note></measure>
<measure number="2"><print new-page="yes"/><note><pitch><step>G</step><octave>4</octave></pitch><duration>8</duration><type>whole</type></note></measure></part></score-partwise>)xml";
    ScoreSession score;
    assert(score.openScore("export-options.musicxml", ByteArray(xml, std::char_traits<char>::length(xml))));
    const auto text = [](const ByteArray& bytes) { return std::string(bytes.constChar(), bytes.size()); };
    const auto compact = text(score.exportMnx(false, false, -1));
    const auto standard = text(score.exportMnx(true, false, 4));
    assert(!compact.empty() && !standard.empty());
    const auto parsed = nlohmann::json::parse(compact);
    const auto expanded = nlohmann::json::parse(standard);
    assert(parsed.is_object() && parsed.contains("global") && parsed.contains("parts"));
    assert(parsed["parts"].is_array() && parsed["parts"].size() == 1);
    assert(parsed["parts"][0]["measures"].size() == 2);
    assert(expanded["parts"][0]["measures"].size() == 2);
    assert(compact.find('\n') == std::string::npos && standard.find('\n') != std::string::npos);
    assert(!parsed["parts"][0]["measures"][0].contains("beams"));
    assert(expanded["mnx"]["support"]["useBeams"] == true);
    assert(expanded["parts"][0]["measures"][0].contains("beams"));
    const auto restPositions = nlohmann::json::parse(text(score.exportMnx(false, true, 0)));
    const auto& originalEvents = parsed["parts"][0]["measures"][0]["sequences"][0]["content"];
    const auto& positionedEvents = restPositions["parts"][0]["measures"][0]["sequences"][0]["content"];
    const auto rest = [](const auto& events) {
        for (const auto& event : events) if (event.contains("rest")) return event["rest"];
        return nlohmann::json(nullptr);
    };
    assert(!rest(originalEvents).is_null());
    assert(!rest(originalEvents).contains("staffPosition"));
    assert(rest(positionedEvents).contains("staffPosition"));
    std::cout << "MNX original writer generated valid JSON, two measures and optional settings.\n";
}

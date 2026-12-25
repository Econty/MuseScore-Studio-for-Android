// SPDX-License-Identifier: GPL-3.0-only
#include "midi_import.h"

#include <algorithm>
#include <array>
#include <deque>
#include <map>
#include <sstream>
#include <string_view>
#include <tuple>

namespace muse::android {
namespace {
// SMF chunks have independent boundaries and running status. Use a bounded reader
// so a truncated variable-length event cannot consume the following track.
struct Reader {
    std::string_view remaining;
    bool ok = true;
    std::string_view take(size_t n)
    {
        if (n > remaining.size()) {
            ok = false;
            return {};
        }
        auto result = remaining.substr(0, n);
        remaining.remove_prefix(n);
        return result;
    }
    uint32_t number(int n)
    {
        uint32_t v = 0;
        for (unsigned char b : take(n)) {
            v = v * 256 + b;
        }
        return v;
    }
    uint32_t length()
    {
        uint32_t value = 0;
        for (int i = 0; i < 4; ++i) {
            const auto b = number(1);
            value = (value << 7) | (b & 127);
            if (!(b & 128)) {
                return value;
            }
        }
        ok = false;
        return 0;
    }
};

struct Note { int start, end, pitch, velocity; };
struct Part {
    unsigned track, channel, program;
    std::vector<Note> notes;
};
struct Meter { int beats = 4, unit = 4; };
struct Song {
    std::vector<Part> parts;
    std::vector<std::string> names;
    std::map<int, std::string> words;
    std::map<int, int> tempi, keys;
    std::map<int, Meter> meters;
    int division = 0;
    bool read(const ByteArray& bytes)
    {
        Reader file { { bytes.constChar(), bytes.size() } };
        if (file.take(4) != "MThd") {
            return false;
        }
        Reader header { file.take(file.number(4)) };
        const auto format = header.number(2);
        const auto total = header.number(2);
        division = header.number(2);
        if (!header.ok || format > 1 || !total || total > 256 || !division || division >= 32768) {
            return false;
        }
        unsigned events = 0, notes = 0;
        for (unsigned track = 0; track < total; ++track) {
            if (file.take(4) != "MTrk") {
                return false;
            }
            Reader r { file.take(file.number(4)) };
            if (!file.ok) {
                return false;
            }
            std::map<int, std::deque<size_t>> held;
            std::map<int, size_t> channels;
            std::array<unsigned, 16> programs {};
            names.emplace_back();
            int tick = 0;
            unsigned running = 0;
            while (r.ok && !r.remaining.empty()) {
                if (++events > 1000000) {
                    return false;
                }
                const auto delta = r.length();
                if (uint64_t(tick) + delta > uint64_t(division) * 32768 || r.remaining.empty()) {
                    return false;
                }
                tick += int(delta);
                unsigned status = uint8_t(r.remaining.front());
                if (status >= 128) {
                    r.take(1);
                    running = status < 240 ? status : 0;
                } else if (running) {
                    status = running;
                } else {
                    return false;
                }
                if (status == 255) {
                    const auto type = r.number(1);
                    const auto data = r.take(r.length());
                    if (type == 47) {
                        if (!data.empty()) {
                            return false;
                        }
                        break;
                    }
                    if (type == 3) {
                        names.back() = data.substr(0, 128);
                    } else if ((type == 5 || type == 1) && !data.empty() && data.front() != '@') {
                        if (type == 5 || !words.count(tick)) {
                            words[tick] = data.substr(0, 512);
                        }
                    } else if (type == 81 && data.size() == 3) {
                        const auto us = Reader { data }.number(3);
                        if (us >= 60000) {
                            tempi[tick] = 60000000 / us;
                        }
                    } else if (type == 88 && data.size() == 4 && uint8_t(data[0]) > 0
                               && uint8_t(data[0]) <= 32 && uint8_t(data[1]) <= 5) {
                        meters[tick] = { int(data[0]), 1 << data[1] };
                    } else if (type == 89 && data.size() == 2 && std::abs(int8_t(data[0])) <= 7) {
                        keys[tick] = int8_t(data[0]);
                    }
                    continue;
                }
                if (status == 240 || status == 247) {
                    r.take(r.length());
                    continue;
                }
                if (status >= 240) {
                    return false;
                }
                const unsigned ch = status & 15, op = status >> 4;
                const int a = int(r.number(1)), b = op == 12 || op == 13 ? 0 : int(r.number(1));
                if (!r.ok || a >= 128 || b >= 128) {
                    return false;
                }
                if (op == 12) {
                    programs[ch] = a;
                } else if (op == 9 && b) {
                    if (++notes > 100000) {
                        return false;
                    }
                    auto [it, added] = channels.emplace(ch, parts.size());
                    if (added) {
                        parts.push_back({ track, ch, programs[ch], {} });
                    }
                    auto& list = parts[it->second].notes;
                    held[ch * 128 + a].push_back(list.size());
                    list.push_back({ tick, -1, a, b });
                } else if (op == 8 || op == 9) {
                    auto& queue = held[ch * 128 + a];
                    if (!queue.empty()) {
                        parts[channels.at(ch)].notes[queue.front()].end = tick;
                        queue.pop_front();
                    }
                }
            }
            if (!r.ok) {
                return false;
            }
            for (auto [ch, index] : channels) {
                for (auto& note : parts[index].notes) {
                    if (note.end < 0) {
                        note.end = std::max(tick, note.start + division / 4);
                    }
                }
            }
        }
        return !parts.empty() && parts.size() <= 128;
    }
};

std::string escape(std::string_view text)
{
    std::string result;
    for (unsigned char c : text) {
        if (c == '&') {
            result += "&amp;";
        } else if (c == '<') {
            result += "&lt;";
        } else if (c == '>') {
            result += "&gt;";
        } else if (c >= 32 && c != '/' && c != 92) {
            result += char(c);
        }
    }
    return result;
}
}

bool MidiImport::scan(const ByteArray& data)
{
    Song song;
    if (!song.read(data)) {
        return false;
    }
    names.clear();
    for (const auto& part : song.parts) {
        names.push_back(std::to_string(part.track + 1) + " · " + song.names[part.track] + " [" + std::to_string(part.channel + 1) + "]");
    }
    enabled.assign(names.size(), true);
    return true;
}

ByteArray MidiImport::convert(const ByteArray& data) const
{
    Song song;
    if (!song.read(data) || (grid != 8 && grid != 16 && grid != 32 && grid != 64)
        || (!enabled.empty() && enabled.size() != song.parts.size())) {
        return {};
    }
    constexpr int quarter = 480;
    const int step = 4 * quarter / grid;
    auto scale = [&](int tick) { return int(int64_t(tick) * quarter / song.division); };
    auto snap = [&](int tick) { return ((scale(tick) + step / 2) / step) * step; };
    std::ostringstream xml;
    xml << "<?xml version=\"1.0\" encoding=\"UTF-8\"?><score-partwise version=\"3.1\"><part-list>";
    int end = 0;
    size_t count = 0;
    for (size_t i = 0; i < song.parts.size(); ++i) {
        if (!enabled.empty() && !enabled[i]) {
            continue;
        }
        auto& part = song.parts[i];
        ++count;
        auto name = escape(song.names[part.track]);
        xml << "<score-part id=\"P" << i << "\"><part-name>" << (name.empty() ? "MIDI " + std::to_string(i + 1) : name)
            << "</part-name><score-instrument id=\"I" << i << "\"><instrument-name>MIDI</instrument-name></score-instrument>"
            << "<midi-instrument id=\"I" << i << "\"><midi-channel>" << part.channel + 1
            << "</midi-channel><midi-program>" << part.program + 1 << "</midi-program></midi-instrument></score-part>";
        for (auto& note : part.notes) {
            note.start = snap(note.start);
            note.end = std::max(note.start + step, snap(note.end));
            end = std::max(end, note.end);
        }
    }
    if (!count) {
        return {};
    }
    xml << "</part-list>";
    std::map<int, std::string> words;
    if (lyrics) {
        for (auto& [tick, word] : song.words) {
            words[snap(tick)] = escape(word);
        }
    }
    bool first = true;
    for (size_t i = 0; i < song.parts.size(); ++i) {
        if (!enabled.empty() && !enabled[i]) {
            continue;
        }
        auto& notes = song.parts[i].notes;
        std::sort(notes.begin(), notes.end(), [](auto& a, auto& b) {
            return std::tie(a.start, a.end, a.pitch) < std::tie(b.start, b.end, b.pitch);
        });
        // Share a chord only for matching onset *and* release. Preserve independent
        // durations on separate voices, up to MuseScore's four voices per staff.
        std::array<std::vector<Note>, 4> voices;
        for (auto note : notes) {
            auto voice = std::find_if(voices.begin(), voices.end(), [&](const auto& list) {
                return list.empty() || list.back().end <= note.start
                       || (list.back().start == note.start && list.back().end == note.end);
            });
            if (voice == voices.end()) {
                return {};
            }
            voice->push_back(note);
        }
        xml << "<part id=\"P" << i << "\">";
        Meter meter;
        auto time = song.meters.begin();
        auto key = song.keys.begin();
        auto tempo = song.tempi.begin();
        std::array<size_t, 4> cursor {};
        int bar = 0;
        for (int start = 0; start < end;) {
            if (++bar * count > 24000 || xml.tellp() > 24000000) {
                return {};
            }
            xml << "<measure number=\"" << bar << "\"><attributes>";
            if (!start) {
                xml << "<divisions>480</divisions>";
            }
            while (key != song.keys.end() && scale(key->first) <= start) {
                xml << "<key><fifths>" << key->second << "</fifths></key>";
                ++key;
            }
            bool change = !start;
            while (time != song.meters.end() && scale(time->first) <= start) {
                meter = time++->second;
                change = true;
            }
            if (change) {
                xml << "<time><beats>" << meter.beats << "</beats><beat-type>" << meter.unit << "</beat-type></time>";
            }
            if (!start) {
                xml << (notes.front().pitch < 55 ? "<clef><sign>F</sign><line>4</line></clef>" : "<clef><sign>G</sign><line>2</line></clef>");
            }
            xml << "</attributes>";
            const int length = 4 * quarter * meter.beats / meter.unit;
            const int stop = start + length;
            while (first && tempo != song.tempi.end() && scale(tempo->first) < stop) {
                xml << "<direction><direction-type><metronome><beat-unit>quarter</beat-unit><per-minute>" << tempo->second
                    << "</per-minute></metronome></direction-type><offset>" << scale(tempo->first) - start
                    << "</offset><sound tempo=\"" << tempo->second << "\"/></direction>";
                ++tempo;
            }
            for (size_t v = 0; v < voices.size(); ++v) {
                const auto& list = voices[v];
                auto& j = cursor[v];
                if (v && (j == list.size() || list[j].start >= stop)) {
                    continue;
                }
                if (v) {
                    xml << "<backup><duration>" << length << "</duration></backup>";
                }
                int pos = start;
                auto rest = [&](int until) {
                    if (until > pos) {
                        xml << "<note><rest/><duration>" << until - pos << "</duration><voice>" << v + 1 << "</voice></note>";
                        pos = until;
                    }
                };
                while (j < list.size() && list[j].start < stop) {
                    const int a = list[j].start, b = list[j].end;
                    rest(a);
                    size_t next = j;
                    while (next < list.size() && list[next].start == a) {
                        const auto& note = list[next];
                        const int pitch = note.pitch;
                        xml << "<note dynamics=\"" << note.velocity * 100 / 90 << "\">";
                        if (next != j) {
                            xml << "<chord/>";
                        }
                        xml << "<pitch><step>" << "CCDDEFFGGAAB"[pitch % 12] << "</step>";
                        if ((0x54a >> (pitch % 12)) & 1) {
                            xml << "<alter>1</alter>";
                        }
                        xml << "<octave>" << pitch / 12 - 1 << "</octave></pitch><duration>"
                            << std::min(stop, b) - std::max(start, a) << "</duration>";
                        if (a < start) {
                            xml << "<tie type=\"stop\"/>";
                        }
                        if (b > stop) {
                            xml << "<tie type=\"start\"/>";
                        }
                        xml << "<voice>" << v + 1 << "</voice>";
                        if (next == j && a >= start && words.count(a)) {
                            xml << "<lyric><text>" << words[a] << "</text></lyric>";
                            words.erase(a);
                        }
                        xml << "</note>";
                        if (xml.tellp() > 24000000) {
                            return {};
                        }
                        ++next;
                    }
                    pos = std::min(stop, b);
                    if (b > stop) {
                        break;
                    }
                    j = next;
                }
                rest(stop);
            }
            xml << "</measure>";
            start = stop;
        }
        xml << "</part>";
        first = false;
    }
    xml << "</score-partwise>";
    const auto output = xml.str();
    return ByteArray(output.data(), output.size());
}
}

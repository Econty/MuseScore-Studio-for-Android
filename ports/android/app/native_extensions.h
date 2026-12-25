// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace muse::android {
// Port-specific, deliberately restricted macros. No scripts, filesystem, or network API.
enum class NativeExtensionCommand { ResetBeams, RegroupRhythms, ResequenceRehearsalMarks, SpellPitches, ColorNotesByPitch };
inline constexpr size_t maxNativeExtensionBytes = 512;
inline constexpr size_t maxInstalledExtensions = 32;
inline constexpr size_t maxExtensionCommands = 8;
inline constexpr size_t maxExtensionRegistryBytes = maxInstalledExtensions * (maxNativeExtensionBytes + 2) + 64;

inline constexpr std::pair<std::string_view, NativeExtensionCommand> nativeExtensionCommands[] {
    { "reset-beams", NativeExtensionCommand::ResetBeams },
    { "regroup-rhythms", NativeExtensionCommand::RegroupRhythms },
    { "resequence-rehearsal-marks", NativeExtensionCommand::ResequenceRehearsalMarks },
    { "spell-pitches", NativeExtensionCommand::SpellPitches },
    { "color-notes-by-pitch", NativeExtensionCommand::ColorNotesByPitch },
};

struct NativeExtension {
    std::string name;
    std::vector<NativeExtensionCommand> commands;
    bool enabled = false;
    bool operator==(const NativeExtension&) const = default;
};

inline std::string_view nativeExtensionLine(std::string_view& contents)
{
    const auto end = contents.find('\n');
    auto value = contents.substr(0, end);
    contents.remove_prefix(end == std::string_view::npos ? contents.size() : end + 1);
    if (value.ends_with('\r')) {
        value.remove_suffix(1);
    }
    return value;
}

inline bool nativeExtensionValidName(std::string_view name)
{
    return !name.empty() && name.size() <= 32 && name.front() != ' ' && name.back() != ' '
           && name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 -_().") == std::string_view::npos;
}

inline std::optional<NativeExtensionCommand> nativeExtensionCommand(std::string_view id)
{
    for (const auto& [name, command] : nativeExtensionCommands) {
        if (name == id) {
            return command;
        }
    }
    return std::nullopt;
}

inline std::string_view nativeExtensionId(NativeExtensionCommand command)
{
    for (const auto& [id, value] : nativeExtensionCommands) {
        if (value == command) {
            return id;
        }
    }
    return {};
}

inline std::optional<NativeExtension> parseNativeExtension(std::string_view contents)
{
    if (contents.size() > maxNativeExtensionBytes) {
        return std::nullopt;
    }
    const auto magic = nativeExtensionLine(contents);
    const bool legacy = magic == "MuseScore Android Extension 1";
    if (!legacy && magic != "MuseScore Android Extension 2") {
        return std::nullopt;
    }
    const auto name = nativeExtensionLine(contents);
    if (!nativeExtensionValidName(name)) {
        return std::nullopt;
    }
    NativeExtension entry { std::string(name), {}, false };
    while (!contents.empty()) {
        const auto command = nativeExtensionCommand(nativeExtensionLine(contents));
        if (!command || entry.commands.size() >= (legacy ? 1 : maxExtensionCommands)) {
            return std::nullopt;
        }
        entry.commands.push_back(*command);
    }
    return entry.commands.empty() ? std::nullopt : std::optional<NativeExtension>(std::move(entry));
}

inline std::string nativeExtensionRegistry(const std::vector<NativeExtension>& entries)
{
    std::string result = "MuseScore Android Extension Library 1\n";
    for (const auto& entry : entries) {
        result += entry.enabled ? "1|" : "0|";
        result += entry.name;
        for (const auto command : entry.commands) {
            result += '|';
            result += nativeExtensionId(command);
        }
        result += '\n';
    }
    return result;
}

inline std::optional<std::vector<NativeExtension>> parseNativeExtensionRegistry(std::string_view contents)
{
    if (contents.size() > maxExtensionRegistryBytes || nativeExtensionLine(contents) != "MuseScore Android Extension Library 1") {
        return std::nullopt;
    }
    std::vector<NativeExtension> entries;
    while (!contents.empty()) {
        auto row = nativeExtensionLine(contents);
        if (row.size() < 4 || row.back() == '|' || row[1] != '|' || (row[0] != '0' && row[0] != '1') || entries.size() >= maxInstalledExtensions) {
            return std::nullopt;
        }
        const auto enabled = row[0] == '1';
        row.remove_prefix(2);
        std::string macro = "MuseScore Android Extension 2\n";
        for (const auto ch : row) {
            macro += ch == '|' ? '\n' : ch;
        }
        auto entry = parseNativeExtension(macro);
        if (!entry || std::any_of(entries.begin(), entries.end(), [&](const auto& other) { return other.name == entry->name; })) {
            return std::nullopt;
        }
        entry->enabled = enabled;
        entries.push_back(std::move(*entry));
    }
    return entries;
}

class NativeExtensionLibrary
{
public:
    enum class InstallResult { Installed, Replaced, Invalid, Full, StorageError };

    explicit NativeExtensionLibrary(std::filesystem::path path) : m_path(std::move(path)) {}

    bool load(const std::filesystem::path& legacy)
    {
        m_loaded = false;
        std::error_code error;
        const bool exists = std::filesystem::exists(m_path, error);
        if (error) {
            return false;
        }
        if (exists) {
            const auto data = readBounded(m_path, maxExtensionRegistryBytes);
            const auto entries = data ? parseNativeExtensionRegistry(*data) : std::nullopt;
            if (!entries) {
                return false;
            }
            m_entries = *entries;
            m_loaded = true;
            return true;
        }
        const bool hasLegacy = std::filesystem::exists(legacy, error);
        if (error) {
            return false;
        }
        m_entries.clear();
        if (hasLegacy) {
            const auto old = readBounded(legacy, maxNativeExtensionBytes);
            auto entry = old ? parseNativeExtension(*old) : std::nullopt;
            if (!entry) {
                return false;
            }
            entry->enabled = true;
            if (!persist({ *entry })) {
                return false;
            }
            // Keep the old file as an upgrade backup. An existing registry takes precedence,
            // even when empty, so removal cannot resurrect the old extension.
        }
        m_loaded = true;
        return true;
    }

    bool loaded() const { return m_loaded; }
    const std::vector<NativeExtension>& entries() const { return m_entries; }

    InstallResult install(std::string_view contents)
    {
        auto entry = parseNativeExtension(contents);
        if (!entry) {
            return InstallResult::Invalid;
        }
        if (!m_loaded) {
            return InstallResult::StorageError;
        }
        auto next = m_entries;
        auto existing = std::find_if(next.begin(), next.end(), [&](const auto& other) { return entry->name == other.name; });
        const bool replacing = existing != next.end();
        if (replacing) {
            // A replacement can have different operations. Require explicit re-enabling it.
            *existing = std::move(*entry);
        } else {
            if (next.size() >= maxInstalledExtensions) {
                return InstallResult::Full;
            }
            next.push_back(std::move(*entry));
        }
        if (!persist(std::move(next))) {
            return InstallResult::StorageError;
        }
        return replacing ? InstallResult::Replaced : InstallResult::Installed;
    }

    bool toggle(size_t index)
    {
        if (!m_loaded || index >= m_entries.size()) {
            return false;
        }
        auto next = m_entries;
        next[index].enabled = !next[index].enabled;
        return persist(std::move(next));
    }

    bool remove(size_t index)
    {
        if (!m_loaded || index >= m_entries.size()) {
            return false;
        }
        auto next = m_entries;
        next.erase(next.begin() + index);
        return persist(std::move(next));
    }

private:
    static std::optional<std::string> readBounded(const std::filesystem::path& path, size_t limit)
    {
        std::error_code error;
        if (!std::filesystem::is_regular_file(path, error) || error) {
            return std::nullopt;
        }
        std::ifstream stream(path, std::ios::binary);
        std::string data(limit + 1, '\0');
        stream.read(data.data(), static_cast<std::streamsize>(data.size()));
        if (stream.bad() || !stream.eof() || static_cast<size_t>(stream.gcount()) > limit) {
            return std::nullopt;
        }
        data.resize(static_cast<size_t>(stream.gcount()));
        return data;
    }

    bool persist(std::vector<NativeExtension> next)
    {
        const auto temporary = m_path.string() + ".tmp";
        std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
        output << nativeExtensionRegistry(next);
        output.close();
        std::error_code error;
        if (output) {
            std::filesystem::rename(temporary, m_path, error);
            if (!error) {
                m_entries = std::move(next);
                return true;
            }
        }
        std::filesystem::remove(temporary, error);
        return false;
    }

    std::filesystem::path m_path;
    std::vector<NativeExtension> m_entries;
    bool m_loaded = false;
};
}

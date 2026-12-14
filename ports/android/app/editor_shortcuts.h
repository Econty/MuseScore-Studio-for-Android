// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <optional>

#include <android/input.h>
#include <android/keycodes.h>

#include "editor_menus.h"

namespace muse::android {
struct KeyChord {
    int key;
    int modifiers = AMETA_CTRL_ON;
    bool operator==(const KeyChord&) const = default;
};

struct EditorShortcut {
    const char16_t* name;
    Action action;
    int argument;
    KeyChord chord;
};

inline constexpr std::array defaultEditorShortcuts {
    EditorShortcut { u"Undo", Action::Undo, 0, { AKEYCODE_Z } },
    EditorShortcut { u"Redo", Action::Redo, 0, { AKEYCODE_Z, AMETA_CTRL_ON | AMETA_SHIFT_ON } },
    EditorShortcut { u"Cut", Action::Cut, 0, { AKEYCODE_X } },
    EditorShortcut { u"Copy", Action::Copy, 0, { AKEYCODE_C } },
    EditorShortcut { u"Paste", Action::Paste, 0, { AKEYCODE_V } },
    EditorShortcut { u"Paste half duration", Action::Paste, -1, { AKEYCODE_Q, AMETA_CTRL_ON | AMETA_SHIFT_ON } },
    EditorShortcut { u"Paste double duration", Action::Paste, 1, { AKEYCODE_W, AMETA_CTRL_ON | AMETA_SHIFT_ON } },
    EditorShortcut { u"Select All", Action::SelectAll, 0, { AKEYCODE_A } },
    EditorShortcut { u"Go to Measure", Action::GoToMeasure, 0, { AKEYCODE_F } },
    EditorShortcut { u"Go to Rehearsal Mark", Action::EditPanel, int(EditPanel::Rehearsal), { AKEYCODE_F, AMETA_CTRL_ON | AMETA_SHIFT_ON } },
    EditorShortcut { u"Copy Lyrics", Action::CopyLyrics, 0, { AKEYCODE_C, AMETA_CTRL_ON | AMETA_SHIFT_ON } },
};
using EditorShortcuts = std::remove_cv_t<decltype(defaultEditorShortcuts)>;
inline constexpr int editorModifierMask = AMETA_CTRL_ON | AMETA_SHIFT_ON | AMETA_ALT_ON | AMETA_META_ON;
inline constexpr KeyChord swapClipboardShortcut { AKEYCODE_X, AMETA_CTRL_ON | AMETA_SHIFT_ON };

inline String keyChordLabel(KeyChord chord)
{
    String title = u"Ctrl+";
    if (chord.modifiers & AMETA_SHIFT_ON) {
        title += u"Shift+";
    }
    title += static_cast<char16_t>(u'A' + chord.key - AKEYCODE_A);
    return title;
}

inline bool assignEditorShortcut(EditorShortcuts& shortcuts, size_t index, KeyChord chord)
{
    if (index >= shortcuts.size() || (chord.modifiers & ~AMETA_SHIFT_ON) != AMETA_CTRL_ON
        || chord.key < AKEYCODE_A || chord.key > AKEYCODE_Z) {
        return false;
    }
    // Commands outside the editable table remain available with their original key bindings.
    switch (chord.key) {
    case AKEYCODE_N: case AKEYCODE_O: case AKEYCODE_S:
    case AKEYCODE_B: case AKEYCODE_Y: case AKEYCODE_I: return false;
    case AKEYCODE_W: if (!(chord.modifiers & AMETA_SHIFT_ON)) { return false; } break;
    default: break;
    }
    for (size_t i = 0; i < shortcuts.size(); ++i) {
        if (i != index && shortcuts[i].chord == chord) {
            return false;
        }
    }
    shortcuts[index].chord = chord;
    return true;
}

inline EditorShortcuts readEditorShortcuts(const std::filesystem::path& path)
{
    EditorShortcuts result = defaultEditorShortcuts;
    std::ifstream input(path);
    int version = 0;
    if (!(input >> version) || (version != 1 && version != 2)) {
        return result;
    }
    EditorShortcuts parsed = result;
    for (auto& shortcut : parsed) {
        if (!(input >> shortcut.chord.key >> shortcut.chord.modifiers)) {
            return result;
        }
    }
    for (size_t i = 0; i < parsed.size(); ++i) {
        if (!assignEditorShortcut(parsed, i, parsed[i].chord)) {
            return result;
        }
    }
    // Version 1 stored the entire table, including defaults, after any shortcut edit.
    // Migrate only unchanged paste bindings and never displace another command.
    if (version == 1) {
        for (size_t i = 0; i < parsed.size(); ++i) {
            const auto& binding = parsed[i];
            if (binding.action == Action::Paste && binding.argument != 0) {
                const int oldKey = binding.argument < 0 ? AKEYCODE_V : AKEYCODE_D;
                if (binding.chord == KeyChord { oldKey, AMETA_CTRL_ON | AMETA_SHIFT_ON }) {
                    assignEditorShortcut(parsed, i, defaultEditorShortcuts[i].chord);
                }
            }
        }
    }
    return parsed;
}

inline bool saveEditorShortcuts(const std::filesystem::path& path, const EditorShortcuts& shortcuts)
{
    auto temporary = path;
    temporary += ".tmp";
    std::ofstream output(temporary, std::ios::trunc);
    output << 2 << '\n';
    for (const auto& shortcut : shortcuts) {
        output << shortcut.chord.key << ' ' << shortcut.chord.modifiers << '\n';
    }
    output.close();
    std::error_code error;
    if (output) {
        std::filesystem::rename(temporary, path, error);
        if (!error) {
            return true;
        }
    }
    std::filesystem::remove(temporary, error);
    return false;
}
}

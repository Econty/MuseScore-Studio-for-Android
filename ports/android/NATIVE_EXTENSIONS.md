# Native score extensions

Open **Plugins → Manage Extensions…**. Use **Import…** to install a local `.msplugin` file, select the imported extension with **Previous** / **Next**, then **Enable** it. Enabled extensions appear directly in the **Plugins** menu and the Extensions toolbar. Disable or remove an extension in the same manager. The app stores the library and enabled state locally (up to 32 extensions). Upgrading migrates the old single-extension file. New installs and replacements start disabled; importing the same name replaces its definition.

## Bundled native plugins

**Plugins → Courtesy Accidentals · Add** ports the Add action of the desktop Courtesy Accidentals extension. It adds a display-only accidental to the first relevant pitch class in a measure when its spelling differs from the preceding measure. Existing accidentals and tied-back notes are left alone; the score's playback pitches are unchanged. Apply it to the selection or the whole score and use Undo to restore the prior notation. The desktop extension's separate Remove action and bracket configuration are not yet ported.

## Writing a native macro

The following example resets note and rest groupings and then beams:

```text
MuseScore Android Extension 2
Clean engraving
regroup-rhythms
reset-beams
```

The first line is a format identifier; use version 1 for the original single-command format or version 2 for a sequence of at most eight commands. The second line is a name of 1–32 letters/digits in the Latin alphabet or spaces, hyphens, underscores, parentheses and periods. The remaining lines contain exact, case-sensitive command identifiers:

- `reset-beams`
- `regroup-rhythms`
- `resequence-rehearsal-marks`
- `spell-pitches`
- `color-notes-by-pitch`

The file is plain text, not an archive, and must be at most 512 bytes. Extensions invoke existing native editor operations, including their usual selection constraints. Each command has the normal editor undo behavior, so a multi-command macro may need multiple Undo actions.

The native macro library is **not** the desktop JavaScript/QML extension runtime. It allows only these score operations and offers no access to files, networking, native libraries, shell commands, or the desktop score API. Arbitrary desktop extensions and their forms remain unsupported.

## Tests

A dependency-free C++20 regression test exercises parsing, invalid commands, migration, persistence, replacement, enable/disable, removal, capacity limits and storage failure. From the repository root:

```sh
g++ -std=c++20 -Wall -Wextra -Werror ports/android/tests/native_extensions.cpp -o /tmp/muse-native-extension-test
/tmp/muse-native-extension-test
```

The same executable is available as the `android_native_extensions_test` Linux CMake target.

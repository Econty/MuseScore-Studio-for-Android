# Native interface localization and upstream TS compatibility

The Android/Linux UI uses a single locale registry and ID-based lookup.
English source text remains the caller-facing convenience key; at runtime it is
resolved to a stable 64-bit message ID, then to the selected language's text.

## Original MuseScore identity

Qt TS does not provide numbered IDs for the current original catalogs. Its
canonical identity is **resource + context + source + disambiguation/comment**
(or an explicit TS message ID, if one exists). The importer computes the same
deterministic 64-bit hash from those fields in every language. Hash collisions
and missing references are errors. Original instrument track and trait names
are selected by their instrument ID and exact `trackName` / `traitName`
comments. Instrument title formatting uses the same TS contexts and arguments
as desktop. Dynamic engraving labels use the original translation context
through a scoped native provider, without globally translating score data.

`localization/message_map.json` records all 4,045 current port keys:

| Domain | Total | Linked to original TS | No reliable original match |
| --- | ---: | ---: | ---: |
| Interface | 3,296 | 2,028 | 1,268 |
| Instruments | 749 | 736 | 13 |
| Total | 4,045 | 2,764 | 1,281 |

1,720 keys use a single original canonical ID directly. 1,044 others retain
their port ID with explicit original reference(s), because their wording or
context differs or is ambiguous. The remaining 1,281 have stable port IDs.
A string appearing in multiple desktop contexts is **not** evidence that all
of its translations are interchangeable. The importer uses a translation
only when the selected references agree; otherwise it exports a translation
task rather than guessing. Exact spelling/case/punctuation variants are
matched conservatively. The Russian dictionary is preserved byte-for-byte at
message level. The complete original inventory in `localization/upstream_message_map.json`
contains **10,595** distinct original identities: 7,424 program messages
and 3,171 instrument/template messages. This includes every original entry,
whether or not the port implements the associated feature. Every generated
language pack contains the same 10,276 plain IDs and 319 numerus IDs. The Russian
catalog fills 10,265 plain and all 319 plural records; the 11 unavailable
official translations are explicit source-language fallbacks. Future ported
features can call `uiOriginal` with the desktop context/source/comment without
adding new catalog records.

## Import an additional language

Run from the repository root. The original catalogs ship in `share/locale/`.

```sh
# Preview without changing the compiled application:
python3 ports/android/localization/import_catalogs.py --locale fr --output /tmp/fr-pack

# Rebuild and stage all original language packs (French is already enabled):
python3 ports/android/localization/stage_language_packs.py build-lang-assets --enable-all --report
```

The staging command generates ordered asset packs and updates the persisted
language registry by appending any new original locale without renumbering
existing preferences. The language selector supports scrolling and keyboard
navigation. English remains the fallback where a translation is absent.
All original locale choices are now enabled through the packed-resource registry.

The importer emits a complete original pack and `port_fr_missing.ts` for port-specific/ambiguous/missing
translations. Translate those messages in any TS-compatible tool and save the
filled file as `localization/port_fr.ts`; re-run the importer without
`--enable` to refresh an already registered language. The same stable IDs are
used for overrides, so there is no need to edit C++ windows or menus. The
generated registry and dictionaries are committed for reproducible builds.
Packed resources avoid compiling every original catalog into the library.
Original numerus forms are preserved; integer plural rules are provided for
Russian, English and several common locales, and unsupported plural rules
fall back to the source instead of guessing.

The manifest is a reviewed binding contract. Rebuild it explicitly after
changing UI keys or upstream TS versions and review the diff:

```sh
python3 ports/android/localization/import_catalogs.py --rebuild-map
```

## Verification

```sh
python3 ports/android/tests/localization_inventory.py
g++ -std=c++20 ports/android/tests/interface_localization.cpp -o /tmp/interface-localization build-lang-assets/localization/ru.mlp
/tmp/interface-localization
python3 ports/android/tests/localization_import.py
python3 ports/android/tests/localization_all_catalogs.py
```

The inventory scans 128 native sources and checks format arguments and Java
MIDI status keys. C++ tests verify ID lookup, both preserved dictionaries,
original context and disambiguation, fallback, and plural forms. The import
test builds and runs an isolated automatically enabled French locale without
changing the real registry. German, French, Spanish, Japanese and Chinese
catalog import was also exercised without enabling them.

A full APK build, device UI traversal, RTL shaping and complete runtime
verification remain separate release gates. User-entered score text, lyrics,
custom metadata, paths and other document content are not translation keys.

## All original languages enabled

The registry contains all 70 original translation locales plus source English.
English remains the built-in fallback; all 70 registered locales, including Russian, use individually loaded
`.mlp` assets generated by `stage_assets.py` for both Android and Linux.
They share a single sorted ID order, with format signature, locale code,
payload length, and CRC integrity checks. Only the active pack is kept in RAM.
A missing or corrupt pack cannot replace an active language. The packed
resource set measured about 19.9 MB raw and 4.8 MB in a deflated ZIP, rather
than compiling every language into the native library. No network is needed.

```sh
# Register any newly added original locale and stage the complete set.
python3 ports/android/localization/stage_language_packs.py build-lang-assets --enable-all --report
# Check all real packs and compare every French original TS record in C++.
python3 ports/android/tests/french_localization.py build-lang-assets
```

The French original catalog contains and matches all 10,595 source identities
(including all 319 numerus records). The current port overlay imports 2,714
labels; 1,314 port-specific or context-conflicting labels use explicit English
fallback until translated in the port-specific TS workflow. Those are not
missing original French records. Other partial upstream catalogs likewise
retain their original completion percentages and use source fallback.

Integer plural rules are generated from Babel 2.17's Unicode CLDR data;
regeneration uses the optional `generate_plural_rules.py` tool, not a runtime
dependency. Form-count mismatches in older Welsh/Maltese TS catalogs use source
fallback rather than selecting an unverified category. Android's system
text-font fallback now applies to missing glyphs beyond East Asian scripts.
Actual device/UI layouts, right-to-left presentation and shaping of complex
scripts still need visual testing.

The host test also links the real native preference/localization controller,
MuseScore String/ByteArray and scoped translation API and exercises French →
Russian → English switching, failed pack rollback and reuse of an already
loaded locale. Run the CMake target `android_language_runtime_test` with the
staged asset root as its argument.

### Actual Linux GUI regression (English)

Built the complete Linux target (436 build steps) and the language runtime
test. Compared the released v2026.12.64 binary (verified SHA-256) against the
new code using the same synthetic score, assets, light theme, 100% scale,
and real SDL/OpenGL renderer. At 1280×800 and 650×460, navigated 18 screens:
score, palette, inspector (selected and unselected), Format menu, style and
page settings, preferences (General/Appearance/Shortcuts), home/cloud/learn,
new-score wizard, and narrow variants. All 1,066 observed control records had
matching labels, actions and geometry (within 0.25 display pixels); 15 frames
were pixel-identical, the remaining three differed by less than 0.82% of
pixels, with no observed control displacement. The final pass was conducted
after enlarging preference footer buttons only as needed by localized text.

Also used the real language dropdown on the 650×460 window to scroll to
French, switched to it live, then verified a French restart. Found and fixed
the clipped "Réinitialiser les préférences" footer caption with adaptive
button widths. The repeated English comparison remained unchanged in geometry.
This is a native Linux GUI regression, not an Android hardware/RTL certification.

## Completing missing translations without changing the original catalog

The full 70-translation inventory initially had 490,084 missing records
(309,645 original plain records, 14,959 original plural records, 165,480 port
overlay rows). The Russian supplement fills the 11 missing original strings;
all 10,595 Russian contextual messages and all 4,028 current port keys now
have values. Clearly English effect labels in the Russian UI dictionary were
also corrected. Existing technical symbols, product names, standard musical
notations and English-language autonyms are intentionally retained where
appropriate.

`localization/supplements/*.json` contains only additional, provenance-tagged
translations. Original TS files are unchanged. The importer validates message
IDs and placeholder counts and applies supplements only to untranslated
records, preserving any original translation by default. An explicit,
reviewed identical-to-English override is available for UI labels demonstrably
left untranslated (10 Russian contextual entries); it is ignored if upstream
provides a different translation later. The translation-memory pass
fills exact/consensus matches, compatible regional variants, narrow normalized
matches, invariant technical literals and context-evidenced port aliases:

```sh
python3 ports/android/localization/fill_translation_memory.py
python3 ports/android/localization/coverage_report.py
python3 ports/android/localization/import_catalogs.py --locale ru
python3 ports/android/localization/stage_language_packs.py build-lang-assets --report
```

The verified first rounds resolved approximately 33,885 gaps. The remaining
456,199 require actual translation, not copied English or artificial
placeholder values. `translation-coverage.json` records per-locale remaining
work. Drafts from local machine-translation models are stored separately
under `localization/drafts/`, never loaded by production packs. Initial
tests found errors on musical terms (for example, "Mute" and "Stems"), so they
must be reviewed. The draft pipeline is resumable, preserves format arguments
and markup, rejects untranslated prose and avoids repeating known failed
model inputs. It can use the permissively licensed M2M100 and MADLAD models
without remote inference or transmitting project content. The model weights
are not bundled with the app. See model authors' information:
https://huggingface.co/facebook/m2m100_418M and
https://huggingface.co/google/madlad400-3b-mt.

Export a reviewer queue, review actual terminology, set approved records to
true and import:

```sh
python3 ports/android/localization/review_drafts.py --locale fr --output fr-review.json
python3 ports/android/localization/review_drafts.py --apply fr-review.json
```

Russian zero-gap and French original-catalog tests have passed; all 69
external packs decode. French port-specific text is still being completed.
No claim of fully translated 70-language UI is made at this stage.

## Actual UI lookup coverage (diagnostic build)

Whole-catalog completeness and coverage of exercised interface paths are
different metrics. For the next native Linux capture use
`-DMUSE_I18N_TRACE=ON` at CMake configure time, then launch the UI with
`MUSE_I18N_TRACE=1` and capture stderr. Use a separate process/log per
screen or record the set of visited screens for a combined run:

```sh
MUSE_I18N_TRACE=1 ./musescore_linux ASSETS DATA SCORE 2>ru-screen.log
python3 ports/android/localization/rendered_coverage.py ru-screen.log
```

The default production build excludes diagnostics. Traces contain stable
catalog IDs and outcomes, not arbitrary strings or user score content.
Review source-identical translations (units, names, notes, musical symbols)
separately; missing contextual entries may resolve through a native alias.
Unknown keys are indicated without exposing their content. Lookup coverage
does not establish pixel rendering, clipping or coverage of unvisited screens.
Repeat the actual 18-screen comparison in Russian and French at the next
GUI build, including live language switching and restart.

The runtime now distinguishes absence of an original contextual translation
from an explicitly present value equal to the English source. It therefore
does not mistakenly overwrite legitimate unchanged name/pitch labels with
a generic alias. The Russian reviewed corrections above cover English labels
that were intentionally localized in the port. Regression tests verify
bass-clef A and B-flat bass clarinet identity/short-name distinctions, French
trait strings and CLDR integer plural selection in five languages at
0, 1, 2, 5, 11, 21, 22 and 25. The pinned source uses 3 French and 4 Russian
and Polish plural slots; tests use these actual slot orders, rather than
the older Qt 2/3-form tables. The UI picker, Mixer and printed staff
comparison for the two clarinet variants remains for the next GUI run.

### Additional French and German UI batch

Added 325 French and 324 German port-only labels, including note entry,
properties, mixer, sound downloads, file handling, docking, reading mode
and panel controls. The three remaining German contextual plain entries
and one invalid plural record were corrected in supplements; the original
German catalog now has no missing runtime values. French has 925 and German
933 missing port-specific labels; both have all 10,595 original records.
Across all locales 34,538 gaps have been resolved; 455,546 remain.

### French and German port dictionaries completed

The next reviewed translation batch filled all remaining 925 French
and 933 German port entries (1,858 total), retaining context-specific
musical terminology, technical format arguments, unit abbreviations and
intentional invariant names. Russian, French, German and both English
regional variants now have no missing catalog entries. All 69 external
packs decode successfully; tests explicitly require every French and
German native overlay key to be present. The French contextual pack
still matches all 10,595 official TS identities and values/forms. Source
English plus these five translated locales are catalog-complete. This
does not certify every visual screen or physical Android device.

Cumulative count: 36,396 gaps resolved, 453,688 missing records in the
remaining locales. Next priorities: Spanish, Turkish, Dutch and other
relatively complete upstream catalogs, while continuing to support all
70 translated locales.

### Spanish and Turkish port dictionaries completed

Filled the 1,281 Spanish and 1,302 Turkish missing port entries, including
music-symbol terminology, compact interface labels, file/download errors,
instrument families and tutorial labels. Both complete official catalogs
already had all 10,595 contextual records. Added independent assertions that
every port and original record in the resulting Spanish and Turkish packs
is populated. Preserved existing official TS text and placeholder identities.

Additionally filled 70 remaining official records (63 plain and 7 plural)
across Dutch, Danish, Finnish, Swedish, Swedish (Sweden), Simplified Chinese
and Japanese, including context-specific instrument descriptions and missing
plural forms. Those seven upstream catalogs are now complete but have
remaining native port-specific labels. All 69 packs still decode and the
French source-catalog test remains exact. No localized Android APK or
live-UI test was performed in this batch. 39,049 gaps resolved overall;
451,035 remain. Next: Dutch and Danish port dictionaries, then Finnish,
Swedish (regional reuse), Simplified Chinese and Japanese.

### Dutch, Danish and Swedish port dictionaries completed

The 23:45 Moscow batch filled the remaining 1,274 Dutch, 1,273 Danish,
1,283 Swedish and 1,301 Swedish (Sweden) port-specific entries, a total
of 5,131. Swedish and its Swedish regional variant use a reviewed
shared translation for missing keys only; neither existing original
translations nor existing overlay translations were overwritten.
All four locales now have 10,595 original records and 4,028 port keys
populated. Added `localization/apply_reviewed_port_batch.py` to import
explicit multilingual, pipe-delimited batches with locale/identity,
placeholder and concatenation whitespace validation, atomic writes and
no overwrite of existing entries. The importer uses the domain as part
of the key, so e.g. the instrument name and a UI command are not conflated.

Cumulative 44,180 gaps resolved, 445,904 remain. The eight distinct non-English
languages Russian, French, German, Spanish, Turkish, Dutch, Danish and
Swedish (Swedish regional variants are counted separately as locale packs) plus English regional variants
are complete in the source dictionaries. This remains source-level
coverage rather than native-speaker visual quality certification.
Next: Finnish, Simplified Chinese and Japanese port overlays.

### Finnish, Simplified Chinese and Japanese port dictionaries completed

Filled the remaining 1,281 Finnish, 1,342 Simplified Chinese and 1,769
Japanese port-key gaps (4,392 total). The Japanese case benefited from
context-specific upstream translation memory: 471 generic instrument
picker keys had conflicting English long/short names but all exact
upstream trackName references agreed on the Japanese translated label.
Imported the consensus trackName as a separate native-overlay supplement
with its reference IDs, leaving original contextual names and printed
labels intact. The one remaining Japanese generic instrument key
(Guitar) and the UI labels were explicitly translated. All three locales
now have nonempty values for all 10,595 original and 4,028 port records.
This does not imply that official source-identical translations are all
intended to be localized or that every rendered screen is verified.
Added Japanese regression checks for accordion and guitar names to
ensure the correct translated picker labels are retrieved.

48,572 missing records resolved cumulatively, 441,512 remain.
Next: Czech, Polish, Korean, Slovenian, then Portuguese and other
remaining locales (original contextual gaps and port labels).

### Czech, Polish and Korean upstream completion and native overlay progress

Completed all remaining original contextual plain records and plural records
for Czech (86 plain and 3 plural), Polish (248 plain and 9 plural), and
Korean (241 plain and 9 plural). The original instrument-description and
instrument-family entries, conversion workflow messages, audio and cloud
errors, and plural forms were filled in supplements without changing the
official TS files. The native plural records use four forms for Czech and
Polish, one for Korean, as required by the runtime rules.

Also filled 920 Czech, 952 Polish and 952 Korean native port gaps, including
instrument names, the inspector and style properties, file and MIDI errors,
docking/reading mode, playback, download controls and tutorials. The
remaining native-overlay gaps are 382 Czech, 384 Polish and 413 Korean.
All 10,595 original source records are now populated for these three locales;
the native UI dictionaries are not yet complete and the updated GUI has
not been visually or physically tested. Continue with the remaining native
labels before moving to Slovenian and Portuguese.

Cumulative result: 51,992 of the initial 490,084 gaps resolved; 438,092
remain (283,438 original plain, 14,369 original plural, 140,285 native
port keys). This batch resolved 3,420 gaps, including resolution through
the newly supplied exact contextual translations.

### Czech, Polish, Korean and Slovenian dictionaries completed

Completed the final 382 Czech, 384 Polish and 413 Korean native overlay
gaps. The Slovenian catalog gained 250 original plain records, 12 plural
records and 1,375 native overlay records, including instrument descriptions,
guitar techniques, file and playback workflows, and inspector/style labels.
All four locales now have 10,595 original records and 4,028 port keys
populated. Expanded C++ pack assertions to require each of these locales'
overlay keys and plural forms; Czech, Polish and Slovenian have four forms
and Korean has one. Reading-mode labels are explicitly checked. The
original TS files remain unchanged; native-speaker and on-device visual
QA remain separate from dictionary/decoder coverage.

Cumulative 54,808 of 490,084 initial gaps resolved, 435,276 remain.
Next: Portuguese and Brazilian Portuguese, Catalan and Valencian, Italian,
Romanian, and the other incomplete upstream catalogs.

### European and Brazilian Portuguese dictionaries completed

Filled the remaining 475 Portuguese and 473 Brazilian Portuguese original
plain records, 17 original plural records in each, plus 1,345 and 1,348
native port keys respectively. Shared translations are used where idiomatic
in both variants; variant-specific terminology is preserved (ficheiro /
arquivo, guardar / salvar, transferência / download, traço de união /
barra de ligação, and related established terms). The original official
tables are unchanged. The negative-octave pitch labels retain the same
letter notation as adjacent octave labels. Restored the three-form
plural records and preserved all localized numeric placeholders %Ln.
Added native pack assertions for complete original and overlay records,
reading mode, and variant-specific download/save terminology.

Cumulative 58,483 of 490,084 initial gaps resolved; 431,601 remain.
This is dictionary completeness, not a new localized APK or visual/device
certification. Next: Catalan and Valencian, then Italian and Romanian.

While reviewing Portuguese plurals, identified a Qt-free runtime bug:
%Ln was left unchanged although %n was substituted. Both forms are now
replaced by the selected count, with positional arguments preserved.
The standalone C++ substitution regression passed. %Ln currently uses
ungrouped decimal digits, rather than locale-specific separators; the
native controller regression is added for the next full GUI build.

### Catalan and Valencian original catalogs completed

The remaining 467 Catalan and 472 Valencian original plain entries and
19 plural records in each now have values. All upstream IDs (10,595)
are populated. Existing upstream translations remain untouched.
Reviewed variant-dependent terms include afegeix/afig, desa/guarda,
obre/obri, amplada/amplària and mida/grandària. Native overlays remain
in progress: 1,155 Catalan and 1,143 Valencian keys are still missing.
Added decoder assertions for both complete original catalogs and their
two-form plural records, along with the native Add instruments label.
No visual certification or localized APK is implied.

Cumulative 59,878 of 490,084 initial gaps resolved; 430,206 remain.

### Catalan and Valencian native overlays completed

Filled the remaining 1,155 Catalan and 1,143 Valencian interface keys.
Both locales now have all 10,595 original entries and all 4,028 port
keys populated. Regional conventions distinguish save, open, download,
size, width, paste, search and command verbs where appropriate.
Added native decoder assertions for all overlay IDs and reading-mode and
download labels. Existing original TS dictionaries remain unchanged.
This is populated-catalog coverage; visual and native-speaker review
still remain before release.

Cumulative 62,176 of 490,084 initial gaps resolved; 427,908 remain.

### Italian catalog and port overlay completed

Added the remaining 612 original plain and 16 original plural records,
plus 1,400 native port keys. Italian now has all 10,595 original records
and 4,028 port keys populated. Retained established terminology such as
rigo, travatura, stanghetta, legatura di portamento and legatura di
valore. Preserved international instrument names and notation labels
where appropriate. Added assertions for the full Italian overlay,
upstream plain and three-form plural data and download/reading labels.
Original TS files are unchanged; visual/native-speaker QA is separate.

Cumulative 64,204 of 490,084 initial gaps resolved; 425,880 remain.

### Romanian catalog and port overlay completed

Filled the remaining 820 original plain records and 1,502 native port
keys. The Romanian original plural table had no missing entries.
All 10,595 upstream identities and 4,028 overlay keys now have values.
Parallel instrument descriptions were translated from explicit families
and pitch/interval templates; reviewed instrument short names against
their disambiguation, retaining international names where appropriate.
Native labels retain Romanian terminology for partitură, portativ,
ligatură, bară de măsură, pauză, and versuri. Added decoder assertions
for completeness, three plural forms, reading mode and sound downloads.
No original TS edits, new APK, or visual certification.

Cumulative 66,526 of 490,084 initial gaps resolved; 423,558 remain.

### Norwegian Bokmål catalog and port overlay completed

Filled 1,039 original plain records, 196 original plural records and
1,453 native port keys. All 10,595 upstream identities and 4,028
overlay keys now have values. Reviewed two-form plurals and capitalized
element labels, exact flag and text-property families, instrument
abbreviations with disambiguation and native touch/playback labels.
Preserved official TS data and international terms; structural coverage
does not constitute visual testing or native-speaker certification.

Cumulative 69,214 of 490,084 initial gaps resolved; 420,870 remain.
Remaining: 278,830 original plain, 14,073 plural and 127,967 port.

### Traditional Chinese (Hong Kong and Taiwan) catalogs populated

Filled Hong Kong's remaining 1,364 original plain, 312 plural and
1,527 native port gaps and Taiwan's 1,363 plain, 312 plural and 1,547
port gaps. Used exact identity/context transfer from the populated
Simplified Chinese catalog, deterministic Traditional Chinese script
conversion (OpenCC s2hk / s2twp), and regional terminology adaptation,
not freeform machine translation. Existing official TS text is preserved.
Reviewed targeted alternatives for notation labels, fret diagrams,
reading/playback/sound downloads, save terminology, and plural names.
Preserved technical placeholders and explicit number markers and verified
HTML tag equivalence for transferred records. Explicit native overrides
correct Open, Save As and Hong Kong's musical Voice label without
altering upstream TS catalogs. The regional supplements identify their
exact-identity conversion provenance. Further contextual/native-speaker
review and font/layout testing are required, especially for longer
converted descriptions and Traditional Chinese glyph coverage.

Cumulative 75,639 of 490,084 initial gaps resolved; 414,445 remain:
276,103 original plain, 13,449 plural, and 124,893 native port keys.

### Asturian original catalog completed; native overlay in progress

Populated all 1,277 missing original plain records and 261 plural
records, using Asturian rather than mechanically copying Spanish.
Reviewed two-form plurals, property and flag families, instrument
labels, display and editing terminology (pentagrama, partitura,
compás, amestar, esfacer, llinia, lletres, soníu). Resolved 611 of
1,518 native gaps through matching original identities and a direct
367-key native batch, including sound downloads, reading and language
availability. Native overlay still has 907 missing keys. The
structural check preserves number placeholders and HTML markup;
native-speaking review and device/visual verification are separate.

Cumulative 77,788 of 490,084 initial gaps resolved; 412,296 remain.

### Asturian overlay completed; Faroese in progress

Filled all 907 remaining Asturian port labels. The full 10,595 original
and 4,028 native identities are populated, including reading mode,
panel docking, layout, playback, help and file workflows. Added a
decoder completeness guard for Asturian's full overlay.

For Faroese, added 733 original plain, 230 plural and 178 native keys
(including 44 explicit native labels). Preserved original TS translations
and used the existing terms nótablað, nótalinja, takt, raddskrá, rødd,
kíli, bjálki, legatobogi and avspæling. Reviewed exact flag, property,
instrument and two-form plural families. Original plural entries are
complete; 714 original plain and 1,356 native records remain. Added
decoder checks for Faroese plural coverage and reading/download labels.
This is structural/dictionary coverage, with linguistic and visual
review still needed. No localized GUI or APK was tested.

Cumulative 79,836 of 490,084 initial gaps resolved; 410,248 remain
(274,093 original plain, 12,958 plural and 123,197 native port).

### Faroese original catalog completed; overlay advanced

Filled the remaining 714 original records (all 10,595 original
identities, including plurals, now have values). A further 342 native
entries were resolved, including 230 explicitly supplied port labels.
Reviewed instrument descriptions, historical notation names, editing,
error-dialog placeholders and HTML, playback/clef and barline controls,
and initial A–C native labels. International proper names and units
remain invariant where appropriate. Added an original decoder coverage
guard for Faroese. 1,014 native overlay gaps remain. This is structural
coverage, not native-speaker certification or visual/device QA.

Cumulative 80,892 of 490,084 initial gaps resolved; 409,192 remain
(273,379 original plain, 12,958 plural and 122,855 native port).

### Faroese overlay completed; Hungarian started

Filled the remaining 1,014 Faroese native port records. The full
10,595 upstream identities and 4,028 native identities are now
populated. Added the decoder guard for the whole overlay and reviewed
the fragmented help text around opening the Amazing Grace example,
along with panel, playback, style, error, MIDI and reading controls.
Faroese passed the 69-package decoder and existing French reference
tests; linguistic and device/visual validation are still separate.

Hungarian: supplied all 310 missing original plural records using
two forms, consistent with the existing Hungarian TS plural entries
and singular nouns after explicit numbers. Translated 218 original
plain records and thereby resolved 36 native overlay gaps. Key
terminology follows existing Hungarian labels (kottasor, sorcsoport,
akkordábra, N-ola, ciffer, átkötőív). Remaining Hungarian gaps:
1,443 plain, zero plural, 1,514 native. The full set is not yet
linguistically or visually validated.

Cumulative 82,470 of 490,084 initial gaps resolved; 407,614 remain
(273,161 original plain, 12,648 plural and 121,805 native port).

### Hungarian original catalog completed; overlay advanced

Filled all 1,443 remaining Hungarian original plain entries: the
10,595 upstream identities now have values, including plural forms.
Reviewed the property families (begin/end/continue), combining flags,
international instrument abbreviations, historical mensural terms,
microtonal symbol descriptions, layout and conversion dialogs, and
notation terms consistent with the existing catalog. A further 432
native entries were resolved, 193 of them explicit native labels
including reading mode, audio downloads and language availability.
1,082 native gaps remain. Added Hungarian full-original decoder
coverage and key native label assertions. Technical coverage does not
certify linguistic quality or visual/device behavior.

Cumulative 84,345 of 490,084 initial gaps resolved; 405,739 remain
(271,718 original plain, 12,648 plural and 121,373 native port).

### Hungarian overlay completed; Afrikaans in progress

Filled all 1,082 remaining native Hungarian keys (10,595 upstream
identities and 4,028 port identities now populated). Refined 32
combining-flag descriptions using Hungarian note-duration terms
and distinct up/down/straight variants. Covered all native editing,
reading, sound, MIDI, layout, error and help entries. Added the
whole-overlay decoder guard; all packages and French oracle passed
before beginning Afrikaans. Visual and native-speaker review remain.

Afrikaans: populated 216 original plain records and all 311
missing plural identities with two forms. Matching upstream
identities resolved 31 native keys. Terminology follows existing
Afrikaans labels (notebalk, partituur, maat, maatstreep, stelsel,
tydmaatteken, toonsoortteken, fraseringsboog, bindboog, greepborddiagram,
onreëlmatige nootgroep, oefenmerk). Preserved exact placeholders and
HTML tags; added a decoder guard for all Afrikaans plural entries.
Remaining Afrikaans: 1,644 original plain, 0 plural, 1,558 native.

Cumulative 85,985 of 490,084 initial gaps resolved; 404,099 remain
(271,502 original plain, 12,337 plural and 120,260 native port).

### Afrikaans property families and original C–D entries

Resolved 566 additional original plain records, including system,
staff, line, note, text and playback property labels, all combining
flag variants, mensural names, instrument and dialog text, plus 124
native gaps by exact identity matching. Kept the original TS files
unchanged and retained the established notebalk/partituur terminology.
1,078 Afrikaans original plain and 1,434 native entries remain;
plural entries remain fully populated.

Cumulative 86,675 of 490,084 initial gaps resolved; 403,409 remain
(270,936 original plain, 12,337 plural and 120,136 native port).

### Afrikaans original E–P entries

Reviewed 496 additional original plain entries covering file and
cloud dialogues, fretboard and engraving controls, instrument
names and descriptions, note input, system locks, and line and text
alignment. Exact upstream identity matching filled 96 native keys.
Afrikaans now has 582 original plain, 0 plural and 1,338 native
entries remaining. No original TS edits.

Cumulative 87,267 of 490,084 initial gaps resolved; 402,817 remain
(270,440 original plain, 12,337 plural and 120,040 native port).

### Afrikaans catalog completed

Completed all 582 outstanding upstream plain entries, including interface
messages, instrument descriptions, repeats and notation properties. Exact
identity matching filled 71 native entries; the remaining 1,267 native
labels received reviewed Afrikaans text (editing, playback, engraving,
menus, errors, exports, settings and help). All 10,595 original identities
and 4,028 native keys now have nonempty values. Original TS files unchanged;
proper names, units and technical invariants retained, and plural forms
continue to be verified. Whole-catalog decoder guards and representative
Afrikaans UI lookups added. Visual/native-speaker QA is outstanding.

Cumulative 89,187 of 490,084 initial gaps resolved; 400,897 remain
(269,858 original plain, 12,337 plural and 118,702 native port).
31 of 70 locale catalogs now have no missing values.

29 Dec v65 package manager: added 13 actual General MIDI sound library names and three generic package state/error strings to the unified table. Existing 4,028 mapping records and IDs were preserved byte-for-byte, including the reviewed Vibrato and pt identity overrides. All 31 ready locale catalogs have all 16 new keys populated; Russian uses the native baseline, 30 external ready catalogs use reviewed contextual supplements. 14,639 total rows (10,595 original + 4,044 port), 31 complete catalogs; 269,858 original plain + 12,337 plural + 119,326 port gaps remain (624 new gaps across the 39 not-yet-complete locales). All 70 underlying tables retained. Complete catalog manifest now 17,818,667 raw bytes in 30 external packs, fingerprint ee0c5dd18af74dda; publication not authorized yet.

### Next release: Russian as a downloadable pack

English is the only embedded/source locale. The Russian enum remains numeric ID 2, its full existing catalog and translation identity are preserved, and its displayed native name is Русский. The offline start path remains English if the selected locale pack is absent. Existing preference files retain their selected language and the package manager offers the missing locale, including Russian, without a background transfer. Installation and removal reuse the same verified MSLP2 package, SHA-256, private cache, and selection logic as other languages. Build tests explicitly stage language assets (not the production APK). Regenerate the release package header and upload verified packs under a new authorized immutable tag before publishing; do not mutate a previous release.

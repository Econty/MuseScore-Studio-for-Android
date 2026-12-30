# Unified downloads for the first staged localization release

Target v2026.12.65: 31 fully populated original locale catalogs, including
compiled Russian and two English variants, plus the built-in English
fallback. The first release makes only completed catalog locales available;
keep all 70 source registries and persisted numeric language IDs for future
incremental release waves.

`localization/release_package_catalog.py` reads the exact staged MSLP2
pack report and coverage file, validates record counts, version fingerprint,
locale, payload CRC and exact file size, computes SHA-256, exports the 30
complete external packs and a manifest, and generates the C++ catalog.
The v2026.12.65 language pack set is 17,820,241 bytes total, with immutable GitHub tag `lang-v2026.12.65`. Publication validates the exact raw GitHub URLs, sizes and SHA-256 before making the app release available. The app always uses the GitHub origin, not a temporary transfer service.
Do not copy external language packs into the APK by default. Continue to
stage all 70 for development and full-language decoder QA.

```sh
python ports/android/localization/stage_language_packs.py /tmp/full-language-assets --report
python ports/android/localization/release_package_catalog.py /tmp/full-language-assets /tmp/release-language-packs-v65 --version v2026.12.65
g++ -std=c++20 -DNO_QT_SUPPORT -Isrc/framework ports/android/tests/package_catalog.cpp -o /tmp/package-catalog-test
/tmp/package-catalog-test /tmp/release-language-packs-v65
```

The C++ package catalog provides common stable typed IDs, package version,
filename, bytes, digest, validated URL and safe component rules, deduplicated
selection and exact total bytes. Preserve existing audio cache location
`sounds/ms-basic-1`; language files belong in private
`localization/<packFingerprint>/<locale>.mlp`. For upcoming releases, English alone works without downloads; Russian is an ordinary downloadable locale. Completed translations need verified
LanguagePack::decode and SHA-256 before installation or activation.

Common transfer worker implemented: Android JNI HTTPS retains the existing
transport; Linux uses libcurl TLS (certificate/hostname validation, no redirects,
exact Content-Range) and OpenSSL SHA-256. Both use the same PackageDownload
queue and packageTransfer::install transaction with four workers, deduplicated
typed IDs, per-item phase/bytes/status and aggregate progress. Interrupted
partial files are kept, resumed only at their exact offsets, restarted once
if Range is ignored, and permanently failed after bounded retry; lock and
file descriptors reject symlinks, check storage, verify exact SHA and language
fingerprint/CRC/each required value before fsync and atomic replacement.
Independent failed items do not stop valid unrelated downloads.
The former automatic playback/export sound workflow calls the same worker.
Real Linux HTTPS download of existing 117,162-byte SF3 package verified with
the exact manifest digest; local fixture tests cover pause/resume, corrupt
data, cached offline reuse, Range rewind, bounded failures, invalid language
even when new SHA matches, and symlink rejection. Android JNI syntax checked
against official Android headers. Language activation reads the verified
private cache before the opt-in bundled asset fallback. The release staging
script no longer bundles external language files; explicit developer
MUSE_BUNDLE_LOCALES=1 enables the original full test pack set.
The preferences and common Downloads dialog now share category tabs,
scroll rails, individual and all selection, byte totals, progress, pause/resume
and installed-language activation; instrument-name search maps to physical
sound bundles. Only ready catalog locales appear in language selection.
The dialog is still under integration: no visual approval, physical Android
test, or live published language download yet. The Linux runner has an
explicit non-production MUSE_PACKAGE_FIXTURE_TEST option; local exact language
pack files can demonstrate real transfer/install/activation with no public
hosting. Package display labels and error/empty state wording need localization
audit before final release, and the complete UI needs cold-start/resize/touch
and actual screenshot verification.

Await actual visual approvals: requested screenshots of both tabs,
multi-selection and download progress in light and dark themes; user
will approve or request a redesign. Do not publish/release automatically.

Private integration runner (not production; configure with
`-DMUSE_PACKAGE_FIXTURE_TEST=ON`):

```sh
SDL_VIDEODRIVER=offscreen ALSOFT_DRIVERS=null \
  MUSE_PACKAGE_FIXTURE_DIR=/tmp/release-language-packs-v65 \
  MUSE_LINUX_UI_VERIFY_PACKAGES=/tmp/native-package-screens \
  build-linux/app/musescore_linux build-linux/assets /tmp/package-test-profile
```

The runner captures actual GLES framebuffer PPM images before buffer swap,
checks the rendered buttons' action metadata, selects all, selects visible
individual locale rows, exercises pause/resume on actual fixture bytes,
validates installation and language activation, and emits STARTUP_FRAME
and STARTUP_EDITOR timings measured from native Activity construction.
The fixture option does not bypass hash checks and must remain disabled
in release builds. Tests must pass before screenshots are sent as results.

29 Dec integrated result: configured full native Linux build completed
434-target build (incremental cache resumed after restoring missing sparse
framework headers), then actual SDL offscreen GLES fixture smoke passed.
Native screenshots in both themes, real per-item and aggregate progress,
two distinct locale files paused before either installed, resumed from
partial files, installed with verified digest and activated by clicking
an actual rendered row. Preference persisted. Linux HTTPS sound transfer
was separately tested against the existing public 117,162-byte library.
The user reviewed the screenshots and requested a visual redesign;
maintain functionality while revising appearance. No public release.

10:43 user review: wanted each download tile itself to fill gradually,
not a thin bottom progress rail. Implemented a neutral selected tile,
rounded clipped full-height accent fill animated toward actual received
bytes (resets immediately if Range restart decreases confirmed bytes).
The aggregate footer remains separate. Rebuilding/retest in progress;
do not treat first screenshot set as approved.

10:45–10:55 user refinements: borderless alternating tonal cards, full-height
left-to-right progress fill, speaker/globe icons alongside category words,
and the exact Preferences checkbox component. Extracted shared drawCheckbox
with the same 20x20 rounded compact field and 15px actual MuseScore icon
font. Replaced individual checkbox drawings in Preferences, packages,
Inspector, selection filter (including mixed state), staff/style dialogs
and toolbar customization. Dedicated semantic theme colors match the
explicit Preferences palette in light/dark/high contrast; unit comparison
against interfaceColor passed. Menu selection indicators are intentionally
not square checkboxes. Direct rectangle audit now 130, one obsolete partial
checkbox line removed. Native Linux rebuilt and reran actual package
fixture: PASS, all tile states, download pause/resume/verify/activate, select
all and clear. Actual screenshots of revised light/dark tabs and full tile
fill delivered to user, awaiting design approval. No release.

11:13 user refinement: installed rows sorted above remaining alphabetically, no checkboxes for installed rows; remove the proposed right-side circular check badge at explicit user request. Installed label alone conveys success. Sorting uses a generated root-alphabet diacritic/case fold key (Latin, Cyrillic, Greek; other scripts deterministic Unicode order), stable installed snapshot and no new runtime dependency; exact per-locale ICU ordering is not claimed. Test of sorted installed group and interactive splash passed before removing badge; new visual rebuild pending. New package labels and generic error terms reviewed in all 31 ready locale catalogs; generated current external catalog fingerprint ee0c5dd18af74dda, 17,820,241 bytes.

## Optional VST3 module downloads (private v67 integration)

Downloads has a third VST3 category using the existing package selection,
verified transfer, pause/resume, full-tile progress, and removal workflow.
The trusted catalog is generated from `vst3/packages.json`. Its initial
catalog is intentionally empty: no reviewed downloadable third-party release
asset or verified redistribution rights have been supplied. Builds without
the VST3 host show “VST3 unavailable”; no incompatible binary can be selected
or installed. A private self-authored test on physical Android ARM64 passed
the native SHA-256/class/parameter/audio tests, including rejection of a
writable executable payload. This is not a claim of arbitrary plug-in
compatibility or completion of all desktop VST3 APIs.

Linux x86_64 is enabled only with the local MIT Steinberg SDK build option.
Android arm64-v8a requires both a local official SDK and explicit
MUSE_ANDROID_VST3_SIDELOAD=ON. Default Android and Play builds remain disabled.
The build script recognizes MUSE_ANDROID_VST3_SIDELOAD=1 and
MUSE_NATIVE_VST3_SDK=/private/local/vst3sdk. MUSE_ANDROID_PLAY_DISTRIBUTION=1
conflicts with external native module downloads: Google Play disallows
downloading executable code from outside Play. If a Play version eventually
offers authorized modules separately, use Play Feature Delivery instead.

Each catalog entry has a stable numeric ID, published product name, version and
immutable release tag, exact filename, SHA-256, byte count, OS, ABI, SPDX license
identifier and HTTPS license/redistribution evidence URLs. The plugin file must
be a reviewed standalone ELF64 shared object with a .vst3 suffix; archives and
bundle extraction aren't supported. Android binaries must be true Bionic NDK
arm64-v8a modules with target API <=30 and 16 KiB-capable load segments, not
desktop ARM Linux/glibc modules or Windows DLLs. Avoid private/deprecated
dependencies; audit dependencies and executable behavior before approval.
Catalog entries are restricted to the project's existing HTTPS package origin;
never populate from arbitrary user-supplied URLs. Modules are stored at
appRoot/vst3/<platform>/<abi>/<filename>.vst3, not bundled in the main APK.

Transfer stage keeps the ordinary resumable .part file out of the host's
loader. Final publication copies into a newly created read-only (0400)
private file before writing through an existing FD, hashes and validates the
result, fsyncs and atomically renames it. Host checks the catalog digest again
before dlopen; on Android Java MessageDigest and android_dlopen_ext use the
same verified read-only FD. Files can be removed via the managed package
workflow; no arbitrary executable paths are accepted. Digest and ELF format
checks do not sandbox code; the catalog must only include reviewed,
redistributable modules. Generic current host supports tested stereo
zero-latency multi-instance insert effects, normalized parameter controls
and bypass; full vendor GUIs, VST instruments, arbitrary multibus and
opaque preset state remain out of scope.

To regenerate the reviewed catalog and verify offline module payloads:
```sh
python ports/android/vst3/generate_catalog.py --files /private/reviewed-vst3-release
```
The initial empty catalog is reproducible with no external files. Tests use
a locally compiled synthetic shared object only, without invoking or loading
it; it is not exposed as a real plugin or published. Compile both enabled and
disabled test variants:
```sh
printf 'int fixture(void){return 73;}\n' >/tmp/vst3_fixture_test.c
cc -shared -fPIC /tmp/vst3_fixture_test.c -o /tmp/vst3_fixture_test.vst3
g++ -std=c++20 -DNO_QT_SUPPORT ports/android/tests/vst3_packages.cpp -lcrypto -o /tmp/vst3-disabled
/tmp/vst3-disabled
g++ -std=c++20 -DNO_QT_SUPPORT -DMUSE_VST3_HOST ports/android/tests/vst3_packages.cpp -lcrypto -o /tmp/vst3-enabled
/tmp/vst3-enabled /tmp/vst3_fixture_test.vst3
```

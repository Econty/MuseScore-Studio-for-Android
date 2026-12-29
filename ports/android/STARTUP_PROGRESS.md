# Responsive startup for the next port release

The old splash first painted successfully and then synchronously invoked the
entire engraving initialization on the next render frame, so its ribbons
froze until all assets, fonts, engine services and instruments had loaded.

The new flow starts a CPU-only std::async worker after the first visible
splash frame. Asset loading reports actual file counts; template parsing,
service registration, font/engraving initialization and instrument loading
report real module boundaries. The worker never touches JNI Activity calls,
GL resources, the splash scene, or mutable ScoreActivity/ScoreSession state.
The rendering thread polls without waiting and continues animating. After
joining the completed worker, the UI thread restores workspace and handles
launch document on separate frames; an externally opened large score can
still require an expensive layout pass, which is a separate optimization.
The worker joins before destruction of its owning Activity/AssetManager.
No UI-font resolver is bound until the complete engine is ready; a GL
context replacement during loading continues using the visual-only bootstrap.

The progress bar uses counts of completed modules (equal weighting) and
actual asset count within the asset stage, not elapsed-time estimates.
All stage labels are generated using existing reviewed UI translation IDs
from the same canonical table. 32 small alpha atlases (base English and 31
ready locale catalogs) provide labels and digits before the font engine is
available; the GLES renderer applies the actual theme color. Combined
source images are approximately 514 KB; no new bundled font files are
required. Atlas images are excluded from the engraving asset index to
avoid loading all of them into memory at startup.
Triple taps queue departure until ready, and idle departure may not reveal
an uninitialized editor. A short ready frame shows 100%. User-disabled
splash skips the ribbons but still displays real startup progress.

The atomic progress model regression passed; shared GLES renderer syntax
and rectangle audit passed. The full engine/Activity code and actual
cross-thread initialization/lifecycle need a full Linux native UI and
physical Android test before shipping. Verify cold-start frame times
during asset and engine loading, early triple taps, exiting/recreating
the surface mid-load, dark/light, disabled splash, errors, score-file
launch and shutdown. Existing lifecycle regression now pumps frames until
the asynchronous engine is ready. Do not claim physical frame-rate or
complete engine thread correctness until these integration tests pass.

Android visibility gate: the platform's exit/focus notification can arrive
late (the existing Java fallback waits up to 550 ms after focus). The
native scene now initializes once and advances time as soon as a frame
successfully submits, even underneath the system splash. Engine preparation
starts on the following frame. Only the idle departure timer still waits
for confirmed visibility; the scene no longer resets/freeze-repeats while
waiting for that signal. Context recreation preserves the initial-frame
state and resets frame delta to avoid a large jump.
For physical-device timing, record separately process/activity startup to
first visible moving ribbon, maximum inter-frame gap, and first interactive
editor. The Linux test-only swap trace can compare stable/candidate native
SDL buffer submissions on the same machine; it is not a substitute for
Android's actual surface and focus timing.

29 Dec Linux integration: the actual native runner completed startup;
the surface was replaced during asynchronous engine init and again after
readiness. Actual glyph/probe raster survived both tested states
(962 text pixels, 81 icon pixels, within two RGB quantization steps).
Progress was captured from the real framebuffer, including logo.

Two comparable fresh-profile offscreen Mesa software renderer runs per
version, using a preload shim recording actual SDL buffer submissions,
compared release v64 (verified release archive) and candidate v65.
First-to-second frame gap: v64 839.1/341.9 ms, v65 27.4/21.3 ms.
Longest first-2-second gap: v64 839.1/381.7 ms, v65 248.8/210.1 ms.
Median early gap: v64 29.9/27.9 ms, v65 31.3/27.9 ms.
First submitted frame itself: v64 666.2/580.1 ms, v65 1547.2/902.4 ms;
this regression and residual spikes require additional optimization.
Actual editor readiness in fixture is affected by intentional departure
animation and software rendering; no physical Android result or claim of
perfectly smooth startup. Scripts tests/startup_swap_trace.c and
tests/compare_startup_swaps.py preserve repeatable native measurements.

10:59–11:13 user refinements: align bar, link tiles and version information exactly to visible alpha bounds of original logo (both 936x164 PNGs); actual Linux finger-input test passed ribbon hit, sound, drag and triple tap and real screenshots delivered. Then remove bar dividers, use 12px scaled rounded continuous rail, compact Noto Sans digit advances from actual font metrics, animate real module labels via short vertical crossfade and ease confirmed progress. Versions moved inside their respective site/GitHub links, both tiles slightly raised/taller (66 scaled). Latest visual revision awaiting real recompile/retest; all source layout/scene tests passed before last small size change.

11:28 design refinement: both website/version tiles now sit directly below
the developer credit, with a shared 12-scaled-unit gap on either orientation;
once initialization completes they replace the progress indicator and fade
in, rather than overlap it. Invisible link hit targets are disabled during
loading. Geometry, alignment, bounds and original interactive scene tests
passed across five screen sizes. Full native visual retest pending after
cloud build environment was reprovisioned.

11:42 user reverted link tile placement to the earlier lower row; preserve equal widths, versions inside, 66-unit height, no overlap with progress. Retain readiness guard for hidden links.

12:10 user approved reference-style branded link cards: lower compact cyan MuseScore.org and lavender GitHub glass gradients, original mark on the left, bold names, localized engine/port versions in the second line. All theme colors explicit, high-contrast palette retained, geometry regression passes in five sizes. GitHub mark from official Octicons (MIT notice packaged); MuseScore symbol from existing official wordmark.

12:27 actual complete Linux build (434/434), both light and dark real framebuffer captures and fixture tests PASS; native touchscreen-style pluck, drag, triple tap and verified Downloads catalog/install/remove/activation passed with new branded cards and updated 4045 keys.

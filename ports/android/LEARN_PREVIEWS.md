# Lesson thumbnail prefetch

The earlier app started LessonCovers only after switching to Learn, and never
persisted successful thumbnails. The Android startup path now begins an
asynchronous prefetch when the splash completes and video lessons are
enabled. The worker reads every verified cached JPEG first, even if the
network is unavailable, then requests only missing official video thumbnails.
Cache keys are validated 11-character video IDs, byte and dimensions are
bounded, the image is fully decoded before caching, writes are atomic.
The worker holds no Activity or GL objects; optional failures do not crash
the editor. It stops after three consecutive connection errors, and allows
one further attempt after a 30-second cooldown only with Learn visible.
Disabled video lessons stop the background job. Existing cached thumbnails
remain available after app restarts without network; if the CDN is not
accessible at first launch, placeholders remain until a successful fetch.

Host cache bounds, ID validation, atomic write and offline read regression
passed, and the Android JNI downloader and HomeScreen translation units
passed C++ syntax checks. Actual Android first launch, blocked network and
relaunch verification are still needed.

## Shared native runner and responsive layout (next release)
The Linux build previously compiled out the whole preview consumer and startup
call, and the worker exited when the simulated activity had no JVM. Both
platforms now use the same cache/producer/consumer and frame notifications;
the host uses bounded verified-HTTPS libcurl instead of JNI. A second official
YouTube image origin is tried if the first fails; one bad or unavailable image
does not suppress all subsequent images. Up to four concurrent small transfers
bring in the first row and remaining covers progressively, without blocking
the splash or UI; Android gives each lane its own JNI thread context. Fully offline first launches still
show honest placeholders; successfully loaded covers survive restarts.

Learn video rows now use a responsive equal-width grid: the count follows
logical viewport width and every full row fills the available width exactly,
leaving only the existing scrollbar inset. Score-library tile layout is
unchanged.

Host tests: all 34 catalog URLs returned HTTP 200 in an initial HTTP probe;
the shared two-origin fallback regression and complete real C++ HTTPS+JPEG
decode/disk-cache run passed for all 34. The cache safety regression and
grid checks over 4400 width/compact combinations passed. The original
sequential GUI test reached 31/34 after three minutes; the optimized
four-lane native Linux GUI run completed 34/34 on a fresh profile in 76
seconds, including startup and all three rendered scales. On an offline
relaunch with the HTTPS proxy deliberately unreachable it completed in one
second, all 34 covers available before opening Learn.

The native fixture runner `MUSE_LINUX_UI_VERIFY_LEARN=<output-directory>`
exercises the real Activity input queue and captures the actual 1280×800
GLES framebuffer at 120% (3 columns), 1:1 (4), and 50% (9); rightmost edges
matched the available content width at every scale. The first rendered
cover matched its actual JPEG at those scales (RGB mean absolute error
5.28, 4.26, 7.95 out of 255). Android/JNI syntax checks passed; physical
Android visual/network tests are still pending. Returning to Learn after
the retry cooldown allows another bounded retry if connectivity recovers.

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

# Gain (test plugin) — optional Android ARM64 VST3 module

A small, self-contained open-source test gain effect intended to verify the Android VST3 host. It is not a proprietary MuseFX plugin or commercial third-party effect. It is not bundled into the application. This exact 479,320-byte ARM64 module was previously verified on a physical Android device; the separate downloadable production catalog is under pre-release verification.

SHA-256: `4e45c50eb4cd9dfd4dc2403f06197acc82a177590da9567fa67f0daf47bb457a`.

Sources: `vst3_fixture.cpp` (GPL-3.0-only); Steinberg VST3 SDK root 9fad9770f2ae8542ab1a548a68c1ad1ac690abe0 and pluginterfaces 31d6eeba6daaa3e2a8bfbe3e7a90ca0b7fbfbc1c (MIT). License texts are supplied. Compiled with Android NDK r27d, arm64-v8a, API30, C++20, static C++ runtime, 16 KiB ELF load alignment. See the accompanying catalog entry and source for exact identity.

An authorized immutable package tag must contain `Gain.android-arm64.vst3` at its root for the verified downloader. The current local files are NOT published.

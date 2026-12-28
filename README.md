# Project landing page

This branch contains the static GitHub Pages website for the independent MuseScore Studio Android port. It uses the actual v2026.12.64 interface captures from the tagged source tree. The site's English and Russian versions are static HTML with shared CSS and a small optional JavaScript lightbox. The v2026.12.64 Android/Linux release is linked directly; the Windows preview remains pinned to v2026.12.63. The splash video plays on demand from the release MP4 asset. No server is required.

GitHub Pages source: branch `gh-pages`, folder `/`. 

When a new release is available, update the pinned download and screenshot URLs in both HTML files, the release status logic in site.js if the separate Windows preview changes, and applicable version metadata. The main project branch and release tags are not changed by website updates.

## Original visual resources

The project uses the APK launcher icon (ports/android/branding/launcher_fallback.png), the desktop application icon (share/icons/AppIcon/MS4_AppIcon_128x128.png), the MuseScore logotype (share/icons/musescore_logo_full.png), the MusescoreIcon.ttf icon font mapped using src/framework/ui/view/iconcodes.h, and the original Noto Sans font files from the official port sources, all pinned to v2026.12.63. This site identifies itself as an independent community port. Icons and logotype are original project assets; GPL-3.0 and corresponding font notices apply (see the pinned source tree). No claim of official affiliation is made.

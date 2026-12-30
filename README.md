# Project landing page

This branch contains the static GitHub Pages website for the independent MuseScore Studio Android port. It uses actual v2026.12.67 and historical v2026.12.64 interface captures from tagged source trees. The site's English and Russian versions are static HTML with shared CSS and a small optional JavaScript lightbox. The current v2026.12.67.1 Workspace & Navigator Hotfix Android/Linux releases are linked directly. The screenshots remain pinned to the verified v2026.12.67 and v2026.12.64 captures until updated hotfix screenshots are available. The live startup animation uses the actual v2026.12.64 C++ ribbon scene, GLES2 shaders, and original plucked-string synthesis compiled to WebAssembly. Both pages adapt to the browser’s light/dark preference. The interactive fan remains on screen until three quick taps or keyboard activations trigger its departure; tapping or dragging the strings plays them, and a single tap on the logo restarts the scene. The intro can be replayed from the website, requires a user gesture for audio, and safely bypasses itself for reduced-motion preferences, deep links and unsupported WebGL. The release MP4 remains available on GitHub Releases, not embedded on the site. No server is required.

GitHub Pages source: branch `gh-pages`, folder `/`. 

When a new release is available, update the pinned download and screenshot URLs in both HTML files, and applicable version metadata. Keep the stable favicon files rooted in this Pages branch. The main project branch and release tags are not changed by website updates.

## Original visual resources

The project uses the APK launcher icon (ports/android/branding/launcher_fallback.png), the desktop application icon (share/icons/AppIcon/MS4_AppIcon_128x128.png), the MuseScore logotype (share/icons/musescore_logo_full.png), the MusescoreIcon.ttf icon font mapped using src/framework/ui/view/iconcodes.h, and the original Noto Sans font files from the official port sources, from the tagged source tree; a local 288×288 current launcher PNG, ICO and Apple touch icon are served from this branch. This site identifies itself as an independent community port. Icons and logotype are original project assets; GPL-3.0 and corresponding font notices apply (see the pinned source tree). No claim of official affiliation is made.

## Browser splash

The four native source files in `splash/native/` are copied from the GPL-3.0-only v2026.12.64 source tag. `web.cpp` is the small WebGL adapter. Build the browser module with Emscripten 3.1.69 or a compatible version: `bash splash/build.sh`. The browser loads `engine.mjs` and `engine.wasm` from this same branch (no external runtime or video). Web Audio receives the same native original string PCM; the visible site remains ordinary static HTML for search engines and browsers without JavaScript. The two PNG logos come from that release’s branding directory. See the upstream and port license links in the site footer.

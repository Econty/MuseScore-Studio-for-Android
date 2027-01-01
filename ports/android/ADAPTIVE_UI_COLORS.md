# Adaptive interface colors
The native port uses one set of named roles in `app/ui_color_palette.h`.
Window chrome, menus, form controls, mixer, timeline, Home, downloads,
inspector and docking cues use those roles. The GLES provider caches the
resolved palette and rebuilds it only when the theme or accent changes.
The seven available accents are used consistently for selected, active,
hover, link and magnetic/focus states. Foreground/contrast checks cover all
three themes. Alternating rows keep distinguishable tones.

Sheet paper, exported pixels, real score colors, voice colors, VU meter
colors, piano keys, logo/brand artwork and actual color swatches are literal
content rather than chrome; don't map them through theme roles. Use
`ScopedLiteralColors` for nested literal paint, or the explicit image path.
Interactive score selection/carets use an accent contrasting against actual
paper; the underlying engraving and printed/exported colors are unchanged.
The animated splash has its own theme-aware scene palette; the progress and
error indicators use shared roles. Android's system-owned launch/IME theme
inherits the platform accent before the app's settings are loaded.

Run `tests/ui_color_audit.py` when adding UI; any new ordinary literal
must become a named role, not a new exception. The C++ palette test checks
all 21 theme/accent combinations and on-score overlay contrast.

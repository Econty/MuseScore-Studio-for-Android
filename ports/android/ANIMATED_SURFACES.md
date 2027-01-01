# Rounded window and menu animations

The diagnostic and regular v2026.12.64 had the same defect: a menu was
revealed by clipping a fully drawn menu using a rectangular scissor; a
closing modal was composited as an RGB rectangle copied from the final
framebuffer, including the pixels behind the rounded corners.

The next version uses the shared rounded contour for the live menu's
current reveal bounds, shadow and content clip. The animated edge now has
its own rounded radius. Content remains anchored to its normal layout.
The GLES stencil reserves the existing high clip bit for convex rounded
clips; nested rectangular clips, convex intersections and rectangular
mask holes preserve the low bits reserved for path filling. Nested
scissors reuse the rounded stencil without rebuilding it for each label.
The dismissing modal uses a textured convex fan with the actual captured
window/menu radius, including when blurred or scaled. Inline chrome and
docked panels keep square edges. Animated floating panel contents are
clipped to their matching interior contour.

Validation: host C++ geometry regression, 130 deliberate rectangle audit,
GLES renderer syntax check, and real Mesa GLES pixel regression with
zero and four samples (multisample FBO resolved for readback). The latter
exercises all reveal anchors, four intermediate fractions, blur, scaling,
opacity, three themes, nested scissor/rounded masks and square dock/inline
surfaces. Run `bash ports/android/tests/animated_surface_gl.sh` on Linux
with EGL/GLES2 development headers and Mesa. This tests the actual
GlesPainter, not the full editor. A full Linux GUI and physical Android
test of integrated windows/menus remains necessary before release.


## Semantic button transitions

`animation_timeline.h` is a typed, clock-sampled, reversible interpolation
primitive (scalar or vectors), with smoothstep easing, target retargeting
from the current sampled value and reduced-motion snapping. The existing
200 ms interface-scale preview uses it unchanged; button presentation uses
170 ms. `button_motion.h` owns the bounded per-frame map. Semantic
Action/argument/window scope keys never depend on pixels, draw order or
screen size. New/reappearing controls snap; disappeared entries are purged.
No idle frame is scheduled after the final sample, even if two render paths
share a conflicting semantic key. The action and its hitbox update at once;
only visual surface, glyph tint/checkmark or group indicator is interpolated.

Canonical text/icon buttons, bound checkbox/radio controls, mixer keys,
score-control and playback toolbars, major inspector controls, selection
filter, common dialog/list toggles, and reader navigation use this lifecycle.
Adjacent mutually-exclusive navigation, note duration/voice, selection/chord
mode, catalogue tabs, Downloads categories, effect modes and layout/text
alignment groups use one rounded moving selection surface. Irregular,
wrapped or cutout-split groups never slide over another control; they use
semantic fades. A layout-only move snaps the indicator to its new geometry.
All palette colors remain existing theme roles; accent ink is used only
where adequate contrast is maintained. Inactive/disabled states retain
existing geometry and action semantics.

Do not migrate physics-like Home drag/deck, direct window gestures,
cutout packing, audio meters, download/initialization progress or opening/
closing window curves into a 170 ms color timeline: they have distinct
physical/timing requirements. They retain the common reduced-motion policy.
The same typed transition primitive is available to simple reversible
presentation tracks without changing their existing curve/duration. Static
menu command highlights, non-toggle hover/focus, user color swatches and
score selection artwork intentionally retain existing semantics.

Standalone test: `g++ -std=c++20 ports/android/tests/button_motion_test.cpp -o /tmp/button-motion && /tmp/button-motion`.

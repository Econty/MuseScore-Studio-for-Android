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

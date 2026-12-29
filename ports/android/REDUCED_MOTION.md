# Disable all animations (v66)

Preferences → General → Disable all animations is unchecked by default and uses
the common checkbox, localization catalog, Apply/Cancel/Reset flow and the
versioned interface preference. Android's system animation setting is also
respected; reduced motion takes effect immediately and survives a restart.

## Animation inventory

- Native splash: hold the real ribbon scene at an idle pose, no pointer
  displacement, sound plucks, flight, camera push, fade or replay. The actual
  module and percentage are shown without interpolation; present only changed
  progress (100 ms polling while initialization is asynchronous). Do not wait
  for a flight or idle timer before entering the app. Existing splash-off
  preference retains the simple progress-only display.
- Shared panel deck: opening, closing, docking/settling, yielding, detachment,
  scale, opacity, offset, resize interpolation and resize highlight fade all
  snap to their final state. Abandon in-flight visual transitions immediately.
- Shared dialogs and menus: instant reveal/dismiss, no outgoing framebuffer
  snapshot, blur or animation-only repaint. Submenus use the same policy.
- Scrolling: no inertia after release or smooth wheel interpolation. Direct
  touch drag, wheel, scrollbar and docking remain functional.
- Magnifier: instant final size and position; touch-hold delay still prevents
  accidental score changes. Palette preview remains tied to the actual target.
- Package progress: real received byte fraction immediately, no smoothing or
  completion fade. Download selection and install/remove remain unchanged.
- Reading mode auto-hide, entry hold thresholds, playback cursor and follow,
  tempo, audio meters and actual progress are functional state changes rather
  than decorative motion; preserve their controls and timings. User can turn
  automatic pan off separately. System-owned keyboard/transitions are not
  controlled by this native preference.

Validation: host panel/gesture regression including enabling reduced motion
mid-open/mid-close, and static splash geometry (same pose on repeated updates)
passed. Full Linux and Android integration checks are required before release.

## Outline-only window dragging

A separate, default-off General preference freezes the actual completed GLES
framebuffer during a move/resize gesture. Only the proposed window rectangle
is drawn over the frozen screen; direct touch targets, the shared window model
and magnetic docking stay active. Releasing the gesture commits the exact
geometry immediately, even if other animations remain enabled. Modal windows
use the same preview path. GL texture reuse and readback fallback are scoped
to the active native context. v10 profiles persist the independent checkbox;
v8 and v9 profiles migrate with outline dragging off.

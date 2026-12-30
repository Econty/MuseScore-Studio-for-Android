# Native mixer effects

These five portable C++20 audio processors are independent implementations,
not MuseFX plug-ins. No external runtime, downloaded executable modules,
third-party binary, brand assets, or protected music are included.

| Effect | Processing |
| --- | --- |
| Equalizer | Low shelf, parametric mid bell (frequency/gain/Q), high shelf; standard Audio EQ Cookbook biquads, normalized and smoothly interpolated |
| Compressor | Linked stereo peak detector, threshold/ratio/attack/release, makeup gain, dry/wet blend |
| Limiter | Linked instantaneous sample-peak limiter, adjustable ceiling/input gain/release; not a true-peak or look-ahead limiter |
| Chorus | Interpolated variable stereo delay with independent modulation phase, wet/dry, feedback and spread |
| Delay | Left/right interpolated delays up to 1000 ms, damped feedback (0–75%), wet/dry |

Parameters and defaults are centralized in `app/native_fx.h`. Each effect
has persistent per-channel, per-insert state. The processing loop consumes
interleaved stereo frames without allocating; only preparation allocates
time-based delay lines. Values ramp over approximately 10 ms after edits,
with immediate initial settings, and invalid nonfinite control/sample data
is sanitized. The limiter maintains the configured sample ceiling. EQ,
compressor, chorus and delay can be neutral; the mixer bypass passes dry audio
around the effect and clears frozen wet state so past echoes do not reappear.
For playback and export, finite delay tails are estimated from delay time
and bounded feedback with an upper bound of 40 seconds across the mixer
chain; the preexisting two-second voice release remains.

Dependency-free numeric tests use generated sines and impulses, not songs:
```sh
g++ -std=c++20 -O2 ports/android/app/native_fx.cpp ports/android/tests/native_fx.cpp -o /tmp/native-fx
/tmp/native-fx
```
The dedicated test exercises 32, 44.1, 48, and 96 kHz, arbitrary block
partitioning, parameter bounds, exact neutral output, nonfinite sample
handling, all three EQ responses, linked compression/limiting, exact
stereo-delay tap timing, feedback, reset, stereo chorus and zero heap
allocation calls during processing. Full native application build and
physical device smoke are separate integration checks.

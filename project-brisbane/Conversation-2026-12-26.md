# Conversation 2026-12-26

## 1. G29 editor upscaling: explanation (user, 2026-12-25 late: "pushed; start on G29 editor upscaling; explain first")
- Now: fixed static framebuffer in each BrightonBackend.c, editor stretches it bilinear (max 2x, host 3x), HiDPI
  ignored. Brighton can re-render at any size (`brightonWorldChanged`, as on an X11 resize). Knobs/keys/LEDs from large
  images → sharp; blueprints (labels) native-size → still scaled. Plan: heap framebuffer + `bjResize`, editor renders at
  physical size with a settle delay, mouse mapping, limits, antialias trial, tests; step 0 on one synth.

## 2. G29 step 0 on MoogVoyager (user: "yes, step 0 on MoogVoyager")
- Backend: heap framebuffer, `bjResize`, `BResizeWindow` in step, freed in `bjDestroy`; `BRISBANE_AA` experiment.
- Native test `render_test.c` (T-V56): 2x 45 ms, 3x 106 ms; first version dragged straight up (Brighton rotaries
  follow the pointer's angle: no change) → drag to a scaled offset, compare values: equal at 1/1.5/2/3x. PASS.
- Antialias types 1/3/5: no visible gain, slower → off.
- LCD at 2x looked garbled: it is Bristol's dot matrix (dot size from display height) under its glossy overlay.
- Editor: renders at component size x scale; Standalone on Xvfb 1x/2x/3x sharp, a drag hits the knob at 2x.
- Shrink 3x → 2x sometimes kept the old picture until the mouse moved (3 of 12 runs; old build 0 of 8). Traces hid
  it; a stall with prints: no paint/timer work for 5.7 s, then all at the mouse event; gdb: main thread idle in poll.
  Cause: JUCE reads X events only when the socket is readable; events queued in Xlib by a round trip wait. Fix: JUCE
  patch 2 (PatchJuce.cmake) dispatches Xlib-queued events each vblank tick: 16/16 + 8/8 fresh.
- HiDPI (GSettings keyfile, scaling-factor 2): first version still stretched (getApproximateScaleFactorForComponent
  leaves out the display scale) → multiply the peer's platform scale; target re-checked every timer tick. Sharp.
- New tool `tools/check-classic-scale.sh` (T-V57): RUNS=6 6/6, HIDPI 2/2. Voyager regressions: T-V15, T-V49..52,
  T-V27, T-V23 PASS.
- Docs: Spec 0.32 S-V22, Tests T-V56/T-V57, Plan "G29", Findings "Editor upscaling (G29)".

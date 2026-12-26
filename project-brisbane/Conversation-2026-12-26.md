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

## 3. G29 rollout to all 40 (user: "pushed; yes, roll out to all 40")
- Backends: Voyager diff via `patch` (app-name hunk by script); editors: diffs with class names substituted, 3
  mouseDown shapes + comments by script. `_render` for all synths, `tools/check-render-scale.sh`.
- First T-V56: Memorymoog/SID value mismatch = test clicked outside the device at 1x (location box > device) →
  click the hit-box centre, require the press to select; overlapped devices skipped. CS80 abort at teardown: ASan →
  `brightonStretch` overflow at 3x (fixed). ASan at 10 sizes: `brightonRenderShadow` runaway loops / out-of-window
  writes (fixed). KorgMs20 knob unclickable at 0.75x: the porter's backend swallows presses in a fixed native
  rectangle (programmer display) → native pixels. Now 40/40, ASan 40/40 clean.
- Native T-V27 37 + 3 n/a, T-V23 40/40. Full v3p3 build started (JOBS=2).
- Full v3p3 build 96 min, OK. T-V57 first 38/40: test faults (Mixer 3x taller than screen + 60 px fixed part;
  RhodesBassPiano panel narrower than the header minimum) → test uses BrightonBridge.h size, screen 4000x3200: 40/40.
  HIDPI 39/40: HammondOrgan opens at scale 1 (others 2), not G29; open item.
- Regressions all PASS; native Bristol (tmp/bm) builds. Open: Hammond HiDPI scale, v3w/v3c builds.

## 4. Crosscheck after the rollout (user: "pushed; crosscheck, then look at Hammond HiDPI")
- Spec S-V22 said re-render < 150 ms at 3x: measured 23..262 ms (10 of 40 over 150) → Spec 0.33 states the measured range.
- "A resize never changes a parameter" had no test → T-V56 checks every control value after each resize (40/40, 0
  changed; output LEDs skipped: flash phase toggles per redraw).
- Hammond HiDPI: gdb showed Hammond never queries RANDR; its plugin target had JUCE_USE_XRANDR=0 / XINERAMA=0 (porter's,
  since import), so JUCE's fallback display path never reads the scale. Removed; Hammond HIDPI 3/3, regressions PASS.

## 5. Builds (user: "pushed; build v3w and clean up tmp/g29", "then build v3c too")
- tmp/g29 deleted (9.0 GB incl. ASan builddir). v3w 7 min: Windows checks 9/9 + 41/41. v3c 62 min: ABI 40/40.
  (A first v3c queue started at once by mistake; stopped within seconds, then queued after v3w.)
- Nit found: clang int→float warning in toBrighton (40 editors); deferred.

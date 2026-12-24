# Conversation log 2026-12-24

## 1. Window and view: 40-synth runs (continued from 2026-12-23 §10)
- Full v3p3 build OK (no new warnings in common/). First 40-synth runs: T-V47 40/40, T-V36/T-V37 40/40, T-V31
  contrast report 40/40 (new On-button pair 21:1), T-V48 PASS; T-V49..T-V52 15/40, T-V39..T-V45 24/40.
- Found: the "maximise through JUCE, then let go" trick did nothing for 25 synths (Classic stayed maximised; ARP Axxe
  reproducible) → the app now sends _NET_WM_STATE remove MAXIMIZED_HORZ/VERT itself (dlopen'd libX11, EWMH client
  message to the root), whatever JUCE's flag says.
- Found: the first BRISBANE_EDITOR line still came before the window manager's maximise on a busy host (window at the
  5 %-smaller size) → clicks at stale button positions. The window now tells the editor when a maximise / restore step
  is still to run (WindowHooks::windowBusy); the announce waits for it as well as for still bounds.
- Found: Compact cut 3 names (BME-700 "Filter Tracking Amount", Granular "Noise to Duration Scatter", MS-20 "ESP
  Bandpass OUT") → short forms Amount/Amt, Tracking/Trk, Duration/Dur, Scatter/Scat, Bandpass/BP.
- ARP Axxe, ARP Odyssey, Minimoog T-V49..T-V52 PASS after the first two fixes; full rebuild for the 40-synth rerun.
- Rerun 1 (after the two fixes): T-V49..T-V52 29/40, T-V39..T-V45 24/40; T-V47, T-V36/T-V37 40/40. Causes:
  - the window manager had not maximised yet when the announce printed (JUCE's request sent, WM slow, or the window
    not yet mapped at start-up, when a request is ignored) → busy also while a fill view's window does not cover the
    work area; the app asks the WM directly and again every 700 ms (at most 8 times); announce waits up to ~10 s.
  - narrow Classic panels (Rhodes Bass Piano 290 px) overlapped the header buttons → Classic is at least as wide as
    the header (`headerMinWidth()`, 798 px with Preset, Schematic and Options), the panel centred on white.
- Subsets (Solina, Stratus, Axxe, Rhodes Bass, Bit One, OB-Xa, Minimoog) PASS on window + simple; full rebuild + rerun.
- Final (v3p3 full rebuild): T-V49..T-V52 40/40, T-V39..T-V45 40/40, T-V47 40/40, T-V36/T-V37 40/40, T-V31 40/40,
  T-V48 PASS. Spec 0.27, Tests, Plan (Window and view done) updated. Committed (see git log).

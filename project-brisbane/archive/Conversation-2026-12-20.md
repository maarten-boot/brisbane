# Conversation 2026-12-20

## 1. Rebuild v3c + v3w (user, 2026-12-19 late: "pushed, rebuild v3c and v3w")
- a00650b pushed. Chain 23:22–00:22, -j2, ID modernise-125-ga00650b (G23, G20, G17, G18 in).
- v3c: build rc 0 (0 errors), ABI 40/40 (max GLIBC 2.39), IDs 40/40, exports 40/40.
- v3w: build rc 0 (0 errors), T-V20 9/9, T-V32 40/40 + install.
- `tmp/brisbane-u2404.tar.gz` (40 + 40): install.sh in a fake HOME 40/40/40, uninstall leaves only mimeinfo.cache.
  `tmp/brisbane-win64.zip` (40 + 40): T-V33 in a fresh Wine prefix PASS (40 bundles, 40 apps, uninstall clean).
- Handed to the user. Test output deleted.

## 2. GUI direction (user: "zoom/resize now looks much better"; idea: bitmap → vector panels, or one simple LMW-like look)
- No scaling code changed since 5cb7f51: to confirm where it looks better. Editor draws Brighton's fixed framebuffer scaled
  (0.5x..2x, `g.drawImage`). Options recorded in Plan "Open points"; awaiting user's choice.

## 3. P4.7 Simple view (user: "start the shared simple editor"; "ok wait for the build and run the tests")
- New `vst3-modern/common/BjSimpleView.h` (generic view from the host parameters: faders, toggles, choices, sections by
  name prefix, scroll) and `common/BjEditorHost.h` (header: name, Classic | Simple, Contrast menu; view in `apvts.state`
  `bjView`, default from `standalone.conf` `view =`). `BjContrast.h`: generic `loadConfigValue`/`saveConfigValue`, slider and
  tooltip colours. All 40 `createEditor()` return `bj::EditorHost`.
- Mixer: Classic only (user: 1533 parameters would make an unworkable screen; reduce to 4/8 tracks or skip; doubts a software
  mixer helps) → P7.5 decides reduce or drop.
- Minimoog first on `tmp/mm`: T-V39/T-V40 PASS, gui smoke 108/108, mini-daw PASS.
- v3p3 full build rc 0 (no warnings from the new headers). Tests 2026-12-20: check-simple-view 40/40 (T-V39..T-V41), settings
  40/40 (T-V36/T-V37), standalone 39 + Mixer SKIP (T-V29), VST3 GUI smoke 39 + Mixer SKIP (T-V15), audit 44/44 (T-V12),
  `--contrast-report` Minimoog rc 0.
- Screenshots (BassMaker 532 controls, DX7 149): usable; follow-ups in Plan P4.7 (long names, BassMaker grouping, hide list).

## 4. Rebuild v3c + v3w with P4.7 (user: "pushed, rebuild v3c and v3w")
- 09cf160 pushed. ID modernise-128-g09cf160, -j2.
- v3c: build rc 0 (0 errors, 281 warnings), ABI 40/40 (max GLIBC 2.39), IDs 40/40, exports 40/40; Simple view on v3c
  (Minimoog, DX7, Mixer classic-only) 3/3 PASS.
- v3w: build rc 0 (0 errors, 363 warnings), T-V20 9/9, T-V32 40/40 + install.
- `tmp/brisbane-u2404.tar.gz`: install.sh in a fake HOME 40/40/40, uninstall leaves only mimeinfo.cache.
  `tmp/brisbane-win64.zip`: T-V33 in a fresh Wine prefix PASS (40 + 40, uninstall clean).
- Handed to the user. Test output deleted.

## 5. Long names in the Simple view (user: "pushed, fix the long names in the simple view")
- `BjSimpleView.h`: `fitName()`: 12 pt one line → two lines (split at space, after '-' or '/', camelCase; best balance) →
  11, 10 pt → short forms (Freq, semi, Res, Vel, Env, …) → ellipsis. No horizontal squeeze. Name area 28 px (2 lines);
  toggles use the same. Sections: first word up to space or '-'.
- Report: `names-2line`, `names-small`, `names-cut` + `BRISBANE_SIMPLE_CUT` lines; check-simple-view.sh fails on cut > MAXCUT (0).
- First full run: 15 cut names in 7 synths + Memorymoog switch timeout (slow switch, 15 s → 30 s). After fixes: v3p3
  check-simple-view 40/40 (3668 names, 1056 two lines, 12 smaller, 0 cut), VST3 GUI smoke 39 + Mixer SKIP.

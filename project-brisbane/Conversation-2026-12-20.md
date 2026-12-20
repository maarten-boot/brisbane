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

# Conversation 2026-12-22

## 1. Packages at adbc66c (user: "freeze edits and rebuild both packages from adbc66c"; started 2026-12-21 23:25)
- Earlier package runs were mixed or dirty (the tree changed during the "meanwhile" preset fixes); the dirty third v3c
  run was stopped (container), outputs written in its last 6 minutes deleted, then built again with the tree frozen.
- v3c rc 0 (ID modernise-142-gadbc66c): ABI 40/40 (max GLIBC 2.39), IDs 40/40, exports 40/40; tarball
  `tmp/brisbane-u2404.tar.gz` (40 plugins + 40 apps): install.sh in a fake HOME 40 + 40 + 40 menu entries, uninstall
  leaves only mimeinfo.cache.
- v3w rc 0 (same ID): T-V20 9/9, T-V32 41/41 (40 apps + install); zip `tmp/brisbane-win64.zip`: T-V33 in a fresh Wine
  prefix PASS (40 modules + 40 apps byte-identical, uninstall removes both folders).
- Packages contain: Simple view modules/keyboard, presets on 32 synths, Bristol memory walk, Odyssey VCF Mod 1 fix,
  deterministic SID loads.

## 2. Formatting before the release (user, 2026-12-21)
- "one full round of clang-format fixing deviating styles, and a second round fixing all if/for/while/switch without
  { }"; brace style: follow the current style; switch/case labels need no { }. Plan.md "Release preparation".

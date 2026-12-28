# Conversation 2026-12-28

## 1. G39 + G40 regressions (user: "ok, wait for the regressions")
- Full v3p3 rebuild at b9db788 (0 errors) + all regressions: all PASS except T-V60 HammondB3.
- HammondB3: test fault (moved the tall tonewheels block onto PERC ENV/PERC, refused correctly); the test now moves
  the lowest block.
- Found: untitled Simple layers shared the key "" in the saved order → "#<index>" (Spec S-V24 0.36).
- Subset rebuild (HammondB3, MoogVoyager, RolandJupiter8) T-V60 3/3.
- Open: mini-daw by hand (Classic size + layout in a project), v3w build.

## 2. Crosscheck + handover (user: "yes, crosscheck and write the handover")
- Spec S-V23/S-V24 vs code: match; Spec 0.36 wording (nudge not onto a block, line wrap).
- CHANGELOG "Unreleased" lists G39 + G40. Plan crosscheck entry with the open items.
- tmp/g39, tmp/g40, tmp/check-layout removed (session output); tmp/r020 kept until 0.2.0 is published.
- Handover.md rewritten (top part; tools for T-V58/T-V59/T-V60 added).

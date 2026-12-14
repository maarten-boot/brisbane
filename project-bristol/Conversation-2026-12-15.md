# Conversation 2026-12-15

## 1. P2.5 pushed, memory check, P2.6
- User pushed P2.5 (e228043). Asked whether memory knows the crosscheck rule and the /clear + handover advice.
  - Crosscheck rule: in global CLAUDE.md, no memory needed.
  - /clear + handover: was missing; saved as feedback memory (suggest /clear with updated Handover.md at break points to cut cost).
- P2.6: brighton retries the engine connection up to BRIGHTON_CONNECT_TIMEOUT (default 10 s). T-R9 PASS via new tools/connect-wait.sh.
- Found and fixed my P2.5 regression in smoke-all.sh (unset ENGARGS under set -u stopped the engine start). Smoke 5/5 after fix.

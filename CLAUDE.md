# Eden Duo companions - Animal Crossing: New Horizons
A fork of the Eden Duo companion packages. The ACNH companion draws the AYN Thor's second screen from a package manifest and a native module.

## Commands
- build: `bash ~/personal/eden-duo-build/build-acnh.sh` (set ACNH_REPO to your worktree first)
- render: `python ~/personal/eden-duo-build/acnh-v3/lab/lab.py --row <id> --out <dir>` (`--all` for every row)
- device: `bash ~/personal/eden-duo-build/acnh-v3/thor/thor_step.sh look|backup|restore|install`, run only by `device-runner`
- facts: `python ~/personal/eden-duo-build/acnh-v3/h/facts.py <table> <key>` prints a game value with its file and row
- release: the conf `release:` line, only after skill `hostile-review` answers GO

## Where things are (only what the code does not show)
- ~/personal/eden-duo-build/CLAUDE.md - workspace rules; read before working in the workspace (not an `@~` import: the desktop app skips outside imports silently, research/build-findings.md:15, :32)
- ~/personal/eden-duo-build/acnh-v3/ - the private workspace: plans, mocks, the manifest pipeline (h/), the renderer (lab/), device runs (thor/)
- ~/personal/eden-duo-build/acnh-v3/lab/FEATURES.md - every screen, how to reach it (lab row or device path), what to look at
- ~/personal/eden-duo-build/acnh-v3/gametex/INDEX.md - every dumped UI texture by screen and part; designs start here
- DESIGN.md - the look rules, tokens and approved refs that design-critic judges against

## Traps (places the code misleads)
- check_all.py refuses to run without ACNH_REPO, and an overnight run refuses the main checkout: build and check from a git worktree. Dated 2026-12-08.
- A device round costs minutes of the Thor: it starts only after the check passes. Dated 2026-12-08.
- Game facts (names, dates, numbers) come from the facts command, not memory, and the check flags hardcoded ones; the owner finds wrong facts by walking the game. Dated 2026-12-08.

## Not in this repo
- This repo is public. Plans, mocks, notes, owner pages and their ARTIFACTS rows live in ~/personal/eden-duo-build/docs/ and acnh-v3/.
- Push the branch to `fork` without asking once its check is green; never `origin`.

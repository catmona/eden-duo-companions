# Eden Duo companions - Animal Crossing: New Horizons
A fork of the Eden Duo companion packages. The ACNH companion draws the AYN Thor's second screen from a package manifest and a native module.

## Commands
- build: `bash ~/personal/eden-duo-build/build-acnh.sh` (set ACNH_REPO to your worktree first)
- render: `python ~/personal/eden-duo-build/acnh-v3/lab/lab.py --row <id> --out <dir>` (`--all` for every row), run from inside the worktree to draw (or set ACNH_REPO to it)
- device: `bash ~/personal/eden-duo-build/acnh-v3/thor/thor_step.sh look|backup|restore|install`, run only by `device-runner`

## Where things are (only what the code does not show)
- ~/personal/eden-duo-build/CLAUDE.md - workspace rules; read before working in the workspace (not an `@~` import: the desktop app skips outside imports silently, research/build-findings.md:15, :32)
- ~/personal/eden-duo-build/acnh-v3/ - the private workspace: plans, mocks, the manifest pipeline (h/), the renderer (lab/), device runs (thor/)

## Traps (places the code misleads)
- `main` has no v5 companion code (no native/lab/, no native/modules/acnh_page_priority.h): there the check fails 6 stages and the render stops with a message. Both pass from a worktree of `claude/acnh-v5-build-231a9e` (70ace64: CHECK_ALL PASS, 92 rows drawn). Dated 2026-12-08.
- check_all.py refuses to run without ACNH_REPO, and an overnight run refuses the main checkout: build and check from a git worktree. Dated 2026-12-08.
- A device round costs minutes of the Thor: it starts only after the check passes. Dated 2026-12-08.

## Not in this repo
- This repo is public. Plans, mocks, notes, owner pages and their ARTIFACTS rows live in ~/personal/eden-duo-build/acnh-v3/.
- Push the branch to `fork` without asking once its check is green; never `origin`.

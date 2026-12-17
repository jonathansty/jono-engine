---
description: "Antigravity-only workflow rules for jono-engine: handoff protocol, lean coordinator, tiered subagents, and Windows batched gates"
---

# jono-engine Antigravity Rules

Also follow `CLAUDE.md` (collaboration zones, off-limits `External/`, `bin/`, `obj/`, `build/`) and `Documentation/CONVENTIONS.md`.

## 1. Session Hand-Off (`Documentation/Notes/HANDOFF.md`)
- Start of session: read `Documentation/Notes/HANDOFF.md` and the files it points to, then immediately **clear** it to only its protocol block + `Picked up <date>, in progress`.
- **One vertical slice (or one large task) per session:** when a slice passes its gate (or one large task finishes, or coordinator context nears ~150k), update the plan's resume state, rewrite `HANDOFF.md`, and **stop** for a fresh session or `/compact`.
- **Between parallel waves:** rewrite `HANDOFF.md` after each wave is integrated. Keep `HANDOFF.md` short (point to files, never copy them).

## 2. Lean Coordinator & Subagent Tiers
- Target **<150k** coordinator context: never read whole large files or dump full `git diff` outputs in Main.
- Delegate broad exploration to `research` (`flash`), instructing it to verify RHI/descriptor/binding edge cases in the same pass.
- **Worker tiers:**
  - `flash_lite`: small (<50-line) fully-specified edits, mechanical renames, and audits.
  - `flash`: multi-function implementation (give exact file paths, line ranges, and contracts).
- Parallel workers edit only disjoint assigned files and **never** run builds in parallel (shared tree causes MSBuild/PCH collisions). Route any gate errors back to the owning worker via `send_message`.

## 3. Windows Sandbox & Batched Gate Commands
- `Tools\BuildTarget.cmd`, `Tools\Build.cmd`, and `vswhere.exe` **require `BypassSandbox: true`** on Windows (skip sandboxed first-attempt retries). Always keep C++ build output minimal (`Tools\BuildTarget.cmd` / `-v:q "-clp:ErrorsOnly;Summary"`).
- `Tools\ShaderCheck.cmd` and `Tools\BootTest.cmd` run **sandboxed** (`BypassSandbox: false`).
- Batch gate verification into **2 commands** (stopping on `$LASTEXITCODE -ne 0`):
  1. `BypassSandbox: true`: `.\Tools\BuildTarget.cmd Editor Debug; if ($LASTEXITCODE -eq 0) { .\Tools\BuildTarget.cmd SceneViewer Debug }`
  2. `BypassSandbox: false`: `.\Tools\ShaderCheck.cmd; if ($LASTEXITCODE -eq 0) { .\Tools\BootTest.cmd Editor Debug 10 }; if ($LASTEXITCODE -eq 0) { .\Tools\BootTest.cmd SceneViewer Debug 5 }`

## 4. Dynamic Workflows (`run_workflow`)
- Use `run_workflow` (`F:\dev\jono-engine\Tools\Workflows\disjoint_wave.py`) for 3+ disjoint edits once Python 3.8+ is accessible on `PATH` (eliminates staggered per-worker wakeup turns).
- Use `invoke_subagent` for 1–2 tasks, iterative `send_message` fix loops, or if Python is unavailable.

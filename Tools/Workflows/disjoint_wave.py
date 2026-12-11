"""Reusable Antigravity run_workflow script for disjoint-file parallel waves.

Expected Args:
  tasks (list[dict], required): Each item has:
    - role (str): Short UI card title (e.g. "T4.1 Shadow pass").
    - files (list[str]): Disjoint workspace-relative file paths this worker may edit.
    - prompt (str): Self-contained brief (paths, line ranges, interface contracts).
    - model (str, optional): "flash" (default), "flash_lite", "inherit", or "pro".
  phase_name (str, optional): Phase label (default: "Parallel Wave").
  build_cmd (str, optional): Single gate command to run after all workers finish
    (e.g. r".\\Tools\\BuildTarget.cmd Editor Debug").
"""

import json
import subprocess

tasks = args.get("tasks") or []
if not tasks:
    raise ValueError("Args['tasks'] must be a non-empty list of task dicts.")

# Enforce disjoint file ownership before spawning any worker.
seen_files = {}
for idx, task in enumerate(tasks):
    role = task.get("role") or f"Task {idx + 1}"
    for raw_path in task.get("files") or []:
        norm = raw_path.replace("\\", "/").strip().lower()
        if norm in seen_files:
            raise ValueError(
                f"File ownership conflict on '{raw_path}': assigned to both "
                f"'{seen_files[norm]}' and '{role}'."
            )
        seen_files[norm] = role

RESULT_SCHEMA = {
    "type": "object",
    "properties": {
        "role": {"type": "string"},
        "edited_files": {"type": "array", "items": {"type": "string"}},
        "summary": {"type": "string"},
        "blockers": {"type": "array", "items": {"type": "string"}},
    },
    "required": ["role", "edited_files", "summary", "blockers"],
}


def build_worker_prompt(task):
    role = task.get("role", "Worker")
    files = task.get("files") or []
    file_list = "\n".join(f"- {p}" for p in files) if files else "- (read-only / none)"
    return (
        f"{role}\n\n"
        f"Assigned files (ONLY edit these files; never touch other files):\n"
        f"{file_list}\n\n"
        f"Rules:\n"
        f"- Do NOT run builds, premake, or BootTest (the coordinator runs one gate build after the wave).\n"
        f"- Never touch External/, bin/, obj/, or build/.\n"
        f"- When finished, call `finish` with role, edited_files, a concise summary (<= 5 bullets), and any blockers.\n\n"
        f"Brief:\n{task['prompt']}"
    )


phase_name = args.get("phase_name") or "Parallel Wave"
phase(phase_name)

results = await parallel(
    tasks,
    lambda t: agent(
        build_worker_prompt(t),
        schema=RESULT_SCHEMA,
        role=t.get("role") or "Worker",
        workspace="inherit",
        model=t.get("model") or "flash",
    ),
)

for r in results:
    blockers = f" | blockers: {r['blockers']}" if r.get("blockers") else ""
    log(f"[{r['role']}] edited={len(r['edited_files'])}{blockers} :: {r['summary']}")

gate_result = None
build_cmd = args.get("build_cmd")
if build_cmd:
    phase("Gate Build")
    proc = subprocess.run(build_cmd, shell=True, capture_output=True, text=True)
    stdout_tail = (proc.stdout or "").strip()[-4000:]
    stderr_tail = (proc.stderr or "").strip()[-4000:]
    gate_result = {
        "command": build_cmd,
        "exit_code": proc.returncode,
        "stdout": stdout_tail,
        "stderr": stderr_tail,
    }
    log(f"Gate build exit_code={proc.returncode}")
    if stdout_tail:
        log(stdout_tail)
    if stderr_tail:
        log(f"STDERR:\n{stderr_tail}")

print(json.dumps({"results": results, "gate": gate_result}, indent=2))

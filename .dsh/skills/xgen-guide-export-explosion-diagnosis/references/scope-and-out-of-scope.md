# Scope and out-of-scope

## In scope

- Diagnosing an XGen description (`xgen_abc_export` / its command path) whose exported Alembic curves spiral, loop or explode while Maya's viewport looks correct.
- Read-only evidence gathering from the exported `.abc` and the `.xgen`, including building a throwaway Alembic reader.
- Fixing the curve export path in the plugin source (`xgen_curve.cpp`, `export_xgen_abc.cpp`): the resample/fit stage, the knot builder, and dead helpers it leaves behind.
- Rebuilding and re-verifying with real data.

## Out of scope

- CLI flag semantics owned by the caller's script — in particular `-rs` was confirmed correct and must not be changed.
- UV attribute remapping / uv handling of the export (explicitly deferred by the user).
- Maya-side groom authoring, description generation, region maps, or any scene edits.
- Renderer-side fixes: if the dumped `.abc` is already in range, the remaining problem is not this skill's.

## Rules that hold throughout

- No conclusion without a line of dumped `.abc` data or a replay against the real pipeline input behind it.
- Disk artifacts newer/older than the code under test must be identified before attributing behaviour to current code.
- Every abandoned change is reverted to a clean `git diff` before the next attempt.
- Temporary probe programs and scripts live outside the repo tree or are removed by globbing before finishing.

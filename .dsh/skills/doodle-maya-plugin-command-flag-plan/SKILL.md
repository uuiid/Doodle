---
name: doodle-maya-plugin-command-flag-plan
description: Produces a read-only plan (no file edits) for adding an output or measurement flag to an existing Maya plugin command in the Doodle repo, such as -ml / -measure_length on doodle_xgen_abc_export — locating the MSyntax, redoIt and geometry helpers with segmented sed reads, grepping the guide/curve API to fix what is measured (resampled vs raw points), grepping setResult/appendToResult for the repo's existing result shape, and grepping the command name to check build/maya/*.py callers before writing the flag definition, measurement object, output format and unchanged-when-absent behaviour; use when the user says 先说方案 / 加一个标志 / 加个 flag / 只输出长度, 不改文件, 纯测量不导出.
whenToUse: Use when the user wants a Maya plugin command in E:/Doodle (e.g. xgen_abc_export / doodle_xgen_abc_export in src/maya_plug_mll/comm) extended with a new flag that reports or measures something (curve length, counts, bounding box) and asks for the plan first; also for read-only investigations of how a Maya command's syntax, result channel and script callers are wired. Not for implementing the change, refactoring core_set factories, or DNA facial rigging.
---

# Doodle Maya plugin command — add-a-flag plan (read-only)

Goal: answer "can we add flag X to command Y, and how?" with a concrete, code-anchored plan, **without touching any file**. The plan must pin down four things: the flag definition, what exactly is measured (which point sequence), the output channel/format, and that behaviour is unchanged when the flag is absent.

## Steps

1. Confirm the contract before reading code: command name, short/long flag names, whether output is measurement-only or also exports, the value emitted (e.g. one max per description), and the data source to measure against. If any of these is ambiguous, state the interpretation you will plan against — the user refines the spec after reading plan v1, so make assumptions explicit rather than guessing silently.

2. Stay read-only. Announce it (e.g. "先读现有代码把方案落到具体位置，不改任何文件") and use only read/grep/sed tools. Never write, format or "try" an edit during planning.

3. Locate the command file: `ls src/maya_plug_mll/comm/` and grep the command name, e.g.
   ```bash
   grep -rn "xgen_abc_export" --include=*.cpp --include=*.h src/
   ```
   This gives the implementation source and the plugin registration in `src/maya_plug_mll/main.cpp`.

4. Read the command source in **segments with `sed -n`**, never a whole large file at once. Cover, in this order:
   - the `MPxCommand` subclass declaration: `doIt`, `redoIt`, `undoIt`, `isUndoable`;
   - `*_syntax()` — where `syntax.addFlag(...)` lives, note the `MSyntax::kNoArg` / `kString` convention used;
   - `doIt` / `redoIt` — the main argument unpacking (`isFlagSet`) and the geometry/output loop.
   ```bash
   sed -n '500,540p' src/maya_plug_mll/comm/export_xgen_abc.cpp
   sed -n '540,610p' src/maya_plug_mll/comm/export_xgen_abc.cpp
   sed -n '610,700p' src/maya_plug_mll/comm/export_xgen_abc.cpp
   ```
   Record the exact line numbers you cite — the plan links to them.

5. Fix the **data source** with a targeted grep for the guide/curve accessors, e.g.
   ```bash
   grep -n "numGuides\|guide(\|iOrigGuideGeom\|iGuideGeom\|cGuideGeom\|radius(" src/maya_plug_mll/comm/export_xgen_abc.cpp
   ```
   Distinguish every point source present (raw/orig guide, user guide, cached/render points, primitive points) so the plan can say which one the export actually writes.

6. If the measurement must match what the algorithm produces, re-read the helper that consumes those points (e.g. `append_guide_curve`, the render-section writer) to see whether a resample/rebuild step sits between the input points and the emitted points. The measured object is normally the **post-resample** sequence — say so explicitly and cite the resample line range, because post-resample length changes with the resample/step parameter and raw input length does not.

7. Check what numeric helpers already exist before inventing any (`grep -n "point_sub\|point_scale\|length\|dot" src/maya_plug/data/xgen_curve.cpp`) so the plan reuses repo helpers for polyline accumulation instead of adding new math utilities.

8. Fix the **output channel** by grepping the existing Maya commands' result usage:
   ```bash
   grep -rn "setResult\|appendToResult\|clearResult" src/maya_plug_mll/ src/maya_plug/ | head -10
   ```
   Follow the repo's dominant pattern (flat string array via `setResult`), and note that `displayInfo` only writes to the script editor log — it is fine as a human-readable echo but not as the parseable channel.

9. Establish **backward compatibility** by finding every caller of the command, excluding the implementation file:
   ```bash
   grep -rn "xgen_abc_export" --include=*.mel --include=*.py --include=*.cpp --include=*.h . 2>/dev/null \
     | grep -v "maya_plug_mll/comm/export_xgen_abc"
   ```
   Then read the script call sites (e.g. `build/maya/try_step.py` via `sed -n '1,40p'`) to see the actual argument shape used in production/test runs. State in the plan that the new flag is optional and those calls keep working untouched.

10. Write the plan with exactly these sections, citing file:line for every claim:
    - **Command line**: the `syntax.addFlag("-ml", "-measure_length", MSyntax::kNoArg)` line, plus the script call `cmds.doodle_xgen_abc_export("description", measure_length=True)`.
    - **What is measured**: name the point sequence (post-resample guide points, with the resample line range) and the length formula (polyline accumulation over consecutive points, so a `-rs`/step change is visible in the result). Never measure `iOrigGuideGeom` when the export writes resampled points.
    - **Output format**: the result shape (e.g. flat string array `["desc", "maxLen", ...]`, pairs so scripts can zip), one **max value per description**, and the pairing rule with `select_des_name` order.
    - **Measurement-only behaviour**: list what must *not* happen when the flag is set (no abc/archive written, no output path created, no parenting changes) when the user asked for pure measurement.
    - **When the flag is absent**: behaviour, export algorithm and output paths are byte-for-byte unchanged (`isFlagSet` guard around the new branch only).
    - **Implementation touch points**: the exact functions/lines to modify, in the order they change.
11. Hand over the plan for review; do not implement unless the user asks. Expect spec narrowing in the next turn (e.g. "纯测量, 不导出", "只要最大值", "以 guide 为准") and re-run only the affected step (data source or output format) before revising — do not re-derive the whole chain.

## Pitfalls

- **Planning against the wrong point source.** The first pass measured the raw guide (`iOrigGuideGeom`); the user corrected it to the guide after the export's resample step. Always trace input points → resample/rebuild → emitted points and measure the last stage.
- **Over-scoped output.** Plan v1 offered both `displayInfo` and `setResult` with two numbers per description (guide and render). That was cut down to one channel and one maximum. Default to the minimal spec the user asked for: one number (the max), one parseable channel; mention extras only as optional.
- **Measurement mixed with export side effects.** If the flag means measure-only, the plan must explicitly suppress archive/abc writing and output-path creation — not merely "print and continue exporting".
- **Reading whole large .cpp files.** Use `sed -n 'a,bp'` windows around the sections you need; it keeps the citations accurate and the context small.
- **Ignoring script callers.** `build/maya/try_step.py` already calls `cmds.doodle_xgen_abc_export(...)`; any mandatory argument change breaks it. Keep the flag optional and prove it by quoting the existing call.
- **Emitting per-curve values.** The spec was one maximum per `select_des_name`, not a list of every curve's length; if several curves/guides feed a description, take the max.
- **Stopping at "what" without line numbers.** A plan that says "in redoIt" is not actionable; cite the line ranges so the next step (implementation) is mechanical.

## Verification

Before delivering the plan, check each box against the code you read:

- [ ] Flag short/long names appear in the exact `syntax.addFlag(...)` form used by this file (`kNoArg` for a boolean), and the script usage line matches the registered command name (`doodle_xgen_abc_export`) as listed in `src/maya_plug_mll/main.cpp`.
- [ ] The measured sequence is the post-resample guide points, with a file:line citation to the resample call and a stated length formula.
- [ ] Exactly one value per description is emitted, with the chosen channel (`setResult` flat array) and the display order/pairing rule.
- [ ] The plan states that without the flag the export path is untouched, and that with the flag (in measure-only mode) no export output is produced.
- [ ] Every caller found by the command-name grep was inspected or explicitly listed; the existing call in `build/maya/try_step.py` is quoted and still valid.
- [ ] No file was created or modified during the investigation.

## Scope

In scope: read-only planning for a new boolean/argument flag on a Maya plugin command under `src/maya_plug_mll/comm/`, including the result channel and script compatibility.

Out of scope: implementing the flag, refactoring core_set factories (`doodle-refactor-plan-before-code`), DNA facial rig wiring (`maya-dna-facial-rig-wiring`), and adding commands to other Maya plugins.

## Notes / open gaps

- The flag names (`-ml` / `-measure_length`), the result-array layout and the helper reuse were part of the delivered plan but not implemented or verified in the recorded session; re-confirm the exact `addFlag` overload and `setResult` variant against the current source when the plan is executed.
- The bundle ships no supporting files: the command-specific line ranges are session-specific and must be re-derived with the greps above at planning time.

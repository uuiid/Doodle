---
name: dsh-plugin-version-compat-audit
description: "Read-only audit of whether a set of local DSH plugin packages is compatible with a target @deepseek-ai/dsh version, by extracting each package's imports and ctx.* call surface and diffing it against that tag's upgrade-guide and published .d.ts contracts, then returning a per-package verdict table with file:line evidence, items needing a real run and a recommended order of investigation; use when asked to check plugin compatibility after a DSH upgrade."
whenToUse: The user names a target DSH release (for example dsh-v0.3.0-rc.1) and asks whether the plugins in a local workspace such as E:\Doodle\dsh_plug still work, which plugins break, whether an upgrade is safe, or asks for a plugin compatibility / breaking-change audit. Also use when the user reports a plugin failing to load after upgrading DSH and wants evidence before editing code. Not for editing a plugin's tool description or guidance text (see dsh-plugin-tool-description-and-guidance), and not for writing the migration itself.
version: 1
scope: Read-only compatibility assessment between local DSH plugin packages and one target DSH release.
out-of-scope: Modifying plugin code, installing or upgrading dependencies, running pnpm install/build, or executing plugin code; changing tool descriptions or guidance text; designing the fix or migration.
---

# DSH plugin version compatibility audit

Read-only audit. The deliverable is shell/API evidence, not a plan: a per-package table where every row carries a `file:line` from the plugin and a line in the target version's `.d.ts` or implementation, plus an explicit split between **hard breakage (certain to fail loading)** and **no hard breakage but needs a real run**.

Default output is a report in the reply. Do not edit, install, build or run plugin code unless the user asks after seeing the report.

## Steps

1. Locate the plugin root and its workspace files. `ls -1 <root>` then read `<root>\package.json`, `pnpm-workspace.yaml` and `<root>\README.md`; the README usually names the profile that `link:`s the packages. Enumerate candidate packages from the workspace globs, not from a guessed list.
2. For every package read `<pkg>\package.json` and record `name`, `main`/`exports`, `type`,
   `dependencies`, `peerDependencies` and `engines` for anything from `@deepseek-ai/*`. Also list `<pkg>\lib` (the built output that actually loads).
3. Fix the baseline: read the installed `package.json` under the DSH checkout named in the runtime context and record the exact version people are currently running (for example `0.2.2-rc.5`) and the version of `@deepseek-ai/cordis` it depends on. The target is the tag the user asked for; state both.
4. Get the target version's official guidance before judging anything:
   - The installed package ships a generated guide: read `<checkout>/docs/upgrade-guide/README.md` (it explains that a `v<T>` section lists what changes when upgrading from vT to the next release) and `ls` the version directories.
   - Then confirm against the target tag with the GitHub contents API, which is more reliable than raw guessing:
     `https://api.github.com/repos/deepseek-ai/deepseek-harness/contents/docs/upgrade-guide?ref=dsh-v0.3.0-rc.1`, then for each relevant version directory `.../contents/docs/upgrade-guide/<version>?ref=dsh-v0.3.0-rc.1`.
   - Fetch every entry's body via raw using the exact path the listing returns: `https://raw.githubusercontent.com/deepseek-ai/deepseek-harness/dsh-v0.3.0-rc.1/docs/upgrade-guide/<version>/<entry>/guide.md`.
   Record which fetches returned 200 and which 404; a 404 on a guessed file name is not evidence that a version was skipped.
5. Also read the release notes for the tag (`.../releases/tag/dsh-v0.3.0-rc.1`) for breaking / "Other changes" items that did not make it into a guide directory.
6. Pull the target API contract from the published packages, `.d.ts` first:
   - `https://cdn.jsdelivr.net/npm/@deepseek-ai/dsh-tools@<version>/lib/types/index.d.ts`
   - `.../lib/types/schema.d.ts`, `.../lib/types/json-schema.d.ts`
   - `https://cdn.jsdelivr.net/npm/@deepseek-ai/dsh-system-prompt@<version>/lib/types/index.d.ts`
   - any other `@deepseek-ai/dsh-*` package the plugins import.
7. When a signature or runtime behaviour has to be checked in implementation, fetch the `.js` from `unpkg.com` (`https://unpkg.com/@deepseek-ai/dsh-tools@<version>/lib/<file>.js`); jsdelivr may answer with `unsupported content type` for JavaScript.
8. Extract each package's API surface with grep, never by reading whole files:
   - imports: `grep -ohE "from ['\"][^'\"]+['\"]" <pkg>/lib/*.js <pkg>/lib/**/*.js | sort -u`
   - plugin entry: `grep -nE "export const (name|inject|apply|Config)" <pkg>/lib/index.js`
   - call surface: `grep -nE "ctx\\.(tools|systemPrompt|effect|subprocess|fs|config|on)\\b|tools\\.(register|get|define)|defineTool|systemPrompt\\.section" <pkg>/**/*.js`
   Then read the actual call sites with `sed -n '<a>,<b>p'` so the quoting and options are visible.
9. Compare symbol by symbol against the target `.d.ts`: `defineTool` fields, `ctx.tools.register`/`get` signature, `ctx.systemPrompt.section` option names, inject names, and the JSON-schema subset accepted for tool input/output (`json-schema.d.ts`: `oneOf`, `null` unions, `additionalProperties: false`, required fields). Cite the `.d.ts` construct, not memory.
10. Check schema handling too: grep the plugins for `sanitizeForJson`, `JSON.parse(JSON.stringify`, bare `null` in declared schemas, and confirm the target subset still accepts those shapes; if the target enforces a stricter subset, that is a candidate hard break.
11. Classify every finding into exactly one bucket:
    - **Hard breakage** - a removed/renamed export, a changed required signature, a new required field, or an inject/config key the target no longer accepts; certain to fail to load.
    - **Needs a real run** - no static break, but behaviour or DOM/selector assumptions must be observed; name the concrete thing to test.
    - **Unaffected** - the package is not a plugin or touches no `ctx` (say so explicitly).
12. Write the report in this order: one-line verdict, baseline -> target versions, per-package table (`package | verdict | plugin-side evidence file:line | target-side evidence d.ts:line`), then hard-breakage detail, then the needs-a-run list with what to test, then the recommended investigation order, then the statement that nothing was modified.

Lookup material (finding guides, the JSON-schema and system-prompt contracts, tool-call recipes and the classification checklist) is in `references/contract-checks.md`.

## Pitfalls

- Answering with a plan or a `待取证` table is a failure. If a source is unavailable, say exactly which URL/tool failed and still report what the sources you did reach show; never fill cells with placeholders.
- `raw.githubusercontent.com` URLs guessed from a version number 404 often. List the directory with the contents API first, then fetch the exact path returned (`guide.md` sits inside a per-change subdirectory, not at the version directory root).
- `docs/upgrade-guide/README.md` may 404 on the tag even though the installed copy exists; use the installed copy plus the tag's directory listing.
- Browser automation on GitHub is the slow path. Prefer `web_fetch` on the contents API / raw URLs, or `ops_bash` grep against the installed checkout's `docs/upgrade-guide`; GitHub's release page renders migration links lazily and selector probes come back empty.
- If browser tools are used anyway: `bsk_interact` takes `ref` inside `params` (`params={"ref":"@e29"}`), `bsk_inspect` `extract` rejects `context`/`expect`, and `bsk_interact evaluate` needs the top-level `observation_id` from the sync reply (or `unverified: true`). `bsk_session open` on `about:blank` can fail with `frame_unobservable`; navigate directly with `bsk_page`. Stop the session when done.
- jsdelivr serves `.d.ts` fine but rejects `.js` with `unsupported content type`; use unpkg for implementation files.
- Do not conclude "compatible" from a package that never calls `ctx`; report it as unaffected instead. Do not conclude "incompatible" from a version-range mismatch alone - a `^0.2.x` range that excludes an `rc` is a `peerDependencies`/`engines` note, while loading failure needs symbol evidence.
- Grep must cover `lib/**/*.js` and not just `lib/*.js`; helper subdirectories hide registrations.
- Keep the audit read-only: no edits, no `pnpm install`, no builds, no executing plugin code. If the user later asks for fixes, that is a separate change task.

## Verification

- Every table row has a plugin-side `file:line` from grep output and a target-side reference from the fetched `.d.ts` or implementation.
- Every version directory under the target's `docs/upgrade-guide` is either fetched with HTTP 200 or explicitly recorded as missing, and at least one guide body and the release notes were actually read.
- Every `ctx.*` member named in the report appears in a grep hit; packages with no `ctx` usage are labelled unaffected rather than compatible.
- The hard-breakage list contains only findings that a target-side declaration or implementation contradicts, and each needs-a-run item names a concrete behaviour to test.
- Run `git status --short` in the plugin root (or compare mtimes) and state that the audit produced no changes.

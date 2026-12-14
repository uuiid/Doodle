# Contract checks and tool recipes for the DSH plugin version audit

Companion to `SKILL.md`. Everything here is read-only.

## 1. Where the target-version evidence lives

| Source | How to read it | What it answers |
|---|---|---|
| Installed DSH checkout | `ls <checkout>/docs/upgrade-guide`, read `README.md` | Release notes are generated at pack time; a `v<T>` section says what changes when moving from vT to the next release |
| Tag tree | `https://api.github.com/repos/deepseek-ai/deepseek-harness/contents/docs/upgrade-guide?ref=<tag>` | The authoritative list of version directories that exist at the tag |
| Per-change guide | `https://api.github.com/repos/deepseek-ai/deepseek-harness/contents/docs/upgrade-guide/<version>?ref=<tag>` then raw `.../<version>/<entry>/guide.md` | Exact breaking change text, with the affected package and symbol |
| Release page | `https://github.com/deepseek-ai/deepseek-harness/releases/tag/<tag>` | Breaking / "Other changes" items not split into a guide directory |
| Published `.d.ts` | `https://cdn.jsdelivr.net/npm/@deepseek-ai/dsh-tools@<version>/lib/types/index.d.ts`, `schema.d.ts`, `json-schema.d.ts`, `@deepseek-ai/dsh-system-prompt@<version>/lib/types/index.d.ts` | The API contract that decides hard breakage |
| Implementation | `https://unpkg.com/@deepseek-ai/dsh-tools@<version>/lib/<file>.js` | Runtime semantics when a `.d.ts` is ambiguous |

Reading order that works: installed guide README -> contents API listing -> one guide body per relevant version -> release notes -> `.d.ts` -> implementation.

## 2. Plugin-side extraction recipes

```bash
# packages in the workspace
ls -1 <root> && cat <root>/package.json && cat <root>/pnpm-workspace.yaml

# per package manifest and build output
grep -nE "\"(name|type|main|exports|dependencies|peerDependencies|engines)\"" <pkg>/package.json
ls -1 <pkg>/lib

# external imports
for d in <pkg1> <pkg2>; do echo "=== $d"; find $d/lib -name '*.js' | while read f; do echo "-- $f"; grep -ohE "from ['\"][^'\"]+['\"]" "$f" | sort -u; done; done

# plugin entry shape
grep -nE "export const (name|inject|apply|Config)" <pkg>/lib/index.js

# call surface, with line numbers, including nested helper dirs
grep -rnE "ctx\.(tools|systemPrompt|effect|subprocess|fs|config|on)\b|tools\.(register|get)|defineTool|systemPrompt\.section" <pkg>/lib

# read the call site itself
sed -n '<a>,<b>p' <pkg>/lib/index.js
```

Record: package name, `inject` array contents, every registered tool name, every `systemPrompt.section` name, and any option passed to `defineTool`.

## 3. Symbol-by-symbol checklist

Compare each item below against the target `.d.ts` and quote the construct:

- [ ] `defineTool` accepted fields (`name`, `description`, `schema`/`input`, `output`, `execute`, annotations) - any required field added or removed.
- [ ] `ctx.tools.register` / `ctx.tools.get` signature and return type.
- [ ] `ctx.systemPrompt.section` option names and ordering semantics (`name`, `order`, priority).
- [ ] `inject` names the target service container still accepts.
- [ ] JSON-schema subset in `json-schema.d.ts`: `oneOf`, `null` unions, `additionalProperties: false`, `required`, arrays, nested objects.
- [ ] Output post-processing: `sanitizeForJson`, `JSON.parse(JSON.stringify(...))` - still accepted / still needed.
- [ ] Subprocess / fs / config surfaces the package uses beyond tools.
- [ ] Package `exports` subpaths the plugin imports still exist in the target version.

## 4. Classification checklist

**Hard breakage (certain to fail loading)**
- A named export the plugin imports no longer exists.
- A required field was added to `defineTool` / schema DSL objects the plugin builds.
- A signature changed in a way the call site cannot satisfy (arity, options object shape).
- An `inject` or config key the target rejects at load time.
- An output schema the target's enforced subset now rejects (e.g. a shape removed from the supported JSON Schema subset).

**Needs a real run (no static break)**
- DOM/selector assumptions (e.g. `contenteditable`, `data-*` hooks) against a rewritten client UI.
- Behavioural changes that only show at execute time (ordering, parallelism, diagnostics shape).
- Peer range mismatch that may or may not matter at load (semver prerelease vs `^0.x`).

**Unaffected**
- Pure-function library packages with no `ctx` usage; state that explicitly instead of "compatible".

## 5. Degraded-tool fallbacks

| Symptom | Cause | Fallback |
|---|---|---|
| `bsk_session open` -> `frame_unobservable` | about:blank frame not observable | `bsk_page(action="navigate", url=...)` then `bsk_session(action="sync")` |
| `bsk_interact` -> `invalid_params` unknown field `ref` | `ref` is not top-level | move it into `params={"ref":"@eN"}` |
| `bsk_inspect` `extract` -> "action conditions do not apply to tool.extract" | context/expect not accepted | call extract without `context`/`expect` |
| `bsk_interact evaluate` -> `observation_required` | no observation bound | pass the top-level `observation_id` from the sync reply, or `unverified: true` |
| selector evaluate returns `[]` on a GitHub release page | content rendered lazily | use `web_fetch` on the contents API / raw, or grep the installed checkout |
| `raw.githubusercontent.com/...` -> 404 | guessed path | list with `https://api.github.com/repos/.../contents/<dir>?ref=<tag>` first, fetch exact paths |
| jsdelivr `.js` -> `unsupported content type` | CDN refuses JS | `https://unpkg.com/@deepseek-ai/<pkg>@<version>/lib/<file>.js` |

Always `bsk_session(action="stop")` after browser work, including after failures.

## 6. Report skeleton

```
Verdict: <one line: which packages break, which need a run, which are unaffected>
Baseline <installed version> -> Target <tag>

| package | verdict | plugin-side evidence | target-side evidence |
|---|---|---|---|
| <name> | Hard breakage / Needs a run / Unaffected | lib/index.js:NNN | dsh-tools@<ver>/lib/types/index.d.ts:NNN |

Hard breakage detail (each: what the plugin does, what the target says, why it fails at load)
Needs a real run (each: what to observe, how)
Recommended order: <first package/behaviour to investigate, then next>
Nothing was modified; no build or install was run.
```

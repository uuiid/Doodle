---
name: doodle-production-db-request-shape-audit
description: Read-only audit that empirically checks whether a Doodle C++ request-body struct actually covers every field appearing in production JSON, by opening the production SQLite (E:/build/kitsu_new.db, mode=ro), counting the target task table and JSON parse success, tallying top-level keys, values, missing counts and content sub-type distribution, sampling rare types' real shapes, then cross-checking struct/enum source and the official API doc before concluding whether the struct can replace raw passthrough; also covers carrying that audit into a lossless struct completion (has_<field>_ flags with conditional to_json, DOODLE_JSON_SERIALIZE_ENUM_STRICT enums, full-population re-check, debug build and kitsu test-route regression) when the user asks for the fix itself. Use when asked whether request struct fields are complete, which fields production requests really carry, or whether struct serialization is lossless.
whenToUse: User asks to verify a Doodle request struct's field coverage against the production database (e.g. "生产库里 seedance2 任务的 data_request 实际都带哪些字段", "结构体是否完整覆盖透传字段", "能不能改成结构体迭代/序列化"), or wants evidence from E:/build/kitsu_new.db for a code assumption, or asks to complete the struct so the passthrough can be replaced without losing production data. Anything that writes to the production database stays out of scope.
---

# Doodle: production-DB request-shape audit (read-only, optionally carried into lossless struct completion)

Prove with production data, not assumptions, whether a C++ request struct (`*_request_t` in `src/doodle_core/metadata/<backend>/`) models every field that really occurs in stored request JSON, and whether struct serialization is a lossless replacement for the raw JSON passthrough path. The audit is read-only: no business code is written and no table is modified. Only when the user explicitly asks for the replacement/fix do you continue into the struct-completion phase (steps 10–15), and even then the database stays read-only.

## Steps

### A. Read-only evidence

1. **Locate the passthrough path and the struct.** Read the client that builds the request (e.g. `src/doodle_lib/http_client/seedance2_client.cpp`) and note exactly where the raw JSON is substituted by struct serialization (e.g. `l_video_request = in_task.data_request_.get<doodle::seedance2::video_request_t>();` plus any `add_ip_to_req`) and under which branch/model it runs — other models may still pass the original JSON through. Then read the struct and its enums (`src/doodle_core/metadata/<backend>/video_request.h` / `*_request.h`).
2. **Read the official API doc** for the endpoint whose body arrives in that column (e.g. `https://docs.volcengine.com/docs/zh/ark/create-video-generation-task-api.md`) and list the fields/types it documents, including any variants the struct does not model.
3. **Confirm the production DB exists and is readable, read-only:**
   ```bash
   ls -la "/e/build/kitsu_new.db"
   ```
   Open it with a read-only URI only — never a plain writable `sqlite3.connect(path)`:
   ```python
   db = sqlite3.connect('file:E:/build/kitsu_new.db?mode=ro', uri=True)
   ```
4. **Count the target table first** (run Python from the repo root, e.g. `cd /e/Doodle && python -c "..."`), scoping by the backend/model column so the number matches the claim under audit:
   ```sql
   SELECT COUNT(*) FROM seedance2_task_2 WHERE backend='seedance2'
   ```
   Report this total before any distribution; it is the denominator for every later percentage.
5. **Parse every request body and count failures** — pull `data_request` for `backend='seedance2' AND data_request IS NOT NULL`, `json.loads` each row, and print `解析成功: N 失败: M`. If failures are non-zero, fix the query/row scope before trusting any distribution.
6. **Tally keys, values and missing counts** with `collections.Counter`: count each top-level key across all parsed rows, and separately count the `type` of every element in the `content` array. Then count **value sets for enum-like keys** (e.g. `omni_reference_task_type` → `{'edit': 3043, 'extend': 3}`, `draft` → `{True: 2067}`) and, crucially, **how many rows are missing each optional key** (e.g. `缺失次数: {'ratio': 529, 'duration': 529, 'generate_audio': 529, 'watermark': 529}`). Report counts (and the resulting occurrence rate over the step-4 total), not a few example rows.
7. **Sample the rare types.** For any type with a small count, print 1–2 real serialized items, e.g.:
   ```sql
   SELECT data_request FROM seedance2_task_2
   WHERE backend='seedance2' AND data_request LIKE '%draft_task%' LIMIT 2
   ```
   so the statistics land on a concrete, quotable shape.
8. **Three-way alignment.** For every key/type present in production but absent from the struct/enum, grep the source to confirm the gap (`ops_grep` with `pattern=enum class video_content_type`, `afterContext=10`, `path=src/doodle_core/metadata/seedance2/video_request.h`), then compare against the doc from step 2. A key counts as "not modeled" only when data AND code AND doc agree.
9. **Conclude explicitly.** Produce a table of key → occurrence count → whether the struct models it, state whether struct serialization is lossy on the audited population, and say plainly if the user's premise ("switch to struct iteration") is not supported. If the only real usage of the struct sits in one model branch, say so instead of generalizing.

### B. Carry the audit into a lossless struct completion (only when the user asks for the change)

10. **Derive the struct change list from the step-6 counters, not from the doc.** Top-level keys production carries but the struct lacks go in as members; enum-like keys go in as enums whose value list is exactly what step 6 counted (no speculative values).
11. **Enums are strict.** Add or extend them with `DOODLE_JSON_SERIALIZE_ENUM_STRICT(...)` and map every value found in production — e.g. `enum class video_content_type { text, image, video, audio, draft_task };` and map the reference-task-type values (`edit`, `extend`) the Counter reported. Use the permissive/lax macro only if production data demands it, and say why.
12. **Any partially-missing optional key becomes a `has_<field>_` flag.** Step 6's missing counts are the trigger: if a key is absent on some rows (e.g. the 529 `draft_task` rows without `ratio`/`duration`/`generate_audio`/`watermark`), an unconditional `to_json` invents values for those rows. Give the struct `bool has_ratio_{false};` (same for `has_duration_`, `has_generate_audio_`, `has_watermark_`, `has_resolution_`, `has_role_`, ...), set the flag in `from_json` when the key is present, and guard the writer:
    ```cpp
    if (p.has_resolution_) j["resolution"] = p.resolution_;
    if (p.has_ratio_)      j["ratio"]      = p.ratio_;
    if (p.has_duration_)   j["duration"]   = p.duration_;
    ```
    Nested variants get the same treatment: a `draft_task` item carries `draft_task_id_` instead of `role_`, so `role` is only written when `has_role_`.
13. **Model the variant payloads.** Add the nested shape the sampling in step 7 showed (e.g. `{"type":"draft_task","draft_task":{"id":...}}` → a `draft_task_id_` member) and the top-level variant keys (`omni_reference_task_type`, `draft`) so struct iteration covers them.
14. **Switch the call site to struct iteration** in the client `.cpp` (replace the raw JSON walk with a `video_request_t` and its member iteration), keeping model-branch conditions as they were.
15. **Verify losslessness on the same DB, then build and regress.** Re-run the step-6 population query and confirm **all 9 top-level keys and all 4 content types are covered by the struct** (e.g. `顶层键（需全部被结构体覆盖）: content/model/resolution/duration/generate_audio/ratio/watermark/omni_reference_task_type/draft`, `content 类型: image_url/video_url/audio_url/text/draft_task`); build with `cmake_build(preset=debug_doodle, timeoutMs=3600000)`; start the local kitsu test server (`kitsu_server_start(mode=local, port=...)`, e.g. 50320) and curl each test route, e.g. `for r in seedance2-client sand-client kmt-image-client apipy-image-client http-sender; do curl -s -m 240 "http://127.0.0.1:<port>/api/doodle/test/$r"; done`, summing `pass` flags per group and requiring `N/N pass`. Add or keep a round-trip case for the newly modeled `draft_task` / `omni_reference_task_type` payloads.

## Pitfalls

- A writable connection is an audit failure: always `?mode=ro` (or equivalent) and never `INSERT`/`UPDATE`/`CREATE`/attach-for-write. The DB is a multi-hundred-MB production file. The read-only rule holds in the completion phase too.
- Do not report a key list from a handful of rows — the whole point is the full-population `Counter`, with the step-4 total as denominator.
- Presence counts are not enough: without the per-key **missing** counts you will happily emit optional keys that 529 rows never had, silently rewriting production history. Every optional key needs a `has_` flag when its missing count is non-zero.
- Distribution alone is not a finding: a key like `omni_reference_task_type` (3046 / 38668) is only decisive once you also confirm the enum/struct lacks it and the doc lists it.
- Check which branch actually overwrites the request body — a struct assignment that only runs for one model does not prove the passthrough path is replaced.
- JSON may carry variant items whose inner payload has a different shape (`{"type":"draft_task","draft_task":{"id":...}}`); sample them rather than inferring the shape from the doc, and do not assume `role` exists on them.
- Silent parse failures would bias the distribution — always print the failed count next to the success count.
- Do not add enum values that never occur in production just because the doc mentions them, and do not use a lax enum macro where `DOODLE_JSON_SERIALIZE_ENUM_STRICT` applies — it hides unknown values instead of failing loudly.

## Verification

- Output shows `mode=ro` (read-only) connection and zero write statements.
- Output shows the table total, then `解析成功: <total> 失败: 0` (or the failure count, with the scope fixed).
- Top-level keys, `content` sub-type counts, enum-like value sets and per-key missing counts are all reported, with occurrence rates shown.
- Every key/type flagged as "not modeled" has a real sampled JSON item plus a source grep result, and the final answer states a supported/excluded conclusion on replacing passthrough with struct serialization.
- Completion phase only: every production top-level key and content type is covered by the struct, `cmake_build(debug_doodle)` exits 0, and each curl'd `/api/doodle/test/<name>` route reports full pass counts.

Command templates, the reporting table layout, the `has_` flag / strict-enum implementation notes and the conclusion checklist live in `references/audit-playbook.md`.

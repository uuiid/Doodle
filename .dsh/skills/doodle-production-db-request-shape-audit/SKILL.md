---
name: doodle-production-db-request-shape-audit
description: Read-only audit that empirically checks whether a Doodle C++ request-body struct actually covers every field appearing in production JSON, by opening the production SQLite (E:/build/kitsu_new.db, mode=ro), counting the target task table and JSON parse success, tallying top-level keys and content sub-type distribution, sampling rare types' real shapes, then cross-checking struct/enum source and the official API doc before concluding whether the struct can replace raw passthrough; use when asked whether request struct fields are complete, which fields production requests really carry, or whether struct serialization is lossless.
whenToUse: User asks to verify a Doodle request struct's field coverage against the production database (e.g. "生产库里 seedance2 任务的 data_request 实际都带哪些字段", "结构体是否完整覆盖透传字段", "能不能改成结构体迭代/序列化"), or wants evidence from E:/build/kitsu_new.db for a code assumption. Tasks that write code or touch the schema are out of scope.
---

# Doodle: production-DB request-shape audit (read-only)

Prove with production data, not assumptions, whether a C++ request struct (`*_request_t` in `src/doodle_core/metadata/<backend>/`) models every field that really occurs in stored request JSON, and whether struct serialization is a lossless replacement for the raw JSON passthrough path. This is a read-only pipeline: no business code is written, no table is modified.

## Steps

1. **Locate the passthrough path and the struct.** Read the client that builds the request (e.g. `src/doodle_lib/http_client/seedance2_client.cpp`) and note exactly where the raw JSON is substituted by struct serialization (e.g. `l_request = l_video_request;`) and under which branch/model it runs — other models may still pass the original JSON through. Then read the struct and its enums (`src/doodle_core/metadata/<backend>/video_request.h` / `*_request.h`).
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
6. **Tally top-level keys and content sub-types** with `collections.Counter`: count each top-level key across all parsed rows, and separately count the `type` of every element in the `content` array. Report counts (and the resulting occurrence rate over the step-4 total), not a few example rows.
7. **Sample the rare types.** For any type with a small count, print 1–2 real serialized items, e.g.:
   ```sql
   SELECT data_request FROM seedance2_task_2
   WHERE backend='seedance2' AND data_request LIKE '%draft_task%' LIMIT 2
   ```
   so the statistics land on a concrete, quotable shape.
8. **Three-way alignment.** For every key/type present in production but absent from the struct/enum, grep the source to confirm the gap (`ops_grep` with `pattern=enum class video_content_type`, `afterContext=10`, `path=src/doodle_core/metadata/seedance2/video_request.h`), then compare against the doc from step 2. A key counts as "not modeled" only when data AND code AND doc agree.
9. **Conclude explicitly.** Produce a table of key → occurrence count → whether the struct models it, state whether struct serialization is lossy on the audited population, and say plainly if the user's premise ("switch to struct iteration") is not supported. If the only real usage of the struct sits in one model branch, say so instead of generalizing.

## Pitfalls

- A writable connection is an audit failure: always `?mode=ro` (or equivalent) and never `INSERT`/`UPDATE`/`CREATE`/attach-for-write. The DB is a multi-hundred-MB production file.
- Do not report a key list from a handful of rows — the whole point is the full-population `Counter`, with the step-4 total as denominator.
- Distribution alone is not a finding: a key like `omni_reference_task_type` (3046 / 38668) is only decisive once you also confirm the enum/struct lacks it and the doc lists it.
- Check which branch actually overwrites the request body — a struct assignment that only runs for one model does not prove the passthrough path is replaced.
- JSON may carry variant items whose inner payload has a different shape (`{"type":"draft_task","draft_task":{"id":...}}`); sample them rather than inferring the shape from the doc.
- Silent parse failures would bias the distribution — always print the failed count next to the success count.

## Verification

- Output shows `mode=ro` (read-only) connection and zero write statements.
- Output shows the table total, then `解析成功: <total> 失败: 0` (or the failure count, with the scope fixed).
- Top-level keys and `content` sub-type counts sum consistently with the total, with occurrence rates shown.
- Every key/type flagged as "not modeled" has a real sampled JSON item plus a source grep result, and the final answer states a supported/excluded conclusion on replacing passthrough with struct serialization.

Detailed command templates, the reporting table layout and the conclusion checklist live in `references/audit-playbook.md`.

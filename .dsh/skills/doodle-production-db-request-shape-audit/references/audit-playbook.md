# Audit playbook — production request-shape evidence

Command templates and reporting layout for `doodle-production-db-request-shape-audit`. Paths and table/column names below come from the audited case (`E:/build/kitsu_new.db`, table `seedance2_task_2`, columns `backend` / `data_request`, backend value `seedance2`); substitute your own when auditing another backend, but keep the read-only and full-population rules.

## 1. Read-only connection

```python
import sqlite3
conn = sqlite3.connect('file:E:/build/kitsu_new.db?mode=ro', uri=True)
cur = conn.cursor()
```

Equivalent read-only forms are acceptable; anything that can write (a bare path open followed by DDL/DML, `ATTACH` for writing, `VACUUM`) is not.

## 2. Total count (denominator)

```python
cur.execute("SELECT COUNT(*) FROM seedance2_task_2 WHERE backend='seedance2'")
print('seedance2 任务总数:', cur.fetchone()[0])
```

## 3. Full-population parse + key/type distribution

```python
import json, collections
cur.execute("SELECT data_request FROM seedance2_task_2 "
            "WHERE backend='seedance2' AND data_request IS NOT NULL")
top = collections.Counter()
ctype = collections.Counter()
ok = bad = 0
for (raw,) in cur:
    try:
        obj = json.loads(raw)
    except Exception:
        bad += 1
        continue
    ok += 1
    top.update(obj.keys())
    for item in obj.get('content', []) or []:
        if isinstance(item, dict):
            ctype[item.get('type')] += 1
print('解析成功:', ok, '失败:', bad)
print('顶层键:')
for k, n in top.most_common():
    print(f'  {k}: {n}')
print('content 子类型:')
for k, n in ctype.most_common():
    print(f'  {k}: {n}')
```

## 4. Enum-like value sets and per-key missing counts

Presence counts alone do not tell you whether a key may be omitted; this pass does. It is what turns "the struct lacks a field" into "the struct must only write the field when present".

```python
import json, collections, sqlite3
cur.execute("SELECT data_request FROM seedance2_task_2 "
            "WHERE backend='seedance2' AND data_request IS NOT NULL")
ort = collections.Counter()      # omni_reference_task_type values
dr = collections.Counter()       # draft values
missing = collections.Counter()  # rows lacking each optional key
rows = 0
OPTIONAL = ('resolution', 'ratio', 'duration', 'generate_audio', 'watermark',
            'omni_reference_task_type', 'draft')
for (raw,) in cur:
    if raw is None:
        continue
    obj = json.loads(raw)
    rows += 1
    if 'omni_reference_task_type' in obj:
        ort[obj['omni_reference_task_type']] += 1
    if 'draft' in obj:
        dr[obj['draft']] += 1
    for k in OPTIONAL:
        if k not in obj:
            missing[k] += 1
print('总行数:', rows)
print('omni_reference_task_type 取值:', dict(ort))
print('draft 取值:', dict(dr))
print('缺失次数:', dict(missing))
```

A non-zero missing count for a key means the key must be conditional in `to_json` (see section 7). Cross-check that the rows missing a key are the same population as the variant type you sampled in section 5 (e.g. all 529 rows missing the four keys are the `draft_task` rows) — that confirms the cause instead of guessing.

## 5. Rare-type sampling

```python
cur.execute("SELECT data_request FROM seedance2_task_2 "
            "WHERE backend='seedance2' AND data_request LIKE '%draft_task%' LIMIT 2")
for (raw,) in cur:
    for item in json.loads(raw).get('content', []) or []:
        if item.get('type') == 'draft_task':
            print('draft_task 项:', json.dumps(item, ensure_ascii=False))
```

Record the full nested shape (`{"type": "draft_task", "draft_task": {"id": ...}}`) so the struct member types match production, not the doc.

## 6. Source-side cross-check

- Asterisk the struct/type file first (e.g. `src/doodle_core/metadata/seedance2/video_request.h`) and grep the enums:
  `ops_grep(pattern="enum class video_content_type", path="src/doodle_core/metadata/seedance2/video_request.h", afterContext=10)`
- Grep the struct definition and every member name to build the "modeled or not" column.
- Locate the assignment that replaces the raw JSON (e.g. `l_video_request = in_task.data_request_.get<...>();`) and record the enclosing branch/condition.

## 7. Struct completion templates (only when the user asks for the change; DB stays read-only)

**Struct shape** — flags default to `false`/"absent" so a default-constructed struct never invents keys:

```cpp
struct DOODLE_CORE_API video_request_t {
  std::string model_;
  std::vector<video_content_t> content_;
  std::string resolution_;
  bool has_resolution_{false};
  std::string ratio_;
  bool has_ratio_{false};
  std::int32_t duration_{-1};
  bool has_duration_{false};
  bool generate_audio_{true};
  bool has_generate_audio_{false};
  bool watermark_{false};
  bool has_watermark_{false};
  omni_reference_task_type omni_reference_task_type_{...};
  bool has_omni_reference_task_type_{false};
  bool draft_{false};
  bool has_draft_{false};

  friend void from_json(const nlohmann::json& j, video_request_t& p) {
    // ... read required members ...
    p.has_resolution_ = j.contains("resolution");
    if (p.has_resolution_) p.resolution_ = j["resolution"];
    p.has_ratio_ = j.contains("ratio");
    if (p.has_ratio_) p.ratio_ = j["ratio"];
    // ... same for duration / generate_audio / watermark / omni_reference_task_type / draft
  }

  friend void to_json(nlohmann::json& j, const video_request_t& p) {
    j["model"]   = p.model_;
    j["content"] = p.content_;
    if (p.has_resolution_) j["resolution"] = p.resolution_;
    if (p.has_ratio_)      j["ratio"]      = p.ratio_;
    if (p.has_duration_)   j["duration"]   = p.duration_;
    if (p.has_generate_audio_) j["generate_audio"] = p.generate_audio_;
    if (p.has_watermark_)  j["watermark"]  = p.watermark_;
    if (p.has_omni_reference_task_type_) j["omni_reference_task_type"] = p.omni_reference_task_type_;
    if (p.has_draft_)      j["draft"]      = p.draft_;
  }
};
```

**Content variant** — `role` is not universal, so it too is conditional, and the `draft_task` payload gets its own member:

```cpp
struct DOODLE_CORE_API video_content_t {
  video_content_type type_;
  video_image_role role_{video_image_role::reference};
  bool has_role_{false};
  std::string text_;
  std::string url_;
  std::string draft_task_id_;
  // from_json sets has_role_ = j.contains("role");
  // to_json writes "role" only when has_role_, and "draft_task" only for type_ == draft_task
};
```

**Enums** — strict macro, values taken verbatim from the section-4 counters:

```cpp
enum class video_content_type {
  text,
  image,
  video,
  audio,
  draft_task,
};
DOODLE_JSON_SERIALIZE_ENUM_STRICT(
    video_content_type, {
                            {video_content_type::text, "text"},
                            {video_content_type::image, "image"},
                            {video_content_type::video, "video"},
                            {video_content_type::audio, "audio"},
                            {video_content_type::draft_task, "draft_task"},
                        })
```

Apply the same pattern to any other enum-like key (e.g. the reference-task-type values `edit` / `extend` reported by the Counter). Do not add values that only the doc lists.

**Call site** — replace the raw JSON walk with the struct and its member iteration (keeping the existing model-branch condition), e.g. in `src/doodle_lib/http_client/seedance2_client.cpp`:

```cpp
auto l_video_request = in_task.data_request_.get<doodle::seedance2::video_request_t>();
if (l_video_request.model_.starts_with("...")) {
  for (auto& l_content : l_video_request.content_) { /* operate on members */ }
}
```

## 8. Lossless re-check after the change (same DB, still read-only)

Re-run the section-3 query against the production DB and assert full coverage:

```python
import json, collections, sqlite3
cur.execute("SELECT data_request FROM seedance2_task_2 "
            "WHERE backend='seedance2' AND data_request IS NOT NULL")
top, ctype = collections.Counter(), collections.Counter()
for (raw,) in cur:
    obj = json.loads(raw)
    top.update(obj.keys())
    for item in obj.get('content', []) or []:
        ctype[item.get('type')] += 1
KEYS   = {'content', 'model', 'resolution', 'duration', 'generate_audio',
          'ratio', 'watermark', 'omni_reference_task_type', 'draft'}
TYPES  = {'image_url', 'video_url', 'audio_url', 'text', 'draft_task'}
print('顶层键（需全部被结构体覆盖）:', dict(top))
print('content 类型（需全部被结构体覆盖）:', dict(ctype))
print('未覆盖的顶层键:', set(top) - KEYS)
print('未覆盖的 content 类型:', set(ctype) - TYPES)
```

Both uncovered sets must be empty (9 top-level keys, 4 content types in the audited population — recount for another backend instead of assuming those numbers).

## 9. Build and regression

1. `cmake_build(preset="debug_doodle", timeoutMs=3600000)` — require exit 0 and no error diagnostics.
2. `kitsu_server_start(mode="local", port=50320)`; wait for the readiness report and note the exe/config it printed.
3. Curl each registered test route and count passes:

```bash
for r in seedance2-client sand-client kmt-image-client apipy-image-client http-sender; do
  echo "=== $r ==="
  curl -s -m 240 "http://127.0.0.1:50320/api/doodle/test/$r" \
    | python -c "import sys,json;d=json.load(sys.stdin);p=sum(1 for v in d.values() if isinstance(v,dict) and v.get('pass'));f=len(d)-p;print(f'{p}/{len(d)} pass');[print(k) for k,v in d.items() if isinstance(v,dict) and not v.get('pass')]"
done
```

Every group must report `N/N pass`; a failing group names the case to investigate.
4. Add a round-trip test for the newly modeled variants (`draft_task`, `omni_reference_task_type`) if none exists.

## 10. Report table layout

| 键 / 类型 | 生产出现次数 | 缺失次数 | 出现率（/总数） | 结构体是否建模 | 官方文档是否列出 |
|---|---|---|---|---|---|

Repeat the table for `content` sub-types (`type` values such as `image_url`, `video_url`, `audio_url`, `text`, `draft_task`) and add a separate small table for enum-like value sets.

## 11. Conclusion checklist

- [ ] Table total reported and used as denominator.
- [ ] Parse success/failure counts printed; failures explained or fixed.
- [ ] Every top-level key has a count and a missing count, not just the common ones.
- [ ] Enum-like keys have their full production value sets listed.
- [ ] Every production-only key has: sampled real JSON, source grep showing absence, doc entry showing presence.
- [ ] Struct assignment path(s) identified — be explicit if only one model branch overwrites the body.
- [ ] Verdict states whether struct serialization is lossless on this population, and whether passthrough can be replaced.
- [ ] Confirmed no write ever reached the database.
- [ ] Completion phase: every partially-present key is guarded by a `has_` flag, enums use `DOODLE_JSON_SERIALIZE_ENUM_STRICT` with production-derived values, section 8 reports no uncovered keys/types, build exits 0 and all test routes pass.

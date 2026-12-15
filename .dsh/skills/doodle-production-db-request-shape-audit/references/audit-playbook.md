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

## 4. Rare-type sampling

```python
cur.execute("SELECT data_request FROM seedance2_task_2 "
            "WHERE backend='seedance2' AND data_request LIKE '%draft_task%' LIMIT 2")
for (raw,) in cur:
    for item in json.loads(raw).get('content', []) or []:
        if item.get('type') == 'draft_task':
            print('draft_task 项:', json.dumps(item, ensure_ascii=False))
```

## 5. Source-side cross-check

- Asterisk the struct/type file first (e.g. `src/doodle_core/metadata/seedance2/video_request.h`) and grep the enums:
  `ops_grep(pattern="enum class video_content_type", path="src/doodle_core/metadata/seedance2/video_request.h", afterContext=10)`
- Grep the struct definition and every member name to build the "modeled or not" column.
- Locate the assignment that replaces the raw JSON (e.g. `l_request = l_video_request;`) and record the enclosing branch/condition.

## 6. Report table layout

| 键 / 类型 | 生产出现次数 | 出现率（/总数） | 结构体是否建模 | 官方文档是否列出 |
|---|---|---|---|---|

Repeat the table for `content` sub-types (`type` values such as `image_url`, `video_url`, `audio_url`, `text`, `draft_task`).

## 7. Conclusion checklist

- [ ] Table total reported and used as denominator.
- [ ] Parse success/failure counts printed; failures explained or fixed.
- [ ] Every top-level key has a count, not just the common ones.
- [ ] Every production-only key has: sampled real JSON, source grep showing absence, doc entry showing presence.
- [ ] Struct assignment path(s) identified — be explicit if only one model branch overwrites the body.
- [ ] Verdict states whether struct serialization is lossless on this population, and whether passthrough can be replaced.
- [ ] Confirmed no write ever reached the database.

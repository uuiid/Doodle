import { test, expect } from '@playwright/test';

import { URL, PERSON_ID, authHeader } from './config.js';
import { readJson } from './helpers.js';

// GET /api/data/sequences/with-tasks（sequences.cpp: get_get_entities_and_tasks）
//
// 实体选择在 entity_cte 里完成排序分页，任务与干系人连接在外层，
// 所以 offset/limit 以「序列」为单位，不会被任务数放大。

const DEBUG_SQL = `${URL}/api/doodle/debug/sql`;
const SEQUENCE_TYPE = 'e00f8293-81d8-4f04-8309-a6c2e0f652ec';

const blobOf = (u) => `X'${u.replace(/-/g, '').toUpperCase()}'`;
const q = (t) => `'${String(t).replace(/'/g, "''")}'`;

async function runSql(request, sql) {
  const res = await request.post(DEBUG_SQL, {
    headers: { 'Content-Type': 'application/json' },
    data: { sql },
  });
  const body = await readJson(res);
  const detail = `${body.status} ${JSON.stringify(body.body)}`;
  expect([200, 201], `debug/sql 返回异常：${detail}`).toContain(body.status);
  expect(body.body?.ok, `debug/sql 执行失败：${detail}`).toBe(true);
  return body.body;
}

async function fetchSequences(request, params = {}) {
  const search = new URLSearchParams();
  for (const [k, v] of Object.entries(params)) {
    if (Array.isArray(v)) v.forEach((item) => search.append(k, String(item)));
    else search.append(k, String(v));
  }
  const suffix = search.toString() ? `?${search}` : '';
  const res = await request.get(`${URL}/api/data/sequences/with-tasks${suffix}`, { headers: authHeader });
  return readJson(res);
}

async function requireSequences(request, params = {}) {
  const res = await fetchSequences(request, params);
  expect(res.status, `GET sequences/with-tasks 失败：${JSON.stringify(res.body)}`).toBe(200);
  expect(Array.isArray(res.body), `期望数组，实际：${JSON.stringify(res.body)}`).toBe(true);
  return res.body;
}

const names = (rows) => rows.map((r) => r.name);

test.describe('sequences with-tasks（CTE 分页）', () => {
  let ctx = null;

  test.beforeAll(async ({ request }) => {
    const probe = await fetchSequences(request);
    test.skip(
      probe.status !== 200,
      `需要 doodle_kitsu_supplement_test.exe 的 local 模式 + --dbPath + 库里有登录人员：${probe.status} ${JSON.stringify(
        probe.body
      )}`
    );

    const ids = { projectId: crypto.randomUUID(), taskTypeId: crypto.randomUUID(), taskStatusId: crypto.randomUUID() };
    await runSql(
      request,
      `INSERT INTO project(uuid, name) VALUES(${blobOf(ids.projectId)}, ${q('seq_cte_project')});`
    );
    await runSql(
      request,
      `INSERT INTO task_type(uuid, name, for_entity, allow_timelog, archived)
         VALUES(${blobOf(ids.taskTypeId)}, ${q('seq_cte_type')}, 0, 1, 0);`
    );
    await runSql(
      request,
      `INSERT INTO task_status(uuid, name, short_name, color, is_done, is_artist_allowed, is_client_allowed)
         VALUES(${blobOf(ids.taskStatusId)}, ${q('seq_cte_status')}, 'scs', '#ffffff', 0, 1, 1);`
    );

    // 4 个序列，任务数依次 0 / 1 / 3 / 0
    const counts = [0, 1, 3, 0];
    const modes = ['manual', 'ai', 'half_ai', 'manual'];
    const sequences = [];
    for (let i = 0; i < counts.length; ++i) {
      const seqId = crypto.randomUUID();
      const name = `seq_cte_${i}`;
      await runSql(
        request,
        `INSERT INTO entity(uuid, name, project_id, entity_type_id, production_mode)
           VALUES(${blobOf(seqId)}, ${q(name)}, ${blobOf(ids.projectId)}, ${blobOf(SEQUENCE_TYPE)}, ${q(
          modes[i]
        )});`
      );
      for (let t = 0; t < counts[i]; ++t) {
        const taskId = crypto.randomUUID();
        await runSql(
          request,
          `INSERT INTO task(uuid, name, entity_id, project_id, task_type_id, task_status_id)
             VALUES(${blobOf(taskId)}, ${q(`${name}_t${t}`)}, ${blobOf(seqId)}, ${blobOf(ids.projectId)}, ${blobOf(
            ids.taskTypeId
          )}, ${blobOf(ids.taskStatusId)});`
        );
        if (t === 0) {
          await runSql(
            request,
            `INSERT INTO assignations(person_id, task_id) VALUES(${blobOf(PERSON_ID)}, ${blobOf(taskId)});`
          );
        }
      }
      sequences.push({ id: seqId, name, tasks: counts[i], mode: modes[i] });
    }
    ctx = { ...ids, sequences };
  });

  test.afterAll(async ({ request }) => {
    if (!ctx) return;
    await runSql(request, `DELETE FROM project WHERE uuid = ${blobOf(ctx.projectId)};`);
    await runSql(request, `DELETE FROM task_status WHERE uuid = ${blobOf(ctx.taskStatusId)};`);
    await runSql(request, `DELETE FROM task_type WHERE uuid = ${blobOf(ctx.taskTypeId)};`);
  });

  test('按项目返回全部序列', async ({ request }) => {
    const rows = await requireSequences(request, { project_id: ctx.projectId, limit: 100 });
    expect(names(rows).sort()).toEqual(ctx.sequences.map((s) => s.name).sort());
    const seededByName = new Map(ctx.sequences.map((s) => [s.name, s]));
    for (const row of rows) expect(row.production_mode).toBe(seededByName.get(row.name).mode);
  });

  test('每个序列的任务数不受分页影响', async ({ request }) => {
    const rows = await requireSequences(request, { project_id: ctx.projectId, limit: 100 });
    const byName = new Map(rows.map((r) => [r.name, r]));
    for (const seeded of ctx.sequences) {
      const row = byName.get(seeded.name);
      expect(row, `缺少序列 ${seeded.name}`).toBeDefined();
      expect(row.tasks, `${seeded.name} 任务数不符`).toHaveLength(seeded.tasks);
    }
  });

  test('limit 以序列为单位，不随任务数放大', async ({ request }) => {
    const rows = await requireSequences(request, { project_id: ctx.projectId, limit: 2 });
    expect(rows).toHaveLength(2);
    expect(new Set(names(rows)).size).toBe(2);
  });

  test('offset/limit 按序列切分，逐页不重叠且顺序与全量一致', async ({ request }) => {
    const all = await requireSequences(request, { project_id: ctx.projectId, limit: 100 });
    const pageSize = 2;
    const paged = [];
    for (let offset = 0; offset < all.length; offset += pageSize) {
      const page = await requireSequences(request, { project_id: ctx.projectId, offset, limit: pageSize });
      expect(page.length).toBeGreaterThan(0);
      expect(page.length).toBeLessThanOrEqual(pageSize);
      paged.push(...names(page));
    }
    // 结果按 SQL 的 ORDER BY 保序，分页拼接必须与全量完全一致
    expect(paged).toEqual(names(all));
    expect(new Set(paged).size).toBe(paged.length);
  });

  test('结果按序列名升序（与 CTE 的 ORDER BY 一致）', async ({ request }) => {
    const rows = await requireSequences(request, { project_id: ctx.projectId, limit: 100 });
    const got = names(rows);
    expect(got).toEqual([...got].sort());
    expect(got).toEqual(ctx.sequences.map((s) => s.name).sort());
  });

  test('offset 超过总数返回空数组', async ({ request }) => {
    const rows = await requireSequences(request, { project_id: ctx.projectId, offset: 1000, limit: 10 });
    expect(rows).toEqual([]);
  });

  test('任务干系人仍被带出', async ({ request }) => {
    const rows = await requireSequences(request, { project_id: ctx.projectId, limit: 100 });
    const withAssignee = rows.filter((r) => (r.tasks || []).some((t) => (t.assignees || []).length > 0));
    expect(withAssignee.length, '应至少有一个任务带干系人').toBeGreaterThan(0);
    for (const row of withAssignee) {
      for (const task of row.tasks) {
        for (const personId of task.assignees ?? []) {
          expect(personId).toMatch(/^[0-9a-f]{8}-/);
        }
      }
    }
  });

  test('production_mode 单值与多值过滤', async ({ request }) => {
    const manual = await requireSequences(request, { project_id: ctx.projectId, production_mode: 'manual' });
    expect(names(manual).sort()).toEqual(['seq_cte_0', 'seq_cte_3']);

    const ai = await requireSequences(request, { project_id: ctx.projectId, production_mode: 'ai' });
    expect(names(ai)).toEqual(['seq_cte_1']);

    const halfAi = await requireSequences(request, { project_id: ctx.projectId, production_mode: 'half_ai' });
    expect(names(halfAi)).toEqual(['seq_cte_2']);

    const multi = await requireSequences(request, {
      project_id: ctx.projectId,
      production_mode: ['manual', 'ai'],
    });
    expect(names(multi).sort()).toEqual(['seq_cte_0', 'seq_cte_1', 'seq_cte_3']);
  });

  test('production_mode 过滤在分页前生效', async ({ request }) => {
    const all = await requireSequences(request, {
      project_id: ctx.projectId,
      production_mode: ['manual', 'ai'],
      limit: 100,
    });
    const paged = [];
    for (let offset = 0; offset < all.length; offset += 1) {
      const page = await requireSequences(request, {
        project_id: ctx.projectId,
        production_mode: ['manual', 'ai'],
        offset,
        limit: 1,
      });
      expect(page).toHaveLength(1);
      paged.push(...names(page));
    }
    expect(paged).toEqual(names(all));
  });

  test('production_mode 非法值返回 400', async ({ request }) => {
    const res = await fetchSequences(request, { project_id: ctx.projectId, production_mode: 'unknown' });
    expect(res.status).toBe(400);
    expect(JSON.stringify(res.body)).toContain('production_mode');
  });

  test('未登录返回 401', async ({ request }) => {
    const res = await request.get(`${URL}/api/data/sequences/with-tasks`);
    const body = await readJson(res);
    expect(body.status).toBe(401);
    expect(JSON.stringify(body.body)).toContain('请先登录');
  });
});

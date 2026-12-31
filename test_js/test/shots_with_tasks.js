import { test, expect } from '@playwright/test';

import { URL, NIL_ID, PERSON_ID, authHeader } from './config.js';
import { readJson } from './helpers.js';

// GET /api/data/shots/with-tasks（shots.cpp: make_shots_with_tasks_result）
//
// 这条路由的 offset / limit 以「镜头」为单位：实体选择在 entity_cte 里完成排序分页，
// 任务与 assignee 的连接在外层做，所以一个镜头有几个任务都只占一条记录。
// 用例需要可写库与造数通道，所以必须用 doodle_kitsu_supplement_test.exe 的 local 模式启动，
// 并指定 --dbPath；debug/sql 只在测试 exe 上注册。

const DEBUG_SQL = `${URL}/api/doodle/debug/sql`;

const SHOT_TYPE = 'c8b65ac0-e0b7-4da5-b4d2-9b466be0788e';
const SEQUENCE_TYPE = 'e00f8293-81d8-4f04-8309-a6c2e0f652ec';

function blobOf(uuid) {
  return `X'${uuid.replace(/-/g, '').toUpperCase()}'`;
}

function q(text) {
  return `'${String(text).replace(/'/g, "''")}'`;
}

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

async function fetchShots(request, params = {}) {
  const query = new URLSearchParams();
  for (const [k, v] of Object.entries(params)) {
    if (Array.isArray(v)) v.forEach((item) => query.append(k, String(item)));
    else query.append(k, String(v));
  }
  const suffix = query.toString() ? `?${query}` : '';
  const res = await request.get(`${URL}/api/data/shots/with-tasks${suffix}`, { headers: authHeader });
  return readJson(res);
}

async function requireShots(request, params = {}) {
  const res = await fetchShots(request, params);
  expect(res.status, `GET with-tasks 失败：${JSON.stringify(res.body)}`).toBe(200);
  expect(Array.isArray(res.body), `期望数组，实际：${JSON.stringify(res.body)}`).toBe(true);
  return res.body;
}

function shotNames(rows) {
  return rows.map((r) => r.name);
}

function totalTaskCount(rows) {
  return rows.reduce((sum, r) => sum + (r.tasks?.length ?? 0), 0);
}

// 造数：序列 → 3 个镜头（1 任务/1 干系人、2 任务/每任务 2 干系人、无任务），外加 1 个散镜头
async function seedScenario(request, ids) {
  const sequenceId = crypto.randomUUID();
  const ctx = { ...ids, sequenceId, sequenceName: 'sc01', shots: [] };

  await runSql(
    request,
    `INSERT INTO entity(uuid, name, project_id, entity_type_id)
       VALUES(${blobOf(sequenceId)}, ${q(ctx.sequenceName)}, ${blobOf(ctx.projectId)}, ${blobOf(SEQUENCE_TYPE)});`
  );

  const definitions = [
    { name: 'sh010', tasks: 1, assigneesPerTask: 1, mode: 'manual' },
    { name: 'sh020', tasks: 2, assigneesPerTask: 2, mode: 'ai' },
    { name: 'sh030', tasks: 0, assigneesPerTask: 0, mode: 'half_ai' },
  ];

  for (const def of definitions) {
    const shotId = crypto.randomUUID();
    await runSql(
      request,
      `INSERT INTO entity(uuid, name, project_id, entity_type_id, parent_id, nb_frames, production_mode)
         VALUES(${blobOf(shotId)}, ${q(def.name)}, ${blobOf(ctx.projectId)}, ${blobOf(SHOT_TYPE)}, ${blobOf(
        sequenceId
      )}, 96, ${q(def.mode)});`
    );
    await runSql(
      request,
      `INSERT INTO entity_shot_extend(uuid, entity_id, frame_in, frame_out)
         VALUES(${blobOf(crypto.randomUUID())}, ${blobOf(shotId)}, 1001, 1096);`
    );

    const tasks = [];
    for (let i = 0; i < def.tasks; ++i) {
      const taskId = crypto.randomUUID();
      const taskName = `${def.name}_task${i}`;
      await runSql(
        request,
        `INSERT INTO task(uuid, name, entity_id, project_id, task_type_id, task_status_id)
           VALUES(${blobOf(taskId)}, ${q(taskName)}, ${blobOf(shotId)}, ${blobOf(ctx.projectId)}, ${blobOf(
          ctx.taskTypeId
        )}, ${blobOf(ctx.taskStatusId)});`
      );
      const assignees = [];
      for (let a = 0; a < def.assigneesPerTask; ++a) {
        const personId = a === 0 ? PERSON_ID : crypto.randomUUID();
        if (personId !== PERSON_ID) {
          await runSql(
            request,
            `INSERT INTO person(uuid, first_name, last_name, email, active, archived)
               VALUES(${blobOf(personId)}, 'seed', 'assignee', ${q(
              `${personId}@example.com`
            )}, 1, 0);`
          );
        }
        await runSql(
          request,
          `INSERT INTO assignations(person_id, task_id) VALUES(${blobOf(personId)}, ${blobOf(taskId)});`
        );
        assignees.push(personId);
      }
      tasks.push({ id: taskId, name: taskName, assignees });
    }

    ctx.shots.push({ id: shotId, name: def.name, tasks, mode: def.mode });
  }

  const looseId = crypto.randomUUID();
  await runSql(
    request,
    `INSERT INTO entity(uuid, name, project_id, entity_type_id, production_mode)
       VALUES(${blobOf(looseId)}, 'loose_shot', ${blobOf(ctx.projectId)}, ${blobOf(SHOT_TYPE)}, 'manual');`
  );
  ctx.shots.push({ id: looseId, name: 'loose_shot', tasks: [], mode: 'manual' });

  return ctx;
}

test.describe('shots with-tasks（CTE 分页）', () => {
  let ctx = null;

  test.beforeAll(async ({ request }) => {
    const probe = await fetchShots(request);
    test.skip(
      probe.status !== 200,
      `需要 doodle_kitsu_supplement_test.exe 的 local 模式 + --dbPath + 库里有登录人员：${probe.status} ${JSON.stringify(
        probe.body
      )}`
    );

    const ids = {
      projectId: crypto.randomUUID(),
      taskTypeId: crypto.randomUUID(),
      taskStatusId: crypto.randomUUID(),
    };
    await runSql(
      request,
      `INSERT INTO project(uuid, name) VALUES(${blobOf(ids.projectId)}, ${q('shots_cte_project')});`
    );
    await runSql(
      request,
      `INSERT INTO task_type(uuid, name, for_entity, allow_timelog, archived)
         VALUES(${blobOf(ids.taskTypeId)}, ${q('shots_cte_type')}, 0, 1, 0);`
    );
    await runSql(
      request,
      `INSERT INTO task_status(uuid, name, short_name, color, is_done, is_artist_allowed, is_client_allowed)
         VALUES(${blobOf(ids.taskStatusId)}, ${q('shots_cte_status')}, 'ssc', '#ffffff', 0, 1, 1);`
    );

    ctx = await seedScenario(request, ids);
  });

  test.afterAll(async ({ request }) => {
    if (!ctx) return;
    await runSql(request, `DELETE FROM project WHERE uuid = ${blobOf(ctx.projectId)};`);
    await runSql(request, `DELETE FROM task_status WHERE uuid = ${blobOf(ctx.taskStatusId)};`);
    await runSql(request, `DELETE FROM task_type WHERE uuid = ${blobOf(ctx.taskTypeId)};`);
  });

  test('GET — 按项目返回全部镜头及其字段', async ({ request }) => {
    const rows = await requireShots(request, { project_id: ctx.projectId });
    expect(shotNames(rows).sort()).toEqual(ctx.shots.map((s) => s.name).sort());
    const seededByName = new Map(ctx.shots.map((s) => [s.name, s]));
    for (const row of rows) {
      expect(row.project_id).toBe(ctx.projectId);
      expect(row.project_name).toBe('shots_cte_project');
      expect(row.entity_type_id).toBe(SHOT_TYPE);
      expect(row.production_mode).toBe(seededByName.get(row.name).mode);
      expect(Array.isArray(row.tasks)).toBe(true);
    }
  });

  test('GET — 场次名称随镜头返回，散镜头场次为 nil', async ({ request }) => {
    const rows = await requireShots(request, { project_id: ctx.projectId });
    for (const row of rows) {
      if (row.name === 'loose_shot') {
        expect([NIL_ID, null]).toContain(row.sequence_id);
        expect(row.sequence_name).toBe('');
        continue;
      }
      expect(row.sequence_id).toBe(ctx.sequenceId);
      expect(row.sequence_name).toBe(ctx.sequenceName);
    }
  });

  test('GET — 任务按镜头分组，每个任务带上它的 assignees', async ({ request }) => {
    const rows = await requireShots(request, { project_id: ctx.projectId });
    const byName = new Map(rows.map((r) => [r.name, r]));

    for (const seeded of ctx.shots) {
      const row = byName.get(seeded.name);
      expect(row, `缺少镜头 ${seeded.name}`).toBeDefined();
      expect(row.id).toBe(seeded.id);
      if (seeded.tasks.length === 0) {
        expect(row.tasks).toEqual([]);
        continue;
      }
      // 每个任务至少出现一次，且出现过的任务 id 都在造数范围内
      const seededTaskIds = new Set(seeded.tasks.map((t) => t.id));
      expect(row.tasks.length).toBeGreaterThanOrEqual(seeded.tasks.length);
      for (const task of row.tasks) {
        expect(seededTaskIds.has(task.id)).toBe(true);
        expect(task.entity_id).toBe(seeded.id);
      }
      expect(new Set(row.tasks.map((t) => t.id)).size).toBe(seeded.tasks.length);
    }
  });

  test('GET — 镜头数不受任务与 assignee 数量影响（分页单位是镜头）', async ({ request }) => {
    const rows = await requireShots(request, { project_id: ctx.projectId, limit: 100 });
    expect(rows).toHaveLength(ctx.shots.length);
    expect(new Set(shotNames(rows)).size).toBe(ctx.shots.length);

    const sh020 = rows.filter((r) => r.name === 'sh020');
    expect(sh020).toHaveLength(1);
    expect(sh020[0].tasks.length).toBeGreaterThan(0);
  });

  test('GET — limit=2 只返回 2 条镜头记录', async ({ request }) => {
    const rows = await requireShots(request, { project_id: ctx.projectId, limit: 2 });
    expect(rows).toHaveLength(2);
    expect(totalTaskCount(rows)).toBeGreaterThan(0);
  });

  test('GET — offset/limit 按镜头切分，逐页不重叠且拼起来等于全量', async ({ request }) => {
    const all = await requireShots(request, { project_id: ctx.projectId });
    const pageSize = 2;
    const paged = [];
    for (let offset = 0; offset < all.length; offset += pageSize) {
      const page = await requireShots(request, { project_id: ctx.projectId, offset, limit: pageSize });
      expect(page.length).toBeGreaterThan(0);
      expect(page.length).toBeLessThanOrEqual(pageSize);
      paged.push(...shotNames(page));
    }
    expect(paged).toEqual(shotNames(all));
    expect(new Set(paged).size).toBe(paged.length);
  });

  test('GET — offset 超过总数返回空数组', async ({ request }) => {
    const rows = await requireShots(request, { project_id: ctx.projectId, offset: 1000, limit: 10 });
    expect(rows).toEqual([]);
  });

  test('GET — episode_id / sequence_id 过滤', async ({ request }) => {
    // 按场次过滤：镜头直接挂在场次下，条件命中
    const bySequence = await requireShots(request, { project_id: ctx.projectId, sequence_id: ctx.sequenceId });
    expect(shotNames(bySequence).sort()).toEqual(['sh010', 'sh020', 'sh030']);

    // 不存在的 id 一律返回空
    const missing = await requireShots(request, { project_id: ctx.projectId, episode_id: crypto.randomUUID() });
    expect(missing).toEqual([]);
  });

  test('GET — entity_type_id 过滤', async ({ request }) => {
    const shots = await requireShots(request, { project_id: ctx.projectId, entity_type_id: SHOT_TYPE });
    expect(shots).toHaveLength(ctx.shots.length);

    const sequences = await requireShots(request, { project_id: ctx.projectId, entity_type_id: SEQUENCE_TYPE });
    expect(shotNames(sequences)).toEqual([ctx.sequenceName]);
    expect(totalTaskCount(sequences)).toBe(0);
  });

  test('GET — production_mode 单值过滤', async ({ request }) => {
    const manual = await requireShots(request, { project_id: ctx.projectId, production_mode: 'manual' });
    expect(shotNames(manual).sort()).toEqual(['loose_shot', 'sh010']);

    const ai = await requireShots(request, { project_id: ctx.projectId, production_mode: 'ai' });
    expect(shotNames(ai)).toEqual(['sh020']);

    const halfAi = await requireShots(request, { project_id: ctx.projectId, production_mode: 'half_ai' });
    expect(shotNames(halfAi)).toEqual(['sh030']);
  });

  test('GET — production_mode 多值按 OR 过滤', async ({ request }) => {
    const rows = await requireShots(request, {
      project_id: ctx.projectId,
      production_mode: ['manual', 'ai'],
    });
    expect(shotNames(rows).sort()).toEqual(['loose_shot', 'sh010', 'sh020']);
  });

  test('GET — production_mode 与 entity_type_id / sequence_id 组合过滤', async ({ request }) => {
    const bySequence = await requireShots(request, {
      project_id: ctx.projectId,
      sequence_id: ctx.sequenceId,
      production_mode: 'ai',
    });
    expect(shotNames(bySequence)).toEqual(['sh020']);

    const byType = await requireShots(request, {
      project_id: ctx.projectId,
      entity_type_id: SHOT_TYPE,
      production_mode: 'half_ai',
    });
    expect(shotNames(byType)).toEqual(['sh030']);
  });

  test('GET — production_mode 过滤在分页前生效', async ({ request }) => {
    const paged = await requireShots(request, {
      project_id: ctx.projectId,
      production_mode: ['manual', 'ai'],
      limit: 1,
      offset: 0,
    });
    expect(shotNames(paged)).toEqual(['loose_shot']);

    const nextPage = await requireShots(request, {
      project_id: ctx.projectId,
      production_mode: ['manual', 'ai'],
      limit: 2,
      offset: 1,
    });
    expect(shotNames(nextPage)).toEqual(['sh010', 'sh020']);
  });

  test('GET — production_mode 非法值返回 400', async ({ request }) => {
    const res = await fetchShots(request, { project_id: ctx.projectId, production_mode: 'unknown' });
    expect(res.status).toBe(400);
    expect(JSON.stringify(res.body)).toContain('production_mode');
  });

  test('GET — person_id 参数已移除，传了也不影响结果', async ({ request }) => {
    const all = await requireShots(request, { project_id: ctx.projectId });
    const withParam = await requireShots(request, { project_id: ctx.projectId, person_id: PERSON_ID });
    expect(shotNames(withParam).sort()).toEqual(shotNames(all).sort());
  });

  test('GET — 结果按 剧集/场次/镜头 名排序', async ({ request }) => {
    const rows = await requireShots(request, { project_id: ctx.projectId });
    const names = shotNames(rows);
    // 有场次的镜头按 场次名、镜头名 升序；散镜头场次为 NULL，SQLite 中 NULL 排最前
    expect(names.filter((n) => n !== 'loose_shot')).toEqual(['sh010', 'sh020', 'sh030']);
    expect(names[0]).toBe('loose_shot');
    expect(names).toHaveLength(4);
  });

  test('GET — 未登录返回 401', async ({ request }) => {
    const res = await request.get(`${URL}/api/data/shots/with-tasks`);
    const body = await readJson(res);
    expect(body.status).toBe(401);
    expect(JSON.stringify(body.body)).toContain('请先登录');
  });
});

import { test, expect } from '@playwright/test';

import { URL, authHeader } from './config.js';
import { readJson } from './helpers.js';

const DEBUG_SQL = `${URL}/api/doodle/debug/sql`;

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

async function fetchAssets(request, params = {}) {
  const search = new URLSearchParams();
  for (const [k, v] of Object.entries(params)) {
    if (Array.isArray(v)) v.forEach((item) => search.append(k, String(item)));
    else search.append(k, String(v));
  }
  const suffix = search.toString() ? `?${search}` : '';
  const res = await request.get(`${URL}/api/data/assets/with-tasks${suffix}`, { headers: authHeader });
  return readJson(res);
}

async function requireAssets(request, params = {}) {
  const res = await fetchAssets(request, params);
  expect(res.status, `GET assets/with-tasks 失败：${JSON.stringify(res.body)}`).toBe(200);
  expect(Array.isArray(res.body), `期望数组，实际：${JSON.stringify(res.body)}`).toBe(true);
  return res.body;
}

const names = (rows) => rows.map((r) => r.name);

test.describe('assets with-tasks（production_mode 过滤）', () => {
  let ctx = null;

  test.beforeAll(async ({ request }) => {
    const probe = await fetchAssets(request, { project_id: crypto.randomUUID() });
    test.skip(
      probe.status !== 200,
      `需要 doodle_kitsu_supplement_test.exe 的 local 模式 + --dbPath + 库里有登录人员：${probe.status} ${JSON.stringify(
        probe.body
      )}`
    );

    const ids = {
      projectId: crypto.randomUUID(),
      assetTypeId: crypto.randomUUID(),
    };
    await runSql(
      request,
      `INSERT INTO project(uuid, name) VALUES(${blobOf(ids.projectId)}, ${q('assets_cte_project')});`
    );
    await runSql(
      request,
      `INSERT INTO asset_type(uuid, name, short_name, archived, entity_category)
         VALUES(${blobOf(ids.assetTypeId)}, ${q(`assets_cte_type_${ids.assetTypeId}`)}, 'act', 0, 'asset');`
    );

    const modes = ['manual', 'ai', 'half_ai'];
    const assets = [];
    for (const mode of modes) {
      const assetId = crypto.randomUUID();
      const name = `asset_${mode}`;
      await runSql(
        request,
        `INSERT INTO entity(uuid, name, project_id, entity_type_id, production_mode)
           VALUES(${blobOf(assetId)}, ${q(name)}, ${blobOf(ids.projectId)}, ${blobOf(ids.assetTypeId)}, ${q(
          mode
        )});`
      );
      await runSql(
        request,
        `INSERT INTO entity_asset_extend_2(uuid, entity_id)
           VALUES(${blobOf(crypto.randomUUID())}, ${blobOf(assetId)});`
      );
      assets.push({ id: assetId, name, mode });
    }
    ctx = { ...ids, assets };
  });

  test.afterAll(async ({ request }) => {
    if (!ctx) return;
    await runSql(request, `DELETE FROM project WHERE uuid = ${blobOf(ctx.projectId)};`);
    await runSql(request, `DELETE FROM asset_type WHERE uuid = ${blobOf(ctx.assetTypeId)};`);
  });

  test('按项目返回全部资产及 production_mode', async ({ request }) => {
    const rows = await requireAssets(request, { project_id: ctx.projectId, limit: 100 });
    expect(names(rows).sort()).toEqual(ctx.assets.map((a) => a.name).sort());
    const seededByName = new Map(ctx.assets.map((a) => [a.name, a]));
    for (const row of rows) expect(row.production_mode).toBe(seededByName.get(row.name).mode);
  });

  test('production_mode 单值与多值过滤', async ({ request }) => {
    const manual = await requireAssets(request, { project_id: ctx.projectId, production_mode: 'manual' });
    expect(names(manual)).toEqual(['asset_manual']);

    const ai = await requireAssets(request, { project_id: ctx.projectId, production_mode: 'ai' });
    expect(names(ai)).toEqual(['asset_ai']);

    const halfAi = await requireAssets(request, { project_id: ctx.projectId, production_mode: 'half_ai' });
    expect(names(halfAi)).toEqual(['asset_half_ai']);

    const multi = await requireAssets(request, {
      project_id: ctx.projectId,
      production_mode: ['manual', 'ai'],
    });
    expect(names(multi).sort()).toEqual(['asset_ai', 'asset_manual']);
  });

  test('production_mode 与 entity_type_id 组合过滤', async ({ request }) => {
    const rows = await requireAssets(request, {
      project_id: ctx.projectId,
      entity_type_id: ctx.assetTypeId,
      production_mode: 'ai',
    });
    expect(names(rows)).toEqual(['asset_ai']);
  });

  test('production_mode 过滤在分页前生效', async ({ request }) => {
    const all = await requireAssets(request, {
      project_id: ctx.projectId,
      production_mode: ['manual', 'ai'],
      limit: 100,
    });
    const paged = [];
    for (let offset = 0; offset < all.length; offset += 1) {
      const page = await requireAssets(request, {
        project_id: ctx.projectId,
        production_mode: ['manual', 'ai'],
        offset,
        limit: 1,
      });
      expect(page).toHaveLength(1);
      expect(['manual', 'ai']).toContain(page[0].production_mode);
      paged.push(...names(page));
    }
    expect(paged.sort()).toEqual(names(all).sort());
    expect(new Set(paged).size).toBe(paged.length);
  });

  test('production_mode 非法值返回 400', async ({ request }) => {
    const res = await fetchAssets(request, { project_id: ctx.projectId, production_mode: 'unknown' });
    expect(res.status).toBe(400);
    expect(JSON.stringify(res.body)).toContain('production_mode');
  });
});

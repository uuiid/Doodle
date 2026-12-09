import { test, expect } from '@playwright/test';

import jwt_encode from 'jwt-encode';

import { URL, KITSU_COOKIE, authHeader } from './config.js';
import { readJson } from './helpers.js';

// PUT /api/data/projects/{project_id}/entities/{entity_id}/casting
//   （casting.cpp: DOODLE_HTTP_FUN_OVERRIDE_IMPLEMENT(data_project_entities_casting, put)）
//
// 回归点：同一镜头重复提交同一批资产时，entity_link 不允许越积越多。
// 修复前 handler 把请求体扫两遍——第一遍按 entity_in_id 找已有关联（前端 payload 只有 asset_id，
// 该字段为空，所以 UPDATE 分支永远是空的），第二遍只判断「序列上有没有这条 link」就 INSERT，
// 于是每次 PUT 都给同一 (shot, asset) 再插一条，接口返回的 Casting 列表越来越长。
//
// 用例自己造数（project / studio / person / asset_type / sequence / shot / asset），
// 走 POST /api/doodle/debug/sql，所以必须用 doodle_kitsu_supplement_test.exe 的 local 模式 + --dbPath。
// 断言里的 entity_link 行数直接查库，不经过接口，避免「接口自己也去重」掩盖问题。

const DEBUG_SQL = `${URL}/api/doodle/debug/sql`;

const SEQUENCE_TYPE = 'e00f8293-81d8-4f04-8309-a6c2e0f652ec';
const SHOT_TYPE = 'c8b65ac0-e0b7-4da5-b4d2-9b466be0788e';
const EPISODE_TYPE = '8a5067a7-f1d8-4954-9a1e-ac70738fa00d';

// 登录态用本机真实登录凭据（KITSU_COOKIES）；config.js 里那条 JWT 的 sub 在库中通常没有对应 person，
// 只能用来验证签名类 401，不能拿来做业务请求。
function subjectOf(token) {
  const list = token.replace(/^access_token_cookie=/, '');
  const payload = list.split('.')[1];
  return JSON.parse(Buffer.from(payload, 'base64url').toString('utf8')).sub;
}

const LOGIN_SUBJECT = subjectOf(KITSU_COOKIE);

const LOGIN_HEADER = { Cookie: `access_token_cookie=${KITSU_COOKIE}` };

// 造数用的 person：每条用例组随机生成，避免和库里既有数据撞 uuid
const CASTING_PERSON_ID = crypto.randomUUID();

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

async function queryRows(request, sql) {
  const body = await runSql(request, sql);
  return body.rows ?? [];
}

async function countLinks(request, inId) {
  const rows = await queryRows(
    request,
    `SELECT COUNT(*) AS n FROM entity_link WHERE entity_in_id = ${blobOf(inId)};`
  );
  return Number(rows[0].n);
}

async function linksOf(request, inId) {
  return queryRows(
    request,
    `SELECT hex(entity_out_id) AS out_hex, nb_occurences, label FROM entity_link
       WHERE entity_in_id = ${blobOf(inId)} ORDER BY entity_out_id;`
  );
}

async function putCasting(request, projectId, entityId, payload, headers = LOGIN_HEADER) {
  const res = await request.put(`${URL}/api/data/projects/${projectId}/entities/${entityId}/casting`, {
    headers: { ...headers, 'Content-Type': 'application/json' },
    data: payload,
  });
  return readJson(res);
}

async function getCasting(request, projectId, entityId, headers = LOGIN_HEADER) {
  const res = await request.get(`${URL}/api/data/projects/${projectId}/entities/${entityId}/casting`, {
    headers,
  });
  return readJson(res);
}

async function seedCastingScenario(request) {
  const ctx = {
    projectId: crypto.randomUUID(),
    studioId: crypto.randomUUID(),
    assetTypeId: crypto.randomUUID(),
    sequenceId: crypto.randomUUID(),
    shotAId: crypto.randomUUID(),
    shotBId: crypto.randomUUID(),
    assetIds: [crypto.randomUUID(), crypto.randomUUID(), crypto.randomUUID()],
    assetTypeName: `casting_type_${crypto.randomUUID().slice(0, 8)}`,
    sequenceName: `casting_seq_${crypto.randomUUID().slice(0, 8)}`,
  };
  ctx.shotIds = [ctx.shotAId, ctx.shotBId];

  await runSql(
    request,
    `INSERT INTO studio(uuid, name, color) VALUES(${blobOf(ctx.studioId)}, ${q(
      `casting_studio_${ctx.studioId.slice(0, 8)}`
    )}, '#ffffff');`
  );
  await runSql(
    request,
    `UPDATE person SET role = 'admin' WHERE hex(uuid) = upper(replace(${q(LOGIN_SUBJECT)}, '-', '')) AND role IS NULL;`
  );

  await runSql(
    request,
    `INSERT INTO person(uuid, first_name, last_name, email, role, studio_id)
       VALUES(${blobOf(CASTING_PERSON_ID)}, 'casting', 'tester', ${q(
         `${CASTING_PERSON_ID.slice(0, 8)}@casting.test`
       )}, 'admin', ${blobOf(ctx.studioId)});`
  );
  await runSql(
    request,
    `INSERT INTO project(uuid, name) VALUES(${blobOf(ctx.projectId)}, ${q(
      `casting_project_${ctx.projectId.slice(0, 8)}`
    )});`
  );
  await runSql(
    request,
    `INSERT INTO project_person_link(project_id, person_id) VALUES(${blobOf(ctx.projectId)}, ${blobOf(
      CASTING_PERSON_ID
    )});`
  );
  await runSql(
    request,
    `INSERT INTO asset_type(uuid, name, short_name, archived) VALUES(${blobOf(ctx.assetTypeId)}, ${q(
      ctx.assetTypeName
    )}, 'ct', 0);`
  );
  await runSql(
    request,
    `INSERT INTO entity(uuid, name, project_id, entity_type_id, parent_id, canceled)
       VALUES(${blobOf(ctx.sequenceId)}, ${q(ctx.sequenceName)}, ${blobOf(ctx.projectId)}, ${blobOf(
      SEQUENCE_TYPE
    )}, NULL, 0);`
  );
  for (const [index, shotId] of ctx.shotIds.entries()) {
    await runSql(
      request,
      `INSERT INTO entity(uuid, name, project_id, entity_type_id, parent_id, canceled)
         VALUES(${blobOf(shotId)}, ${q(`${ctx.sequenceName}_sh0${index + 10}`)}, ${blobOf(
           ctx.projectId
         )}, ${blobOf(SHOT_TYPE)}, ${blobOf(ctx.sequenceId)}, 0);`
    );
  }
  for (const [index, assetId] of ctx.assetIds.entries()) {
    await runSql(
      request,
      `INSERT INTO entity(uuid, name, project_id, entity_type_id, parent_id, canceled)
         VALUES(${blobOf(assetId)}, ${q(`asset_${index}`)}, ${blobOf(ctx.projectId)}, ${blobOf(
           ctx.assetTypeId
         )}, NULL, 0);`
    );
  }
  return ctx;
}

function payloadOf(assetIds, label = 'animate') {
  return assetIds.map((assetId) => ({ asset_id: assetId, label, nb_occurences: 1 }));
}

// 每条用例用独立镜头，互不干扰
async function createShot(request, ctx, name) {
  const shotId = crypto.randomUUID();
  await runSql(
    request,
    `INSERT INTO entity(uuid, name, project_id, entity_type_id, parent_id, canceled)
       VALUES(${blobOf(shotId)}, ${q(name)}, ${blobOf(ctx.projectId)}, ${blobOf(SHOT_TYPE)}, ${blobOf(
         ctx.sequenceId
       )}, 0);`
  );
  return shotId;
}

test.describe('Casting PUT（entity_link 去重）', () => {
  let ctx = null;

  test.beforeAll(async ({ request }) => {
    const probe = await fetch(`${URL}/api/doodle/debug/sql`, { method: 'POST' }).catch(() => null);
    test.skip(
      probe === null,
      '需要 doodle_kitsu_supplement_test.exe 的 local 模式（debug/sql 只在该 exe 上注册）'
    );
    const body = await readJson(
      await request.post(DEBUG_SQL, {
        headers: { 'Content-Type': 'application/json' },
        data: { sql: 'SELECT 1 AS n;' },
      })
    );
    test.skip(body.status !== 201 && body.status !== 200, `debug/sql 不可用：${body.status} ${body.text}`);

    ctx = await seedCastingScenario(request);
  });

  test.afterAll(async ({ request }) => {
    if (!ctx) return;
    await runSql(request, `DELETE FROM project WHERE uuid = ${blobOf(ctx.projectId)};`);
    await runSql(request, `DELETE FROM person WHERE uuid = ${blobOf(CASTING_PERSON_ID)};`);
    await runSql(request, `DELETE FROM asset_type WHERE uuid = ${blobOf(ctx.assetTypeId)};`);
    await runSql(request, `DELETE FROM studio WHERE uuid = ${blobOf(ctx.studioId)};`);
  });

  test('PUT — 重复提交同一批资产，镜头上的 link 不累积', async ({ request }) => {
    const shotId = await createShot(request, ctx, 'dedup_repeat');
    const payload = payloadOf(ctx.assetIds);

    for (let round = 0; round < 3; ++round) {
      const res = await putCasting(request, ctx.projectId, shotId, payload);
      expect(res.status, `第 ${round + 1} 次 PUT 失败：${res.text}`).toBe(200);
      const count = await countLinks(request, shotId);
      expect(count, `第 ${round + 1} 次 PUT 后镜头上应有 ${ctx.assetIds.length} 条 link`).toBe(
        ctx.assetIds.length
      );
    }

    const rows = await linksOf(request, shotId);
    const outs = rows.map((r) => r.out_hex);
    expect(new Set(outs).size, `镜头上出现了重复的 entity_out_id：${JSON.stringify(rows)}`).toBe(outs.length);
  });

  test('PUT — 每次提交后 GET 返回的 Casting 条数不变', async ({ request }) => {
    const shotId = await createShot(request, ctx, 'dedup_get');
    const payload = payloadOf(ctx.assetIds);

    for (let round = 0; round < 3; ++round) {
      const put = await putCasting(request, ctx.projectId, shotId, payload);
      expect(put.status).toBe(200);
      const got = await getCasting(request, ctx.projectId, shotId);
      expect(got.status, `GET Casting 失败：${got.text}`).toBe(200);
      expect(Array.isArray(got.body)).toBe(true);
      const assetIds = got.body.map((r) => r.asset_id);
      expect(new Set(assetIds).size, `第 ${round + 1} 次提交后 Casting 出现重复：${got.text}`).toBe(
        assetIds.length
      );
      expect(assetIds.sort()).toEqual([...ctx.assetIds].sort());
    }
  });

  test('PUT — 标签与出现次数在原 link 上更新，不新建行', async ({ request }) => {
    const shotId = await createShot(request, ctx, 'dedup_update');
    const [assetA, assetB] = ctx.assetIds;

    const first = await putCasting(request, ctx.projectId, shotId, payloadOf([assetA, assetB]));
    expect(first.status, first.text).toBe(200);
    const before = await countLinks(request, shotId);
    expect(before).toBe(2);

    const second = await putCasting(request, ctx.projectId, shotId, [
      { asset_id: assetA, label: 'compositing', nb_occurences: 4 },
      { asset_id: assetB, label: 'animate', nb_occurences: 2 },
    ]);
    expect(second.status, second.text).toBe(200);

    const rows = await linksOf(request, shotId);
    expect(rows, `期望仍是 2 行，实际：${JSON.stringify(rows)}`).toHaveLength(2);
    for (const row of rows) {
      if (row.out_hex === assetA.replace(/-/g, '').toUpperCase()) {
        expect(row.label).toBe('compositing');
        expect(Number(row.nb_occurences)).toBe(4);
      } else {
        expect(row.label).toBe('animate');
        expect(Number(row.nb_occurences)).toBe(2);
      }
    }
  });

  test('PUT — 请求体里同一资产写两次也只落一条 link', async ({ request }) => {
    const shotId = await createShot(request, ctx, 'dedup_dup_payload');
    const [assetA] = ctx.assetIds;

    const res = await putCasting(request, ctx.projectId, shotId, [
      { asset_id: assetA, label: 'animate', nb_occurences: 1 },
      { asset_id: assetA, label: 'animate', nb_occurences: 1 },
    ]);
    expect(res.status, res.text).toBe(200);

    const rows = await linksOf(request, shotId);
    expect(rows, `期望 1 行，实际：${JSON.stringify(rows)}`).toHaveLength(1);
    expect(rows[0].out_hex).toBe(assetA.replace(/-/g, '').toUpperCase());
  });

  test('PUT — 后一个镜头接管资产时，序列级 link 不被删掉重建', async ({ request }) => {
    const seqLinksBefore = await linksOf(request, ctx.sequenceId);
    const assetId = ctx.assetIds[0];

    const shotA = await createShot(request, ctx, 'dedup_handoff_a');
    const shotB = await createShot(request, ctx, 'dedup_handoff_b');

    const first = await putCasting(request, ctx.projectId, shotA, payloadOf([assetId]));
    expect(first.status, first.text).toBe(200);

    const second = await putCasting(request, ctx.projectId, shotB, payloadOf([assetId]));
    expect(second.status, second.text).toBe(200);

    const seqLinksAfter = await linksOf(request, ctx.sequenceId);
    expect(seqLinksAfter, `序列级 link 行数变化：${JSON.stringify({ seqLinksBefore, seqLinksAfter })}`).toHaveLength(
      seqLinksBefore.length
    );
    const assetHex = assetId.replace(/-/g, '').toUpperCase();
    expect(seqLinksAfter.filter((r) => r.out_hex === assetHex)).toHaveLength(1);

    expect(await countLinks(request, shotA)).toBe(1);
    expect(await countLinks(request, shotB)).toBe(1);
  });

  test('PUT — 空数组清空镜头的 Casting', async ({ request }) => {
    const shotId = await createShot(request, ctx, 'dedup_clear');
    const first = await putCasting(request, ctx.projectId, shotId, payloadOf(ctx.assetIds));
    expect(first.status, first.text).toBe(200);
    expect(await countLinks(request, shotId)).toBe(ctx.assetIds.length);

    const clear = await putCasting(request, ctx.projectId, shotId, []);
    expect(clear.status, clear.text).toBe(200);
    expect(await countLinks(request, shotId)).toBe(0);

    const got = await getCasting(request, ctx.projectId, shotId);
    expect(got.status).toBe(200);
    expect(got.body).toEqual([]);
  });

  test('PUT — 不存在的实体返回 404', async ({ request }) => {
    const res = await putCasting(request, ctx.projectId, crypto.randomUUID(), payloadOf(ctx.assetIds));
    expect(res.status, res.text).toBe(404);
  });

  test('PUT — Episode 实体类型不允许操作（500 + 提示）', async ({ request }) => {
    const episodeId = crypto.randomUUID();
    await runSql(
      request,
      `INSERT INTO entity(uuid, name, project_id, entity_type_id, parent_id, canceled)
         VALUES(${blobOf(episodeId)}, 'dedup_ep', ${blobOf(ctx.projectId)}, ${blobOf(
           EPISODE_TYPE
         )}, NULL, 0);`
    );
    const res = await putCasting(request, ctx.projectId, episodeId, payloadOf(ctx.assetIds));
    expect(res.status, res.text).toBe(500);
    expect(JSON.stringify(res.body)).toContain('Episode');
  });

  test('PUT / GET — 未带 JWT 返回 401', async ({ request }) => {
    const shotId = ctx.shotAId;
    const put = await putCasting(request, ctx.projectId, shotId, payloadOf(ctx.assetIds), {});
    expect(put.status, put.text).toBe(401);
    const get = await getCasting(request, ctx.projectId, shotId, {});
    expect(get.status, get.text).toBe(401);
  });

  test('PUT / GET — 人员不在项目里返回 401', async ({ request }) => {
    const otherProject = crypto.randomUUID();
    await runSql(
      request,
      `INSERT INTO project(uuid, name) VALUES(${blobOf(otherProject)}, ${q(
        `casting_project_${otherProject.slice(0, 8)}`
      )});`
    );
    const shotId = await createShot(request, ctx, 'dedup_other_project');
    // 用一个人造的非 admin 人员，否则登录人的 admin 角色会直接通过 check_in_project
    const outsiderId = crypto.randomUUID();
    await runSql(
      request,
      `INSERT INTO person(uuid, first_name, last_name, email, role, studio_id)
         VALUES(${blobOf(outsiderId)}, 'casting', 'outsider', ${q(
           `${outsiderId.slice(0, 8)}@casting.test`
         )}, 'user', ${blobOf(ctx.studioId)});`
    );
    const outsiderHeader = {
      Cookie: `access_token_cookie=${jwt_encode({ sub: outsiderId }, '22T0iwSHK7qkhdI6')}`,
    };

    // 断言 401 而不是 404：handler 先 check_in_project，再查实体
    const put = await putCasting(request, otherProject, shotId, payloadOf(ctx.assetIds), outsiderHeader);
    expect(put.status, put.text).toBe(401);
    const get = await getCasting(request, otherProject, shotId, outsiderHeader);
    expect(get.status, get.text).toBe(401);

    expect(await countLinks(request, shotId), '401 的请求不应写入 link').toBe(0);

    await runSql(request, `DELETE FROM project WHERE uuid = ${blobOf(otherProject)};`);
  });

  test('PUT — GET 返回的 label / nb_occurences 与最后一次提交一致', async ({ request }) => {
    const shotId = await createShot(request, ctx, 'dedup_asset_label');
    const [assetA] = ctx.assetIds;
    const res = await putCasting(request, ctx.projectId, shotId, [
      { asset_id: assetA, label: 'animate', nb_occurences: 1 },
    ]);
    expect(res.status, res.text).toBe(200);

    const got = await getCasting(request, ctx.projectId, shotId);
    expect(got.status).toBe(200);
    expect(got.body).toHaveLength(1);
    expect(got.body[0].asset_id).toBe(assetA);
    expect(got.body[0].label).toBe('animate');
    expect(got.body[0].nb_occurences).toBe(1);
  });
});

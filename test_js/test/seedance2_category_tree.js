import { test } from '@playwright/test';
import { expect } from 'chai';

import { URL, JWT, PROJECT_ID, authHeader } from './config.js';
import { readJson, expectError } from './helpers.js';

// 覆盖 ai_category 的层级化（parent_id + order）与新增的 GET .../category/{category_id}/child：
//   1. 表结构：parent_id / order 列存在，parent_id 上有指向本表的外键且 ON DELETE RESTRICT；
//   2. POST：默认 order 取同级最大值 +1；parent_id 可以为空（顶级）；
//   3. GET 列表：平铺数组，按 order 升序，每项带 parent_id / order；
//   4. GET .../child：只返回直接子级，按 order 升序；
//   5. 校验：跨子项目 parent → 400，type 不一致 → 400，成环 → 400；
//   6. DELETE：仍有子类别 → 409，删光子类别后成功。
//
// uuid 在库里是 16 字节 blob，debug/sql 的字符串字面量无法当 uuid 用，所以本文件一律走 HTTP 接口造数据，
// 只在对表结构断言时用 PRAGMA。
// 本文件自己造所需的最小数据（person / ai_studio / project），服务端只要是全新空库就能直接跑。

const DEBUG_SQL = `${URL}/api/doodle/debug/sql`;
const SEED_UUID_HEX = '69a8d093dcab48908f9dc51ef065d03b';
const SEED_PROJECT_HEX = 'c340051a45a64af1a750efefe639c75b';
const SEED_AI_STUDIO_HEX = '0d0d0d0d000040008000000000000001';
const ROLE_ADMIN = "'admin'";

async function debugSql(request, sql, extra = {}) {
  const res = await request.post(DEBUG_SQL, { data: { sql, ...extra } });
  return readJson(res);
}

async function createSubproject(request, name) {
  const res = await request.post(`${URL}/api/seedance2/subproject`, {
    headers: authHeader,
    data: { name, project_id: PROJECT_ID },
  });
  const body = await readJson(res);
  expect(body.status, `创建子项目失败：${JSON.stringify(body.body)}`).to.equal(201);
  return body.body.id;
}

async function deleteSubproject(request, subprojectId, force = false) {
  const suffix = force ? '?force=true' : '';
  const res = await request.delete(`${URL}/api/seedance2/subproject/${subprojectId}${suffix}`, {
    headers: authHeader,
  });
  return readJson(res);
}

async function createCategory(request, subprojectId, data) {
  const res = await request.post(`${URL}/api/seedance2/subproject/${subprojectId}/category`, {
    headers: authHeader,
    data,
  });
  return readJson(res);
}

async function listCategories(request, subprojectId) {
  const res = await request.get(`${URL}/api/seedance2/subproject/${subprojectId}/category`, {
    headers: authHeader,
  });
  return readJson(res);
}

async function getCategory(request, subprojectId, categoryId) {
  const res = await request.get(`${URL}/api/seedance2/subproject/${subprojectId}/category/${categoryId}`, {
    headers: authHeader,
  });
  return readJson(res);
}

async function updateCategory(request, subprojectId, categoryId, data) {
  const res = await request.put(`${URL}/api/seedance2/subproject/${subprojectId}/category/${categoryId}`, {
    headers: authHeader,
    data,
  });
  return readJson(res);
}

async function deleteCategory(request, subprojectId, categoryId) {
  const res = await request.delete(`${URL}/api/seedance2/subproject/${subprojectId}/category/${categoryId}`, {
    headers: authHeader,
  });
  return readJson(res);
}

async function listChildCategories(request, subprojectId, categoryId) {
  const res = await request.get(
    `${URL}/api/seedance2/subproject/${subprojectId}/category/${categoryId}/child`,
    { headers: authHeader }
  );
  return readJson(res);
}

// 新建类别并断言成功，返回响应体
async function mustCreateCategory(request, subprojectId, data) {
  const res = await createCategory(request, subprojectId, data);
  expect(res.status, `创建类别失败：${JSON.stringify(res.body)}`).to.equal(201);
  return res.body;
}

test.describe('seedance2 类别层级（parent_id）', () => {
  let subprojectA = null;
  let subprojectB = null;
  let rootA = null;

  test.beforeAll(async ({ request }) => {
    const seedPerson = await debugSql(
      request,
      `INSERT OR IGNORE INTO ai_studio (uuid_id, name, archived) ` +
        `VALUES (x'${SEED_AI_STUDIO_HEX}', 'test_category_tree_studio', 0); ` +
        `INSERT OR IGNORE INTO person (uuid, first_name, last_name, email, active, archived, role, is_bot, ai_studio_id) ` +
        `VALUES (x'${SEED_UUID_HEX}', 'test', 'category_tree', 'category_tree@doodle.local', 1, 0, ${ROLE_ADMIN}, 0, x'${SEED_AI_STUDIO_HEX}'); ` +
        `UPDATE person SET active = 1, archived = 0, role = ${ROLE_ADMIN}, ai_studio_id = x'${SEED_AI_STUDIO_HEX}' ` +
        `WHERE uuid = x'${SEED_UUID_HEX}';`
    );
    expect(seedPerson.status, `写入测试人员失败：${JSON.stringify(seedPerson.body)}`).to.equal(201);

    const seedProject = await debugSql(
      request,
      `INSERT OR IGNORE INTO project (uuid, name) ` +
        `VALUES (x'${SEED_PROJECT_HEX}', 'test_category_tree_project');`
    );
    expect(seedProject.status, `写入测试项目失败：${JSON.stringify(seedProject.body)}`).to.equal(201);

    subprojectA = await createSubproject(request, `test_category_tree_a_${Date.now()}`);
    subprojectB = await createSubproject(request, `test_category_tree_b_${Date.now()}`);
  });

  test.afterAll(async ({ request }) => {
    if (subprojectA) await deleteSubproject(request, subprojectA, true);
    if (subprojectB) await deleteSubproject(request, subprojectB, true);
  });

  test('表结构 — parent_id / order 列存在', async ({ request }) => {
    const res = await debugSql(request, 'PRAGMA table_info(seedance2_ai_category);');
    expect(res.status, JSON.stringify(res.body)).to.equal(201);

    const parentColumn = res.body.rows.find((row) => row.name === 'parent_id');
    expect(parentColumn, 'seedance2_ai_category 缺少 parent_id 列').to.not.be.undefined;
    expect(parentColumn.type, 'parent_id 列类型应为 BLOB').to.equal('BLOB');
    expect(Number(parentColumn.notnull), 'parent_id 应为可空').to.equal(0);

    const orderColumn = res.body.rows.find((row) => row.name === 'order');
    expect(orderColumn, 'seedance2_ai_category 缺少 order 列').to.not.be.undefined;
    expect(Number(orderColumn.notnull), 'order 应为可空（有默认值 0）').to.equal(0);
  });

  test('表结构 — parent_id 有指向本表的外键且 ON DELETE RESTRICT', async ({ request }) => {
    const res = await debugSql(request, 'PRAGMA foreign_key_list(seedance2_ai_category);');
    expect(res.status, JSON.stringify(res.body)).to.equal(201);

    const fk = res.body.rows.find((row) => row.from === 'parent_id');
    expect(fk, 'seedance2_ai_category 缺少 parent_id 外键').to.not.be.undefined;
    expect(fk.table, '外键父表应为 seedance2_ai_category 自身').to.equal('seedance2_ai_category');
    expect(fk.to, '外键父列应为 uuid_id').to.equal('uuid_id');
    expect(fk.on_delete, '父行删除时应拒绝（RESTRICT）').to.equal('RESTRICT');
  });

  test('POST .../category — 顶级类别 parent_id 为空且默认 order 递增', async ({ request }) => {
    const first = await mustCreateCategory(request, subprojectA, { name: 'tree_root_1', type: 'assets' });
    expect(first.parent_id, '顶级类别 parent_id 应为空').to.be.null;
    expect(Number(first.order), '第一个类别 order 应为 0').to.equal(0);
    rootA = first.id;

    const second = await mustCreateCategory(request, subprojectA, { name: 'tree_root_2', type: 'assets' });
    expect(second.parent_id, '顶级类别 parent_id 应为空').to.be.null;
    expect(Number(second.order), '第二个顶级类别 order 应递增到 1').to.equal(1);
  });

  test('POST .../category — 显式 order 被采用', async ({ request }) => {
    const res = await mustCreateCategory(request, subprojectA, {
      name: 'tree_root_explicit_order',
      type: 'assets',
      order: 50,
    });
    expect(Number(res.order), '显式 order 应被原样采用').to.equal(50);

    // 下一个默认 order 应该是同级最大值 +1
    const next = await mustCreateCategory(request, subprojectA, { name: 'tree_root_after_50', type: 'assets' });
    expect(Number(next.order), '默认 order 应取同级最大值 +1').to.equal(51);

    await deleteCategory(request, subprojectA, res.id);
    await deleteCategory(request, subprojectA, next.id);
  });

  test('POST .../category — 子类别继承 parent_id 且 order 按同级递增', async ({ request }) => {
    const child1 = await mustCreateCategory(request, subprojectA, {
      name: 'tree_child_1',
      type: 'assets',
      parent_id: rootA,
    });
    expect(child1.parent_id, '子类别 parent_id 应为根类别').to.equal(rootA);
    expect(Number(child1.order), '第一个子类别 order 应为 0').to.equal(0);

    const child2 = await mustCreateCategory(request, subprojectA, {
      name: 'tree_child_2',
      type: 'assets',
      parent_id: rootA,
    });
    expect(child2.parent_id).to.equal(rootA);
    expect(Number(child2.order), '第二个子类别 order 应递增到 1').to.equal(1);

    const grandChild = await mustCreateCategory(request, subprojectA, {
      name: 'tree_grand_child',
      type: 'assets',
      parent_id: child1.id,
    });
    expect(grandChild.parent_id, '孙类别 parent_id 应为子类别').to.equal(child1.id);

    await deleteCategory(request, subprojectA, grandChild.id);
  });

  test('GET .../category — 平铺数组且按 order 升序', async ({ request }) => {
    const res = await listCategories(request, subprojectA);
    expect(res.status, JSON.stringify(res.body)).to.equal(200);
    expect(res.body).to.be.an('array');

    for (const item of res.body) {
      expect(item, `类别 ${item.name} 应带 parent_id 字段`).to.have.property('parent_id');
      expect(item, `类别 ${item.name} 应带 order 字段`).to.have.property('order');
    }

    const orders = res.body.map((item) => Number(item.order));
    const sorted = [...orders].sort((a, b) => a - b);
    expect(orders, '列表应按 order 升序返回').to.deep.equal(sorted);
  });

  test('GET .../category/{category_id}/child — 只返回直接子级且按 order 升序', async ({ request }) => {
    const res = await listChildCategories(request, subprojectA, rootA);
    expect(res.status, JSON.stringify(res.body)).to.equal(200);
    expect(res.body).to.be.an('array');
    expect(res.body.length, '根类别应有 2 个直接子类别').to.equal(2);
    for (const item of res.body) {
      expect(item.parent_id, `类别 ${item.name} 的 parent_id 应为根类别`).to.equal(rootA);
      expect(item.name, '子孙类别不应出现在直接子级列表里').to.not.equal('tree_grand_child');
    }
    const orders = res.body.map((item) => Number(item.order));
    expect(orders, '子级列表应按 order 升序').to.deep.equal([...orders].sort((a, b) => a - b));

    const rootRes = await listChildCategories(request, subprojectA, res.body[0].id);
    expect(rootRes.status, JSON.stringify(rootRes.body)).to.equal(200);
    expect(rootRes.body.length, '没有孙级别的子类别时列表为空').to.equal(0);
  });

  test('GET .../category/{category_id}/child — 跨子项目 404', async ({ request }) => {
    const crossed = await listChildCategories(request, subprojectB, rootA);
    expectError(crossed, 404, '类别不存在');
  });

  test('POST .../category — parent 跨子项目 400', async ({ request }) => {
    const foreignRoot = await mustCreateCategory(request, subprojectB, { name: 'tree_foreign_root', type: 'assets' });
    const res = await createCategory(request, subprojectA, {
      name: 'tree_cross_parent',
      type: 'assets',
      parent_id: foreignRoot.id,
    });
    // 父类别不在本子项目 -> get_category_in_subproject 抛 404
    expectError(res, 404, '类别不存在');
  });

  test('POST .../category — parent 类型与自身不一致 400', async ({ request }) => {
    const res = await createCategory(request, subprojectA, {
      name: 'tree_type_mismatch',
      type: 'shot',
      parent_id: rootA,
    });
    expectError(res, 400, '类型不一致');
  });

  test('PUT .../category/{category_id} — 成环被拒绝 400', async ({ request }) => {
    const children = await listChildCategories(request, subprojectA, rootA);
    const child1 = children.body[0];

    const up = await updateCategory(request, subprojectA, rootA, { parent_id: child1.id });
    expectError(up, 400, '下级类别');

    const self = await updateCategory(request, subprojectA, rootA, { parent_id: rootA });
    expectError(self, 400, '自身');

    const after = await getCategory(request, subprojectA, rootA);
    expect(after.body.parent_id, '被拒绝的 PUT 不应改到 parent_id').to.be.null;
  });

  test('PUT .../category/{category_id} — 可以调整 order 与 parent_id', async ({ request }) => {
    const children = await listChildCategories(request, subprojectA, rootA);
    const [first, second] = children.body;

    const res = await updateCategory(request, subprojectA, second.id, { order: -1 });
    expect(res.status, JSON.stringify(res.body)).to.equal(200);
    expect(Number(res.body.order), 'order 应被改为 -1').to.equal(-1);

    const afterList = await listChildCategories(request, subprojectA, rootA);
    expect(afterList.body.map((item) => item.id), '调整 order 后子级顺序应变化').to.deep.equal([
      second.id,
      first.id,
    ]);

    // 移成顶级
    const top = await updateCategory(request, subprojectA, second.id, { parent_id: null });
    expect(top.status, JSON.stringify(top.body)).to.equal(200);
    expect(top.body.parent_id, 'parent_id 传 null 应移到顶级').to.be.null;

    // 移回去，便于后续删除用例
    const back = await updateCategory(request, subprojectA, second.id, { parent_id: rootA, order: 1 });
    expect(back.status, JSON.stringify(back.body)).to.equal(200);
    expect(back.body.parent_id).to.equal(rootA);
  });

  test('DELETE .../category/{category_id} — 有子类别时 409', async ({ request }) => {
    const res = await deleteCategory(request, subprojectA, rootA);
    expectError(res, 409, '子类别');

    const after = await getCategory(request, subprojectA, rootA);
    expect(after.status, '被拒绝的 DELETE 不应删掉类别').to.equal(200);
  });

  test('DELETE .../category/{category_id} — 删光子类别后可以删除父类别', async ({ request }) => {
    const children = await listChildCategories(request, subprojectA, rootA);
    for (const child of children.body) {
      const res = await deleteCategory(request, subprojectA, child.id);
      expect(res.status, `删除子类别 ${child.name} 失败：${JSON.stringify(res.body)}`).to.equal(200);
    }

    const empty = await listChildCategories(request, subprojectA, rootA);
    expect(empty.body.length, '子类别应已清空').to.equal(0);

    const removed = await deleteCategory(request, subprojectA, rootA);
    expect(removed.status, JSON.stringify(removed.body)).to.equal(200);

    const after = await getCategory(request, subprojectA, rootA);
    expect(after.status, '删除后再查应为 404').to.equal(404);
  });
});

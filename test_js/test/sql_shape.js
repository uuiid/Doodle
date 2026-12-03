import { test, expect } from '@playwright/test';

import { URL } from './config.js';
import { readJson } from './helpers.js';

// GET /api/doodle/test/sql-shape（仅测试 exe 注册）
//
// 固定 5 类真实 SQL 语句的完整文本，作为「列名拼装」重构的行为基线：
//   SELECT / GROUP BY / ORDER BY / WHERE  → 列名必须带表前缀
//   INSERT 列名清单                        → 列名不能带表前缀
//   CREATE [UNIQUE] INDEX ... ON t(cols)   → 列名不能带表前缀

const SQL_SHAPE_URL = `${URL}/api/doodle/test/sql-shape`;
const TABLE = 'attendance_tab';

const Q = (col) => `"${col}"`;
const QUALIFY = (col) => `"${TABLE}".${Q(col)}`;

test.describe('SQL 语句列名基线', () => {
  let payload = null;

  test.beforeAll(async ({ request }) => {
    const res = await request.get(SQL_SHAPE_URL);
    const body = await readJson(res);
    test.skip(
      body.status !== 200,
      `需要 doodle_kitsu_supplement_test.exe（该路由只在测试 exe 注册）：${body.status} ${JSON.stringify(
        body.body
      )}`
    );
    payload = body.body;
  });

  test('SELECT 列表的列名带表前缀', () => {
    expect(payload.select).toContain(`SELECT ${QUALIFY('uuid_id')}, ${QUALIFY('remark')} FROM ${TABLE}`);
    expect(payload.select).not.toContain(`SELECT ${Q('uuid_id')}`);
    expect(payload.select).toContain(`LIMIT 10`);
  });

  test('ORDER BY 的列名带表前缀', () => {
    expect(payload.select).toContain(`ORDER BY ${QUALIFY('start_time')} DESC`);
  });

  test('WHERE 子句的列名带表前缀', () => {
    expect(payload.select_where).toContain(`WHERE ${QUALIFY('remark')} == ?`);
    expect(payload.select_where).not.toContain(`WHERE ${Q('remark')}`);
    expect(payload.select_where).toContain(`SELECT ${QUALIFY('uuid_id')} FROM ${TABLE}`);
  });

  test('GROUP BY 与 ORDER BY 的列名带表前缀', () => {
    expect(payload.group_by_order_by).toContain(`SELECT ${QUALIFY('person_id')} FROM ${TABLE}`);
    expect(payload.group_by_order_by).toContain(`GROUP BY ${QUALIFY('person_id')}`);
    expect(payload.group_by_order_by).toContain(`ORDER BY ${QUALIFY('person_id')}`);
  });

  test('INSERT 列名清单不带表前缀', () => {
    expect(payload.insert.startsWith(`INSERT INTO ${TABLE} (`)).toBe(true);
    expect(payload.insert, `INSERT 列名不应带表前缀: ${payload.insert}`).not.toContain(`${TABLE}".`);
    for (const col of ['uuid_id', 'start_time', 'remark', 'person_id']) {
      expect(payload.insert).toContain(Q(col));
    }
  });

  test('CREATE INDEX 的列名不带表前缀', () => {
    expect(payload.create_index).toContain(`ON ${TABLE}(${Q('person_id')}, ${Q('uuid_id')})`);
    expect(payload.create_index, `索引列不应带表前缀: ${payload.create_index}`).not.toContain(`${TABLE}".`);
  });

  test('CREATE UNIQUE INDEX 的列名不带表前缀', () => {
    expect(payload.create_unique_index).toContain(`ON ${TABLE}(${Q('uuid_id')})`);
    expect(payload.create_unique_index).not.toContain(`${TABLE}".`);
  });

  test('INDEX 名称取自裸列名（不含表内前缀）', () => {
    expect(payload.create_index).toContain('idx_attendance_tab_person_id_uuid_id_index');
    expect(payload.create_unique_index).toContain('idx_attendance_tab_uuid_id_unique');
    for (const sql of [payload.create_index, payload.create_unique_index]) {
      expect(sql).not.toContain('idx_attendance_tab_"');
    }
  });

  test('所有语句都不出现连续双引号', () => {
    for (const [key, sql] of Object.entries(payload)) {
      if (typeof sql !== 'string') continue;
      expect(sql, `${key} 出现连续双引号: ${sql}`).not.toContain('""');
    }
  });

  test('所有语句都不出现未加引号的裸列名', () => {
    const statements = {
      select: payload.select,
      select_where: payload.select_where,
      group_by_order_by: payload.group_by_order_by,
      insert: payload.insert,
      create_index: payload.create_index,
      create_unique_index: payload.create_unique_index,
    };
    for (const [key, sql] of Object.entries(statements)) {
      expect(sql, `${key} 出现裸列名 uuid_id: ${sql}`).not.toMatch(/(?<!")\buuid_id\b(?!")/);
      expect(sql, `${key} 出现裸列名 person_id: ${sql}`).not.toMatch(/(?<!")\bperson_id\b(?!")/);
    }
  });

  test('带前缀与不带前缀的列名形态都在基线里出现', () => {
    const qualifiedCount = [payload.select, payload.select_where, payload.group_by_order_by].filter((sql) =>
      sql.includes(QUALIFY('uuid_id')) || sql.includes(QUALIFY('person_id')) || sql.includes(QUALIFY('remark'))
    ).length;
    const bareCount = [payload.insert, payload.create_index, payload.create_unique_index].filter((sql) =>
      sql.includes(Q('uuid_id'))
    ).length;
    expect(qualifiedCount).toBe(3);
    expect(bareCount).toBe(3);
  });
});

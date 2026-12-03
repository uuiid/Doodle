import { test, expect } from '@playwright/test';

import { URL } from './config.js';
import { readJson } from './helpers.js';

// GET /api/doodle/test/column-name（仅测试 exe 注册）
//
// 校验列名格式规则：storage 只返回裸列名（不带引号、不带表前缀），
// 由 base_column_info_t 的子类根据 to_sql_ctx 自己拼接引号与表名。

const COLUMN_NAME_URL = `${URL}/api/doodle/test/column-name`;

test.describe('列名生成规则', () => {
  let payload = null;

  test.beforeAll(async ({ request }) => {
    const res = await request.get(COLUMN_NAME_URL);
    const body = await readJson(res);
    test.skip(
      body.status !== 200,
      `需要 doodle_kitsu_supplement_test.exe（该路由只在测试 exe 注册）：${body.status} ${JSON.stringify(
        body.body
      )}`
    );
    payload = body.body;
  });

  test('storage 返回裸列名与裸表名', () => {
    expect(payload.raw_column_name).toBe('uuid_id');
    expect(payload.raw_table_name).toBe('attendance_tab');
    expect(payload.column_info).toBe('uuid_id');
    expect(payload.raw_column_name).toBe(payload.expected_column);
    expect(payload.raw_table_name).toBe(payload.expected_table);
  });

  test('裸列名不含引号与表名前缀', () => {
    expect(payload.raw_column_name).not.toContain('"');
    expect(payload.raw_column_name).not.toContain('.');
    expect(payload.raw_column_name).not.toContain(payload.expected_table);
  });

  test('column_info_t 按上下文拼接表名前缀', () => {
    const rows = payload.column_info_t;
    expect(rows.select).toBe('"attendance_tab"."uuid_id"');
    expect(rows.where).toBe('"attendance_tab"."uuid_id"');
    expect(rows.select_where).toBe('"attendance_tab"."uuid_id"');
    expect(rows.insert_where).toBe('"attendance_tab"."uuid_id"');
    expect(rows.alias).toBe('"uuid_id"');
    expect(rows.insert).toBe('"uuid_id"');
    expect(rows.update).toBe('"uuid_id"');
    expect(rows.delete).toBe('"uuid_id"');
    expect(rows.create_table).toBe('"uuid_id"');
    expect(rows.create_index).toBe('"uuid_id"');
    expect(rows.create_trigger).toBe('"uuid_id"');
  });

  test('column_info_t 的列名都带引号且无重复引号', () => {
    for (const [ctx, sql] of Object.entries(payload.column_info_t)) {
      expect(sql, `${ctx} 应包含引号`).toContain('uuid_id"');
      expect(sql, `${ctx} 不应出现连续双引号`).not.toContain('""');
      expect(sql, `${ctx} 不应出现裸列名`).not.toMatch(/(?<!")\buuid_id\b(?!")/);
    }
  });

  test('alias_column_info_t 始终使用别名前缀', () => {
    for (const [ctx, sql] of Object.entries(payload.alias_column)) {
      expect(sql, `${ctx} 应带别名前缀`).toBe('ali."uuid_id"');
    }
  });

  test('count 包裹列名且不受上下文影响', () => {
    for (const [ctx, sql] of Object.entries(payload.count_column)) {
      expect(sql, `${ctx} 应为 COUNT("uuid_id")`).toBe('COUNT("uuid_id")');
    }
  });

  test('sum 包裹列名，内层列名继承调用方上下文', () => {
    expect(payload.sum_column, 'sum_column 缺失').toBeTruthy();
    // sum_column_info_t 把 ctx 原样传给内层 column_info_t，因此内层列名随上下文变化
    expect(payload.sum_column.select).toBe('SUM("attendance_tab"."uuid_id")');
    expect(payload.sum_column.where).toBe('SUM("attendance_tab"."uuid_id")');
    expect(payload.sum_column.alias).toBe('SUM("uuid_id")');
    expect(payload.sum_column.insert).toBe('SUM("uuid_id")');
    for (const [ctx, sql] of Object.entries(payload.sum_column)) {
      expect(sql, `${ctx} 应以 SUM( 开头`).toMatch(/^SUM\(.+\)$/);
      expect(sql, `${ctx} 不应出现连续双引号`).not.toContain('""');
    }
  });

  test('count 与 sum 都不产生连续双引号', () => {
    for (const group of ['count_column', 'sum_column']) {
      for (const [ctx, sql] of Object.entries(payload[group])) {
        expect(sql, `${group}.${ctx} 应为聚合函数`).toMatch(/^(COUNT|SUM)\(.+\)$/);
        expect(sql, `${group}.${ctx} 不应出现连续双引号`).not.toContain('""');
      }
    }
  });

  test('cte 列在非别名模式使用裸列名', () => {
    for (const [ctx, sql] of Object.entries(payload.cte_column)) {
      expect(sql, `${ctx} 应为 test_cte."uuid_id"`).toBe('test_cte."uuid_id"');
    }
  });

  test('cte 列在别名模式使用 表名_列名', () => {
    for (const [ctx, sql] of Object.entries(payload.cte_column_aliased)) {
      expect(sql, `${ctx} 应为 test_cte."attendance_tab_uuid_id"`).toBe('test_cte."attendance_tab_uuid_id"');
    }
  });

  test('所有生成的列名都不含连续双引号', () => {
    const groups = ['column_info_t', 'alias_column', 'count_column', 'sum_column', 'cte_column', 'cte_column_aliased'];
    for (const group of groups) {
      for (const [ctx, sql] of Object.entries(payload[group])) {
        expect(sql, `${group}.${ctx} 出现连续双引号: ${sql}`).not.toContain('""');
      }
    }
  });
});

import { test, expect } from '@playwright/test';

import { URL } from './config.js';
import { readJson } from './helpers.js';

// GET /api/doodle/test/column-name（仅测试 exe 注册）
//
// 校验列名生成规则（方案 1 重构后）：
//   - storage 只返回裸列名，不再看上下文
//   - base_column_info_t::get_column_name(session) 不带上下文，返回"自身形态"
//   - 带表前缀由 qualified_column_of / get_qualified_column_name 显式提供

const COLUMN_NAME_URL = `${URL}/api/doodle/test/column-name`;
const TABLE = 'attendance_tab';

const Q = (col) => `"${col}"`;
const QUALIFY = (col) => `"${TABLE}".${Q(col)}`;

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
    expect(payload.raw_table_name).toBe(TABLE);
  });

  test('裸列名不含引号与表名前缀', () => {
    expect(payload.raw_column_name).not.toContain('"');
    expect(payload.raw_column_name).not.toContain('.');
    expect(payload.raw_column_name).not.toContain(TABLE);
  });

  test('qualified_column_of 生成表名限定的列名', () => {
    expect(payload.qualified_uuid_id).toBe(QUALIFY('uuid_id'));
    expect(payload.qualified_remark).toBe(QUALIFY('remark'));
  });

  test('get_qualified_column_name 生成表名限定的列名', () => {
    expect(payload.qualified_person).toBe(QUALIFY('person_id'));
  });

  test('column_info_t 返回带引号的裸列名，不再随上下文变化', () => {
    expect(payload.column_info_t).toBe(Q('uuid_id'));
    expect(payload.column_info_t).not.toContain(TABLE);
    expect(payload.column_info_t).not.toContain('""');
  });

  test('alias_column_info_t 使用别名前缀，不加表名', () => {
    expect(payload.alias_column).toBe(`ali.${Q('uuid_id')}`);
    expect(payload.alias_column).not.toContain(TABLE);
  });

  test('count 包裹裸列名', () => {
    expect(payload.count_column).toBe(`COUNT(${Q('uuid_id')})`);
    expect(payload.count_column).not.toContain(TABLE);
  });

  test('sum 包裹裸列名（不再继承调用方上下文）', () => {
    expect(payload.sum_column).toBe(`SUM(${Q('uuid_id')})`);
    expect(payload.sum_column).not.toContain(TABLE);
  });

  test('cte 列使用 CTE 名 + 裸列名', () => {
    expect(payload.cte_column).toBe(`test_cte.${Q('uuid_id')}`);
  });

  test('cte 列在别名模式使用 表名_列名', () => {
    expect(payload.cte_column_aliased).toBe(`test_cte."${TABLE}_uuid_id"`);
  });

  test('所有列名都不出现连续双引号', () => {
    const keys = [
      'column_info_t',
      'alias_column',
      'count_column',
      'sum_column',
      'cte_column',
      'cte_column_aliased',
      'qualified_uuid_id',
      'qualified_remark',
      'qualified_person',
    ];
    for (const key of keys) {
      expect(payload[key], `${key} 出现连续双引号: ${payload[key]}`).not.toContain('""');
    }
  });

  test('只有显式 qualified 的列名带表前缀', () => {
    const bareKeys = ['column_info_t', 'alias_column', 'count_column', 'sum_column', 'cte_column'];
    for (const key of bareKeys) {
      expect(payload[key], `${key} 不应带表前缀: ${payload[key]}`).not.toContain(`${TABLE}".`);
    }
    expect(payload.qualified_uuid_id).toContain(`${TABLE}".`);
  });
});

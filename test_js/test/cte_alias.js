import { test, expect } from '@playwright/test';

import { URL } from './config.js';
import { readJson } from './helpers.js';

// GET /api/doodle/test/cte 中的「同表多别名进 CTE」场景
//
// 同一张表（entity）以 sequence / episode 两个别名进入同一个 CTE 时：
//   - 投影名必须按「表别名_列名」生成（t_sequence_name / t_episode_name），互不覆盖
//   - 外层必须能按别名分别取回各自的列，不能串位

const CTE_URL = `${URL}/api/doodle/test/cte`;

test.describe('CTE 同表多别名', () => {
  let payload = null;

  test.beforeAll(async ({ request }) => {
    const res = await request.get(CTE_URL);
    const body = await readJson(res);
    test.skip(
      body.status !== 200,
      `需要 doodle_kitsu_supplement_test.exe（该路由只在测试 exe 注册）：${body.status} ${JSON.stringify(
        body.body
      )}`
    );
    payload = body.body;
  });

  test('CTE 定义按表别名生成互不相同的投影名', () => {
    const sql = payload.alias_cte_definition_sql;
    expect(sql, 'CTE 定义应包含两个别名投影').toBeTruthy();
    expect(sql).toContain('AS "t_sequence_name"');
    expect(sql).toContain('AS "t_episode_name"');
    expect(payload.assert_alias_two_names).toBe(true);
  });

  test('两个别名列都真实出现在 CTE 的 FROM/JOIN 中', () => {
    const sql = payload.alias_cte_definition_sql;
    expect(sql).toContain('JOIN entity AS t_sequence');
    expect(sql).toContain('JOIN entity AS t_episode');
  });

  test('外层可以按别名分别取值，不报列不存在', () => {
    expect(payload.alias_error, `外层取值失败: ${payload.alias_error}`).toBe('');
    expect(payload.assert_alias_rows_ok).toBe(true);
  });

  test('外层取到的是各自别名的值，不串位', () => {
    const rows = payload.alias_rows;
    expect(rows.length).toBeGreaterThan(0);

    // 至少有一行取到了 sequence 名称
    const withSequence = rows.filter((r) => r.sequence_name !== '');
    expect(withSequence.length, '应至少有一行取到场次名称').toBeGreaterThan(0);

    // episode_name 不应等于该行自己的 sequence_name（若相等说明两个别名串位）
    for (const row of rows) {
      if (row.sequence_name === '' || row.episode_name === '') continue;
      expect(row.episode_name, `行 ${row.uuid} 的两个别名取值相同，疑似串位`).not.toBe(row.sequence_name);
    }
  });

  test('每一行都带原始表的 uuid', () => {
    for (const row of payload.alias_rows) {
      expect(row.uuid).toMatch(/^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$/);
    }
  });

  test('CTE 定义不出现连续双引号', () => {
    expect(payload.alias_cte_definition_sql).not.toContain('""');
  });
});

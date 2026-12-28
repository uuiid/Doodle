import { randomUUID } from 'node:crypto';
import { Client, StreamableHTTPClientTransport } from '@modelcontextprotocol/client';
import { test } from '@playwright/test';
import { expect } from 'chai';
import { readJson } from './helpers.js';

const endpoint = '/api/ai/mcp';
const version = '2026-07-28';
const meta = {
  'io.modelcontextprotocol/protocolVersion': version,
  'io.modelcontextprotocol/clientCapabilities': {},
};

test.describe('MCP HTTP', () => {
  for (const method of ['GET', 'DELETE']) {
    test(`${method} 不提供会话或 SSE`, async ({ request }) => {
      const res = await readJson(await request.fetch(endpoint, { method }));
      expect(res.status).to.equal(405);
      expect(res.headers.allow).to.equal('POST, OPTIONS');
      expect(res.body.error.code).to.equal(-32600);
    });
  }

  test('预检允许 MCP 请求头，普通响应不携带这些头', async ({ request, baseURL }) => {
    const origin = new URL(baseURL).origin;
    const res = await request.fetch(endpoint, { method: 'OPTIONS', headers: { Origin: origin } });
    expect(res.status()).to.equal(204);
    expect(await res.text()).to.equal('');
    expect(res.headers()['access-control-allow-origin']).to.equal(origin);
    expect(res.headers()['access-control-allow-methods']).to.equal('POST, OPTIONS');
    expect(res.headers()['access-control-allow-headers'].split(/,\s*/)).to.include.members([
      'Authorization', 'MCP-Protocol-Version', 'Mcp-Method', 'Mcp-Name',
    ]);
    const plain = await request.get('/api/config');
    expect(plain.status()).to.equal(200);
    expect(plain.headers()['access-control-allow-headers']).not.to.match(/mcp-/i);
  });

  for (const method of ['POST', 'OPTIONS']) {
    test(`${method} 拒绝非白名单 Origin`, async ({ request }) => {
      const res = await request.fetch(endpoint, { method, headers: { Origin: 'https://untrusted.invalid' } });
      expect(res.status()).to.equal(403);
      expect(res.headers()).not.to.have.property('access-control-allow-origin');
    });
  }

  for (const [name, headers] of [
    ['缺少凭据', {}],
    ['无效 Cookie', { Cookie: 'access_token_cookie=invalid' }],
    ['无效 Bearer', { Authorization: 'Bearer invalid' }],
  ]) {
    test(`${name} 返回 Bearer 认证提示`, async ({ request }) => {
      const res = await readJson(await request.post(endpoint, { headers, data: {} }));
      expect(res.status).to.equal(401);
      expect(res.headers['www-authenticate']).to.equal('Bearer');
      expect(res.body.error.code).to.equal(-32001);
    });
  }
});

async function sql(request, statement) {
  const res = await readJson(await request.post('/api/doodle/debug/sql', { data: { sql: statement } }));
  expect(res.status, res.text).to.equal(201);
  expect(res.body.ok, res.text).to.equal(true);
  return res.body.rows;
}

const blob = id => `X'${id.replaceAll('-', '')}'`;
const user = randomUUID();
const peer = randomUUID();
const vendor = randomUUID();
const studio = randomUUID();
const project = randomUUID();
const hidden = randomUUID();
const department = randomUUID();
const type = randomUUID();
const asset = randomUUID();
const open = randomUUID();
const done = randomUUID();
const shot = randomUUID();
const other = randomUUID();
const late = randomUUID();
const today = randomUUID();
const finished = randomUUID();
const unassigned = randomUUID();
const hiddenEntity = randomUUID();
const invisible = randomUUID();
const review = randomUUID();
const preview = randomUUID();
const projectArgs = { project_id: project };
const tools = [
  'create_project', 'list_projects', 'get_project_options', 'get_current_user', 'search_person', 'search_project',
  'list_tasks', 'list_my_tasks', 'list_overdue_tasks', 'get_project_task_summary', 'get_task_detail',
  'list_task_comments', 'list_recent_comments', 'list_entities', 'get_entity_detail',
];
const email = id => `mcp-${id}@example.invalid`;
const passwordHash = '$2b$10$92IXUNpkjO0rOQ5byMi.Ye4oKoEa3Ro9llC/.og/at2.uheWG/igi';
let token;

async function seed(request) {
  await sql(request, `
    INSERT INTO studio(uuid,name,color) VALUES(${blob(studio)},'MCP-${studio}','#234567');
    INSERT INTO person(uuid,first_name,email,active,role,password,studio_id)
      VALUES(${blob(vendor)},'External','${email(vendor)}',1,'outsource','${passwordHash}',${blob(studio)});
    INSERT INTO person(uuid,first_name,last_name,email,active,role,password) VALUES
      (${blob(user)},'MCP','Reader','${email(user)}',1,'user','${passwordHash}'),
      (${blob(peer)},'MCP','Artist','${peer}@example.invalid',1,'user',NULL);
    INSERT INTO department(uuid,name,color) VALUES(${blob(department)},'Animation','#123456');
    INSERT INTO department_link(person_id,department_id) VALUES(${blob(user)},${blob(department)});
    INSERT INTO project(uuid,name,code,project_status_id) VALUES
      (${blob(project)},'MCP Project','${project}',(SELECT uuid FROM project_status WHERE name='Open')),
      (${blob(hidden)},'MCP Hidden','${hidden}',(SELECT uuid FROM project_status WHERE name='Open'));
    INSERT INTO project_person_link(project_id,person_id) VALUES
      (${blob(project)},${blob(user)}),(${blob(project)},${blob(peer)}),(${blob(project)},${blob(vendor)});
    INSERT INTO task_status(uuid,name,short_name,color,is_done) VALUES
      (${blob(open)},'Working','W','#000000',0),(${blob(done)},'Done','D','#ffffff',1);
    INSERT INTO task_type(uuid,name,for_entity,department_id) VALUES(${blob(type)},'Animate','Shot',${blob(department)});
    INSERT INTO asset_type(uuid,name) VALUES(${blob(asset)},'MCP-${asset}');
    INSERT INTO project_task_status_link(uuid,project_id,task_status_id) VALUES
      (randomblob(16),${blob(project)},${blob(open)}),(randomblob(16),${blob(project)},${blob(done)});
    INSERT INTO project_task_type_link(uuid,project_id,task_type_id) VALUES(randomblob(16),${blob(project)},${blob(type)});
    INSERT INTO project_asset_type_link(project_id,asset_type_id) VALUES(${blob(project)},${blob(asset)});
    INSERT INTO entity(uuid,name,project_id,entity_type_id) VALUES
      (${blob(shot)},'机器人',${blob(project)},${blob(asset)}),
      (${blob(other)},'道具',${blob(project)},${blob(asset)}),
      (${blob(hiddenEntity)},'机器人',${blob(hidden)},${blob(asset)});
    INSERT INTO outsource_studio_authorization(uuid_id,studio_id,entity_id)
      VALUES(randomblob(16),${blob(studio)},${blob(other)});
    INSERT INTO task(uuid,name,entity_id,project_id,task_type_id,task_status_id,sort_order,due_date) VALUES
      (${blob(late)},'A',${blob(shot)},${blob(project)},${blob(type)},${blob(open)},1,'2001-01-01 00:00:00'),
      (${blob(today)},'A',${blob(other)},${blob(project)},${blob(type)},${blob(open)},1,datetime('now')),
      (${blob(finished)},'B',${blob(shot)},${blob(project)},${blob(type)},${blob(done)},2,'2001-01-01 00:00:00'),
      (${blob(unassigned)},'C',${blob(shot)},${blob(project)},${blob(type)},${blob(open)},3,NULL),
      (${blob(invisible)},'Hidden',${blob(hiddenEntity)},${blob(hidden)},${blob(type)},${blob(open)},1,NULL);
    INSERT INTO assignations(task_id,person_id) VALUES
      (${blob(late)},${blob(user)}),(${blob(late)},${blob(peer)}),(${blob(late)},${blob(peer)}),
      (${blob(today)},${blob(user)}),(${blob(finished)},${blob(user)}),(${blob(invisible)},${blob(user)});
    INSERT INTO comment(uuid,task_id,text,created_at,person_id) VALUES
      (${blob(review)},${blob(late)},'修改动作','2025-01-02 10:00:00',${blob(peer)}),
      (randomblob(16),${blob(today)},'上一条','2025-01-01 10:00:00',${blob(user)});
    INSERT INTO preview_file(uuid,task_id,revision,extension,status) VALUES(${blob(preview)},${blob(late)},1,'png','ready');
    INSERT INTO comment_preview_link(comment_id,preview_file_id) VALUES(${blob(review)},${blob(preview)});
  `);
}

async function cleanup(request) {
  const rows = await sql(request, `
    DELETE FROM project WHERE uuid IN (${blob(project)},${blob(hidden)});
    DELETE FROM task_status WHERE uuid IN (${blob(open)},${blob(done)});
    DELETE FROM task_type WHERE uuid=${blob(type)};
    DELETE FROM asset_type WHERE uuid=${blob(asset)};
    DELETE FROM department WHERE uuid=${blob(department)};
    DELETE FROM person WHERE uuid IN (${blob(user)},${blob(peer)},${blob(vendor)});
    DELETE FROM studio WHERE uuid=${blob(studio)};
    SELECT (SELECT count(*) FROM task WHERE project_id IN (${blob(project)},${blob(hidden)})) +
           (SELECT count(*) FROM person WHERE uuid IN (${blob(user)},${blob(peer)},${blob(vendor)})) AS remaining;
  `);
  expect(Number(rows[0].remaining)).to.equal(0);
}

function message(method, params = {}) {
  return { jsonrpc: '2.0', id: 'mcp-test', method, params: { _meta: meta, ...params } };
}

async function post(request, data, overrides = {}) {
  const headers = {
    Authorization: `Bearer ${token}`,
    'Content-Type': 'application/json',
    Accept: 'application/json, text/event-stream',
    'MCP-Protocol-Version': version,
    'Mcp-Method': data.method ?? 'tools/list',
    ...overrides,
  };
  for (const key of Object.keys(headers)) if (headers[key] === null) delete headers[key];
  return readJson(await request.post(endpoint, { headers, data }));
}

async function call(client, name, args = {}) {
  const result = await client.callTool({ name, arguments: args });
  expect(result.isError, `${name}: ${JSON.stringify(result.content)}`).not.to.equal(true);
  expect(result.structuredContent, name).to.be.an('object');
  expect(JSON.parse(result.content[0].text), name).to.deep.equal(result.structuredContent);
  return result.structuredContent;
}

async function login(request, id) {
  const res = await request.post('/api/auth/login', { data: { email: email(id), password: 'password' } });
  expect(res.status(), '测试账号登录').to.equal(201);
  const accessToken = (await res.json()).access_token;
  expect(accessToken).to.be.a('string').and.not.empty;
  return accessToken;
}

async function withClient(baseURL, accessToken, use) {
  const client = new Client({ name: 'doodle-contract-test', version: '1.0.0' }, {
    versionNegotiation: { mode: { pin: version } },
  });
  const transport = new StreamableHTTPClientTransport(new URL(endpoint, baseURL), {
    requestInit: { headers: { Authorization: `Bearer ${accessToken}` } },
  });
  try {
    await client.connect(transport);
    await use(client);
  } finally {
    await client.close();
  }
}

const sdk = test.extend({
  client: async ({ baseURL }, use) => withClient(baseURL, token, use),
});

const creation = test.extend({
  projectData: async ({ request }, use) => {
    const code = randomUUID();
    const name = `MCP 星河 ${code}`;
    const filter = `name='${name}' OR code='${code}'`;
    try {
      await use({ name, code, filter });
    } finally {
      await sql(request, `DELETE FROM project WHERE ${filter}`);
    }
  },
  asRole: async ({ request, baseURL }, use) => {
    const id = randomUUID();
    try {
      await use(async (role, run) => {
        await sql(request, `INSERT INTO person(uuid,first_name,email,active,role,password)
          VALUES(${blob(id)},'MCP','${email(id)}',1,'${role}','${passwordHash}')`);
        await withClient(baseURL, await login(request, id), run);
      });
    } finally {
      await sql(request, `DELETE FROM person WHERE uuid=${blob(id)}`);
    }
  },
});

test.describe('MCP create_project', () => {
  creation('管理员只传名称即可创建，返回默认值并能从列表读回', async ({ asRole, projectData }) => {
    await asRole('admin', async client => {
      const { name } = projectData;
      const created = await call(client, 'create_project', { name });
      const defaults = { name, code: '', description: '', fps: 24, resolution: '1920x1080', production_type: '', status: 'Open' };
      expect(created).to.include(defaults);
      expect(created.id).to.match(/^[0-9a-f]{8}-(?:[0-9a-f]{4}-){3}[0-9a-f]{12}$/i);
      const page = await call(client, 'list_projects', { query: name });
      expect(page.items).to.have.length(1);
      expect(page.items[0]).to.include({ ...defaults, id: created.id });
    });
  });

  for (const role of ['manager', 'producer']) {
    creation(`${role} 可创建项目，保存指定字段和 Open 状态，不自动加入团队`, async ({ request, asRole, projectData }) => {
      const { name, code } = projectData;
      await asRole(role, async client => {
        const args = { name, code, description: '创建测试', fps: 25, resolution: '3840x2160', production_type: 'short' };
        const created = await call(client, 'create_project', args);
        expect(created).to.include({ ...args, status: 'Open' });
        const rows = await sql(request, `
          SELECT lower(hex(p.uuid)) AS project_uuid, p.name, p.code, p.description, p.fps, p.resolution, p.production_type,
                 lower(hex(s.uuid)) AS status_uuid, s.name AS status
          FROM project p JOIN project_status s ON p.project_status_id=s.uuid WHERE p.code='${code}'`);
        expect(rows).to.have.length(1);
        expect({ ...rows[0], fps: Number(rows[0].fps) }).to.deep.equal({
          ...args, project_uuid: created.id.replaceAll('-', ''), status_uuid: created.project_status_id.replaceAll('-', ''), status: 'Open',
        });
        expect((await call(client, 'list_projects', { query: code })).items).to.deep.equal([]);
      });
    });
  }

  for (const role of ['user', 'outsource', 'supervisor']) {
    creation(`${role} 无权创建且不写入项目`, async ({ request, asRole, projectData }) => {
      const { name, code, filter } = projectData;
      await asRole(role, async client => {
        const result = await client.callTool({ name: 'create_project', arguments: { name, code } });
        expect(result.isError).to.equal(true);
        expect(result.content[0].text).to.include('权限不足');
        expect(result).not.to.have.property('structuredContent');
        expect(await sql(request, `SELECT 1 FROM project WHERE ${filter}`)).to.deep.equal([]);
      });
    });
  }

  creation('拒绝缺失或非法参数、覆盖项目状态和未知字段，不产生写入', async ({ request, asRole, projectData }) => {
    const { name, code, filter } = projectData;
    await asRole('manager', async client => {
      for (const args of [
        {}, { name: '' }, { name: ' \t' }, { name: 123 }, { name, description: null }, { name, production_type: 1 },
        { name, fps: 0 }, { name, fps: 23.5 }, { name, fps: 2147483648 }, { name, fps: '24' },
        { name, resolution: '0x720' }, { name, resolution: '1280x' }, { name, resolution: '1280x720px' },
        { name, resolution: '1280x2147483648' }, { name, project_status_id: randomUUID() }, { name, id: randomUUID() },
      ]) {
        const result = await client.callTool({ name: 'create_project', arguments: { code, ...args } });
        expect(result.isError, JSON.stringify(args)).to.equal(true);
        expect(result.content[0].text).not.to.be.empty;
        expect(result).not.to.have.property('structuredContent');
      }
      expect(await sql(request, `SELECT 1 FROM project WHERE ${filter}`)).to.deep.equal([]);
    });
  });
});

test.describe('Doodle MCP', () => {
  test.beforeAll(async ({ request }) => {
    await seed(request);
    token = await login(request, user);
  });

  test.afterAll(async ({ request }) => cleanup(request));

  test('只接受 Bearer，不接受登录 Cookie', async ({ request }) => {
    const res = await post(request, message('tools/list'), { Authorization: null, Cookie: `access_token_cookie=${token}` });
    expect(res.status).to.equal(401);
    expect(res.body).not.to.have.property('id');
  });

  test('非法 JSON、非法 ID 和非 JSON 媒体类型', async ({ request }) => {
    for (const [data, code] of [[Buffer.from('{'), -32700], [{ ...message('tools/list'), id: null }, -32600],
      [{ ...message('tools/list'), id: 1.5 }, -32600]]) {
      const res = await post(request, data);
      expect(res.status).to.equal(400);
      expect(res.body.error.code).to.equal(code);
      expect(res.body).not.to.have.property('id');
    }
    expect((await post(request, '{}', { 'Content-Type': 'text/plain' })).status).to.equal(415);
  });

  test('参数、请求头、版本和未知方法按顺序返回协议错误', async ({ request }) => {
    const old = '2025-11-25';
    const list = message('tools/list');
    const tool = message('tools/call', { name: 'list_tasks' });
    for (const [data, headers, code] of [
      [message('tools/list', { _meta: {} }), { 'Mcp-Method': null }, -32602],
      [list, { 'MCP-Protocol-Version': null }, -32020],
      [list, { 'Mcp-Method': 'tools/call' }, -32020],
      [tool, {}, -32020],
      [tool, { 'Mcp-Name': 'list_projects' }, -32020],
      [list, { 'MCP-Protocol-Version': old }, -32020],
      [message('tools/list', { _meta: { ...meta, 'io.modelcontextprotocol/protocolVersion': old } }),
        { 'MCP-Protocol-Version': old }, -32022],
      [message('initialize'), {}, -32601],
      [message('tools/call', { name: 'missing' }), { 'Mcp-Name': 'missing' }, -32602],
    ]) {
      const res = await post(request, data, headers);
      expect(res.status, res.text).to.equal(code === -32601 ? 404 : 400);
      expect(res.body).to.include({ jsonrpc: '2.0', id: data.id });
      expect(res.body.error.code, res.text).to.equal(code);
      if (code === -32022) expect(res.body.error.data).to.deep.equal({ requested: old, supported: [version] });
    }
  });

  test('通知为空 202；大于 1 MiB 的合法请求保留 200 和整数 ID', async ({ request }) => {
    const notice = message('notifications/example');
    delete notice.id;
    const res = await post(request, notice);
    expect(res.status).to.equal(202);
    expect(res.text).to.equal('');
    const large = await post(request, { ...message('server/discover', {
      _meta: { ...meta, 'example.org/padding': 'x'.repeat(1024 * 1024) },
    }), id: 0 });
    expect(large.status).to.equal(200);
    expect(large.body.id).to.equal(0);
    expect(large.body.result.resultType).to.equal('complete');
  });

  test('原始工具清单：读写标记、名称有序且分页 Schema 完整', async ({ request }) => {
    const res = await post(request, message('tools/list'));
    expect(res.status, res.text).to.equal(200);
    const entries = res.body.result.tools;
    const names = entries.map(t => t.name);
    expect(names).to.include.members(tools);
    expect(names).to.deep.equal([...new Set(names)].sort());
    for (const t of entries) {
      expect(t.annotations.readOnlyHint, t.name).to.equal(t.name !== 'create_project');
      expect(t.inputSchema).to.include({ type: 'object', additionalProperties: false });
      const props = t.inputSchema.properties;
      if (props.limit) {
        expect(props.limit).to.include(t.name === 'search_project' ? { default: 10, maximum: 50 } : { default: 20, maximum: 100 });
        expect(props.offset).to.include({ default: 0, maximum: 1000000 });
      }
    }
  });

  sdk('官方 SDK 发现服务并读取当前用户', async ({ client }) => {
    expect(client.getProtocolEra()).to.equal('modern');
    expect(client.getDiscoverResult().supportedVersions).to.deep.equal([version]);
    expect(client.getServerVersion().name).to.equal('doodle-kitsu');
    expect(client.getServerCapabilities().tools.listChanged).to.equal(false);
    expect(await call(client, 'get_current_user')).to.deep.equal({
      id: user, name: 'MCP Reader', role: 'user', departments: [{ id: department, name: 'Animation' }],
    });
  });

  sdk('官方 SDK listTools 校验返回结构', async ({ client }) => {
    const list = await client.listTools();
    expect(list.tools.map(t => t.name)).to.include.members(tools);
    const create = list.tools.find(t => t.name === 'create_project');
    expect(create.annotations).to.include({
      readOnlyHint: false, destructiveHint: false, idempotentHint: false, openWorldHint: false,
    });
    expect(create.inputSchema.required).to.deep.equal(['name']);
    expect(create.inputSchema.properties).to.have.keys('name', 'code', 'description', 'fps', 'resolution', 'production_type');
    expect(create.inputSchema.properties.fps).to.include({ type: 'integer', minimum: 1, default: 24 });
    expect(create.inputSchema.properties.resolution.default).to.equal('1920x1080');
  });

  sdk('项目查询、按需选项及成员搜索', async ({ client }) => {
    const projects = await call(client, 'list_projects', { query: project, limit: 1 });
    expect(projects.items.map(item => item.id)).to.deep.equal([project]);
    expect(projects.has_more).to.equal(false);
    const defaults = await call(client, 'get_project_options', projectArgs);
    expect(defaults).to.have.keys('project_id', 'task_statuses', 'task_types', 'asset_types', 'members');
    expect(defaults.task_statuses.map(s => s.id)).to.have.members([open, done]);
    const options = await call(client, 'get_project_options', { ...projectArgs, include: ['departments'] });
    expect(options).to.deep.equal({ ...projectArgs, departments: [{ id: department, name: 'Animation' }] });
    const people = await call(client, 'search_person', { ...projectArgs, query: 'mcpartist' });
    expect(people.items).to.deep.equal([{ id: peer, name: 'MCP Artist', role: 'user', active: true }]);
  });

  sdk('实体列表和实体关联任务分页', async ({ client }) => {
    const entities = await call(client, 'list_entities', projectArgs);
    expect(entities.items.map(e => e.id)).to.have.members([shot, other]);
    const detail = await call(client, 'get_entity_detail', { entity_id: shot, limit: 1 });
    expect(detail).to.include({ id: shot, name: '机器人', project_id: project });
    expect(detail.tasks.has_more).to.equal(true);
    expect(detail.tasks.items.map(t => t.id)).to.deep.equal([late]);
  });

  sdk('全文检索命中本项目实体', async ({ client }) => {
    const found = await call(client, 'search_project', { ...projectArgs, query: '机器人' });
    expect(found.items.map(e => e.id)).to.deep.equal([shot]);
  });

  sdk('同名任务稳定分页、完整格式和摘要负责人去重', async ({ client }) => {
    const first = await call(client, 'list_tasks', { ...projectArgs, limit: 1 });
    const next = await call(client, 'list_tasks', { ...projectArgs, offset: 1, limit: 1 });
    expect([first.items[0].id, next.items[0].id]).to.deep.equal([late, today].sort());
    expect(first.items[0].assignees).to.include(user);
    expect(first.items[0]).to.have.property('description');
    const page = await call(client, 'list_tasks', {
      ...projectArgs, detail_level: 'summary', department_id: department, assignee_id: peer,
    });
    expect(page.items.map(t => t.id)).to.deep.equal([late]);
    expect(page.items[0]).not.to.have.property('description');
    expect(page.items[0].assignees).to.have.deep.members([{ id: user, name: 'MCP Reader' }, { id: peer, name: 'MCP Artist' }]);
  });

  sdk('我的任务范围、项目隔离及逾期判定', async ({ client }) => {
    for (const [scope, expected] of Object.entries({
      open: [late, today], all: [late, today, finished], done: [finished], today: [today], overdue: [late],
    })) {
      const page = await call(client, 'list_my_tasks', { scope });
      expect(page.items.map(t => t.id), scope).to.have.members(expected);
    }
    const overdue = await call(client, 'list_overdue_tasks', projectArgs);
    expect(overdue.items.map(t => t.id)).to.deep.equal([late]);
  });

  for (const group of ['status', 'department', 'assignee']) {
    sdk(`按 ${group} 统计任务，项目总数不重复`, async ({ client }) => {
      const result = await call(client, 'get_project_task_summary', { ...projectArgs, group_by: group });
      expect(result).to.include({ total: 4, done: 1, open: 3, group_by: group });
      const counts = result.groups.map(g => [g.id, g.total, g.done, g.open]);
      const expected = {
        status: [[open, 3, 0, 3], [done, 1, 1, 0]],
        department: [[department, 4, 1, 3]],
        assignee: [[user, 3, 1, 2], [peer, 1, 0, 1], [null, 1, 0, 1]],
      };
      expect(counts).to.have.deep.members(expected[group]);
    });
  }

  sdk('任务详情、评论作者、预览与项目最新评论', async ({ client }) => {
    const detail = await call(client, 'get_task_detail', { task_id: late });
    expect(detail).to.include({ id: late, entity_name: '机器人', comment_count: 1, preview_count: 1 });
    const comments = await call(client, 'list_task_comments', { task_id: late });
    expect(comments.items[0].author.id).to.equal(peer);
    expect(comments.items[0].previews.map(p => p.id)).to.deep.equal([preview]);
    const recent = await call(client, 'list_recent_comments', { ...projectArgs, limit: 1 });
    expect(recent.has_more).to.equal(true);
    expect(recent.items[0]).to.include({ id: review, task_id: late, entity_id: shot, text: '修改动作' });
  });

  test('外包账号只能读取工作室直接授权的实体、任务、评论和统计', async ({ request, baseURL }) => {
    await withClient(baseURL, await login(request, vendor), async client => {
      const entities = await call(client, 'list_entities', projectArgs);
      expect(entities.items.map(e => e.id)).to.deep.equal([other]);
      const tasks = await call(client, 'list_tasks', projectArgs);
      expect(tasks.items.map(t => t.id)).to.deep.equal([today]);
      const comments = await call(client, 'list_recent_comments', projectArgs);
      expect(comments.items.map(c => c.task_id)).to.deep.equal([today]);
      const summary = await call(client, 'get_project_task_summary', projectArgs);
      expect(summary).to.include({ total: 1, open: 1, done: 0 });
      for (const [name, args] of [
        ['get_task_detail', { task_id: late }], ['list_task_comments', { task_id: late }],
        ['get_project_options', projectArgs], ['search_person', { ...projectArgs, query: 'MCP' }],
        ['search_project', { ...projectArgs, query: '机器人' }],
      ]) {
        expect((await client.callTool({ name, arguments: args })).isError, name).to.equal(true);
      }
    });
  });

  sdk('无项目权限、未知字段、参数越界均返回工具错误', async ({ client }) => {
    for (const [name, args] of [
      ['list_tasks', { project_id: hidden }], ['get_task_detail', { task_id: invisible }],
      ['list_recent_comments', { project_id: hidden }], ['get_entity_detail', { entity_id: hiddenEntity }],
      ['list_my_tasks', { assignee_id: peer }], ['list_projects', { limit: 101 }],
      ['list_tasks', {}], ['get_project_options', { ...projectArgs, include: ['members', 'members'] }],
      ['list_my_tasks', { scope: 'invalid' }], ['search_project', { ...projectArgs, query: '机器人', limit: 51 }],
    ]) {
      const result = await client.callTool({ name, arguments: args });
      expect(result.isError, name).to.equal(true);
      expect(result.content[0].text, name).not.to.be.empty;
      expect(result, name).not.to.have.property('structuredContent');
    }
  });
});

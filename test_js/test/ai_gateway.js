import { test } from '@playwright/test';
import { expect } from 'chai';

import { URL, JWT, NON_EXISTENT_ID } from './config.js';
import { readJson } from './helpers.js';

const GATEWAY_URL = `${URL}/ai-gateway/v1/responses`;
const ENTITY_ID = process.env.AI_GATEWAY_ENTITY_ID || '019e8267-2505-70d6-8050-430e4565ad8e';
const MODEL = 'deepseek-v4-1-flash-1214-261214';
const MODEL_KMT = 'gpt-6.3-astra';
const STREAM_INPUT = '请逐行输出数字 1 到 20，每行一个数字，不要输出其他内容。';

function gatewayHeaders(extra = {}) {
  return {
    Authorization: `Bearer ${JWT}`,
    'X-Doodle-Entity-Id': ENTITY_ID,
    'X-Doodle-Backend': 'seedance2',
    ...extra,
  };
}

function gatewayBody(overrides = {}) {
  return {
    model: MODEL,
    input: '只回复两个字符：OK',
    stream: false,
    ...overrides,
  };
}

function skipIfPrereqMissing(status, body) {
  const code = body && typeof body === 'object' && body.error ? body.error.code : undefined;
  if (status === 403 && code === 'entity_not_accessible')
    test.skip(true, `AI_GATEWAY_ENTITY_ID 不可用或当前用户无项目权限: ${ENTITY_ID}`);
  if (status === 400 && code === 'ai_studio_not_configured')
    test.skip(true, `当前测试账号未配置 AI 工作室: ${JSON.stringify(body)}`);
  if (status === 429 && code === 'insufficient_quota')
    test.skip(true, '当前测试账号剩余 token 不足');
}

function parseSseBlocks(text) {
  return text
    .split(/\r?\n\r?\n/)
    .filter((block) => block.trim().length > 0)
    .map((block) => {
      let event = '';
      const dataLines = [];
      for (const line of block.split(/\r?\n/)) {
        if (line.startsWith('event:')) event = line.slice(6).trim();
        else if (line.startsWith('data:')) dataLines.push(line.slice(5).replace(/^ /, ''));
      }
      const raw = dataLines.join('\n');
      let data = null;
      if (raw && raw !== '[DONE]') {
        try {
          data = JSON.parse(raw);
        } catch {
          data = raw;
        }
      }
      return { event, data, raw };
    });
}

function extractOutputText(response) {
  if (!response || !Array.isArray(response.output)) return '';
  const parts = [];
  for (const item of response.output) {
    if (!Array.isArray(item.content)) continue;
    for (const content of item.content) {
      if (content && content.type === 'output_text' && typeof content.text === 'string') parts.push(content.text);
    }
  }
  return parts.join('');
}

test.describe('AI 推理网关', () => {
  test('无 JWT 返回 401', async ({ request }) => {
    const res = await request.post(GATEWAY_URL, {
      headers: { 'Content-Type': 'application/json', 'X-Doodle-Entity-Id': ENTITY_ID },
      data: gatewayBody(),
    });
    expect(res.status()).to.equal(401);
  });

  test('缺少实体头返回 400 missing_entity_id', async ({ request }) => {
    const res = await request.post(GATEWAY_URL, {
      headers: { 'Content-Type': 'application/json', Authorization: `Bearer ${JWT}` },
      data: gatewayBody(),
    });
    const req = await readJson(res);
    expect(req.status, JSON.stringify(req.body)).to.equal(400);
    expect(req.body.error.code).to.equal('missing_entity_id');
  });

  test('非法实体 UUID 返回 400 invalid_entity_id', async ({ request }) => {
    const res = await request.post(GATEWAY_URL, {
      headers: gatewayHeaders({ 'Content-Type': 'application/json', 'X-Doodle-Entity-Id': 'not-a-uuid' }),
      data: gatewayBody(),
    });
    const req = await readJson(res);
    expect(req.status, JSON.stringify(req.body)).to.equal(400);
    expect(req.body.error.code).to.equal('invalid_entity_id');
  });

  test('不存在的实体返回 403 entity_not_accessible', async ({ request }) => {
    const res = await request.post(GATEWAY_URL, {
      headers: gatewayHeaders({ 'Content-Type': 'application/json', 'X-Doodle-Entity-Id': NON_EXISTENT_ID }),
      data: gatewayBody(),
    });
    const req = await readJson(res);
    expect(req.status, JSON.stringify(req.body)).to.equal(403);
    expect(req.body.error.code).to.equal('entity_not_accessible');
  });

  test('缺少 backend 请求头返回 400', async ({ request }) => {
    const headers = gatewayHeaders({ 'Content-Type': 'application/json' });
    delete headers['X-Doodle-Backend'];
    const res = await request.post(GATEWAY_URL, {
      headers,
      data: gatewayBody(),
    });
    const req = await readJson(res);
    skipIfPrereqMissing(req.status, req.body);
    expect(req.status, JSON.stringify(req.body)).to.equal(400);
    expect(req.body.error.code).to.equal('missing_backend');
  });

  test('未知 backend 请求头返回 400', async ({ request }) => {
    const res = await request.post(GATEWAY_URL, {
      headers: gatewayHeaders({ 'Content-Type': 'application/json', 'X-Doodle-Backend': 'not_a_backend' }),
      data: gatewayBody(),
    });
    const req = await readJson(res);
    skipIfPrereqMissing(req.status, req.body);
    expect(req.status, JSON.stringify(req.body)).to.equal(400);
  });

  test('缺少 model 或 model 为空返回 400', async ({ request }) => {
    const res = await request.post(GATEWAY_URL, {
      headers: gatewayHeaders({ 'Content-Type': 'application/json' }),
      data: gatewayBody({ model: '' }),
    });
    const req = await readJson(res);
    skipIfPrereqMissing(req.status, req.body);
    expect(req.status, JSON.stringify(req.body)).to.equal(400);
    expect(req.body.error.code).to.equal('invalid_request');
  });

  test('seedance2 后端非流式推理返回完整响应', async ({ request }) => {
    test.setTimeout(120000);
    const res = await request.post(GATEWAY_URL, {
      headers: gatewayHeaders({ 'Content-Type': 'application/json' }),
      data: gatewayBody({ stream: false }),
      timeout: 120000,
    });
    const req = await readJson(res);
    skipIfPrereqMissing(req.status, req.body);
    expect(req.status, JSON.stringify(req.body)).to.be.oneOf([200, 201]);
    expect(req.body.status, JSON.stringify(req.body)).to.equal('completed');
    expect(req.body.usage).to.be.an('object');
    expect(req.body.usage.total_tokens).to.be.greaterThan(0);
    expect(extractOutputText(req.body).length, JSON.stringify(req.body)).to.be.greaterThan(0);
  });

  test('seedance2 后端流式推理返回 SSE 消息块并以 response.completed 结束', async ({ request }) => {
    test.setTimeout(120000);
    const res = await request.post(GATEWAY_URL, {
      headers: gatewayHeaders({ 'Content-Type': 'application/json' }),
      data: gatewayBody({ stream: true, input: STREAM_INPUT }),
      timeout: 120000,
    });
    const status = res.status();
    const text = await res.text();
    if (status !== 200) {
      let body = text;
      try {
        body = JSON.parse(text);
      } catch {}
      skipIfPrereqMissing(status, body);
      expect(status, text).to.equal(200);
    }
    expect(res.headers()['content-type']).to.include('text/event-stream');
    const blocks = parseSseBlocks(text);
    expect(blocks.length, text.slice(0, 2000)).to.be.greaterThan(2);
    const deltaBlocks = blocks.filter(
      (block) => block.event === 'response.output_text.delta' || block.data?.type === 'response.output_text.delta'
    );
    expect(deltaBlocks.length, text.slice(0, 2000)).to.be.greaterThan(1);
    const deltas = deltaBlocks.map((block) => block.data?.delta || '').join('');
    expect(deltas.length, text.slice(0, 2000)).to.be.greaterThan(0);
    const completed = blocks.find(
      (block) => (block.event || block.data?.type) === 'response.completed'
    );
    expect(completed, text.slice(0, 2000)).to.not.equal(undefined);
    expect(completed.data.response.status).to.equal('completed');
    expect(completed.data.response.usage.total_tokens).to.be.greaterThan(0);
    expect(extractOutputText(completed.data.response), text.slice(0, 2000)).to.equal(deltas);
  });

  test('kmt_image 后端非流式推理返回完整响应（gpt-6.3-astra）', async ({ request }) => {
    test.setTimeout(120000);
    const res = await request.post(GATEWAY_URL, {
      headers: gatewayHeaders({ 'Content-Type': 'application/json', 'X-Doodle-Backend': 'kmt_image' }),
      data: gatewayBody({ model: MODEL_KMT, stream: false }),
      timeout: 120000,
    });
    const req = await readJson(res);
    skipIfPrereqMissing(req.status, req.body);
    expect(req.status, JSON.stringify(req.body)).to.be.oneOf([200, 201]);
    expect(req.body.status, JSON.stringify(req.body)).to.equal('completed');
    expect(req.body.usage).to.be.an('object');
    expect(req.body.usage.total_tokens).to.be.greaterThan(0);
    expect(extractOutputText(req.body).length, JSON.stringify(req.body)).to.be.greaterThan(0);
  });

  test('kmt_image 后端流式推理返回 SSE 消息块并以 response.completed 结束（gpt-6.3-astra）', async ({ request }) => {
    test.setTimeout(120000);
    const res = await request.post(GATEWAY_URL, {
      headers: gatewayHeaders({ 'Content-Type': 'application/json', 'X-Doodle-Backend': 'kmt_image' }),
      data: gatewayBody({ model: MODEL_KMT, stream: true, input: STREAM_INPUT }),
      timeout: 120000,
    });
    const status = res.status();
    const text = await res.text();
    if (status !== 200) {
      let body = text;
      try {
        body = JSON.parse(text);
      } catch {}
      skipIfPrereqMissing(status, body);
      expect(status, text).to.equal(200);
    }
    expect(res.headers()['content-type']).to.include('text/event-stream');
    const blocks = parseSseBlocks(text);
    expect(blocks.length, text.slice(0, 2000)).to.be.greaterThan(2);
    const deltaBlocks = blocks.filter(
      (block) => block.event === 'response.output_text.delta' || block.data?.type === 'response.output_text.delta'
    );
    expect(deltaBlocks.length, text.slice(0, 2000)).to.be.greaterThan(1);
    const deltas = deltaBlocks.map((block) => block.data?.delta || '').join('');
    expect(deltas.length, text.slice(0, 2000)).to.be.greaterThan(0);
    const completed = blocks.find(
      (block) => (block.event || block.data?.type) === 'response.completed'
    );
    expect(completed, text.slice(0, 2000)).to.not.equal(undefined);
    expect(completed.data.response.status).to.equal('completed');
    expect(completed.data.response.usage.total_tokens).to.be.greaterThan(0);
    expect(extractOutputText(completed.data.response), text.slice(0, 2000)).to.equal(deltas);
  });
});

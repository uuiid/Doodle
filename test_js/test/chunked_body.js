import { test, expect } from '@playwright/test';

import http from 'node:http';
import https from 'node:https';

import { URL } from './config.js';

const CHUNKED_URL = `${URL}/api/doodle/test/chunked-body`;
const EXPECTED = 'chunk-0\nchunk-1\nchunk-2\nchunk-3\n';

function rawGet(url, agent) {
  return new Promise((resolve, reject) => {
    const lib = url.startsWith('https:') ? https : http;
    const req = lib.get(url, { agent, rejectUnauthorized: false }, (res) => {
      const chunks = [];
      let firstDataAt = null;
      res.on('data', (chunk) => {
        if (firstDataAt === null) firstDataAt = Date.now();
        chunks.push(chunk);
      });
      res.on('end', () => {
        resolve({
          status: res.statusCode,
          headers: res.headers,
          text: Buffer.concat(chunks).toString('utf8'),
          reusedSocket: req.reusedSocket,
          firstDataAt,
          endAt: Date.now(),
        });
      });
      res.on('error', reject);
    });
    req.on('error', reject);
  });
}

test.describe('分块传输响应', () => {
  test.beforeAll(async ({ request }) => {
    const res = await request.get(CHUNKED_URL);
    test.skip(
      res.status() !== 200,
      `需要 doodle_kitsu_supplement_test.exe（该路由只在测试 exe 注册）：${res.status()} ${await res.text()}`
    );
  });

  test('响应头声明 chunked 且没有 Content-Length', async ({ request }) => {
    const res = await request.get(CHUNKED_URL);
    const headers = res.headers();
    expect(res.status()).toBe(200);
    expect(headers['content-type']).toContain('text/plain');
    expect(headers['transfer-encoding']).toBe('chunked');
    expect(headers['content-length']).toBeUndefined();
  });

  test('分块内容按顺序拼接', async ({ request }) => {
    const res = await request.get(CHUNKED_URL);
    expect(res.status()).toBe(200);
    expect(await res.text()).toBe(EXPECTED);
  });

  test('分块逐段到达而不是整包缓冲', async () => {
    const result = await rawGet(CHUNKED_URL);
    expect(result.status).toBe(200);
    expect(result.headers['transfer-encoding']).toBe('chunked');
    expect(result.text).toBe(EXPECTED);
    expect(result.firstDataAt).not.toBeNull();
    expect(result.endAt - result.firstDataAt).toBeGreaterThanOrEqual(150);
  });

  test('分块响应结束后连接可复用', async () => {
    const Agent = CHUNKED_URL.startsWith('https:') ? https.Agent : http.Agent;
    const agent = new Agent({ keepAlive: true, maxSockets: 1 });
    try {
      const first = await rawGet(CHUNKED_URL, agent);
      const second = await rawGet(CHUNKED_URL, agent);
      expect(first.status).toBe(200);
      expect(second.status).toBe(200);
      expect(second.text).toBe(EXPECTED);
      expect(second.reusedSocket).toBe(true);
    } finally {
      agent.destroy();
    }
  });

  test('HEAD 只返回响应头不发送分块体', async ({ request }) => {
    const res = await request.head(CHUNKED_URL);
    expect(res.status()).toBe(200);
    expect(await res.text()).toBe('');
  });
});

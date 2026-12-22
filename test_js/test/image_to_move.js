// image_to_move.js — 图片合成视频（merge_video）与字幕功能契约/端到端测试
//
// 接口：POST /api/doodle/task/image_to_move（local_http_fun，需要登录令牌）
// 实现：src/doodle_lib/http_method/local/task_info.cpp:task_image_to_move
//       src/doodle_lib/long_task/image_to_move.cpp:image_to_move::run
//
// 默认使用本机图片序列 D:/test_files/test_image/DW_ep0020_sc002（可用
// IMAGE_TO_MOVE_DIR 覆盖），输出视频写到 <仓库>/build/test_image_to_move/output。
// 用 ffprobe/ffmpeg 检查输出视频的帧数、分辨率，以及字幕相对无字幕基线视频的像素差异。
//
// 运行前需通过 kitsu_server_start 拉起 doodle_kitsu_supplement_test.exe（local 模式）。

import { test } from '@playwright/test';
import { expect } from 'chai';
import fs from 'node:fs';
import path from 'node:path';
import { execFileSync } from 'node:child_process';

import { URL, authHeader, WORKSPACE_ROOT } from './config.js';
import { readJson, expectError, waitFor } from './helpers.js';

const IMAGE_DIR =
  process.env.IMAGE_TO_MOVE_DIR ||
  'D:/test_files/test_image/DW_ep0020_sc002';
const OUTPUT_DIR =
  process.env.IMAGE_TO_MOVE_OUTPUT_DIR ||
  path.join(WORKSPACE_ROOT, 'build', 'test_image_to_move', 'output');
const FPS = 25;
const WIDTH = 1920;
const HEIGHT = 1080;

function listImages(dir) {
  if (!fs.existsSync(dir)) return [];
  return fs
    .readdirSync(dir)
    .filter((name) => /\.(png|jpg|jpeg|exr)$/i.test(name))
    .sort()
    .map((name) => path.join(dir, name));
}

function hasCommand(cmd, args = ['-version']) {
  try {
    execFileSync(cmd, args, { stdio: 'ignore' });
    return true;
  } catch {
    return false;
  }
}

const images = listImages(IMAGE_DIR);
const HAS_FFMPEG = hasCommand('ffmpeg') && hasCommand('ffprobe');
const IMAGE_READY = images.length > 0 && HAS_FFMPEG;
const FRAME_COUNT = images.length;

function makePayload(outName, extra = {}) {
  if (!fs.existsSync(OUTPUT_DIR))
    fs.mkdirSync(OUTPUT_DIR, { recursive: true });
  const outPath = path.join(OUTPUT_DIR, outName);
  if (fs.existsSync(outPath)) fs.rmSync(outPath, { force: true });
  return {
    name: outName,
    source_computer: '本机',
    path: IMAGE_DIR,
    out_path: outPath,
    image_size: { width: WIDTH, height: HEIGHT },
    ...extra
  };
}

async function submitTask(request, payload) {
  const res = await readJson(
    await request.post(`${URL}/api/doodle/task/image_to_move`, {
      headers: authHeader,
      data: payload
    })
  );
  expect(
    res.status,
    `提交任务失败: ${res.status} ${JSON.stringify(res.body)}`
  ).to.equal(201);
  expect(res.body).to.be.an('object');
  expect(res.body.id).to.be.a('string');
  return res.body;
}

async function getTask(request, taskId) {
  const res = await readJson(
    await request.get(`${URL}/api/doodle/task/${taskId}`, {
      headers: authHeader
    })
  );
  expect(res.status, `查询任务失败: ${JSON.stringify(res.body)}`).to.equal(200);
  if (Array.isArray(res.body))
    return res.body.find((item) => item.id === taskId) || null;
  return res.body;
}

async function waitTaskTerminal(request, taskId, timeoutMs = 120000) {
  const last = await waitFor(
    () => getTask(request, taskId),
    (body) =>
      body && ['completed', 'failed', 'canceled'].includes(body.status),
    timeoutMs,
    500
  );
  expect(
    last?.status,
    `任务未完成: ${JSON.stringify(last)}`
  ).to.equal('completed');
  return last;
}

async function deleteTask(request, taskId) {
  if (!taskId) return;
  await request.delete(`${URL}/api/doodle/task/${taskId}`, {
    headers: authHeader
  });
}

function probeVideo(filePath) {
  const out = execFileSync(
    'ffprobe',
    [
      '-v',
      'error',
      '-select_streams',
      'v:0',
      '-count_frames',
      '-show_entries',
      'stream=codec_name,width,height,nb_read_frames,nb_frames,r_frame_rate:format=duration,size',
      '-of',
      'json',
      filePath
    ],
    { encoding: 'utf8', maxBuffer: 1024 * 1024 }
  );
  const info = JSON.parse(out);
  const stream = info.streams[0];
  return {
    codec: stream.codec_name,
    width: Number(stream.width),
    height: Number(stream.height),
    frames: Number(stream.nb_read_frames ?? stream.nb_frames),
    duration: Number(info.format.duration),
    size: Number(info.format.size)
  };
}

function extractFrame(filePath, frameIndex, width = WIDTH, height = HEIGHT) {
  const buffer = execFileSync(
    'ffmpeg',
    [
      '-v',
      'error',
      '-i',
      filePath,
      '-vf',
      `select=eq(n\\,${frameIndex})`,
      '-vsync',
      '0',
      '-frames:v',
      '1',
      '-f',
      'rawvideo',
      '-pix_fmt',
      'rgb24',
      '-'
    ],
    { maxBuffer: width * height * 3 + 4096 }
  );
  expect(
    buffer.length,
    `抽取第 ${frameIndex} 帧失败，期望 ${width * height * 3} 字节，实际 ${buffer.length}`
  ).to.equal(width * height * 3);
  return buffer;
}

// 计算两帧在指定矩形区域内差异明显的像素数量与差异包围盒。
function diffFrameRegion(frameA, frameB, region) {
  const { x0, y0, x1, y1, threshold = 90 } = region;
  let count = 0;
  let minX = x1;
  let maxX = x0;
  let minY = y1;
  let maxY = y0;
  for (let y = y0; y < y1; y++) {
    for (let x = x0; x < x1; x++) {
      const i = (y * WIDTH + x) * 3;
      const d =
        Math.abs(frameA[i] - frameB[i]) +
        Math.abs(frameA[i + 1] - frameB[i + 1]) +
        Math.abs(frameA[i + 2] - frameB[i + 2]);
      if (d > threshold) {
        count++;
        if (x < minX) minX = x;
        if (x > maxX) maxX = x;
        if (y < minY) minY = y;
        if (y > maxY) maxY = y;
      }
    }
  }
  return count > 0
    ? {
        count,
        centerX: (minX + maxX) / 2,
        centerY: (minY + maxY) / 2,
        minX,
        maxX,
        minY,
        maxY
      }
    : { count: 0, centerX: null, centerY: null };
}

function meanAbsDiff(frameA, frameB) {
  let sum = 0;
  let count = 0;
  for (let i = 0; i < frameA.length; i += 3) {
    sum +=
      Math.abs(frameA[i] - frameB[i]) +
      Math.abs(frameA[i + 1] - frameB[i + 1]) +
      Math.abs(frameA[i + 2] - frameB[i + 2]);
    count += 3;
  }
  return sum / count;
}

test.describe('图片合成视频（image_to_move）与字幕', () => {
  test.describe.configure({ mode: 'serial', timeout: 240000 });

  let baselineTaskId = null;
  let baselineVideoPath = null;

  test.afterAll(async ({ request }) => {
    await deleteTask(request, baselineTaskId);
  });

  test('无字幕提交并生成与图片序列一致的视频', async ({ request }) => {
    if (!IMAGE_READY) {
      test.skip(true, `缺少图片序列或 ffmpeg/ffprobe: ${IMAGE_DIR}`);
      return;
    }
    const payload = makePayload('baseline.mp4');
    baselineVideoPath = payload.out_path;
    const task = await submitTask(request, payload);
    baselineTaskId = task.id;

    expect(task.type).to.equal('merge_video');
    expect(task.status).to.equal('submitted');
    expect(task.command).to.be.an('object');
    expect(task.command.path).to.equal(IMAGE_DIR);
    expect(task.command.out_path).to.equal(payload.out_path);
    expect(task.command).to.not.have.property('subtitle');
    expect(task.command).to.not.have.any.keys('shot', 'episodes', 'user_name');

    const finished = await waitTaskTerminal(request, task.id);
    expect(finished.status).to.equal('completed');
    expect(fs.existsSync(payload.out_path), '输出视频不存在').to.equal(true);

    const info = probeVideo(payload.out_path);
    expect(info.width, '视频宽度').to.equal(WIDTH);
    expect(info.height, '视频高度').to.equal(HEIGHT);
    expect(info.frames, '视频帧数应等于图片数').to.equal(FRAME_COUNT);
    expect(info.duration).to.be.closeTo(FRAME_COUNT / FPS, 0.25);
    expect(info.codec).to.be.a('string');
    expect(info.size).to.be.greaterThan(1000);

    const first = extractFrame(payload.out_path, 0);
    const mid = extractFrame(
      payload.out_path,
      Math.min(10, FRAME_COUNT - 1)
    );
    expect(meanAbsDiff(first, mid)).to.be.greaterThan(0);
  });

  test('未带登录令牌也可提交（不校验请求头）', async ({ request }) => {
    if (!IMAGE_READY) test.skip(true, '缺少测试图片或 ffmpeg');
    const payload = makePayload('no_auth.mp4');
    const res = await readJson(
      await request.post(`${URL}/api/doodle/task/image_to_move`, {
        data: payload
      })
    );
    expect(res.status, `无令牌提交失败: ${JSON.stringify(res.body)}`).to.equal(201);
    expect(res.body.id).to.be.a('string');
    try {
      await waitTaskTerminal(request, res.body.id);
      expect(fs.existsSync(payload.out_path)).to.equal(true);
    } finally {
      await deleteTask(request, res.body.id);
    }
  });

  test('字幕字段非法时返回 400 且给出明确错误信息', async ({ request }) => {
    if (!IMAGE_READY) test.skip(true, '缺少测试图片或 ffmpeg');
    const cases = [
      [{ subtitle: null }, 'subtitle 必须是对象'],
      [{ subtitle: 'abc' }, 'subtitle 必须是对象'],
      [{ subtitle: {} }, 'subtitle 缺少 text'],
      [
        { subtitle: { text: '' } },
        '字幕内容不能为空'
      ],
      [
        { subtitle: { text: 123 } },
        'subtitle.text 必须是字符串或 [start_frame, end_frame]'
      ],
      [
        { subtitle: { text: [1, 2, 3] } },
        'subtitle.text 帧范围必须包含开始帧和结束帧'
      ],
      [
        { subtitle: { text: [1.5, 2] } },
        'subtitle.text 开始帧和结束帧必须是整数'
      ],
      [
        { subtitle: { text: [-1, 5] } },
        '字幕开始帧不能小于 0'
      ],
      [
        { subtitle: { text: [10, 5] } },
        '字幕结束帧不能小于开始帧'
      ],
      [
        { subtitle: { text: 'abc', position: 'center' } },
        '不支持的字幕位置'
      ],
      [
        { subtitle: { text: 'abc', position: 1 } },
        'subtitle.position 必须是字符串'
      ],
      [
        { subtitle: { text: 'abc', type: 'text' } },
        'subtitle 包含不支持的字段 type'
      ],
      [
        { subtitle: { text: [0, 1], start_frame: 0, end_frame: 1 } },
        'subtitle 帧进度字幕请使用 text: [start_frame, end_frame]'
      ]
    ];

    for (const [index, [extra, fragment]] of cases.entries()) {
      const res = await readJson(
        await request.post(`${URL}/api/doodle/task/image_to_move`, {
          headers: authHeader,
          data: makePayload(`invalid_${index}.mp4`, extra)
        })
      );
      expectError(res, 400, fragment);
    }
  });

  test('普通文字字幕在六个位置均可渲染，且位置符合预期', async ({ request }) => {
    if (!IMAGE_READY || !baselineVideoPath || !fs.existsSync(baselineVideoPath)) {
      test.skip(true, '缺少测试图片/基线视频/ffmpeg');
      return;
    }
    const baseFrame = extractFrame(baselineVideoPath, 10);
    const positions = [
      { name: 'top_left', h: 'left', v: 'top' },
      { name: 'top_center', h: 'center', v: 'top' },
      { name: 'top_right', h: 'right', v: 'top' },
      { name: 'bottom_left', h: 'left', v: 'bottom' },
      { name: 'bottom_center', h: 'center', v: 'bottom' },
      { name: 'bottom_right', h: 'right', v: 'bottom' }
    ];

    for (const pos of positions) {
      const payload = makePayload(`text_${pos.name}.mp4`, {
        subtitle: { text: '测试字幕ABC', position: pos.name }
      });
      const task = await submitTask(request, payload);
      try {
        expect(task.command.subtitle).to.deep.equal({
          text: '测试字幕ABC',
          position: pos.name
        });
        await waitTaskTerminal(request, task.id);
        expect(fs.existsSync(payload.out_path), `${pos.name} 输出不存在`).to.equal(
          true
        );
          const frame = extractFrame(
          payload.out_path,
          Math.min(10, FRAME_COUNT - 1)
        );
        const cell = {
          x0: pos.h === 'left' ? 0 : pos.h === 'center' ? WIDTH / 3 : (WIDTH * 2) / 3,
          x1: pos.h === 'left' ? WIDTH / 3 : pos.h === 'center' ? (WIDTH * 2) / 3 : WIDTH,
          y0: pos.v === 'top' ? 0 : (HEIGHT * 2) / 3,
          y1: pos.v === 'top' ? HEIGHT / 3 : HEIGHT
        };
        const diff = diffFrameRegion(frame, baseFrame, cell);
        expect(
          diff.count,
          `${pos.name} 在预期位置未检测到字幕像素`
        ).to.be.greaterThan(300);

        // 字幕文字必须有完整高度，不能被画面边缘裁掉。
        if (pos.v === 'bottom') {
          const edge = diffFrameRegion(frame, baseFrame, {
            x0: 0,
            y0: HEIGHT - 2,
            x1: WIDTH,
            y1: HEIGHT,
            threshold: 200
          });
          expect(
            edge.count,
            `${pos.name} 字幕贴到画面最底部，可能被裁切`
          ).to.equal(0);
        }
      } finally {
        await deleteTask(request, task.id);
      }
    }
  });

  test('帧进度字幕每一帧都显示，且位置正确', async ({ request }) => {
    if (!IMAGE_READY || !baselineVideoPath || !fs.existsSync(baselineVideoPath)) {
      test.skip(true, '缺少测试图片/基线视频/ffmpeg');
      return;
    }
    // start_frame/end_frame 是 Maya 等软件的排屏帧范围，不是视频帧过滤区间；
    // 这里特意让 start_frame 大于视频总帧数，验证每一帧仍然都会显示。
    const start = 1001;
    const end = 1053;
    const payload = makePayload('frame_range.mp4', {
      subtitle: { text: [start, end], position: 'bottom_center' }
    });
    const task = await submitTask(request, payload);
    try {
      expect(task.command.subtitle).to.deep.equal({
        text: [start, end],
        position: 'bottom_center'
      });
      await waitTaskTerminal(request, task.id);
      expect(fs.existsSync(payload.out_path)).to.equal(true);

      for (const index of [0, 4, 5, 10, 15, 20, 25, FRAME_COUNT - 1]) {
        if (index < 0 || index >= FRAME_COUNT) continue;
        const baseFrame = extractFrame(baselineVideoPath, index);
        const frame = extractFrame(payload.out_path, index);
        const diff = diffFrameRegion(frame, baseFrame, {
          x0: WIDTH / 3,
          y0: (HEIGHT * 2) / 3,
          x1: (WIDTH * 2) / 3,
          y1: HEIGHT
        });
        expect(
          diff.count,
          `第 ${index} 帧底部中间应显示帧进度字幕`
        ).to.be.greaterThan(1000);
      }

      const frame10 = extractFrame(payload.out_path, 10);
      const base10 = extractFrame(baselineVideoPath, 10);
      const edge = diffFrameRegion(frame10, base10, {
        x0: 0,
        y0: HEIGHT - 2,
        x1: WIDTH,
        y1: HEIGHT,
        threshold: 200
      });
      expect(edge.count, '帧进度字幕贴到画面最底部，可能被裁切').to.equal(0);
    } finally {
      await deleteTask(request, task.id);
    }
  });

  test('缺省 position 时普通文字字幕默认渲染在底部中间，并保留在任务 command 中', async ({
    request
  }) => {
    if (!IMAGE_READY || !baselineVideoPath || !fs.existsSync(baselineVideoPath)) {
      test.skip(true, '缺少测试图片/基线视频/ffmpeg');
      return;
    }
    const payload = makePayload('text_default_position.mp4', {
      subtitle: { text: '默认位置' }
    });
    const task = await submitTask(request, payload);
    try {
      expect(task.command.subtitle).to.deep.equal({
        text: '默认位置',
        position: 'bottom_center'
      });
      await waitTaskTerminal(request, task.id);
      const baseFrame = extractFrame(baselineVideoPath, 10);
      const frame = extractFrame(payload.out_path, 10);
      const diff = diffFrameRegion(frame, baseFrame, {
        x0: 0,
        y0: 0,
        x1: WIDTH,
        y1: HEIGHT
      });
      expect(diff.count).to.be.greaterThan(150);
      expect(diff.centerY).to.be.greaterThan((HEIGHT * 2) / 3);
      expect(diff.centerX).to.be.within(WIDTH / 3, (WIDTH * 2) / 3);
    } finally {
      await deleteTask(request, task.id);
    }
  });
});

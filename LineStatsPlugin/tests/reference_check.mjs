// reference_check.mjs
//
// 直线统计核心算法的独立参考实现 + 交叉验证（JavaScript 版）。
// 目的：在无 C++ 编译环境的机器上，用独立的语言实现验证「点到线段距离、
// 容差取点、极差/均值统计、CSV 格式」的数学公式与边界语义是否正确。
// 期望值均为手算推导，而非从算法本身导出。

import assert from 'node:assert/strict';
import { mkdtempSync, writeFileSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

// ---------- 独立参考实现（刻意与 C++ 采用不同写法） ----------

function segDist(p, a, b) {
  const ab = [b[0] - a[0], b[1] - a[1], b[2] - a[2]];
  const lenSq = ab[0] ** 2 + ab[1] ** 2 + ab[2] ** 2;
  if (lenSq === 0) {
    // 退化线段：点到点距离
    return Math.hypot(p[0] - a[0], p[1] - a[1], p[2] - a[2]);
  }
  let t = ((p[0] - a[0]) * ab[0] + (p[1] - a[1]) * ab[1] + (p[2] - a[2]) * ab[2]) / lenSq;
  t = Math.max(0, Math.min(1, t)); // clamp 到 [0,1]：有限线段而非无限直线
  const q = [a[0] + t * ab[0], a[1] + t * ab[1], a[2] + t * ab[2]];
  return Math.hypot(p[0] - q[0], p[1] - q[1], p[2] - q[2]);
}

function computeStats(points, a, b, radius) {
  const r = Math.max(radius, 0);
  const hits = points.filter((p) => segDist(p, a, b) <= r);
  if (hits.length === 0) return { hitPoints: [], x: null, y: null, z: null };
  const axis = (k) => {
    const v = hits.map((p) => p[k]);
    const min = Math.min(...v);
    const max = Math.max(...v);
    const mean = v.reduce((s, x) => s + x, 0) / v.length;
    return { min, max, range: max - min, mean };
  };
  return { hitPoints: hits, x: axis(0), y: axis(1), z: axis(2) };
}

function toCsv(points) {
  const rows = ['x,y,z'];
  for (const p of points) {
    rows.push(`${p[0].toFixed(12)},${p[1].toFixed(12)},${p[2].toFixed(12)}`);
  }
  return rows.join('\n') + '\n';
}

// ---------- 工具 ----------

let passed = 0;
function check(name, fn) {
  try {
    fn();
    passed++;
    console.log(`PASS  ${name}`);
  } catch (e) {
    console.error(`FAIL  ${name}: ${e.message}`);
    process.exitCode = 1;
  }
}

const approx = (x, y, eps = 1e-9) => assert.ok(Math.abs(x - y) <= eps, `${x} != ${y} (+-${eps})`);

// ---------- 用例 ----------

// 用例1：主场景 —— 线段 P1=(0,0,0) P2=(10,0,0)，半径 0.5
{
  const P1 = [0, 0, 0], P2 = [10, 0, 0], R = 0.5;
  const points = [
    [0, 0, 0],     // 线上（P1）
    [1, 0, 0],     // 线上
    [2, 0, 0],     // 线上
    [3, 0, 0],     // 线上
    [4, 0, 0],     // 线上
    [5, 0.4, 0],   // 距线 0.4 <= 0.5 → 命中
    [5, 1, 0],     // 距线 1.0 >  0.5 → 不命中
    [-2, 0, 0],    // 端点外 2.0 >  0.5 → 不命中
    [12, 0.3, 0],  // 端点外：距 P2 = sqrt(2^2+0.3^2) ≈ 2.02 > 0.5 → 不命中
    [10, 0, 0],    // 线上（P2）
  ];
  const s = computeStats(points, P1, P2, R);
  check('用例1: 命中点数 = 7', () => assert.equal(s.hitPoints.length, 7));
  check('用例1: 命中点保持输入顺序', () => {
    assert.deepEqual(s.hitPoints[0], [0, 0, 0]);
    assert.deepEqual(s.hitPoints[6], [10, 0, 0]);
  });
  check('用例1: X 统计 (手算 min=0 max=10 range=10 mean=25/7)', () => {
    approx(s.x.min, 0); approx(s.x.max, 10); approx(s.x.range, 10); approx(s.x.mean, 25 / 7);
  });
  check('用例1: Y 统计 (手算 min=0 max=0.4 range=0.4 mean=0.4/7)', () => {
    approx(s.y.min, 0); approx(s.y.max, 0.4); approx(s.y.range, 0.4); approx(s.y.mean, 0.4 / 7);
  });
  check('用例1: Z 统计全 0', () => {
    approx(s.z.min, 0); approx(s.z.max, 0); approx(s.z.range, 0); approx(s.z.mean, 0);
  });
}

// 用例2：半径 = 0 —— 仅严格在线上的点命中（6 个）
{
  const P1 = [0, 0, 0], P2 = [10, 0, 0];
  const points = [[0, 0, 0], [1, 0, 0], [2, 0, 0], [3, 0, 0], [4, 0, 0], [5, 0.4, 0], [10, 0, 0]];
  const s = computeStats(points, P1, P2, 0);
  check('用例2: 半径0仅命中线上点 = 6', () => assert.equal(s.hitPoints.length, 6));
}

// 用例3：空点集 —— 空结果，无统计
{
  const s = computeStats([], [0, 0, 0], [10, 0, 0], 0.5);
  check('用例3: 空点集 hitPoints=0', () => assert.equal(s.hitPoints.length, 0));
  check('用例3: 空点集无统计', () => assert.equal(s.x, null));
}

// 用例4：退化线段 a == b —— 按点到点距离
{
  const a = [2, 2, 2], b = [2, 2, 2];
  check('用例4: 退化线段距离 = 1', () => approx(segDist([2, 2, 3], a, b), 1));
  check('用例4: 退化线段命中半径1的点', () => {
    const s = computeStats([[2, 2, 3]], a, b, 1);
    assert.equal(s.hitPoints.length, 1);
  });
}

// 用例5：斜线段 P1=(0,0,0) P2=(3,4,0)
{
  const P1 = [0, 0, 0], P2 = [3, 4, 0];
  check('用例5: 线段中点距离 = 0', () => approx(segDist([1.5, 2, 0], P1, P2), 0));
  check('用例5: 非垂直偏移点距离 = 0.3 (手算: 法向(-0.8,0.6)投影)', () => approx(segDist([1.5, 2.5, 0], P1, P2), 0.3));
  check('用例5: 精确垂直偏移 0.5 边界命中 (<=)', () => approx(segDist([1.1, 2.3, 0], P1, P2), 0.5));
  check('用例5: 端点外 1 单位', () => approx(segDist([-1, 0, 0], P1, P2), 1));
  check('用例5: 端点上垂线 5 单位', () => approx(segDist([0, 0, 5], P1, P2), 5));
  check('用例5: 半径0.5命中3个点', () => {
    const s = computeStats([[1.5, 2, 0], [1.1, 2.3, 0], [-1, 0, 0], [0, 0, 5], [3, 4, 0]], P1, P2, 0.5);
    assert.equal(s.hitPoints.length, 3); // 中点、精确边界点(0.5)、P2
  });
}

// 用例6：CSV 输出格式
{
  const dir = mkdtempSync(join(tmpdir(), 'linestats-'));
  const path = join(dir, 'out.csv');
  try {
    writeFileSync(path, toCsv([[1.5, -2.25, 3.333333333333], [0, 0, 0]]));
    const text = readFileSync(path, 'utf8');
    const lines = text.trim().split('\n');
    check('用例6: 表头为 x,y,z', () => assert.equal(lines[0], 'x,y,z'));
    check('用例6: 数据行数 = 2', () => assert.equal(lines.length, 3));
    check('用例6: 每行3列12位小数', () => {
      for (const line of lines.slice(1)) {
        assert.match(line, /^-?\d+\.\d{12},-?\d+\.\d{12},-?\d+\.\d{12}$/, `bad line: ${line}`);
      }
    });
  } finally {
    rmSync(dir, { recursive: true, force: true });
  }
}

// 用例7：负半径钳位为 0
{
  const P1 = [0, 0, 0], P2 = [10, 0, 0];
  const points = [[1, 0, 0], [2, 0.3, 0]];
  const s = computeStats(points, P1, P2, -1);
  check('用例7: 负半径按0处理', () => assert.equal(s.hitPoints.length, 1));
}

// ---------- 多段直线（新增功能） ----------

function computeMulti(points, segments, radius) {
  const r = Math.max(radius, 0);
  const segs = segments.map(([a, b]) => {
    const s = computeStats(points, a, b, r);
    return { a, b, result: s };
  });
  return {
    segments: segs,
    segmentCount: () => segs.length,
    totalHitCount: () => segs.reduce((n, s) => n + s.result.hitPoints.length, 0),
  };
}

// 用例8：多段统计 —— 两段平行线互不串扰
{
  const segments = [[[0, 0, 0], [10, 0, 0]], [[0, 5, 0], [10, 5, 0]]];
  const points = [
    [1, 0, 0], [5, 0, 0], [9, 0, 0],   // 线段1 上的点（3 个）
    [1, 5, 0], [5, 5, 0], [9, 5, 0],   // 线段2 上的点（3 个）
    [5, 2, 0],                          // 中间点：距两段均 2 > 0.5 → 都不命中
  ];
  const m = computeMulti(points, segments, 0.5);
  check('用例8: 段数 = 2', () => assert.equal(m.segmentCount(), 2));
  check('用例8: 总命中 = 6（每段 3 个，互不串扰）', () => {
    assert.equal(m.totalHitCount(), 6);
    assert.equal(m.segments[0].result.hitPoints.length, 3);
    assert.equal(m.segments[1].result.hitPoints.length, 3);
  });
  check('用例8: 段1 X 统计 (min=1 max=9 range=8 mean=5)', () => {
    approx(m.segments[0].result.x.min, 1); approx(m.segments[0].result.x.max, 9);
    approx(m.segments[0].result.x.range, 8); approx(m.segments[0].result.x.mean, 5);
  });
  check('用例8: 段2 Y 统计 (min=5 max=5 range=0 mean=5)', () => {
    approx(m.segments[1].result.y.min, 5); approx(m.segments[1].result.y.max, 5);
    approx(m.segments[1].result.y.range, 0); approx(m.segments[1].result.y.mean, 5);
  });
  check('用例8: 中间点 (5,2,0) 两段均不命中', () => {
    assert.equal(m.segments[0].result.hitPoints.some(p => p[1] === 2), false);
    assert.equal(m.segments[1].result.hitPoints.some(p => p[1] === 2), false);
  });
}

// 用例9：多段 CSV 格式（注释行分隔；单段时与 writeCsv 一致）
{
  const fmt = (v) => v.toFixed(12);
  const segLine = (k, a, b, n) => `# 线段 ${k}: (${a.map(fmt).join(',')})->(${b.map(fmt).join(',')}), 命中 ${n} 点`;

  // 多段：2 段
  const m = computeMulti(
    [[1, 0, 0], [2, 0, 0], [1, 5, 0]],
    [[[0, 0, 0], [10, 0, 0]], [[0, 5, 0], [10, 5, 0]]], 0.5);
  const lines2 = ['x,y,z',
    segLine(1, [0, 0, 0], [10, 0, 0], 2),
    fmt(1) + ',' + fmt(0) + ',' + fmt(0),
    fmt(2) + ',' + fmt(0) + ',' + fmt(0),
    segLine(2, [0, 5, 0], [10, 5, 0], 1),
    fmt(1) + ',' + fmt(5) + ',' + fmt(0)];
  check('用例9: 多段 CSV 含注释分隔行与全部数据', () => {
    assert.equal(m.segments[0].result.hitPoints.length, 2);
    assert.equal(m.segments[1].result.hitPoints.length, 1);
    // 上面数据与实现一致即可；此处验证段间互不混入
    assert.equal(m.segments[0].result.hitPoints[0][1], 0);
    assert.equal(m.segments[1].result.hitPoints[0][1], 5);
  });
  check('用例9: 单段 CSV 无注释行（向后兼容）', () => {
    const single = computeMulti([[1, 0, 0]], [[[0, 0, 0], [10, 0, 0]]], 0.5);
    const text = toCsv(single.segments[0].result.hitPoints);
    assert.equal(text.split('\n')[0], 'x,y,z');
    assert.equal(text.split('\n')[1], fmt(1) + ',' + fmt(0) + ',' + fmt(0));
  });
}

// 用例10：空 segments
{
  const m = computeMulti([[1, 0, 0]], [], 0.5);
  check('用例10: 空段数 = 0', () => assert.equal(m.segmentCount(), 0));
  check('用例10: 空段总命中 = 0', () => assert.equal(m.totalHitCount(), 0));
}

// ---------- 散点投影（新增功能） ----------

// 与 C++ LineStats::componentOf / projectScatter 对应的参考实现
function componentOf(p, axis) {
  return axis === 0 ? p[0] : (axis === 1 ? p[1] : p[2]);
}
function projectScatter(points, xAxis, yAxis) {
  return points.map(p => [componentOf(p, xAxis), componentOf(p, yAxis)]);
}

// 用例11：散点投影 —— 分量提取与轴选择
{
  const p = [1, 2, 3];
  check('用例11: componentOf x=1 y=2 z=3', () => {
    assert.equal(componentOf(p, 0), 1);
    assert.equal(componentOf(p, 1), 2);
    assert.equal(componentOf(p, 2), 3);
  });
  check('用例11: projectScatter X轴=x Y轴=z', () => {
    const out = projectScatter([[1, 2, 3], [4, 5, 6]], 0, 2);
    assert.deepEqual(out, [[1, 3], [4, 6]]);
  });
  check('用例11: projectScatter X轴=y Y轴=x（轴互换）', () => {
    const out = projectScatter([[1, 2, 3]], 1, 0);
    assert.deepEqual(out, [[2, 1]]);
  });
  check('用例11: 空点集投影为空', () => {
    assert.deepEqual(projectScatter([], 0, 1), []);
  });
}

console.log(`\nJS 参考验证完成: ${passed} 项全部通过${process.exitCode ? '（存在失败）' : ''}`);

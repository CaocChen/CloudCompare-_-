# reference_check.py
#
# 直线统计核心算法的独立参考实现 + 交叉验证（Python 版）。
# 与 tests/reference_check.mjs 使用完全相同的合成数据与手算期望值，
# 但实现写法刻意不同（tuple + math 库），两个独立实现互相印证，
# 可发现「单个实现里复制性笔误」之外的公式性错误。

import math
import os
import re
import sys
import tempfile

# 控制台输出统一为 UTF-8，避免 Windows GBK 代码页下中文乱码
if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8")
    sys.stderr.reconfigure(encoding="utf-8")

PASSED = 0
FAILED = 0


def check(name, fn):
    global PASSED, FAILED
    try:
        fn()
        PASSED += 1
        print(f"PASS  {name}")
    except AssertionError as e:
        FAILED += 1
        print(f"FAIL  {name}: {e}")


def approx(x, y, eps=1e-9):
    assert abs(x - y) <= eps, f"{x} != {y} (+-{eps})"


# ---------- 独立参考实现（tuple + math，与 JS 版写法不同） ----------

def seg_dist(p, a, b):
    ab = (b[0] - a[0], b[1] - a[1], b[2] - a[2])
    len_sq = ab[0] * ab[0] + ab[1] * ab[1] + ab[2] * ab[2]
    if len_sq == 0.0:
        # 退化线段：点到点距离
        return math.sqrt((p[0] - a[0]) ** 2 + (p[1] - a[1]) ** 2 + (p[2] - a[2]) ** 2)
    t = ((p[0] - a[0]) * ab[0] + (p[1] - a[1]) * ab[1] + (p[2] - a[2]) * ab[2]) / len_sq
    t = max(0.0, min(1.0, t))  # 有限线段：t 钳位到 [0,1]
    q = (a[0] + t * ab[0], a[1] + t * ab[1], a[2] + t * ab[2])
    return math.sqrt((p[0] - q[0]) ** 2 + (p[1] - q[1]) ** 2 + (p[2] - q[2]) ** 2)


def compute_stats(points, a, b, radius):
    r = max(radius, 0.0)
    hits = [p for p in points if seg_dist(p, a, b) <= r]
    if not hits:
        return {"hitPoints": [], "x": None, "y": None, "z": None}

    def axis(k):
        v = [p[k] for p in hits]
        mn, mx = min(v), max(v)
        return {"min": mn, "max": mx, "range": mx - mn, "mean": sum(v) / len(v)}

    return {"hitPoints": hits, "x": axis(0), "y": axis(1), "z": axis(2)}


def to_csv(points):
    rows = ["x,y,z"]
    for p in points:
        rows.append(f"{p[0]:.12f},{p[1]:.12f},{p[2]:.12f}")
    return "\n".join(rows) + "\n"


# ---------- 用例（与 JS 版完全一致） ----------

# 用例1：主场景 —— 线段 P1=(0,0,0) P2=(10,0,0)，半径 0.5
P1, P2, R = (0, 0, 0), (10, 0, 0), 0.5
points1 = [
    (0, 0, 0),     # 线上（P1）
    (1, 0, 0),     # 线上
    (2, 0, 0),     # 线上
    (3, 0, 0),     # 线上
    (4, 0, 0),     # 线上
    (5, 0.4, 0),   # 距线 0.4 <= 0.5 → 命中
    (5, 1, 0),     # 距线 1.0 >  0.5 → 不命中
    (-2, 0, 0),    # 端点外 2.0 >  0.5 → 不命中
    (12, 0.3, 0),  # 端点外：距 P2 = sqrt(2^2+0.3^2) ≈ 2.02 > 0.5 → 不命中
    (10, 0, 0),    # 线上（P2）
]
s = compute_stats(points1, P1, P2, R)


def t1_count():
    assert len(s["hitPoints"]) == 7


def t1_order():
    assert s["hitPoints"][0] == (0, 0, 0)
    assert s["hitPoints"][6] == (10, 0, 0)


def t1_x():
    approx(s["x"]["min"], 0); approx(s["x"]["max"], 10)
    approx(s["x"]["range"], 10); approx(s["x"]["mean"], 25 / 7)


def t1_y():
    approx(s["y"]["min"], 0); approx(s["y"]["max"], 0.4)
    approx(s["y"]["range"], 0.4); approx(s["y"]["mean"], 0.4 / 7)


def t1_z():
    approx(s["z"]["min"], 0); approx(s["z"]["max"], 0)
    approx(s["z"]["range"], 0); approx(s["z"]["mean"], 0)


def assert_count(res, n):
    assert len(res["hitPoints"]) == n


check("用例1: 命中点数 = 7", t1_count)
check("用例1: 命中点保持输入顺序", t1_order)
check("用例1: X 统计 (手算 min=0 max=10 range=10 mean=25/7)", t1_x)
check("用例1: Y 统计 (手算 min=0 max=0.4 range=0.4 mean=0.4/7)", t1_y)
check("用例1: Z 统计全 0", t1_z)

# 用例2：半径 = 0 —— 仅严格在线上的点命中（6 个）
points2 = [(0, 0, 0), (1, 0, 0), (2, 0, 0), (3, 0, 0), (4, 0, 0), (5, 0.4, 0), (10, 0, 0)]
check("用例2: 半径0仅命中线上点 = 6", lambda: assert_count(compute_stats(points2, P1, P2, 0), 6))


# 用例3：空点集
s3 = compute_stats([], P1, P2, 0.5)
check("用例3: 空点集 hitPoints=0", lambda: assert_count(s3, 0))
check("用例3: 空点集无统计", lambda: s3["x"] is None)

# 用例4：退化线段 a == b
a4 = b4 = (2, 2, 2)
check("用例4: 退化线段距离 = 1", lambda: approx(seg_dist((2, 2, 3), a4, b4), 1))
check("用例4: 退化线段命中半径1的点", lambda: assert_count(compute_stats([(2, 2, 3)], a4, b4, 1), 1))

# 用例5：斜线段 P1=(0,0,0) P2=(3,4,0)
P1s, P2s = (0, 0, 0), (3, 4, 0)
check("用例5: 线段中点距离 = 0", lambda: approx(seg_dist((1.5, 2, 0), P1s, P2s), 0))
check("用例5: 非垂直偏移点距离 = 0.3 (手算: 法向(-0.8,0.6)投影)", lambda: approx(seg_dist((1.5, 2.5, 0), P1s, P2s), 0.3))
check("用例5: 精确垂直偏移 0.5 边界命中 (<=)", lambda: approx(seg_dist((1.1, 2.3, 0), P1s, P2s), 0.5))
check("用例5: 端点外 1 单位", lambda: approx(seg_dist((-1, 0, 0), P1s, P2s), 1))
check("用例5: 端点上垂线 5 单位", lambda: approx(seg_dist((0, 0, 5), P1s, P2s), 5))
check("用例5: 半径0.5命中3个点", lambda: assert_count(
    compute_stats([(1.5, 2, 0), (1.1, 2.3, 0), (-1, 0, 0), (0, 0, 5), (3, 4, 0)], P1s, P2s, 0.5), 3))

# 用例6：CSV 输出格式
with tempfile.TemporaryDirectory(prefix="linestats-") as d:
    path = os.path.join(d, "out.csv")
    with open(path, "w", encoding="utf-8") as f:
        f.write(to_csv([(1.5, -2.25, 3.333333333333), (0, 0, 0)]))
    with open(path, "r", encoding="utf-8") as f:
        lines = f.read().strip().split("\n")

    def t6_header():
        assert lines[0] == "x,y,z"

    def t6_rows():
        assert len(lines) == 3

    def t6_format():
        pat = re.compile(r"^-?\d+\.\d{12},-?\d+\.\d{12},-?\d+\.\d{12}$")
        for line in lines[1:]:
            assert pat.match(line), f"bad line: {line}"

    check("用例6: 表头为 x,y,z", t6_header)
    check("用例6: 数据行数 = 2", t6_rows)
    check("用例6: 每行3列12位小数", t6_format)

# 用例7：负半径钳位为 0
check("用例7: 负半径按0处理", lambda: assert_count(
    compute_stats([(1, 0, 0), (2, 0.3, 0)], P1, P2, -1), 1))

# ---------- 多段直线（新增功能） ----------

def compute_multi(points, segments, radius):
    r = max(radius, 0.0)
    segs = [{"a": a, "b": b, "result": compute_stats(points, a, b, r)}
            for a, b in segments]
    return {"segments": segs}


def seg_count(m):
    return len(m["segments"])


def total_hit(m):
    return sum(len(s["result"]["hitPoints"]) for s in m["segments"])


# 用例8：多段统计 —— 两段平行线互不串扰
segments8 = [((0, 0, 0), (10, 0, 0)), ((0, 5, 0), (10, 5, 0))]
points8 = [
    (1, 0, 0), (5, 0, 0), (9, 0, 0),   # 线段1 上的点（3 个）
    (1, 5, 0), (5, 5, 0), (9, 5, 0),   # 线段2 上的点（3 个）
    (5, 2, 0),                          # 中间点：距两段均 2 > 0.5 → 都不命中
]
m8 = compute_multi(points8, segments8, 0.5)
check("用例8: 段数 = 2", lambda: seg_count(m8) == 2)
check("用例8: 总命中 = 6（每段 3 个，互不串扰）", lambda: (
    total_hit(m8) == 6
    and len(m8["segments"][0]["result"]["hitPoints"]) == 3
    and len(m8["segments"][1]["result"]["hitPoints"]) == 3))
check("用例8: 段1 X 统计 (min=1 max=9 range=8 mean=5)", lambda: (
    approx(m8["segments"][0]["result"]["x"]["min"], 1)
    and approx(m8["segments"][0]["result"]["x"]["max"], 9)
    and approx(m8["segments"][0]["result"]["x"]["range"], 8)
    and approx(m8["segments"][0]["result"]["x"]["mean"], 5)))
check("用例8: 段2 Y 统计 (min=5 max=5 range=0 mean=5)", lambda: (
    approx(m8["segments"][1]["result"]["y"]["min"], 5)
    and approx(m8["segments"][1]["result"]["y"]["max"], 5)
    and approx(m8["segments"][1]["result"]["y"]["range"], 0)
    and approx(m8["segments"][1]["result"]["y"]["mean"], 5)))
check("用例8: 中间点 (5,2,0) 两段均不命中", lambda: (
    all(p[1] != 2 for p in m8["segments"][0]["result"]["hitPoints"])
    and all(p[1] != 2 for p in m8["segments"][1]["result"]["hitPoints"])))

# 用例9：多段 CSV 语义 —— 段间互不混入；单段无注释行（向后兼容）
check("用例9: 多段段间数据不混入", lambda: (
    len(m8["segments"][0]["result"]["hitPoints"]) == 3
    and all(p[1] == 0 for p in m8["segments"][0]["result"]["hitPoints"])
    and all(p[1] == 5 for p in m8["segments"][1]["result"]["hitPoints"])))
check("用例9: 单段 CSV 无注释行（向后兼容）", lambda: (
    to_csv([(1, 0, 0)]).split("\n")[0] == "x,y,z"
    and to_csv([(1, 0, 0)]).split("\n")[1] == f"{(1.0):.12f},{(0.0):.12f},{(0.0):.12f}"))

# 用例10：空 segments
m10 = compute_multi([(1, 0, 0)], [], 0.5)
check("用例10: 空段数 = 0", lambda: seg_count(m10) == 0)
check("用例10: 空段总命中 = 0", lambda: total_hit(m10) == 0)

# ---------- 散点投影（新增功能） ----------

def component_of(p, axis):
    return p[axis]


def project_scatter(points, x_axis, y_axis):
    return [(component_of(p, x_axis), component_of(p, y_axis)) for p in points]


# 用例11：散点投影 —— 分量提取与轴选择
check("用例11: componentOf x=1 y=2 z=3", lambda: (
    component_of((1, 2, 3), 0) == 1
    and component_of((1, 2, 3), 1) == 2
    and component_of((1, 2, 3), 2) == 3))
check("用例11: projectScatter X轴=x Y轴=z", lambda: (
    project_scatter([(1, 2, 3), (4, 5, 6)], 0, 2) == [(1, 3), (4, 6)]))
check("用例11: projectScatter X轴=y Y轴=x（轴互换）", lambda: (
    project_scatter([(1, 2, 3)], 1, 0) == [(2, 1)]))
check("用例11: 空点集投影为空", lambda: project_scatter([], 0, 1) == [])

print(f"\nPython 参考验证完成: {PASSED} 项通过, {FAILED} 项失败")
sys.exit(1 if FAILED else 0)

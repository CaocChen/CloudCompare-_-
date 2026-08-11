# -*- coding: utf-8 -*-
"""
pcd2ply.py 的转换正确性验证（unittest，标准库）。

验证对象：C:\\Users\\Mcoot\\Downloads\\00035_0.00982_10-45-06-900_3D1_1.hsdata_cloud.{pcd,ply}
  - PLY 头：点数 3584000、4 个 property（x y z intensity）
  - 数据一致性：PLY 首/尾/两个中间点与原 PCD 二进制数据逐值一致
"""

import os
import struct
import unittest

BASE = r"C:\Users\Mcoot\Downloads\00035_0.00982_10-45-06-900_3D1_1.hsdata_cloud"
PCD = BASE + ".pcd"
PLY = BASE + ".ply"
POINTS = 3584000
REC_SIZE = 16  # 4 × float32


def read_ply_head(path):
    with open(path, "rb") as f:
        head = b""
        while b"end_header" not in head:
            head += f.readline()
    return head


def read_pcd_binary(path, index):
    """读原 PCD 二进制数据段第 index 个点（x,y,z,intensity）。"""
    with open(path, "rb") as f:
        while True:
            line = f.readline()
            if line.startswith(b"DATA binary"):
                break
        f.seek(index * REC_SIZE, 1)
        return struct.unpack("<4f", f.read(REC_SIZE))


def read_ply_point(path, index):
    with open(path, "rb") as f:
        head = b""
        while b"end_header" not in head:
            head += f.readline()
        f.seek(index * REC_SIZE, 1)
        return struct.unpack("<4f", f.read(REC_SIZE))


class TestPcd2Ply(unittest.TestCase):
    def setUp(self):
        self.assertTrue(os.path.exists(PCD), "源 PCD 不存在")
        self.assertTrue(os.path.exists(PLY), "转换产物 PLY 不存在")

    def test_header(self):
        head = read_ply_head(PLY).decode("ascii", errors="replace")
        self.assertIn("format binary_little_endian 1.0", head)
        self.assertIn("element vertex %d" % POINTS, head)
        self.assertEqual(head.count("property "), 4)
        for prop in ("property float x", "property float y",
                     "property float z", "property float intensity"):
            self.assertIn(prop, head, "缺少 property: %s" % prop)

    def test_point_consistency(self):
        for idx in (0, 1, POINTS // 2, POINTS - 2, POINTS - 1):
            ply_pt = read_ply_point(PLY, idx)
            pcd_pt = read_pcd_binary(PCD, idx)
            for a, b in zip(ply_pt, pcd_pt):
                self.assertAlmostEqual(a, b, places=4,
                                       msg="点 %d 不一致: %s vs %s" % (idx, ply_pt, pcd_pt))


if __name__ == "__main__":
    unittest.main()

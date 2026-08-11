#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
pcd2ply.py — 把 PCD 点云转换为 CloudCompare 可直接打开的 PLY 二进制格式。

用途：CloudCompare 默认构建不含 qPCL 插件（PCD 支持依赖重量级 PCL 库），
本脚本用纯 Python 标准库完成转换，保留全部字段（intensity 等会作为
标量场导入 CC）。

支持：
  - DATA ascii / binary
  - 字段类型 F(float32) / I(int8/16/32) / U(uint8/16/32)
不支持（明确报错）：
  - DATA binary_compressed（LZF 压缩）
  - 非标准头部

用法：
  python pcd2ply.py 输入.pcd [输出.ply]
"""

import struct
import sys


def parse_pcd_header(f):
    """解析 PCD 文本头，返回 (fields, sizes, types, counts, points, data_type) 与数据段起始偏移。"""
    header = {}
    while True:
        line = f.readline()
        if not line:
            raise ValueError("PCD 头不完整（未找到 end_header）")
        line = line.decode("ascii", errors="replace").strip()
        if not line or line.startswith("#"):
            continue
        if line == "DATA ascii" or line.startswith("DATA "):
            header["DATA"] = line.split(None, 1)[1]
            break
        parts = line.split(None, 1)
        if len(parts) == 2:
            header[parts[0]] = parts[1]

    fields = header.get("FIELDS", "x y z").split()
    sizes = [int(s) for s in header.get("SIZE", "4 4 4").split()]
    types = header.get("TYPE", "F F F").split()
    counts = [int(c) for c in header.get("COUNT", "1 1 1").split()]
    points = int(header.get("POINTS", header.get("WIDTH", "0")))
    data_type = header.get("DATA", "binary")

    if len(fields) != len(sizes) or len(fields) != len(types) or len(fields) != len(counts):
        raise ValueError("PCD 头字段数量不一致（FIELDS/SIZE/TYPE/COUNT）")
    if any(c != 1 for c in counts):
        raise ValueError(f"暂不支持 COUNT > 1 的字段（counts={counts}）")

    return fields, sizes, types, points, data_type


def ply_type_name(pcd_type, size):
    """把 PCD 类型+大小映射为 PLY property 类型名。"""
    if pcd_type == "F":
        assert size == 4, "float 字段 SIZE 必须为 4"
        return "float"
    if pcd_type == "I":
        return {1: "char", 2: "short", 4: "int"}[size]
    if pcd_type == "U":
        return {1: "uchar", 2: "ushort", 4: "uint"}[size]
    raise ValueError(f"不支持的 PCD 类型: {pcd_type}")


def write_ply(f_out, fields, ply_types, points, data_iter):
    """写 binary_little_endian PLY 头 + 逐点二进制数据。"""
    f_out.write(b"ply\nformat binary_little_endian 1.0\n")
    f_out.write(f"element vertex {points}\n".encode("ascii"))
    for name, ptype in zip(fields, ply_types):
        # PLY 字段名须合法；非法字符替换为下划线
        safe = "".join(ch if ch.isalnum() or ch == "_" else "_" for ch in name)
        if not safe or safe[0].isdigit():
            safe = "_" + safe
        f_out.write(f"property {ptype} {safe}\n".encode("ascii"))
    f_out.write(b"end_header\n")

    fmt_map = {"char": "b", "uchar": "B", "short": "h", "ushort": "H",
               "int": "i", "uint": "I", "float": "f"}
    fmt = "<" + "".join(fmt_map[t] for t in ply_types)
    for values in data_iter:
        f_out.write(struct.pack(fmt, *values))


def main():
    if len(sys.argv) < 2:
        print(__doc__)
        return 1

    src = sys.argv[1]
    dst = sys.argv[2] if len(sys.argv) > 2 else src.rsplit(".", 1)[0] + ".ply"

    with open(src, "rb") as f:
        fields, sizes, types, points, data_type = parse_pcd_header(f)

        if data_type == "binary_compressed":
            print("错误: 不支持 DATA binary_compressed（LZF 压缩）", file=sys.stderr)
            return 1

        ply_types = [ply_type_name(t, s) for t, s in zip(types, sizes)]
        n_fields = len(fields)
        print(f"字段: {fields}  类型: {ply_types}  点数: {points}  DATA: {data_type}")

        with open(dst, "wb") as f_out:
            if data_type == "ascii":
                def ascii_iter():
                    for _ in range(points):
                        line = f.readline()
                        if not line:
                            break
                        yield [float(x) for x in line.split()]
                write_ply(f_out, fields, ply_types, points, ascii_iter())
            else:  # binary
                n_bytes = points * sum(sizes)
                data = f.read(n_bytes)
                if len(data) < n_bytes:
                    raise ValueError(f"数据段不完整: 期望 {n_bytes} 字节，实际 {len(data)}")

                fmt_map = {"char": "b", "uchar": "B", "short": "h", "ushort": "H",
                           "int": "i", "uint": "I", "float": "f"}
                rec_size = sum(sizes)
                fmt = "<" + "".join(fmt_map[t] for t in ply_types)

                def binary_iter():
                    for i in range(points):
                        yield struct.unpack_from(fmt, data, i * rec_size)

                write_ply(f_out, fields, ply_types, points, binary_iter())

    print(f"完成: {dst}（{(points * rec_size if data_type == 'binary' else 0) / 1024 / 1024:.1f} MB 数据）")
    return 0


if __name__ == "__main__":
    sys.exit(main())

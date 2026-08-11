# CloudCompare 点云处理插件项目

基于 CloudCompare（v2.13 源码构建，Qt 5.12.8）开发的点云处理插件集合，
包含**直线统计**与 **PCD 导入**两个插件，以及配套工具与测试。

## 功能特性

### 直线统计（qLineStats，标准插件）

- **多段直线**：拾取 2N 个点确定 N 条线段，各段独立统计
- **容差半径取点**：统计每条线段指定半径内的所有点（点到线段距离 ≤ 半径）
- **统计结果**：x / y / z 的极差（max−min）与平均值、每段命中点数
- **散点图**：横轴为命中点序号，纵轴为 x/y/z 自选分量的值，按线段着色、
  刻度间隔固定 0.5，随参数变化**实时刷新**
- **CSV 导出**：导出全部线段命中点的 x,y,z 坐标（多段时按注释行分段）
- **3D 可视化**：命中点以红色点云高亮，线段以折线显示

### PCD 导入（qPcdIO，IO 插件）

- 直接打开 `.pcd` 文件：支持 `DATA ascii` / `binary` / `binary_compressed`（含 LZF 解压）
- `x/y/z` 导入为坐标，`rgb/rgba` 导入为颜色，其余数值字段（如 `intensity`）导入为标量场
- 大坐标自动 global shift 处理，支持中文路径

## 目录结构

```
├── LineStatsPlugin/          # 直线统计插件（qLineStats）
│   ├── src/                  # 核心算法（纯 C++，无 Qt 依赖）+ Qt 对话框 + CC 插件类
│   └── tests/                # JS/Python 参考实现交叉验证（npm test）
├── PcdIOPlugin/              # PCD 导入插件（qPcdIO）
├── tools/                    # PCD→PLY 转换等辅助工具
└── CloudCompare-portable/    # 便携版运行包（172MB 二进制，不入库）
```

> 核心算法层（`LineStatsCore`）与 UI 解耦，便于移植与单元测试；
> 参考测试用 JS + Python 两套独立实现交叉验证算法正确性（含多段/散点投影/CSV 格式用例）。

## 构建方法（随 CloudCompare 源码构建）

1. 将 `LineStatsPlugin` 复制到 CC 源码 `plugins/core/Standard/qLineStats/`，
   `PcdIOPlugin` 复制到 `plugins/core/IO/qPcdIO/`
2. 在对应 `CMakeLists.txt` 中注册 `add_subdirectory(...)` 并打开对应 `PLUGIN_*` 选项
3. 用 CMake 配置（VS + Qt 5.12.8，源文件 UTF-8 需加 `/utf-8`）并构建 `CloudCompare` 目标
4. 产物 DLL 放入 exe 旁 `plugins/` 目录

## 使用步骤

1. 打开点云（PCD 可直接打开）→ 在 DB 树中选中点云
2. 菜单 **插件 → 直线统计**
3. 在 3D 视图点击点云拾取线段端点（每段 2 个点）
4. 调整容差半径 → 统计表与散点图实时刷新
5. 散点图横轴分量下拉可选 x / y / z
6. 点击「导出 CSV...」保存命中点坐标

## 测试

```bash
cd LineStatsPlugin/tests && npm test
```

JS 与 Python 参考实现各 33 项断言（距离公式/统计/多段/CSV/散点投影），全部通过。

## 环境

- CloudCompare v2.13 源码（E:\work\CloudCompare）
- Qt 5.12.8（msvc2017_64）+ MSVC（v145 工具集）+ Windows SDK
- 构建输出：`build\qCC\Release\CloudCompare.exe`

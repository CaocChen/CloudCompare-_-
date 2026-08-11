# Line Stats —— CloudCompare 直线统计插件

在 3D 视图中用鼠标点击两点画一条**线段**，统计线段周围**容差半径**内所有点的
`x/y/z` 极差（最大值 − 最小值）与平均值，并把命中点的坐标导出为 **CSV** 文件。

兼容 CloudCompare **2.13.x 与 2.14**（插件 API 在两个版本间一致）。

## 功能

- 3D 视图点击两点绘制线段（官方 `ccPickingHub` 拾取机制，与 qMPlane 相同）
- **多段直线**：段数 1-10 可设，每段 2 个点（如 6 个点 = 3 段），各段独立统计
- 容差半径可调（默认 0.5，单位与点云一致），调整后统计**实时刷新**
- 统计项（每段一行）：X/Y/Z 的**极差**与**平均值**、命中点数
- 命中点以**红色点云**加入数据库（"直线命中点 (N)"），每段线段以不同颜色显示
- 一键导出命中点坐标为 CSV（表头 `x,y,z`，多段时每段一个数据块、块间以
  `# 线段 k: (a)->(b), 命中 N 点` 注释行分隔，Excel 可直接打开）
- 线段端点支持手动编辑（端点表格，拾取不可用时的回退）
- **PCD 文件支持**：配套 qPcdIO 插件可直接打开 PCL 的 .pcd 文件
  （DATA ascii / binary / binary_compressed；x/y/z → 坐标，rgb/rgba → 颜色，
  其余数值字段 → 标量场），无需转换工具

## 构建

本插件必须**随 CloudCompare 源码一起构建**（官方插件体系，不支持源码树外独立构建）。

1. 准备 CloudCompare 2.13.x 源码及构建环境（Qt 5.15 + CMake 3.16+ + MSVC 2019/2022 或 MinGW）
2. 把本目录整体复制到 CC 源码树的 `plugins/core/Standard/qLineStats/`
3. CMake 配置时打开插件选项（二选一）：
   - 命令行：`-DPLUGIN_STANDARD_QLINESTATS=ON`
   - cmake-gui：勾选 `PLUGIN_STANDARD_QLINESTATS`
4. 正常构建。成功后插件会出现在 CloudCompare 的 **Plugins** 菜单中（构建目录 `plugins/qLineStats*`）。

> 目录结构说明：`AddPlugin` 宏要求 CMakeLists.txt 所在目录名为 `qLineStats`，
> 且同目录必须存在 `qLineStats.qrc` 与 `info.json`（本目录已按此命名，直接复制即可）。

## 使用

1. 载入一个点云（`.ply` / `.las` / `.bin` 等），在 DB 树中**选中**它
2. 菜单 **Plugins → Line Stats**
3. 在 3D 视图中**点击第一点**（线段起点）、**点击第二点**（线段终点）
   - 两个点都必须点在被分析的**点云实体上**（拾取其他实体上的点会被忽略）
   - 也可以不拾取，直接在对话框里手动输入 A/B 端点坐标
4. 在对话框中调整**容差半径**：半径内的点（距线段 ≤ 半径，含端点外半径范围，即"胶囊体"语义）实时计入统计
5. 红色点云 = 命中点；红色线段 = 用户绘制的线段
6. 点击 **导出 CSV...** 选择保存路径，导出命中点的 x/y/z

### 提示

- 无命中点时统计显示"—"，请调大半径或重新画线
- 点「重新画线」可回到拾取模式重新确定线段
- 对话框关闭后，本次的红色命中点与线段会从数据库中移除

## 算法与坐标说明

- 点到线段距离：向量投影法
  `t = clamp(dot(p−A, B−A) / |B−A|², 0, 1)`，最近点 `q = A + t·(B−A)`，距离 `|p−q|`；
  线段两端点重合时退化为点到点距离（避免除零）。
- 命中条件：`距离 ≤ 半径`（含边界）；负半径按 0 处理。
- 统计：极差 = max − min；平均值 = sum / n（n 为命中点数）。
- **坐标统一**：拾取点返回的是含 global shift 的全局坐标，统计时统一转换到
  点云的局部坐标系；导出的 CSV 坐标为局部坐标（与 CloudCompare 中显示的数值一致）。
- 内存：插件会把选中点云的坐标复制一份（double，约 24 字节/点）用于统计；
  超大点云（千万级以上）注意内存占用，或先用 CloudCompare 裁剪。

## 测试

`tests/` 目录包含核心算法的独立参考实现（JavaScript 与 Python 各一套，
与 C++ 实现公式一致），用于在无 C++ 编译环境的机器上交叉验证算法正确性：

```sh
cd tests
npm test        # 40 项断言：距离公式/容差边界/空集/退化线段/斜线/CSV 格式/负半径
```

## 目录结构

```
qLineStats/
├── CMakeLists.txt        # 插件入口（随 CC 源码构建）
├── info.json             # 插件元数据
├── qLineStats.qrc        # Qt 资源（info.json）
├── src/
│   ├── CMakeLists.txt    # 源文件声明（含 MSVC /utf-8、AUTOMOC）
│   ├── LineStatsCore.h/.cpp   # 核心算法（纯 C++，无 Qt/CC 依赖）
│   ├── LineStatsDlg.h/.cpp    # 统计/导出对话框（Qt Widgets）
│   └── qLineStatsPlugin.h/.cpp# 插件主体（拾取、可视化、会话管理）
└── tests/                # JS/Python 参考实现交叉验证
```

## 已知限制

- 仅支持单个**点云**实体；网格（mesh）请先用
  Tools → Mesh → Sample points 转为点云再使用
- 插件不提供命令行（CLI）接口（本期范围外）
- 需要 3D 视图可用（无 GL 窗口时自动回退为手动输入端点）

## 本机（E:\work\CloudCompare）构建记录

在用户机器上实际构建成功（Release，VS2026 工具集 v145 + Qt 5.12.8 msvc2017_64 +
Windows SDK 10.0.26100.0），过程中对环境做的必要修复：

1. **CMake 生成器**：VS 工具集为 v145（非 v143），配置用
   `-G "Visual Studio 18 2026" -A x64 -T v145`
2. **旧插件 CMake 兼容**：`qStepCADImport`、`qColorimetricSegmenter`、
   `qMasonry/qAutoSeg`、`qMasonry/qManualSeg` 的 `cmake_minimum_required(VERSION 3.0)`
   改为 `3.5`（CMake 4 移除了 <3.5 兼容）
3. **nanoflann 子模块**：zip 源码不含 `libs/qCC_db/extern/CCCoreLib/extern/nanoflann`，
   已按 CCCoreLib v2024.04.10 锁定的 commit `2f54b8eb` 补全（nanoflann.hpp +
   CMakeLists.txt + scripts/*），其 `cmake_minimum_required(VERSION 3.1)` 改为 `3.10`
4. **Qt 5.12.8 与新 MSVC 兼容**：`QtCore/qcompilerdetection.h` 中
   `QT_MAKE_CHECKED_ARRAY_ITERATOR` 宏由 `stdext::make_checked_array_iterator(x, N)`
   改为 `(x)`（该函数在新版 MSVC STL 中移除；Qt 官方 5.15.13+ 采用同样修复）

构建命令（随 CC 源码构建）：

```
cmake -S E:\work\CloudCompare -B E:\work\CloudCompare\build ^
      -G "Visual Studio 18 2026" -A x64 -T v145 ^
      -DCMAKE_PREFIX_PATH=D:\app\Qt\5.12.8\5.12.8\msvc2017_64 ^
      -DPLUGIN_STANDARD_QLINESTATS=ON
cmake --build E:\work\CloudCompare\build --config Release --target CloudCompare
```

产物位置：插件 `build\plugins\core\Standard\qLineStats\Release\QLINESTATS_PLUGIN.dll` 与
`build\plugins\core\IO\qPcdIO\Release\QPCDIO_PLUGIN.dll`，
主程序 `build\qCC\Release\CloudCompare.exe`（Qt/CC 运行库已部署至同目录）。
**插件须置于 exe 旁 `data\plugins\` 目录**（CC 的插件搜索路径之一，已部署，启动验证通过）。

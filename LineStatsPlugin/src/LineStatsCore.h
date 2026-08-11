// LineStatsCore.h
//
// 直线统计插件 —— 核心算法层（纯 C++，零 Qt / CloudCompare 依赖）。
// 负责：点到线段距离、线段容差半径内取点、x/y/z 极差与平均值统计、CSV 导出。
//
// 该层刻意与 UI 解耦，便于独立移植与测试。

#pragma once

#include <string>
#include <vector>

namespace LineStats {

// 三维点（double 精度，坐标单位与点云一致，如米）
struct Point3D
{
	double x = 0.0;
	double y = 0.0;
	double z = 0.0;
};

// 单个坐标轴的统计量
struct AxisStats
{
	double min   = 0.0;   // 最小值
	double max   = 0.0;   // 最大值
	double range = 0.0;   // 极差 = max - min
	double mean  = 0.0;   // 平均值 = sum / n
	bool   valid = false; // 是否有效（至少 1 个命中点时 true）
};

// 直线统计结果
struct LineStatsResult
{
	std::vector<Point3D> hitPoints; // 命中的点（保持输入顺序）
	AxisStats x;                    // X 轴统计
	AxisStats y;                    // Y 轴统计
	AxisStats z;                    // Z 轴统计

	size_t hitCount() const { return hitPoints.size(); }
	bool   isValid()   const { return !hitPoints.empty(); }
};

// 单段统计：一条线段及其独立统计结果
struct SegmentStats
{
	Point3D a;             // 线段起点
	Point3D b;             // 线段终点
	LineStatsResult result; // 该线段容差范围内的点统计
};

// 多段直线统计结果（段与段互不相关，各自独立统计）
struct MultiLineStatsResult
{
	std::vector<SegmentStats> segments; // 每段一条（按输入顺序）

	size_t segmentCount() const { return segments.size(); }
	size_t totalHitCount() const
	{
		size_t n = 0;
		for (const SegmentStats& s : segments)
		{
			n += s.result.hitCount();
		}
		return n;
	}
	bool isValid() const { return !segments.empty(); }
};

// 点到有限线段 [a, b] 的最短距离（向量投影法，无第三方依赖）
//
//  t = clamp( dot(p - a, b - a) / |b - a|^2, 0, 1 )   （a == b 时退化为点 a）
//  return |p - (a + t * (b - a))|
//
// 线段端点等同时，按点到点距离处理，避免除零。
double pointSegmentDistance(const Point3D& p, const Point3D& a, const Point3D& b);

// 计算线段 [a, b] 周围 radius 内所有点的统计量。
//
//  命中条件：pointSegmentDistance(p, a, b) <= radius（含边界）
//  radius 必须 >= 0；points 可为空（返回空结果）。
//
// 返回：命中点列表 + 各轴 min / max / 极差 / 平均值。
LineStatsResult computeLineStats(const std::vector<Point3D>& points,
                                 const Point3D& a,
                                 const Point3D& b,
                                 double radius);

// 将点列表导出为 CSV 文件（UTF-8，表头 "x,y,z"，每行一点）。
// filePath 按 UTF-8 编码解释（Windows 下亦支持中文路径）。
//
// 成功返回 true；失败返回 false，并把错误信息写入 errorMsg（若非空）。
// 数值使用固定小数格式（std::fixed + setprecision(12)，米制坐标下约为亚皮米精度，
// 可读性好且 Excel 可直接打开）。
bool writeCsv(const std::string& filePath,
              const std::vector<Point3D>& points,
              std::string* errorMsg = nullptr);

// 计算多段直线统计：segments 中每对端点 (a,b) 为一段，
// 各段独立取点统计（互不相关）。
// 空 segments 返回空结果；radius < 0 按 0 处理。
MultiLineStatsResult computeMultiLineStats(const std::vector<Point3D>& points,
                                           const std::vector<std::pair<Point3D, Point3D>>& segments,
                                           double radius);

// 多段 CSV 导出：
//  - 仅 1 段时与 writeCsv 完全一致（表头 x,y,z + 数据，无附加行，向后兼容）
//  - 多段时每段一个数据块，块之间以注释行分隔：
//      "# 线段 k: (ax,ay,az)->(bx,by,bz), 命中 N 点"
// 段内无命中点时不输出该段数据块（仅保留注释行）。
bool writeMultiSegmentCsv(const std::string& filePath,
                          const MultiLineStatsResult& result,
                          std::string* errorMsg = nullptr);

// 坐标分量枚举（用于散点图轴选择）
enum class CoordAxis : unsigned char
{
	X = 0, // x 分量
	Y = 1, // y 分量
	Z = 2  // z 分量
};

// 取点在指定坐标轴上的分量值
double componentOf(const Point3D& p, CoordAxis axis);

// 将点集投影为二维散点坐标对：
//   points 中每个点按 xAxis 取第一分量、按 yAxis 取第二分量，
//   输出顺序与输入一致（如 X 轴选 y、Y 轴选 z，即得 y-z 平面散点）。
// 空点集返回空列表。
std::vector<std::pair<double, double>> projectScatter(const std::vector<Point3D>& points,
                                                      CoordAxis xAxis,
                                                      CoordAxis yAxis);

} // namespace LineStats

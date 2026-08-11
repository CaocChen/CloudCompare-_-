// LineStatsCore.cpp
//
// 核心算法实现：点到线段距离、线段容差半径内取点、极差/平均值统计。

#include "LineStatsCore.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>

#ifdef _WIN32
#include <windows.h> // MultiByteToWideChar（仅用于 UTF-8 路径转 UTF-16，保持中文路径支持）
#endif

namespace LineStats {

double pointSegmentDistance(const Point3D& p, const Point3D& a, const Point3D& b)
{
	const double abx = b.x - a.x;
	const double aby = b.y - a.y;
	const double abz = b.z - a.z;

	const double lenSq = abx * abx + aby * aby + abz * abz;

	// 退化线段（a == b）：按点到点距离处理
	if (lenSq <= std::numeric_limits<double>::epsilon())
	{
		const double dx = p.x - a.x;
		const double dy = p.y - a.y;
		const double dz = p.z - a.z;
		return std::sqrt(dx * dx + dy * dy + dz * dz);
	}

	// t = clamp( dot(p - a, b - a) / |b - a|^2, 0, 1 )
	// （手写 clamp：项目按 C++14 编译，std::clamp 为 C++17 特性）
	double t = ((p.x - a.x) * abx + (p.y - a.y) * aby + (p.z - a.z) * abz) / lenSq;
	t = t < 0.0 ? 0.0 : (t > 1.0 ? 1.0 : t);

	// 线段上最近点 q = a + t * (b - a)
	const double qx = a.x + t * abx;
	const double qy = a.y + t * aby;
	const double qz = a.z + t * abz;

	const double dx = p.x - qx;
	const double dy = p.y - qy;
	const double dz = p.z - qz;
	return std::sqrt(dx * dx + dy * dy + dz * dz);
}

LineStatsResult computeLineStats(const std::vector<Point3D>& points,
                                 const Point3D& a,
                                 const Point3D& b,
                                 double radius)
{
	LineStatsResult result;

	// 半径合法性：负半径视为 0（保守行为：仅命中恰好在线上的点）
	const double r = std::max(radius, 0.0);

	// 预分配：平均情况下不会全命中，但避免反复扩容
	result.hitPoints.reserve(points.size());

	for (const Point3D& p : points)
	{
		if (pointSegmentDistance(p, a, b) <= r)
		{
			result.hitPoints.push_back(p);
		}
	}

	if (result.hitPoints.empty())
	{
		return result; // valid 均为 false，min/max/range/mean 保持 0
	}

	// 各轴 min / max / sum 一次遍历完成
	const Point3D& first = result.hitPoints.front();

	double minX = first.x, maxX = first.x, sumX = first.x;
	double minY = first.y, maxY = first.y, sumY = first.y;
	double minZ = first.z, maxZ = first.z, sumZ = first.z;

	for (size_t i = 1; i < result.hitPoints.size(); ++i)
	{
		const Point3D& p = result.hitPoints[i];

		minX = std::min(minX, p.x); maxX = std::max(maxX, p.x); sumX += p.x;
		minY = std::min(minY, p.y); maxY = std::max(maxY, p.y); sumY += p.y;
		minZ = std::min(minZ, p.z); maxZ = std::max(maxZ, p.z); sumZ += p.z;
	}

	const double n = static_cast<double>(result.hitPoints.size());

	result.x.min = minX;   result.x.max = maxX;   result.x.range = maxX - minX;   result.x.mean = sumX / n;   result.x.valid = true;
	result.y.min = minY;   result.y.max = maxY;   result.y.range = maxY - minY;   result.y.mean = sumY / n;   result.y.valid = true;
	result.z.min = minZ;   result.z.max = maxZ;   result.z.range = maxZ - minZ;   result.z.mean = sumZ / n;   result.z.valid = true;

	return result;
}

MultiLineStatsResult computeMultiLineStats(const std::vector<Point3D>& points,
                                           const std::vector<std::pair<Point3D, Point3D>>& segments,
                                           double radius)
{
	MultiLineStatsResult result;
	result.segments.reserve(segments.size());

	for (const auto& seg : segments)
	{
		SegmentStats s;
		s.a = seg.first;
		s.b = seg.second;
		s.result = computeLineStats(points, seg.first, seg.second, radius);
		result.segments.push_back(s);
	}

	return result;
}

namespace
{
	// 按 UTF-8 路径打开输出文件（Windows 下经 UTF-16 转换，支持中文路径）
	std::ofstream openUtf8Path(const std::string& filePath, std::string* errorMsg)
	{
#ifdef _WIN32
		const int wideLen = MultiByteToWideChar(CP_UTF8, 0, filePath.c_str(), -1, nullptr, 0);
		if (wideLen <= 0)
		{
			if (errorMsg)
			{
				*errorMsg = "无法转换文件路径编码: " + filePath;
			}
			return std::ofstream();
		}
		std::wstring widePath(static_cast<size_t>(wideLen - 1), L'\0');
		MultiByteToWideChar(CP_UTF8, 0, filePath.c_str(), -1, &widePath[0], wideLen);
		return std::ofstream(widePath, std::ios::out | std::ios::trunc);
#else
		return std::ofstream(filePath, std::ios::out | std::ios::trunc);
#endif
	}

	// 写固定格式小数流（12 位小数）并输出一个点
	void writePoint(std::ofstream& out, const Point3D& p)
	{
		out << p.x << ',' << p.y << ',' << p.z << '\n';
	}
}

bool writeCsv(const std::string& filePath,
              const std::vector<Point3D>& points,
              std::string* errorMsg)
{
	std::ofstream out = openUtf8Path(filePath, errorMsg);
	if (!out.is_open())
	{
		if (errorMsg && errorMsg->empty())
		{
			*errorMsg = "无法打开文件进行写入: " + filePath;
		}
		return false;
	}

	// 表头
	out << "x,y,z\n";

	// 固定小数格式：米制坐标下 12 位小数约为亚皮米精度，可读性好且 Excel 可直接打开
	out << std::fixed << std::setprecision(12);

	for (const Point3D& p : points)
	{
		writePoint(out, p);
	}

	out.flush();
	if (!out.good())
	{
		if (errorMsg)
		{
			*errorMsg = "写入 CSV 文件时发生错误: " + filePath;
		}
		return false;
	}

	return true;
}

bool writeMultiSegmentCsv(const std::string& filePath,
                          const MultiLineStatsResult& result,
                          std::string* errorMsg)
{
	std::ofstream out = openUtf8Path(filePath, errorMsg);
	if (!out.is_open())
	{
		if (errorMsg && errorMsg->empty())
		{
			*errorMsg = "无法打开文件进行写入: " + filePath;
		}
		return false;
	}

	// 表头
	out << "x,y,z\n";

	// 固定小数格式
	out << std::fixed << std::setprecision(12);

	const size_t nSegments = result.segments.size();

	for (size_t k = 0; k < nSegments; ++k)
	{
		const SegmentStats& s = result.segments[k];

		// 多段时在每段数据块前输出分隔注释行（单段保持与 writeCsv 完全一致）
		if (nSegments > 1)
		{
			out << "# 线段 " << (k + 1) << ": (" << s.a.x << ',' << s.a.y << ',' << s.a.z
			    << ")->(" << s.b.x << ',' << s.b.y << ',' << s.b.z
			    << "), 命中 " << s.result.hitCount() << " 点\n";
		}

		for (const Point3D& p : s.result.hitPoints)
		{
			writePoint(out, p);
		}
	}

	out.flush();
	if (!out.good())
	{
		if (errorMsg)
		{
			*errorMsg = "写入 CSV 文件时发生错误: " + filePath;
		}
		return false;
	}

	return true;
}

double componentOf(const Point3D& p, CoordAxis axis)
{
	switch (axis)
	{
	case CoordAxis::X: return p.x;
	case CoordAxis::Y: return p.y;
	case CoordAxis::Z: return p.z;
	}
	return p.x; // 不可达（枚举完整）
}

std::vector<std::pair<double, double>> projectScatter(const std::vector<Point3D>& points,
                                                      CoordAxis xAxis,
                                                      CoordAxis yAxis)
{
	std::vector<std::pair<double, double>> out;
	out.reserve(points.size());
	for (const Point3D& p : points)
	{
		out.emplace_back(componentOf(p, xAxis), componentOf(p, yAxis));
	}
	return out;
}

} // namespace LineStats

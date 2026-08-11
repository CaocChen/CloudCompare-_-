// qPcdIO.h
//
// PCD 点云读取插件（CloudCompare IO 插件，兼容 CC 2.13.x / 2.14）。
// 直接读取 PCL 的 .pcd 文件（无需 PCL 库），支持：
//   - DATA ascii / binary / binary_compressed（LZF 解压）
//   - 字段类型 F(float32/64) / I(int8/16/32) / U(uint8/16/32)
//   - x/y/z → 坐标；rgb/rgba → 颜色；其余数值字段 → 标量场（SF）

#pragma once

#include <ccIOPluginInterface.h>

//! PCD 读取插件
class qPcdIOPlugin : public QObject, public ccIOPluginInterface
{
	Q_OBJECT
	Q_INTERFACES( ccPluginInterface ccIOPluginInterface )

	Q_PLUGIN_METADATA(IID "cccorp.cloudcompare.plugin.qPcdIO" FILE "../info.json")

public:
	explicit qPcdIOPlugin(QObject* parent = nullptr);

	// inherited from ccIOPluginInterface
	FilterList getFilters() override;
};

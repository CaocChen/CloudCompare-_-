// qLineStatsPlugin.h
//
// 直线统计插件（CloudCompare 标准插件，兼容 CC 2.13.x / 2.14）
//
// 功能：用户在 3D 视图中点击 2N 个点（N 段直线，每段 2 点），
// 统计每段线段周围容差半径内所有点的 x/y/z 极差与平均值，
// 并将全部线段的命中点坐标导出为一份 CSV。
//
// 拾取交互采用官方推荐的 ccPickingHub + ccPickingListener 机制
// （与官方 qMPlane 插件相同）。

#pragma once

// Qt
#include <QObject>

// CC
#include "ccPickingListener.h"
#include "ccStdPluginInterface.h"

// Local
#include "LineStatsCore.h"

#include <vector>

class QAction;
class ccGenericPointCloud;
class ccPointCloud;
class ccPolyline;
class LineStatsDlg;

//! 直线统计插件（支持多段直线）
class qLineStatsPlugin : public QObject, public ccStdPluginInterface, public ccPickingListener
{
	Q_OBJECT
	Q_INTERFACES(ccPluginInterface ccStdPluginInterface)
	Q_PLUGIN_METADATA(IID "cccorp.cloudcompare.plugin.qLineStats" FILE "../info.json")

public:
	explicit qLineStatsPlugin(QObject* parent = nullptr);
	~qLineStatsPlugin() override;

	// ---- 继承 ccStdPluginInterface ----
	QList<QAction*> getActions() override;
	void onNewSelection(const ccHObject::Container& selectedEntities) override;

	// ---- 继承 ccPickingListener ----
	void onItemPicked(const ccPickingListener::PickedItem& item) override;

protected:
	//! 菜单动作：开始一次新的直线统计会话
	void doAction();
	//! 进入拾取模式（等待用户在 3D 视图中点击 2N 个点）
	void startPicking();
	//! 退出拾取模式
	void stopPicking();
	//! 清理本次会话状态与可视化对象
	void resetSession();
	//! 清空 3D 视图中的命中点云与全部线段
	void clearVisuals();
	//! 根据统计结果刷新 3D 可视化（每段一条彩色线段 + 红色命中点云）
	void updateVisuals(const LineStats::MultiLineStatsResult& result, bool lineDefined);
	//! 对话框关闭时的清理
	void onDlgClosed();

protected:
	QAction* m_action = nullptr;
	LineStatsDlg* m_dlg = nullptr;

	// 源点云（被分析的云）与其 global shift（拾取点需转回局部坐标参与统计）
	ccGenericPointCloud* m_sourceCloud = nullptr;
	CCVector3d m_globalShift;
	std::vector<LineStats::Point3D> m_points; // 源点云坐标副本（局部坐标系，double）

	// 拾取状态
	std::vector<LineStats::Point3D> m_pickedPoints; // 已拾取的点（2N 个）
	int m_pickTarget = 2;                           // 目标点数 = 段数 × 2

	// 3D 可视化对象（挂载在 DB 中）
	ccPointCloud* m_hitCloud = nullptr;       // 命中点（红色）
	std::vector<ccPolyline*> m_segments;      // 每段一条线段（按段循环配色）
};

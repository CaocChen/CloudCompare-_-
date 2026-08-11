// LineStatsDlg.h
//
// 直线统计插件 —— Qt 结果对话框（支持多段直线）。
// 职责：段数设置、每段端点编辑（表格）、容差半径输入、
// 多段统计结果表格（x/y/z 极差/平均值 + 命中点数）、
// 散点图（内嵌于统计表下方：横轴分量 x/y/z 自选，纵轴为该分量值，按线段着色，
// 命中点变化时实时刷新）、多段 CSV 导出、重新画线。
//
// 对话框持有点云坐标副本，端点/段数/半径变化时立即重算并发出
// statsUpdated 信号（插件据此同步 3D 视图中的可视化）。

#pragma once

#include <QDialog>

#include <utility>
#include <vector>

#include "LineStatsCore.h"

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTableWidget;
class ScatterPlotWidget;

class LineStatsDlg : public QDialog
{
	Q_OBJECT

public:
	explicit LineStatsDlg(QWidget* parent = nullptr);

	// ---- 由插件注入的数据 ----
	void setCloudPoints(const std::vector<LineStats::Point3D>& points);
	// 回填各段端点（拾取完成后由插件调用；每对 (a,b) 为一段）
	void setSegmentEndpoints(const std::vector<std::pair<LineStats::Point3D, LineStats::Point3D>>& segments);

	// ---- 当前参数 ----
	// 从端点表格读取全部线段端点（每对一段）
	std::vector<std::pair<LineStats::Point3D, LineStats::Point3D>> endpoints() const;
	int segmentCount() const;
	double radius() const;
	const LineStats::MultiLineStatsResult& lastResult() const { return m_lastResult; }

	//! 设置画线步骤提示（醒目显示，用于拾取引导：点第一点/点第二点等）
	void setPrompt(const QString& msg);
	//! 重置线段已定义状态（新会话 / 重新画线时调用，防止旧线段复现）
	void resetLineState();

signals:
	// 统计结果变化（端点/段数/半径/点云变更后重算），插件据此刷新 3D 可视化。
	// lineDefined: 线段端点是否已确定（拾取回填或手动编辑过端点）
	void statsUpdated(const LineStats::MultiLineStatsResult& result, bool lineDefined);
	// 用户点击「重新画线」，插件应重新进入 GL 拾取模式
	void redrawRequested();

private slots:
	void onSegmentCountChanged(int count);
	void onEndpointCellChanged(int row, int column);
	void onRadiusChanged(double);
	void onScatterAxisChanged();
	void onExport();
	void onRedraw();

private:
	void rebuildEndpointTable(int segmentCount);
	void onParamsChanged();
	void refreshStatsTable();
	void refreshScatterPlot();
	void setStatus(const QString& msg);

	std::vector<LineStats::Point3D> m_points;
	LineStats::MultiLineStatsResult m_lastResult;
	bool m_lineEdited = false;   // 端点是否已被用户编辑过（拾取回填或手动输入）
	bool m_rebuilding = false;   // 端点表格重建/回填中（屏蔽 cellChanged 递归）

	QDoubleSpinBox* m_radiusSpin = nullptr;
	QSpinBox*       m_segmentSpin = nullptr;
	QLabel*         m_stepLabel = nullptr;   // 画线步骤提示（加粗醒目）
	QTableWidget*   m_endpointTable = nullptr; // 段×6：A_x A_y A_z B_x B_y B_z（可编辑）
	QTableWidget*   m_statsTable = nullptr;    // 段×7：X极差 X均值 Y极差 Y均值 Z极差 Z均值 命中点数
	QComboBox*      m_axisCombo = nullptr;     // 散点图横轴分量（0=x 1=y 2=z）
	ScatterPlotWidget* m_scatterPlot = nullptr; // 散点图（内嵌，分布模式）
	QLabel*         m_countLabel = nullptr;
	QLabel*         m_statusLabel = nullptr;
	QPushButton*    m_exportBtn = nullptr;
	QPushButton*    m_redrawBtn = nullptr;
};

// ScatterPlotWidget.h
//
// 轻量自绘散点图控件（零第三方依赖）：
//  - 自适应数据范围，绘制坐标轴、刻度、网格与散点
//  - 支持每点独立颜色（用于多线段命中点按段着色）
//  - 空数据显示提示文案
//
// 纯 QWidget 子类（无 Q_OBJECT，无需 moc）。

#pragma once

#include <QColor>
#include <QPointF>
#include <QString>
#include <QVector>
#include <QWidget>

class ScatterPlotWidget : public QWidget
{
public:
	explicit ScatterPlotWidget(QWidget* parent = nullptr);

	//! 二维散点模式：points 与 colors 等长；colors 可为空则统一使用主题色
	void setData(const QVector<QPointF>& points, const QVector<QColor>& colors = QVector<QColor>());

	//! 分布模式（一维值分布，横轴为单个坐标分量）：
	//!  values 为每个命中点在该分量上的值（与 colors 等长，按线段着色），
	//!  groupOf 为每点所属组（线段）号（从 0 起，同段点连续传入），
	//!  axisLabel 为横轴分量名（x / y / z）。
	//!  点按组分布在横向分组列上并带轻微抖动，避免完全重叠。
	void setDistributionData(const QVector<double>& values,
	                         const QVector<QColor>& colors,
	                         const QVector<int>& groupOf,
	                         const QString& axisLabel);

	//! 设置坐标轴标签（如 "x (m)"）
	void setAxisLabels(const QString& xLabel, const QString& yLabel);

	QSize sizeHint() const override;

protected:
	void paintEvent(QPaintEvent* e) override;

private:
	void paintDistribution(QPainter& painter, const QRectF& plotRect);

	QVector<QPointF> m_points;
	QVector<QColor>  m_colors;
	QString          m_xLabel;
	QString          m_yLabel;
	// 分布模式数据
	bool             m_distMode = false;
	QVector<double>  m_values;
	QVector<int>     m_groupOf;
	QString          m_axisLabel;
};

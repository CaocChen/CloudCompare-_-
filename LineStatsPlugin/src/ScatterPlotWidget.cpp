// ScatterPlotWidget.cpp
//
// 自绘散点图实现：
//  - 绘制区域留边距（左侧容纳 y 刻度，底部容纳 x 刻度与标签）
//  - 数据范围自适应；范围退化（min == max）时自动扩展 ±0.5 或 ±max 的 10%
//  - 5 等分网格 + 刻度值（g 格式最多 6 位有效数字）
//  - 散点半径 2.5px；按段着色（颜色数组与点数组等长时逐点取色）

#include "ScatterPlotWidget.h"

#include <QPainter>
#include <QPainterPath>
#include <cmath>

namespace
{
constexpr int kMarginLeft  = 56; // y 轴刻度宽度
constexpr int kMarginRight = 12;
constexpr int kMarginTop   = 12;
constexpr int kMarginBottom = 34; // x 轴刻度 + 轴标签
constexpr int kGridSteps   = 5;   // 网格分段数
}

ScatterPlotWidget::ScatterPlotWidget(QWidget* parent)
	: QWidget(parent)
{
	setMinimumSize(240, 180);
}

void ScatterPlotWidget::setData(const QVector<QPointF>& points, const QVector<QColor>& colors)
{
	m_distMode = false;
	m_points = points;
	m_colors = colors;
	update();
}

void ScatterPlotWidget::setDistributionData(const QVector<double>& values,
                                            const QVector<QColor>& colors,
                                            const QVector<int>& groupOf,
                                            const QString& axisLabel)
{
	m_distMode = true;
	m_values = values;
	m_colors = colors;
	m_groupOf = groupOf;
	m_axisLabel = axisLabel;
	update();
}

void ScatterPlotWidget::setAxisLabels(const QString& xLabel, const QString& yLabel)
{
	m_xLabel = xLabel;
	m_yLabel = yLabel;
	update();
}

QSize ScatterPlotWidget::sizeHint() const
{
	return QSize(340, 260);
}

void ScatterPlotWidget::paintEvent(QPaintEvent* /*e*/)
{
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing, true);

	const QRectF plotRect(kMarginLeft, kMarginTop,
	                      width() - kMarginLeft - kMarginRight,
	                      height() - kMarginTop - kMarginBottom);

	// 背景
	painter.fillRect(rect(), QColor(255, 255, 255));

	if (m_distMode)
	{
		paintDistribution(painter, plotRect);
		return;
	}

	if (m_points.isEmpty())
	{
		painter.setPen(QColor(120, 120, 120));
		painter.drawText(plotRect, Qt::AlignCenter, QStringLiteral("无命中点，暂无可绘制的散点"));
		// 仍画出坐标轴框，保持控件外观稳定
		painter.setPen(QColor(60, 60, 60));
		painter.drawRect(plotRect);
		return;
	}

	// ---- 数据范围（自适应，含 5% 内边距） ----
	double minX = m_points.first().x(), maxX = minX;
	double minY = m_points.first().y(), maxY = minY;
	for (const QPointF& p : m_points)
	{
		minX = std::min(minX, p.x());
		maxX = std::max(maxX, p.x());
		minY = std::min(minY, p.y());
		maxY = std::max(maxY, p.y());
	}

	auto fixDegenerate = [](double& lo, double& hi)
	{
		if (hi - lo < 1e-12)
		{
			const double pad = (std::fabs(hi) > 1e-12) ? std::fabs(hi) * 0.1 : 0.5;
			lo -= pad;
			hi += pad;
		}
	};
	fixDegenerate(minX, maxX);
	fixDegenerate(minY, maxY);

	const double padX = (maxX - minX) * 0.05;
	const double padY = (maxY - minY) * 0.05;
	minX -= padX;
	maxX += padX;
	minY -= padY;
	maxY += padY;

	auto toPlotX = [&](double v) { return plotRect.left() + (v - minX) / (maxX - minX) * plotRect.width(); };
	auto toPlotY = [&](double v) { return plotRect.bottom() - (v - minY) / (maxY - minY) * plotRect.height(); };

	// ---- 网格 + 刻度 ----
	QFont font = painter.font();
	font.setPointSizeF(std::max(7.5, font.pointSizeF() - 1.0));
	painter.setFont(font);

	painter.setPen(QColor(220, 220, 220));
	for (int i = 0; i <= kGridSteps; ++i)
	{
		const double fx = static_cast<double>(i) / kGridSteps;
		const double fy = static_cast<double>(i) / kGridSteps;

		// 垂直网格线
		const double gx = toPlotX(minX + fx * (maxX - minX));
		painter.drawLine(QPointF(gx, plotRect.top()), QPointF(gx, plotRect.bottom()));
		// 水平网格线
		const double gy = toPlotY(minY + fy * (maxY - minY));
		painter.drawLine(QPointF(plotRect.left(), gy), QPointF(plotRect.right(), gy));

		// 刻度值
		painter.setPen(QColor(70, 70, 70));
		painter.drawText(QRectF(plotRect.left() - kMarginLeft + 2, gy - 8, kMarginLeft - 6, 16),
		                 Qt::AlignRight | Qt::AlignVCenter,
		                 QString::number(minY + fy * (maxY - minY), 'g', 6));
		painter.drawText(QRectF(gx - 40, plotRect.bottom() + 2, 80, 14),
		                 Qt::AlignHCenter | Qt::AlignTop,
		                 QString::number(minX + fx * (maxX - minX), 'g', 6));
		painter.setPen(QColor(220, 220, 220));
	}

	// ---- 坐标轴框 ----
	painter.setPen(QColor(60, 60, 60));
	painter.drawRect(plotRect);

	// ---- 轴标签 ----
	painter.setPen(QColor(30, 30, 30));
	if (!m_xLabel.isEmpty())
	{
		painter.drawText(QRectF(plotRect.left(), plotRect.bottom() + 14, plotRect.width(), 16),
		                 Qt::AlignHCenter | Qt::AlignTop, m_xLabel);
	}
	if (!m_yLabel.isEmpty())
	{
		painter.save();
		painter.translate(8, plotRect.center().y());
		painter.rotate(-90);
		painter.drawText(QRectF(-60, -8, 120, 16), Qt::AlignCenter, m_yLabel);
		painter.restore();
	}

	// ---- 散点 ----
	const QColor defaultColor(31, 119, 180); // matplotlib 蓝
	const bool perPointColors = (m_colors.size() == m_points.size());
	for (int i = 0; i < m_points.size(); ++i)
	{
		const QPointF& p = m_points[i];
		const QColor&  c = perPointColors ? m_colors[i] : defaultColor;
		painter.setPen(Qt::NoPen);
		painter.setBrush(c);
		painter.drawEllipse(QPointF(toPlotX(p.x()), toPlotY(p.y())), 2.5, 2.5);
	}
}

void ScatterPlotWidget::paintDistribution(QPainter& painter, const QRectF& plotRect)
{
	if (m_values.isEmpty())
	{
		painter.setPen(QColor(120, 120, 120));
		painter.drawText(plotRect, Qt::AlignCenter, QStringLiteral("无命中点，暂无可绘制的分布"));
		painter.setPen(QColor(60, 60, 60));
		painter.drawRect(plotRect);
		return;
	}

	const int n = m_values.size(); // 命中点总数

	// ---- 纵轴：固定刻度间隔 0.5 ----
	// 刻度范围 = floor(min/0.5)*0.5 ~ ceil(max/0.5)*0.5，绘图范围再各扩半步长留白
	const double kStep = 0.5;
	double minV = m_values.first(), maxV = minV;
	for (double v : m_values)
	{
		minV = std::min(minV, v);
		maxV = std::max(maxV, v);
	}
	const double tickStart = std::floor(minV / kStep) * kStep;
	const double tickEnd   = std::ceil(maxV / kStep) * kStep;
	const double plotMin = tickStart - kStep;
	const double plotMax = tickEnd + kStep;

	// 横轴：命中点序号 1..n（首尾留 2% 边距，散点不贴边）
	auto toX = [&](int idx) { return plotRect.left() + (idx - 1) / double(n) * plotRect.width(); };
	auto toY = [&](double v) { return plotRect.bottom() - (v - plotMin) / (plotMax - plotMin) * plotRect.height(); };

	// ---- 网格 + 刻度（横轴为序号，纵轴固定步长 0.5） ----
	QFont font = painter.font();
	font.setPointSizeF(std::max(7.5, font.pointSizeF() - 1.0));
	painter.setFont(font);

	// 刻度数量保护：数据范围极大时（如坐标上万），0.5 间隔会产生数千条网格线，
	// 此时仅按步长绘制其中至多 ~40 条（步长仍为 0.5 的整数倍），标签间隔均匀
	const int tickCount = static_cast<int>((tickEnd - tickStart) / kStep + 0.5) + 1;
	const int stride = std::max(1, (tickCount - 1) / 39);

	painter.setPen(QColor(220, 220, 220));
	for (int k = 0; k < tickCount; k += stride)
	{
		const double v = tickStart + k * kStep;
		const double gy = toY(v);
		painter.drawLine(QPointF(plotRect.left(), gy), QPointF(plotRect.right(), gy));
		painter.setPen(QColor(70, 70, 70));
		painter.drawText(QRectF(plotRect.left() - kMarginLeft + 2, gy - 8, kMarginLeft - 6, 16),
		                 Qt::AlignRight | Qt::AlignVCenter,
		                 QString::number(v, 'f', 1));
		painter.setPen(QColor(220, 220, 220));
	}

	// 横轴序号刻度（1, ..., n 均匀取 kGridSteps+1 个整数刻度）
	painter.setPen(QColor(220, 220, 220));
	for (int i = 0; i <= kGridSteps; ++i)
	{
		const double fx = static_cast<double>(i) / kGridSteps;
		const int idx = 1 + static_cast<int>(std::lround(fx * (n - 1)));
		const double gx = toX(idx);
		painter.drawLine(QPointF(gx, plotRect.top()), QPointF(gx, plotRect.bottom()));
		painter.setPen(QColor(70, 70, 70));
		painter.drawText(QRectF(gx - 40, plotRect.bottom() + 2, 80, 14),
		                 Qt::AlignHCenter | Qt::AlignTop, QString::number(idx));
		painter.setPen(QColor(220, 220, 220));
	}

	// ---- 坐标轴框 ----
	painter.setPen(QColor(60, 60, 60));
	painter.drawRect(plotRect);

	// ---- 段分界线（相邻点组号变化处）与段号标注 ----
	const bool hasGroups = (m_groupOf.size() == m_values.size());
	painter.setPen(QColor(150, 150, 150));
	for (int i = 1; i < n; ++i)
	{
		if (hasGroups && m_groupOf[i] != m_groupOf[i - 1])
		{
			const double bx = (toX(i) + toX(i + 1)) / 2.0;
			painter.drawLine(QPointF(bx, plotRect.top()), QPointF(bx, plotRect.bottom()));
			painter.setPen(QColor(70, 70, 70));
			painter.drawText(QRectF(bx - 30, plotRect.top() - 2, 60, 14),
			                 Qt::AlignHCenter | Qt::AlignBottom,
			                 QStringLiteral("段%1|段%2").arg(m_groupOf[i - 1] + 1).arg(m_groupOf[i] + 1));
			painter.setPen(QColor(150, 150, 150));
		}
	}

	// ---- 轴标签（横轴：命中点序号；纵轴：所选分量值） ----
	painter.setPen(QColor(30, 30, 30));
	{
		const QString xText = QStringLiteral("命中点序号（共 %1 个点）").arg(n);
		painter.drawText(QRectF(plotRect.left(), plotRect.bottom() + 16, plotRect.width(), 16),
		                 Qt::AlignHCenter | Qt::AlignTop, xText);
	}
	if (!m_axisLabel.isEmpty())
	{
		painter.save();
		painter.translate(8, plotRect.center().y());
		painter.rotate(-90);
		painter.drawText(QRectF(-60, -8, 120, 16), Qt::AlignCenter, m_axisLabel + QStringLiteral(" 值"));
		painter.restore();
	}

	// ---- 散点：横坐标 = 命中点序号（1..n），纵坐标 = 该分量值 ----
	const QColor defaultColor(31, 119, 180);
	const bool perPointColors = (m_colors.size() == m_values.size());
	for (int i = 0; i < n; ++i)
	{
		const QColor& c = perPointColors ? m_colors[i] : defaultColor;
		painter.setPen(Qt::NoPen);
		painter.setBrush(c);
		painter.drawEllipse(QPointF(toX(i + 1), toY(m_values[i])), 2.5, 2.5);
	}
}

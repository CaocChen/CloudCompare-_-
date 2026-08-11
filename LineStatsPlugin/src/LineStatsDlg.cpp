// LineStatsDlg.cpp
//
// 直线统计对话框实现（支持多段直线：每段两个端点，独立统计，一份 CSV 导出）。

#include "LineStatsDlg.h"

#include "ScatterPlotWidget.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

#include <initializer_list>

namespace
{
	// 端点表格列定义
	constexpr int ENDPOINT_COLS = 6; // A_x A_y A_z B_x B_y B_z

	QString coordText(double v)
	{
		return QString::number(v, 'f', 6);
	}

	double coordValue(const QString& text)
	{
		bool ok = false;
		double v = text.toDouble(&ok);
		return ok ? v : 0.0;
	}

	// 散点按线段着色（段数上限 10，超出循环取色）
	const QColor& segmentColor(size_t index)
	{
		static const QColor kColors[] = {
			QColor(31, 119, 180),  // 蓝
			QColor(214, 39, 40),   // 红
			QColor(44, 160, 44),   // 绿
			QColor(148, 103, 189), // 紫
			QColor(255, 127, 14),  // 橙
			QColor(140, 86, 75),   // 棕
			QColor(227, 119, 194), // 粉
			QColor(188, 189, 34),  // 黄绿
			QColor(23, 190, 207),  // 青
			QColor(255, 187, 120), // 浅橙
		};
		return kColors[index % (sizeof(kColors) / sizeof(kColors[0]))];
	}

	QString axisName(int index)
	{
		switch (index)
		{
		case 0:  return QStringLiteral("x");
		case 1:  return QStringLiteral("y");
		default: return QStringLiteral("z");
		}
	}
}

// ------------------------------------------------------------------
// 构造与布局
// ------------------------------------------------------------------

LineStatsDlg::LineStatsDlg(QWidget* parent)
	: QDialog(parent)
{
	setWindowTitle(QStringLiteral("直线统计"));
	setMinimumWidth(640);

	// 内容包入滚动区：小分辨率/高缩放（如 125%）下窗口底部可能超出屏幕，
	// 滚动区保证全部内容（含散点图）始终可访问
	auto* scrollArea = new QScrollArea(this);
	scrollArea->setWidgetResizable(true);
	scrollArea->setFrameShape(QFrame::NoFrame);
	auto* content = new QWidget;
	auto* mainLayout = new QVBoxLayout(content);

	// ---- 画线步骤提示（醒目） ----
	m_stepLabel = new QLabel(this);
	m_stepLabel->setWordWrap(true);
	{
		QFont stepFont = m_stepLabel->font();
		stepFont.setBold(true);
		stepFont.setPointSize(stepFont.pointSize() + 1);
		m_stepLabel->setFont(stepFont);
	}
	m_stepLabel->setStyleSheet(QStringLiteral("color: #c00000;"));
	mainLayout->addWidget(m_stepLabel);

	// ---- 参数区 ----
	auto* paramBox = new QGroupBox(QStringLiteral("参数"), this);
	auto* form = new QFormLayout(paramBox);

	m_radiusSpin = new QDoubleSpinBox(paramBox);
	m_radiusSpin->setDecimals(6);
	m_radiusSpin->setRange(0.0, 1.0e9);
	m_radiusSpin->setValue(0.5);
	m_radiusSpin->setSingleStep(0.1);
	form->addRow(QStringLiteral("容差半径（与点云同单位）:"), m_radiusSpin);

	m_segmentSpin = new QSpinBox(paramBox);
	m_segmentSpin->setRange(1, 10);
	m_segmentSpin->setValue(1);
	form->addRow(QStringLiteral("直线段数（每段 2 个点）:"), m_segmentSpin);

	mainLayout->addWidget(paramBox);

	// ---- 端点表格（每段一行，可编辑） ----
	m_endpointTable = new QTableWidget(1, ENDPOINT_COLS, this);
	m_endpointTable->setHorizontalHeaderLabels({
		QStringLiteral("A_x"), QStringLiteral("A_y"), QStringLiteral("A_z"),
		QStringLiteral("B_x"), QStringLiteral("B_y"), QStringLiteral("B_z")});
	m_endpointTable->setVerticalHeaderLabels({QStringLiteral("线段 1")});
	m_endpointTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
	m_endpointTable->setMinimumHeight(90);
	mainLayout->addWidget(m_endpointTable);

	// ---- 统计结果表（每段一行） ----
	m_statsTable = new QTableWidget(1, 7, this);
	m_statsTable->setHorizontalHeaderLabels({
		QStringLiteral("X 极差"), QStringLiteral("X 均值"),
		QStringLiteral("Y 极差"), QStringLiteral("Y 均值"),
		QStringLiteral("Z 极差"), QStringLiteral("Z 均值"),
		QStringLiteral("命中点数")});
	m_statsTable->setVerticalHeaderLabels({QStringLiteral("线段 1")});
	m_statsTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
	m_statsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
	m_statsTable->setSelectionMode(QAbstractItemView::NoSelection);
	m_statsTable->setMinimumHeight(90);
	mainLayout->addWidget(m_statsTable);

	m_countLabel = new QLabel(this);
	mainLayout->addWidget(m_countLabel);

	// ---- 散点图（内嵌于统计表下方：横轴分量 x/y/z 自选，纵轴为该分量值） ----
	auto* scatterBox = new QGroupBox(QStringLiteral("散点图（横轴分量自选，纵轴为对应值，按线段着色）"), this);
	auto* scatterLayout = new QVBoxLayout(scatterBox);
	{
		auto* axisRow = new QHBoxLayout;
		axisRow->addWidget(new QLabel(QStringLiteral("横轴分量:"), scatterBox));
		m_axisCombo = new QComboBox(scatterBox);
		m_axisCombo->addItems({QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("z")});
		m_axisCombo->setCurrentIndex(0); // 默认 x
		axisRow->addWidget(m_axisCombo);
		axisRow->addStretch(1);
		scatterLayout->addLayout(axisRow);
	}
	m_scatterPlot = new ScatterPlotWidget(scatterBox);
	m_scatterPlot->setMinimumHeight(220);
	scatterLayout->addWidget(m_scatterPlot);
	mainLayout->addWidget(scatterBox);

	// ---- 按钮区 ----
	auto* btnRow = new QHBoxLayout;
	m_redrawBtn = new QPushButton(QStringLiteral("重新画线"), this);
	m_exportBtn = new QPushButton(QStringLiteral("导出 CSV..."), this);
	m_exportBtn->setDefault(true);
	btnRow->addWidget(m_redrawBtn);
	btnRow->addStretch(1);
	btnRow->addWidget(m_exportBtn);
	mainLayout->addLayout(btnRow);

	m_statusLabel = new QLabel(this);
	m_statusLabel->setWordWrap(true);
	mainLayout->addWidget(m_statusLabel);

	// ---- 信号连接 ----
	connect(m_radiusSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &LineStatsDlg::onRadiusChanged);
	connect(m_segmentSpin, qOverload<int>(&QSpinBox::valueChanged), this, &LineStatsDlg::onSegmentCountChanged);
	connect(m_endpointTable, &QTableWidget::cellChanged, this, &LineStatsDlg::onEndpointCellChanged);
	connect(m_axisCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, &LineStatsDlg::onScatterAxisChanged);
	connect(m_exportBtn, &QPushButton::clicked, this, &LineStatsDlg::onExport);
	connect(m_redrawBtn, &QPushButton::clicked, this, &LineStatsDlg::onRedraw);

	// 初始状态：线段未定义，统计为空，提示由 onParamsChanged 设置
	rebuildEndpointTable(1);
	onParamsChanged();

	// 滚动区接入对话框
	scrollArea->setWidget(content);
	auto* outerLayout = new QVBoxLayout(this);
	outerLayout->setContentsMargins(0, 0, 0, 0);
	outerLayout->addWidget(scrollArea);
	resize(720, 600);
}

// ------------------------------------------------------------------
// 数据注入
// ------------------------------------------------------------------

void LineStatsDlg::setCloudPoints(const std::vector<LineStats::Point3D>& points)
{
	m_points = points;
	m_lineEdited = false; // 新会话：端点尚未定义，不绘制可视化
	onParamsChanged();
}

void LineStatsDlg::setSegmentEndpoints(
	const std::vector<std::pair<LineStats::Point3D, LineStats::Point3D>>& segments)
{
	m_lineEdited = true;

	// 段数可能与拾取数量不同（拾取完成后对话框段数尚未同步时），先对齐
	// （blockSignals 避免触发段数变化重算，统一走末尾一次 onParamsChanged）
	if (m_segmentSpin->value() != static_cast<int>(segments.size()))
	{
		QSignalBlocker segBlocker(m_segmentSpin);
		m_segmentSpin->setValue(static_cast<int>(segments.size()));
		rebuildEndpointTable(static_cast<int>(segments.size()));
	}

	// 回填端点表格（blockSignals 屏蔽 cellChanged 触发重算，统一走一次 onParamsChanged）
	m_rebuilding = true;
	for (int row = 0; row < m_endpointTable->rowCount(); ++row)
	{
		if (row >= static_cast<int>(segments.size()))
		{
			break;
		}
		const LineStats::Point3D& a = segments[row].first;
		const LineStats::Point3D& b = segments[row].second;
		m_endpointTable->item(row, 0)->setText(coordText(a.x));
		m_endpointTable->item(row, 1)->setText(coordText(a.y));
		m_endpointTable->item(row, 2)->setText(coordText(a.z));
		m_endpointTable->item(row, 3)->setText(coordText(b.x));
		m_endpointTable->item(row, 4)->setText(coordText(b.y));
		m_endpointTable->item(row, 5)->setText(coordText(b.z));
	}
	m_rebuilding = false;

	onParamsChanged();
}

// ------------------------------------------------------------------
// 参数读取
// ------------------------------------------------------------------

std::vector<std::pair<LineStats::Point3D, LineStats::Point3D>> LineStatsDlg::endpoints() const
{
	std::vector<std::pair<LineStats::Point3D, LineStats::Point3D>> segs;
	const int rows = m_endpointTable->rowCount();
	segs.reserve(static_cast<size_t>(rows));
	for (int r = 0; r < rows; ++r)
	{
		LineStats::Point3D a, b;
		if (m_endpointTable->item(r, 0)) a.x = coordValue(m_endpointTable->item(r, 0)->text());
		if (m_endpointTable->item(r, 1)) a.y = coordValue(m_endpointTable->item(r, 1)->text());
		if (m_endpointTable->item(r, 2)) a.z = coordValue(m_endpointTable->item(r, 2)->text());
		if (m_endpointTable->item(r, 3)) b.x = coordValue(m_endpointTable->item(r, 3)->text());
		if (m_endpointTable->item(r, 4)) b.y = coordValue(m_endpointTable->item(r, 4)->text());
		if (m_endpointTable->item(r, 5)) b.z = coordValue(m_endpointTable->item(r, 5)->text());
		segs.emplace_back(a, b);
	}
	return segs;
}

int LineStatsDlg::segmentCount() const
{
	return m_endpointTable->rowCount();
}

double LineStatsDlg::radius() const
{
	return m_radiusSpin->value();
}

// ------------------------------------------------------------------
// 槽：段数 / 端点编辑
// ------------------------------------------------------------------

void LineStatsDlg::onSegmentCountChanged(int count)
{
	rebuildEndpointTable(count);
	onParamsChanged();
}

void LineStatsDlg::onEndpointCellChanged(int, int)
{
	if (m_rebuilding)
	{
		return; // 程序回填中，忽略
	}
	m_lineEdited = true;
	onParamsChanged();
}

void LineStatsDlg::onRadiusChanged(double)
{
	onParamsChanged();
}

void LineStatsDlg::rebuildEndpointTable(int count)
{
	m_rebuilding = true;

	// 段数减少时丢弃多余行；增加时补零行
	const int oldRows = m_endpointTable->rowCount();
	m_endpointTable->setRowCount(count);

	QStringList rowHeaders;
	for (int r = 0; r < count; ++r)
	{
		rowHeaders << QStringLiteral("线段 %1").arg(r + 1);
		for (int c = 0; c < ENDPOINT_COLS; ++c)
		{
			if (r >= oldRows || !m_endpointTable->item(r, c))
			{
				auto* item = new QTableWidgetItem(QStringLiteral("0"));
				m_endpointTable->setItem(r, c, item);
			}
		}
	}
	m_endpointTable->setVerticalHeaderLabels(rowHeaders);

	m_statsTable->setRowCount(count);
	m_statsTable->setVerticalHeaderLabels(rowHeaders);

	m_rebuilding = false;
}

// ------------------------------------------------------------------
// 重算与显示
// ------------------------------------------------------------------

void LineStatsDlg::onParamsChanged()
{
	// 线段未定义（未拾取/未编辑）时不产生统计，
	// 避免用旧会话端点对新点云算出误导性结果
	if (m_lineEdited)
	{
		m_lastResult = LineStats::computeMultiLineStats(m_points, endpoints(), radius());
	}
	else
	{
		m_lastResult = LineStats::MultiLineStatsResult{};
	}

	refreshStatsTable();
	refreshScatterPlot(); // 命中点每次变化实时刷新散点图

	// 状态提示与当前阶段保持一致
	if (!m_lineEdited)
	{
		setStatus(QStringLiteral("请先在 3D 视图中点击点云上的两点确定线段，或手动编辑端点坐标。"));
	}
	else if (m_lastResult.totalHitCount() == 0)
	{
		setStatus(QStringLiteral("所有线段容差范围内均没有点。请调整容差半径或重新画线。"));
	}
	else
	{
		setStatus(QStringLiteral("统计完成。可点击「导出 CSV...」保存全部线段的命中点坐标。"));
	}

	emit statsUpdated(m_lastResult, m_lineEdited);
}

void LineStatsDlg::refreshStatsTable()
{
	const int rows = m_statsTable->rowCount();
	for (int r = 0; r < rows; ++r)
	{
		const LineStats::SegmentStats* seg = nullptr;
		if (r < static_cast<int>(m_lastResult.segments.size()))
		{
			seg = &m_lastResult.segments[r];
		}

		QString values[7];
		if (seg && seg->result.isValid())
		{
			values[0] = coordText(seg->result.x.range);
			values[1] = coordText(seg->result.x.mean);
			values[2] = coordText(seg->result.y.range);
			values[3] = coordText(seg->result.y.mean);
			values[4] = coordText(seg->result.z.range);
			values[5] = coordText(seg->result.z.mean);
			values[6] = QString::number(static_cast<qlonglong>(seg->result.hitCount()));
		}
		else
		{
			for (int c = 0; c < 7; ++c)
			{
				values[c] = QStringLiteral("—");
			}
		}

		for (int c = 0; c < 7; ++c)
		{
			auto* item = m_statsTable->item(r, c);
			if (!item)
			{
				item = new QTableWidgetItem;
				m_statsTable->setItem(r, c, item);
			}
			item->setText(values[c]);
		}
	}

	m_countLabel->setText(QStringLiteral("总命中点数: %1 / 总点数: %2")
	                          .arg(static_cast<qlonglong>(m_lastResult.totalHitCount()))
	                          .arg(static_cast<qlonglong>(m_points.size())));
}

void LineStatsDlg::refreshScatterPlot()
{
	// 按当前横轴分量，将全部线段命中点的分量值绘制为分布图（按线段着色、分列）
	const int axisIdx = m_axisCombo->currentIndex();
	const auto axis = static_cast<LineStats::CoordAxis>(axisIdx);

	QVector<double> values;
	QVector<QColor> colors;
	QVector<int>    groups;

	const size_t nSegs = m_lastResult.segments.size();
	for (size_t k = 0; k < nSegs; ++k)
	{
		const std::vector<LineStats::Point3D>& hit = m_lastResult.segments[k].result.hitPoints;
		const QColor& c = segmentColor(k);
		for (const LineStats::Point3D& p : hit)
		{
			values.append(LineStats::componentOf(p, axis));
			colors.append(c);
			groups.append(static_cast<int>(k));
		}
	}

	m_scatterPlot->setDistributionData(values, colors, groups, axisName(axisIdx));
}

void LineStatsDlg::onScatterAxisChanged()
{
	// 仅重新投影绘图，不触发统计重算
	refreshScatterPlot();
}

void LineStatsDlg::setPrompt(const QString& msg)
{
	// 画线步骤提示：醒目加粗展示在对话框顶部
	m_stepLabel->setText(msg);
}

void LineStatsDlg::resetLineState()
{
	m_lineEdited = false;
	onParamsChanged(); // 同步置空结果/刷新表格/发信号（线段未定义 = 无结果）
}

// ------------------------------------------------------------------
// 槽：导出 CSV
// ------------------------------------------------------------------

void LineStatsDlg::onExport()
{
	if (!m_lastResult.isValid() || m_lastResult.totalHitCount() == 0)
	{
		QMessageBox::warning(this, QStringLiteral("导出 CSV"),
		                     QStringLiteral("没有可导出的命中点（总命中点数为 0）。"));
		return;
	}

	const QString path = QFileDialog::getSaveFileName(
		this,
		QStringLiteral("导出直线上所有点的 x,y,z"),
		QStringLiteral("直线点坐标.csv"),
		QStringLiteral("CSV 文件 (*.csv);;所有文件 (*)"));

	if (path.isEmpty())
	{
		return;
	}

	std::string errorMsg;
	if (!LineStats::writeMultiSegmentCsv(path.toStdString(), m_lastResult, &errorMsg))
	{
		QMessageBox::critical(this, QStringLiteral("导出 CSV"),
		                      QStringLiteral("导出失败:\n%1").arg(QString::fromStdString(errorMsg)));
		return;
	}

	QMessageBox::information(this, QStringLiteral("导出 CSV"),
	                         QStringLiteral("已导出 %1 个点的坐标到:\n%2")
	                             .arg(static_cast<qlonglong>(m_lastResult.totalHitCount()))
	                             .arg(path));
}

void LineStatsDlg::onRedraw()
{
	emit redrawRequested();
}

void LineStatsDlg::setStatus(const QString& msg)
{
	m_statusLabel->setText(msg);
}

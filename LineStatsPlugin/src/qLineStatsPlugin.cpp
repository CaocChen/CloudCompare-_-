// qLineStatsPlugin.cpp
//
// 直线统计插件实现（支持多段直线：2N 个点构成 N 段）。

#include "qLineStatsPlugin.h"

// Qt
#include <QAction>
#include <QDialog>
#include <QMainWindow> // getMainWindow() 返回 QMainWindow*，需完整类型以转换为 QWidget*

// CC
#include "ccColorTypes.h"
#include "ccGenericPointCloud.h"
#include "ccHObjectCaster.h"
#include "ccMainAppInterface.h"
#include "ccPickingHub.h"
#include "ccPointCloud.h"
#include "ccPolyline.h"

// Local
#include "LineStatsDlg.h"

namespace
{
	// 线段循环配色（红/绿/蓝/黄/品红/青/橙/灰）
	const ccColor::Rgb* SegmentPalette[] = {
		&ccColor::redRGB,
		&ccColor::greenRGB,
		&ccColor::blueRGB,
		&ccColor::yellowRGB,
		&ccColor::magentaRGB,
		&ccColor::cyanRGB,
		&ccColor::orangeRGB,
		&ccColor::darkGreyRGB,
	};
	constexpr int SegmentPaletteSize = 8;
}

qLineStatsPlugin::qLineStatsPlugin(QObject* parent)
	: QObject(parent)
	, ccStdPluginInterface(":/CC/plugin/qLineStatsPlugin/info.json")
{
}

qLineStatsPlugin::~qLineStatsPlugin()
{
	// 注意：插件卸载时 m_app 可能已失效，此处只退订拾取，不触碰 DB
	stopPicking();
}

QList<QAction*> qLineStatsPlugin::getActions()
{
	if (!m_action)
	{
		m_action = new QAction(getName(), this);
		m_action->setIcon(getIcon());
		m_action->setToolTip(QStringLiteral("绘制一条或多条直线并统计直线内点的极差/平均值，导出点坐标 CSV"));
		connect(m_action, &QAction::triggered, this, &qLineStatsPlugin::doAction);
	}

	return {m_action};
}

void qLineStatsPlugin::onNewSelection(const ccHObject::Container& selectedEntities)
{
	if (!m_action)
	{
		return;
	}

	// 仅当选中了至少一个点云时启用
	bool enabled = !selectedEntities.empty();
	if (enabled)
	{
		enabled = (ccHObjectCaster::ToGenericPointCloud(selectedEntities.front()) != nullptr);
	}

	m_action->setEnabled(enabled);
}

// ------------------------------------------------------------------
// 会话管理
// ------------------------------------------------------------------

void qLineStatsPlugin::doAction()
{
	if (!m_app)
	{
		return;
	}

	const ccHObject::Container& selected = m_app->getSelectedEntities();
	if (selected.empty())
	{
		m_app->dispToConsole(QStringLiteral("直线统计: 请先选择一个点云"), ccMainAppInterface::ERR_CONSOLE_MESSAGE);
		return;
	}

	ccGenericPointCloud* cloud = ccHObjectCaster::ToGenericPointCloud(selected.front());
	if (!cloud)
	{
		m_app->dispToConsole(QStringLiteral("直线统计: 当前选中实体不是点云"), ccMainAppInterface::ERR_CONSOLE_MESSAGE);
		return;
	}

	// 开始新会话（清掉上一次的可视化与拾取状态）
	resetSession();

	m_sourceCloud = cloud;
	m_globalShift = cloud->getGlobalShift();

	// 复制点云坐标（局部坐标系，double 精度）
	const unsigned pointCount = cloud->size();
	m_points.clear();
	m_points.reserve(pointCount);
	for (unsigned i = 0; i < pointCount; ++i)
	{
		const CCVector3* P = cloud->getPoint(i);
		m_points.push_back({static_cast<double>(P->x),
		                    static_cast<double>(P->y),
		                    static_cast<double>(P->z)});
	}

	m_app->dispToConsole(QStringLiteral("直线统计: 已载入 %1 个点，请在 3D 视图中点击点云上的点确定线段")
	                         .arg(pointCount));

	// 对话框（懒创建，一次创建多次复用）
	if (!m_dlg)
	{
		m_dlg = new LineStatsDlg(m_app->getMainWindow());
		connect(m_dlg, &LineStatsDlg::statsUpdated, this, &qLineStatsPlugin::updateVisuals);
		connect(m_dlg, &LineStatsDlg::redrawRequested, this, &qLineStatsPlugin::startPicking);
		connect(m_dlg, &QDialog::finished, this, &qLineStatsPlugin::onDlgClosed);
	}

	m_dlg->setCloudPoints(m_points);
	m_dlg->show();
	m_dlg->raise();
	m_dlg->activateWindow();

	startPicking();
}

void qLineStatsPlugin::resetSession()
{
	stopPicking();
	clearVisuals();

	m_points.clear();
	m_sourceCloud = nullptr;
	m_globalShift = CCVector3d(0, 0, 0);
	m_pickedPoints.clear();
	m_pickTarget = 2;

	// 防御性清理：对话框若已存在，同步作废其线段状态
	if (m_dlg)
	{
		m_dlg->resetLineState();
	}
}

void qLineStatsPlugin::onDlgClosed()
{
	resetSession();
}

// ------------------------------------------------------------------
// 拾取交互（ccPickingListener）
// ------------------------------------------------------------------

void qLineStatsPlugin::startPicking()
{
	stopPicking(); // 防重复注册

	m_pickedPoints.clear();
	m_pickTarget = (m_dlg ? m_dlg->segmentCount() : 1) * 2; // 段数 × 2

	if (m_dlg)
	{
		m_dlg->resetLineState(); // 重新画线：旧线段状态作废，避免调整半径时旧线复现
	}
	clearVisuals(); // 立即清掉旧线段与旧命中点，等待重新拾取

	if (m_app && m_app->pickingHub())
	{
		m_app->pickingHub()->addListener(this, true, true);
		if (m_dlg)
		{
			m_dlg->setPrompt(QStringLiteral("请在 3D 视图中点击点云上的第 1 段起点（共需 %1 个点，须点击在被分析的云上）")
			                     .arg(m_pickTarget));
		}
	}
	else
	{
		if (m_dlg)
		{
			m_dlg->setPrompt(QStringLiteral("3D 拾取不可用：请直接在下方端点表格中编辑坐标"));
		}
		if (m_app)
		{
			m_app->dispToConsole(QStringLiteral("直线统计: 无法启用 3D 拾取（pickingHub 不可用），请手动输入端点坐标"),
			                     ccMainAppInterface::WRN_CONSOLE_MESSAGE);
		}
	}
}

void qLineStatsPlugin::stopPicking()
{
	if (m_app && m_app->pickingHub())
	{
		m_app->pickingHub()->removeListener(this);
	}
}

void qLineStatsPlugin::onItemPicked(const ccPickingListener::PickedItem& item)
{
	if (!m_dlg)
	{
		return;
	}

	// 点击到空白处（未命中任何实体）→ 明确提示，让用户知道要点击点云上的点
	if (!item.entity)
	{
		m_dlg->setPrompt(QStringLiteral("未拾取到点：请在点云上直接点击（可先放大视图，或增大点尺寸便于点击）"));
		if (m_app)
		{
			m_app->dispToConsole(QStringLiteral("直线统计: 未拾取到实体，请在点云上点击"),
			                     ccMainAppInterface::WRN_CONSOLE_MESSAGE);
		}
		return;
	}

	// 拾取到实体中心（非真实点）时提示并忽略
	if (item.entityCenter)
	{
		m_dlg->setPrompt(QStringLiteral("请点击点云上的具体点（当前拾取到的是实体中心）"));
		return;
	}

	// 只接受被分析云上的点（避免与其他云的 global shift 混淆）
	if (item.entity != m_sourceCloud)
	{
		if (m_app)
		{
			m_app->dispToConsole(QStringLiteral("直线统计: 请在目标点云上拾取点（已忽略其他实体上的点）"),
			                     ccMainAppInterface::WRN_CONSOLE_MESSAGE);
		}
		return;
	}

	// 拾取点 P3D 是全局坐标（已含 global shift），转回局部坐标与点云数据一致
	const LineStats::Point3D p{
		static_cast<double>(item.P3D.x) - m_globalShift.x,
		static_cast<double>(item.P3D.y) - m_globalShift.y,
		static_cast<double>(item.P3D.z) - m_globalShift.z};

	m_pickedPoints.push_back(p);

	const int idx = static_cast<int>(m_pickedPoints.size()); // 已拾取点数
	const int total = m_pickTarget;
	const int segIdx = (idx - 1) / 2 + 1;    // 当前线段序号（1 起）
	const int pointInSeg = (idx - 1) % 2 + 1; // 段内第几点（1 或 2）

	if (idx >= total)
	{
		// 全部拾取完成：两两配对为线段，写入对话框（内部重算并发出 statsUpdated）
		stopPicking();

		std::vector<std::pair<LineStats::Point3D, LineStats::Point3D>> segments;
		segments.reserve(static_cast<size_t>(total / 2));
		for (int i = 0; i + 1 < idx; i += 2)
		{
			segments.emplace_back(m_pickedPoints[i], m_pickedPoints[i + 1]);
		}
		m_dlg->setSegmentEndpoints(segments);

		if (m_app)
		{
			m_app->dispToConsole(QStringLiteral("直线统计: 全部 %1 段已确定（共 %2 点），统计完成（可调整容差半径实时刷新）")
			                         .arg(total / 2)
			                         .arg(total));
		}
		return;
	}

	// 尚未拾取完：给出下一步提示
	if (pointInSeg == 1)
	{
		m_dlg->setPrompt(QStringLiteral("已拾取第 %1 段起点 (%2, %3, %4)，请点击第 %1 段终点（第 %5/%6 点）")
		                     .arg(segIdx)
		                     .arg(p.x, 0, 'f', 6)
		                     .arg(p.y, 0, 'f', 6)
		                     .arg(p.z, 0, 'f', 6)
		                     .arg(idx + 1)
		                     .arg(total));
	}
	else
	{
		m_dlg->setPrompt(QStringLiteral("第 %1 段完成（已拾取 %2/%3 点），请点击第 %4 段起点")
		                     .arg(segIdx)
		                     .arg(idx)
		                     .arg(total)
		                     .arg(segIdx + 1));
	}
}

// ------------------------------------------------------------------
// 3D 可视化
// ------------------------------------------------------------------

void qLineStatsPlugin::clearVisuals()
{
	if (!m_app)
	{
		m_hitCloud = nullptr;
		m_segments.clear();
		return;
	}

	if (m_hitCloud)
	{
		m_app->removeFromDB(m_hitCloud, true); // autoDelete
		m_hitCloud = nullptr;
	}

	for (ccPolyline* seg : m_segments)
	{
		if (seg)
		{
			// 顶点云已作为 child 挂在线段下，随线段一起删除
			m_app->removeFromDB(seg, true);
		}
	}
	m_segments.clear();
}

void qLineStatsPlugin::updateVisuals(const LineStats::MultiLineStatsResult& result, bool lineDefined)
{
	if (!m_app)
	{
		return;
	}

	clearVisuals();

	// 端点尚未确定（从未拾取/编辑）时不绘制任何可视化，
	// 避免画出 (0,0,0)-(0,0,0) 退化线段或原点的误导性命中云
	if (!lineDefined)
	{
		return;
	}

	// ---- 线段（每段一条，循环配色） ----
	const std::vector<std::pair<LineStats::Point3D, LineStats::Point3D>> segs =
		m_dlg ? m_dlg->endpoints() : std::vector<std::pair<LineStats::Point3D, LineStats::Point3D>>();

	for (size_t i = 0; i < segs.size(); ++i)
	{
		const LineStats::Point3D& a = segs[i].first;
		const LineStats::Point3D& b = segs[i].second;

		auto* verts = new ccPointCloud(QStringLiteral("线段 %1 端点").arg(static_cast<qlonglong>(i + 1)));
		verts->setGlobalShift(m_globalShift);
		verts->reserve(2);
		verts->addPoint(CCVector3(static_cast<PointCoordinateType>(a.x),
		                          static_cast<PointCoordinateType>(a.y),
		                          static_cast<PointCoordinateType>(a.z)));
		verts->addPoint(CCVector3(static_cast<PointCoordinateType>(b.x),
		                          static_cast<PointCoordinateType>(b.y),
		                          static_cast<PointCoordinateType>(b.z)));

		auto* segment = new ccPolyline(verts);
		segment->addChild(verts); // 顶点云归线段管理（随线段删除）
		segment->setClosed(false);
		segment->setVisible(true);
		segment->setWidth(2);
		segment->setColor(*SegmentPalette[i % SegmentPaletteSize]);
		segment->setGlobalShift(m_globalShift);

		m_segments.push_back(segment);
		m_app->addToDB(segment);
	}

	// ---- 命中点（红色新点云，全部线段合并） ----
	const size_t totalHits = result.totalHitCount();
	if (totalHits > 0)
	{
		auto* hits = new ccPointCloud(QStringLiteral("直线命中点 (%1)").arg(static_cast<qlonglong>(totalHits)));
		hits->setGlobalShift(m_globalShift);
		hits->reserve(static_cast<unsigned>(totalHits));
		for (const LineStats::SegmentStats& s : result.segments)
		{
			for (const LineStats::Point3D& p : s.result.hitPoints)
			{
				hits->addPoint(CCVector3(static_cast<PointCoordinateType>(p.x),
				                         static_cast<PointCoordinateType>(p.y),
				                         static_cast<PointCoordinateType>(p.z)));
			}
		}
		hits->setColor(ccColor::red);
		hits->setVisible(true);
		hits->showColors(true);

		m_hitCloud = hits;
		m_app->addToDB(hits);
	}

	m_app->refreshAll();
}

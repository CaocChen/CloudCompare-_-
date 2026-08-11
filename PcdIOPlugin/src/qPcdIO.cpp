// qPcdIO.cpp
//
// PCD 点云读取插件实现。

#include "qPcdIO.h"

// Qt
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStringList>
#include <QTextStream>

// CC
#include "ccGlobalShiftManager.h"
#include "ccPointCloud.h"
#include "ccScalarField.h"

// std
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

// ==================================================================
// LZF 解压（liblzf 算法，BSD 许可；PCL binary_compressed 使用）
// ==================================================================

static unsigned int lzfDecompress(const void* inData, unsigned int inLen,
                                  void* outData, unsigned int outLen)
{
	const unsigned char* ip = static_cast<const unsigned char*>(inData);
	unsigned char* op = static_cast<unsigned char*>(outData);
	const unsigned char* inEnd = ip + inLen;
	unsigned char* outEnd = op + outLen;

	while (ip < inEnd)
	{
		unsigned int ctrl = *ip++;

		if (ctrl < 32)
		{
			// 字面量运行：复制 ctrl+1 字节
			ctrl++;
			if (ctrl > static_cast<unsigned int>(inEnd - ip) ||
			    ctrl > static_cast<unsigned int>(outEnd - op))
			{
				break;
			}
			std::memcpy(op, ip, ctrl);
			op += ctrl;
			ip += ctrl;
		}
		else
		{
			// 反向引用：len = (ctrl>>5) + 2 (+7 扩展)，ref 由 13 位偏移决定
			unsigned int len = ctrl >> 5;
			if (ip >= inEnd)
			{
				break;
			}
			unsigned char* ref = op - static_cast<int>((ctrl & 0x1f) << 8) - 1;
			ref -= *ip++;
			if (len == 7)
			{
				len += *ip++;
				if (len > static_cast<unsigned int>(inEnd - ip))
				{
					break;
				}
			}
			len += 2;
			if (ref < static_cast<unsigned char*>(outData) ||
			    len > static_cast<unsigned int>(outEnd - op))
			{
				break;
			}
			// 允许重叠复制（源与目标可能重叠）
			do
			{
				*op++ = *ref++;
			}
			while (--len);
		}
	}

	return static_cast<unsigned int>(op - static_cast<unsigned char*>(outData));
}

// ==================================================================
// PCD 解析
// ==================================================================

namespace
{
	struct PcdField
	{
		QString name;   // 字段名（小写）
		char type;      // 'F' / 'I' / 'U'
		int size;       // 字节数（1/2/4/8）
		int count;      // 每点元素数（通常 1）
	};

	struct PcdHeader
	{
		std::vector<PcdField> fields;
		int points = 0;
		QString dataType;    // ascii / binary / binary_compressed
		qint64 dataOffset = 0; // 数据段起始偏移
	};

	// 解析 PCD 文本头；失败返回 false
	bool parsePcdHeader(QFile& file, PcdHeader& header)
	{
		QStringList fieldsList, sizesList, typesList, countsList;

		while (true)
		{
			if (file.atEnd())
			{
				return false; // 未找到 DATA 行
			}
			QByteArray line = file.readLine();
			if (line.isEmpty())
			{
				continue;
			}
			// 去掉行尾 \r\n
			while (!line.isEmpty() && (line.endsWith('\n') || line.endsWith('\r')))
			{
				line.chop(1);
			}
			if (line.startsWith('#'))
			{
				continue;
			}

			const QString text = QString::fromLatin1(line);
			const QString key = text.section(' ', 0, 0).toUpper();
			const QString value = text.section(' ', 1).trimmed();

			if (key == QStringLiteral("FIELDS"))
			{
				fieldsList = value.split(' ', QString::SkipEmptyParts);
			}
			else if (key == QStringLiteral("SIZE"))
			{
				sizesList = value.split(' ', QString::SkipEmptyParts);
			}
			else if (key == QStringLiteral("TYPE"))
			{
				typesList = value.split(' ', QString::SkipEmptyParts);
			}
			else if (key == QStringLiteral("COUNT"))
			{
				countsList = value.split(' ', QString::SkipEmptyParts);
			}
			else if (key == QStringLiteral("POINTS"))
			{
				header.points = value.toInt();
			}
			else if (key == QStringLiteral("WIDTH") && header.points == 0)
			{
				header.points = value.toInt();
			}
			else if (key == QStringLiteral("DATA"))
			{
				header.dataType = value.toLower();
				header.dataOffset = file.pos();
				break;
			}
		}

		if (header.points <= 0 || fieldsList.isEmpty())
		{
			return false;
		}

		const int n = fieldsList.size();
		if (sizesList.size() != n || typesList.size() != n || countsList.size() != n)
		{
			return false;
		}

		header.fields.reserve(static_cast<size_t>(n));
		for (int i = 0; i < n; ++i)
		{
			PcdField f;
			f.name = fieldsList[i].toLower();
			f.type = typesList[i].size() > 0 ? typesList[i].at(0).toLatin1() : 'F';
			f.size = sizesList[i].toInt();
			f.count = countsList[i].toInt();
			if (f.size <= 0 || f.count <= 0 || f.count > 4)
			{
				return false;
			}
			header.fields.push_back(f);
		}

		return true;
	}

	// 从字节指针读取一个数值（按 PCD 类型/大小），返回 double
	bool readNumeric(const char* p, const PcdField& f, double& out)
	{
		switch (f.type)
		{
		case 'F':
			if (f.size == 4)
			{
				float v;
				std::memcpy(&v, p, 4);
				out = v;
				return true;
			}
			if (f.size == 8)
			{
				double v;
				std::memcpy(&v, p, 8);
				out = v;
				return true;
			}
			break;
		case 'I':
			if (f.size == 1) { out = *reinterpret_cast<const std::int8_t*>(p); return true; }
			if (f.size == 2) { std::int16_t v; std::memcpy(&v, p, 2); out = v; return true; }
			if (f.size == 4) { std::int32_t v; std::memcpy(&v, p, 4); out = v; return true; }
			break;
		case 'U':
			if (f.size == 1) { out = *reinterpret_cast<const std::uint8_t*>(p); return true; }
			if (f.size == 2) { std::uint16_t v; std::memcpy(&v, p, 2); out = v; return true; }
			if (f.size == 4) { std::uint32_t v; std::memcpy(&v, p, 4); out = v; return true; }
			break;
		default:
			break;
		}
		return false;
	}

	// PCD 打包 rgb（uint32: 0x00RRGGBB 或 0xRRGGBBAA）→ RGBA
	ccColor::Rgba unpackPackedRgb(std::uint32_t packed)
	{
		ccColor::Rgba c;
		c.r = static_cast<ColorCompType>((packed >> 16) & 0xFF);
		c.g = static_cast<ColorCompType>((packed >> 8) & 0xFF);
		c.b = static_cast<ColorCompType>(packed & 0xFF);
		c.a = ccColor::MAX;
		return c;
	}

	// 从 ascii 行解析出 double
	double asciiValue(const QString& token)
	{
		bool ok = false;
		double v = token.toDouble(&ok);
		return ok ? v : 0.0;
	}
}

// ==================================================================
// PcdFilter
// ==================================================================

class PcdFilter : public FileIOFilter
{
public:
	PcdFilter()
		: FileIOFilter({QStringLiteral("PCD point cloud"),
		                DEFAULT_PRIORITY,
		                {QStringLiteral("pcd")},
		                QStringLiteral("pcd"),
		                {QStringLiteral("PCD point cloud (*.pcd)")},
		                {},
		                FileIOFilter::Import})
	{
	}

	CC_FILE_ERROR loadFile(const QString& filename, ccHObject& container,
	                       LoadParameters& parameters) override
	{
		Q_UNUSED(parameters);

		QFile file(filename);
		if (!file.open(QIODevice::ReadOnly))
		{
			return CC_FERR_READING;
		}

		PcdHeader header;
		if (!parsePcdHeader(file, header))
		{
			return CC_FERR_MALFORMED_FILE;
		}

		// 定位 x/y/z 列（必须）与 rgb/rgba 列（可选），其余数值字段 → 标量场
		int xIdx = -1, yIdx = -1, zIdx = -1;
		int rgbIdx = -1, rgbaIdx = -1;
		std::vector<int> sfIndexes;
		std::vector<QString> sfNames;

		const size_t nFields = header.fields.size();
		for (size_t i = 0; i < nFields; ++i)
		{
			const PcdField& f = header.fields[i];
			if (f.name == QStringLiteral("x"))
			{
				xIdx = static_cast<int>(i);
			}
			else if (f.name == QStringLiteral("y"))
			{
				yIdx = static_cast<int>(i);
			}
			else if (f.name == QStringLiteral("z"))
			{
				zIdx = static_cast<int>(i);
			}
			else if (f.name == QStringLiteral("rgb") && f.type == 'U' && f.size == 4)
			{
				rgbIdx = static_cast<int>(i);
			}
			else if (f.name == QStringLiteral("rgba") && f.type == 'U' && f.size == 4)
			{
				rgbaIdx = static_cast<int>(i);
			}
			else
			{
				sfIndexes.push_back(static_cast<int>(i));
				sfNames.push_back(f.name);
			}
		}
		if (xIdx < 0 || yIdx < 0 || zIdx < 0)
		{
			return CC_FERR_MALFORMED_FILE;
		}

		const int n = header.points;
		const bool hasColor = (rgbIdx >= 0 || rgbaIdx >= 0);

		// ---- 读取数据 ----
		std::vector<char> binaryData;             // binary：整段读入（字段交错）
		std::vector<std::vector<char>> fieldData; // binary_compressed：每字段解压后缓冲

		if (header.dataType == QStringLiteral("binary"))
		{
			qint64 recSize = 0;
			for (const PcdField& f : header.fields)
			{
				recSize += static_cast<qint64>(f.size) * f.count;
			}
			const qint64 total = recSize * n;
			binaryData.resize(static_cast<size_t>(total));
			if (file.read(binaryData.data(), total) != total)
			{
				return CC_FERR_READING;
			}
		}
		else if (header.dataType == QStringLiteral("binary_compressed"))
		{
			fieldData.resize(nFields);
			for (size_t i = 0; i < nFields; ++i)
			{
				std::uint32_t cSize = 0, uSize = 0;
				if (file.read(reinterpret_cast<char*>(&cSize), 4) != 4 ||
				    file.read(reinterpret_cast<char*>(&uSize), 4) != 4)
				{
					return CC_FERR_MALFORMED_FILE;
				}
				std::vector<char> compressed(static_cast<size_t>(cSize));
				if (file.read(compressed.data(), cSize) != static_cast<qint64>(cSize))
				{
					return CC_FERR_READING;
				}
				std::vector<char>& out = fieldData[i];
				out.resize(uSize);
				const unsigned int done = lzfDecompress(compressed.data(), cSize, out.data(), uSize);
				if (done != uSize)
				{
					return CC_FERR_MALFORMED_FILE;
				}
			}
		}
		else if (header.dataType != QStringLiteral("ascii"))
		{
			return CC_FERR_MALFORMED_FILE;
		}

		// 字段偏移表（binary 模式，字段交错记录）
		std::vector<int> fieldOffsets(nFields, 0);
		int recSize = 0;
		if (header.dataType == QStringLiteral("binary"))
		{
			for (size_t i = 0; i < nFields; ++i)
			{
				fieldOffsets[i] = recSize;
				recSize += header.fields[i].size * header.fields[i].count;
			}
		}

		// ---- 字段值访问器：给定点号与列号返回 double ----
		auto fetchField = [&](int i, int fieldIdx, double& out) -> bool
		{
			const size_t ni = static_cast<size_t>(i);
			const PcdField& f = header.fields[fieldIdx];
			if (header.dataType == QStringLiteral("binary"))
			{
				return readNumeric(binaryData.data() + ni * static_cast<size_t>(recSize) +
				                       static_cast<size_t>(fieldOffsets[fieldIdx]),
				                   f, out);
			}
			if (header.dataType == QStringLiteral("binary_compressed"))
			{
				return readNumeric(fieldData[fieldIdx].data() + ni * static_cast<size_t>(f.size * f.count), f, out);
			}
			return false; // ascii 单独处理
		};

		// ---- 第一遍：计算 bbox（用于 global shift 判断） ----
		double minX = 0, minY = 0, minZ = 0, maxX = 0, maxY = 0, maxZ = 0;
		bool firstPoint = true;
		double maxAbs = 0.0;

		if (header.dataType == QStringLiteral("ascii"))
		{
			file.seek(header.dataOffset);
			QTextStream in(&file);
			while (!in.atEnd())
			{
				const QString line = in.readLine();
				if (line.trimmed().isEmpty())
				{
					continue;
				}
				const QStringList parts = line.split(QRegularExpression(QStringLiteral("\\s+")), QString::SkipEmptyParts);
				if (parts.size() < static_cast<int>(nFields))
				{
					continue;
				}
				const double x = asciiValue(parts[xIdx]);
				const double y = asciiValue(parts[yIdx]);
				const double z = asciiValue(parts[zIdx]);
				if (firstPoint)
				{
					minX = maxX = x; minY = maxY = y; minZ = maxZ = z;
					firstPoint = false;
				}
				else
				{
					if (x < minX) minX = x; if (x > maxX) maxX = x;
					if (y < minY) minY = y; if (y > maxY) maxY = y;
					if (z < minZ) minZ = z; if (z > maxZ) maxZ = z;
				}
			}
			if (firstPoint)
			{
				return CC_FERR_MALFORMED_FILE; // 无有效数据行
			}
		}
		else
		{
			for (int i = 0; i < n; ++i)
			{
				double x, y, z;
				if (!fetchField(i, xIdx, x) || !fetchField(i, yIdx, y) || !fetchField(i, zIdx, z))
				{
					return CC_FERR_MALFORMED_FILE;
				}
				if (firstPoint)
				{
					minX = maxX = x; minY = maxY = y; minZ = maxZ = z;
					firstPoint = false;
				}
				else
				{
					if (x < minX) minX = x; if (x > maxX) maxX = x;
					if (y < minY) minY = y; if (y > maxY) maxY = y;
					if (z < minZ) minZ = z; if (z > maxZ) maxZ = z;
				}
			}
		}

		// ---- global shift（大坐标保护） ----
		CCVector3d shift(0, 0, 0);
		if (!firstPoint)
		{
			maxAbs = std::max(std::max(std::max(std::abs(minX), std::abs(maxX)),
			                           std::max(std::abs(minY), std::abs(maxY))),
			                  std::max(std::abs(minZ), std::abs(maxZ)));
			if (maxAbs > 1.0e4)
			{
				const CCVector3d center((minX + maxX) / 2.0, (minY + maxY) / 2.0, (minZ + maxZ) / 2.0);
				shift = ccGlobalShiftManager::BestShift(center);
			}
		}

		// ---- 创建点云 ----
		auto* cloud = new ccPointCloud(QFileInfo(filename).baseName());
		if (!cloud->reserve(static_cast<unsigned>(n)))
		{
			delete cloud;
			return CC_FERR_NOT_ENOUGH_MEMORY;
		}

		std::vector<ccScalarField*> sfs;
		sfs.reserve(sfIndexes.size());
		for (size_t k = 0; k < sfIndexes.size(); ++k)
		{
			auto* sf = new ccScalarField(qPrintable(sfNames[k]));
			if (!sf->reserveSafe(static_cast<std::size_t>(n)))
			{
				sf->release();
				continue;
			}
			if (cloud->addScalarField(sf) >= 0)
			{
				sfs.push_back(sf);
			}
			else
			{
				sf->release();
			}
		}

		if (hasColor && !cloud->reserveTheRGBTable())
		{
			// 颜色表预留失败不致命：跳过颜色
		}

		// ---- 第二遍：填充 ----
		QTextStream asciiIn;
		if (header.dataType == QStringLiteral("ascii"))
		{
			file.seek(header.dataOffset);
			asciiIn.setDevice(&file);
		}

		for (int i = 0; i < n; ++i)
		{
			std::vector<double> vals(nFields, 0.0);
			bool ok = true;

			if (header.dataType == QStringLiteral("ascii"))
			{
				QString line;
				while (!asciiIn.atEnd())
				{
					line = asciiIn.readLine();
					if (!line.trimmed().isEmpty())
					{
						break;
					}
				}
				if (asciiIn.atEnd() && line.trimmed().isEmpty())
				{
					break; // 数据不足，提前结束
				}
				const QStringList parts = line.split(QRegularExpression(QStringLiteral("\\s+")), QString::SkipEmptyParts);
				if (parts.size() < static_cast<int>(nFields))
				{
					continue;
				}
				for (size_t j = 0; j < nFields; ++j)
				{
					vals[j] = asciiValue(parts[j]);
				}
			}
			else
			{
				for (size_t j = 0; j < nFields; ++j)
				{
					if (!fetchField(i, static_cast<int>(j), vals[j]))
					{
						ok = false;
						break;
					}
				}
			}

			if (!ok)
			{
				continue;
			}

			cloud->addPoint(CCVector3(static_cast<PointCoordinateType>(vals[xIdx] - shift.x),
			                          static_cast<PointCoordinateType>(vals[yIdx] - shift.y),
			                          static_cast<PointCoordinateType>(vals[zIdx] - shift.z)));

			// 标量场（emplace_back 自动增长；setValue 需先增长否则越界）
			for (size_t k = 0; k < sfs.size(); ++k)
			{
				sfs[k]->emplace_back(static_cast<ScalarType>(vals[sfIndexes[k]]));
			}

			// 颜色（binary/binary_compressed；ascii 的打包 rgb 值解析繁琐，跳过）
			if (hasColor && header.dataType != QStringLiteral("ascii"))
			{
				const int cIdx = (rgbaIdx >= 0) ? rgbaIdx : rgbIdx;
				const PcdField& cf = header.fields[cIdx];
				const char* p = nullptr;
				if (header.dataType == QStringLiteral("binary"))
				{
					p = binaryData.data() + static_cast<size_t>(i) * static_cast<size_t>(recSize) +
					    static_cast<size_t>(fieldOffsets[cIdx]);
				}
				else
				{
					p = fieldData[cIdx].data() + static_cast<size_t>(i) * static_cast<size_t>(cf.size * cf.count);
				}
				if (rgbaIdx >= 0)
				{
					ccColor::Rgba c;
					std::memcpy(&c, p, 4);
					cloud->addColor(c);
				}
				else
				{
					std::uint32_t packed;
					std::memcpy(&packed, p, 4);
					cloud->addColor(unpackPackedRgb(packed));
				}
			}
		}

		// 标量场收尾
		for (ccScalarField* sf : sfs)
		{
			sf->computeMinAndMax();
		}
		if (!sfs.empty())
		{
			cloud->showSF(true);
			cloud->setCurrentDisplayedScalarField(0);
		}
		if (hasColor)
		{
			cloud->showColors(true);
		}
		if (shift.x != 0 || shift.y != 0 || shift.z != 0)
		{
			cloud->setGlobalShift(shift);
		}
		cloud->setVisible(true);

		container.addChild(cloud);
		return CC_FERR_NO_ERROR;
	}
};

// ==================================================================
// 插件入口
// ==================================================================

qPcdIOPlugin::qPcdIOPlugin(QObject* parent)
	: QObject(parent)
	, ccIOPluginInterface(":/CC/plugin/qPcdIOPlugin/info.json")
{
}

ccIOPluginInterface::FilterList qPcdIOPlugin::getFilters()
{
	return {FileIOFilter::Shared(new PcdFilter)};
}

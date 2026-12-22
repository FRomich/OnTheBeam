#include "EngineLayout.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>

namespace
{
	QString walkUpForDirectory(const QString& startPath, const QString& relativePath)
	{
		QDir dir(startPath);
		for (int depth = 0; depth < 8; ++depth)
		{
			const QString candidate = dir.filePath(relativePath);
			if (QDir(candidate).exists())
			{
				return QFileInfo(candidate).absoluteFilePath();
			}
			if (!dir.cdUp())
			{
				break;
			}
		}
		return {};
	}

	QString walkUpForFile(const QString& startPath, const QString& relativePath)
	{
		QDir dir(startPath);
		for (int depth = 0; depth < 8; ++depth)
		{
			const QString candidate = dir.filePath(relativePath);
			if (QFileInfo::exists(candidate))
			{
				return QFileInfo(candidate).absoluteFilePath();
			}
			if (!dir.cdUp())
			{
				break;
			}
		}
		return {};
	}
}

QStringList EngineLayout::modes()
{
	return {QStringLiteral("turbo"), QStringLiteral("fast"),
		QStringLiteral("base"), QStringLiteral("precise")};
}

int EngineLayout::inputSize(const QString& mode)
{
	if (mode == QLatin1String("turbo"))
	{
		return 320;
	}
	if (mode == QLatin1String("fast"))
	{
		return 512;
	}
	if (mode == QLatin1String("base"))
	{
		return 640;
	}
	if (mode == QLatin1String("precise"))
	{
		return 1280;
	}
	return 0;
}

QString EngineLayout::modeForSize(int size)
{
	for (const QString& mode : modes())
	{
		if (inputSize(mode) == size)
		{
			return mode;
		}
	}
	return {};
}

QString EngineLayout::rootDir()
{
	const QString applicationDir = QCoreApplication::applicationDirPath();
	const QString found = walkUpForDirectory(applicationDir, QStringLiteral("engine"));
	if (!found.isEmpty())
	{
		return found;
	}
	return QDir(applicationDir).filePath(QStringLiteral("engine"));
}

QString EngineLayout::onnxPath(const QString& mode)
{
	return QDir(rootDir()).filePath(
		QStringLiteral("onnx/romav2_%1_ref_trt.onnx").arg(mode));
}

QString EngineLayout::enginePath(const QString& mode)
{
	return QDir(rootDir()).filePath(
		QStringLiteral("trt/romav2_%1_ref.engine").arg(mode));
}

QString EngineLayout::trtexecPath()
{
	const QString applicationDir = QCoreApplication::applicationDirPath();
	const QString found = walkUpForFile(
		applicationDir, QStringLiteral("TensorRT/bin/trtexec.exe"));
	if (!found.isEmpty())
	{
		return found;
	}

	const QString besideApp = QDir(applicationDir).filePath(QStringLiteral("trtexec.exe"));
	if (QFileInfo::exists(besideApp))
	{
		return QFileInfo(besideApp).absoluteFilePath();
	}
	return {};
}

QString EngineLayout::cudaBinDir()
{
	const QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
	const QString cudaPath = environment.value(QStringLiteral("CUDA_PATH"));
	if (!cudaPath.isEmpty())
	{
		const QString binDir = QDir(cudaPath).filePath(QStringLiteral("bin"));
		if (QDir(binDir).exists())
		{
			return QFileInfo(binDir).absoluteFilePath();
		}
	}

	const QString toolkitRoot =
		QStringLiteral("C:/Program Files/NVIDIA GPU Computing Toolkit/CUDA");
	const QStringList versions = {
		QStringLiteral("v13.5"),
		QStringLiteral("v12.9"),
		QStringLiteral("v12.8"),
		QStringLiteral("v12.6")
	};
	for (const QString& version : versions)
	{
		const QString binDir = QDir(toolkitRoot).filePath(version + QStringLiteral("/bin"));
		if (QDir(binDir).exists())
		{
			return QFileInfo(binDir).absoluteFilePath();
		}
	}
	return {};
}

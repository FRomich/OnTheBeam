#pragma once

#include <QString>
#include <QStringList>

namespace EngineLayout
{
	QStringList modes();
	int inputSize(const QString& mode);
	QString modeForSize(int size);

	QString rootDir();
	QString onnxPath(const QString& mode);
	QString enginePath(const QString& mode);
	QString trtexecPath();
	QString cudaBinDir();
}

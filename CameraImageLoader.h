#pragma once

#include <QImage>
#include <QSize>
#include <QString>

#include <optional>

class QWidget;

class CameraImageLoader
{
public:
	struct LoadedImage
	{
		QString fileName;
		QImage image;
	};

	static std::optional<LoadedImage> chooseAndLoad(QWidget* parent, const QString& title);
};

#include "CameraImageLoader.h"

#include <QFileDialog>
#include <QImageReader>
#include <QMessageBox>
#include <QObject>
#include <QWidget>

std::optional<CameraImageLoader::LoadedImage> CameraImageLoader::chooseAndLoad(
	QWidget* parent, const QString& title)
{
	const QString fileName = QFileDialog::getOpenFileName(
		parent, title, QString(),
		QObject::tr("Images (*.png *.jpg *.jpeg *.bmp *.tif *.tiff *.webp);;All files (*)"));
	if (fileName.isEmpty())
	{
		return std::nullopt;
	}

	QImageReader imageReader(fileName);
	imageReader.setAutoTransform(true);
	const QImage image = imageReader.read();
	if (image.isNull())
	{
		QMessageBox::warning(parent, title, imageReader.errorString());
		return std::nullopt;
	}

	return LoadedImage{fileName, image};
}

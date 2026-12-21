#include "MainWindow.h"

#include <QApplication>
#include <QFile>
#include <QMessageBox>
#include <QStyleFactory>
#include <QSurfaceFormat>

#include <memory>
#include <vector>

int main(int argc, char* argv[])
{
	QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);

#ifdef Q_OS_LINUX
	qputenv("QT_SCALE_FACTOR", "0.9");
#endif

	QSurfaceFormat format;
	format.setRenderableType(QSurfaceFormat::OpenGL);
	format.setVersion(3, 3);
	format.setProfile(QSurfaceFormat::CoreProfile);
	format.setDepthBufferSize(24);
	format.setSamples(4);
	QSurfaceFormat::setDefaultFormat(format);

	QApplication application(argc, argv);
	QCoreApplication::setOrganizationName("Sitech");
	QCoreApplication::setApplicationName("CameraCalibration");
	application.setStyle(QStyleFactory::create("Fusion"));

	MainWindow window;
	window.showMaximized();
	return application.exec();
}
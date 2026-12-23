#include "MainWindow.h"

#include <QApplication>
#include <QStyleFactory>
#include <QSurfaceFormat>

//temp
#include <QFile>
#include <QMessageBox>
//

void initializeOpenGL()
{
	// Initialize OpenGL context
	QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
	QSurfaceFormat format;
	format.setRenderableType(QSurfaceFormat::OpenGL);
	format.setVersion(3, 3);
	format.setProfile(QSurfaceFormat::CoreProfile);
	format.setDepthBufferSize(24);
	format.setSamples(4);
	QSurfaceFormat::setDefaultFormat(format);
}

int main(int argc, char* argv[])
{
#ifdef Q_OS_LINUX
	qputenv("QT_SCALE_FACTOR", "0.9");
#endif

	initializeOpenGL();

	QApplication application(argc, argv);
	QCoreApplication::setOrganizationName("Sitech");
	QCoreApplication::setApplicationName("CameraCalibration");
	application.setStyle(QStyleFactory::create("Fusion"));

	MainWindow window;
	window.showMaximized();
	return application.exec();
}
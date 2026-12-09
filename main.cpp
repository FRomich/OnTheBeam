#include "MainWindow.h"

#include <QApplication>
#include <QStyleFactory>

int main(int argc, char* argv[])
{
	QApplication application(argc, argv);
	application.setStyle(QStyleFactory::create("Fusion"));
	MainWindow window;
	window.showMaximized();
	return application.exec();
}
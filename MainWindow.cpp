#include "MainWindow.h"
#include "ui_MainWindow.h"
#include "CameraCalibrationDialog.h"

#include <QAction>

MainWindow::MainWindow(QWidget* parent)
	: QMainWindow(parent)
	, ui(new Ui::MainWindow)
{
	ui->setupUi(this);
	connect(ui->actionCamera_calibration, &QAction::triggered,
		this, &MainWindow::openCameraCalibrationDialog);
}

MainWindow::~MainWindow()
{
	delete ui;
}

void MainWindow::openCameraCalibrationDialog()
{
	CameraCalibrationDialog dialog(this);
	dialog.exec();
}

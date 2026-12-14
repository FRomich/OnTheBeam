#include "MainWindow.h"
#include "ui_MainWindow.h"
#include "CameraCalibrationDialog.h"
#include "Settings.h"
#include "View3DPoseDialog.h"

#include <QAction>
#include <QMessageBox>

MainWindow::MainWindow(QWidget* parent)
	: QMainWindow(parent)
	, ui(new Ui::MainWindow)
{
	ui->setupUi(this);
	initialization();

	connect(ui->actionCamera_calibration, &QAction::triggered,
		this, &MainWindow::openCameraCalibrationDialog);

	connect(ui->actionView_3D_pose, &QAction::triggered,
		this, &MainWindow::openCameraView3DPoseDialog);

}

MainWindow::~MainWindow()
{
	delete ui;
}

void MainWindow::hideEvent(QHideEvent* event)
{
	qDebug() << "MainWindow HIDE";
	QMainWindow::hideEvent(event);
}

void MainWindow::showEvent(QShowEvent* event)
{
	qDebug() << "MainWindow SHOW";
	QMainWindow::showEvent(event);
}


const std::vector<geometry::CameraCalibration>& MainWindow::cameraCalibrations() const noexcept
{
	return m_cameraCalibrations;
}

void MainWindow::initialization()
{
	const settings::Settings settings;
	m_cameraCalibrations = settings.loadCameraCalibrations();
}

void MainWindow::openCameraCalibrationDialog()
{
	const std::vector<geometry::CameraCalibration> previousCalibrations = m_cameraCalibrations;
	CameraCalibrationDialog dialog(m_cameraCalibrations, this);
	dialog.setWindowFlags(
		Qt::Dialog |
		Qt::WindowSystemMenuHint |
		Qt::WindowMinimizeButtonHint |
		Qt::WindowMaximizeButtonHint |
		Qt::WindowCloseButtonHint
	);
	dialog.setWindowState(dialog.windowState()  | Qt::WindowMaximized);
	dialog.exec();

	if (m_cameraCalibrations == previousCalibrations)
	{
		return;
	}

	const QMessageBox::StandardButton answer = QMessageBox::question(
	this,
	tr("Save camera calibrations"),
	tr("Overwrite the camera calibration list in QSettings and keep the current changes?"),
	QMessageBox::Yes | QMessageBox::No,
	QMessageBox::No);
	if (answer == QMessageBox::Yes)
	{
		try
		{
			const settings::Settings settings;
			settings.saveCameraCalibrations(m_cameraCalibrations);
		}
		catch (const std::exception& exception)
		{
			m_cameraCalibrations = previousCalibrations;
			QMessageBox::critical(this, tr("Settings error"), QString::fromUtf8(exception.what()));
		}
	}
	else
	{
		m_cameraCalibrations = previousCalibrations;
	}
}

void MainWindow::openCameraView3DPoseDialog()
{
	if (m_cameraCalibrations.empty())
	{
		QMessageBox::warning(this, tr("No camera calibrations"), tr("Please calibrate the cameras first."));
		return;
	}

	View3DPoseDialog dialog(m_cameraCalibrations, this);

	dialog.setWindowFlags(
		Qt::Dialog |
		Qt::WindowSystemMenuHint |
		Qt::WindowMinimizeButtonHint |
		Qt::WindowMaximizeButtonHint |
		Qt::WindowCloseButtonHint
	);
	dialog.setWindowState(dialog.windowState() | Qt::WindowMaximized);

	dialog.exec();
}



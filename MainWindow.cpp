#include "MainWindow.h"
#include "ui_MainWindow.h"
#include "CameraCalibrationDialog.h"
#include "CameraManager.h"
#include "ConsoleWidget.h"
#include "Settings.h"
#include "View3DPoseDialog.h"

#include <QAction>
#include <QBoxLayout>
#include <QComboBox>
#include <QDebug>
#include <QDialog>
#include <QMessageBox>
#include <QSignalBlocker>

#include <exception>

MainWindow::MainWindow(QWidget* parent)
	: QMainWindow(parent)
	, ui(new Ui::MainWindow)
{
	ui->setupUi(this);
	auto* levelFilter = new QComboBox(ui->consoleDockWidgetContents);
	levelFilter->addItem(tr("All messages"), LOG_VERBOSE);
	levelFilter->addItem(tr("Information and above"), LOG_STANDARD);
	levelFilter->addItem(tr("Warnings and errors"), LOG_WARNING);
	levelFilter->addItem(tr("Errors only"), LOG_ERROR);
	ui->verticalLayout->insertWidget(0, levelFilter);
	auto* consoleWidget = new ConsoleWidget(ui->consoleListWidget, this);
	connect(levelFilter, qOverload<int>(&QComboBox::currentIndexChanged),
		this, [consoleWidget, levelFilter](int index)
		{
			ConsoleWidget::SetVerbosityLevel(levelFilter->itemData(index).toInt());
			consoleWidget->refresh();
		});
	consoleWidget->setAutoRefresh(true);
	LOG_MESSAGE(tr("Console initialized"), LOG_STANDARD);

	m_cameraManager = std::make_unique<CameraManager>(
		m_cameraCalibrations,
		static_cast<QBoxLayout*>(ui->camerasGroupBox->layout()), this);
	initialization();

	connect(ui->actionCamera_calibration, &QAction::triggered,
		this, &MainWindow::openCameraCalibrationDialog);

	connect(ui->actionView_3D_pose, &QAction::triggered,
		this, &MainWindow::openCameraView3DPoseDialog);

	connect(ui->actionAdd_camera, &QAction::triggered,
		this, &MainWindow::openAddCameraDialog);

	ui->actionRun->setCheckable(true);
	connect(ui->actionRun, &QAction::toggled, this, [this](bool running)
		{
			if (running)
			{
				if (!m_cameraManager->startCapture())
				{
					const QSignalBlocker blocker(ui->actionRun);
					ui->actionRun->setChecked(false);
					ui->actionRun->setText(tr("Run"));
					return;
				}
				ui->actionRun->setText(tr("Stop"));
				LOG_MESSAGE(tr("User started camera capture"), LOG_STANDARD);
				return;
			}

			m_cameraManager->stopCapture();
			ui->actionRun->setText(tr("Run"));
			LOG_MESSAGE(tr("User stopped camera capture"), LOG_STANDARD);
		});
}

MainWindow::~MainWindow()
{
	m_cameraManager->stopCapture();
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

void MainWindow::forceConsoleDisplay()
{
	ui->consoleDockWidget->show();
	ui->consoleDockWidget->raise();
}

void MainWindow::initialization()
{
	const settings::Settings settings;
	m_cameraCalibrations = settings.loadCameraCalibrations();
	m_cameraManager->loadAndShowCameras();
}

void MainWindow::openCameraCalibrationDialog()
{
	LOG_MESSAGE(tr("Opened camera calibration"), LOG_STANDARD);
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
			LOG_MESSAGE(tr("Saved camera calibration changes"), LOG_STANDARD);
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
		LOG_MESSAGE(tr("Discarded camera calibration changes"), LOG_STANDARD);
	}
}

void MainWindow::openCameraView3DPoseDialog()
{
	LOG_MESSAGE(tr("Opened 3D pose view"), LOG_STANDARD);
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

void MainWindow::openAddCameraDialog()
{
	LOG_MESSAGE(tr("Opened camera assignment dialog"), LOG_STANDARD);
	m_cameraManager->openAddCameraDialog();
}



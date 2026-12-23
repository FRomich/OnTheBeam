#include "MainWindow.h"
#include "ui_MainWindow.h"
#include "CameraCalibrationDialog.h"
#include "CameraManager.h"
#include "FileLogSink.h"
#include "MessageLog.h"
#include "Settings.h"
#include "BoundingCylinderCalibrationDialog.h"
#include "CameraSelectionDialog.h"
#include "View3DPoseDialog.h"
#include "TensorRTModel.h"
#include "RoMaDialog.h"
#include "EngineBuildDialog.h"
#include "EngineLayout.h"

#include <QAction>
#include <QComboBox>
#include <QCoreApplication>
#include <QDebug>
#include <QDialog>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QDir>
#include <QSignalBlocker>

#include <exception>
#include <optional>

MainWindow::MainWindow(QWidget* parent)
	: QMainWindow(parent)
	, ui(std::make_unique<Ui::MainWindow>())
{
	ui->setupUi(this);

	initialization();

	connectSignals();
}

MainWindow::~MainWindow()
{
	if (m_cameraManager)
	{
		m_cameraManager->shutdown();
	}
	if (m_messageLog)
	{
		m_messageLog->refresh();
		m_messageLog->detachDisplay();
	}
	ui.reset();
}

void MainWindow::connectSignals()
{
	connect(m_cameraManager.get(), &CameraManager::captureStartFinished,
		this, &MainWindow::onCaptureStartFinished);
	connect(m_cameraManager.get(), &CameraManager::discoveryFinished,
		this, &MainWindow::updateAssignmentActions);

	updateAssignmentActions();

	connect(ui->actionCameraCalibration, &QAction::triggered,
		this, &MainWindow::openCameraCalibrationDialog);

	connect(ui->actionView3DPose, &QAction::triggered,
		this, &MainWindow::openCameraView3DPoseDialog);

	connect(ui->actionBoundingCylinderCalibration, &QAction::triggered,
		this, &MainWindow::openBoundingCylinderCalibrationDialog);

	connect(ui->actionRoMa, &QAction::triggered,
		this, &MainWindow::openRoMa);

	connect(ui->actionBuildRoMaEngine, &QAction::triggered,
		this, &MainWindow::openEngineBuildDialog);

	connect(ui->actionAddCamera, &QAction::triggered,
		this, &MainWindow::openAddCameraDialog);

	connect(ui->actionRun, &QAction::toggled, this, [this](bool running)
		{
			if (running)
			{
				ui->actionRun->setEnabled(false);
				ui->actionRun->setText(tr("Starting"));
				updateAssignmentActions();
				m_cameraManager->startCapture();
				return;
			}

			m_cameraManager->stopCapture();
			setRunActionCapturing(false);
			updateAssignmentActions();
			LOG_MESSAGE(tr("User stopped camera capture"), LOG_STANDARD);
		});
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
	initializeUi();
	initializeLogging();
	initializeRoMa();

	m_cameraManager = std::make_unique<CameraManager>(
		m_cameraCalibrations, ui->camerasLayout, this, *m_romaModel, m_boundingCylinder, m_romaSettings);

	const settings::Settings settings;
	m_cameraCalibrations = settings.loadCameraCalibrations();
	m_boundingCylinder = settings.loadBoundingCylinder();
	m_cameraManager->loadAndShowCameras();
}

void MainWindow::initializeUi()
{
	ui->camerasLayout->setAlignment(Qt::AlignLeft | Qt::AlignTop);
}

void MainWindow::initializeLogging()
{
	ui->messageLevelComboBox->addItem(tr("All messages"), LOG_VERBOSE);
	ui->messageLevelComboBox->addItem(tr("Information"), LOG_STANDARD);
	ui->messageLevelComboBox->addItem(tr("Warnings and errors"), LOG_WARNING);
	ui->messageLevelComboBox->addItem(tr("Errors only"), LOG_ERROR);

	m_messageLog = new MessageLog(ui->consoleListWidget, this);

	ui->logPathLineEdit->setText(QDir::toNativeSeparators(m_messageLog->getLogFolder()));

	m_messageLog->addSink(std::make_unique<FileLogSink>(m_messageLog->getLogFolder()));

	m_messageLog->setMaxLines(ui->keepLinesComboBox->currentText().toInt());
	MessageLog::SetVerbosityLevel(ui->messageLevelComboBox->currentData().toInt());

	connect(ui->messageLevelComboBox, qOverload<int>(&QComboBox::currentIndexChanged),
		this, [this](int index)
		{
			MessageLog::SetVerbosityLevel(ui->messageLevelComboBox->itemData(index).toInt());
			m_messageLog->refresh();
		});
	connect(ui->keepLinesComboBox, qOverload<int>(&QComboBox::currentIndexChanged),
		this, [this](int)
		{
			m_messageLog->setMaxLines(ui->keepLinesComboBox->currentText().toInt());
		});
	m_messageLog->setAutoRefresh(true);
	LOG_MESSAGE(tr("Console initialized"), LOG_STANDARD);
}

void MainWindow::initializeRoMa()
{
	const settings::Settings startupSettings;
	m_romaSettings = startupSettings.loadRoMaSettings();

	m_romaModel = std::make_unique<TensorRTModel>();

	const QString enginePath = EngineLayout::enginePath(m_romaSettings.mode);

	if (!QFileInfo::exists(enginePath))
	{
		LOG_MESSAGE(tr("Engine for mode %1 is missing")
			.arg(m_romaSettings.mode), LOG_WARNING);
	}
	else if (!m_romaModel->load(enginePath.toStdString()))
	{
		LOG_MESSAGE(tr("Model loading failed"), LOG_ERROR);
	}
	else
	{
		LOG_MESSAGE(tr("Model loaded successfully: %1").arg(m_romaSettings.mode), LOG_STANDARD);
	}
}

void MainWindow::setRunActionCapturing(bool capturing)
{
	const QSignalBlocker blocker(ui->actionRun);
	ui->actionRun->setChecked(capturing);
	ui->actionRun->setEnabled(true);
	ui->actionRun->setText(capturing ? tr("Stop") : tr("Run"));
}

void MainWindow::onCaptureStartFinished(bool started)
{
	setRunActionCapturing(started);
	updateAssignmentActions();
	if (started)
	{
		LOG_MESSAGE(tr("User started camera capture"), LOG_STANDARD);
	}
}

void MainWindow::updateAssignmentActions()
{
	const bool assignmentLocked = m_cameraManager &&
		(m_cameraManager->isCapturing() || m_cameraManager->isCaptureStarting());
	ui->actionAddCamera->setEnabled(!assignmentLocked);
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

	View3DPoseDialog dialog(m_cameraCalibrations, m_boundingCylinder, this);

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

void MainWindow::openBoundingCylinderCalibrationDialog()
{
	LOG_MESSAGE(tr("Opened bounding cylinder calibration"), LOG_STANDARD);
	BoundingCylinderCalibrationDialog dialog(m_cameraCalibrations, m_boundingCylinder, this);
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

void MainWindow::openRoMa()
{
	LOG_MESSAGE(tr("Opened RoMa"), LOG_STANDARD);
	if (!m_romaModel)
	{
		QMessageBox::critical(this, tr("RoMa"), tr("RoMa model is not available."));
		return;
	}

	const bool allowModelReload = !m_cameraManager ||
		(!m_cameraManager->isCapturing() && !m_cameraManager->isCaptureStarting());
	RoMaDialog dialog(*m_romaModel, m_romaSettings, m_cameraCalibrations, m_boundingCylinder,
		allowModelReload, this);
	dialog.exec();
}

void MainWindow::openEngineBuildDialog()
{
	if (m_cameraManager &&
		(m_cameraManager->isCapturing() || m_cameraManager->isCaptureStarting()))
	{
		QMessageBox::information(this, tr("Build RoMa engine"),
			tr("Stop camera capture before building a RoMa engine."));
		return;
	}

	LOG_MESSAGE(tr("Opened RoMa engine builder"), LOG_STANDARD);
	EngineBuildDialog dialog(this);
	dialog.exec();
}

void MainWindow::openAddCameraDialog()
{
	if (m_cameraManager->isCapturing() || m_cameraManager->isCaptureStarting())
	{
		QMessageBox::information(this, tr("Camera assignment locked"),
			tr("Stop camera capture before changing camera assignments."));
		return;
	}
	LOG_MESSAGE(tr("Opened camera assignment dialog"), LOG_STANDARD);
	m_cameraManager->openAddCameraDialog();
}

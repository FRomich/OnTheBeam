#include "MainWindow.h"
#include "ui_MainWindow.h"
#include "CameraCalibrationDialog.h"
#include "CameraManager.h"
#include "FileLogSink.h"
#include "MessageLog.h"
#include "Settings.h"
#include "BoundingCylinderCalibrationDialog.h"
#include "CameraSelectionDialog.h"
#include "RoMaBin.h"
#include "View3DPoseDialog.h"
#include "TensorRTModel.h"

#include <QAction>
#include <QBoxLayout>
#include <QComboBox>
#include <QCoreApplication>
#include <QDebug>
#include <QDialog>
#include <QFileDialog>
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
	ui->messageLevelComboBox->setItemData(0, LOG_VERBOSE);
	ui->messageLevelComboBox->setItemData(1, LOG_STANDARD);
	ui->messageLevelComboBox->setItemData(2, LOG_WARNING);
	ui->messageLevelComboBox->setItemData(3, LOG_ERROR);

	const int keepIndex = ui->keepLinesComboBox->findText(QStringLiteral("1000"));
	ui->keepLinesComboBox->setCurrentIndex(keepIndex >= 0 ? keepIndex : ui->keepLinesComboBox->count() - 1);

	const QString logPath = QDir(QCoreApplication::applicationDirPath())
		.filePath(QStringLiteral("log/consol.log"));
	ui->logPathLineEdit->setText(QDir::toNativeSeparators(logPath));

	m_messageLog = new MessageLog(ui->consoleListWidget, this);
	m_messageLog->addSink(std::make_unique<FileLogSink>(logPath));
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

	//tensorrt
	TensorRTModel model;

	if (!model.load("engine/romav2_fast_ref.engine"))
	{
		LOG_MESSAGE(tr("Model loading failed"), LOG_ERROR);
	}
	LOG_MESSAGE(tr("Model loaded successfully"), LOG_STANDARD);

	//

	m_cameraManager = std::make_unique<CameraManager>(
		m_cameraCalibrations,
		static_cast<QBoxLayout*>(ui->camerasGroupBox->layout()), this);
	connect(m_cameraManager.get(), &CameraManager::captureStartFinished,
		this, &MainWindow::onCaptureStartFinished);
	connect(m_cameraManager.get(), &CameraManager::discoveryFinished,
		this, &MainWindow::updateAssignmentActions);
	initialization();
	updateAssignmentActions();

	connect(ui->actionCameraCalibration, &QAction::triggered,
		this, &MainWindow::openCameraCalibrationDialog);

	connect(ui->actionView3DPose, &QAction::triggered,
		this, &MainWindow::openCameraView3DPoseDialog);

	connect(ui->actionBoundingCylinderCalibration, &QAction::triggered,
		this, &MainWindow::openBoundingCylinderCalibrationDialog);

	connect(ui->actionRoMa, &QAction::triggered,
		this, &MainWindow::openRoMa);

	connect(ui->actionAddCamera, &QAction::triggered,
		this, &MainWindow::openAddCameraDialog);



	ui->actionRun->setCheckable(true);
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
	m_boundingCylinder = settings.loadBoundingCylinder();
	m_cameraManager->loadAndShowCameras();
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
	LOG_MESSAGE(tr("Opened RoMa triangulation"), LOG_STANDARD);
	if (m_cameraCalibrations.size() < 2)
	{
		QMessageBox::warning(this, tr("RoMa"),
			tr("At least two camera calibrations are required."));
		return;
	}
	if (!m_boundingCylinder.isValid())
	{
		QMessageBox::warning(this, tr("RoMa"),
			tr("Calibrate and save a bounding cylinder before running RoMa."));
		return;
	}

	const QString binPath = QFileDialog::getOpenFileName(this, tr("Load RoMa matches"),
		QString(), tr("RoMa matches (*.bin);;All files (*.*)"));
	if (binPath.isEmpty())
	{
		return;
	}

	std::vector<roma::Match2D> matches;
	try
	{
		matches = roma::loadMatchesBin(binPath);
	}
	catch (const std::exception& exception)
	{
		QMessageBox::critical(this, tr("RoMa"), QString::fromUtf8(exception.what()));
		return;
	}
	LOG_MESSAGE(tr("Loaded %1 RoMa matches from '%2'")
		.arg(matches.size()).arg(binPath), LOG_STANDARD);

	const std::optional<std::size_t> cameraAIndex = CameraSelectionDialog::choose(
		m_cameraCalibrations, this, tr("Select camera A calibration."),
		tr("RoMa: camera A"));
	if (!cameraAIndex)
	{
		return;
	}
	const std::optional<std::size_t> cameraBIndex = CameraSelectionDialog::choose(
		m_cameraCalibrations, this, tr("Select camera B calibration."),
		tr("RoMa: camera B"));
	if (!cameraBIndex)
	{
		return;
	}
	if (*cameraAIndex == *cameraBIndex)
	{
		QMessageBox::warning(this, tr("RoMa"),
			tr("Camera A and camera B calibrations must be different."));
		return;
	}

	std::size_t failedCount = 0;
	std::vector<geometry::Point3D> points;
	try
	{
		points = roma::triangulateMatches(
			m_cameraCalibrations[*cameraAIndex],
			m_cameraCalibrations[*cameraBIndex],
			matches,
			&failedCount);
	}
	catch (const std::exception& exception)
	{
		QMessageBox::critical(this, tr("RoMa"), QString::fromUtf8(exception.what()));
		return;
	}

	LOG_MESSAGE(tr("Triangulated %1 points, skipped %2 matches")
		.arg(points.size()).arg(failedCount), LOG_STANDARD);
	if (points.empty())
	{
		QMessageBox::warning(this, tr("RoMa"),
			tr("No points were triangulated from the loaded matches."));
		return;
	}

	std::size_t outsideCylinderCount = 0;
	try
	{
		points = roma::filterInsideCylinder(points, m_boundingCylinder, &outsideCylinderCount);
	}
	catch (const std::exception& exception)
	{
		QMessageBox::critical(this, tr("RoMa"), QString::fromUtf8(exception.what()));
		return;
	}
	LOG_MESSAGE(tr("Kept %1 points inside bounding cylinder, rejected %2")
		.arg(points.size()).arg(outsideCylinderCount), LOG_STANDARD);
	if (points.empty())
	{
		QMessageBox::warning(this, tr("RoMa"),
			tr("No triangulated points lie inside the bounding cylinder."));
		return;
	}

	const QString xyzPath = QFileDialog::getSaveFileName(this, tr("Export XYZ"),
		QString(), tr("XYZ point cloud (*.xyz);;All files (*.*)"));
	if (xyzPath.isEmpty())
	{
		return;
	}

	try
	{
		roma::exportXyz(xyzPath, points);
	}
	catch (const std::exception& exception)
	{
		QMessageBox::critical(this, tr("RoMa"), QString::fromUtf8(exception.what()));
		return;
	}

	LOG_MESSAGE(tr("Exported %1 XYZ points to '%2'").arg(points.size()).arg(xyzPath), LOG_STANDARD);
	QMessageBox::information(this, tr("RoMa"),
		tr("Exported %1 points to:\n%2\nSkipped matches: %3\nOutside cylinder: %4")
			.arg(points.size()).arg(xyzPath).arg(failedCount).arg(outsideCylinderCount));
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
